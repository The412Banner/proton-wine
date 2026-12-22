# proton-wine PROGRESS_LOG (branches `proton_11.14-GE` and `staging/proton_11.14-GE/v17`)

Newest entry at the top. The main log lives on `proton_11.0-2`; this file covers the GE-Proton 11.0-14 layer only.

## 2026-12-22 — Layer v21 (versionCode 21) on `proton_11.14-GE`, commit 5b68ed95
- Why: user: finish v21 (Start menu fix + unused Wayland drivers out + the typing signal already on this branch).
- Start menu: the Windows 10 style menu lists the top-level folders again (AIO Graphics Test, System Tools).
- arm64ec: 7 unused Wayland Turnip variants + their ICD files removed (about 100 MB less installed); the plain Turnip stays.
- versionCode 21 and the v21 description text.
- CI 51047590533 green; layer check PASS; files compared with v20 on GitHub: only the 14 driver files are gone.
- Device test (Odin 3 Portal, 11.0-19.1): arm64ec desktop on Wayland + X11, Start menu, Mono/Gecko, AIO, DiRT same speed as v20; x86_64: X11 desktop, Start menu, Registry Editor, Mono dialog, AIO 8/8 APIs, DiRT Showdown benchmark (49.7 avg / 24.1 min fps, Box64 COMPATIBILITY preset), normal exit, 0 FATAL.
- Not in v21: the GE hotfix list (user: on hold). DroidDeck-Proton 11.0-14.1 is replaced by 11.0-19.1 for both architectures.
- Open: release publish = user word (draft build-bionic-layers-20261222-v21).

## 2026-12-21 — Typing on/off signal for games that draw their own text boxes (staging/proton_11.14-GE/ime-typing, CI pending)
- Why: Bannerlator's phone keyboard comes up when a program shows a caret; games that draw their own text boxes
  (Absolver/UE4, Unity, SDL) give their window an input context only while a text box is selected (seen with
  WINEDEBUG=+imm). User: "build it into all our latest v20 layers", "make sure it's in all their latest parent branches".
- Change: win32u driver entry + property, winewayland enables text input with the window as cursor rectangle. WINE_GDI_DRIVER_VERSION +1.
- Same change as staging/proton_11.19.1-DroidDeck/ime-typing aecb83a9, device-tested there 2026-12-21 (Absolver on
  the Odin: keyboard up on the name box, down on leaving). This layer: CI only so far.

## 2026-12-12 — v20 RELEASED (`proton_11.14-GE`, Latest, CI green, not device-tested)
- **Why:** user 2026-12-12 ~20:20 EST: "just build and release them like usual, add to bannerlator catalog" (device tests skipped by the user; the Odin test run was stopped before any result and cleaned up).
- **CI:** run 49047977695 GREEN (headSha `1905058e`); logs read: verify-layer PASS, versionCode=20, 0 errors, 0 patch failures.
- **Release:** proton-wine `build-bionic-layers-20261212-v20` (Latest, tag -> b28e8f77 = proton_11.0-2 cut commit, 10 files attached from the 6 CI runs by tmp/release-v20 run 49050743189, versionCode 20 checked inside each). Delivery copies: winlator-contents `bionic-layers-20261212-v20` (sha256 == build release); catalog rows v19 -> v20 in winlator-contents main 960712c.
- **Open:** in-app update v19 -> v20 not tested; tmp/release-v20 branch left (delete = user word).

## 2026-12-12 — v20 release cut (`proton_11.14-GE`, CI running, not released)
- **Why:** user 2026-12-12 ~20:00 EST (Odin session): "do it" (Proton 10 layers rebuilt as v20 too) + "v20 release using the same style and layout as previous v19 v18 v17 releases". Proton 10 left at v19 would sit under "Older" in Bannerlator's list (LayerList.kt:175-179 on BL main 4bacb3f2).
- **Built:** release-cut commit `1905058e`: the v20 description (V20_NOTE) now also names the bcrypt zero IV fix (was missing; the x86_64 note said "same code as v19", wrong since 667f31eb-style bcrypt fix is in both arches). versionCode was already 20.
- **Backup:** `refs/backup/20261212/proton_11.14-GE-before-v20`.
- **CI:** run 49047977695 (headSha `1905058e`), result pending.
- **Device test:** pending (AYN Odin 3 Portal).
- **Open / next:** CI green + logs -> Odin smoke test -> v20 release (v19 layout) + winlator-contents mirror + catalog rows.

