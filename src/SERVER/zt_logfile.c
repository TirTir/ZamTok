#define _GNU_SOURCE /* pipe2, F_SETPIPE_SZ */
#include "zt_inc.h"
#include <sys/stat.h>

/*
 * stdout is redirected into a pipe; a thread copies everything to the
 * original stdout (kubectl logs) and to <dir>/server_<host>_<YYYYMMDD>.log.
 */

#define LOG_PIPE_SIZE (1024 * 1024)

static struct {
	char dir[FILE_MAX_LEN];
	char host[64];
	char day[16];
	int console_fd;
	int pipe_rd;
	int file_fd;
	pthread_t thread;
	bool started;
} g_log = { .console_fd = -1, .pipe_rd = -1, .file_fd = -1 };

static void log_write_all(int fd, const char *buf, size_t len)
{
	while (len > 0) {
		ssize_t n = write(fd, buf, len);
		if (n < 0) {
			if (errno == EINTR)
				continue;
			return;
		}
		buf += n;
		len -= (size_t)n;
	}
}

static void log_open_today(void)
{
	char day[16];
	char path[FILE_MAX_LEN + 128];
	time_t now = time(NULL);
	struct tm t;

	localtime_r(&now, &t);
	strftime(day, sizeof(day), "%Y%m%d", &t);
	if (strcmp(day, g_log.day) == 0)
		return;

	/* Mark the day first so a failed open is not retried on every write */
	snprintf(g_log.day, sizeof(g_log.day), "%s", day);
	if (g_log.file_fd >= 0) {
		close(g_log.file_fd);
		g_log.file_fd = -1;
	}

	snprintf(path, sizeof(path), "%s/server_%s_%s.log", g_log.dir, g_log.host, day);
	g_log.file_fd = open(path, O_WRONLY | O_CREAT | O_APPEND | O_CLOEXEC, 0644);
	if (g_log.file_fd < 0)
		dprintf(g_log.console_fd, "[WARN] log file open fail: %s (%s)\n",
			path, strerror(errno));
}

static void *log_writer(void *arg)
{
	char buf[BUF_MAX_LEN];
	ssize_t n;

	(void)arg;
	for (;;) {
		n = read(g_log.pipe_rd, buf, sizeof(buf));
		if (n < 0 && errno == EINTR)
			continue;
		if (n <= 0)
			break;

		log_write_all(g_log.console_fd, buf, (size_t)n);
		log_open_today();
		if (g_log.file_fd >= 0)
			log_write_all(g_log.file_fd, buf, (size_t)n);
	}
	return NULL;
}

int log_file_init(const char *dir)
{
	int fds[2] = { -1, -1 };

	if (!dir || !*dir)
		return ZT_RC_ARG_INVALID;

	if (mkdir(dir, 0775) < 0 && errno != EEXIST) {
		LOG_MSG("[WARN] log dir create fail: %s (%s)\n", dir, strerror(errno));
		return ZT_RC_FAIL;
	}

	snprintf(g_log.dir, sizeof(g_log.dir), "%s", dir);
	if (gethostname(g_log.host, sizeof(g_log.host)) < 0 || !g_log.host[0])
		snprintf(g_log.host, sizeof(g_log.host), "unknown");
	g_log.host[sizeof(g_log.host) - 1] = '\0';

	if (pipe2(fds, O_CLOEXEC) < 0)
		goto error;
	/* Larger buffer so slow storage does not block the event loop right away */
	fcntl(fds[1], F_SETPIPE_SZ, LOG_PIPE_SIZE);

	g_log.console_fd = fcntl(STDOUT_FILENO, F_DUPFD_CLOEXEC, 0);
	if (g_log.console_fd < 0)
		goto error;
	g_log.pipe_rd = fds[0];

	fflush(stdout);
	if (dup2(fds[1], STDOUT_FILENO) < 0)
		goto error;
	close(fds[1]);
	fds[1] = -1;

	if (pthread_create(&g_log.thread, NULL, log_writer, NULL) != 0) {
		dup2(g_log.console_fd, STDOUT_FILENO);
		goto error;
	}
	g_log.started = true;

	LOG_MSG("[INFO] Log dir: %s\n", g_log.dir);
	return ZT_RC_OK;

error:
	dprintf(g_log.console_fd >= 0 ? g_log.console_fd : STDOUT_FILENO,
		"[WARN] log file init fail: %s\n", strerror(errno));
	if (fds[0] >= 0)
		close(fds[0]);
	if (fds[1] >= 0)
		close(fds[1]);
	if (g_log.console_fd >= 0)
		close(g_log.console_fd);
	g_log.console_fd = -1;
	g_log.pipe_rd = -1;
	return ZT_RC_FAIL;
}

void log_file_close(void)
{
	if (!g_log.started)
		return;

	/* Restoring stdout closes the pipe write end, so the writer sees EOF */
	fflush(stdout);
	dup2(g_log.console_fd, STDOUT_FILENO);
	pthread_join(g_log.thread, NULL);
	g_log.started = false;

	close(g_log.pipe_rd);
	close(g_log.console_fd);
	if (g_log.file_fd >= 0)
		close(g_log.file_fd);
	g_log.pipe_rd = g_log.console_fd = g_log.file_fd = -1;
}
