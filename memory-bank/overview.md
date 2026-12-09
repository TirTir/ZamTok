# ZamTok

> Language: English only.
> Scope: role, runtime position, responsibilities, conventions only. No file lists, logic, or interface details.
> Details live in README.md ("구조", "API", "배포") -- point there, do not copy.

## Role
Chat application: C epoll HTTP/REST + WebSocket server, Vanilla JS web client behind nginx, Redis for all state, C terminal client for in-cluster testing, Helm chart and CI for deployment.

## Architecture
1. Browser -> `data3-web` `/api/<path>` -> nginx strips `/api` -> `data3-server` `/<path>`.
2. Server accepts both `/api/<path>` and `/<path>`, so it also works standalone (local run with `ZT_WEB_ROOT`).
3. Realtime: browser opens `/api/ws?session_id=`; the server subscribes Redis `room:<id>` / `user:<id>` per WS connection and pushes events.
4. A message is stored in Redis, then `PUBLISH room:<room_id>`; every server replica holding a WS for a member pushes it. Fan-out does not depend on which replica got the HTTP request (multi-replica not yet tested; chart default `server.replica: 1`).

## Components
### SERVER
- **Runs as**: binary `SERVER` in image `zamtok-server`, Deployment `data3-server`, port 9000 (`replica: 1` by default).
- **Responsibilities**: single-threaded epoll loop for HTTP and WS frames; register/login, password hash, session tokens; rooms, messages, mutual friends; WS fan-out via Redis Pub/Sub on a separate listener thread; optional static web serving (`ZT_WEB_ROOT`); daily split log files when `ZT_LOG_DIR` is set. Keeps no durable state itself.
- **Source**: `src/SERVER/`, shared `src/common/`.
- **User-facing doc**: README.md ("구조", "기능 구성", "API", "로컬 실행"); WS events in docs/README.md ("실시간 수신").

### WEB
- **Runs as**: `data3-web` (nginx-unprivileged, :8080); serves the Vanilla JS UI and proxies `/api/*` (HTTP and WS) to the server.
- **Source**: `src/WEB/public/`, `src/WEB/nginx/`.

### CLIENT
- **Runs as**: `zamtok-client` image, ad-hoc pod; C terminal client for in-cluster testing, speaks the same HTTP API.
- **Source**: `src/CLIENT/`, shared `src/common/`.

### deploy
- **Runs as**: Helm chart `pkg/helm/zamtok` (workloads `data3-server`, `data3-web`, `data3-redis` StatefulSet redis:7-alpine :6379, AOF on PVC); CI `.github/workflows/main.yml` builds images to Docker Hub.

## Cross-component Facts
- **Auth**: one `session_id` token (Redis `session:<token>`, 24h TTL renewed per request), not access/refresh. Passwords hashed with libxcrypt yescrypt; SERVER links `-lcrypt` and the base image must install libxcrypt (`BASE_TAG` 0.2.0). Verified 2026-12-09.
- **Friends**: mutual; one atomic Redis script writes both directions. Verified 2026-12-09.
- **Open spec items**: access/refresh token split and ConfigMap-driven token TTL are future work (README), not implemented.
- **Out of scope**: `prototype/csharp/` (archived WinForms prototype, not built or deployed).

## Conventions
- C sources are `zt_*.c` / `zt_*.h` per component; shared headers in `src/common/` (included via `-I../common`).
- Comments: minimal, English only (Korean comments were translated in `6b7c8f2`). `README.md` and `docs/README.md` are Korean; memory-bank files are English.
- Build: `make` in a component builds into `<component>/release/`; `make rb` moves the binary to `src/release/<NAME>`. CI runs `make -C src/CLIENT rb` and `make -C src/SERVER rb`. SERVER links `-lpthread -lhiredis`; local builds need `libhiredis-dev` (often built in a `gcc:12` podman container).
- Generated, not source: `*/release/`, `*.o`, `tags`, `src/log/`.
- Commits: Conventional Commits with optional scope (`feat(web):`, `fix(helm):`, `docs:`). Commit memory-bank changes separately, as `docs(memory-bank): update`.
- Branches `feature/<MM>/<DD>`; PRs target `main`. Push to `main` builds and pushes images; PRs build only.
- Never change cluster or server files without user approval; production commands are read-only.
- Never put secrets or test accounts (`src/log/dev-accounts.txt`) into docs or the memory-bank.