## 2026-12-07 — bcrypt zero IV fix (`proton_11.14-GE`, parent CI GREEN, not device-tested, not released)
- **Why:** A Plague Tale: Requiem (BannerHub report from Aizen, S25 Ultra) dies on every save load in Bannerlator:
  `cbc.c:72: nettle_cbc_decrypt ... assertion "!(length % block_size)" failed`. The Bannerlator imagefs GnuTLS 3.8.9 is a
  Termux build with `--disable-hardware-acceleration`; its generic CBC code passes the IV size as the block size, so a bcrypt
  key without an IV gives block size 0 and nettle aborts. Reproduced natively on the Pocket FIT (no IV aborts, with IV works).
- **Change:** 5a705cf1143 = cherry-pick of proton_11.14.1-DroidDeck 667f31ebe1: dlls/bcrypt/gnutls.c init_cipher_handle() gives a
  non-GCM key without an IV a zero IV of the key block size (the accelerated GnuTLS path starts with a zeroed IV).
  Backup: `refs/backup/20261207/proton_11.14-GE-before-bcrypt-zero-iv` = b00f858660. User decision 2026-12-07 ~14:2x EST: the fix goes into each layer parent on top of the 16k/v20 work.
- **CI:** pushed after the GitHub Actions outage of ~14:14-15:03 EST (pushes in that window got no run).
- **CI result:** run 47907439663 GREEN, headSha cf9bc820 asserted: build (x86_64, 28) + build (aarch64, 28) success, release skipped; aarch64 log: same error/FAILED text count as the v20 build before the fix, gnutls.c compiled, 0 warnings on the changed lines.
- **Open:** device test; test build for the reporter; separate fix B = Bannerlator ships GnuTLS with hardware
  acceleration (branch fix/gnutls-accel).

## 2026-12-07 — v20 version number WITHOUT a release (`proton_11.14-GE`, rebuild pending, not released)
- **Why:** user 2026-12-07, shortly before 12:45 EST (FIT session): "also build the layers as v20 without a release as well". The usual
  rule (versionCode bump only in the release-cut commit) is set aside on the user's word; no GitHub release, no catalog row.
- **Change:** 706be7a4531 = workflow `"versionCode": 20` (profile.json + profile-wine.json) and a v20 description note (arm64ec:
  16 KB DLL blocks, about 300 MB smaller installed, same speed; x86_64: same code as v19). Backup:
  `refs/backup/20261207/proton_11.14-GE-before-v20-versioncode` = 4357b2cc.
- **CI:** run 47883037568 GREEN (done by 13:04 EST), headSha 399f4704 asserted, both arches, release skipped; aarch64 log 0 real errors.
  Artifacts: arm64ec + x86_64 profile.json versionCode 20 with the matching v20 note; arm64ec 16 KB blocks (760-769 DLLs).
- **Open:** release = user word ("cut it"); nothing published, no catalog row.

## 2026-12-07 — 16k file alignment MERGED into `proton_11.14-GE` (fast-forward, parent CI = rebuild, device-proven, not released)
- **Why:** user 2026-12-07 ~10:45 EST (FIT session): "merge to each layers main branch and rebuild".
- **Merged:** `proton_11.14-GE` fast-forwarded fa630b7a839 -> this commit (staging/proton_11.14-GE/file-align-16k head c86b61c1c4f + this log entry). Code change vs
  the parent = tools/winegcc/winegcc.c only (ARM64/ARM64EC default file_align 0x4000, section_align stays 0x10000).
  Backup: `refs/backup/20261207/proton_11.14-GE-before-file-align-16k` = fa630b7a839.
