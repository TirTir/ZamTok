# ZamTok

C로 만든 epoll 기반 채팅 서버와 웹 클라이언트입니다. Redis에 데이터를 저장하고, Redis Pub/Sub으로 메시지를 전달하며, Kubernetes에 배포합니다.

## 구조

```
브라우저 ──▶ web (nginx :8080) ──/api/──▶ server (C :9000) ──▶ Redis (:6379)
              └─ 정적 파일 (웹 UI)          ├─ REST API
                                            └─ WebSocket (/ws)
```

- web(nginx)이 웹 UI를 제공하고, `/api/`로 들어온 요청은 접두사를 떼고 server로 넘깁니다. WebSocket(`/api/ws`)도 같은 경로로 프록시합니다. 브라우저 입장에서는 출처가 하나라 CORS 설정이 필요 없습니다.
- server는 `/api` 접두사가 붙은 요청도 그대로 처리하므로, nginx 없이 단독으로 실행해도 웹 UI가 동작합니다(로컬 실행 참고).
- 로그인하면 `session_id`를 발급합니다(Redis `session:<token>`, TTL 24시간, 요청할 때마다 연장).
- 메시지는 `room_msgs:<room_id>`에 최근 200개를 보관하고, `PUBLISH room:<room_id>`로 브로드캐스트합니다.
- 서버는 WebSocket 연결마다 사용자와 참여 중인 방을 기억하고, Redis Pub/Sub(`room:<id>`, `user:<id>`)으로 받은 이벤트를 해당 연결에 푸시합니다. 초대나 방 생성은 `user:<id>` 채널로 알립니다.

## 기능 구성

### 1. 회원가입

사용자는 아이디, 비밀번호, 이름, 전화번호를 입력하여 회원가입을 진행한다.

#### 입력 정보

| 필드명 | C 타입 | 필수 여부 | 설명 |
|:---|:---|:---:|:---|
| `user_id` | `char[]` | 필수 | 사용자를 고유하게 식별하는 ID |
| `password` | `char[]` | 필수 | 사용자 계정의 비밀번호 |
| `name` | `char[]` | 필수 | 사용자 이름 또는 닉네임 |
| `mdn` | `char[]` | 필수 | 사용자의 전화번호(Mobile Directory Number) |

#### 처리 절차

1. 필수 입력값의 존재 여부와 형식을 검증한다.
2. `user_id`를 기준으로 중복 가입 여부를 확인한다.
3. `mdn`을 기준으로 기존 가입 여부를 확인한다.
4. 다음 조건에 해당하면 회원가입을 제한한다.
   - 동일한 `user_id`가 이미 존재하는 경우
   - 동일한 `mdn`이 이미 등록된 경우
5. 검증이 완료되면 비밀번호를 해시한 뒤 사용자 정보를 저장하고 가입 처리를 완료한다.

> `user_id`와 `mdn`은 사용자별로 고유한 값이어야 한다.

#### 비밀번호 저장

비밀번호는 평문으로 저장하지 않는다. 사용자 비밀번호와 채팅방 입장 비밀번호 모두 같은 방식을 쓴다(`src/SERVER/zt_pwd.c`).

- libxcrypt의 yescrypt(`$y$...`)로 솔트를 넣어 해시하고, Redis 해시의 `pwd` 필드에 저장한다.
- 비교할 때는 입력값을 저장된 해시의 설정으로 다시 해시해 상수 시간으로 비교한다.
- 해시를 도입하기 전에 저장된 평문 값은 그대로 비교하고, 로그인이나 방 입장에 성공하면 그 자리에서 해시로 바꿔 저장한다.
- 없는 아이디로 로그인해도 더미 해시를 한 번 계산해, 응답 시간으로 계정 존재 여부를 알 수 없게 한다.

빌드할 때 `-lcrypt`(libxcrypt)를 연결한다.

---

### 2. 로그인

