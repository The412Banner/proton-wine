# PROGRESS LOG — staging/proton_10.34-GE/v17

Newest entry first. The full proton-wine log is PROGRESS_LOG.md on proton_11.0-2.

## 2026-11-29 — v19 SQUASH-MERGED into `proton_10.34-GE` (device-tested on the Pocket FIT Elite, parent CI green, NOT released)
- **Why:** user 2026-11-29 ~12:00 EST (Elite session): "squash and merge all 6 into their parents".
- **Merged:** c98f829a = squash of `staging/proton_10.34-GE/v19` (6 commits, head f6497e17); tree identical to the tested head (checked before push).
  Pushed 12:02 EST as a plain fast-forward. Backup: `refs/backup/20261129/proton_10.34-GE-before-v19-squash` = faa4cb08.
- **Device test (Pocket FIT Elite, 2026-11-28/29):** ARM64EC (f6497e17): Windows 10 desktop OK, 0 crashes, DiRT 180.3 fps vs v18 178.3; store apps fail exactly as on v18 (Wine 10 limits).
- **CI (parent):** run 46287342375 GREEN (12:02-12:24 EST), headSha c98f829a: build (aarch64, 28) success, release skipped (`if: false`); logs: same patch steps as the tested staging run 46229176438, 0 failed, verify-layer PASS.
- **Open / next:** release = user word (versionCode stays 18 until the release cut); release-note credits are in the squash
  commit message. Staging branch kept until the user says to delete it.

## 2026-11-24 — v17 layer, GE-Proton 10.0-34 arm64ec (staging/proton_10.34-GE/v17, building)

**Why:** user go 2026-11-23 ~23:20 EST: build v17 layers overnight and stage them for morning tests. No release,
no catalog change, no install.

**Base:** proton_10.34-GE b76055cc (v16, arm64ec only) = the Proton 10.0-4 tree + the GE-Proton game-fixes tier.

**Added:** the same seven source/patch commits as staging/proton_10.0/v17 (cherry-picked unchanged: ARM64EC code
map Wine 10 port of d4c9ffa7, unwind fixes fecf7376 + a188791d, their MARKERS rows, DiRT telemetry, offscreen
check cache on the Vulkan present path, WMA 8956410a), the Azure apt mirror pin (d48e30a1), versionCode 17.
Patch step simulated locally (make_requests + make_specfiles, PATCHES, MARKERS, GE tier 10/10): PASS.

**CI / staged files / device test:** pending; NOT device-tested.
