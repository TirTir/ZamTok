# Interfaces

> Language: English only.
> Scope: who each component talks to, and the facts about each link that the code does not show.
> Do not copy request/response bodies or structs -- name the handler or header.
> Route list: README.md "API". WS event table: docs/README.md "실시간 수신".

## SERVER

### Peers
| Dir | Peer | Channel | Purpose (one phrase) | Defined in |
|-----|------|---------|----------------------|------------|
| in | WEB (nginx `data3-web`) | HTTP REST + WS | `/api/<path>` proxied with `/api` stripped | `g_routes[]` in `zt_hdl.c`; README "API" |
| in | CLIENT | HTTP/JSON over raw sockets | same API as the browser | `src/CLIENT/zt_chat.c` |
| in | browser (direct) | HTTP | local run serves `ZT_WEB_ROOT` files | `zt_hdl.c` |
| out | Redis | TCP :6379 | storage, `PUBLISH`, scripts | `zt_redis.c`, `zt_msg.c`, `zt_ws.c` |
| out | Redis (second connection) | TCP :6379 | `SUBSCRIBE` on the listener thread | `zt_pubsub.c` |

### Redis Keys and Channels
| Key / Channel | Type | TTL / Limit | Defined in |
|---------------|------|-------------|------------|
| `user:<id>` | hash (name, pwd hash, mdn, created_at) | none | `zt_redis.h` |
| `mdn:<mdn>` | string -> user id | none | `zt_redis.h` |
| `room:<id>` | hash (pwd hash, owner, type, members, channel) | none | `zt_redis.h` |
| `room_members:<id>`, `user_rooms:<id>` | set | none | `zt_redis.h` |
| `friends:<id>` | set | none | `zt_redis.h` |
| `session:<token>` | string -> user id | 24h, renewed on lookup | `zt_session.h` |
| `room_msgs:<id>` | list, newest first | 200 entries (`ROOM_MSGS_KEEP`) | `zt_msg.h` |
| `room_msg_seq:<id>` | counter | none | `zt_msg.h` |
| Pub/Sub `room:<id>` | channel | - | `ROOM_CHANNEL_PREFIX` in `zt_redis.h` |
| Pub/Sub `user:<id>` | channel | - | `USER_CHANNEL_PREFIX` in `zt_redis.h` |

The key `room:<id>` (hash) and the channel `room:<id>` share a name but live in separate namespaces.

### Environment and Deployment
| Item | Comes from | Note |
|------|-----------|------|
| `REDIS_HOST`, `REDIS_PORT` | Helm `server.yaml` env | defaults `127.0.0.1:6379`; connect failure is not fatal |
| `ZT_WEB_ROOT` | local run only | unset in the cluster; web comes from `data3-web` |
| `ZT_LOG_DIR`, `ZT_LOG_MAX_MB`, `ZT_LOG_KEEP_DAYS` | Helm env; PVC `data3-log` at `/app/log` | README has the table and directory layout |
| port 9000 | `values.yaml` `server.port`; nginx `ZT_SERVER_ADDR` in `web.yaml` | change both together |
| Base image `zamtok-base:<BASE_TAG>` | `Dockerfile-server` ARG and `main.yml` | `0.2.0` adds libxcrypt; the two tags must match |
| runs as random non-root UID | OpenShift | `/app` is read-only; shell history goes to `/tmp` |
| Redis args `--appendonly yes --appendfsync no --save ""` | `templates/redis.yaml:33` (hardcoded) | see Contracts "Redis durability" |

## Wire Format (shared)
Contracts shared by SERVER, CLIENT and WEB that no single component enforces.

| Header (`src/common/`) | Used by | Holds |
|---|---|---|
| `zt_chat.h` | SERVER, CLIENT | Field length limits, `user_t` / `room_t` / `friend_t`, CLIENT request prototypes |
| `zt_log_fmt.h`, `zt_log_ts.h` | SERVER, CLIENT | Timestamped stdout log helpers |

- **Field limits**: `user_id`, `name`, `password`, `mdn`, `session_id` are 16-byte buffers (15 chars + NUL); message text 256; room id 64. Changing a limit in `zt_chat.h` changes both binaries, but WEB has no matching client-side limit -- check server validation and the UI together.
- **CLIENT protocol**: CLIENT sends the same HTTP/JSON requests as the browser (raw sockets, hand-built JSON); not a separate binary protocol. API changes must be mirrored in `src/CLIENT/zt_chat.c`.
- **Path prefix**: clients behind nginx use `/api/...`; direct clients (CLIENT, local run) may use bare paths. Server must keep accepting both.
- **Auth**: `session_id` travels as a query parameter or JSON field, not an `Authorization` header.
- **WebSocket**: server pings every 30s; browsers answer automatically. Events are JSON with `type` in {`message`, `invite`, `room`, `friend`}. A sender also receives its own `message` via Pub/Sub; WEB relies on this to render sent messages.

## Contracts
- **WEB / nginx**: server accepts both `/api/<path>` and `/<path>`. WS idle timeout upstream is 3600s in nginx; the server still pings every 30s because an outer proxy (OpenShift route / ingress) cut idle WS at about 60s. Source: observed 2026-12-08 in Redis logs; the outer proxy was not inspected.
- **WEB**: renders its own sent messages from the Pub/Sub echo while WS is open, so `PUBLISH room:<id>` must keep including the sender. Source: `app.js` verified 2026-12-09.
- **WEB**: friend and invite events must reach both sides (`friend`, `invite`, `room` on `user:<id>`); the UI reloads lists on them. Source: `app.js` verified 2026-12-09.
- **Redis**: message is stored before publish so history survives a failed publish. Source: comment in `http_send_message()`.
- **Redis durability**: AOF on a PVC (`rook-ceph-block`). Ceph fsync stalls made commands hit the 2s read timeout (`REDIS_TIMEOUT_SEC`) on 2026-12-08 (`aof_delayed_fsync` 16, RDB save 194s); the chart now runs `--appendfsync no --save ""` (`a591e1f`), so a crash can lose roughly the last 30s of writes.
