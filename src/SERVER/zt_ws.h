#ifndef _ZT_WS_H_
#define _ZT_WS_H_

#include <stdbool.h>
#include <stddef.h>

#define WS_GUID "258EAFA5-E914-47DA-95CA-C5AB0DC85B11"
#define WS_KEY_MAX_LEN 64
#define WS_ROOMS_MAX 64
#define WS_FRAME_MAX_LEN 4096
#define WS_SEND_TIMEOUT_MS 200
/* Server pings keep idle connections alive through proxies with short idle timeouts. */
#define WS_PING_INTERVAL_SEC 30
#define WS_PING_TICK_MS 1000

#define WS_EVT_INVITE "invite" /* invited by someone else */
#define WS_EVT_ROOM "room"     /* joined or created by self */
#define WS_EVT_FRIEND "friend" /* friend added; room_id is empty */

bool ws_is_active(int fd);
void ws_conn_close(int fd);

/* Consumes complete frames from buf; ZT_RC_FAIL closes the connection. */
int ws_on_data(int fd, char *buf, size_t *len);

/* Called from the event loop at least every WS_PING_TICK_MS; pings every WS_PING_INTERVAL_SEC. */
void ws_ping_tick(void);

/* Publishes {"type","room_id","from"} on user:<user_id>. */
void ws_notify_user(const char *user_id, const char *type, const char *room_id, const char *from);
void ws_notify_members(const char *members, const char *type, const char *room_id,
		       const char *from);

#endif
