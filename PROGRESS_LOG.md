# wine-12-rc1 progress log (newest first)

## 2026-12-06 17:3x EST — PRE-RELEASE published: Wine 12.0-rc1 arm64ec test layer (build 16)
- User: "make a pre release following v19/18/17 release layout and style".
- Release build-bionic-layers-20261206-wine12-rc1 (pre-release, not Latest; Latest stays build-bionic-layers-20261129-v19),
  tag -> 8590607930cc8b6e75b8d3d28706c48d57350539 (= the built commit, CI run 47701227116), assets wine-12.0-rc1-arm64ec.wcp
  (143674553 bytes, sha256 54bedc8f...) + SHA256SUMS; downloaded back and checked. Notes in the v19 layout (what is in it,
  layer table, test results, files, known issues, credits with the GE patch authors).
- Not done: Bannerlator catalog / winlator-contents copy (a test layer; only on the release page).

## 2026-12-06 17:06 EST — build 16 DEVICE-TESTED on the Elite: GE fix tiers work, nothing regressed (wine-12-rc1)
- Device: Pocket FIT Elite (SM8750P), Bannerlator pubg, new test Container-2 on Wine 12.0-1 made in the Bannerlator UI with
  Container-1's settings (DXVK 3.2 arm64ec + VKD3D 3.1, FEX 2611+99, Banners-AIO 20261127-r2, DirectAudio, esync); fan held at
  max during tests. Container-1 (the user's) unchanged (checked byte for byte).
- Desktop + file manager PASS on X11 and Wayland (Windows 10 look, all drives). lsass.exe now runs at desktop start (ace14
  wineboot SamSs patch).
- AIO avg / 1% low, X11: vk 3191/1163, gl 4892/1389, dx12 6008/1781, dx11 4766/1392, dx10 4769/1425, dx9 4889/1618,
  dx7 3461/1149. Wayland: vk 3790/1621, gl 6723/2163, dx12 8391/2028, dx11 5878/1777, dx10 5815/1778, dx9 6241/2161,
  dx7 9381/2022 (Wayland 19-40 % above X11, dx7 2.7x). DX8: "Could not create a Direct3D 8 device" with DXVK 3.2 on both =
  the known Elite DXVK 3.2 D3D8 issue (same on v19); with DXVK 2.4.1 dx8 4779/1658 = all 8 APIs work.
- Games: DiRT Showdown benchmark X11 187.7/111.5 and 190.3/118.1 (avg/min), Wayland 198.7/93.9; Megabonk (Unity) to its first
  screen; FlatOut (SD copy) intro video + title screen. 0 FATAL / ANR in 24 checks. (A fresh container lacks OpenAL32.dll:
  DiRT's first launch failed on that, copied from Container-1 - container setup, not Wine.)
- Not tested: games the ported fixes name (Le Mans Ultimate, Helldivers 2, Warcraft III, Ghost of Tsushima, Richard Burns
  Rally, Godfather, ...) are not installed; Rockstar Games Launcher only exists in Container-1's C: drive.
- Staged: /sdcard/Download/Bannerlator-Wine-12.0-rc1-arm64ec-85906079.wcp (+ .sha256 54bedc8f..., host == device) on the Elite.
- Device state: Container-2 back on X11 + DXVK 3.2, fan restored, Bannerlator closed, Termux in front.
- Open: merge/release = user word (plan step 2: user plays own games 1-2 days; step 3: test prerelease). Not done: winedevice
  win32k.sys/dxgkrnl.sys/dxgmms1.sys stubs (need configure).

## 2026-12-06 16:27 EST — build 16: v19's in-tree GE-Proton fix tiers ported (wine-12-rc1, CI-green, device test on the Elite next)
- Why: user picked step 1 of the Wine 12 plan: bring over v19's GE game fixes that Wine 12 lacked (handed from the Pocket
  FIT session to the Elite session).
- Built: 85906079 = 81 patches android/patches/w12/ge_NN_<tier>_*.patch after the Wayland set, v19 tier order: wine-staging 4,
  wine-hotfixes 11-9 21, proton 7, video 11-9 13, wine-hotfixes 11-14 21, video 11-14 10, ACE 5. Every v19 item was checked
  against Wine 12.0-rc1: 12+ already upstream (Warcraft III chain config, NCryptDecrypt, SQM id, schannel size, LAA, native
  DLL by version, ole32 clipboard, icu forwarders, lsass SamSs, font externals, quartz colour converter/ARGB32, qasf seek),
  not applicable (fshack FSR, Proton-only paths, x86-only code, OpenVR/OpenXR, amd_ags), needs configure (winedevice
  win32k.sys/dxgkrnl.sys/dxgmms1.sys stubs, not done). Fixed vs GE: upscaler override env size, OptiScaler handle/free.
- CI: Nightlies run 47701227116 GREEN (source 85906079): applied=210 fuzzed=2 (ntsync_userspace as before; ge_14_vid14_0076
  lacks a context line from the later game-fixes ddraw patch, result checked identical), GE 14/14, esync/DirectAudio/Wayland/
  FEX verify steps passed. wcp sha256 54bedc8f...
- Device test: Elite (Bannerlator pubg), new test container (Container-1 is the user's, untouched).

## 2026-12-06 15:20 EST — build 15 DEVICE-TESTED on the Pocket FIT: full v19 Wayland works (wine-12-rc1)
- Built: 268c97aa (= build 14 14af513f + WINE_USE_EGL switch), Nightlies run 47693540880 GREEN: 130 applied + 1 fuzzed,
  GE 14/14, Wayland verify passed. wcp sha256 7abb9144..., staged
  /sdcard/Download/Bannerlator-Wine-12.0-rc1-arm64ec-268c97aa.wcp (+ .sha256, host == device).
- Build 14 device test (Wayland, Container-2): desktop + wfm PASS (Windows 10 look, banner_desktop virtual desktop on the
  compositor, bundled xkb, app-selected Vulkan driver, Zink GL); AIO 6/8 PASS; OpenGL + DX7 FAIL "Could not create a WGL
  context": our Android win32u keeps EGL off, v19 turned it on with WINE_USE_EGL=1 (set by winewayland) -> build 15.
  DiRT on Wayland froze at startup once (black screen + dark square, the user saw it; log ends after thread creation,
  DXVK never initialised) = same as the one-off X11 freeze on build 12.
- Build 15 device test:
  - Wayland AIO (avg / 1% low): vk 2637/662, gl 2612/604, dx12 3833/769, dx11 3277/686, dx10 3250/666, dx9 3978/815,
    dx8 4003/806, dx7 3314/718 (vk..dx8 from build 14, gl/dx7 build 15) = 8/8, 15-27 % above X11 (dx7 about 2x).
  - Wayland DiRT benchmark: DirectAudio 111.0 / 110.5 / 121.8 fps, PulseAudio 119.3 / 120.5 fps; no startup freeze in 5
    launches (probe2 at +55 s each time: all threads in poll, game running).
  - X11 regression: vk 2178/603, gl 2238/604, dx11 2831/609 (build 12: 2138/558, 2203/570, 2778/590). 0 FATAL/ANR.
  - The black screen after the DiRT benchmark ends is the same on X11 and on the v19 DD-Proton 14.1 reference run
    (benchmark mode ends there), not a Wine 12 issue.
- Open: DiRT startup freeze seen 2 of 10 Wine 12 launches (b12 X11 esync first DiRT launch, b14 Wayland), 0 of 5 on
  build 15 with probes, cause unknown. Taskbar task-button icon, XP style switch untested. Proton/GE in-tree game fixes
  (GE wine-hotfixes tiers) not carried - user decision. "could not pin" ICD message = v19 parity.
- Device state: BL has build 15 installed; Container-2 back on X11 / esync / DirectAudio; rollback copy files/w12-prev-142906
  (build 12). Nothing running.

## 2026-12-06 14:24 EST — builds 13-14: full v19 Wayland (wine-12-rc1, CI-green, NOT device-tested yet)
- Why: user asked for the full v19 Wayland work (Bannerlator compositor), not just Wine 12's built-in driver.
- Correction: I first told the user v19's Wayland was bigger than all of today's work. The code is ~2,200 lines on top of
  winewayland; the 110k+ lines in the v19 port commit are vendored libraries and xkb data.
- Built: android/wayland-deps from proton_11.14.1-DroidDeck, --with-wayland, v19 bundling (8 Wayland Turnips, Mesa EGL +
  Zink, xkb data). 8 patches (android/patches/w12/wayland_*): v8 port refit (banner_desktop_v1 desktop mode, HDR10 EDID +
  virtual desktop monitor, bundled driver select, xkb root, keyboard without registry, winevulkan pin, vkDestroyDevice
  ordering), GE 11-9 cursor/constraint fixes, touch + lparam, animated cursors, desktop pointer input, server capture
  cursor, other process frames (GN #122 readback refit for Wine 12's swapchain + winewayland handoff to the owner).
  Not needed on Wine 12: ClipClientSurfaces hook (surfaces always kept), desktop close grace (upstream 1 s), amd_ags rule.
- CI: build 13 (run 47689499726) failed at link (two v19-only helpers); fixed. Build 14 = run 47690186088 GREEN, source
  14af513f, Wayland verify step passed. wcp sha256 40476c83...
- Device test: pending (user playing Ninja Gaiden in Bannerlator, asked to wait).

## 2026-12-06 13:40 EST — build 12 DEVICE-TESTED on the Pocket FIT: esync/ntsync fast, v19 set complete (wine-12-rc1)
- Built: 67894e5a (= build 11 ee0f1193 + v19 sysparams modelist), Nightlies run 47681489071 GREEN: 121 applied +
  1 fuzzed (ntsync_userspace, same result as the reference tree), GE 14/14, make_requests ran; CI gates esync +
  userspace ntsync + DirectAudio + FEX search present. wcp sha256 dabf76b5..., staged
  /sdcard/Download/Bannerlator-Wine-12.0-rc1-arm64ec-67894e5a.wcp (+ .sha256, host == device).
- Device test (BL 3.3.x pubg flavour, Container-2, X11):
  - Desktop: Windows 10 look by default (dark taskbar, Start, search, clock, Win10 wallpaper); wfm "Computer" opens
    with drives C D E F Z; caption buttons now drawn; Windows 10 Start menu with app list and tiles. Minor: the
    active window's taskbar button shows no icon (not compared with v19 yet). XP style switch: NOT tested.
  - AIO (avg / 1% low fps): vk 2138/558, gl 2203/570, dx12 3324/729, dx11 2778/590, dx10 2736/560, dx9 3131/748,
    dx8 3024/681 (rerun; first run invalid: BL was in the background), dx7 1702/514. All within 2 % of build 5,
    dx12 +6 %. 0 FATAL/ANR.
  - DiRT Showdown benchmark: esync av 128.0 / min 81.3, ntsync (userspace, "no usable /dev/ntsync") av 121.8 /
    min 74.6; build 5 (wineserver sync) 40.9 / 28.1; DD-Proton 14.1 v19 esync reference 129.3 / 79.4.
    The FIRST esync launch hung on a black screen for 3.5 min (game process alive, no result); the next two launches
    (ntsync, esync) were fine. Cause unknown, not reproduced (a third esync run was skipped: the user had Discord open).
  - DirectAudio: the game process opened an AAudio output stream (48 kHz stereo, usage game) = DirectAudio driver in
    use; sound not checked by ear.
- Open: first-launch esync hang (watch for it), taskbar task-button icon, XP style switch, winewayland/Wayland mode
  not ported (v19's Wayland is a large in-tree port; Wine 12 has upstream winewayland only).
- Resume: nothing running. Container-2 back on esync. Rollback layer copy files/w12-prev-124939 (build 5).

## 2026-12-06 12:45 EST — builds 8-11: rest of the v19 patch set, GE game fixes, GN #85 tools (wine-12-rc1, CI)
- Why: user wants every v19 patch on Wine 12 ("do them all until finished").
- Build 8 (run 47678204481) failed: programs_explorer_win10_theme.patch uses IDI_SHELL_CONTROL_PANEL_ID, which v19
  defines with its xp_add_control_panel() (Control Panel start-menu entry starts control.exe). Ported (e4c41a33).
- Build 9 (run 47679189087) failed at link: ntsync_opt_in_device_fd undefined in wineserver.
  CORRECTION of the build 6 entry: the NDK DOES ship linux/ntsync.h, but an older one without NTSYNC_IOC_EVENT_READ.
  configure found it, so the bundled ntsync_tmp.h was never used and the whole in-process ntsync/esync block was
  compiled out. The uapi patch now always uses ntsync_tmp.h on Android.
- Build 10 (run 47680205414) failed at patching: sync/server_inproc_sync_c.patch had the old #ifdef as context. Fixed.
- Rest of v19 (41 patches, android/patches/w12, in PATCHES order after the 80): GN #119 socket recv fast path
  (placed by hand: fuzz had put it into send_socket; the reply field is new in Wine 12, make_requests regenerates the
  protocol), image pool, GLX no_error guard, DiRT telemetry sendto, aarch64 PE dir for x64 builtins, offscreen check
  cache (WINE_OFFSCREEN_CHECK_MS, default off), GN #133 emulated code writes (+report, +writable image sections),
  Android shared-storage owner (file + directory SDs), WoW Forever ARM64EC dispatch (teb_data), ncrypt persisted keys
  (Wine 12 already has upstream ECDSA), GN #72, GN #88 (Wine 12 framebuffer gamma program), no-unwind-progress guard,
  V8 sandbox address report + Electron main, EA launcher wine_get_* hiding, stable MAC, and the 25 that applied
  (emu_stack_release fixed: no kernel_stack_guard_size in Wine 12).
- Not applicable on Wine 12 (listed in the PATCHES comment): qsort assert, native_system_info, winemenubuilder,
  process_breakpoint_rip, unixlib_name, other-process rendering (4 patches; Wine 12 has no other-process surfaces,
  v19 kept them off), GN #117, GN #107 + icuuc/icuin (Wine 12 ships ICU), wg_parser (Proton media converter).
- GE-Proton game fixes: 14 of v19's 15 (android/ge-patches/game-fixes + build-scripts/apply-ge-patches.sh, marker per
  patch); ai-limit refitted; MapleStory CharPrev not needed (Wine 12 CharPrevExA does not read *start).
- Tools: GN #85 import thunks refitted into build-step0.sh TOOLS_PATCHES; x86_64-asm backport is upstream (ae2433e6).
  Runner wine-tools cache key now covers build-step0.sh + tools patches (Nightlies 27c0ce09).
- Local replay (tools/simpatch.sh on the host): 120 applied + 1 fuzzed, GE 14/14, make_requests ok; result equals the
  reference tree.
- CI: build 11 = Nightlies run 47680699777 (source ee0f1193). Device test: pending. Resume: on green install via
  /sdcard/Download/w12/inst.sh, then desktop/wfm, AIO 8, DiRT esync + ntsync, DirectAudio, logcat.

## 2026-12-06 12:12 EST — build 7: + DirectAudio, XP + Windows 10 desktop (wine-12-rc1)
- Build 6 (run 47676654664) failed to compile: the Sleep(0) throttle hunk landed (fuzz 3) inside NtDelayExecution's
  else-if chain; fixed by w12/dlls_ntdll_unix_sync.c_sleep0_reset_placement (one reset before the non-alertable sleeps).
- DirectAudio v1.4.1 as submodule dlls/winedirectaudio.drv + configure.ac (AAudio, WINE_MMDEVAPI_SYSTEM_THREADS:
  Wine 12 mmdevapi has main_loop_start/stop) — v19 pins 1.3.2, which predates the system-thread ABI. Opt-in like v19.
- XP desktop + in-tree Windows 10 theme: the 26 theme commits of proton_11.14.1-DroidDeck cherry-picked (-x) in
  order (conflicts: systray.c WM_MEASUREITEM kept + XP cases; wine.inf.in aero (Wine 12's renamed light) +
  winexp; configure.ac win10.msstyles without win32k.sys; overlay patch files and build-step lines dropped);
  explorer falls back to aero.msstyles. Backup ref refs/backup/20261206/wine-12-rc1-before-themes (e96f74ef).
- v19 Windows 10 patches on top: desktop icon selection, explorer win10 theme (Windows 10 default), win32u win10
  frames, Control Panel background. 80 patches, all apply in order on the themed base.

## 2026-12-06 12:02 EST — build 6: v19 feature set part 1: esync fixed, userspace ntsync, sync fixes, quick fixes (wine-12-rc1)
- User: Wine 12 must have esync + ntsync like Proton and the v19 feature set ("debug stripped, arihany fixes, randr,
  winemaxdll, esync, ntsync user space, unixlibs, directaudio, win10 theme and xp"); "do them all until finished".
- ESYNC ROOT CAUSE: Wine 12's server/inproc_sync.c (and ntdll sync.c) compile the in-process sync code only under
  NTSYNC_IOC_EVENT_READ, i.e. when linux/ntsync.h exists. The Android NDK has no such header, so the server built
  the empty fallback: no esync objects, every esync wait fell back to the server plus a failed request first
  (probe: 50 game threads in read(); DD-Proton 14.1 X11 esync: 54 in ppoll). Proton ships ntsync_tmp.h. Fix
  w12/ntsync_uapi_header.patch (v19's ntsync_tmp.h when linux/ntsync.h is missing). Reference on the FIT, same
  X11 container settings: DD-Proton 14.1 v19 esync DiRT benchmark av 129.3 / min 79.4 fps.
- Re-added: esync/fsync (android/patches/sync, 17), userspace ntsync (v19 ntsync_userspace.patch refitted +
  android/ntsync_android glue + CI builds GameNative/ntsync-android 7ce6435), v19 fixes alert_fd_close,
  ntsync_wait_any_duplicates (#128), futex entry pool (l4nr3), i386 lost wake (maxjivi05) + GE stale-alert take,
  Sleep(0) throttle (#119) + work reset.
- Quick ones: shell32 drive-root copy guard (arihany fix 2), WINE_FAST_YIELD, WINEVMEMMAXSIZE.
- CI gate now requires esync (WINEESYNC) + userspace ntsync strings. 75 patches.

## 2026-12-06 07:13 EST — build 5 DEVICE-PROVEN on the Pocket FIT; .wcp staged (wine-12-rc1 8364f91b)
- CI: Nightlies run 47645816761 (source 0186f819 = code 8364f91b): 47/47 patches, no esync, FEX-unixlib search in.
  wcp sha256 8019b763c0d26761feb802c0efb5c0420280c65b1d3490340354dc6fed2d2b6a, staged on the FIT as
  /sdcard/Download/Bannerlator-Wine-12.0-rc1-arm64ec-8364f91b.wcp (+ .sha256; host == device).
- Bannerlator FIT (feat/neuralscale 4c687acc build), Container-2 = Wine 12.0-1 (rc1), X11, Banners-AIO 20261205-r4,
  DXVK 2.4.1 gplasync, VKD3D 3.2, FEXCore 2612-unix:
  - desktop + Wine file manager (wfm "Computer"): opens, drives listed, double-click opens C:, Start menu PASS.
  - AIO Graphics Test 2.3.1 standalone --cube, 15 s each, pictures checked, 0 fatal: avg / 1% low
    vk 2163/578, gl 2201/584, dx12 3125/678, dx11 2824/600, dx10 2766/563, dx9 3092/737, dx8 3071/709, dx7 1711/492.
  - DiRT Showdown (SD card, D3D11/DXVK, 32-bit) built-in benchmark with Bannerlator defaults: av 40.87 / min 28.13 fps.
  - Megabonk (Unity x64, D3D11): starts, first screen at ~226 fps (waits for input).
  - OpenAL installer from the SD card runs (noexec fix).
  - Undertale (copy with CODEX.dll): page fault in i386 ntdll at start, SAME on DD-Proton 14.1 = not this layer.
- Open: GPU windows' caption buttons draw as blank white boxes and their title text is missing (wfm frame fine);
  sync is wineserver only (esync port removed; faster sync = follow-up); no x86_64 leg; no Wayland driver
  (--without-wayland, X11 containers only). Not merged/released (user word); Actions on proton-wine disabled by GitHub.

## 2026-12-06 06:48 EST — build 5: esync removed (Bannerlator falls back to wineserver sync) (wine-12-rc1)
- DiRT Showdown benchmark on build 4: esync (Bannerlator's default) = race at ~3 fps, GPU 3-5 %, CPU ~25 %; with
  Container-2 sync set to wineserver = 34 fps in the race and the benchmark completes: av 39.2 / min 20.2 fps
  (game defaults 1024x768 2xMSAA, X11). Thread probe (esync): 80 threads, 6 job workers ~33 % CPU each, dxvk-cs
  nearly idle, 50 threads in read(). The esync port onto Wine 12's inproc sync framework is not usable for real
  multi-threaded games; Bannerlator offers esync and makes it the default whenever ntdll.so has "WINEESYNC".
- Build 5 drops android/patches/sync (17 patches; the other 47 apply unchanged) and the CI gate now FAILS if
  "WINEESYNC" is in ntdll.so/wineserver. Faster sync (esync fix or the userspace ntsync of proton_11.14.1-DroidDeck)
  = follow-up.

## 2026-12-06 06:31 EST — build 4 on the FIT: SD-card programs run, DiRT Showdown launches (wine-12-rc1)
- CI: Nightlies run 47643177796 (source 9705f334 = code 63e53620, 64/64 applied, verify PASS, wcp sha256 954e0612).
- oalinst.exe /s straight from the SD card (F:, noexec FUSE) now runs and installs OpenAL into system32 + syswow64
  (build 3 page-faulted on it): noexec fix device-proven.
- DiRT Showdown (SD, D3D11 via DXVK 2.4.1, 32-bit under FEX): loads and renders (loading screens, Nevada track
  flyover at 3:00 on the cold first run). Benchmark result pending (rerun with a longer window).

## 2026-12-06 06:19 EST — build 4: PE images readable from noexec SD cards + 8 Android fixes from 14.1 (wine-12-rc1)
- Build 3 (FIT, Container-2, X11): ALL 8 AIO cubes PASS, pictures checked, DXVK/VKD3D in use: avg / 1% low
  vk 2173/571, gl 2225/573, dx12 2767/637, dx11 2853/589, dx10 2829/613, dx9 3037/726, dx8 3060/718, dx7 1726/508.
  Cosmetic open: GPU windows' caption buttons draw as blank white boxes, their title bar loses its text.
- First game step (OpenAL installer from the DiRT folder on the SD card): "failed to set protection on oalinst.exe
  section .text, noexec filesystem?" then a page fault. The SD card is mounted noexec. 14.1 loads PE images into
  anonymous memory (force_anon in its virtual.c patch); Wine 12 equivalent: w12/dlls_ntdll_unix_virtual.c_android_
  images_read_noexec (map_image_into_view with removable=TRUE on Android).
- Added from proton_11.14.1-DroidDeck (all apply as-is): ws2_32 getaddrinfo AI_V4MAPPED emulation, UTF-8 default
  locale, NLS read fallback, files not read-only on shared storage, Android case-insensitive lookups, Users ACE on
  system dirs, xattr-less filesystems, case folding with missing files.

## 2026-12-06 06:06 EST — build 3: Bannerlator EmulateModeset/Modelist keys + GL direct path (wine-12-rc1)
- Build 2 AIO: Vulkan cube PASS (2179 avg / 599 1% low, picture right). OpenGL: app quit after ~20 s, no result:
  "Using experimental framebuffer OpenGL surface" then "X connection to :0 broken". Cause: Bannerlator writes
  "EmulateModeset"="Y" and "EmulateModelist"="Y" meaning "emulation off" (older Proton reading; it only writes
  "N" when win32u has the Valve InfPath marker) for xrandr-capable layers; build 2 got xrandr, Wine 12 reads the
  keys literally -> modeset emulation ON -> offscreen framebuffer GL surface -> the Android X server drops the
  client. My build-1 refit had also made EmulateModelist literal (11.16 kept the inverted reading) = my mistake.
  Fixes: w12/dlls_win32u_sysparams.c_bannerlator_emulate_keys (Android: "Y" = off for both) +
  w12/dlls_win32u_opengl.c_android_no_framebuffer_surface (Android: GL windows keep the direct GLX drawable).
- D3D12 "Could not create the Direct3D 12 swapchain" was MY test setup: copying Container-1 settings also copied
  its "already extracted" markers (extraData dxwrapper/wincomponents), so Bannerlator never put DXVK/VKD3D into
  Container-2 and Wine's own dxgi/wined3d ran. Markers restored; next launch extracts DXVK 2.4.1 + VKD3D 3.2.

## 2026-12-06 05:58 EST — build 2 device test: desktop + Wine file manager PASS (wine-12-rc1)
- CI: Nightlies run 47639561143 (source 74d41a7d, 53/53 applied; run 47639282478 failed at configure: no
  FONTCONFIG_LIBS export, fixed). Installed on the FIT as contents/Wine/12.0-1-arm64ec-0.
- Container-2 (X11): explorer, winhandler and wfm.exe start; desktop draws the Bannerlator wallpaper + Wine 12
  taskbar; "Computer" (wfm) opens, double-click C: lists the container folders; Start menu opens. Device-proven.
- Next: AIO cube per API (vk gl dx12 dx11 dx10 dx9 dx8 dx7), games.

## 2026-12-06 05:35 EST — build 2: preloader + GLX fixes (wine-12-rc1)
- Device test build 1 (FIT, Container-2): "The game exited before rendering, exit code 139". wineboot segfaulted
  in 10 ms; dmesg: wine-preloader instruction abort at pc 0x7d40016c. ROOT CAUSE: upstream configure links the
  Android preloader at -Ttext=0x7d400000 and Wine 12 (f8da67d3, "Reserve the entire low 8G on 64-bit") makes the
  preloader reserve 0x110000-0x200000000, so it maps over its own code. Fix: w12/loader_preloader.c_android_low_8g_hole
  (Android 64-bit: 0x110000-0x7d400000 + 0x7e000000-0x200000000). Swap-tested with a byte-patched preloader: Wine starts.
- Then the desktop never appeared: explorer initializes OpenGL to list GPUs (get_opengl_gpus during the display
  device update) and makes the root context current on a GLX pbuffer; the Android X server answers CreatePbuffer
  with BadImplementation (it has GLX windows/pixmaps, no pbuffers). Fixes: w12/dlls_winex11.drv_opengl.c_android_null_window
  (null drawable = hidden 1x1 GLX window on Android) + w12/dlls_win32u_opengl.c_no_gpu_probe_without_egl (no GL init
  for the GPU list when EGL is off: no EGL devices to list).
- Configure now --with-fontconfig/--with-xrandr/--with-xrender like proton_11.14.1-DroidDeck (same termuxfs).

## 2026-12-06 05:25 EST — build 1 CI-green, installed on the Pocket FIT, first launch next (wine-12-rc1)
- CI: GitHub reports Actions DISABLED for proton-wine (dispatch -> HTTP 422 "Actions has been disabled for this
  repository"; no runs or push events for this branch). Runner = The412Banner/Nightlies branch build/wine-12-rc1
  (only the workflow), which checks out this branch. Run 47635862215: source 777d987f, 50/50 patches APPLIED,
  verify tree/esync/FEX-unixlib PASS, wcp 115 MB sha256 2775e3e4...
- Bannerlator FIT (feat/neuralscale 4c687acc build): layer installed as contents/Wine/12.0-1-arm64ec-0;
  Container-2 created in the app (Wine 12.0-1 picked by default, X11), graphics settings copied from Container-1
  (Banners-AIO 20261205-r4, DXVK 2.4.1 gplasync, VKD3D 3.2, FEXCore 2612-unix, esync, limiter off).
- Next: desktop + Wine file manager, AIO cubes vk gl dx12 dx11 dx10 dx9 dx8 dx7, games (DiRT Showdown benchmark,
  Undertale 32-bit, Megabonk).
- Removed the dispatch-only copy build-proton.yml (no use while Actions is disabled here).

## 2026-12-06 — Wine 12.0-rc1 bionic arm64ec layer (wine-12-rc1, building)
- Why: user asked for a Wine 12.0-rc1 layer for Bannerlator, tested on the Pocket FIT
  (Wine file manager + desktop, games, all AIO cube APIs).
- Base: WineHQ wine-12.0-rc1 (42c95e676ec8, released 2026-12-04 14:58 EST).
- Built: overlay feef444a (see commit message for the refit list). Strict patch loop.
- CI: build-wine12-rc1-sdk28.yml (artifact wine-12.0-rc1-arm64ec).
- Device test: not yet.
- Open/next: CI green -> install the .wcp in Bannerlator on the FIT -> new X11 container -> tests.