- **Proof level:** NOT device-tested (merged on the user's word before a device test; only the 14.1 layer with the same change is device-proven).
- **Parent CI:** run 47859576361 GREEN (2026-12-07, done by 11:28 EST), headSha 8be70f39 asserted: build (aarch64, 28) + build (x86_64, 28)
  success, release skipped; aarch64 log 0 real errors. arm64ec artifact: 116750187 B download, 682 MB unpacked, aarch64-windows
  347 MB, FileAlignment 769x 0x4000 / 19x 0x10000 / 1x 0x200, versionCode 19.
- **Open:** v20 release cut (versionCode 20, catalog) = user word.

## 2026-12-07 — 16k file alignment for ARM64 DLLs (branch `staging/proton_11.14-GE/file-align-16k`, CI GREEN, artifact checked, NOT device-tested, not merged)
- **Why:** user (FIT session, 2026-12-07 ~10:00 EST) "rebuild the v19 layers as v20 using this method" -> "1 and 2 for now on a
  new branch off each layer parent branch". Method proven on DroidDeck-Proton 11.0-14.1 (branch
  `staging/proton_11.14.1-DroidDeck/file-align-16k`, CI 47736633576; FIT A/B 2026-12-07: AIO 8 APIs + DiRT Showdown same
  fps/startup/RAM as v19, layer 943 -> 654 MB installed, container system32 734 -> 460 MB).
- **Change:** cherry-pick of e9714885 (`tools/winegcc/winegcc.c`: default file_align 0x4000 on ARM64/ARM64EC, section_align
  stays 0x10000). Base = `proton_11.14-GE` @ fa630b7a (v19 build commit fa630b7a; no code change on the parent since v19).
- **Scope:** only the arm64ec build changes (aarch64-windows DLLs); x86_64-windows and i386 already use 0x1000.
- **CI:** run 47849630062 GREEN, headSha 2b2ce1be asserted: build (aarch64, 28) + build (x86_64, 28) success, release skipped. aarch64 log:
  0 real errors (the 12 "FAILED" grep hits are STATUS_DLL_INIT_FAILED macro warnings + xinput "ok ... WAIT_FAILED" check
  lines, same 12 as the v19 build).
- **Artifact check (proton-arm64ec-sdk28):** download 116349344 B (v19 118043711); unpacked 682 MB (v19 985); aarch64-windows 347 MB (v19 650); FileAlignment 769x 0x4000, 19x 0x10000, 1x 0x200
  (the 19 at 64k are not winegcc-linked, e.g. light.msstyles, security.dll, apisetschema.dll, wmi.dll, mshtml.tlb).
  versionCode still 19 (bump = release cut).
- **Open:** device test, merge into `proton_11.14-GE`, v20 release = user word.

## 2026-11-29 — v19 SQUASH-MERGED into `proton_11.14-GE` (device-tested on the Pocket FIT Elite, parent CI green, NOT released)
- **Why:** user 2026-11-29 ~12:00 EST (Elite session): "squash and merge all 6 into their parents".
- **Merged:** 4e05663f = squash of `staging/proton_11.14-GE/v19` (46 commits, head 98e62f3f); tree identical to the tested head (checked before push).
  Pushed 12:02 EST as a plain fast-forward. Backup: `refs/backup/20261129/proton_11.14-GE-before-v19-squash` = d7d46378.
- **Device test (Pocket FIT Elite, 2026-11-28/29):** ARM64EC (cd7637c9): all 5 store apps open, 0 crashes, DiRT 179.0 fps vs v18 173.9. x86_64 (98e62f3f): desktop OK, Ubisoft OK, Vortex out of memory, Epic black window, DiRT 69.2 vs v18 67.0.
- **CI (parent):** run 46287330791 GREEN (12:02-12:39 EST), headSha 4e05663f: build (x86_64, 28) + build (aarch64, 28) success, release skipped (`if: false`); logs: arm64ec 117 patches applied, x86_64 103 (incl. the RpcSs patch), 0 failed, verify-layer PASS both.
- **Open / next:** release = user word (versionCode stays 18 until the release cut); release-note credits are in the squash
  commit message. Staging branch kept until the user says to delete it.

