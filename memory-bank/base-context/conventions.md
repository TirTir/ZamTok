# Conventions

> Language: English only.
> Scope: rules that apply across units.

## Code
- C sources are `zt_*.c` / `zt_*.h` per unit; shared headers in `src/common/` (included via `-I../common`).
- Comments: minimal, English only. Korean comments are being translated (commit 6b7c8f2) because they break in some editors/terminals.
- User-facing docs (`README.md`, `docs/README.md`) are Korean; memory-bank files are English.

## Build
- Per unit: `make` builds into `<unit>/release/`; `make rb` moves the binary to `src/release/<UNIT>`. CI runs `make -C src/CLIENT rb` and `make -C src/SERVER rb`.
- Server links `-lpthread -lhiredis`; local builds need `libhiredis-dev`. Builds were often run in a `gcc:12` podman container.
- Generated, not source: `*/release/`, `*.o`, `tags`, `src/log/`.

## Git
- Commit style: Conventional Commits with optional scope (`feat(web):`, `fix(helm):`, `docs:`, `build:`, `chore(helm):`).
- Commit memory-bank changes separately from code, as `docs(memory-bank): update <unit>`.
- Work branches `feature/<MM>/<DD>`; PRs target `main`. Push to `main` builds and pushes images; PRs build only.

## Operations
- Never change cluster or server files without user approval; production commands are read-only.
- Never put secrets or test accounts (`src/log/dev-accounts.txt`) into docs or the memory-bank.
