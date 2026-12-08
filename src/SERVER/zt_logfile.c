#define _GNU_SOURCE /* pipe2, F_SETPIPE_SZ */
#include "zt_inc.h"
#include <stdarg.h>
#include <sys/stat.h>
#include <dirent.h>

/*
 * stdout is redirected into a pipe; a thread copies everything to the
 * original stdout (kubectl logs) and splits complete lines into category files:
 *   <dir>/server/SERVER.<YYYY-MM-DD>.<N>   everything else
 *   <dir>/redis/REDIS.<YYYY-MM-DD>.<N>     lines tagged [redis] or [pubsub]
 *   <dir>/chat/CHAT.<YYYY-MM-DD>.<N>       lines tagged [chat] (tag stripped)
 * N starts at 0 and moves to the next number once a file reaches the size limit.
 * Each start writes a "start pod=<host>" line so restarts can be found.
 */

#define LOG_PIPE_SIZE (1024 * 1024)
#define LOG_LINE_MAX (BUF_MAX_LEN * 2)
#define LOG_TS_LEN 18 /* "[HH:MM:SS.uuuuuu] " */
#define LOG_CHAT_TAG "[chat]"
#define LOG_LEGACY_PREFIX "server_"

typedef enum { LOG_CAT_SERVER, LOG_CAT_REDIS, LOG_CAT_CHAT, LOG_CAT_COUNT } log_cat_t;

typedef struct {
	const char *subdir;
	const char *prefix;
	char dir[FILE_MAX_LEN + 16];
	char day[16];
	int seq;
	int fd;
} log_file_t;

static struct {
	char dir[FILE_MAX_LEN];
	char host[64];
	int keep_days;
	off_t max_bytes;
	bool purge_pending;
	int console_fd;
	int pipe_rd;
	pthread_t thread;
	bool started;
	log_file_t files[LOG_CAT_COUNT];
	char line[LOG_LINE_MAX];
	size_t line_len;
} g_log = {
	.console_fd = -1,
	.pipe_rd = -1,
	.files = {
		[LOG_CAT_SERVER] = { .subdir = "server", .prefix = "SERVER", .fd = -1 },
		[LOG_CAT_REDIS] = { .subdir = "redis", .prefix = "REDIS", .fd = -1 },
		[LOG_CAT_CHAT] = { .subdir = "chat", .prefix = "CHAT", .fd = -1 },
	},
};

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
	if (g_log.files[LOG_CAT_SERVER].fd >= 0)
		log_write_all(g_log.files[LOG_CAT_SERVER].fd, line, (size_t)len);
}

/* "<PREFIX>.<YYYY-MM-DD>.<N>"; returns N or -1, and the date via day_out */
static int log_parse_name(const char *name, const char *prefix, char *day_out, size_t day_size)
{
	size_t pre = strlen(prefix);
	const char *p, *end;
	char *num_end;
	long seq;

	if (strncmp(name, prefix, pre) != 0 || name[pre] != '.')
		return -1;
	p = name + pre + 1;
	end = strchr(p, '.');
	if (end == NULL || end - p != 10 || (day_out != NULL && (size_t)(end - p) >= day_size))
		return -1;
	errno = 0;
	seq = strtol(end + 1, &num_end, 10);
	if (errno || num_end == end + 1 || *num_end != '\0' || seq < 0 || seq > 99999)
		return -1;
	if (day_out != NULL) {
		memcpy(day_out, p, (size_t)(end - p));
		day_out[end - p] = '\0';
	}
	return (int)seq;
}

