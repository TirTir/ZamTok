# Architecture

> Language: English only.
> Scope: whole-project facts shared by every component. Per-component details live in the 5 bank files; README.md ("구조", "API", "배포") is pointed to, not copied.

## Request Path
1. Browser -> `data3-web` `/api/<path>` -> nginx strips `/api` -> `data3-server` `/<path>`.
2. Server accepts both `/api/<path>` and `/<path>`, so it also works standalone (local run with `ZT_WEB_ROOT`).
3. Realtime: browser opens `/api/ws?session_id=`; the server subscribes Redis `room:<id>` / `user:<id>` per WS connection and pushes events.
4. A message is stored in Redis, then `PUBLISH room:<room_id>`; every server replica holding a WS for a member pushes it. Fan-out does not depend on which replica got the HTTP request (multi-replica not yet tested; chart default `server.replica: 1`).

## Cross-Component Facts
- **Auth**: one `session_id` token (Redis `session:<token>`, 24h TTL renewed per request), not access/refresh. Passwords hashed with libxcrypt yescrypt; SERVER links `-lcrypt` and the base image must install libxcrypt (`BASE_TAG` 0.2.0). Verified 2026-12-09.
- **Friends**: mutual; one atomic Redis script writes both directions. Verified 2026-12-09.
- **Open spec items**: access/refresh token split and ConfigMap-driven token TTL are future work (README), not implemented.
- **Out of scope**: `prototype/csharp/` (archived WinForms prototype, not built or deployed).
