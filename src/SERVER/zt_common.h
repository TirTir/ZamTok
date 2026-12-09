#ifndef __ZT_COMMON_H__
#define __ZT_COMMON_H__

/* --- Project-wide macros --- */
#define BUF_MAX_LEN 8192
#define FILE_MAX_LEN 256
#define RETRY_MAX_CNT 3
#define MAX_STATUS_MSG_LEN 64

/* --- Standard C --- */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <errno.h>
#include <unistd.h>
#include <fcntl.h>
#include <stdbool.h>
#include <stddef.h>
#include <pthread.h>
#include <time.h>

/* --- POSIX / network --- */
#include <sys/epoll.h>
#include <sys/types.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>

/* --- External libraries (server-wide) --- */
#include <hiredis/hiredis.h>

/* --- Common directory (Makefile -I../common) --- */
#include "zt_log_ts.h"
#include "zt_chat.h"

/* --- SERVER headers (in dependency order) --- */
#include "zt_log.h"
#include "zt_log_fmt.h"
#include "zt_http.h"
#include "zt_ctx.h"
#include "zt_util.h"
#include "zt_redis.h"
#include "zt_session.h"
#include "zt_msg.h"
#include "zt_ws.h"
#include "zt_pwd.h"

#define MAX_EVENTS 64
#define CONTENT_TYPE_MAX_LEN 16

typedef enum {
	ZT_RC_OK = 0,
	ZT_RC_FAIL,
	ZT_RC_ARG_INVALID,
	ZT_RC_SOCKET,
	ZT_RC_CTX,
	ZT_RC_REDIS,
} return_code_t;

#endif