## 2026-11-28 — v19: up to date with DroidDeck-Proton 11.0-14.1 (staging/proton_11.14-GE/v19, CI green, NOT device-tested)
- **Why:** user 2026-11-28 (Elite session): bring every Bannerlator Wine layer up to date with DroidDeck-Proton 11.0-14.1
  since v18 (proton_11.14.1-DroidDeck 4ae06fc3, code == 19495b99); each layer keeps its own Wine base.
- **Built:** cd7637c9 — what went in and what was refitted: see the commit message.
- **CI:** run 46204244675 GREEN both legs (2026-11-28 19:41 EST); arm64ec log: 117 patches applied, all MARKERS ok, verify-layer PASS
  (kernel32 fast-forward thunks, clipboard socket, XP style; win10.msstyles where checked).
- **Device test:** NOT yet. Plan (user): own new container on the Pocket FIT Elite, Windows 10 desktop, Epic / Ubisoft
  Connect / GOG Galaxy / EA app / Vortex install + open + render, DiRT Showdown benchmark v18 vs this build. ARM64EC only;
  x86_64 built, not tested (later).
- **Open / next:** device test, then merge into the parent only on the user's word; versionCode stays 18 until the release cut.

## 2026-11-24 00:51 EST — v17 staging build GREEN and staged (`staging/proton_11.14-GE/v17` @ dcd87090, CI-green, NOT device-tested)
- **First builds:** parent push run 45329982897 (84da4aa9) FAILED on both legs in `dlls/wmvcore/async_reader.c`: GE video 0133 clears `active_start` / `active_duration`, members only GE's 0009 arcania patch adds (not carried). Staging run 45331633505 (ae29c527) cancelled for the same reason.
- **Fix:** parent `52e0d8cc` reverses 0133 (new commit, no force push); merged into staging as `dcd87090`.
- **CI:** staging push run **45332733791** (headSha dcd87090 asserted): build (aarch64, 28) success, build (x86_64, 28) success, release skipped (`if: false`). Logs read: arm64ec 72 patches SUCCESS, x86_64 64; every MARKER ok incl. all v17 rows; "All shipped features verified present"; GE game-fixes 15/15; verify-layer PASS on both (GE 11-14 picks: lsass.exe, WINE_DDRAW_MAXGAMETICKS, WINE_CURSOR_SCALE); lsteamclient check OK (arm64ec), absent (x86_64). Skipped steps are the arch-conditional ones only. Only warning: Node 20 deprecation. Parent rerun: push run **45332699209** (headSha 52e0d8cc asserted): aarch64 success, x86_64 success (its apt step sat on a slow mirror for ~30 min; the parent has no Azure pin, that is a v17 item), release skipped; 59 / 58 patches, markers ok, GE 15/15, verify-layer PASS on both, artifacts versionCode 16 (not staged).
- **Staged (host + device, sha256 equal on both, equal to the CI report):**
  - `/sdcard/Download/v17-layers/GE-proton-11.0-14-arm64ec-v17-dcd87090.wcp` 119947509 B, sha256 `e4bd863eb1db6d9e6c5459b7544bd4514478f264d9d3c2420086820dd0e91048`, profile Proton 11.0-14-arm64ec versionCode 17
  - `/sdcard/Download/v17-layers/GE-proton-11.0-14-x86_64-v17-dcd87090.wcp` 66351090 B, sha256 `a1036a5e350c32718ab73544a12119e17c6ffd1ec9afae04b5bcaee2efbd197a`, profile Proton 11.0-14-x86_64 versionCode 17
  - host copies in /root/src/dl/v17-layers/ (FILES.tsv rows added).
