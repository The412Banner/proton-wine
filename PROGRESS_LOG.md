# PROGRESS LOG — staging/proton_10.34-GE/v17

Newest entry first. The full proton-wine log is PROGRESS_LOG.md on proton_11.0-2.

## 2026-12-22 — Layer v21 (versionCode 21) on `proton_10.34-GE`, commit 712c9db0
- Why: user: finish v21 (Start menu fix + unused Wayland drivers out + the typing signal already on this branch).
- arm64ec: 7 unused Wayland Turnip variants + their ICD files removed (about 100 MB less installed); the plain Turnip stays.
- versionCode 21 and the v21 description text.
- CI 51046518741 green; layer check PASS; files compared with v20 on GitHub: only the 14 driver files are gone.
- Device test (Odin 3 Portal, 11.0-19.1): arm64ec desktop on Wayland + X11, Start menu, Mono/Gecko, AIO, DiRT same speed as v20; x86_64: X11 desktop, Start menu, Registry Editor, Mono dialog, AIO 8/8 APIs, DiRT Showdown benchmark (49.7 avg / 24.1 min fps, Box64 COMPATIBILITY preset), normal exit, 0 FATAL.
- Not in v21: the GE hotfix list (user: on hold). DroidDeck-Proton 11.0-14.1 is replaced by 11.0-19.1 for both architectures.
- Open: release publish = user word (draft build-bionic-layers-20261222-v21).

## 2026-12-21 — Typing on/off signal for games that draw their own text boxes (staging/proton_10.34-GE/ime-typing, CI pending)
- Why: Bannerlator's phone keyboard comes up when a program shows a caret; games that draw their own text boxes
  (Absolver/UE4, Unity, SDL) give their window an input context only while a text box is selected (seen with
  WINEDEBUG=+imm). User: "build it into all our latest v20 layers", "make sure it's in all their latest parent branches".
- Change: win32u only (this Wine has no Wayland text input): driver entry + __wine_ime_input_active property for winhandler.exe. WINE_GDI_DRIVER_VERSION +1.
- Same change as staging/proton_11.19.1-DroidDeck/ime-typing aecb83a9, device-tested there 2026-12-21 (Absolver on
  the Odin: keyboard up on the name box, down on leaving). This layer: CI only so far.

## 2026-12-12 — v20 RELEASED (`proton_10.34-GE`, Latest, CI green, not device-tested)
- **Why:** user 2026-12-12 ~20:20 EST: "just build and release them like usual, add to bannerlator catalog" (device tests skipped by the user; the Odin test run was stopped before any result and cleaned up).
- **CI:** run 49047969515 GREEN (headSha `a30d39aa`); logs read: verify-layer PASS, versionCode=20, 0 errors, 0 patch failures.
- **Release:** proton-wine `build-bionic-layers-20261212-v20` (Latest, tag -> b28e8f77 = proton_11.0-2 cut commit, 10 files attached from the 6 CI runs by tmp/release-v20 run 49050743189, versionCode 20 checked inside each). Delivery copies: winlator-contents `bionic-layers-20261212-v20` (sha256 == build release); catalog rows v19 -> v20 in winlator-contents main 960712c.
- **Open:** in-app update v19 -> v20 not tested; tmp/release-v20 branch left (delete = user word).

## 2026-12-12 — v20 release cut (`proton_10.34-GE`, CI running, not released)
- **Why:** user 2026-12-12 ~20:00 EST (Odin session): "do it" (Proton 10 layers rebuilt as v20 too) + "v20 release using the same style and layout as previous v19 v18 v17 releases". Proton 10 left at v19 would sit under "Older" in Bannerlator's list (LayerList.kt:175-179 on BL main 4bacb3f2).
- **Built:** bcrypt zero IV fix cherry-picked from proton_11.14.1-DroidDeck 667f31eb (dlls/bcrypt/gnutls.c, applied unchanged; Wine 10 has the same init_cipher_handle code) + release-cut commit `a30d39aa` (workflow versionCode 19 -> 20 in both profiles, description gets a v20 note). No 16 KB change: Wine 10 already links its DLLs at 4 KB.
- **Backup:** `refs/backup/20261212/proton_10.34-GE-before-v20`.
- **CI:** run 49047969515 (headSha `a30d39aa`), result pending.
- **Device test:** pending (AYN Odin 3 Portal).
- **Open / next:** CI green + logs -> Odin smoke test -> v20 release (v19 layout) + winlator-contents mirror + catalog rows.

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