사용자는 아이디와 비밀번호를 입력하여 로그인한다.
로그인에 성공하면 이후 API 인증에 쓸 세션 토큰(`session_id`)을 하나 발급한다.

#### 입력 정보

| 필드명 | C 타입 | 필수 여부 | 설명 |
|:---|:---|:---:|:---|
| `user_id` | `char[]` | 필수 | 사용자를 고유하게 식별하는 ID |
| `password` | `char[]` | 필수 | 사용자 계정의 비밀번호 |

#### 처리 절차

1. `user_id`와 `password`를 입력받는다.
2. `user_id`를 기준으로 사용자 정보와 저장된 비밀번호 해시를 조회한다.
3. 사용자 존재 여부와 비밀번호 일치 여부를 확인한다.
4. 인증에 실패하면 로그인 실패 응답을 반환한다.
5. 인증에 성공하면 세션 토큰을 생성해 Redis에 저장한다.
6. 클라이언트에 `user_id`, `name`, `session_id`를 반환한다.

#### 로그인 실패 조건

- `user_id`에 해당하는 사용자가 존재하지 않는 경우
- 입력한 비밀번호가 저장된 비밀번호와 일치하지 않는 경우

두 경우 모두 같은 오류(`INVALID_CREDENTIALS`)를 반환해, 응답만으로 계정 존재 여부를 알 수 없게 한다.

---

### 3. 세션 관리

#### 세션 토큰

| 항목 | 값 |
|:---|:---|
| 형식 | 32자 16진수 문자열 (16바이트 난수) |
| 생성 | `getrandom()` (커널의 암호학적 난수). `rand()`는 예측할 수 있어 쓰지 않는다 |
| 저장 | Redis `session:<token>` → `user_id`, `SET ... EX` |
| 만료 | 24시간 (`SESSION_TTL_SEC`, `src/SERVER/zt_session.h`) |
| 연장 | 세션을 확인할 때마다 TTL을 24시간으로 다시 늘린다 |

- 토큰은 하나만 쓴다. access/refresh 토큰을 나누지 않고, JWT도 아니다.
- 클라이언트는 요청 본문이나 쿼리의 `session_id`로 토큰을 보낸다. `Authorization` 헤더는 쓰지 않는다.
- 토큰이 없거나 만료되면 `INVALID_SESSION`을 반환하고, 웹 클라이언트는 로그인 화면으로 돌아간다.

> 처음에는 access token(30분)과 refresh token(14일)으로 나누는 설계였지만, 지금은 위의 단일 세션 토큰으로 구현돼 있다. 토큰 분리는 향후 과제로 남긴다.

---

### 4. 연락처

연락처 기능은 전화번호인 `mdn`을 이용해 가입된 사용자를 검색하고, 검색된 사용자를 친구 목록에 추가하는 기능이다.

친구 관계는 **양방향(상호)**으로 관리한다.

사용자 A가 사용자 B를 친구로 추가하면 A의 친구 목록(`friends:A`)과 B의 친구 목록(`friends:B`)에 서로가 함께 등록된다. 두 목록은 Lua 스크립트 하나로 함께 추가해, 한쪽만 등록되는 일이 없다. 추가가 끝나면 두 사용자에게 WebSocket `friend` 이벤트를 보내 친구 목록을 다시 불러오게 한다.

#### 연락처 정보

| 필드명 | C 타입 | 필수 여부 | 설명 |
|:---|:---|:---:|:---|
| `user_id` | `char[16]` | 필수 | 친구를 고유하게 식별하는 ID |
| `name` | `char[16]` | 필수 | 친구의 이름 또는 닉네임 |
| `mdn` | `char[16]` | 필수 | 친구의 전화번호 |

#### 처리 절차 (검색: `GET /user?mdn=&session_id=`)