static void log_purge_dir(const char *dir, const char *prefix, time_t limit, int *removed)
{
	DIR *d;
	struct dirent *de;
	struct stat st;

	d = opendir(dir);
	if (!d) {
		log_note("[WARN] log purge: opendir %s fail (%s)\n", dir, strerror(errno));
		return;
	}

	while ((de = readdir(d)) != NULL) {
		bool ours = prefix ? log_parse_name(de->d_name, prefix, NULL, 0) >= 0
				   : strncmp(de->d_name, LOG_LEGACY_PREFIX,
					     sizeof(LOG_LEGACY_PREFIX) - 1) == 0;

		if (!ours)
			continue;
		if (fstatat(dirfd(d), de->d_name, &st, AT_SYMLINK_NOFOLLOW) < 0 ||
		    !S_ISREG(st.st_mode) || st.st_mtime >= limit)
			continue;

		if (unlinkat(dirfd(d), de->d_name, 0) == 0) {
			log_note("[INFO] log purge: removed %s/%s\n", dir, de->d_name);
			(*removed)++;
		} else {
			log_note("[WARN] log purge: remove %s/%s fail (%s)\n", dir, de->d_name,
				 strerror(errno));
		}
	}
	closedir(d);
}

static void log_purge_old(void)
{
	time_t limit;
	int removed = 0;
	int i;

	if (g_log.keep_days <= 0)
		return;

	limit = time(NULL) - (time_t)g_log.keep_days * 24 * 60 * 60;
	for (i = 0; i < LOG_CAT_COUNT; i++)
		log_purge_dir(g_log.files[i].dir, g_log.files[i].prefix, limit, &removed);
	/* Files from the old single-file layout */
	log_purge_dir(g_log.dir, NULL, limit, &removed);

	if (removed > 0)
		log_note("[INFO] log purge: %d file(s) older than %d days removed\n",
			 removed, g_log.keep_days);
}

/* Highest N already on disk for this day, so restarts keep appending */
static int log_last_seq(const log_file_t *f, const char *day)
{
	DIR *d = opendir(f->dir);
	struct dirent *de;
	char found_day[16];
	int best = 0;

	if (!d)
		return 0;
	while ((de = readdir(d)) != NULL) {
		int seq = log_parse_name(de->d_name, f->prefix, found_day, sizeof(found_day));

		if (seq > best && strcmp(found_day, day) == 0)
			best = seq;
	}
	closedir(d);
	return best;
}

static void log_open(log_file_t *f)
{
	char path[sizeof(f->dir) + 64];

	if (f->fd >= 0) {
		close(f->fd);
		f->fd = -1;
	}
	snprintf(path, sizeof(path), "%s/%s.%s.%d", f->dir, f->prefix, f->day, f->seq);
	f->fd = open(path, O_WRONLY | O_CREAT | O_APPEND | O_CLOEXEC, 0644);
	if (f->fd < 0)
		log_note("[WARN] log file open fail: %s (%s)\n", path, strerror(errno));
}

static void log_prepare(log_file_t *f)
{
	char day[16];
	time_t now = time(NULL);
	struct tm t;
	struct stat st;

	localtime_r(&now, &t);
	strftime(day, sizeof(day), "%Y-%m-%d", &t);

	if (strcmp(day, f->day) != 0) {
		/* Mark the day first so a failed open is not retried on every write */
		snprintf(f->day, sizeof(f->day), "%s", day);
		f->seq = log_last_seq(f, day);
		g_log.purge_pending = true;
		log_open(f);
	}

	/* Size is read from the file itself, so pods sharing it rotate together */
	while (f->fd >= 0 && g_log.max_bytes > 0 && fstat(f->fd, &st) == 0 &&
	       st.st_size >= g_log.max_bytes && f->seq < 99999) {
		f->seq++;
		log_open(f);
	}
}

