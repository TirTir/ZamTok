#ifndef _ZT_REDIS_H_
#define _ZT_REDIS_H_

#define USER_KEY_FMT "user:%s"
#define MDN_KEY_FMT "mdn:%s"
#define ROOM_KEY_FMT "room:%s"
#define ROOM_KEY_PATTERN "room:*"
#define FRIEND_KEY_FMT "friends:%s"
/* hiredis splits the format on spaces, so the Lua script goes in as one %s argument. */
#define REDIS_FRIEND_ADD_MUTUAL_LUA \
	"redis.call('SADD',KEYS[1],ARGV[1]) redis.call('SADD',KEYS[2],ARGV[2]) return 1"
#define REDIS_FRIEND_ADD_MUTUAL_CMD "EVAL %s 2 %s %s %s %s"
#define ROOM_MEMBERS_KEY_FMT "room_members:%s"
#define USER_ROOMS_KEY_FMT "user_rooms:%s"

#define KEY_MAX_LEN 128
#define CREATED_MAX_LEN 32

#define REDIS_TIMEOUT_SEC 2
#define REDIS_RETRY_SEC 1

int redis_connect(const char *str_host, int i_port);
void redis_disconnect(void);

/* pwd_hash is stored instead of user->password. */
int redis_user_save(const user_t *user, const char *pwd_hash);
int redis_user_exists(const char *user_id);
int redis_mdn_exists(const char *mdn);
/* pwd_out may be NULL; out_user->password is never filled. */
int redis_user_get(const char *user_id, user_t *out_user, char *pwd_out, size_t pwd_size);
int redis_user_set_pwd(const char *user_id, const char *pwd_hash);
int redis_friend_list(const char *user_id, friend_t *out_friends, size_t max_friends);
int redis_user_is_friend(const char *user_id, const char *friend_id);

int redis_room_save(const room_t *room, const char *pwd_hash);
int redis_room_get(const char *room_id, room_t *out_room, char *pwd_out, size_t pwd_size);
int redis_room_set_pwd(const char *room_id, const char *pwd_hash);
int redis_room_list(room_t *out_rooms, size_t max_rooms);
int redis_room_invite(const char *room_id, const char *user_id, const char *members);

redisContext *redis_get_ctx(void);
redisReply *redis_cmd(const char *fmt, ...);

int redis_sub_user(const char *user_id, size_t len);
int redis_sub_room(const char *room_id, size_t len);
int redis_unsub_user(const char *user_id, size_t len);
int redis_unsub_room(const char *room_id, size_t len);

typedef void (*redis_message_handler_t)(const char *channel, size_t channel_len,
					const char *message, size_t message_len, void *userdata);
/* handler runs on the Pub/Sub receiver thread, so it must not block for long. */
void redis_pubsub_set_message_handler(redis_message_handler_t handler, void *userdata);

/* zt_redis.c manages it with the same lifetime as the regular Redis connection. */
int redis_pubsub_init(const char *host, int port);
void redis_pubsub_deinit(void);

#define REDIS_USER_SAVE_CMD "HSET %s name %s pwd %s mdn %s created_at %s"
#define REDIS_USER_GET_CMD "HMGET %s pwd name mdn"
#define REDIS_MDN_SAVE_CMD "SET %s %s"
#define REDIS_EXISTS_CMD "EXISTS %s"
#define REDIS_ROOM_SAVE_CMD "HSET %s pwd %s created_at %s user_id %s room_type %s members %s channel_id %s"
#define REDIS_ROOM_GET_CMD "HMGET %s pwd user_id room_type members channel_id"
#define REDIS_ROOM_LIST_CMD "SCAN %s MATCH " ROOM_KEY_PATTERN " COUNT 50"
#define REDIS_ROOM_MEMBER_ADD_CMD "SADD %s %s"
#define REDIS_USER_ROOM_ADD_CMD "SADD %s %s"
#define REDIS_FRIEND_LIST_CMD "SMEMBERS %s"
#define REDIS_IS_FRIEND_CMD "SISMEMBER %s %s"

#define USER_CHANNEL_PREFIX "user:"
#define ROOM_CHANNEL_PREFIX "room:"

#endif