1. `session_id`로 Redis의 세션을 조회해 요청자의 `user_id`를 확인한다.
2. 요청에 `mdn` 파라미터가 존재하는지 확인한다.
3. `mdn` 형식(숫자만)이 유효한지 검증한다.
4. MDN 인덱스(`mdn:<mdn>`)를 조회하여 가입된 사용자를 검색한다.
5. 사용자가 존재하면 다음 정보를 반환한다.
   - `user_id`
   - `name`
   - `mdn`
   - `is_friend`: 이미 친구인지
   - `is_me`: 요청자 자신인지

#### `is_friend` 값

| 값 | 의미 |
|:---:|:---|
| `true` | 이미 친구로 등록된 사용자 |
| `false` | 친구로 등록되지 않은 사용자 |

#### 친구 추가 제한 조건 (`POST /friend`)

다음 조건에 해당하면 친구 추가를 제한한다.

- 검색된 MDN이 요청자 자신의 MDN인 경우 (`SELF_FRIEND`)
- 검색된 사용자가 이미 친구로 등록된 경우 (`ALREADY_FRIEND`)
- 해당 MDN으로 가입된 사용자가 존재하지 않는 경우 (`USER_NOT_FOUND`)

> 자신의 MDN을 검색한 경우 사용자 정보는 반환하지만, 친구 추가는 허용하지 않는다.

## 디렉터리

| 경로 | 설명 |
|---|---|
| `src/SERVER/` | C 서버 (epoll, HTTP 파서, Redis 연동) |
| `src/CLIENT/` | C 터미널 클라이언트 (K8s 테스트용) |
| `src/WEB/public/` | 웹 클라이언트 (Vanilla JS). 화면 구성은 [docs/README.md](docs/README.md) |
| `src/WEB/nginx/` | web 이미지의 nginx 설정 템플릿 (`/api/` 프록시) |
| `src/common/` | 서버와 클라이언트가 함께 쓰는 헤더 |
| `src/release/` | Dockerfile (`Dockerfile-server`, `Dockerfile-web`, `Dockerfile-client`), 빌드 결과물 |
| `pkg/helm/zamtok/` | Helm 차트 (redis, server, web) |
| `docs/` | 웹 클라이언트 화면 구성, WebSocket ping 문서 |
| `prototype/csharp/` | 초기 C# WinForms 프로토타입 (보관용, 현재 사용 안 함) |

## 로컬 실행

필요한 것: `gcc`, `make`, `libhiredis-dev`, `libcrypt-dev`(libxcrypt), Docker 또는 Podman(Redis용)

Redis를 띄웁니다. Podman이면 `docker`를 `podman`으로 바꿔 실행합니다.
```bash
docker run -d --name zt-redis -p 6379:6379 redis:7-alpine
```

서버를 빌드하고 실행합니다.
```bash
cd src/SERVER && make clean && make && ZT_WEB_ROOT=../WEB/public REDIS_HOST=127.0.0.1 ./release/SERVER 9000
```

브라우저에서 http://localhost:9000 을 엽니다.

| 환경변수 | 기본값 | 설명 |
|---|---|---|
| `REDIS_HOST` | `127.0.0.1` | Redis 주소 |
| `REDIS_PORT` | `6379` | Redis 포트 |
| `ZT_WEB_ROOT` | - | 웹 파일 경로. 없으면 웹 UI를 제공하지 않습니다. 로컬 실행용이며, 배포에서는 web(nginx)이 제공합니다 |
| `ZT_LOG_DIR` | - | 로그 파일 디렉터리. 지정하면 표준 출력과 함께 아래 하위 디렉터리에 나눠 기록하고, 시작할 때마다 `start pod=<호스트명>` 줄을 남깁니다. 배포에서는 PVC `data3-log`가 마운트된 `/app/log`를 씁니다<br>`server/SERVER.<YYYY-MM-DD>.<N>`: 요청·응답 등 나머지 전부<br>`redis/REDIS.<YYYY-MM-DD>.<N>`: `[redis]`, `[pubsub]` 줄<br>`chat/CHAT.<YYYY-MM-DD>.<N>`: 채팅 메시지 (메시지마다 블록으로 구분) |
| `ZT_LOG_MAX_MB` | `100` | 로그 파일 하나의 최대 크기(MB). 넘으면 `<N>`을 하나 올려 새 파일에 씁니다. 재시작하면 그날의 마지막 파일에 이어서 씁니다 |
| `ZT_LOG_KEEP_DAYS` | `14` | 이 일수보다 오래된 로그 파일(이전 형식 `server_*.log` 포함)을 서버 시작 시와 날짜가 바뀔 때 삭제합니다. `0`이면 삭제하지 않습니다 |

