# wine-12-rc1 progress log (newest first)

## 2026-12-06 — Wine 12.0-rc1 bionic arm64ec layer (wine-12-rc1, building)
- Why: user asked for a Wine 12.0-rc1 layer for Bannerlator, tested on the Pocket FIT
  (Wine file manager + desktop, games, all AIO cube APIs).
- Base: WineHQ wine-12.0-rc1 (42c95e676ec8, released 2026-12-04 14:58 EST).
- Built: overlay feef444a (see commit message for the refit list). Strict patch loop.
- CI: build-wine12-rc1-sdk28.yml (artifact wine-12.0-rc1-arm64ec).
- Device test: not yet.
- Open/next: CI green -> install the .wcp in Bannerlator on the FIT -> new X11 container -> tests.
