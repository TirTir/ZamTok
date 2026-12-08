#ifndef _ZT_LOG_TS_H_
#define _ZT_LOG_TS_H_

#include <stdio.h>
#include <time.h>
#include <sys/time.h>

/** Prints a [HH:MM:SS.usec] timestamp to stdout (no newline) */
static inline void ZT_LOG_TIMESTAMP(void)
{
	struct timeval tv;
	struct tm *t;
	gettimeofday(&tv, NULL);
	t = localtime(&tv.tv_sec);
	printf("[%02d:%02d:%02d.%06ld] ", t->tm_hour, t->tm_min, t->tm_sec, (long)tv.tv_usec);
}

#endif
