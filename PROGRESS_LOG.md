# proton-wine PROGRESS_LOG (branches `proton_11.14.1-DroidDeck`, `proton_11.14-GE` and their staging branches)

Newest entry at the top. The main log lives on `proton_11.0-2`; this file covers the GE-Proton 11.0-14 layer and, on
`proton_11.14.1-DroidDeck`, the DroidDeck-Proton 11.0-14.1 layer built on it.

## 2027-01-01 — Files closed twice (same branch, not merged, not released)
- crypt32/unixlib.c: each certificate file was closed twice, 145 times in a row on Android; another thread's fresh file, socket or event could be hit. Most likely the cause of six Tomb Raider crashes of a DirectGames tester (Mali G57) and of Forza Horizon 4's (DirectGames #47): "fdsan: attempted to close file descriptor N ... actually owned by FILE*". As in newer Wine. Commit, not a patch file.
- update_esync_list_in_section.patch: with esync an object's fd is put in the list inside the section NtClose() uses, the type last. Before, a handle closed at the same moment could leave the next object with the old fd, or close a number of somebody else. Found by reading, never seen.

## 2027-01-01 — Update 1 without the short sleeps in yield loops (same branch, not merged, not released)
- Out: android/patches/update_idle_yield_sleep.patch (939daa48 + b8fe2133 of DroidDeck-Proton) and its two source checks. Nothing else differs from 3ba7c0f1.
- Why: it saved nothing where we measured (Horizon's menu at 60 fps: 105 % of a core with and without), and it is suspected of making DirectX 7 25 % slower on the Odin 3 Portal (8390 -> 6279 a second; on the Red Magic no difference, its kernel lets such loops sleep by itself). Not proven yet.

## 2026-12-31 — Update 1 for DirectGames (staging/proton_11.19.1-DroidDeck/update-1, not merged, not released)
- Why: user: "the best of DroidDeck-Proton, the latest Proton GE and CachyOS, small, all our fixes kept; an update, not a replacement". Base stays da03271e (v21).
- Compared with the FINISHED source (tree + android/patches + ge-patches), patch by patch: DroidDeck-Proton 11-19.12 (c4e5ad9a), GE-Proton11-20 against 11-19, Valve 1d4d61c6, CachyOS 1737d8b1.
- In, as commits with their authors: reparse lookup in one pass, registry flushed before renaming, x64 system for x64 programs, connect again when the old server ends, own version info of native files, OpenGL context of an ended thread, services start early, own-process writes told to the translator, window lists of dying windows, icon and scaled surface locks, wined3d backup window, named pipe questions, small DirectInput/ddraw/mci/kernel32 ones; Valve: thread pool idle time, high FP registers of ARM64 contexts, font matrix sign, d3dxof text, msi; CachyOS: dsound denormals, winmm, dmsynth, dmime, HID report length.
- In, as android/patches/update_*.patch (they touch files patched there): case folding storage remembered, reserved file views past the end, own thread queries without the server (memfd by system call: Android's libc has it from 11 on, the build targets 9), yield loops sleep 50 us after 4 ms (WINE_IDLE_YIELD_SLEEP_US=0 = off; first step before our Sleep(0) throttle), data and code pages of our DLLs shared between ARM64 processes (arm64ec build only; WINE_DISABLE_SHARED_CODE=1).
- From DirectGames' fixes.py: raw input device list, concurrent vectors, CredEnumerate (only its anti-cheat Wine had them).
- Not in, and why: see the table in the owner's notes (directgames-wine-update-table): private timers and reused events (other sync code), write protection of code pages with a flag of its own, image cache file, kernel ntsync ones, X11/Wayland/NVIDIA/VR.
- CI 53071848011 (9ac7031f) green for both kinds, log read. Build 2 with the three DirectGames fixes: 53075723372.

## 2026-12-22 — Layer v21 (versionCode 21) on `proton_11.19.1-DroidDeck`, commit bccc1dc1
- Why: user: finish v21 (Start menu fix + unused Wayland drivers out + the typing signal already on this branch).
- Start menu: the Windows 10 style menu lists the top-level folders again (AIO Graphics Test, System Tools).
- arm64ec: 7 unused Wayland Turnip variants + their ICD files removed (about 100 MB less installed); the plain Turnip stays.
- versionCode 21 and the v21 description text.
- CI 51046516769 green; layer check PASS; files compared with v20 on GitHub: only the 14 driver files are gone.
- Device test (Odin 3 Portal, 11.0-19.1): arm64ec desktop on Wayland + X11, Start menu, Mono/Gecko, AIO, DiRT same speed as v20; x86_64: X11 desktop, Start menu, Registry Editor, Mono dialog, AIO 8/8 APIs, DiRT Showdown benchmark (49.7 avg / 24.1 min fps, Box64 COMPATIBILITY preset), normal exit, 0 FATAL.
- Not in v21: the GE hotfix list (user: on hold). DroidDeck-Proton 11.0-14.1 is replaced by 11.0-19.1 for both architectures.
- Open: release publish = user word (draft build-bionic-layers-20261222-v21).

## 2026-12-20 — Typing on/off signal for games that draw their own text boxes (staging/proton_11.19.1-DroidDeck/ime-typing, CI pending)
- Why: Bannerlator's phone keyboard pops up when a program shows a caret; games that draw their own name boxes
  (Absolver/UE4, Unity, SDL) never do. Watched on the Odin with WINEDEBUG=+imm: Absolver calls
  ImmAssociateContext(hwnd, NULL) at start, ImmAssociateContext(hwnd, ctx) when its name box is selected and
  NULL again when it is left (3 of 3 times).
- Change: win32u NtUserAssociateInputContext, when the focused window's context goes NULL <-> set, calls a new
  user driver entry pSetIMEInputActive(hwnd, active) and sets the top-level property __wine_ime_input_active
  (2 on, 1 off) for programs outside the process. WINE_GDI_DRIVER_VERSION 110. winewayland: on = text input
  enabled with the window as cursor rectangle (the compositor shows a keyboard), off = disabled.
- Base: proton_11.19.1-DroidDeck 695ffef8 (= v20 DroidDeck-Proton 11.0-19.1 in Bannerlator).
- CI 50713211867 green (x86_64 + aarch64). Device test 2026-12-21 06:02 EST, Odin, Bannerlator 65fb534f, Wayland:
  4 files swapped into the installed 11.0-19.1 arm64ec v20 layer (win32u.so, winewayland.so, winex11.so, wineps.so;
  the rest of the layer is the same code). Absolver name box: keyboard shown at once (cursor rect 0,0 1280x720),
  hidden on leaving, again on the second pick; 0 FATAL. Typing into the box not yet checked. Not merged.

## 2026-12-16 — DroidDeck-Proton 11.0-19.1 arm64ec RELEASED for Bannerlator in v20 (`proton_11.19.1-DroidDeck`, replaces 11.0-14.1 arm64ec in the catalog)
- **Why:** user 2026-12-16 ~05:15 EST: "push 11-19.1 droiddeck layer arm live" (arm64ec only).
- **File:** the Odin-tested CI bytes (run 49541584989, `cab24cd7`, prerelease build-bionic-layers-20261215-ge1119 sha 8a65241f) with only `profile.json` description changed ("11.0-19.1 (work in progress, not released):" -> "11.0-19.1:"; all other 2627 tar members byte-identical, checked) -> `DroidDeck-proton-11.0-19.1-arm64ec.wcp` sha256 114edd6b...40 (116,372,698 B). Workflow text matched in 57f91e60 [skip ci].
- **Release:** attached to proton-wine `build-bionic-layers-20261212-v20` and winlator-contents `bionic-layers-20261212-v20` (digests == local sha); tags + Latest unchanged; notes got a top "Update 2026-12-16" section. 11.0-14.1 files kept in both releases.
- **Catalog:** winlator-contents main fff23dba: arm64ec row -> verName "DroidDeck-Proton-11.0-19.1-arm64ec (v20)", verCode 20, versionName 11.0-19.1-arm64ec (backup refs/backup/20261216/main-before-ddp-191 = f2637d77); raw catalog serves it (05:31 EST); x86_64 row stays 11.0-14.1.
- **Device test (Odin 3 Portal, BL 3.4.0):** in-app update 14.1 -> 19.1 + revert, AIO 8 APIs x2 (same speed as 14.1, 32/32 launches, 0 fatal), user: Brawlhalla, Horizon Zero Dawn, STAR WARS Jedi: Survivor (Steam + EA) in Container-1. Jedi first failed = Bannerlator steam.db install_dir rewritten to a wrong folder name (not the layer; fixed on device). Stable MAC patch identical to 14.1.
- **Open:** x86_64 19.1 not released/tested; fresh-container SteamLite start froze once in a test container (cause unknown).

## 2026-12-15 — DroidDeck-Proton 11.0-19.1 as the Bannerlator layer: Odin test in Bannerlator (`proton_11.19.1-DroidDeck` cab24cd7, prerelease build-bionic-layers-20261215-ge1119, not released for Bannerlator)
- **Why:** user 2026-12-15 ~23:3x EST: build the new DroidDeck-Proton for Bannerlator to update DroidDeck-Proton 11-14.1 like before; then "test it" on this device (AYN Odin 3 Portal).
- **Facts (checked live):** this branch = every `proton_11.14.1-DroidDeck` commit (compare: ahead 195, behind 0) + OG Xbox fixes + stable MAC + CachyOS picks + Valve 7f082c6b. Prerelease wcps sha-checked (arm64ec 8a65241f). profile.json: versionName 11.0-19.1-arm64ec, versionCode 20, description starts "DroidDeck-Proton" -> Bannerlator offers it as an update for 11.0-14.1 (LayerLine.sameLine/isNewer). Description still ends "work in progress, not released" (fix at release cut). Keep versionCode 20 (LayerList: lower verCodes go to "Older").
- **Device test plan (Odin, Bannerlator 3.4.0 com.tencent.ig):** kit /sdcard/Download/v191test (layers + prefix plain tars, inst/newc/sw/bench scripts from v20test). Install 19.1 arm64ec + x86_64 like the app (inst.sh) -> new test container xuser-3 on 14.1 v20 -> DiRT Showdown bench on 14.1 -> in-app "Update" on the Containers screen -> bench on 19.1 -> Brawlhalla (SteamLite) start -> x86_64 container xuser-4 on 19.1 + DiRT. Container-1 untouched.
- **Resume / undo:** test containers xuser-3/4 and layers 11.0-19.1-*-20 can be removed when BL is stopped (rm -rf as root); Container-1 + 14.1 layers untouched.
- **Device test:** running.

## 2026-12-15 — reconcile: OG Xbox + stable MAC pin merged with the parent (`staging/proton_11.14.1-DroidDeck/reconcile`, CI green, not device-tested, not released)
- **Why:** prep for the DroidDeck Bionic layer on GE-Proton11-19. The layer DroidDeck ships (Droid-Deck/DroidDeck `tools/bionic-runtime/build.sh:47`, prerelease `build-bionic-layers-20261212-ogxbox-stablemac`) is `8e23ab05` = `1a5735e7` + 13 commits; `proton_11.14.1-DroidDeck` (`067aba2b`) is 92 commits ahead of it and lacks those 13. One tree must have both before the port, or one side is lost.
- **Built:** `dab98b46` = `merge --no-ff 8e23ab05` into `067aba2b`. Code delta identical to the pin's. Conflicts only in both build-step scripts: `8e23ab05` (stable MAC) is a cherry-pick of `83b31019`, already here (patch file identical); resolved to this branch's lists and markers (stable MAC listed once). Parent branch not touched.
- **Backups:** `refs/backup/20261215/proton_11.14.1-DroidDeck-before-reconcile` = `067aba2b`, `refs/backup/20261215/ogxbox-stablemac` = `8e23ab05`.
- **CI:** run 49526821461 GREEN (headSha `dab98b46` asserted; both legs success, release skipped). Logs: 117/117 + 103/103 android patches, all source markers, GE game-fixes 15/15, verify-layer PASS both legs, 0 errors. arm64ec wcp 116,775,216 B sha256 58053684…; x86_64 66,464,228 B sha256 202185a4…; versionCode 20 (unchanged).
- **Device test:** none.
- **Open / next:** Bionic layer on Valve 7f082c6b (GE-Proton11-19 base) on a new wip branch; trial merge has 2 conflicts (crypt32 chain.c -> Valve, mfreadwrite reader.c by hand) and 2 android patches to re-port (DiRT telemetry, GameNative #119 receive fast path).

## 2026-12-12 — v20 RELEASED (`proton_11.14.1-DroidDeck`, Latest, CI green, arm64ec code device-tested on the FIT 12-07)
- **Why:** user 2026-12-12 ~20:20 EST: "just build and release them like usual, add to bannerlator catalog" (device tests skipped by the user; the Odin test run was stopped before any result and cleaned up).
- **CI:** run 49047975996 GREEN (headSha `007ddea0`); logs read: verify-layer PASS, versionCode=20, 0 errors, 0 patch failures.
- **Release:** proton-wine `build-bionic-layers-20261212-v20` (Latest, tag -> b28e8f77 = proton_11.0-2 cut commit, 10 files attached from the 6 CI runs by tmp/release-v20 run 49050743189, versionCode 20 checked inside each). Delivery copies: winlator-contents `bionic-layers-20261212-v20` (sha256 == build release); catalog rows v19 -> v20 in winlator-contents main 960712c.
- **Open:** in-app update v19 -> v20 not tested; tmp/release-v20 branch left (delete = user word).

## 2026-12-12 — v20 release cut (`proton_11.14.1-DroidDeck`, CI running, not released)
- **Why:** user 2026-12-12 ~20:00 EST (Odin session): "do it" (Proton 10 layers rebuilt as v20 too) + "v20 release using the same style and layout as previous v19 v18 v17 releases". Proton 10 left at v19 would sit under "Older" in Bannerlator's list (LayerList.kt:175-179 on BL main 4bacb3f2).
- **Built:** release-cut commit `007ddea0`: the v20 description (V20_NOTE) now also names the bcrypt zero IV fix (was missing; the x86_64 note said "same code as v19", wrong since 667f31eb-style bcrypt fix is in both arches). versionCode was already 20.
- **Backup:** `refs/backup/20261212/proton_11.14.1-DroidDeck-before-v20`.
- **CI:** run 49047975996 (headSha `007ddea0`), result pending.
- **Device test:** pending (AYN Odin 3 Portal).
- **Open / next:** CI green + logs -> Odin smoke test -> v20 release (v19 layout) + winlator-contents mirror + catalog rows.

## 2026-12-07 — bcrypt zero IV fix (`proton_11.14.1-DroidDeck`, parent CI GREEN, DEVICE-PROVEN on the FIT (test program), not released)
- **Why:** A Plague Tale: Requiem (BannerHub report from Aizen, S25 Ultra) dies on every save load in Bannerlator:
  `cbc.c:72: nettle_cbc_decrypt ... assertion "!(length % block_size)" failed`. +bcrypt trace: AES key from a SHA1 hash,
  `BCryptDecrypt` 1200 bytes, no IV, BCRYPT_BLOCK_PADDING. The Bannerlator imagefs GnuTLS 3.8.9 is a Termux build with
  `--disable-hardware-acceleration` (termux-packages packages/libgnutls/build.sh); its generic CBC code passes the IV size as
  the block size (gnutls lib/nettle/cipher.c _cbc_decrypt), so no IV = block size 0 and nettle aborts. Reproduced natively on
  the Pocket FIT with the imagefs libgnutls/libnettle: no IV aborts with the same assertion, with an IV it works.
- **Change:** 667f31ebe18 dlls/bcrypt/gnutls.c init_cipher_handle(): a non-GCM key without an IV gets a zero IV of the key
  block size (the accelerated GnuTLS path starts with a zeroed IV). Covers encrypt and decrypt, CBC/ECB/CFB.
  Backup: `refs/backup/20261207/proton_11.14.1-DroidDeck-before-bcrypt-zero-iv` = 21e61a0745. User decision 2026-12-07 ~14:2x EST: the fix goes into each layer parent on top of the 16k/v20 work.
- **CI:** commits made through the GitHub contents API (fix + 2 log commits) started no run at all (no check suite); this git push starts the parent build. That push (149db442) fell in the GitHub Actions outage of ~14:14-15:03 EST and got no run; re-pushed after it.
- **CI result:** run 47907650654 GREEN (attempt 2: attempt 1's runners hung 77 min after the outage, cancelled), headSha b1a49b0e asserted: build (x86_64, 28) + build (aarch64, 28) success, release skipped; aarch64 log: same error/FAILED text count as the v20 build before the fix, gnutls.c compiled, 0 warnings on the changed lines.
- **Device test (Pocket FIT, 2026-12-07 16:44 EST):** this build's arm64ec layer installed in Bannerlator as 11.0-14.1-arm64ec-2001 (test
  versionCode), throwaway container 4 = copy of container 3; imagefs GnuTLS unchanged (old Termux build 56377c88). Test program
  bcrypt-test.exe (the game's calls: AES-128 key, encrypt 1184 + decrypt 1200 bytes, no IV, BCRYPT_BLOCK_PADDING): ciphertext matches the
  openssl AES-128-CBC zero-IV reference, decrypt OK, plaintext matches, no crash (0 nettle lines, 0 FATAL). Same program on the v19
  layer in the same app (16:22): decrypt aborts with the nettle assertion. Not tested with the game itself.
- **Open:** device test (repro exe through Wine on the FIT); test build for the reporter; Wine 10 parents not
  changed yet (scope asked); separate fix B = rebuild the imagefs GnuTLS with hardware acceleration.

## 2026-12-07 — v20 version number WITHOUT a release (`proton_11.14.1-DroidDeck`, rebuild pending, not released)
- **Why:** user 2026-12-07, shortly before 12:45 EST (FIT session): "also build the layers as v20 without a release as well". The usual
  rule (versionCode bump only in the release-cut commit) is set aside on the user's word; no GitHub release, no catalog row.
- **Change:** 317c07bf2d1 = workflow `"versionCode": 20` (profile.json + profile-wine.json) and a v20 description note (arm64ec:
  16 KB DLL blocks, about 300 MB smaller installed, same speed; x86_64: same code as v19). Backup:
  `refs/backup/20261207/proton_11.14.1-DroidDeck-before-v20-versioncode` = 2989bdc1.
- **CI:** run 47883145729 GREEN (done by 13:04 EST), headSha 41a17a06 asserted, both arches, release skipped; aarch64 log 0 real errors.
  Artifacts: arm64ec + x86_64 profile.json versionCode 20 with the matching v20 note; arm64ec 16 KB blocks (760-769 DLLs).
- **Open:** release = user word ("cut it"); nothing published, no catalog row.

## 2026-12-07 — 16k file alignment MERGED into `proton_11.14.1-DroidDeck` (fast-forward, parent CI = rebuild, device-proven, not released)
- **Why:** user 2026-12-07 ~10:45 EST (FIT session): "merge to each layers main branch and rebuild".
- **Merged:** `proton_11.14.1-DroidDeck` fast-forwarded d3710d8522d -> this commit (staging/proton_11.14.1-DroidDeck/file-align-16k head c8721d5d8dc + this log entry). Code change vs
  the parent = tools/winegcc/winegcc.c only (ARM64/ARM64EC default file_align 0x4000, section_align stays 0x10000).
  Backup: `refs/backup/20261207/proton_11.14.1-DroidDeck-before-file-align-16k` = d3710d8522d.
- **Proof level:** device-proven on the Pocket FIT 2026-12-07 (AIO 8 APIs + DiRT Showdown A/B vs v19: same fps/startup/RAM).
- **Parent CI:** run 47859619818 GREEN (2026-12-07, done by 11:28 EST), headSha 4b5c8f34 asserted: build (aarch64, 28) + build (x86_64, 28)
  success, release skipped; aarch64 log 0 real errors. arm64ec artifact: 116348239 B download, 682 MB unpacked, aarch64-windows
  347 MB, FileAlignment 769x 0x4000 / 19x 0x10000 / 1x 0x200, versionCode 19.
- **Open:** v20 release cut (versionCode 20, catalog) = user word.

## 2026-12-06 — 16k file alignment test layer (branch `staging/proton_11.14.1-DroidDeck/file-align-16k`, CI GREEN, DEVICE-PROVEN on the FIT (AIO), not merged)
- **Why:** user (FIT session, 21:2x EST): Bannerlator Wine layers leaner -> "test layer build it". The v19
  DroidDeck-Proton 11.0-14.1 arm64ec layer unpacks to 985 MB; 788 of 789 aarch64-windows DLLs carry 64k file
  alignment (upstream e2686a5dffe sets section_align 0x10000 on ARM64 and file_align follows it), 627 MB on disk.
- **Change:** e9714885 `tools/winegcc/winegcc.c`: default file_align 0x4000 on ARM64/ARM64EC (section_align stays
  0x10000). Base = parent d3710d85 = the commit the v19 release built (run 46292048837), so the only difference vs v19
  is the file alignment.
- **Why 16k (not 4k/32k/64k):** Android kernels use 4k or 16k pages (FIT, Elite, Red Magic 12 measured 4 kB);
  ntdll/unix/virtual.c maps a section straight from the file when its offset is a multiple of the host page, else
  it pread-copies it into private memory. 16k keeps the direct mapping on 4k and 16k kernels; 4k would copy on 16k
  kernels; ARM64 has no 32k page size, so 32k only keeps more padding. server/mapping.c sets ImageMappedFlat from the
  section alignment (unchanged), so the flat path (virtual.c:3325 FileAlignment == SectionAlignment) is not used.
- **Estimate (v18 file, script):** aarch64-windows 597 MB at 64k -> ~404 MB at 32k, ~314 MB at 16k, ~248 MB at 4k.
- **Test plan:** check every aarch64-windows DLL has FileAlignment 0x4000, layer unpacked size vs v19, then on the FIT
  in Bannerlator: same game + container on v19 vs this layer: start time, PSS of the Wine processes, fps, logcat FATAL.
- **CI:** run 47736633576 GREEN (21:35-22:11 EST), headSha 84e28461 asserted: build (aarch64, 28) + build (x86_64, 28)
  success, release skipped (test branch). Cold caches (wine-tools rebuilt because tools/ changed); log: GE patches
  applied and verified, no errors.
- **Artifact check (proton-arm64ec-sdk28, `DroidDeck-Proton-11.0-14.1-arm64ec.wcp`):** download 116.3 MB (v19 119.5 MB);
  unpacked 682 MB vs v19 985 MB (-303 MB, -31 %); aarch64-windows 789 PE = 324 MB (v19 627 MB): 769 at FileAlignment
  0x4000, 19 still 0x10000 (not winegcc-linked: light.msstyles, security.dll, apisetschema.dll, wmi.dll, mshtml.tlb, ...),
  1 at 0x200; SectionAlignment 0x10000 on 788 (unchanged). i386-windows unchanged (0x1000).
- **Staged for Bannerlator:** profile.json versionCode 19 -> 1916 + "TEST 16k file alignment" description so it installs
  beside v19 (entry Proton-11.0-14.1-arm64ec-1916); the other 2575 files byte-identical to the CI artifact (content hash
  checked). `/sdcard/Download/Bannerlator-Wine-14.1-arm64ec-filealign16k-84e28461.wcp` 116348529 B, sha256
  bea1c3fbac8873fc897aa27078b41b5218b7a973347d4b90dcf7f069104a832a (host == device).
- **Per container too:** each BL container keeps full copies of the builtin PEs in system32 (FIT: 14.1 container 738 MB,
  Wine 12 container 660 MB), refreshed only at creation or by BL's ContainerLayerUpdater, so the saving repeats per
  container.
- **2026-12-07 ~04:0x EST, user picked option 2** (new container on the test layer, AIO only, existing containers untouched):
  test layer installed into Bannerlator on the Pocket FIT as `contents/Proton/11.0-14.1-arm64ec-1916` (root extract,
  BL closed; owner/modes/label as BL's own install; 2576 files, 14 links, 39 dirs). On device: 653 MB vs v19 943 MB.
  Undo: delete that folder with BL closed. User creates two fresh containers (test layer + v19 reference, same
  defaults); harness `/sdcard/Download/perf-harness/bench-fa16.sh <tag> "<cidA> <cidB>"` (AIO --cube per API, A/B
  alternating, start time, PSS file/anon, system32 size, FATAL check; fan-max before, fan-restore after).
- **2026-12-07 ~04:3x-05:0x EST, device handed over ("use root to adjust them yourself", "device is yours test as
  needed"):** container 4 (made by the user on v1916) renamed fa16-test; container 5 v19-ref = copy of 4 switched to
  v19 the way Bannerlator's ContainerLayerUpdater does it (wineVersion, patternVersion/dxwrapper extras cleared, builtin
  copies refreshed from v19: 1429 written, 638 non-builtin kept) + icu.dll/tabtip.exe/winex11.drv from v19. system32:
  test 460 MB vs v19 725 MB (user's older v19 container 735 MB). FileAlignment in container 5: 720 at 64k, only BL's
  three bannerin_wine_* wrapper copies at 16k (rewritten by BL per launch when that feature is on; off here).
- **A/B result (2026-12-07 04:33-04:52 EST, Pocket FIT, Bannerlator cf0ec0d4 code, fan max):** AIO standalone --cube,
  8 APIs x 2 passes, containers alternating (order swapped on pass 2): 34/34 launches ok, 0 logcat FATAL, 0 crash-buffer
  lines, every screenshot shows the cube. fps 16k vs v19, mean of per-API differences: avg -0.16 % (each API within
  +-0.8 %), 1 % low +0.40 % (within -2.5..+3.8 %, run spread up to 2 %) = no difference. Startup, Bannerlator log "Wine
  start -> first client frame presented": median 1.25 s vs 1.27 s. RAM 8 s into each run (smaps_rollup over all app
  processes): PSS 601.5 vs 604.5 MB, anon 500 vs 503 MB, file 86 vs 86 MB (no sign of DLLs being copied into RAM).
  Container system32 after the runs: 460 MB vs 734 MB. Results on the device: /sdcard/Download/perf-harness/results/fa16-ab-1207/.
- **Proof level:** device-proven on the Pocket FIT for the AIO test (8 APIs). Not tested: real games, the other 5 v19
  layers, a 16k-page kernel.
- **DiRT Showdown A/B (2026-12-07 05:10-05:23 EST, same two containers, user ask):** both containers given Container-1's
  OpenAL32.dll (system32 + syswow64; DiRT needs it, user reminder after a first attempt hung without it) and DiRT
  hardware settings; built-in benchmark (Nevada route_2), 1 warm-up each + 3 rounds with the order swapped: 8/8 ok,
  0 FATAL, every screenshot shows the race. avg fps 16k 98.97 vs v19 98.33 (+0.66 %, run spread 2.2-2.4 %), min fps
  71.58 vs 71.39; Wine start -> first frame 2.18 vs 2.26 s; RAM 60 s into the race PSS 1467 vs 1468 MB (anon 1335 vs
  1333, file 101 vs 104). Device at thermal status 3 from the second launch on (same for all measured runs).
- **Open:** merge into `proton_11.14.1-DroidDeck` / port to the other layers / release = user word.

## 2026-11-29 — v19 SQUASH-MERGED into `proton_11.14.1-DroidDeck` (device-tested on the Pocket FIT Elite, parent CI green, NOT released)
- **Why:** user 2026-11-29 ~12:00 EST (Elite session): "squash and merge all 6 into their parents".
- **Merged:** e4fb23e8 = squash of `staging/proton_11.14.1-DroidDeck/v19-x86` (1 commit, head 8fe94788); tree identical to the tested head (checked before push).
  Pushed 12:02 EST as a plain fast-forward. Backup: `refs/backup/20261129/proton_11.14.1-DroidDeck-before-v19-squash` = 4ae06fc3.
- **Device test (Pocket FIT Elite, 2026-11-28/29):** ARM64EC (19495b99): desktop OK, Epic/Ubisoft/GOG/EA/Vortex open (Epic needs one restart after its self-update), DiRT Showdown 186.5 fps vs v18 186.2. x86_64 (8fe94788): desktop OK on the default preset, Ubisoft OK, Vortex OK, Epic black window, DiRT 67.3 vs v18 68.6.
- **CI (parent):** run 46287328013 GREEN (12:02-12:12 EST), headSha e4fb23e8: build (aarch64, 28) + build (x86_64, 28) success, release skipped (`if: false`); logs: arm64ec 117 patches applied, x86_64 103 (incl. the RpcSs patch), 0 failed, verify-layer PASS both.
- **Open / next:** release = user word (versionCode stays 18 until the release cut); release-note credits are in the squash
  commit message. Staging branch kept until the user says to delete it.

## 2026-11-28 — win10 MERGED into proton_11.14.1-DroidDeck + Windows 10 style made the DEFAULT (merged, default change NOT device-tested)
- 12:3x EST, user "merge it all": proton_11.14.1-DroidDeck fast-forwarded b53c266f -> 859f6fdd (win10 rounds 1-13 +
  logs); backup refs/backup/20261128/proton_11.14.1-DroidDeck-before-win10; parent CI 46170494803 GREEN.
- User picked option 1 "make win10 the default": 19495b99 = explorer xp_load_settings and win32u
  get_xp_frame_colors start in the Windows 10 style when HKCU\Software\Wine\Explorer\Taskbar has no Style value;
  Style xp / classic (Display Properties) and WINE_TASKBAR_STYLE still pick XP / Classic; win32u now reads
  WINE_TASKBAR_STYLE too (frames follow the taskbar). CI 46171568343 GREEN.
- Merged on the user's word ("merge") before a device test (screen busy with the camera work): FF 859f6fdd ->
  19495b99, backup refs/backup/20261128/proton_11.14.1-DroidDeck-before-win10-default.
- Proof level: CI-green, NOT device-tested. Test to do: container without a Style value opens in Windows 10;
  Style=xp still gives XP.
- Other 5 layers: not done. No release.

## 2026-11-28 — win10 rounds 9-13: dark-mode leftovers (branch staging/proton_11.14.1-DroidDeck/win10, device-proven on FIT, not merged)
- Why: user screenshots "still some stuff not following dark theme" (Control Panel, Notepad) + "don't stop until
  everything works correctly and looks proper".
- Round 9 de503c7c: msstyles [Status] BorderFill (dark status bars), [ListView]/[ListBox]/[TreeView] dark borders;
  console task icon fallback order.
- Round 10 90fbac27 (CI 46128796849): NEW patch dlls_shell32_control.c_window_background.patch (Control Panel class
  brush WHITE_BRUSH -> COLOR_WINDOW+1; the white strip round its list); task icon order window icon -> class
  icon -> file icon -> fallback.
- Round 11 71b3034a (CI 46130276270): control.exe has no icon but ExtractIconExW still returns blank handles (probe:
  extract=0, big/small non-NULL; cross-process GetClassLongPtr = 0) -> win10 drops them, Control Panel icon shown.
- Round 12 26942117 (CI 46132654002): taskbar click activated but did not RAISE the window on the Wayland desktop
  (title of the old window went grey, new one stayed under) -> SetWindowPos HWND_TOP on click (win10);
  win32u menus: highlight #414141 + white text on dark menus, #91c9f7 (bar #cce8ff) + black on light;
  msstyles Status.GripperPane BgType None (no divider at the window edge).
- Round 13 35518ce3 (CI 46134239169): menu separators #808080 dark / #d7d7d7 light (were black); the scroll-bar
  corner box filled whole (upstream "+1" left a stale light L, e.g. in AkelPad). Marker: menu.c win10_menu_colors.
- Device test (FIT, BL test build c22e0676 installed 12:16 EST): Control Panel dark + its task icon, AkelPad dark,
  taskbar raise, dark tooltips (BL side), menus dark + light, separators, scroll corner, gripper; Game Controllers,
  Internet Settings, Task Manager, Registry Editor, winecfg, open-file dialog, desktop context menu all dark and
  readable. 0 FATAL in logcat.
- Not changed (by design / Wine art): AkelPad current-line colour is AkelPad's own formula (fixed from Bannerlator);
  Wine's "Waiting for Program" box covers an app's save question after 5 s on shutdown (Win10 shows its own
  "app is preventing shutdown" screen too); Run dialog icon = Wine's generic window.ico.
- Lessons: the FIT left stick held down-left (pad events ~340/s) makes BL hide the pointer and ignore touch;
  check getevent before blaming software. Don't tap the nav bar's hide-keyboard spot blind (it clicks Windows).
- Open/Next: merge into proton_11.14.1-DroidDeck + other layers = user word; FIT layer still has swapped test files
  (undo scripts in /sdcard/Download/.tmp-x and /sdcard/Download/win10-backup).

## 2026-11-28 — win10 rounds 7-8 from the self test drive (branch, round 7 device-checked, round 8 CI running)
- Driver kit /root/.claude/kits/win10drive/drive.py: closed-loop pointer placement in BL touchpad mode (SENS 1.4,
  corner reset, screenshot diff, gestures >= 40 px because BL treats < 14 px pointer travel as a tap = click; my
  first small corrections caused stray clicks: Start opened/closed 4x, a Facebook link opened in Pale Moon).
- Device findings (round 6): wide caption buttons + dark frames OK; clicking a window activates it (BL needs NO
  change); Pale Moon black title bar = Wine dwmapi says composition on for >= 8.1 (dwmapi_main.c:48-51) and Pale
  Moon leaves the bar to DWM -> fix in the user's profile: xulstore toolbar-menubar autohide=false (+ reg
  AppDefaults\palemoon.exe Version=win7, its toolbars then follow the dark colours) -> native Win10 frame, readable;
  explorer dialogs from the desktop/taskbar came up inactive; Light colours DEVICE-PROVEN (container switched to
  LIGHT and back to DARK; BL re-applies colours only when desktopTheme != the extra copy, XSDA:9094).
- Round 7 4ed06856 (CI 46117127216 green, device-checked): dialogs take the foreground, window-icon fallback,
  Run bottom-left, desktop icons column-first (proven), dark power flyout (proven).
- Round 8 da1e7c2c (CI 46118372613): taskbar hover highlights (HOVER_TIMER 100 ms while over the taskbar), console
  windows get cmd.exe's icon, Run above the taskbar + foreground, shutdown question MB_SETFOREGROUND.
- da1e7c2c FAILED the source check (my marker still had the old win10_draw_task_button signature); marker fixed
  76d633b7, CI 46118693601 GREEN (10 marker oks). Round 8 DEVICE-PROVEN 02:08 EST: hover (start/search 16->42,
  active task 51->61, clears), Run bottom-left above the taskbar + active, cmd task icon.

## 2026-11-28 — win10 round 6 + self test drive (branch, CI green, swapped on FIT, testing)
- 00:4x EST user tested round 5 (Dark): theme applied by itself (ThemeManager win10.msstyles Dark), flat buttons, combo,
  check boxes, flat dark scroll bars in Pale Moon + cmd, chevron tree glyphs. Then: "title bars are not easy to read"
  -> measured: inactive titles 134 on 43 (my 0x88 inactive text), Pale Moon paints its own title (74 on 33, even when
  active), BL desktop mode: explorer dialogs never auto-activated, clicks go to the desktop surface.
- User 00:5x: "do them all, test drive yourself and keep fixing until it is all right and as close to a legit windows
  10 ui as possible, even the smallest details. device is yours".
- Built 9cd141d5: win10.msstyles Window parts (caption/frames/46x30 buttons, Light+Dark), win32u wide caption buttons
  (46/30 x caption height, drawing + title room + hit test), inactive title text 0xb4 dark / 0x6d light. CI 46114307208
  GREEN. Swapped on FIT 01:0x EST (explorer 0530f8e7, win32u 0ee89e80, win10.msstyles c0ec96e3/a1ddc4b6).
- Pale Moon: user.js browser.tabs.drawInTitlebar=false added in container 1 profile vayjpafx.default (backup none: no
  user.js before; undo = delete user.js).
- Next: self test drive (kit /root/.claude/kits/win10drive/d.sh, gated taps), then BL compositor click-focus (APK, ask
  before install).

## 2026-11-28 — win10 round 5: win10.msstyles (Light + Dark) + start-up theme fix (branch, CI running, NOT device-tested)
- 23:5x EST 11-27 user tested round 4: caption hover DEVICE-PROVEN (FIT screenshots: close 0xe81123, minimize 0x3a3a3a,
  neighbour unlit), label fits. User Q "I can set the theme dark in the container settings though?": BL
  WineThemeManager (DARK) writes Control Panel\Colors only (ButtonFace 33, Window 48, text white), never the msstyles.
  Found bug: systray.c start-up apply_xp_controls( xp_style && xp_controls ) re-applied winexp (SilverDark when dark) in
  the win10 style every container start. User picked option 1: a Windows 10 msstyles, light + dark.
- Built 023a2c41:
  - in tree: dlls/win10.msstyles (genimages.py = winexp's framework + flat Windows 10 artwork; 94 bitmaps, win10.rc;
    ColorNames Light/Dark, FILERESNAMES LIGHT_INI/DARK_INI), configure.ac WINE_CONFIG_MAKEFILE, loader/wine.inf.in
    10,resources\themes\win10,win10.msstyles. Dark palette matched to BL dark colours (dialog 0x212121, fields 0x303030).
  - explorer patch: apply_xp_controls( use, win10, scheme ): win10 style always applies win10.msstyles, ColorName Dark when
    is_dark_theme() else Light; switching winexp<->win10 rewrites DllName+ColorName; start-up call fixed; leaving
    win10/xp restores the saved theme as before.
  - Preview sheet checked (scratchpad win10-sheet.png). systray.c MinGW syntax clean.
- CI 46110049864 (configure.ac changed -> wine-tools cache miss, longer build).
- Device test needs win10.msstyles copied to C:\windows\resources\themes\win10\ (wineboot -u only runs when wine.inf
  changes; a layer update would install it).

## 2026-11-27 — win10 round 4: label fix + caption button hover (branch, CI running, NOT device-tested)
- 23:2x EST user tested round 3 (dark title bars, border, tiles, Control Panel icon, picker button): works.
  User switched to a dark theme (registry: ThemeManager DllName winexp.msstyles, ColorName SilverDark, set after the
  last Display Properties apply) -> dialogs dark, dark wallpaper.
- eca1929d: win10 wallpaper label shortened to "Wine Windows 10 desktop &background" (was clipped; XP label unchanged),
  user "fix it". CI 46107920242.
- 7bc6949f (user 23:3x "window title bar buttons don't get highlighted like start menu options"): win10 caption buttons
  hover: min/max light grey (dark 0x3a3a3a / light 0xe5e5e5), close red 0xe81123, pressed lighter (close 0xf1707a);
  WM_NCMOUSEMOVE lights, SYSTEM_TIMER_CAPTION_HOT (0xfff9, 100 ms, dispatched in NtUserDispatchMessage) puts it out
  when the pointer leaves the button/window (no TrackMouseEvent, so programs' own tracking is untouched); grayed
  buttons stay unlit. Files: defwnd.c, message.c, ntuser_private.h, win32u_private.h (all in the frames patch; none of
  the 15 later patches touch them). Not compiled locally (unix side). CI 46108531492.
- User 23:35 "why dont other windows also follow the dark theme correctly" (Pale Moon): answered = theme file in use is
  winexp SilverDark (XP parts, some light), win10 has no msstyles of its own (reuses light.msstyles, no dark variant),
  Pale Moon/Steam/CEF apps draw their own title bars, web pages are the site's. Offered: win10.msstyles light+dark
  (big job). Awaiting user.

## 2026-11-27 — win10 round 3: accent color picker, dark grey default, dark title bars (branch, CI running, NOT device-tested)
- Why: user 22:54 EST screenshot of round 2 (2/3 height, tiles, hover scroll bar, cog, bold glass all seen working);
  "are the tiles supposed to be gray?" (accent came from Scheme 2 = slate); user 22:5x "B, I feel like a dark gray to
  match the start bar would fit as a default"; "even the windows should be a dark gray to match the start menu and bar
  right?"; "this is all just for this theme right? doesn't effect classic or xp?" (answer: yes, win10 only).
- Built ef757bea (both patches):
  - explorer: Taskbar "Accent" (REG_DWORD COLORREF, default RGB(0x33,0x33,0x33) = pressed start button grey) and
    "Dark" (default 1). Display Properties in win10: "Accent color" owner-draw swatch button replaces the scheme combo,
    opens IDD_ACCENT_COLORS (8x7 grid: 48 Windows 10 accents + 8 greys, default first; tap selects, double-tap/OK
    applies); "Dark title bars" checkbox replaces the disabled controls box. Preview uses accent + dark. Task underline
    tint 4/10 (dark accents show). Desktop selection box fixed Windows 10 blue 0x0078d7 (not the accent). Control Panel
    tile icon = shell32 IDI_SHELL_CONTROL_PANEL_ID (as the XP menu).
  - win32u defwnd.c: win10_frames[2][2] (light/dark x active/inactive), active border = Accent, Dark=1 -> dark title
    bars (0x202020) whatever the window colours; XP/classic paths unchanged.
  - Local: MinGW syntax clean for startmenu.c + systray.c (desktop.c only the old Wine-only errors); defwnd.c CI only.
- CI: run 46105812070 (headSha ef757bea asserted).
- Separate (Bannerlator, not Wine): user "can we stop having the wfm open on container launch?" -> BL starts
  `winhandler.exe "wfm.exe"` (XServerDisplayActivity ~16769) and winhandler.c defaults to wfm.exe with no args;
  Wine rundll32.exe with no args exits silently (GUI, no window) -> one-line BL change possible; proposal to user.

## 2026-11-27 — win10 round 2: Start menu fixes + tiles + bold start glass (branch, CI green, staged, NOT device-tested)
- Why: user 22:25 EST screenshot "start menu looking off"; I listed 5 differences from Windows 10 (too tall, hard grey
  scroll bar, Settings icon a sun, cramped top/small text, no tiles); user 22:2x "all 5, same branch, one new build".
  Bold start glass (proposed earlier, held until the pointer was sorted) folded into the same build.
- Pointer flicker: user 22:25 "cursor works now". I changed NOTHING for it (checked 22:26 EST: FIT win32u a4b08af9 +
  explorer bbd03b35 unchanged, container 1 has no +waylanddrv, BL lastUpdate 20:48). Flicker = intermittent, cause
  still unknown; the +waylanddrv trace plan (container 1 env, backup first) stays ready if it comes back.
- Built 6dc03bc4 (programs_explorer_win10_theme.patch only; defwnd patch unchanged):
  - startmenu.c: height = min(tray top, max(360, screen*2/3)); scroll bar 2 px, colour 0x6a6a6a, only while the pointer
    is over the list or a drag scrolls; Settings = 8-tooth cog polyline + hole (math.h); first heading 10 px down; list
    font 13 px; tiles: Wine group (file manager, Control Panel, Wine config, Command Prompt, Task Manager) + Desktop
    group (*.lnk of user + common desktop, max 12 tiles), 96 px squares 3 per row on the accent colour, hot = light
    border, click launches (W10_LAUNCH); menu width 320 + 316 with tiles. New strings IDS_W10_TILES_WINE 65 /
    IDS_W10_TILES_DESKTOP 66.
  - systray.c: render_wine_glass( size, bold ): bold = 5.6 pen + solid wine; start button glyph 22 px bold; Display
    Properties preview bold; wallpaper glass unchanged.
  - Local check: MinGW -fsyntax-only clean for startmenu.c + systray.c (only the old GetDpiForWindow header warning);
    cog rendered in Python = reads as a cog.
- CI: run 46103493264 (headSha 6dc03bc4 asserted), same branch = warm cache.
- 22:46 EST CI GREEN (both legs, 5/5 markers, verify-layer PASS x2, explorer recompiled, no warnings); win32u.so in the
  artifact = a4b08af9 (unchanged). Staged /sdcard/Download/.tmp-x/explorer-win10-6dc03bc4.exe (md5 07b74e3c, host == device);
  swap waits for the user's OK (FIT screen held by another session meanwhile).
- Next: CI green -> stage explorer.exe on the FIT, swap (win10-swap.sh, explorer only; win32u unchanged) with the user's
  OK when the container is closed; user tests start menu (tiles, scroll bar, cog), then the rest of the test list.
- Resume: worktree /root/src/proton-wine-wt-win10 (branch staging/proton_11.14.1-DroidDeck/win10 6dc03bc4), sim tree
  /root/src/sim-win10 (working tree = all win10 changes vs baseline).

## 2026-11-27 — staging/proton_11.14.1-DroidDeck/win10: Windows 10 style ("win10") for the Wine desktop (branch, CI green, on the FIT for testing)
- Why: user 19:2x EST "could we also do a windows 10 theme as well?"; HTML preview /sdcard/Download/
  Wine-Windows10-Style-Preview.html (20:31 EST); user 20:4x "do it all on a new branch from the layer, win10 we will call
  the theme", then "finish it entirely and only then give it to me to test".
- Built 45f5b3a4 (branch off parent b53c266f, which has desktop-select): two patches after
  programs_explorer_desktop.c_icon_selection.patch in both build steps + 5 markers:
  - programs_explorer_win10_theme.patch (systray.c, startmenu.c, desktop.c, explorer.rc, resource.h, explorer_private.h):
    win10_style on top of xp_style (Style "win10" / WINE_TASKBAR_STYLE=win10); flat WIN10_BAR #101010 taskbar, 48 px
    start button with a vector Wine glass (render_wine_glass: GDI at 4x, averaged; no Microsoft art), search button ->
    Run (do_run_dialog), icon only task buttons (big icon 24 px, accent underline, tooltips via TTN_GETDISPINFOW), clock
    time + date, Show desktop strip (minimize / restore by PostMessage SC_*), accent per scheme blue #0078d7 / green
    #498205 / slate #68768a; do_win10_startmenu (rail: expand/user/Documents/Pictures/Settings->Display Properties/
    Power->Shut down; A-Z list of both start menus with letter headings, folders inline, Wine System folder; wheel/drag/
    keys); build_win10_wallpaper (radial glow + 4 beams + glass, darker in dark mode; app default wallpaper only); desktop
    icons: light box + shadowed titles, accent band; Display Properties: third style "Windows 10 style", labels switch,
    controls checkbox off for win10 (flat default Wine theme), win10 preview.
  - dlls_win32u_defwnd.c_win10_frames.patch: win10_frame_schemes (white / dark title bars, 1 px accent border, inactive
    gray), win10_draw_caption_button (flat, thin glyphs, close red when pressed), regular caption font weight.
- Checks: sims arm64ec 116/116, x86_64 101/101, 5/5 markers; systray.c + startmenu.c compile clean (clang -Wall, mingw
  headers + Wine shim), desktop.c clean in the new code; defwnd.c not compiled locally (CI). CI 46096484037 (45f5b3a4)
  started 21:07 EST -> GREEN both legs 21:33 EST (both patches applied, 5/5 markers ok, verify-layer PASS, no compiler
  output for the changed files).
- 21:34 EST SWAPPED on the FIT (container 1, layer 11.0-14.1-arm64ec-18): explorer.exe md5 bbd03b35 (layer + C:\windows +
  system32) and lib/wine/aarch64-unix/win32u.so md5 a4b08af9 (only file that changes: the PE win32u.dll differs by its
  4-byte timestamp; win32u.so is reproducible, previous build == installed 477deb4d). Backups: win32u.so.orig 477deb4d in
  /sdcard/Download/win10-backup/, explorer originals 9b995bcd in desk-select-backup/. Undo: rootsh 'sh
  /sdcard/Download/.tmp-x/win10-undo.sh' (Wine stopped). Device test: pending (user switches to "Windows 10 style").
- Test plan: swap explorer.exe (64-bit) + win32u (aarch64-unix win32u.so, aarch64-windows win32u.dll if changed) into the
  FIT 14.1 layer (backups), user picks "Windows 10 style" in Display Properties.

## 2026-11-27 — staging/proton_11.14.1-DroidDeck/desktop-select MERGED into proton_11.14.1-DroidDeck (--no-ff)
- Why: user 19:0x EST "merge but wait to copy to other layers still" (all four parts device-proven on the FIT).
- Merged 15003425 (branch head 5bd4f31b) as merge commit 6d9a34fd on parent 6d899c3b; only conflict PROGRESS_LOG.md (both
  entries kept); every other file == the tested build 15003425 (git diff empty). Backup ref
  refs/backup/20261127/proton_11.14.1-DroidDeck-before-desktop-select = 6d899c3b.
- Contents: programs_explorer_desktop.c_icon_selection.patch (desktop.c, explorer.rc, resource.h) + 4 markers in both build
  steps: click / Ctrl+click selection, selection box, icon right-click menu (Open, Cut, Copy, Create Link, Delete, Rename,
  Properties), combined Properties for several icons. Release-note line (own work, The412Banner): "Wine XP desktop: icons can
  be selected (click, Ctrl+click, drag a box), right-click menu with Open / Cut / Copy / Create Link / Delete / Rename /
  Properties, one Properties window for several icons."
- NOT copied to the other 5 parents (user: wait). Not released. Parent CI 46087088150 (headSha a0e2578a) GREEN both legs
  19:25 EST: patch applied, 4 markers ok, verify-layer PASS; release skipped.

## 2026-11-27 — NEXT RELEASE: credits for the launcher fixes (user order, 18:5x EST)
- Why: the user asked that the next release that ships the 11-27 launcher work (EA app, Ubisoft Connect, Epic, GOG
  Galaxy, Vortex) credits the code it builds on. Not released yet; this is the list to copy into those notes (and into
  DroidDeck-Proton / DroidDeck / Bannerlator notes if they announce these fixes).
- Release-note lines, ready to paste:
  - **GameNative fixes these build on** ([GameNative/proton-wine](https://github.com/GameNative/proton-wine),
    LGPL-2.1, credit in each patch):
    - #122 GPU drawing for launchers that draw from a second process, now **on by default**; our Wayland change shows
      those frames in the window (EA app, Steam client) — Dmage22
    - #133 system call writes into emulator-protected code, extended to writable sections of the game's own exe
      (Need for Speed Heat) — Utkarsh Dalal
    - #107 icu checks its backends, completed for icuuc/icuin so .NET 9 falls back to NLS (Vortex) — butilly
      (GameNative AI help)
  - **Upstream Wine**: ncrypt ECDSA keys, refcounted providers, import/encrypt fixes — Hans Leidekker, Piotr Caban;
    persisted keys for the Epic Online Services sign-in key added by The412Banner
  - Own work (The412Banner): V8 sandbox address-space report (CEF/Electron), Wayland other-process frames, GOG Galaxy
    desktop + QtWebEngine software path, Electron main-process report (Vortex), wine_get_* hidden from EA's
    Steam/Epic launchers, fixed MAC for Android random MACs.
- Not used (no credit owed, do not list as sources): GameNative #32 (RDR2 Social Club V8, open), #141 (Ubisoft
  adapter MAC, open).
## 2026-11-27 — staging/proton_11.14.1-DroidDeck/desktop-select: desktop icon selection, selection box, icon menu, combined Properties (branch, DEVICE-PROVEN, not merged)
- Why: user 15:2x EST: a click on a desktop icon (XP desktop) gives no highlight like Windows. User picked the basic
  version + right-click selects; LATER (user wish): a click-and-drag selection box shown until the button is released.
- Built bec8724f patch programs_explorer_desktop.c_icon_selection.patch (after programs_explorer_desktop.c.patch in
  both build steps + marker "desktop icons selected by a click"): left/right button down on an icon selects it alone
  (icon ImageList_DrawEx ILD_BLEND50 with COLOR_HIGHLIGHT, title on a COLOR_HIGHLIGHT box in COLOR_HIGHLIGHTTEXT,
  DrawFocusRect on the last clicked one); empty spot clears; right click on a selected icon keeps it; double click
  opens as before; messages still go on to the original desktop proc. Selection is a flag per launcher (ready for a
  drag box / several selected); focus pointer cleared in free_launcher (folder watcher thread).
- Checks: sims arm64ec 114/114, x86_64 99/99 (desktop.c == edited, marker found); new functions compile clean
  (clang -fsyntax-only, x86_64 + aarch64 mingw headers, extracted).
- CI 46063847659 (headSha 681cc0ce) GREEN both legs 15:54 EST: patch applied, marker ok, verify-layer PASS, no
  desktop.c compiler output. New aarch64-windows explorer.exe md5 95dedd62 (imports ImageList_Create/DrawEx/
  ReplaceIcon/Destroy; old 9b995bcd has none), staged /sdcard/Download/.tmp-x/explorer-desk-681cc0ce.exe (sha256
  d3aea694 host == device).
- 15:57 EST SWAPPED on the FIT (root-bf OK): 64-bit explorer.exe in layer 11.0-14.1-arm64ec-18 (= CI fa021603, parent
  tree) + container 1 C:\windows + system32; originals in /sdcard/Download/desk-select-backup/; undo =
  rootsh 'sh /sdcard/Download/.tmp-x/desk-undo.sh' (Wine stopped). Device test: pending (user opens container 1).
- Plan: CI -> swap only explorer.exe into the FIT 14.1 layer + container prefix (backups) -> test click/empty/right
  click/double click on X11 + Wayland -> then the other 5 parents; release = user word.
- 16:01 EST USER TEST of 681cc0ce (FIT, Wayland, container 1): clicked GOG GALAXY -> blue title box, white text,
  dotted focus outline = DEVICE-PROVEN; icon tint not confirmed from the screenshot; logcat 15:57-16:02 0 FATAL/crash.
- User: "can't tap and hold, then drag with a second finger to select multiple" -> selection box built in acb21caa
  (same patch file): press on an empty spot + move past SM_CXDRAG = XP band (COLOR_HIGHLIGHT, GdiAlphaBlend 0x50 fill +
  FrameRect), selects launchers whose icon/title rect it touches, Ctrl inverts; Ctrl+click toggles; click on one of
  several selected = selects it alone at button up; double-click on empty = press (tap then drag); capture released on
  WM_CAPTURECHANGED. BL main 4e42eda9f TouchpadView: Box Select (Cursor to Touch) and the two-finger wide hold both send
  LMB down/move/up, so no BL change. Markers: mouse_down + update_band.
- CI 46068123426 (acb21caa) GREEN both legs 16:15 EST (patch applied, 2 markers ok, verify-layer PASS). explorer.exe md5
  bddc40b2, staged /sdcard/Download/.tmp-x/explorer-desk-acb21caa.exe (sha256 2da4a6a2 host == device). Swap waits for
  the container to close (wineserver running).
- 16:2x-16:53 EST USER TESTS of acb21caa (swapped, md5 bddc40b2; videos screen-20261127-164957 / -165308): selection box
  "works right" = DEVICE-PROVEN (EA/GOG/Vortex boxed, icon tint visible); clicks move the highlight icon to icon (frames
  checked); logcat since 16:20 0 FATAL. Right click on an icon still showed the desktop menu.
- User: "right click needs a delete and such like a real windows" -> 89d17f10: right click on a selected icon = Open (default,
  new IDS_DESKTOP_OPEN) + the shell's file menu (Cut, Copy, Create Link, Delete, Rename, Properties) per desktop folder (Wine's
  desktop folder is the user Desktop only, so user + Public get their own IContextMenu; command invoked on both); Delete = one
  SHFileOperationW FO_DELETE FOF_ALLOWUNDO for all selected (Trash, one confirm); Rename = in-place edit -> MoveFileW of the
  .lnk (shell rename needs a shell view), greyed for several; OleInitialize once for Cut/Copy; dialogs without owner.
  Marker "desktop icon right-click menu". Sims 114/114 + 99/99. CI 46074321517 GREEN 17:13 EST (3 markers ok, verify-layer
  PASS); explorer md5 5a8e0eaa swapped on the FIT 17:1x EST (sha256 5f2de2ff host == device). Device test: pending.
- 17:19 EST USER TEST of 89d17f10 ("works right", video screen-20261127-171945): menu Open/Cut/Copy/Create Link/Delete/
  Rename (greyed for 3 selected)/Properties = DEVICE-PROVEN; logcat 17:15-17:2x 0 FATAL. Properties on Ubisoft (user) + EA +
  GOG (Public) opened 2 single-file sheets (Ubisoft Connect.lnk, then EA.lnk only: Wine DoOpenProperties shows the first
  item; SHMultiFileProperties = stub). User wants ONE combined sheet like Windows.
- 15003425: own combined sheet for >1 selected (PropertySheetW, page IDD_MULTI_PROPERTIES "General": IDI_SHELL_FILES icon,
  "N files", "All of type X"/"Multiple types", "All in <dir>"/"Various folders", total size (StrFormatByteSizeW + bytes),
  Read Only/Hidden/Archive AUTO3STATE (2-state when uniform), PSN_APPLY sets/clears on all); 1 selected = shell sheet. New
  strings IDS_MP_* 38-43, dialog 220-228. Marker "combined Properties for several desktop icons". Sims 114/114 + 99/99,
  extracted compile clean. CI 46076540126 started 17:25 EST. NOT device-tested.
- RESUME (user leaving work, Wi-Fi lost): when CI green -> fastdl artifact proton-arm64ec-sdk28 -> extract
  lib/wine/aarch64-windows/explorer.exe -> stage /sdcard/Download/.tmp-x/explorer-desk-15003425.exe (sha256 host==device)
  -> container 1 closed (no wineserver) -> rootsh 'sh /sdcard/Download/.tmp-x/desk-swap.sh <exe>' -> user tests Properties
  on 2-3 mixed icons. FIT now has 89d17f10 explorer (md5 5a8e0eaa); originals 9b995bcd in /sdcard/Download/desk-select-backup/.
- 18:07 EST CI 46076540126 (15003425) GREEN both legs (4 markers ok, verify-layer PASS); explorer md5 dc513086 swapped on the
  FIT 18:12 EST (after root-bf's BL reinstall ae6ebb3c, which left the layer alone).
- 18:27 EST USER TEST (screenshot): EA + GOG + Vortex -> one sheet "Properties for EA, GOG GALAXY, ...", 3 files, All of type
  Shortcut, All in C:\users\Public\Desktop, 1.90 KB (1949 bytes), attributes = DEVICE-PROVEN. User saw the cursor stay an
  I-beam/resize shape once; 18:59 video (4 icons from both folders: "4 files", "Various folders", 2.60 KB (2664 bytes)) cursor
  normal, user: "seems ok I might have just hit a fluke" -> not reproduced, cause unknown. logcat 18:12-19:00 0 FATAL.
- STATE: all four parts device-proven on the FIT (arm64ec, Wayland, container 1). Not merged, not ported to the other 5 parents,
  not released. FIT keeps the test explorer.exe (dc513086) until the user decides; undo = desk-undo.sh.

## 2026-11-27 — staging/proton_11.14.1-DroidDeck/ncrypt-ecdsa MERGED into proton_11.14.1-DroidDeck (fast-forward)
- Why: the Epic Games Launcher's account linking (Ubisoft) failed with "Invalid Client / 400 Bad Request". Its EOS SDK
  opens or creates the ECDSA_P256 key "Epic/EpicGamesLauncher/EOS/Auth" in the software key storage provider for DPoP;
  our ncrypt had RSA only, no persisted keys and a stub NCryptOpenKey -> "GenerateDpop failed to parse public key" ->
  EOS_NotConfigured on every login retry. User 14:2x EST: "fix it"; 15:0x EST: "merge it".
- Merged fa021603 dlls_ncrypt_main.c_ecdsa_persisted_keys.patch: upstream Wine ncrypt (wine-mirror 2026-10-29: ECDSA
  P256/P384/P521, common object header, refcounted provider handles, import/encrypt/decrypt fixes; Hans Leidekker,
  Piotr Caban) + persisted keys (ours): private blob + algorithm in the prefix registry
  HKCU|HKLM Software\\Wine\\NCrypt\\UserKeys|MachineKeys\\<name>; NCryptOpenKey loads (NTE_BAD_KEYSET when missing),
  named NCryptCreatePersistedKey returns NTE_EXISTS without NCRYPT_OVERWRITE_KEY_FLAG, NCryptFinalizeKey stores,
  NCryptDeleteKey removes; ncrypt imports advapi32; ncrypt_internal.h folded into main.c as upstream.
  Backup ref refs/backup/20261127/proton_11.14.1-DroidDeck-before-ncrypt-ecdsa = 1e9d640d.
- CI 46055749323 (fa021603) GREEN both legs; sims arm64ec 113/113, x86_64 98/98; clang syntax check 0 errors.
- Device (FIT, arm64ec, container 1, Wayland), 14:52 EST: EpicGamesLauncher.log "EOS Auth Login succeeded",
  "OnEOSSDKLoginComplete success 1 error 0" (before: EOS_NotConfigured every retry); key stored in user.reg
  (Algorithm ECDSA_P256); only remaining ncrypt log line = NCryptOpenStorageProvider stub fixme. NOT yet proven: the
  Ubisoft link itself, key reuse on a later launch. x86_64 not device-tested. No release.

## 2026-11-27 — staging/proton_11.14.1-DroidDeck/gog-galaxy MERGED into proton_11.14.1-DroidDeck (fast-forward)
- Why: GOG Galaxy crashed / stayed white, Vortex died at start and then failed its .NET 9 check, in Bannerlator container
  desktops (FIT, Wayland). User 12:2x EST: "get vortex finished then merge all to parent branch".
- Merged (parent b9694e6c -> this log commit on 98328296; backup ref
  refs/backup/20261127/proton_11.14.1-DroidDeck-before-gog-galaxy = b9694e6c):
  - 129c6d81 win32u: an explicit WinSta0\\Default desktop follows the configured desktop (Galaxy's /deelevated relaunch
    through its service crashed on a desktop of its own).
  - efd9e665 + 29af2ff3 ntdll: per-app environment defaults, set only when unset: galaxyclient.exe gets
    QTWEBENGINE_CHROMIUM_FLAGS="--disable-gpu --disable-gpu-compositing" and QT_QUICK_BACKEND=software (QtWebEngine
    shared D3D11 textures by NT handle -> DXVK "Failed to open shared NT handle" ~600x -> white window; now 0).
  - 8c2bfa2d ntdll: the V8 address-space report also covers Electron main processes (resources\\app.asar beside the
    exe): Vortex 2.11 main process hit the V8 sandbox CHECK (int3) at start.
  - 98328296 icuuc, icuin: refuse to load when icu.dll is unusable (completes GN #107): .NET 9 loaded the data-only
    forwarders after icu.dll refused and aborted ("Cannot get symbol u_charsToUChars from libicuuc / Error: 127").
  - f0ca65e8 (upstream 08464dbe9b8 client surface without PutImage) was tried and DROPPED again (02c3d752, d724713d):
    it did not fix Galaxy and changes every OpenGL window on Wayland.
- CI: 46047905127 (98328296) GREEN both legs; sims arm64ec 112/112, x86_64 97/97.
- Device (FIT, arm64ec layer from CI 46047905127, container 1, Wayland, BL test build 6270eb23), 13:38-13:48 EST:
  Vortex opens (main window, no .NET dialog; dotnetprobe.exe 9 -> "Success: Found .NET 9.0.23", exit 0; 0
  find_forwarded_export errors); GOG Galaxy signed in, store pages drawn, 4 hack lines, 0 NT-handle failures, no SEH;
  AIO 2.x 64-bit --bench 10: OpenGL avg 2363.0 / 1 % low 680.3, D3D11 avg 2577.5 / 454.7; EA app 13.836: SPA fully
  loaded 9.7 s, authenticated, 0 breakpoints, 7 V8 report lines. x86_64 leg not device-tested.
- No release (release job `if: false`); catalog unchanged.

## 2026-11-27 — parent build 85ab3217 device-smoke-tested + staged (NOT released)
- Parent CI 46013005665 (85ab3217) GREEN both legs, release skipped. arm64ec layer installed on the FIT
  (contents/Proton/11.0-14.1-arm64ec-18; released v18 kept in files/layer-backup-ea/): 09:28 EST NFS Most Wanted from
  EA app Play in a container desktop -> title 60 fps; 09:33 NFS Payback shortcut -> title ~279 fps; clean exits. This
  build includes 89e2992e (hide wine_get_* from EA launchers) -> now device-proven as a build. x86_64 not device-tested.
- User 09:4x EST: "keep as staged wcp and parent branch build" -> no release, catalog unchanged. Staged on the FIT:
  /sdcard/Download/DroidDeck-Proton-11.0-14.1-EA-85ab3217/ (arm64ec sha256 c6f68b3a..., x86_64 d13afe4d...,
  SHA256SUMS.txt checked host + device, README).
- Related: NFS MW's EA licence runs out in ~30 min and OOA 4.2 cannot renew it with the Steam-linked JWS token; fixed
  on the Bannerlator side (SteamLite agent drops licences older than 10 min, BL main f01f0fad).

## 2026-11-27 — staging/proton_11.14.1-DroidDeck/ea-cef128 MERGED into proton_11.14.1-DroidDeck (fast-forward)
- 09:0x EST user: "merge 14.1 work and build so parent branch produces it". Parent was d6fdead0 (= staging base) ->
  fast-forward to the staging head + this log commit (not [skip ci], so the push builds the parent). Backup ref
  refs/backup/20261127/proton_11.14.1-DroidDeck-before-ea-cef128 = d6fdead0 (pushed).
- Merged: 67eb63c1 V8 sandbox address space report, d576450f winewayland other-process frames, 1763102e marker token,
  34308f42 emulated code write into image sections (NFS Heat), 89e2992e hide wine_get_* from EA Steam/Epic launchers,
  83b31019 fixed MAC for Android random-MAC interfaces.
- Device proof so far (FIT): 34308f42 build + 83b31019 nsiproxy.so; 89e2992e only proven by an equivalent hand patch
  (EASteamLauncher string) -> the parent-built layer gets a FIT smoke test (EA app + NFS MW/Payback) before any release.
- No release (workflow release job is `if: false`); catalog unchanged (v18 rows still the released 11.0-14.1 build).

## 2026-11-27 — Fixed MAC for Android random-MAC interfaces: EA OOA licences stop going stale (ea-cef128 83b31019, device-proven FIT)
- Why: NFS Most Wanted's OOA activation failed again after the user changed Wi-Fi ("unable to connect to EA servers to
  activate"). EA said "License files valid [true]" both times; OOA itself rejected the local licence and asked the server
  with the long JWS token, which its 256-char buffer cuts (see the 11-27 NFS MW entry).
- Evidence: a test exe in container 1 printed what Windows programs see: wlan0 MAC = Android's per-network random MAC
  (92:be:b2:90:f9:eb on the current SSID; the home SSID has its own; WifiConfigStore MacRandomizationSetting=3),
  dummy0 MAC random per boot; volume serial, computer/user name, ProductId stable.
- Fix 83b31019: android/patches/dlls_nsiproxy.sys_ndis.c_stable_mac.patch (both legs + MARKERS): on Android a locally
  administered MAC is replaced by a fixed locally administered one = FNV-1a(WINEPREFIX + '/' + interface name);
  real MACs untouched; WINE_STABLE_MAC=0 turns it off. WINEPREFIX is inherited by every child (spawn_process execv).
  Sim apply: arm64ec 108/108, x86_64 93/93. CI 46005225921 GREEN both legs (artifact nsiproxy.so 54e3cea5).
- Device (FIT, only nsiproxy.so swapped into the installed ea-cef128 layer; old file backed up): test exe now shows
  wlan0 4e:38:d6:96:68:56 + dummy0 1e:09:a1:94:ed:14 in 32- and 64-bit processes, IP intact. After clearing the stale
  licences once: NFS MW (EA app Play 08:33 EST + SteamLite shortcut 08:49) and NFS Payback (EA app Play 08:45 +
  shortcut 08:53) all reached the title screen with automatic activation. A Wi-Fi off/on kept the same Android MAC, so
  a live network-change test was not possible; the reported MAC no longer depends on it.
- Note for release: licences created before this patch were tied to the random MAC and go stale ONCE (OOA asks for an
  EA sign-in); clearing ProgramData\Electronic Arts\EA Services\License\*.dlf lets EA fetch fresh ones.
- Not released/merged (user decision). x86_64 leg not device-tested. Other layers (GE 11-14, DD 12.8, Valve 11.0-3) not ported.

## 2026-11-27 05:42 EST — NFS Most Wanted: SteamLite launch works, EA-app Play open (ea-cef128, PAUSED by user)
- Cause of the activation error: stale OOA license (EA Services\License\71530.dlf from 11-11) -> EA thinks the license is valid and sends the 4 KB JWS token instead of a short opaque token -> OOA 4.2 reads EALaunchUserAuthToken into a 256-char buffer -> garbage token -> AUTHENTICATION_FAILED. License reset -> EA fetches an opaque token -> activation OK, game runs (59 fps) and relaunches fine.
- Also found: EASteamLauncher cuts launch env values to 1024 chars when it detects Wine. 89e2992e hides wine_get_* from EA's Steam/Epic launchers; not needed for NFS MW, keep/revert undecided.
- Open: why the license went stale (OOA machine fingerprint change); EA-app Play in a container desktop (steam:// reaches the SteamLite agent without Bannerlator's login env).

## 2026-11-27 04:35 EST — NFS Most Wanted (OOA 4.2) activation, both launch methods (staging/proton_11.14.1-DroidDeck/ea-cef128, investigating)
- Why: user order — container desktop EA Play + SteamLite shortcut must both start NFS MW 2012.
- Known: SteamLite launch -> game's Core\Activation.dll sends a 6-char garbage ea_eadmtoken -> EA GetLicense VALIDATION_FAILED/AUTHENTICATION_FAILED (also 11-11, pre-existing). Worked 09-06 on GE 11.0-6 eanet2.
- Resume: FIT container 1 on this branch's 34308f42 build; nothing running at 04:35 EST. Next: launch both methods with recording + logs.

## 2026-11-27 01:10 EST — EA app 13.836 fixed: V8 sandbox address space + Wayland other-process frames (+ NFS Heat Denuvo code write) (`staging/proton_11.14.1-DroidDeck/ea-cef128`, device-proven arm64ec on the Pocket FIT, NOT released)
- **Why (user, 11-26 ~23:20 EST):** EA Desktop opened as an empty window in Bannerlator after EA's forced update (13.822 -> 13.836.0.6349, 11-26 13:04 EST); fix it for shortcuts, container desktop on X11 and Wayland, and Steam EA games through SteamLite; branch off the 11.14.1 parent, stage for a morning test, no release.
- **Cause 1 (all backends):** EA 13.836 ships EA's own CEF 128.4.13 (Chrome 128.0.6613.138) with the V8 sandbox. `Sandbox::Initialize` does `CHECK_LT(kSandboxSize 1 TB, address_space_limit)` (libcef+0x9f6813 `cmp $0x28; jbe int3`); the limit comes from `GetSystemInfo` lpMaximumApplicationAddress, 39 bits on Android -> every renderer (`EACefSubProcess --type=renderer`) died with 0x80000003 at libcef+0x9f68cc, "CEF render process terminated", empty window. Not the Chromium sandbox: Valve's ARM `--no-sandbox` hack applied to EACefSubProcess (kernelbase test) changed nothing. Proven by skipping the check in libcef (page loads, HTTP 200).
- **Fix 1** `dlls_ntdll_unix_virtual_c_v8_sandbox_address_space.patch` (67eb63c1): NtQuerySystemInformation basic/native/emulation info reports a 2^41 user space to processes with `--type=` on the command line when the real limit is lower; Wine keeps the real limit internally, MEM_ADDRESS_REQUIREMENTS limits up to the reported value are clamped; `WINE_LARGE_ADDRESS_REPORT=1/0` forces it on/off. V8 then uses its partially reserved sandbox.
- **Cause 2 (Wayland only):** EA's browser is windowed CEF: the GPU process presents into EADesktop's child window ("Chrome Legacy Window"). winewayland created a wl_surface for that other-process window but cannot attach it (cross-client subsurfaces don't exist) -> compositor answered every present `discarded` (WAYLAND_DEBUG). X11 works because winex11 refuses other-process surfaces (`HACK: Failing surface creation for other process window`) and Chromium falls back to GDI into the shared X window.
- **Fix 2** `dlls_winewayland_drv_other_process_frames.patch` (d576450f): GameNative #122 readback now on by default (`WINE_DISABLE_VULKAN_OPWR=1` off; winex11 still refuses other-process surfaces unless =0, X11 unchanged); winewayland in the drawing process copies the read-back DIB into a section duplicated into the window owner and posts `WM_WAYLAND_XPROC_FRAME`; the owner shows it in a subsurface of its toplevel over the window's client area (empty input region, hidden with the window, freed with it). Own-process swapchains untouched. 1763102e: readback marker token without `|`.
- **Fix 3** `dlls_ntdll_unix_virtual_c_emulated_code_write_image.patch` (34308f42, arm64ec only): NFS Heat (Denuvo) patches its code in the exe's RWX `.sbss` section (0xe0000020) through a system call (4-byte write at exe+0x120100bf, 8 bytes before the crashing rip exe+0x120100c7; faulting unix pc = ntdll.so +0x10B854, a static helper between NtSetLdtEntries and NtAllocateVirtualMemoryEx). GameNative #133 only handled VirtualAlloc views; now pages of sections the image declares writable (IMAGE_SCN_MEM_WRITE, read from the mapped headers) are handled too. Read-only sections still fail as on Windows.
- **CI:** 45941530397 (67eb63c1) green both legs; 45943770734 (d576450f) green both legs, patches 105/91 applied, all new markers ok, verify-layer PASS; 45947316959 (1763102e marker fix) green; **45948075124 (34308f42) green both legs**, arm64ec 106 patches, new marker ok, verify-layer PASS.
- **Device (Pocket FIT, Bannerlator 3.2.2 test build d2591e61, container 1, layer dir 11.0-14.1-arm64ec-18 replaced by the d576450f build, released dir kept in files/layer-backup-ea/, EA libcef ORIGINAL):** EA shortcut on Wayland: 0 int3, sign-in page drawn, typing + clicks work, > 2 min stable; user's flow (Wayland container desktop, double-click EA icon): sign-in page drawn; X11 container desktop (container backend switched for the test, restored): sign-in page drawn; NFS Heat via SteamLite: EA starts in razor mode, signs in through the Steam link with no user input, cloud sync, "Successful launch"; with fix 3 (34308f42 build) the old exe+0x120100C7 crash is gone, the game runs fullscreen D3D11 with frames presented (70-300 fps) but the screen stays black for 10+ min (intro video / loading, open); Alt+F4 closed it normally. Regression runs: AIO GL avg 2416.66, DiRT Showdown title ~160 fps, Counter-Strike via SteamLite ~100 fps + normal quit; 0 crashes.
- **Staged:** `/sdcard/Download/EA-fix-20261127/` = DroidDeck-Proton-11.0-14.1-{arm64ec,x86_64}-eafix-34308f42.wcp (sha256 3b67ad700112de292a67e712f2f96f9dbfafc128c023f572f45f5debb3c14111 / 07e8130c866f55e33847fcc59797372ec50c9cbf606c74a63d2f82cbedbf384b, = run 45948075124) + SHA256SUMS.txt + README.txt; the arm64ec build is installed on the Pocket FIT.
- **Not done:** no release, no catalog change, no fast-forward of the parent; other layers (GE 11-14, Valve 11.0-3, 12.8) still lack both fixes (v19 candidate); x86_64 leg not device-tested.

## 2026-11-26 22:3x EST — DroidDeck-Proton 11.0-14.1 v18 RELEASED in the v18 release, replaces 11.0-12.8 (`proton_11.14.1-DroidDeck` @ 1a5735e7, device-proven arm64ec)
- **Why (user):** rebuild the latest DroidDeck-Proton (11-14.1) as a bionic layer for Bannerlator, v18, replacing 11.0-12.8 and updating in-app; then "let's add the new fixes to it" (GameNative option 1, skip ntsync); then "merge it and build it, v18 and add it to the v18 release to replace the previous droiddeck proton layer".
- **Branch history:** `staging/proton_11.14.1-DroidDeck/v18` d62838c7 (GE 11-14 v18 + 12 DroidDeck-only patches + 21 CachyOS tier3 picks + workflow) -> bf990de3 (+ `dlls_ntdll_process.c_cpu_area_no_trace.patch`: with Bannerlator's Wine debug on, `+seh` traced every `RtlWow64GetCurrentMachine()` since upstream 03487a0dda3; Counter-Strike 60 -> 9 fps, 1 GB log in 7 min). Parent created at bf990de3 (checkpoint ref `refs/backup/20261126/dd-proton-11.14.1-v18-checkpoint`). `staging/proton_11.14.1-DroidDeck/gn-fixes`: d53fcf05 (#139 configure.ac) + 49ecf674 (GameNative port) + 615029cb (#88 marker) + e17d6638 (#122 launcher readback, OFF unless `WINE_DISABLE_VULKAN_OPWR=0`) + 1a5735e7 (#142 dropped: needs ntsync v0.2.0 / #102; ntdll.so failed to link `ntsync_release`). Parent fast-forwarded bf990de3 -> 1a5735e7 (backup `refs/backup/20261126/proton_11.14.1-DroidDeck-before-gn-fixes`), tree == tested.
- **GameNative fixes in (credit in each patch, LGPL-2.1):** #144 #117 #63 #107 #100 #72 #88 #139 (butilly), #85 winebuild fast-forward `-import` thunks via the new `TOOLS_PATCHES` step in build-step0.sh (cache key covers tools patches) + arm64x_check_call, #86 power cache + fast NtContinue (Utkarsh Dalal; #85/#86 ntdll parts adapted), #122 native ARM64 unwind guard (arm64ec) + NLS fallback (x86_64) + launcher readback off by default (Dmage22), user32 Android clipboard (Joshua Tam), winex11 clip re-grab / grab on foreground (#82). Out: #102, #142, #122 WoW ntdll pieces (covered by dlls_ntdll_wow_forever_arm64ec.patch).
- **Finding:** the winebuild half of `dlls_ntdll_signal_arm64ec.c_arm64x_import_thunk_hotpatch.patch` never reached winebuild (applied after wine-tools are built): bf990de3 kernel32.dll had 0 hotpatch thunks; 1a5735e7 has 790 fast-forward thunks (verify-layer now checks). Patches to tools/ belong in TOOLS_PATCHES.
- **CI:** staging 45926928349 (1a5735e7) and parent 45933448325 (1a5735e7) green on both legs: arm64ec 103 patches, x86_64 89, 0 FATAL, verify-layer PASS (790 thunks, clipboard socket). Earlier: 45924360845 failed (ntsync_release), 45925300499 cancelled.
- **Device (Pocket FIT Elite, Bannerlator 3.2.2, DXVK 3.2 gplasync, FEX nightly unixlib, Banners-AIO 20261127-r2, Wayland):** 1a5735e7 arm64ec: DiRT Showdown title 414-420 fps, Counter-Strike (SteamLite, Wine debug on) 60 fps with a ~1 MB log, FlatOut 60 fps; clean exits, 0 FATAL. bf990de3: in-app update 12.8 v18 -> 14.1 v18, revert, update again (settings kept). Not tested: clipboard, launcher readback, x86_64, other devices.
- **Released (user word):** tested bytes (run 45926928349) uploaded as `DroidDeck-proton-11.0-14.1-arm64ec.wcp` (117999687 B, sha256 bf94176180e96584185835f9e80b168666f9fa752aa9583cfedb8fe493134ff6) and `DroidDeck-proton-11.0-14.1-x86_64.wcp` (64819221 B, 910bde77aea92bba86cffcd86c612a0b9ba48e08f0c26b4b8203dd14bf1be65e) to `build-bionic-layers-20261124-v18` (here) and winlator-contents `bionic-layers-20261124-v18`; public URLs 200 + sha OK; 11.0-12.8 v18 files removed from both (copies on both SD cards, `Documents/proton-layer-checkpoints/dd-proton-11.12.8-v18-release-assets/`); catalog rows 190/191 -> 11.0-14.1 (winlator-contents main 44ada4d, backup `refs/backup/20261126/main-before-dd1141-v18`); both release notes updated; tags unchanged.
- **Open:** v19 = the same GameNative set on the other layers + the trace fix on GE-Proton 11.0-14 (listed as a known issue in the v18 notes); #102 + #142 later.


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
