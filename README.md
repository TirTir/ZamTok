# ZamTok

C로 만든 epoll 기반 채팅 서버와 웹 클라이언트입니다. Redis에 데이터를 저장하고, Redis Pub/Sub으로 메시지를 전달하며, Kubernetes에 배포합니다.

## 구조

```
브라우저 ──▶ web (nginx, NodePort 30090)
              ├─ /          → 정적 파일 (웹 UI)
              └─ /api/*     → server:9000 (REST API, /api/ws WebSocket)
             server (C) ──▶ redis (StatefulSet + PVC, AOF)
```

- 이미지를 `zamtok-web`, `zamtok-server`, `zamtok-client`로 나누고 Helm 차트(`pkg/helm/zamtok`)로 함께 배포합니다.
- 브라우저는 web 주소 하나만 보고, nginx가 `/api/` 접두어를 떼고 서버로 넘깁니다. 같은 출처라 CORS 설정이 필요 없습니다.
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
5. 검증이 완료되면 사용자 정보를 저장하고 가입 처리를 완료한다.

> `user_id`와 `mdn`은 사용자별로 고유한 값이어야 한다.

---

### 2. 로그인

사용자는 아이디와 비밀번호를 입력하여 로그인한다.  
로그인에 성공하면 API 인증에 사용할 access token과 refresh token을 발급한다.

#### 입력 정보

| 필드명 | C 타입 | 필수 여부 | 설명 |
|:---|:---|:---:|:---|
| `user_id` | `char[]` | 필수 | 사용자를 고유하게 식별하는 ID |
| `password` | `char[]` | 필수 | 사용자 계정의 비밀번호 |

#### 처리 절차

1. `user_id`와 `password`를 입력받는다.
2. `user_id`를 기준으로 사용자 정보를 조회한다.
3. 사용자 존재 여부와 비밀번호 일치 여부를 확인한다.
4. 인증에 실패하면 로그인 실패 응답을 반환한다.
5. 인증에 성공하면 access token과 refresh token을 생성한다.
6. 생성된 토큰, 사용자 정보 및 만료 시간을 Redis에 저장한다.
7. 클라이언트에 access token과 refresh token을 반환한다.

#### 로그인 실패 조건

- `user_id`에 해당하는 사용자가 존재하지 않는 경우
- 입력한 비밀번호가 저장된 비밀번호와 일치하지 않는 경우

---

### 3. 토큰 관리

#### 토큰 종류

| 토큰 | 기본 만료 시간 | 용도 |
|:---|:---:|:---|
| Access Token | 30분 | 일반 API 요청 인증 |
| Refresh Token | 14일 | Access Token 재발급 |

토큰 만료 시간은 코드에 직접 고정하지 않고 Kubernetes `ConfigMap`을 통해 설정한다.

#### 생성 방식

Access Token과 Refresh Token은 OpenSSL에서 제공하는 `RAND_bytes()`를 사용하여 생성한다.

- 암호학적으로 안전한 난수로 구성한다.
- 두 토큰은 서로 다른 값으로 생성한다.
- 일반적인 `rand()` 함수는 결과를 예측할 수 있으므로 인증 토큰 생성에 사용하지 않는다.
- 토큰은 JWT가 아닌 고유한 랜덤 문자열 방식으로 관리한다.

#### OpenSSL 라이브러리

빌드 시 OpenSSL crypto 라이브러리를 연결한다.

```bash
-lcrypto
```

`-lcrypto`는 JWT 서명을 위한 것이 아니라 다음 기능을 사용하기 위해 추가한다.

- 안전한 랜덤 토큰 생성
- 토큰의 SHA-256 해시 처리
- 비밀번호 해시 관련 보조 처리

#### Redis 저장 정보

로그인에 성공하면 Redis에 다음 정보를 저장한다.

| 저장 정보 | 설명 |
|:---|:---|
| 토큰 | Access Token 또는 Refresh Token |
| `user_id` | 토큰을 발급받은 사용자 |
| 토큰 종류 | Access 또는 Refresh |
| 만료 시간 | 토큰이 유효한 기간 |

> Redis의 TTL 기능을 사용하여 토큰 만료 시간을 관리한다.

---

### 4. 연락처

연락처 기능은 전화번호인 `mdn`을 이용해 가입된 사용자를 검색하고, 검색된 사용자를 자신의 친구 목록에 추가하는 기능이다.

친구 관계는 기본적으로 **단방향**으로 관리한다.

예를 들어 사용자 A가 사용자 B를 친구로 추가하더라도 사용자 B의 친구 목록에 사용자 A가 자동으로 추가되지는 않는다.

#### 연락처 정보

| 필드명 | C 타입 | 필수 여부 | 설명 |
|:---|:---|:---:|:---|
| `user_id` | `char[16]` | 필수 | 친구를 고유하게 식별하는 ID |
| `name` | `char[16]` | 필수 | 친구의 이름 또는 닉네임 |
| `mdn` | `char[16]` | 필수 | 친구의 전화번호 |

#### 처리 절차

1. `Authorization` 헤더에서 Access Token을 추출한다.
2. Redis에서 Access Token을 조회한다.
3. 토큰이 유효하면 요청자의 `user_id`를 확인한다.
4. 요청에 `mdn` 파라미터가 존재하는지 확인한다.
5. `mdn` 형식이 유효한지 검증한다.
6. MDN 인덱스를 조회하여 가입된 사용자를 검색한다.
7. 사용자가 존재하면 다음 정보를 반환한다.
   - `user_id`
   - `name`
   - `mdn`
   - `is_friend`
8. 검색된 사용자가 요청자 자신인지 확인한다.
9. 검색된 사용자가 이미 친구로 등록되어 있는지 확인한다.

#### `is_friend` 값

