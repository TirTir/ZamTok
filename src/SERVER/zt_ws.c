#include "zt_inc.h"

#include <poll.h>
#include <stdint.h>
#include <strings.h>
#include <time.h>

#define WS_OP_TEXT 0x1
#define WS_OP_CLOSE 0x8
#define WS_OP_PING 0x9
#define WS_OP_PONG 0xA

typedef struct {
	bool active;
	char user_id[USER_ID_MAX_LEN];
	char rooms[WS_ROOMS_MAX][ROOM_ID_MAX_LEN];
	int room_count;
} ws_conn_t;

/* Written by the main thread, read by the Pub/Sub listener thread. */
static ws_conn_t g_ws[MAX_CLIENTS];
static pthread_mutex_t g_ws_mutex = PTHREAD_MUTEX_INITIALIZER;
static bool g_ws_handler_set;

#define WS_ROL(v, b) (((v) << (b)) | ((v) >> (32 - (b))))

static void ws_sha1_block(uint32_t h[5], const unsigned char *p)
{
	uint32_t w[80], a, b, c, d, e, f, k, t;
	int i;

	for (i = 0; i < 16; i++)
		w[i] = (uint32_t)p[i * 4] << 24 | (uint32_t)p[i * 4 + 1] << 16 |
		       (uint32_t)p[i * 4 + 2] << 8 | (uint32_t)p[i * 4 + 3];
	for (; i < 80; i++)
		w[i] = WS_ROL(w[i - 3] ^ w[i - 8] ^ w[i - 14] ^ w[i - 16], 1);

	a = h[0];
	b = h[1];
	c = h[2];
	d = h[3];
	e = h[4];
	for (i = 0; i < 80; i++) {
		if (i < 20) {
			f = (b & c) | (~b & d);
			k = 0x5A827999;
		} else if (i < 40) {
			f = b ^ c ^ d;
			k = 0x6ED9EBA1;
		} else if (i < 60) {
			f = (b & c) | (b & d) | (c & d);
			k = 0x8F1BBCDC;
		} else {
			f = b ^ c ^ d;
			k = 0xCA62C1D6;
		}
		t = WS_ROL(a, 5) + f + e + k + w[i];
		e = d;
		d = c;
		c = WS_ROL(b, 30);
		b = a;
		a = t;
	}
	h[0] += a;
	h[1] += b;
	h[2] += c;
	h[3] += d;
	h[4] += e;
}

static void ws_sha1(const unsigned char *data, size_t len, unsigned char out[20])
{
	uint32_t h[5] = { 0x67452301, 0xEFCDAB89, 0x98BADCFE, 0x10325476, 0xC3D2E1F0 };
	unsigned char pad[128] = { 0 };
	uint64_t bits = (uint64_t)len * 8;
	size_t full = len / 64 * 64;
	size_t rem = len - full;
	size_t pad_len = (rem < 56) ? 64 : 128;
	size_t i;

	for (i = 0; i < full; i += 64)
		ws_sha1_block(h, data + i);

	memcpy(pad, data + full, rem);
	pad[rem] = 0x80;
	for (i = 0; i < 8; i++)
		pad[pad_len - 1 - i] = (unsigned char)(bits >> (8 * i));
	ws_sha1_block(h, pad);
	if (pad_len == 128)
		ws_sha1_block(h, pad + 64);

	for (i = 0; i < 5; i++) {
		out[i * 4] = (unsigned char)(h[i] >> 24);
		out[i * 4 + 1] = (unsigned char)(h[i] >> 16);
		out[i * 4 + 2] = (unsigned char)(h[i] >> 8);
		out[i * 4 + 3] = (unsigned char)h[i];
	}
}

