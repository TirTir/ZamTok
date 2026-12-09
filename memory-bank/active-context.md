# Active Context

> Language: English only.
> Scope: current priorities, recent progress, open issues, and next steps only. No logic explanations or file lists.

## Current Focus
Branch `feature/01/18`: password hashing and WS ping pushed; Redis fsync relaxed in the chart; waiting on review and an end-to-end run against Redis.

## Deployment State
| Cluster / Namespace | Image tag | Since | Note |
|---------------------|-----------|-------|------|
| lab namespace | None recorded | - | `BASE_TAG` 0.2.0 base image is built by CI on the next `main` push; the `a591e1f` chart change is pushed but its rollout on the cluster is not confirmed |

## Recent Changes
- **2026-12-09**: [memory-bank] merged per-unit banks (SERVER, base-context) into one bank.
- **2026-12-09**: [SERVER] `ea7cf79` user and room passwords hashed (`zt_pwd.c`), legacy plaintext rehashed on success; `-lcrypt` added.
- **2026-12-09**: [docs] `ea7cf79` README sections 1-4 aligned with code (single session token, mutual friends).
- **2026-12-09**: [SERVER] `67a947e` `ws_ping_tick()` pings WS every 30s; `epoll_wait` timeout 1s.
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
- [ ] Open PR for `feature/01/18`.

## Known Issues
- Password hash path untested end to end (unit test of `zt_pwd.c` only; local and Rocky 9).
- Outer proxy that cut idle WS at ~60s was never identified; ping hides it.
- Dead files in the SERVER tree: `zt_conn.c`, `zt_queue.c/.h`, `zt_sql.h`, `ZT_hdl.o`, `example`.
- CLIENT, WEB and deploy are not yet mapped in `source-map.md` and `logic.md`.
- Ceph slowness behind the Redis stalls was not diagnosed (`ceph status` not run).