친구는 **친구** 탭의 `+ 친구 추가`나 검색창에서 전화번호로 찾아 추가합니다. 한쪽이 추가하면 양쪽 모두의 친구 목록에 등록됩니다.

## API

배포 환경에서는 모든 경로 앞에 `/api`가 붙습니다(예: `/api/login`). server는 두 형태를 모두 받습니다.

| 메서드 | 경로 | 설명 |
|---|---|---|
| POST | `/join` | 회원가입 |
| POST | `/login` | 로그인, `session_id` 발급 |
| POST | `/room` | 채팅방 생성 |
| GET | `/room?id=` | 채팅방 조회 (참여자 포함) |
| POST | `/room/join` | 채팅방 입장 |
| GET | `/rooms` | 채팅방 목록 |
| GET | `/friends?user_id=` | 친구 목록 |
| POST | `/room/invite` | 친구 초대 |
| POST | `/room/message` | 메시지 전송 (`session_id` 필요) |
| GET | `/room/messages?room_id=&session_id=` | 최근 메시지 50개 조회 |
| GET | `/user?mdn=&session_id=` | 전화번호로 사용자 검색 (`is_friend`, `is_me` 포함) |
| POST | `/friend` | 친구 추가 (`session_id`, `mdn`), 양쪽 목록에 함께 등록 |
| GET | `/ws?session_id=` | WebSocket 연결. `message`, `invite`, `room`, `friend` 이벤트 수신. 서버가 30초마다 ping을 보냅니다 |

## 배포 (CI/CD, Helm)

### 이미지

`main`에 push하면 GitHub Actions(`.github/workflows/main.yml`)가 `src/release/Dockerfile-*`로 이미지를 빌드해 Docker Hub에 올립니다. PR에서는 빌드만 하고 이미지는 올리지 않습니다.

| 이미지 | 베이스 | 태그 |
|---|---|---|
| `zamtok-base` | `rockylinux:9` (`Dockerfile-base`) | `<BASE_TAG>-builder`, `<BASE_TAG>` |
| `zamtok-server` | `zamtok-base` (builder에서 빌드, runtime에 설치) | `latest`, `<커밋 SHA>` |
| `zamtok-web` | `nginxinc/nginx-unprivileged:1.27-alpine` | `latest`, `<커밋 SHA>` |
| `zamtok-client` | `rockylinux:9` | `latest`, `<커밋 SHA>` |

Redis는 공식 이미지(`redis:7-alpine`)를 그대로 씁니다.

`zamtok-base`는 server 이미지의 공통 바탕입니다. `-builder` 태그에는 gcc, make, hiredis, libxcrypt 개발 파일이, 버전만 있는 태그에는 hiredis·libxcrypt 공유 라이브러리와 파드 안에서 쓸 도구(tcsh, ncurses, less, vim-minimal, procps-ng)가 들어 있습니다. CI는 Docker Hub에 같은 `BASE_TAG`가 없을 때만 베이스를 빌드합니다. `Dockerfile-base`를 고치면 `main.yml`의 `BASE_TAG`와 `Dockerfile-server`의 `ARG BASE_TAG`를 함께 올립니다.

로컬에서 빌드할 때는 `src`에서 베이스를 먼저 만듭니다.
```bash
docker build -f release/Dockerfile-base --target builder -t docker.io/tirtir0827/zamtok-base:0.2.0-builder .
```
```bash
docker build -f release/Dockerfile-base --target runtime -t docker.io/tirtir0827/zamtok-base:0.2.0 .
```
```bash
docker build -f release/Dockerfile-server -t zamtok-server .
```

