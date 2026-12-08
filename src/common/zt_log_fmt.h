#ifndef _ZT_LOG_FMT_H_
#define _ZT_LOG_FMT_H_

#include <stdio.h>
#include <string.h>
#include "zt_log_ts.h"

/* Fixed width: number of '=' in a separator and characters per line */
#define LOG_FMT_WIDTH  52
#define LOG_FMT_LEFT  14   /* Left column width (e.g. Command) */
#define LOG_FMT_RIGHT 34   /* Right column width (e.g. Description) */

/** Prints a separator of LOG_FMT_WIDTH '=' characters */
#define LOG_FMT_SEP()  do { \
	ZT_LOG_TIMESTAMP(); \
	int _i; \
	for (_i = 0; _i < LOG_FMT_WIDTH; _i++) putchar('='); \
	putchar('\n'); \
} while (0)

/** One two-column line (LOG_FMT_LEFT / LOG_FMT_RIGHT wide, space padded) */
#define LOG_FMT_LINE(left, right)  do { \
	ZT_LOG_TIMESTAMP(); \
	printf("%-*s %-*s\n", LOG_FMT_LEFT, (left), LOG_FMT_RIGHT, (right)); \
} while (0)

/** Centered title "==== text ====", LOG_FMT_WIDTH wide in total */
static inline void LOG_FMT_CENTER(const char *msg)
{
	int len = (int)strlen(msg);
	int left = (LOG_FMT_WIDTH - len - 2) / 2;  /* leading '=' count */
	int right = LOG_FMT_WIDTH - len - 2 - left; /* trailing '=' count */
	int i;
	ZT_LOG_TIMESTAMP();
	for (i = 0; i < left; i++) putchar('=');
	putchar(' ');
	printf("%s", msg);
	putchar(' ');
	for (i = 0; i < right; i++) putchar('=');
	putchar('\n');
}

#endif