static log_cat_t log_classify(char **line, size_t *len)
{
	char *p = *line;
	size_t n = *len;
	size_t ts = 0;
	size_t tag = sizeof(LOG_CHAT_TAG) - 1;

	if (n > LOG_TS_LEN && p[0] == '[' && p[3] == ':' && p[9] == '.' && p[16] == ']')
		ts = LOG_TS_LEN;

	if (n - ts >= tag && !memcmp(p + ts, LOG_CHAT_TAG, tag)) {
		/* Drop the tag: the chat file needs no category marker */
		size_t cut = tag + ((n - ts > tag && p[ts + tag] == ' ') ? 1 : 0);

		memmove(p + ts, p + ts + cut, n - ts - cut);
		*len = n - cut;
		return LOG_CAT_CHAT;
	}
	if ((n - ts >= 7 && !memcmp(p + ts, "[redis]", 7)) ||
	    (n - ts >= 8 && !memcmp(p + ts, "[pubsub]", 8)))
		return LOG_CAT_REDIS;
	return LOG_CAT_SERVER;
}

static void log_route_line(char *line, size_t len)
{
	log_cat_t cat = log_classify(&line, &len);
	log_file_t *f = &g_log.files[cat];

	log_prepare(f);
	if (f->fd >= 0)
		log_write_all(f->fd, line, len);
}

static void log_route(const char *buf, size_t n)
{
	size_t i;

	for (i = 0; i < n; i++) {
		g_log.line[g_log.line_len++] = buf[i];
		if (buf[i] == '\n' || g_log.line_len == sizeof(g_log.line)) {
			log_route_line(g_log.line, g_log.line_len);
			g_log.line_len = 0;
		}
	}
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
		log_route(buf, (size_t)n);

		/* Purge after the triggering line so the start marker stays first */
		if (g_log.purge_pending) {
			g_log.purge_pending = false;
			log_purge_old();
		}
	}
	if (g_log.line_len > 0) {
		log_route_line(g_log.line, g_log.line_len);
		g_log.line_len = 0;
	}
	return NULL;
}

static int log_mkdir(const char *dir)
{
	if (mkdir(dir, 0775) < 0 && errno != EEXIST) {
		LOG_MSG("[WARN] log dir create fail: %s (%s)\n", dir, strerror(errno));
		return ZT_RC_FAIL;
	}
	return ZT_RC_OK;
}

int log_file_init(const char *dir, int keep_days)
{
	int fds[2] = { -1, -1 };
	char title[sizeof(g_log.host) + 16];
	const char *max_mb = getenv("ZT_LOG_MAX_MB");
	int i;

	if (!dir || !*dir)
		return ZT_RC_ARG_INVALID;

	if (log_mkdir(dir) != ZT_RC_OK)
		return ZT_RC_FAIL;
	snprintf(g_log.dir, sizeof(g_log.dir), "%s", dir);
	for (i = 0; i < LOG_CAT_COUNT; i++) {
		log_file_t *f = &g_log.files[i];

		snprintf(f->dir, sizeof(f->dir), "%s/%s", g_log.dir, f->subdir);
		if (log_mkdir(f->dir) != ZT_RC_OK)
			return ZT_RC_FAIL;
	}

	g_log.keep_days = keep_days;
	g_log.max_bytes = (off_t)((max_mb && *max_mb) ? atol(max_mb) : 100) * 1024 * 1024;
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
	LOG_MSG("[INFO] Log dir: %s/{server,redis,chat} (keep %d days, rotate at %ld MB)\n",
		g_log.dir, keep_days, (long)(g_log.max_bytes / (1024 * 1024)));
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
	int i;

	if (!g_log.started)
		return;

	/* Restoring stdout closes the pipe write end, so the writer sees EOF */
	fflush(stdout);
	dup2(g_log.console_fd, STDOUT_FILENO);
	pthread_join(g_log.thread, NULL);
	g_log.started = false;

	close(g_log.pipe_rd);
	close(g_log.console_fd);
	for (i = 0; i < LOG_CAT_COUNT; i++) {
		if (g_log.files[i].fd >= 0)
			close(g_log.files[i].fd);
		g_log.files[i].fd = -1;
	}
	g_log.pipe_rd = g_log.console_fd = -1;
}
