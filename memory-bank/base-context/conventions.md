# Conventions

> Language: English only.
> Scope: rules that apply across components.

## Code
- C sources are `zt_*.c` / `zt_*.h` per component; shared headers in `src/common/` (included via `-I../common`).
- Comments: minimal, English only (Korean comments were translated in `6b7c8f2`). `README.md` and `docs/README.md` are Korean; memory-bank files are English.

## Build
- `make` in a component builds into `<component>/release/`; `make rb` moves the binary to `src/release/<NAME>`. CI runs `make -C src/CLIENT rb` and `make -C src/SERVER rb`.
- SERVER links `-lpthread -lhiredis`; local builds need `libhiredis-dev` (often built in a `gcc:12` podman container).
- Generated, not source: `*/release/`, `*.o`, `tags`, `src/log/`.

## Git
- Conventional Commits with optional scope (`feat(web):`, `fix(helm):`, `docs:`). Commit memory-bank changes separately, as `docs(memory-bank): update`.
- Branches `feature/<MM>/<DD>`; PRs target `main`. Push to `main` builds and pushes images; PRs build only.

## Operations
- Never change cluster or server files without user approval; production commands are read-only.
- Never put secrets or test accounts (`src/log/dev-accounts.txt`) into docs or the memory-bank.
