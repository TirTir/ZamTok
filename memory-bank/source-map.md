# Source Map

> Language: English only.
> Scope: navigation only -- where things are and what is built. One phrase per row, no behavior.
> Only SERVER is mapped so far; add CLIENT, WEB and deploy blocks as they are analyzed.

## SERVER

### In-Use Tree
- **Built from**: `SRCS` in `src/SERVER/Makefile` (14 files below).
- **Ignore**: `zt_conn.c` (unbuilt MySQL stub), `zt_queue.c/.h` (unbuilt, unused), `zt_sql.h` (unused), `ZT_hdl.o`, `example` (HTML), `tags`, `release/` (build output). `csh/.cshrc` is not compiled; Dockerfile-server copies it into the image.

### Source Files
| File | Responsibility (one phrase) | Built / Deployed by |
|------|-----------------------------|---------------------|
| `zt_main.c` | startup: env, log init, Redis connect, event loop | SRCS |
| `zt_socket.c` | listen socket, epoll loop, per-tick WS ping call | SRCS |
| `zt_ctx.c/.h` | per-connection context pool (`MAX_CLIENTS` 100) | SRCS |
| `zt_hdl.c` | request parse, route table, static files, send helpers | SRCS |
| `zt_http.c/.h` | JSON field binding, response build, auth/room handlers | SRCS |
| `zt_msg.c/.h` | message send/list, room membership checks | SRCS |
| `zt_friend.c` | user search by mdn, mutual friend add | SRCS |
| `zt_ws.c/.h` | WebSocket handshake, frames, per-connection rooms, ping | SRCS |
| `zt_pubsub.c` | Redis Pub/Sub listener thread, subscribe queue | SRCS |
| `zt_redis.c/.h` | Redis context, user/room/friend commands | SRCS |
| `zt_session.c/.h` | session token create/lookup | SRCS |
| `zt_pwd.c/.h` | yescrypt password hash and verify | SRCS |
| `zt_logfile.c` | log file writer thread, rotation, purge | SRCS |
| `zt_util.c/.h` | response/JSON body builders, JSON field parsing, error code strings | SRCS |
| `zt_common.h`, `zt_inc.h`, `zt_func.h`, `zt_log.h` | shared includes and prototypes | headers |

### Where to Look
| Topic | Start at |
|-------|----------|
| Add or change a route | `g_routes[]` in `zt_hdl.c` |
| Request/response log line, secret masking | `hdl_log_sanitize()`, `g_log_secret_keys[]` in `zt_hdl.c` |
| Login / signup | `http_login()`, `http_join()` in `zt_http.c` |
| Password hash and legacy upgrade | `pwd_verify()` in `zt_pwd.c`, `http_upgrade_pwd()` in `zt_http.c` |
| Session token | `session_create()`, `session_get_user()` in `zt_session.c` |
| Send a chat message | `http_send_message()` in `zt_msg.c` |
| Friend add (Lua, both directions) | `http_add_friend()` in `zt_friend.c`, `REDIS_FRIEND_ADD_MUTUAL_LUA` in `zt_redis.h` |
| WS handshake and frame loop | `ws_handshake()`, `ws_on_data()` in `zt_ws.c` |
| WS heartbeat | `ws_ping_tick()` in `zt_ws.c`, called from `socket_event_loop()` |
| Pub/Sub message to WS | `ws_on_pubsub()` in `zt_ws.c` |
| Subscribe / unsubscribe queue and reconnect | `redis_sub_*`, `pubsub_listener()` in `zt_pubsub.c` |
| Redis key formats and commands | `zt_redis.h`, `zt_msg.h`, `zt_session.h` |
| Daily log files, directory split | `zt_logfile.c` |
| Error codes and HTTP statuses | X-macro tables in `zt_http.h` |

### Build
- **Makefile / build file**: `src/SERVER/Makefile`; `make` -> `release/SERVER`, `make rb` moves it to `src/release/SERVER`. Flags in `src/Make.rules`.
- **Non-default flags**: `-I../common` (shared headers).
- **Linked libraries / runtime deps**: `-lpthread -lhiredis -lcrypt` (libxcrypt for `zt_pwd.c`); runtime needs `libhiredis.so`, `libcrypt.so.2`.

## deploy
- Redis container args live in `pkg/helm/zamtok/templates/redis.yaml` (hardcoded, not in `values.yaml`).
