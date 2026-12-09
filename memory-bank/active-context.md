# Active Context

> Language: English only.
> Scope: current priorities, recent progress, open issues, and next steps only. No logic explanations or file lists.

## Current Focus
Branch `feature/01/40`: password hashing, WS ping and the web redesign are merged to `main` (PRs 37-39); Redis fsync relaxed in the chart; waiting on an end-to-end run against Redis.

## Deployment State
| Cluster / Namespace | Image tag | Since | Note |
|---------------------|-----------|-------|------|
| lab namespace | None recorded | - | `BASE_TAG` 0.2.0 base image is built by CI on the next `main` push; the `a591e1f` chart change is pushed but its rollout on the cluster is not confirmed |
| local docker-desktop (default) | none | 2026-12-09 | old `test-server`, `test-client`, `redis` workloads and Services deleted (were in CrashLoopBackOff, high local CPU); `log-pvc` and ConfigMaps `server-config`, `zamtok-script-volume` left |

## Recent Changes
- **2026-12-09**: [deploy] local docker-desktop K8s: removed stale test workloads crash-looping on exit 127 (`zamtok-client:latest`).
- **2026-12-09**: [memory-bank] merged per-unit banks (SERVER, base-context) into one bank (`28774eb`).
- **2026-12-09**: [WEB] `e492e7f` four-pane messenger home; `c1348cc` friend tab, add-friend and profile views.
- **2026-12-09**: [docs] `86bb219` web client guide with screenshots, small UI fixes.
- **2026-12-09**: [SERVER] `ea7cf79` user and room passwords hashed (`zt_pwd.c`), legacy plaintext rehashed on success; `-lcrypt` added.
- **2026-12-09**: [docs] `ea7cf79` README sections 1-4 aligned with code (single session token, mutual friends).
- **2026-12-09**: [SERVER] `67a947e` `ws_ping_tick()` pings WS every 30s; `epoll_wait` timeout 1s.
- **2026-12-08**: [SERVER] `61a7ec8` logs split into `server/`, `redis/`, `chat/` as `<PREFIX>.<date>.<N>` with size rotation (`ZT_LOG_MAX_MB`); chat messages logged as one block each (`msg_log_chat()`).
- **2026-12-08**: [SERVER][WEB] `3a3b644` login failure unified to `INVALID_CREDENTIALS`; login/signup errors shown inline on the form.
- **2026-12-08**: [SERVER] `869e15b` friends added in both directions (Lua); Pub/Sub channels unsubscribed on WS close (`redis_unsub_*`); `friend` WS event; `[pubsub] PUB/RECV` log lines.
- **2026-12-08**: [WEB] `d5bb725` home buttons, WS status dot (green blink / amber / red), friend pickers refresh on friend events.
- **2026-12-08**: [deploy] `a591e1f` Redis `--appendfsync no --save ""` in `redis.yaml` after command timeouts on Ceph.

## Progress Snapshot
- Completed: auth, rooms, messages, friends, WS push, log split, password hash, WS ping, Redis fsync tuning.
- In Progress: none.
- Remaining: Route for external access; multi-replica test.

## Pending Decisions
- [ ] Split access/refresh tokens as in the original spec -- blocks: README "향후 과제" note.
- [ ] Move Redis PVC off Ceph (`openebs-hostpath`) if `ceph status` shows the cluster is slow -- blocks: Redis stall root fix.

## Next Steps
- [ ] Pull and `helm upgrade` on the cluster; check `CONFIG GET appendfsync` is `no` and `save` is empty.
- [ ] Run signup, login, room join against real Redis; confirm `[pwd] ... upgraded to hash` for an old account.
- [ ] Confirm the WS no longer reconnects every 60s after deploy.
- [ ] Open PR for `feature/01/40` when ready.

## Known Issues
- A message sent right after an invite can miss the invitee's live WS: their pod subscribes `room:<id>` asynchronously; history still has it.
- `chat/` log files hold message text in plain form; decide retention before real users.
- Password hash path untested end to end (unit test of `zt_pwd.c` only; local and Rocky 9).
- Outer proxy that cut idle WS at ~60s was never identified; ping hides it.
- Dead files in the SERVER tree: `zt_conn.c`, `zt_queue.c/.h`, `zt_sql.h`, `ZT_hdl.o`, `example`.
- CLIENT, WEB and deploy are not yet mapped in `source-map.md` and `logic.md`.
- Ceph slowness behind the Redis stalls was not diagnosed (`ceph status` not run).
