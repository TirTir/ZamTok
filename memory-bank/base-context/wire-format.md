# Wire Format (shared)

> Language: English only.
> Scope: contracts shared by SERVER, CLIENT and WEB that no single unit enforces.
> Route list: README.md "API". WS event table: docs/README.md "실시간 수신".

## Shared Headers (`src/common/`)
| Header | Used by | Holds |
|---|---|---|
| `zt_chat.h` | SERVER, CLIENT | Field length limits, `user_t` / `room_t` / `friend_t`, CLIENT request prototypes |
| `zt_log_fmt.h`, `zt_log_ts.h` | SERVER, CLIENT | Timestamped stdout log helpers |

## Contracts
- **Field limits**: `user_id`, `name`, `password`, `mdn`, `session_id` are 16-byte buffers (15 chars + NUL); message text 256; room id 64. Changing a limit in `zt_chat.h` changes both binaries, but WEB has no matching client-side limit -- check server validation and the UI together.
- **CLIENT protocol**: CLIENT sends the same HTTP/JSON requests as the browser (raw sockets, hand-built JSON); it is not a separate binary protocol. API changes must be mirrored in `src/CLIENT/zt_chat.c`.
- **Path prefix**: clients behind nginx use `/api/...`; direct clients (CLIENT, local run) may use bare paths. Server must keep accepting both.
- **Auth**: `session_id` travels as a query parameter or JSON field, not an `Authorization` header.
- **WebSocket**: server sends a ping every 30s; browsers answer automatically. Events are JSON with `type` in {`message`, `invite`, `room`, `friend`}. A sender also receives its own `message` via Pub/Sub; WEB relies on this to render sent messages.
