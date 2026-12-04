# ZamTok

C로 만든 epoll 기반 채팅 서버와 웹 클라이언트입니다. Redis에 데이터를 저장하고, Redis Pub/Sub으로 메시지를 전달하며, Kubernetes에 배포합니다.

### Demo Page

<img width="2789" height="1766" alt="Frame 1" src="https://github.com/user-attachments/assets/7c5a019d-8bab-41bc-a8d9-744f80c9a252" />

### 운영 방식
<img width="2306" height="1779" alt="Frame 2" src="https://github.com/user-attachments/assets/2b651224-fc85-446e-aae7-5efeda5bd29f" />

## 구조

```
브라우저 ──HTTP──▶ C 서버 (:9000) ──▶ Redis
                   ├─ 정적 파일 (웹 UI)
                   ├─ REST API
                   └─ /ws (예정)
```

- nginx 없이 C 서버 하나가 웹 UI, REST API, WebSocket(예정)을 같은 포트로 제공합니다. 같은 출처에서 동작하므로 CORS 설정이 필요 없습니다.
- 로그인하면 `session_id`를 발급합니다(Redis `session:<token>`, TTL 24시간, 요청할 때마다 연장).
- 메시지는 `room_msgs:<room_id>`에 최근 200개를 보관하고, `PUBLISH room:<room_id>`로 브로드캐스트합니다.

## 디렉터리

| 경로 | 설명 |
|---|---|
| `src/SERVER/` | C 서버 (epoll, HTTP 파서, Redis 연동) |
| `src/CLIENT/` | C 터미널 클라이언트 (K8s 테스트용) |
| `src/WEB/public/` | 웹 클라이언트 (Vanilla JS) |
| `src/common/` | 서버와 클라이언트가 함께 쓰는 헤더 |
| `src/release/` | Dockerfile (`Dockerfile-server`, `Dockerfile-client`), 빌드 결과물 |
| `pkg/K8S/` | Kubernetes 매니페스트 |
| `pkg/scripts/` | 컨테이너 초기화 스크립트 |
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

브라우저에서 http://localhost:9000 을 엽니다.

| 환경변수 | 기본값 | 설명 |
|---|---|---|
| `REDIS_HOST` | `127.0.0.1` | Redis 주소 |
| `REDIS_PORT` | `6379` | Redis 포트 |
| `ZT_WEB_ROOT` | - | 웹 파일 경로. 없으면 웹 UI를 제공하지 않습니다 |

친구 추가 API는 아직 없어서 친구 관계는 Redis에 직접 넣습니다.
```bash
docker exec zt-redis redis-cli SADD friends:tirtir alice
```

## API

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

## 배포 (CI/CD, Kubernetes)

`main`에 push하면 GitHub Actions(`.github/workflows/main.yml`)가 `src/release/Dockerfile-*`로 이미지를 빌드해 Docker Hub에 올립니다. PR에서는 빌드만 하고 이미지는 올리지 않습니다.

| 이미지 | 태그 |
|---|---|
| `zamtok-server` | `latest`, `<커밋 SHA>` |
| `zamtok-client` | `latest`, `<커밋 SHA>` |

K8s는 `latest`를 받습니다. 이전 버전으로 되돌릴 때는 매니페스트의 이미지 태그를 해당 커밋 SHA로 바꿔서 배포합니다.

```bash
kubectl apply -f pkg/K8S/
```
```bash
kubectl rollout restart deploy/test-server
```

배포한 뒤 http://localhost:30090 (NodePort)으로 접속합니다.

| 리소스 | 내용 |
|---|---|
| `server.yaml` | 서버 Deployment, NodePort 30090 Service |
| `client.yaml` | C 터미널 클라이언트 StatefulSet (2개) |
| `db.yaml` | Redis Pod, Service |
| `configmap.yaml` | Redis 주소, 서버 시작 스크립트 |
| `pvc-log.yaml` | 서버 로그용 PVC |

## 진행 상황

- [x] 회원가입, 로그인, 세션
- [x] 채팅방 생성, 검색, 입장, 초대
- [x] 메시지 전송 및 이력 조회
- [x] 웹 클라이언트
- [ ] WebSocket 실시간 수신
- [ ] 친구 추가 API
- [ ] Redis 영속화 (StatefulSet + PVC)
