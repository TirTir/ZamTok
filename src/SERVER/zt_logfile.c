#define _GNU_SOURCE /* pipe2, F_SETPIPE_SZ */
#include "zt_inc.h"
#include <stdarg.h>
#include <sys/stat.h>
#include <dirent.h>

/*
 * stdout is redirected into a pipe; a thread copies everything to the
 * original stdout (kubectl logs) and appends it to <dir>/server_<YYYYMMDD>.log.
 * Each start writes a "start pod=<host>" line so restarts can be found.
 * Assumes a single replica: several pods would interleave in the same file.
 */

#define LOG_PIPE_SIZE (1024 * 1024)
#define LOG_FILE_PREFIX "server_"
#define LOG_FILE_SUFFIX ".log"

static struct {
	char dir[FILE_MAX_LEN];
	char host[64];
	char day[16];
	int keep_days;
	bool purge_pending;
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

/* Writer-thread logging: must not use stdout, which feeds this thread */
static void log_note(const char *fmt, ...) __attribute__((format(printf, 1, 2)));
static void log_note(const char *fmt, ...)
{
	char line[FILE_MAX_LEN * 2];
	struct timeval tv;
	struct tm t;
	va_list ap;
	int len;

	gettimeofday(&tv, NULL);
	localtime_r(&tv.tv_sec, &t);
	len = snprintf(line, sizeof(line), "[%02d:%02d:%02d.%06ld] ",
		       t.tm_hour, t.tm_min, t.tm_sec, (long)tv.tv_usec);
	va_start(ap, fmt);
	len += vsnprintf(line + len, sizeof(line) - (size_t)len, fmt, ap);
	va_end(ap);
	if (len >= (int)sizeof(line))
		len = (int)sizeof(line) - 1;

	log_write_all(g_log.console_fd, line, (size_t)len);
	if (g_log.file_fd >= 0)
		log_write_all(g_log.file_fd, line, (size_t)len);
}

static bool log_is_ours(const char *name)
{
	size_t len = strlen(name);
	size_t pre = sizeof(LOG_FILE_PREFIX) - 1;
	size_t suf = sizeof(LOG_FILE_SUFFIX) - 1;

	return len > pre + suf &&
	       strncmp(name, LOG_FILE_PREFIX, pre) == 0 &&
	       strcmp(name + len - suf, LOG_FILE_SUFFIX) == 0;
}

static void log_purge_old(void)
{
	time_t limit;
	DIR *d;
	struct dirent *de;
	struct stat st;
	int removed = 0;

	if (g_log.keep_days <= 0)
		return;

	d = opendir(g_log.dir);
	if (!d) {
		log_note("[WARN] log purge: opendir %s fail (%s)\n", g_log.dir, strerror(errno));
		return;
	}

	limit = time(NULL) - (time_t)g_log.keep_days * 24 * 60 * 60;
	while ((de = readdir(d)) != NULL) {
		if (!log_is_ours(de->d_name))
			continue;
		if (fstatat(dirfd(d), de->d_name, &st, AT_SYMLINK_NOFOLLOW) < 0 ||
		    !S_ISREG(st.st_mode) || st.st_mtime >= limit)
			continue;

		if (unlinkat(dirfd(d), de->d_name, 0) == 0) {
			log_note("[INFO] log purge: removed %s\n", de->d_name);
			removed++;
		} else {
			log_note("[WARN] log purge: remove %s fail (%s)\n",
				 de->d_name, strerror(errno));
		}
	}
	closedir(d);

	if (removed > 0)
		log_note("[INFO] log purge: %d file(s) older than %d days removed\n",
			 removed, g_log.keep_days);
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
	g_log.purge_pending = true;
	if (g_log.file_fd >= 0) {
		close(g_log.file_fd);
		g_log.file_fd = -1;
	}

	snprintf(path, sizeof(path), "%s/" LOG_FILE_PREFIX "%s" LOG_FILE_SUFFIX,
		 g_log.dir, day);
	g_log.file_fd = open(path, O_WRONLY | O_CREAT | O_APPEND | O_CLOEXEC, 0644);
	if (g_log.file_fd < 0)
		log_note("[WARN] log file open fail: %s (%s)\n", path, strerror(errno));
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

		/* Purge after the triggering line so the start marker stays first */
		if (g_log.purge_pending) {
			g_log.purge_pending = false;
			log_purge_old();
		}
	}
	return NULL;
}

int log_file_init(const char *dir, int keep_days)
{
	int fds[2] = { -1, -1 };
	char title[sizeof(g_log.host) + 16];

	if (!dir || !*dir)
		return ZT_RC_ARG_INVALID;

	if (mkdir(dir, 0775) < 0 && errno != EEXIST) {
		LOG_MSG("[WARN] log dir create fail: %s (%s)\n", dir, strerror(errno));
		return ZT_RC_FAIL;
	}

	snprintf(g_log.dir, sizeof(g_log.dir), "%s", dir);
	g_log.keep_days = keep_days;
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

	snprintf(title, sizeof(title), "start pod=%s", g_log.host);
	LOG_FMT_CENTER(title);
	if (keep_days > 0)
		LOG_MSG("[INFO] Log dir: %s (keep %d days)\n", g_log.dir, keep_days);
	else
		LOG_MSG("[INFO] Log dir: %s (no purge)\n", g_log.dir);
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