static void ws_base64(const unsigned char *in, size_t len, char *out)
{
	static const char tbl[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
	size_t i, o = 0;

	for (i = 0; i + 2 < len; i += 3) {
		out[o++] = tbl[in[i] >> 2];
		out[o++] = tbl[((in[i] & 0x03) << 4) | (in[i + 1] >> 4)];
		out[o++] = tbl[((in[i + 1] & 0x0F) << 2) | (in[i + 2] >> 6)];
		out[o++] = tbl[in[i + 2] & 0x3F];
	}
	if (len - i == 1) {
		out[o++] = tbl[in[i] >> 2];
		out[o++] = tbl[(in[i] & 0x03) << 4];
		out[o++] = '=';
		out[o++] = '=';
	} else if (len - i == 2) {
		out[o++] = tbl[in[i] >> 2];
		out[o++] = tbl[((in[i] & 0x03) << 4) | (in[i + 1] >> 4)];
		out[o++] = tbl[(in[i + 1] & 0x0F) << 2];
		out[o++] = '=';
	}
	out[o] = '\0';
}

static bool ws_header_value(const char *buf, const char *name, char *out, size_t out_size)
{
	const char *end = strstr(buf, "\r\n\r\n");
	const char *p = strstr(buf, "\r\n");
	size_t name_len = strlen(name);

	while (p != NULL && end != NULL && p < end) {
		p += 2;
		if (!strncasecmp(p, name, name_len) && p[name_len] == ':') {
			const char *v = p + name_len + 1;
			const char *eol = strstr(v, "\r\n");
			size_t v_len;

			while (*v == ' ' || *v == '\t')
				v++;
			v_len = (eol != NULL && eol > v) ? (size_t)(eol - v) : 0;
			while (v_len > 0 && (v[v_len - 1] == ' ' || v[v_len - 1] == '\t'))
				v_len--;
			if (v_len == 0 || v_len >= out_size)
				return false;
			memcpy(out, v, v_len);
			out[v_len] = '\0';
			return true;
		}
		p = strstr(p, "\r\n");
	}

	return false;
}

/* Caller holds g_ws_mutex. A stuck client is shut down instead of blocking others. */
static int ws_send_frame(int fd, int opcode, const char *data, size_t len)
{
	unsigned char *frame;
	size_t hdr_len = (len < 126) ? 2 : (len <= 0xFFFF ? 4 : 10);
	size_t total = hdr_len + len;
	size_t off = 0;
	size_t i;

	frame = malloc(total);
	if (frame == NULL)
		return ZT_RC_FAIL;

	frame[0] = (unsigned char)(0x80 | opcode);
	if (len < 126) {
		frame[1] = (unsigned char)len;
	} else if (len <= 0xFFFF) {
		frame[1] = 126;
		frame[2] = (unsigned char)(len >> 8);
		frame[3] = (unsigned char)len;
	} else {
		frame[1] = 127;
		for (i = 0; i < 8; i++)
			frame[2 + i] = (unsigned char)((uint64_t)len >> (56 - 8 * i));
	}
	if (len > 0)
		memcpy(frame + hdr_len, data, len);

	while (off < total) {
		ssize_t n = send(fd, frame + off, total - off, MSG_NOSIGNAL | MSG_DONTWAIT);

		if (n > 0) {
			off += (size_t)n;
			continue;
		}
		if (n < 0 && errno == EINTR)
			continue;
		if (n < 0 && (errno == EAGAIN || errno == EWOULDBLOCK)) {
			struct pollfd pfd = { .fd = fd, .events = POLLOUT };

			if (poll(&pfd, 1, WS_SEND_TIMEOUT_MS) > 0)
				continue;
		}
		LOG_MSG("[ws] FD=%d send fail, shutting down\n", fd);
		shutdown(fd, SHUT_RDWR);
		free(frame);
		return ZT_RC_SOCKET;
	}

	free(frame);
	return ZT_RC_OK;
}

static bool ws_conn_has_room(const ws_conn_t *conn, const char *room_id)
{
	int i;

	for (i = 0; i < conn->room_count; i++) {
		if (!strcmp(conn->rooms[i], room_id))
			return true;
	}
	return false;
}

static void ws_conn_add_room(ws_conn_t *conn, const char *room_id)
{
	if (room_id[0] == '\0' || ws_conn_has_room(conn, room_id))
		return;
	if (conn->room_count >= WS_ROOMS_MAX) {
		LOG_MSG("[ws] user=%s room limit reached, skip %s\n", conn->user_id, room_id);
		return;
	}
	snprintf(conn->rooms[conn->room_count++], ROOM_ID_MAX_LEN, "%s", room_id);
}

/* Pub/Sub listener thread: must not touch the main Redis context. */
static void ws_on_pubsub(const char *channel, size_t channel_len, const char *message,
			 size_t message_len, void *userdata)
{
	size_t room_prefix = strlen(ROOM_CHANNEL_PREFIX);
	size_t user_prefix = strlen(USER_CHANNEL_PREFIX);
	char target[ROOM_ID_MAX_LEN];
	char room_id[ROOM_ID_MAX_LEN] = { 0 };
	bool is_room;
	size_t prefix, id_len;
	int fd, delivered = 0, matched = 0;

	(void)userdata;

	if (channel_len > room_prefix && !strncmp(channel, ROOM_CHANNEL_PREFIX, room_prefix)) {
		is_room = true;
		prefix = room_prefix;
	} else if (channel_len > user_prefix && !strncmp(channel, USER_CHANNEL_PREFIX, user_prefix)) {
		is_room = false;
		prefix = user_prefix;
	} else {
		return;
	}

	id_len = channel_len - prefix;
	if (id_len >= sizeof(target))
		return;
	memcpy(target, channel + prefix, id_len);
	target[id_len] = '\0';

	if (!is_room)
		(void)msg_copy_json_string_field(message, ROOM_ID_KEY, room_id, sizeof(room_id));

	pthread_mutex_lock(&g_ws_mutex);
	for (fd = 0; fd < MAX_CLIENTS; fd++) {
		ws_conn_t *conn = &g_ws[fd];

		if (!conn->active)
			continue;
		if (is_room) {
			if (!ws_conn_has_room(conn, target))
				continue;
		} else {
			if (strcmp(conn->user_id, target) != 0)
				continue;
			ws_conn_add_room(conn, room_id);
			matched++;
		}
		if (ws_send_frame(fd, WS_OP_TEXT, message, message_len) == ZT_RC_OK)
			delivered++;
	}
	/* Queued under g_ws_mutex so it stays ordered with ws_conn_close's unsubscribe. */
	if (matched > 0 && room_id[0] != '\0')
		(void)redis_sub_room(room_id, strlen(room_id));
	pthread_mutex_unlock(&g_ws_mutex);

	LOG_MSG("[pubsub] RECV channel=%.*s len=%zu delivered=%d\n", (int)channel_len, channel,
		 message_len, delivered);
}

/* Caller holds g_ws_mutex. */
static bool ws_user_in_use(const char *user_id)
{
	int fd;

	for (fd = 0; fd < MAX_CLIENTS; fd++) {
		if (g_ws[fd].active && !strcmp(g_ws[fd].user_id, user_id))
			return true;
	}
	return false;
}

/* Caller holds g_ws_mutex. */
static bool ws_room_in_use(const char *room_id)
{
	int fd;

	for (fd = 0; fd < MAX_CLIENTS; fd++) {
		if (g_ws[fd].active && ws_conn_has_room(&g_ws[fd], room_id))
			return true;
	}
	return false;
}

static void ws_load_rooms(ws_conn_t *conn)
{
	redisContext *ctx = redis_get_ctx();
	redisReply *reply;
	char key[KEY_MAX_LEN];
	size_t i;

	if (ctx == NULL)
		return;

	snprintf(key, sizeof(key), USER_ROOMS_KEY_FMT, conn->user_id);
	reply = redis_cmd("SMEMBERS %s", key);
	if (reply != NULL && reply->type == REDIS_REPLY_ARRAY) {
		for (i = 0; i < reply->elements; i++) {
			redisReply *e = reply->element[i];

			if (ZT_REPLY_IS_STR(e) && e->len < ROOM_ID_MAX_LEN)
				ws_conn_add_room(conn, e->str);
		}
	}
	if (reply)
		freeReplyObject(reply);
}

int ws_handshake(int fd, const char *buf, req_t *request)
{
	char key[WS_KEY_MAX_LEN + sizeof(WS_GUID)];
	char upgrade[32];
	char session[SESSION_TOKEN_SIZE + 1] = { 0 };
	unsigned char digest[20];
	char accept[32];
	char wire[256];
	ws_conn_t *conn;
	int i, n, rc;

	if (fd < 0 || fd >= MAX_CLIENTS || buf == NULL || request == NULL)
		return ZT_RC_ARG_INVALID;

	if (strcmp(request->str_method, "GET") != 0 ||
	    !ws_header_value(buf, "Upgrade", upgrade, sizeof(upgrade)) ||
	    strcasecmp(upgrade, "websocket") != 0 ||
	    !ws_header_value(buf, "Sec-WebSocket-Key", key, WS_KEY_MAX_LEN))
		return hdl_send_error(fd, HTTP_BAD_REQUEST, ZT_ERR_INVALID_PARAMS);

	conn = calloc(1, sizeof(*conn));
	if (conn == NULL)
		return hdl_send_error(fd, HTTP_INTERNAL_SERVER_ERROR, ZT_ERR_SERVER_ERROR);

	if (msg_query_value(request->str_uri, "session_id", session, sizeof(session)) != ZT_RC_OK) {
		free(conn);
		return hdl_send_error(fd, HTTP_UNAUTHORIZED, ZT_ERR_INVALID_SESSION);
	}
	rc = session_get_user(session, conn->user_id, sizeof(conn->user_id));
	if (rc != ZT_RC_OK) {
		free(conn);
		return hdl_send_error(fd, (rc == ZT_RC_FAIL) ? HTTP_UNAUTHORIZED : HTTP_INTERNAL_SERVER_ERROR,
				      (rc == ZT_RC_FAIL) ? ZT_ERR_INVALID_SESSION : ZT_ERR_SERVER_ERROR);
	}
	ws_load_rooms(conn);

	strcat(key, WS_GUID);
	ws_sha1((const unsigned char *)key, strlen(key), digest);
	ws_base64(digest, sizeof(digest), accept);

	n = snprintf(wire, sizeof(wire),
		     "HTTP/1.1 101 Switching Protocols\r\nUpgrade: websocket\r\n"
		     "Connection: Upgrade\r\nSec-WebSocket-Accept: %s\r\n\r\n",
		     accept);
	if (hdl_send_all(fd, wire, (size_t)n) != ZT_RC_OK) {
		free(conn);
		return ZT_RC_SOCKET;
	}

	if (!g_ws_handler_set) {
		redis_pubsub_set_message_handler(ws_on_pubsub, NULL);
		g_ws_handler_set = true;
	}

	/* Activate and subscribe under one lock so a concurrent close cannot unsubscribe after us. */
	conn->active = true;
	pthread_mutex_lock(&g_ws_mutex);
	g_ws[fd] = *conn;
	(void)redis_sub_user(conn->user_id, strlen(conn->user_id));
	for (i = 0; i < conn->room_count; i++)
		(void)redis_sub_room(conn->rooms[i], strlen(conn->rooms[i]));
	pthread_mutex_unlock(&g_ws_mutex);

	LOG_MSG("[ws] FD=%d open user=%s rooms=%d\n", fd, conn->user_id, conn->room_count);
	free(conn);
	return ZT_RC_OK;
}

bool ws_is_active(int fd)
{
	return fd >= 0 && fd < MAX_CLIENTS && g_ws[fd].active;
}

void ws_conn_close(int fd)
{
	if (fd < 0 || fd >= MAX_CLIENTS)
		return;

	pthread_mutex_lock(&g_ws_mutex);
	if (g_ws[fd].active) {
		ws_conn_t old = g_ws[fd];
		int i;

		LOG_MSG("[ws] FD=%d closed user=%s\n", fd, old.user_id);
		memset(&g_ws[fd], 0, sizeof(g_ws[fd]));

		/* Drop channels no other local connection still needs. */
		if (!ws_user_in_use(old.user_id))
			(void)redis_unsub_user(old.user_id, strlen(old.user_id));
		for (i = 0; i < old.room_count; i++) {
			if (!ws_room_in_use(old.rooms[i]))
				(void)redis_unsub_room(old.rooms[i], strlen(old.rooms[i]));
		}
	} else {
		memset(&g_ws[fd], 0, sizeof(g_ws[fd]));
	}
	pthread_mutex_unlock(&g_ws_mutex);
}

int ws_on_data(int fd, char *buf, size_t *len)
{
	while (*len >= 2) {
		unsigned char *p = (unsigned char *)buf;
		int opcode = p[0] & 0x0F;
		bool masked = (p[1] & 0x80) != 0;
		uint64_t payload_len = p[1] & 0x7F;
		size_t hdr_len = 2;
		size_t total, i;
		unsigned char *mask, *data;

		if (payload_len == 126) {
			if (*len < 4)
				return ZT_RC_OK;
			payload_len = (uint64_t)p[2] << 8 | p[3];
			hdr_len = 4;
		} else if (payload_len == 127) {
			if (*len < 10)
				return ZT_RC_OK;
			payload_len = 0;
			for (i = 0; i < 8; i++)
				payload_len = payload_len << 8 | p[2 + i];
			hdr_len = 10;
		}

		if (!masked || payload_len > WS_FRAME_MAX_LEN) {
			LOG_MSG("[ws] FD=%d invalid frame (masked=%d len=%llu)\n", fd, masked,
				(unsigned long long)payload_len);
			return ZT_RC_FAIL;
		}

		total = hdr_len + 4 + (size_t)payload_len;
		if (*len < total)
			return ZT_RC_OK; /* incomplete */

		mask = p + hdr_len;
		data = mask + 4;
		for (i = 0; i < payload_len; i++)
			data[i] ^= mask[i % 4];

		if (opcode == WS_OP_CLOSE) {
			pthread_mutex_lock(&g_ws_mutex);
			(void)ws_send_frame(fd, WS_OP_CLOSE, (const char *)data,
					    payload_len >= 2 ? 2 : 0);
			pthread_mutex_unlock(&g_ws_mutex);
			return ZT_RC_FAIL;
		}
		if (opcode == WS_OP_PING) {
			pthread_mutex_lock(&g_ws_mutex);
			(void)ws_send_frame(fd, WS_OP_PONG, (const char *)data, (size_t)payload_len);
			pthread_mutex_unlock(&g_ws_mutex);
		}
		/* Text/binary from clients is ignored: messages go through POST /room/message. */

		memmove(buf, buf + total, *len - total);
		*len -= total;
	}

	return ZT_RC_OK;
}

void ws_ping_tick(void)
{
	static time_t last_ping;
	struct timespec now;
	int fd;

	if (clock_gettime(CLOCK_MONOTONIC, &now) != 0)
		return;
	if (last_ping != 0 && now.tv_sec - last_ping < WS_PING_INTERVAL_SEC)
		return;
	last_ping = now.tv_sec;

	/* A failed send shuts the socket down; the event loop then closes it. */
	pthread_mutex_lock(&g_ws_mutex);
	for (fd = 0; fd < MAX_CLIENTS; fd++) {
		if (g_ws[fd].active)
			(void)ws_send_frame(fd, WS_OP_PING, NULL, 0);
	}
	pthread_mutex_unlock(&g_ws_mutex);
}

void ws_notify_user(const char *user_id, const char *type, const char *room_id, const char *from)
{
	redisContext *ctx = redis_get_ctx();
	redisReply *reply;
	char channel[KEY_MAX_LEN];
	char payload[256];

	if (ctx == NULL || user_id == NULL || user_id[0] == '\0' || type == NULL ||
	    room_id == NULL || from == NULL)
		return;

	snprintf(channel, sizeof(channel), "%s%s", USER_CHANNEL_PREFIX, user_id);
	snprintf(payload, sizeof(payload), "{\"type\":\"%s\",\"room_id\":\"%s\",\"from\":\"%s\"}",
		 type, room_id, from);

	reply = redis_cmd("PUBLISH %s %s", channel, payload);
	if (reply == NULL || reply->type == REDIS_REPLY_ERROR)
		LOG_MSG("[ws] notify fail: channel=%s\n", channel);
	else if (reply->type == REDIS_REPLY_INTEGER)
		LOG_MSG("[pubsub] PUB channel=%s receivers=%lld type=%s room=%s\n", channel,
			 reply->integer, type, room_id);
	if (reply)
		freeReplyObject(reply);
}

void ws_notify_members(const char *members, const char *type, const char *room_id,
		       const char *from)
{
	char list[ROOM_MEMBERS_MAX_LEN];
	char *saveptr = NULL;
	char *token;

	if (members == NULL)
		return;

	snprintf(list, sizeof(list), "%s", members);
	for (token = strtok_r(list, ",", &saveptr); token != NULL;
	     token = strtok_r(NULL, ",", &saveptr)) {
		while (*token == ' ')
			token++;
		token[strcspn(token, " ")] = '\0';
		if (token[0] != '\0')
			ws_notify_user(token, type, room_id, from);
	}
}
