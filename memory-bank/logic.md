# Logic

> Language: English only.
> Scope: why the system behaves as it does, and what breaks if it is changed. Grouped by component.
> Name entry functions; do not describe code line by line.

## SERVER

### Flows

#### Login (entry: `http_login()`)
1. Look up the user and its stored hash; unknown user and wrong password return the same `INVALID_CREDENTIALS`.
2. Verify with `pwd_verify()`; a legacy plaintext match is rehashed in place (`http_upgrade_pwd()`).
3. `session_create()` stores `session:<token>` with a 24h TTL; the response carries `session_id`.

#### Send message (entry: `http_send_message()`)
1. Resolve the session to a user and check room membership.
2. Store first (`INCR` seq, `LPUSH`, `LTRIM` to 200), then `PUBLISH room:<id>`.
3. Every WS connection of a member receives it through the Pub/Sub listener, including the sender.

#### WebSocket lifecycle (entry: `ws_handshake()`)
1. Session check, load the user's rooms, send 101.
2. Under `g_ws_mutex`: mark active and queue `SUBSCRIBE` for `user:<id>` and each `room:<id>`.
3. A `user:<id>` event carrying a `room_id` adds that room to the connection and subscribes it (new room or invite without reconnect).
4. On close, unsubscribe only channels no other local connection needs.
5. `socket_event_loop()` wakes at least every 1s; `ws_ping_tick()` pings every active connection each 30s.

### Key Decisions
- **Hash with yescrypt via libxcrypt**: salted, no extra dependency beyond a base-image package. Rejected: OpenSSL (README spec mentioned `-lcrypto`, but code never used it). Applies to user and room passwords.
- **Rehash legacy plaintext on success**: no migration job, old accounts keep working. A value counts as a hash only with the `$y$` prefix, because the Rocky 9 libxcrypt (4.4.18) accepts any two characters as a DES salt, so `checksalt` alone misclassified plaintext. Found 2026-12-09 in the builder image.
- **Dummy hash for unknown users** (`pwd_burn()`): about 11 ms, so response time does not reveal which ids exist.
- **Single session token** (`getrandom`, 24h, renewed per lookup) instead of access/refresh tokens from the README spec.
- **Friends are mutual**, added by one Lua script so both sets change together (`869e15b`). README now says so.
- **Server-side WS ping every 30s**: an outer proxy dropped idle sockets at about 60s. Rejected: client-side keepalive (browsers cannot send ping frames).
- **Separate Redis connection for Pub/Sub** with its own reconnect thread; the main command context reconnects lazily per request.

### Invariants and Gotchas
- **Pub/Sub handler runs on the listener thread**: it must not use the main Redis context and must not block (`redis_message_handler_t` in `zt_redis.h`).
- **`g_ws_mutex` ordering**: subscribe is queued under the same lock as the connection state so a concurrent close cannot unsubscribe after a new open.
- **`ws_send_frame` is non-blocking with a 200 ms wait**: a stuck client is shut down, never allowed to stall others; the event loop then closes it.
- **Password buffers are 16 bytes** (`PASSWORD_MAX_LEN`); stored hashes are about 73 bytes and travel in separate `PWD_HASH_MAX_LEN` buffers. `redis_*_get()` never fills `password`.
- **`redis_user_save()` and `redis_room_save()` take the hash**: passing plaintext would store it unhashed.
- **Log routing is by line tag** (`log_classify()` in `zt_logfile.c`): `[redis]`/`[pubsub]` go to `redis/`, `[chat]` goes to `chat/` with the tag stripped, the rest to `server/`. A multi-line block must carry the tag on every line and be written in one `LOG_MSG` call (`msg_log_chat()`); `LOG_*` macros lock stdout so threads do not interleave a timestamp and its text.
- **Logs mask `password` and `session_id`** by key name; a new secret field needs an entry in `g_log_secret_keys[]`.
- **`MAX_CLIENTS` 100** is both the fd limit for connection slots and the size of the WS table.
- **Single-threaded handlers**: a slow Redis call (2 s timeout) stalls all requests.

## deploy

### Key Decisions
- **Redis `--appendfsync no --save ""`** (`a591e1f`): Ceph RBD fsync stalled the Redis main thread for seconds on tiny data. Rejected for now: moving the PVC to `openebs-hostpath` (needs StatefulSet and PVC recreation; storageClass is immutable). Constraint: root cause (slow Ceph) was not confirmed with `ceph status`.