- **Not done (by design):** no release, no catalog change, no install, no device use.
- **Finding (not fixed, user decision):** with `WINENTSYNC=1` on userspace ntsync, `get_inproc_alert_fd()` stores the alert *handle* in `alert_fd`, and `pthread_exit_wrapper()` later `close()`s it as a file descriptor: every thread exit closes an unrelated fd of that number (fdsan abort risk on Android). Valve fixed the same pattern for fsync in 707bb01fbfc (CW-Bug-Id #28016). Pre-existing in every layer with our ntsync_userspace.patch.
- **RESUME:** user morning test of the staged arm64ec wcp (list in /root/src/dl/v17-draft/ge-11-14.md). Release / catalog / fast-forward decisions are the user's.

## 2026-11-24 — GE-Proton 11.0-14 layer + v17 fix set (`staging/proton_11.14-GE/v17`, built overnight, NOT device-tested)
- **Why (user, 2026-11-23 ~23:20 EST):** "build proton ge 11-14 and replace 11-9 with it ... putting 11-14 on its own parent branch like the others, no v17 release yet". Build overnight, stage for a morning test. No release, no catalog change, no install.
- **Base:** GloriousEggroll/proton-ge-custom tag GE-Proton11-14 (commit 777d72b4ae50, released 2026-11-23 05:19 EST) pins ValveSoftware/wine a47c73f52fd7 (2026-11-20), the same commit as GE-Proton11-13; a fast-forward of the 11.9-GE base 981e2f0b9007 by 125 commits.
- **Parent `proton_11.14-GE` (84da4aa9)** = `proton_11.9-GE` v16 a01a7c58 (every one of our commits kept as history) + merge Valve a47c73f52fd7 (one conflict, wg_transform.c) + android re-anchor of the sync.c / ntsync alert-fd hunks on Valve 707bb01fbfc + GE-Proton11-14 tiers, applied like the 11-9 ones (in-tree, verbatim, GE order, fuzz 2): wine-hotfixes (29 patch files + llvm-libc pair), 2 hand ports from our DroidDeck-Proton line (B8G8R8A8_UNORM first, winewayland animated cursors), video (13 standalone), ACE anti-cheat (7, in-tree because lsass is a new program), game-fixes tier +2 (ddraw max game ticks, X cursor scale, build-time). Skips and reasons are in each tier commit message. Source checks (MARKERS) + verify-layer checks for the merge and the picks; workflow `build-ge-proton-11.0-14.yml` (versionName 11.0-14, versionCode 16 on the parent).
- **v17 on top (this branch), one commit per item:** EC code map for 47-bit addresses (d4c9ffa7), ARM64EC unwind no-progress stop (fecf7376) and stack-pointer check (a188791d), DiRT 3 / Showdown telemetry sendto, winex11 offscreen check cache (opt-in WINE_OFFSCREEN_CHECK_MS), WMA cutscene audio (8956410a), GameNative #119, #128, #133 (with #131), #67 without its sechost part, DroidDeck-Proton #34, MARKERS for the in-tree fixes, Azure apt mirror pin (d48e30a1's change), versionCode 17. Not taken (user list): GameNative #122, #142, #102, ntsync v0.2.0, #124, #126, #135.
- **Local check (before push):** export of the tree + build-step PATCHES fail-hard + MARKERS (bash-evaluated) + apply-ge-patches.sh: arm64ec 72 patches / 65 markers, x86_64 64 / 50, GE game-fixes 15/15; only miss = DirectAudio (a submodule, not in the export).
- **CI:** parent push run 45329982897 (headSha 84da4aa9). Staging run: see the next entry.
- **Device:** none. Staging target: /sdcard/Download/v17-layers/GE-proton-11.0-14-<arch>-v17-<sha8>.wcp.
- **Open:** morning test (list in /root/src/dl/v17-draft/ge-11-14.md); release decision is the user's.
