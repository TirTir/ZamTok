#include "zt_inc.h"

#include <ctype.h>

static bool friend_mdn_ok(const char *mdn)
{
	size_t i, len = strlen(mdn);

	if (len == 0 || len >= MDN_MAX_LEN)
		return false;
	for (i = 0; i < len; i++) {
		if (!isdigit((unsigned char)mdn[i]))
			return false;
	}
	return true;
}

/* 1: found, 0: not found, <0: error */
static int friend_user_by_mdn(const char *mdn, char *user_id, size_t size)
{
	redisContext *ctx = redis_get_ctx();
	redisReply *reply;
	char key[KEY_MAX_LEN];
	int rc = -1;

	if (ctx == NULL)
		return -1;

	snprintf(key, sizeof(key), MDN_KEY_FMT, mdn);
	reply = redis_cmd("GET %s", key);
	if (reply == NULL)
		return -1;

	if (reply->type == REDIS_REPLY_NIL) {
		rc = 0;
	} else if (ZT_REPLY_IS_STR(reply) && reply->len > 0 && reply->len < size) {
		memcpy(user_id, reply->str, reply->len);
		user_id[reply->len] = '\0';
		rc = 1;
	}
	freeReplyObject(reply);
	return rc;
}

static int friend_resolve(const char *session, const char *mdn, char *me, size_t me_size,
			  user_t *target, int *status, zt_err_code_t *err)
{
	char target_id[USER_ID_MAX_LEN];
	int rc;

	if (!friend_mdn_ok(mdn)) {
		*status = HTTP_BAD_REQUEST;
		*err = ZT_ERR_INVALID_PARAMS;
		return ZT_RC_FAIL;
	}

	rc = session_get_user(session, me, me_size);
	if (rc != ZT_RC_OK) {
		*status = (rc == ZT_RC_FAIL) ? HTTP_UNAUTHORIZED : HTTP_INTERNAL_SERVER_ERROR;
		*err = (rc == ZT_RC_FAIL) ? ZT_ERR_INVALID_SESSION : ZT_ERR_SERVER_ERROR;
		return ZT_RC_FAIL;
	}

	rc = friend_user_by_mdn(mdn, target_id, sizeof(target_id));
	if (rc <= 0) {
		*status = (rc == 0) ? HTTP_NOT_FOUND : HTTP_INTERNAL_SERVER_ERROR;
		*err = (rc == 0) ? ZT_ERR_USER_NOT_FOUND : ZT_ERR_SERVER_ERROR;
		return ZT_RC_FAIL;
	}

	if (redis_user_get(target_id, target, NULL, 0) != ZT_RC_OK) {
		*status = HTTP_NOT_FOUND;
		*err = ZT_ERR_USER_NOT_FOUND;
		return ZT_RC_FAIL;
	}

	return ZT_RC_OK;
}

/* GET /user?mdn=&session_id= */
int http_find_user(int sock_fd, const char *buf, req_t *request)
{
	char session[SESSION_TOKEN_SIZE + 1] = { 0 };
	char mdn[MDN_MAX_LEN] = { 0 };
	char me[USER_ID_MAX_LEN] = { 0 };
	char data_json[256];
	user_t target;
	int status = HTTP_BAD_REQUEST;
	zt_err_code_t err = ZT_ERR_INVALID_PARAMS;
	bool is_me;
	int is_friend;

	(void)buf;

	if (sock_fd < 0 || request == NULL)
		return ZT_RC_ARG_INVALID;

	if (redis_get_ctx() == NULL)
		return msg_respond(sock_fd, request, HTTP_INTERNAL_SERVER_ERROR, ZT_ERR_SERVER_ERROR, NULL);

	if (msg_query_value(request->str_uri, "session_id", session, sizeof(session)) != ZT_RC_OK ||
	    msg_query_value(request->str_uri, "mdn", mdn, sizeof(mdn)) != ZT_RC_OK)
		return msg_respond(sock_fd, request, HTTP_BAD_REQUEST, ZT_ERR_INVALID_PARAMS, NULL);

	if (friend_resolve(session, mdn, me, sizeof(me), &target, &status, &err) != ZT_RC_OK)
		return msg_respond(sock_fd, request, status, err, NULL);

	is_me = !strcmp(me, target.user_id);
	is_friend = is_me ? 0 : redis_user_is_friend(me, target.user_id);
	if (is_friend < 0)
		return msg_respond(sock_fd, request, HTTP_INTERNAL_SERVER_ERROR, ZT_ERR_SERVER_ERROR, NULL);

	snprintf(data_json, sizeof(data_json), FIND_USER_DATA_FMT, target.user_id, target.name,
		 target.mdn, is_friend ? "true" : "false", is_me ? "true" : "false");
	return msg_respond(sock_fd, request, HTTP_OK, ZT_ERR_SUCCESS, data_json);
}

