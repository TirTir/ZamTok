# ZamTok

> Language: English only.
> Scope: role and components only. No file lists, logic, or interface details.
> Project-wide facts (request path, auth, conventions, wire format): `base-context/`. Details: README.md ("구조", "API", "배포") -- point there, do not copy.

## Role
Chat application: C epoll HTTP/REST + WebSocket server, Vanilla JS web client behind nginx, Redis for all state, C terminal client for in-cluster testing, Helm chart and CI for deployment.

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