### Helm 차트 (`pkg/helm/zamtok/`)

| 템플릿 | 리소스 | 포트 |
|---|---|---|
| `redis.yaml` | `data3-redis` StatefulSet, PVC, Service | 6379 |
| `server.yaml` | `data3-server` Deployment, Service | 9000 |
| `web.yaml` | `data3-web` Deployment, Service | 8080 |

배포마다 달라지는 값(이미지 태그, replica, 포트, 리소스)은 `values.yaml`에 있습니다. 이미지 태그는 기본이 `latest`이고, 이전 버전으로 되돌릴 때는 커밋 SHA를 지정합니다.

처음 설치할 때는 `install`을 씁니다.
```bash
helm install zamtok pkg/helm/zamtok -n <namespace>
```
차트나 값을 바꾼 뒤에는 `upgrade`를 씁니다.
```bash
helm upgrade zamtok pkg/helm/zamtok -n <namespace>
```
특정 버전으로 되돌릴 때는 태그를 지정합니다.
```bash
helm upgrade zamtok pkg/helm/zamtok -n <namespace> --set global.image.tag=<커밋 SHA>
```

### OpenShift에서 주의할 점

- 컨테이너가 임의의 비루트 UID로 실행됩니다. 그래서 web은 비루트용 nginx 이미지를 쓰고 8080 포트로 받습니다.
- Redis는 PVC(`redis-data`, 기본 1Gi)를 `/data`에 마운트하고 AOF(`--appendonly yes`)로 기록합니다. 파드가 다시 떠도 데이터가 남습니다. 크기와 StorageClass는 `values.yaml`의 `redis.persistence`에서 정하며, `storageClass`가 비어 있으면 클러스터 기본값을 씁니다.
- StatefulSet의 `volumeClaimTemplates`는 나중에 바꿀 수 없습니다. 크기를 바꾸려면 StatefulSet을 지우고 다시 설치해야 합니다. PVC는 `helm uninstall`로 지워지지 않으므로, 데이터를 완전히 지우려면 `kubectl delete pvc redis-data-data3-redis-0`을 따로 실행합니다.
- nginx는 노드 CPU 수가 아니라 컨테이너 CPU limit을 기준으로 워커 수를 정합니다(`NGINX_ENTRYPOINT_WORKER_PROCESSES_AUTOTUNE=1`). 이 설정이 없으면 CPU가 많은 노드에서 워커가 수백 개 떠서 메모리 limit을 넘습니다.

### 접속

Service는 모두 `ClusterIP`입니다. 브라우저로는 web만 접속하면 되고, server와 redis는 외부에 노출하지 않습니다.

빠르게 확인할 때는 port-forward를 씁니다.
```bash
kubectl port-forward -n <namespace> svc/data3-web 8080:8080
```
그다음 http://localhost:8080 을 엽니다. 외부에 계속 열어 두려면 OpenShift Route를 만듭니다. WebSocket이 끊기지 않도록 라우터 타임아웃을 늘려야 합니다.
```bash
oc expose svc/data3-web -n <namespace>
```
```bash
oc annotate route data3-web -n <namespace> haproxy.router.openshift.io/timeout=1h
```

## 진행 상황

- [x] 회원가입, 로그인, 세션
- [x] 비밀번호 해시 저장 (yescrypt)
- [x] 채팅방 생성, 검색, 입장, 초대
- [x] 메시지 전송 및 이력 조회
- [x] 웹 클라이언트
- [x] WebSocket 실시간 수신
- [x] 친구 검색 및 추가
- [x] Helm 차트 (redis, server, web)
- [x] Redis StatefulSet, 영속화 (PVC + AOF)
- [ ] web 외부 노출 (OpenShift Route를 차트에 추가)