/* POST /friend {"session_id","mdn"}: adds both directions. */
int http_add_friend(int sock_fd, const char *buf, req_t *request)
{
	char session[SESSION_TOKEN_SIZE + 1] = { 0 };
	char mdn[MDN_MAX_LEN] = { 0 };
	char me[USER_ID_MAX_LEN] = { 0 };
	char key[KEY_MAX_LEN];
	char target_key[KEY_MAX_LEN];
	char data_json[256];
	redisReply *reply;
	user_t target;
	const char *body;
	int status = HTTP_BAD_REQUEST;
	zt_err_code_t err = ZT_ERR_INVALID_PARAMS;
	int is_friend;

	if (sock_fd < 0 || buf == NULL || request == NULL)
		return ZT_RC_ARG_INVALID;

	if (redis_get_ctx() == NULL)
		return msg_respond(sock_fd, request, HTTP_INTERNAL_SERVER_ERROR, ZT_ERR_SERVER_ERROR, NULL);

	body = strstr(buf, "\r\n\r\n");
	body = body ? body + 4 : buf;

	if (msg_copy_json_string_field(body, SESSION_ID_KEY, session, sizeof(session)) != ZT_RC_OK ||
	    msg_copy_json_string_field(body, MDN_KEY, mdn, sizeof(mdn)) != ZT_RC_OK)
		return msg_respond(sock_fd, request, HTTP_BAD_REQUEST, ZT_ERR_INVALID_PARAMS, NULL);

	if (friend_resolve(session, mdn, me, sizeof(me), &target, &status, &err) != ZT_RC_OK)
		return msg_respond(sock_fd, request, status, err, NULL);

	if (!strcmp(me, target.user_id))
		return msg_respond(sock_fd, request, HTTP_BAD_REQUEST, ZT_ERR_SELF_FRIEND, NULL);

	is_friend = redis_user_is_friend(me, target.user_id);
	if (is_friend < 0)
		return msg_respond(sock_fd, request, HTTP_INTERNAL_SERVER_ERROR, ZT_ERR_SERVER_ERROR, NULL);
	if (is_friend)
		return msg_respond(sock_fd, request, HTTP_CONFLICT, ZT_ERR_ALREADY_FRIEND, NULL);

	/* Friendship is mutual: add both directions in one atomic script. */
	snprintf(key, sizeof(key), FRIEND_KEY_FMT, me);
	snprintf(target_key, sizeof(target_key), FRIEND_KEY_FMT, target.user_id);
	reply = redis_cmd(REDIS_FRIEND_ADD_MUTUAL_CMD, REDIS_FRIEND_ADD_MUTUAL_LUA, key, target_key,
			  target.user_id, me);
	if (reply == NULL || reply->type == REDIS_REPLY_ERROR) {
		if (reply)
			freeReplyObject(reply);
		return msg_respond(sock_fd, request, HTTP_INTERNAL_SERVER_ERROR, ZT_ERR_SERVER_ERROR, NULL);
	}
	freeReplyObject(reply);

	LOG_MSG("[friend] add: %s <-> %s\n", me, target.user_id);
	/* Both sides reload their friend list; target also gets a notice. */
	ws_notify_user(me, WS_EVT_FRIEND, "", me);
	ws_notify_user(target.user_id, WS_EVT_FRIEND, "", me);
	snprintf(data_json, sizeof(data_json), LIST_FRIENDS_DATA_FMT, target.user_id, target.name,
		 target.mdn);
	return msg_respond(sock_fd, request, HTTP_OK, ZT_ERR_SUCCESS, data_json);
}