| 값 | 의미 |
|:---:|:---|
| `true` | 이미 친구로 등록된 사용자 |
| `false` | 친구로 등록되지 않은 사용자 |

#### 친구 추가 제한 조건

다음 조건에 해당하면 친구 추가를 제한한다.

- 검색된 MDN이 요청자 자신의 MDN인 경우
- 검색된 사용자가 이미 친구로 등록된 경우
- 해당 MDN으로 가입된 사용자가 존재하지 않는 경우

> 자신의 MDN을 검색한 경우 사용자 정보는 반환하지만, 친구 추가는 허용하지 않는다.

## 디렉터리

| 경로 | 설명 |
|---|---|
| `src/SERVER/` | C 서버 (epoll, HTTP 파서, Redis 연동) |
| `src/CLIENT/` | C 터미널 클라이언트 (K8s 테스트용) |
| `src/WEB/public/` | 웹 클라이언트 (Vanilla JS) |
| `src/WEB/nginx/` | web 이미지의 nginx 설정 (정적 파일, `/api` 프록시) |
| `src/common/` | 서버와 클라이언트가 함께 쓰는 헤더 |
| `src/release/` | Dockerfile (`Dockerfile-server`, `Dockerfile-web`, `Dockerfile-client`), 빌드 결과물 |
| `pkg/helm/zamtok/` | Helm 차트 (server, web, redis, client) |
| `pkg/K8S/Rules` | kubectl 명령 메모 |
| `pkg/scripts/` | 컨테이너 초기화 스크립트 (현재 차트에서는 사용 안 함) |
| `prototype/csharp/` | 초기 C# WinForms 프로토타입 (보관용, 현재 사용 안 함) |

## 로컬 실행

필요한 것: `gcc`, `make`, `libhiredis-dev`, Docker(Redis용)

Redis를 띄웁니다.
```bash
docker run -d --name zt-redis -p 6379:6379 redis:7-alpine
```

서버를 빌드하고 실행합니다.
```bash
cd src/SERVER && make clean && make && ZT_WEB_ROOT=../WEB/public REDIS_HOST=127.0.0.1 ./release/SERVER 9000
```

브라우저에서 http://localhost:9000 을 엽니다. 로컬에서는 nginx 없이 서버가 웹 파일까지 제공하고, `/api` 접두어도 그대로 받습니다.

| 환경변수 | 기본값 | 설명 |
|---|---|---|
| `REDIS_HOST` | `127.0.0.1` | Redis 주소 |
| `REDIS_PORT` | `6379` | Redis 포트 |
| `ZT_WEB_ROOT` | - | 웹 파일 경로. 없으면 웹 UI를 제공하지 않습니다 |

친구는 화면 왼쪽의 **전화번호로 친구 찾기**에서 추가합니다. 친구 관계는 단방향이라, 서로 방에 초대하려면 양쪽에서 각각 추가해야 합니다.

## API

브라우저에서는 web을 거치므로 아래 경로 앞에 `/api`를 붙여 호출합니다(예: `/api/login`, `/api/ws`). 서버에 직접 요청할 때는 붙여도 되고 빼도 됩니다.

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
| POST | `/friend` | 친구 추가 (`session_id`, `mdn`), 단방향 |
| GET | `/ws?session_id=` | WebSocket 연결. `message`, `invite`, `room` 이벤트 수신 |

## 배포 (CI/CD, Helm)

`main`에 push하면 GitHub Actions(`.github/workflows/main.yml`)가 Helm 차트를 검사하고, `src/release/Dockerfile-*`로 이미지를 빌드해 Docker Hub에 올립니다. PR에서는 빌드와 검사만 하고 이미지는 올리지 않습니다.

| 이미지 | 내용 | 태그 |
|---|---|---|
| `zamtok-server` | C 서버 | `latest`, `<커밋 SHA>` |
| `zamtok-web` | nginx + 웹 파일 + `/api` 프록시 | `latest`, `<커밋 SHA>` |
| `zamtok-client` | C 터미널 클라이언트 | `latest`, `<커밋 SHA>` |

설치하거나 업데이트합니다.
```bash
helm upgrade --install zamtok pkg/helm/zamtok
```

특정 커밋 이미지로 배포합니다.
```bash
helm upgrade --install zamtok pkg/helm/zamtok --set image.tag=<커밋 SHA>
```

이전 배포로 되돌립니다.
```bash
helm rollback zamtok
```

배포한 뒤 http://localhost:30090 으로 접속합니다. 주요 설정은 `values.yaml`에 있습니다.

| 값 | 기본값 | 설명 |
|---|---|---|
| `image.tag` | `latest` | 전체 이미지 태그. `server.image.tag` 등으로 개별 지정 가능 |
| `web.service.nodePort` | `30090` | 브라우저 접속 포트 |
| `redis.persistence.size` | `1Gi` | Redis 데이터 PVC 크기 |
| `server.logPersistence.enabled` | `true` | 서버 로그를 PVC(`/storage/zamtok/server.log`)에 저장 |
| `client.enabled` | `true` | C 터미널 클라이언트 StatefulSet 배포 여부 |

`helm uninstall`을 해도 Redis 데이터 PVC(`data-zamtok-redis-0`)는 남습니다. 데이터까지 지우려면 PVC를 직접 삭제합니다.

## 진행 상황

- [x] 회원가입, 로그인, 세션
- [x] 채팅방 생성, 검색, 입장, 초대
- [x] 메시지 전송 및 이력 조회
- [x] 웹 클라이언트
- [x] WebSocket 실시간 수신
- [x] 친구 검색 및 추가
- [x] Redis 영속화 (StatefulSet + PVC, AOF)
- [x] 이미지 분리 (server, web, client) 및 Helm 차트
