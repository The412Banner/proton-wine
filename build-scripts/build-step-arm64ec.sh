#!/bin/bash

export ARCH="aarch64"
export WIN_ARCH="arm64ec,aarch64,i386"
export OUTPUT_DIR="$HOME/compiled-files-aarch64"

export deps="$HOME/termuxfs/aarch64/data/data/com.termux/files/usr"
export RUNTIME_PATH="/data/data/com.termux/files/usr"
export install_dir=$deps/../opt/wine

#export TOOLCHAIN="$HOME/Android/android-ndk-r27d/toolchains/llvm/prebuilt/linux-x86_64/bin"
export TOOLCHAIN="$HOME/Android/Sdk/ndk/27.3.13750724/toolchains/llvm/prebuilt/linux-x86_64/bin"
export LLVM_MINGW_TOOLCHAIN="$HOME/toolchains/llvm-mingw-20250920-ucrt-ubuntu-22.04-x86_64/bin"
export TARGET=aarch64-linux-android28
export PATH=$LLVM_MINGW_TOOLCHAIN:$PATH

# ccache: cache compiled objects so re-runs with unchanged Wine source skip recompilation. Unix side:
# wrap the full-path NDK clang. PE side (--with-mingw=clang, resolved via PATH): masquerade clang/clang++
# with ccache symlinks placed first on PATH, so Wine's cross-compiler calls go through ccache too.
if command -v ccache >/dev/null 2>&1; then
  export CCACHE_DIR="${CCACHE_DIR:-$HOME/.ccache}"
  ccache -M 3G >/dev/null 2>&1 || true
  mkdir -p "$HOME/ccache-bin"
  ln -sf "$(command -v ccache)" "$HOME/ccache-bin/clang"
  ln -sf "$(command -v ccache)" "$HOME/ccache-bin/clang++"
  export PATH="$HOME/ccache-bin:$PATH"
  export CC="ccache $TOOLCHAIN/$TARGET-clang"
  export CXX="ccache $TOOLCHAIN/$TARGET-clang++"
else
  export CC=$TOOLCHAIN/$TARGET-clang
  export CXX=$TOOLCHAIN/$TARGET-clang++
fi
export AS=$TOOLCHAIN/$TARGET-clang
export AR=$TOOLCHAIN/llvm-ar
export LD=$TOOLCHAIN/ld
export RANLIB=$TOOLCHAIN/llvm-ranlib
export STRIP=$TOOLCHAIN/llvm-strip
export DLLTOOL=$LLVM_MINGW_TOOLCHAIN/llvm-dlltool

export PKG_CONFIG_LIBDIR=$deps/lib/pkgconfig:$deps/share/pkgconfig
export ACLOCAL_PATH=$deps/lib/aclocal:$deps/share/aclocal
export CPPFLAGS="-I$deps/include --sysroot=$TOOLCHAIN/../sysroot"

# -g0 = don't emit debug info (the bulk of the tree size); -O2 = normal release optimisation.
# Applied to the ELF/unix side via CFLAGS below and to the arm64ec PE side via CROSSCFLAGS.
# (A post-install llvm-strip pass in --install trims the remaining symbol tables.)
export C_OPTS="-g0 -O2 -Wno-declaration-after-statement -Wno-implicit-function-declaration -Wno-int-conversion -DHAVE_SYS_EVENTFD_H"
export CFLAGS=$C_OPTS
export CXXFLAGS=$C_OPTS
export CROSSCFLAGS="-g0 -O2"
export LDFLAGS="-L$deps/lib -Wl,-rpath=$RUNTIME_PATH/lib"

export FREETYPE_CFLAGS="-I$deps/include/freetype2"
export FONTCONFIG_LIBS="-L$deps/lib -lfontconfig -lfreetype -lexpat"
export PULSE_CFLAGS="-I$deps/include/pulse"
export PULSE_LIBS="-L$deps/lib/pulseaudio -lpulse"
export SDL2_CFLAGS="-I$deps/include/SDL2"
export SDL2_LIBS="-L$deps/lib -lSDL2"
export X_CFLAGS="-I$deps/include/X11"
export X_LIBS="-landroid-sysvshm"
export GSTREAMER_CFLAGS="-I$deps/include/gstreamer-1.0 -I$deps/include/glib-2.0 -I$deps/lib/glib-2.0/include -I$deps/glib-2.0/include -I$deps/lib/gstreamer-1.0/include"
export GSTREAMER_LIBS="-L$deps/lib -lgstgl-1.0 -lgstapp-1.0 -lgstvideo-1.0 -lgstaudio-1.0 -lglib-2.0 -lgobject-2.0 -lgio-2.0 -lgsttag-1.0 -lgstbase-1.0 -lgstreamer-1.0"
export FFMPEG_CFLAGS="-I$deps/include/libavutil -I$deps/include/libavcodec -I$deps/include/libavformat"
export FFMPEG_LIBS="-L$deps/lib -lavutil -lavcodec -lavformat"

# Wayland driver deps (winewayland.drv). The bionic aarch64 libs+headers are vendored in
# android/wayland-deps and staged into $deps by the workflow. Like the other deps above we
# set *_CFLAGS/_LIBS explicitly so configure uses them directly instead of pkg-config (whose
# .pc prefix points at an absolute Termux path that doesn't exist on the CI host). The host
# wayland-scanner (x86_64) is found on PATH via AC_PATH_PROG.
export WAYLAND_CLIENT_CFLAGS="-I$deps/include"
export WAYLAND_CLIENT_LIBS="-L$deps/lib -lwayland-client"
export WAYLAND_EGL_CFLAGS="-I$deps/include"
export WAYLAND_EGL_LIBS="-L$deps/lib -lwayland-egl"
export XKBCOMMON_CFLAGS="-I$deps/include"
export XKBCOMMON_LIBS="-L$deps/lib -lxkbcommon"
export XKBREGISTRY_CFLAGS="-I$deps/include"
export XKBREGISTRY_LIBS="-L$deps/lib -lxkbregistry"

# Stage the vendored wayland/xkb bionic deps into the sysroot (idempotent; only if present so
# a stripped checkout still builds the non-wayland path).
_WLD="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)/android/wayland-deps/usr"
if [ -d "$_WLD" ]; then
  mkdir -p "$deps/lib/pkgconfig" "$deps/include"
  cp -rn "$_WLD/lib/." "$deps/lib/" 2>/dev/null || true
  cp -rn "$_WLD/include/." "$deps/include/" 2>/dev/null || true
  echo "Staged vendored wayland/xkb deps into $deps"
fi

for arg in "$@"
do
  if [ "$arg" == "--enable-16kb-pages" ];
  then
    echo "Enabling 16KB page size support..."
    export TARGET=aarch64-linux-android35
    export C_OPTS="$C_OPTS -DANDROID_SUPPORT_FLEXIBLE_PAGE_SIZES"
    export CFLAGS="$C_OPTS"
    export CXXFLAGS="$C_OPTS"
    export LDFLAGS="$LDFLAGS -Wl,-z,max-page-size=16384"
    echo "16KB page size support enabled"
  fi

  if [ "$arg" == "--build-ntsync-android" ];
  then
    # Userspace ntsync backend, used ONLY when WINENTSYNC=1 is set at runtime
    # (esync stays the default). ntsync-android by Joshua Tam (joshuatam,
    # GameNative), https://github.com/GameNative/ntsync-android, LGPL-3.0-only;
    # the workflow checks it out pinned to 7ce6435. Statically linked into
    # ntdll.so and wineserver (-lntsync_android in both UNIX_LIBS), so the
    # link is unconditional and a failed build here must stop the layer.
    SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
    PROJECT_ROOT="$(dirname "$SCRIPT_DIR")"
    NTSYNC_DIR="${NTSYNC_ANDROID_DIR:-$PROJECT_ROOT/../ntsync-android}"
    NTSYNC_TRIPLE=aarch64-linux-android
    if [ ! -f "$NTSYNC_DIR/Cargo.toml" ]; then
        echo "FATAL: ntsync-android not found at $NTSYNC_DIR"
        exit 1
    fi
    echo "Building libntsync_android.a ($NTSYNC_TRIPLE) from $NTSYNC_DIR @ $(git -C "$NTSYNC_DIR" rev-parse HEAD 2>/dev/null)"
    rustup target add "$NTSYNC_TRIPLE" || exit $?
    # Build from the crate root so its .cargo/config.toml applies (it only
    # matters for the cdylib; the static archive takes the page alignment of
    # ntdll.so/wineserver, i.e. this script's LDFLAGS).
    ( cd "$NTSYNC_DIR" && env CARGO_TARGET_AARCH64_LINUX_ANDROID_LINKER="$TOOLCHAIN/$TARGET-clang" AR="$TOOLCHAIN/llvm-ar" \
        cargo build --release --locked --target "$NTSYNC_TRIPLE" ) || { echo "FATAL: ntsync-android build failed"; exit 1; }
    mkdir -p "$deps/lib"
    cp "$NTSYNC_DIR/target/$NTSYNC_TRIPLE/release/libntsync_android.a" "$deps/lib/" || { echo "FATAL: libntsync_android.a missing"; exit 1; }
    rm -f "$deps/lib/libntsync_android.so"
    echo "Copied libntsync_android.a ($NTSYNC_TRIPLE) to $deps/lib/"
  fi

  if [ "$arg" == "--build-sysvshm" ];
  then
    # Build android_sysvshm library
    SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
    PROJECT_ROOT="$(dirname "$SCRIPT_DIR")"

    if [ -d "$PROJECT_ROOT/android/android_sysvshm" ]; then
        echo "Building android_sysvshm library..."
        cd "$PROJECT_ROOT/android/android_sysvshm"
        ./build-aarch64.sh
        if [ $? -eq 0 ]; then
            echo "android_sysvshm built successfully"
            # Copy the library to deps/lib for linking
            mkdir -p "$deps/lib"
            cp build-aarch64/libandroid-sysvshm.so "$deps/lib/"
            echo "Copied libandroid-sysvshm.so to $deps/lib/"
        else
            echo "Warning: android_sysvshm build failed"
        fi
        cd "$PROJECT_ROOT"
    fi
  fi

  if [ "$arg" == "--configure" ];
  then
    ./configure \
      --enable-archs=$WIN_ARCH \
      --host=$TARGET \
      --prefix $install_dir \
      --bindir $install_dir/bin \
      --libdir $install_dir/lib \
      --exec-prefix $install_dir \
      --with-mingw=clang \
      --with-wine-tools=./wine-tools \
      --enable-win64 \
      --disable-win16 \
      --enable-nls \
      --disable-amd_ags_x64 \
      --enable-wineandroid_drv=no \
      --disable-tests \
      --with-alsa \
      --without-capi \
      --without-coreaudio \
      --without-cups \
      --without-dbus \
      --without-ffmpeg \
      --with-fontconfig \
      --with-freetype \
      --without-gcrypt \
      --without-gettext \
      --with-gettextpo=no \
      --without-gphoto \
      --with-gnutls \
      --without-gssapi \
      --with-gstreamer \
      --without-inotify \
      --without-krb5 \
      --without-netapi \
      --without-opencl \
      --with-opengl \
      --without-osmesa \
      --without-oss \
      --without-pcap \
      --without-pcsclite \
      --without-piper \
      --with-pthread \
      --with-pulse \
      --without-sane \
      --with-sdl \
      --without-udev \
      --without-unwind \
      --without-usb \
      --without-v4l2 \
      --without-vosk \
      --with-vulkan \
      --with-wayland \
      --without-xcomposite \
      --without-xfixes \
      --without-xinerama \
      --with-xrandr \
      --with-xrender \
      --without-xshape \
      --with-xshm \
      --without-xxf86vm

    # HARD GATE: this script has no `set -e`, so a fatal ./configure (e.g. a missing --with dep
    # aborting via as_fn_error) would otherwise fall through to the patch loop, which returns 0,
    # and green-light a Makefile-less tree -> the --build step then dies with "No targets ... no
    # makefile found". Fail LOUDLY here instead. (build #1 masking postmortem, 2026-08-22)
    if [ ! -f Makefile ]; then
      echo "CONFIGURE FAILED: no top-level Makefile produced (configure aborted before generating it)"; exit 1
    fi

    echo "Applying patches..."

    PATCHES=(
      # Wine 12.0-rc1: fitted in this order (each applies on top of the previous ones)
      "common/dlls_dnsapi_libresolv_c.patch"
      "common/dlls_dnsapi_record_c.patch"
      "p141/dlls_nsiproxy.sys_ip.c.patch"
      "p141/dlls_nsiproxy.sys_ndis.c.patch"
      "p141/dlls_nsiproxy.sys_nsi_common.h.patch"
      "common/dlls_user32_makefile_in.patch"
      "common/dlls_ws2_32_socket_c.patch"
      "common/server_unicode_c.patch"
      "common/midi_support.patch"
      "common/dlls_winebus_sys_bus_sdl_c.patch"
      "common/dlls_winex11_drv_bitblt_c.patch"
      "common/dlls_winex11_drv_desktop_c.patch"
      "p141/dlls_winex11.drv_keyboard.c.patch"
      "p141/dlls_winex11.drv_opengl.c.patch"
      "p141/dlls_winex11.drv_window.c.patch"
      "p141/dlls_winex11.drv_x11drv.h.patch"
      "p141/dlls_winex11.drv_x11drv_main.c.patch"
      "common/dlls_ntdll_unix_loader_prefix_dllpath.patch"
      "common/dlls_ntdll_unix_virtual_bionic_c.patch"
      "common/dlls_win32u_sysparams_c.patch"
      "common/dlls_ntdll_signal_x86_64_xstate_c.patch"
      "common/dlls_ntdll_unix_virtual_xstate_config_c.patch"
      "common/dlls_winepulse_drv_pulse_c.patch"
      "common/programs_explorer_desktop_c.patch"
      "common/dlls_ntdll_unix_server_c.patch"
      "common/programs_winebrowser_makefile_in.patch"
      "common/programs_winebrowser_main_c.patch"
      "common/dlls_user32_clipboard_c.patch"
      "common/dlls_win32u_clipboard_c.patch"
      "arm64ec/loader_wine_inf_in.patch"
      "arm64ec/programs_wineboot_wineboot_c.patch"
      "test-bylaws/dlls_vcruntime140_1_vcruntime140_1_spec.patch"
      "w12/dlls_winex11.drv_mouse.c_warp_without_grab.patch"
      "w12/loader_preloader.c_android_low_8g_hole.patch"
      "w12/dlls_winex11.drv_opengl.c_android_null_window.patch"
      "w12/dlls_win32u_opengl.c_no_gpu_probe_without_egl.patch"
      "w12/dlls_win32u_sysparams.c_bannerlator_emulate_keys.patch"
      "w12/dlls_win32u_opengl.c_android_no_framebuffer_surface.patch"
      "w12/dlls_ntdll_unix_virtual.c_android_images_read_noexec.patch"
      "p141/dlls_ws2_32_unixlib.c.patch"
      "p141/dlls_ntdll_unix_env.c.patch"
      "p141/dlls_ntdll_unix_env_c_nls_fallback.patch"
      "p141/dlls_ntdll_unix_file.c_wine_files_not_readonly.patch"
      "p141/dlls_ntdll_unix_file.c_android_case_insensitive.patch"
      "p141/server_file.c_directory_users_ace.patch"
      "p141/dlls_ntdll_unix_file.c_xattr_less_filesystems.patch"
      "p141/dlls_ntdll_unix_file.c_case_folding_missing_file.patch"
      "p141/dlls_shell32_shlfileop.c.patch"
      "w12/dlls_ntdll_unix_sync.c_fast_yield.patch"
      "w12/dlls_ntdll_unix_virtual.c_vmem_max_size.patch"
      "w12/ntsync_uapi_header.patch"
      "sync/create_dlls_ntdll_unix_fsync_c.patch"
      "sync/create_dlls_ntdll_unix_fsync_h.patch"
      "sync/dlls_ntdll_unix_unix_private_h.patch"
      "sync/create_server_fsync_c.patch"
      "sync/create_server_fsync_h.patch"
      "sync/create_dlls_ntdll_unix_esync_c.patch"
      "sync/create_dlls_ntdll_unix_esync_h.patch"
      "sync/create_server_esync_c.patch"
      "sync/create_server_esync_h.patch"
      "sync/server_protocol_def.patch"
      "sync/dlls_ntdll_Makefile_in.patch"
      "sync/server_Makefile_in.patch"
      "sync/dlls_ntdll_unix_sync_c.patch"
      "sync/dlls_ntdll_unix_server_c.patch"
      "sync/server_main_c.patch"
      "sync/server_thread_c.patch"
      "sync/server_inproc_sync_c.patch"
      "w12/ntsync_userspace.patch"
      "p141/dlls_ntdll_unix_sync.c_ntsync_wait_any_duplicates.patch"
      "p141/dlls_ntdll_unix_thread.c_alert_fd_close.patch"
      "w12/dlls_ntdll_sync.c_futex_entry_pool.patch"
      "w12/dlls_ntdll_sync.c_i386_lost_wake.patch"
      "w12/dlls_ntdll_unix_sync_c_sleep0_yield_throttle.patch"
      "w12/dlls_ntdll_unix_sync.c_sleep0_work_reset.patch"
      "p141/programs_explorer_desktop.c_icon_selection.patch"
      "p141/programs_explorer_win10_theme.patch"
      "p141/dlls_win32u_defwnd.c_win10_frames.patch"
      "p141/dlls_shell32_control.c_window_background.patch"
      "w12/dlls_ntdll_unix_sync.c_sleep0_reset_placement.patch"
      # rest of v19 (p141 set), refitted onto Wine 12 in order; not applicable: opengl32 qsort assert,
      # kernelbase native_system_info + winemenubuilder + process_breakpoint_rip (upstream), unixlib_name,
      # opwr/opwr_readback/vulkan other_process_readback/winewayland other_process_frames (Wine 12 has no
      # other-process surfaces; off by default in v19), gn117 registry tmp (server saves), gn107/icuuc_icuin
      # (Wine 12 ships ICU), wg_parser (Proton media converter only)
      "w12/dlls_gdiplus_region.c.patch"
      "w12/dlls_xinput1_3_main.c.patch"
      "w12/dlls_wow64_syscall.c.patch"
      "w12/dlls_ntdll_unix_virtual.c_relocate_high_allocs.patch"
      "w12/dlls_crypt32_cert.c_enhkey_usage.patch"
      "w12/dlls_ntdll_unix_virtual.c_emu_stack_release.patch"
      "w12/dlls_ntdll_signal_arm64ec_c_cross_process_work_callback.patch"
      "w12/dlls_ntdll_ntdll.spec_arm64ec_extended_eflags.patch"
      "w12/dlls_ntdll_signal_arm64ec.c_emulator_notifications.patch"
      "w12/dlls_ntdll_unwind.h_emulator_notifications.patch"
      "w12/dlls_ntdll_unix_virtual.c_arm64ec_hybrid_pointers_image_copies.patch"
      "w12/dlls_ntdll_signal_arm64ec.c_arm64x_import_thunk_hotpatch.patch"
      "w12/dlls_ntdll_signal_arm64ec.c_get_context_null.patch"
      "w12/dlls_ntdll_process.c_cpu_area_no_trace.patch"
      "w12/dlls_ws2_32_unixlib.c_gn144_dns_canonname.patch"
      "w12/dlls_winegstreamer_unixlib.c_gn63_audio_transcode_skip.patch"
      "w12/dlls_wintypes_main.c_gn100_border_required.patch"
      "w12/dlls_ntdll_unix_system_c_power_cache.patch"
      "w12/dlls_ntdll_signal_arm64ec_c_ffwd_import.patch"
      "w12/dlls_ntdll_signal_arm64ec_c_fast_continue.patch"
      "w12/dlls_winex11_drv_mouse_c_clip_regrab.patch"
      "w12/dlls_winex11_drv_mouse_c_clip_grab_foreground.patch"
      "w12/dlls_win32u_winstation_c_default_desktop_alias.patch"
      "w12/dlls_ntdll_loader_c_app_environment_hacks.patch"
      "w12/server_mapping.c_image_pool.patch"
      "w12/dlls_winex11.drv_opengl.c_no_error.patch"
      "w12/dlls_ws2_32_socket.c_dirt_telemetry.patch"
      "w12/dlls_ntdll_unix_socket_c_recv_fastpath.patch"
      "w12/dlls_ntdll_unix_loader.c_aarch64_pe_dir.patch"
      "w12/dlls_winex11.drv_init.c_offscreen_check_cache.patch"
      "w12/dlls_ntdll_unix_virtual_c_emulated_code_write.patch"
      "w12/server_file.c_android_shared_storage_owner.patch"
      "w12/dlls_ntdll_wow_forever_arm64ec.patch"
      "w12/dlls_ncrypt_main.c_persisted_keys.patch"
      "w12/dlls_ntdll_loader.c_gn72_stale_x64_drivers.patch"
      "w12/dlls_win32u_opengl.c_gn88_gamma_glsl140.patch"
      "w12/dlls_ntdll_signal_arm64_c_no_unwind_progress.patch"
      "w12/dlls_ntdll_unix_virtual_c_v8_sandbox_address_space.patch"
      "w12/dlls_ntdll_unix_virtual_c_v8_electron_main.patch"
      "w12/dlls_ntdll_loader_c_hide_wine_exports_ea_launchers.patch"
      "w12/dlls_nsiproxy.sys_ndis.c_stable_mac.patch"
      "w12/dlls_win32u_sysparams.c_modelist.patch"
      # v19 Wayland (Bannerlator compositor: banner_desktop_v1 desktop mode, HDR10 EDID, bundled
      # Turnip/EGL/xkb, touch, animated cursors, desktop pointer, capture cursor, other process frames: GN #122 readback, Wayland only).
      "w12/wayland_winewayland_bannerlator_port.patch"
      "w12/wayland_winewayland_ge_cursor_constraint.patch"
      "w12/wayland_winewayland_touch_support_wl_touch_WM_POINTER_.patch"
      "w12/wayland_winewayland_encode_touch_lparam_as_normalized_virtual_screen.patch"
      "w12/wayland_winewayland_animated_cursors.patch"
      "w12/wayland_winewayland_desktop_pointer_input.patch"
      "w12/wayland_server_queue.c_cursor_capture_window.patch"
      "w12/wayland_winewayland_other_process_frames.patch"
      "w12/wayland_win32u_opengl.c_use_egl_env.patch"
      # GE-Proton11-9 wine-staging tier (v19 63de7898ca8): Hide_Wine_Exports (opt-in), debugger on WinSta0, winex11 IME thread data + WS_EX_LAYERED|COMPOSITED. Not here: winedevice default drivers (new modules need configure).
      "w12/ge_01_stg9_ntdll_hide_wine_exports.patch"
      "w12/ge_02_stg9_kernelbase_debugger_winsta0.patch"
      "w12/ge_03_stg9_winex11_ime_check_thread_data.patch"
      "w12/ge_04_stg9_winex11_window_style_composited.patch"
      # GE-Proton11-9 wine-hotfixes tier (v19 17ad88f8368): crypt32 PFX/SHA-256/NCrypt, d2d1 Le Mans Ultimate, server/ntdll exit fixes (Richard Burns Rally, Warframe, Lineage II), shared cursors, power status, wined3d GL identity, Unity dxgi, INT3 hack (opt-in). Already upstream in Wine 12: Warcraft III chain config, NCryptDecrypt, SQM id, schannel size, LAA, native DLL by version, ole32 clipboard, icu forwarders.
      "w12/ge_01_ge9hf_ntdll_srw_exit_terminate.patch"
      "w12/ge_02_ge9hf_winex11_resize_poll_busy_queue.patch"
      "w12/ge_03_ge9hf_urlmon_sync_bind_pump.patch"
      "w12/ge_04_ge9hf_crypt32_pfx_machine_keyset.patch"
      "w12/ge_05_ge9hf_crypt32_pfx_container_key_spec.patch"
      "w12/ge_06_ge9hf_crypt32_reject_ncrypt_only_keys.patch"
      "w12/ge_07_ge9hf_crypt32_sha256_cert_props.patch"
      "w12/ge_08_ge9hf_d2d1_tint_effect.patch"
      "w12/ge_09_ge9hf_d2d1_sprites_tint_layers.patch"
      "w12/ge_10_ge9hf_d2d1_isolate_clip_stacks.patch"
      "w12/ge_11_ge9hf_version_getfileversioninfobyhandle.patch"
      "w12/ge_12_ge9hf_ws2_32_connect_null_addr.patch"
      "w12/ge_13_ge9hf_kernel32_power_status_async.patch"
      "w12/ge_14_ge9hf_wined3d_gl_gpu_identity.patch"
      "w12/ge_15_ge9hf_server_offdesktop_minimized_paint.patch"
      "w12/ge_16_ge9hf_win32u_shared_cursors.patch"
      "w12/ge_17_ge9hf_ntdll_block_apcs_exit.patch"
      "w12/ge_18_ge9hf_server_close_handle_freed_table.patch"
      "w12/ge_19_ge9hf_dxgi_unity_crash.patch"
      "w12/ge_20_ge9hf_kernelbase_reggetvalue_rrf.patch"
      "w12/ge_21_ge9hf_kernel32_int3_hack.patch"
      # GE-Proton11-9 proton tier (v19 9f0580724cb): winealsa channel override, QueryAdapterInfo, WINE_NO_WM_DECORATION, WINE_BLOCK_HOSTS, upscaler DLL override + OptiScaler (opt-in env), serial DTRRTS. Not here: fshack FSR (no fshack in Wine 12).
      "w12/ge_05_prot9_winealsa_channel_count_override.patch"
      "w12/ge_06_prot9_win32u_queryadapterinfo_cases.patch"
      "w12/ge_07_prot9_win32u_no_wm_decoration.patch"
      "w12/ge_08_prot9_ws2_32_block_hosts.patch"
      "w12/ge_09_prot9_kernelbase_upscaler_dll_override.patch"
      "w12/ge_10_prot9_ntdll_optiscaler_injection.patch"
      "w12/ge_11_prot9_ntdll_serial_get_dtrrts.patch"
      # GE-Proton11-9 video tier (v19 db170a9c20a): standalone DirectShow/MF/ddraw game fixes (winegstreamer stays the backend).
      "w12/ge_01_vid9_0008-quartz-tokyo-necro.patch"
      "w12/ge_02_vid9_0009-mfreadwrite-atelier-marie.patch"
      "w12/ge_03_vid9_0024-mf-samplegrabber-callback-unlocked.patch"
      "w12/ge_04_vid9_0027-qasf-asfreader-decommit-first.patch"
      "w12/ge_05_vid9_0031-mfmediaengine-autoplay-on-load.patch"
      "w12/ge_06_vid9_0045-mfmediaengine-media-type-stream-attributes.patch"
      "w12/ge_07_vid9_0046-mfmediaengine-get-stream-selection.patch"
      "w12/ge_08_vid9_0056-rtworkq-release-serial-items.patch"
      "w12/ge_09_vid9_0067-quartz-vmr7-late-clipping-window.patch"
      "w12/ge_10_vid9_0073-quartz-vmr7-rgb24-via-rgb32.patch"
      "w12/ge_11_vid9_0074-quartz-filtergraph-getavailable.patch"
      "w12/ge_12_vid9_0075-ddraw-one-visible-overlay.patch"
      "w12/ge_13_vid9_0090-quartz-ec-window-destroyed.patch"
      # GE-Proton11-14 wine-hotfixes tier (v19 b457dbd2571): Helldivers 2 thread/stack frees, EVE LFH, SRW wake, xinput loader lock (FlatOut 2), Le Mans Ultimate d3dx/bcrypt/dinput, ETQW, Assetto Corsa CSP, BF4 PunkBuster, profile strings, accelerators, wmvcore stub.
      "w12/ge_02_ge14hf_win32u_share_resource_cursors_at_creation.patch"
      "w12/ge_03_ge14hf_ntdll_ask_kernel_for_thread_id.patch"
      "w12/ge_05_ge14hf_ntdll_srwlock_skip_needless_shared_release_wake.patch"
      "w12/ge_06_ge14hf_ntdll_heap_reuse_partially_used_lfh_groups.patch"
      "w12/ge_09_ge14hf_cmd_choice_timeout_on_console_input.patch"
      "w12/ge_11_ge14hf_rtworkq_no_queues_section_during_system_queue_shutdown.patch"
      "w12/ge_12_ge14hf_ntdll_free_teb_and_stacks_of_killed_threads.patch"
      "w12/ge_13_ge14hf_server_keep_request_status_when_dropping_stale_fd.patch"
      "w12/ge_14_ge14hf_ntdll_dont_queue_a_killed_thread_twice.patch"
      "w12/ge_15_ge14hf_xinput_dont_wait_for_update_thread_under_loader_lock.patch"
      "w12/ge_16_ge14hf_d3dx_cur_ico_loading.patch"
      "w12/ge_17_ge14hf_d3dx_cur_ico_bounds_and_cursor_alpha.patch"
      "w12/ge_18_ge14hf_bcrypt_kdf_secret_append.patch"
      "w12/ge_19_ge14hf_dinput_find_hotplugged_devices.patch"
      "w12/ge_20_ge14hf_win32u_no_wm_inputlangchange_for_unchanged_layout.patch"
      "w12/ge_21_ge14hf_wintrust_cryptsipverifyindirectdata.patch"
      "w12/ge_22_ge14hf_kernel32_writeprivateprofilestringa_over_32k.patch"
      "w12/ge_23_ge14hf_user32_cache_accelerator_tables.patch"
      "w12/ge_24_ge14hf_kernelbase_read_own_loader_list_through_real_handle.patch"
      "w12/ge_26_ge14hf_kernel32_profile_empty_section_name.patch"
      "w12/ge_27_ge14hf_wmvcore_reader_secure_channel_stub.patch"
      # GE-Proton11-14 video tier (v19 c2b0e2845c6, without 0133 = v19 52e0d8cc0af).
      "w12/ge_14_vid14_0076-ddraw-godfather-overlay-window.patch"
      "w12/ge_15_vid14_0093-mf-sar-no-request-when-stopped.patch"
      "w12/ge_16_vid14_0099-quartz-stopwhenready-keep-run.patch"
      "w12/ge_17_vid14_0105-mfreadwrite-wmv-decoder-rgb.patch"
      "w12/ge_18_vid14_0112-quartz-vmr9-multithreaded-device.patch"
      "w12/ge_19_vid14_0116-qasf-dmowrapper-decommit-first.patch"
      "w12/ge_20_vid14_0124-msrle32-no-depth-change-bi-rgb.patch"
      "w12/ge_21_vid14_0125-quartz-videorenderer-unconnected-no-window.patch"
      "w12/ge_22_vid14_0127-wmp-wpf-mediaelement.patch"
      "w12/ge_23_vid14_0128-evr-clock-state-sink.patch"
      # GE-Proton11-14 ACE anti-cheat ntoskrnl fixes + wineboot starts SamSs (v19 584485c1b8b; lsass SamSs stub already upstream).
      "w12/ge_12_ace14_ntoskrnl_mmcopymemory_stub.patch"
      "w12/ge_13_ace14_ntoskrnl_service_key_name.patch"
      "w12/ge_14_ace14_ntoskrnl_keep_mdl_section_views.patch"
      "w12/ge_15_ace14_ntoskrnl_psgetcontextthread_thunk.patch"
      "w12/ge_16_ace14_wineboot_start_samss.patch"
    )

    # Vanilla wine-10.6 base: the proton_10.0 bionic patch set was authored against Valve's
    # proton_10.0 tree, so on pure upstream 10.6 some hunks land only with line offset/fuzz and a
    # number are already upstream (arm64ec was largely mainlined by 10.6). Apply tolerantly and
    # never fail the build on a single patch: git apply (exact) -> patch --fuzz=2 (offset/fuzz; fuzz=3 mis-placed inserts)
    # -> log SKIPPED. Load-bearing patches are verified separately in the build log.
    applied=0; fuzzed=0; skipped=0
    for patch in "${PATCHES[@]}"; do
      pf="./android/patches/$patch"
      if [ ! -f "$pf" ]; then echo "MISSING  $patch"; skipped=$((skipped+1)); continue; fi
      if git apply "$pf" 2>/dev/null; then
        # git apply is atomic (all-or-nothing) -> a clean exact apply, no partial state.
        echo "APPLIED  $patch"; applied=$((applied+1))
      elif patch -p1 --fuzz=2 --forward --dry-run <"$pf" >/dev/null 2>&1; then
        # Dry-run gate FIRST: only real-apply when every hunk succeeds, so a partially-applying
        # patch (some hunks land, some reject) never leaks a half-patched file into the build.
        patch -p1 --fuzz=2 --forward --no-backup-if-mismatch -r /dev/null <"$pf" >/dev/null 2>&1
        echo "FUZZED   $patch"; fuzzed=$((fuzzed+1))
      else
        echo "FAILED   $patch (does not apply to wine 12.0-rc1)"; exit 1
      fi
    done
    echo "----------------------------------------"
    echo "Patch summary: applied=$applied fuzzed=$fuzzed skipped=$skipped"

    # GE-Proton game-fixes tier from v19, after the bionic patches (apply-ge-patches.sh
    # hard-fails on any reject and checks one source marker per patch).
    if [ -d ./android/ge-patches/game-fixes ]; then
      echo "Applying GE-Proton patches..."
      ./build-scripts/apply-ge-patches.sh || exit $?
    fi

    # SYNC PORT: the fsync patches add a new wineserver protocol request
    # (fsync_free_shm_idx) + enum fsync_type to server/protocol.def. The build does
    # NOT auto-regenerate the protocol, so regenerate it explicitly from the patched
    # protocol.def. make_requests is a standalone perl script that rewrites
    # include/wine/server_protocol.h + server/request_handlers.h + server/trace.c
    # (appends the new request, bumps SERVER_PROTOCOL_VERSION). Idempotent; only runs
    # when the fsync request is actually present so a non-sync build is unaffected.
    if grep -q "fsync_free_shm_idx" server/protocol.def 2>/dev/null; then
      echo "Regenerating wineserver protocol (make_requests) after protocol.def fsync patch..."
      perl ./tools/make_requests || { echo "make_requests FAILED"; exit 1; }
    fi
  fi

  if [ "$arg" == "--build" ]
  then
    echo "Building..."
    rm -rf $OUTPUT_DIR/bin
    rm -rf $OUTPUT_DIR/lib
    rm -rf $OUTPUT_DIR/share
    rm -rf $install_dir
    make -j$(nproc) || { echo "BUILD FAILED (make=$?)"; exit 1; }
  fi

  if [ "$arg" == "--install" ]
  then
    echo "Installing..."
    mkdir -p $OUTPUT_DIR/bin
    mkdir -p $OUTPUT_DIR/lib
    mkdir -p $OUTPUT_DIR/share
    mkdir -p $install_dir
    make install -j$(nproc) || { echo "INSTALL FAILED (make install=$?)"; exit 1; }
    cp -r $install_dir/bin/wine* $OUTPUT_DIR/bin
    cp -r $install_dir/bin/reg* $OUTPUT_DIR/bin
    cp -r $install_dir/bin/msi* $OUTPUT_DIR/bin
    cp -r $install_dir/bin/notepad $OUTPUT_DIR/bin
    cp -r $install_dir/lib/wine  $OUTPUT_DIR/lib
    cp -r $install_dir/share/wine  $OUTPUT_DIR/share

    # Bundle winewayland.so's runtime deps into the wcp lib/ so the driver can load even where
    # the imagefs doesn't (yet) ship them. Vendored bionic aarch64 libs from android/wayland-deps.
    _WLD="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)/android/wayland-deps/usr/lib"
    if [ -d "$_WLD" ]; then
      cp -n "$_WLD"/libwayland-client.so "$_WLD"/libwayland-egl.so \
            "$_WLD"/libxkbcommon.so "$_WLD"/libxkbregistry.so "$OUTPUT_DIR/lib/" 2>/dev/null || true
      # Our Wayland Turnip links libdrm (its Wayland WSI needs the DRM image path); the imagefs has
      # one, but ship the copy it was built against so the ICD never depends on that.
      [ -f "$_WLD"/libdrm.so ] && cp -n "$_WLD"/libdrm.so "$OUTPUT_DIR/lib/" 2>/dev/null || true
      echo "Bundled wayland/xkb runtime libs into wcp lib/"
      # Wayland-capable Turnips (our Banners-Turnip `wayland` build, see android/wayland-deps/TURNIP.md):
      # the plain driver plus the Adreno 7xx (710/720/722), the two WN-Turnip 8xx tunings (Balanced,
      # Performance), the gen8 8xx build, StevenMXZ's Gen8 V36, whitebelyash's Mainline v31 and pure
      # upstream main, each with its ICD manifest. winewayland picks one on the Bannerlator compositor
      # (BANNER_WAYLAND_VK_VARIANT / BANNER_WAYLAND_VK_ICD); lib/libvulkan_freedreno_wayland.so is
      # what the app checks for. All eight ship or the build fails: a wcp missing a variant would
      # silently render 710/720 or 8xx devices on the plain driver, which cannot create a device there.
      if [ -f "$_WLD"/libvulkan_freedreno_wayland.so ]; then
        mkdir -p "$OUTPUT_DIR/share/vulkan/icd.d"
        for v in "" _a7xx _a8xx _a8xx_perf _a8xx_gen8 _a8xx_smxz _a8xx_white _a8xx_upstream; do
          [ -f "$_WLD/libvulkan_freedreno_wayland$v.so" ] && [ -f "$_WLD/../share/vulkan/icd.d/banner_wayland_turnip$v.json" ] \
            || { echo "ERROR: Wayland Turnip variant '$v' (libvulkan_freedreno_wayland$v.so + banner_wayland_turnip$v.json) missing from android/wayland-deps" >&2; exit 1; }
          cp "$_WLD/libvulkan_freedreno_wayland$v.so" "$OUTPUT_DIR/lib/"
          cp "$_WLD/../share/vulkan/icd.d/banner_wayland_turnip$v.json" "$OUTPUT_DIR/share/vulkan/icd.d/"
        done
        echo "Bundled the Wayland Turnip ICDs (plain, a7xx, a8xx, a8xx_perf, a8xx_gen8, a8xx_smxz, a8xx_white, a8xx_upstream) into wcp"
      fi
      # xkeyboard-config data for the bundled libxkbregistry/libxkbcommon (XKB-SOURCE.md next to it):
      # winewayland sets XKB_CONFIG_ROOT to it so layouts get their real names.
      if [ -f "$_WLD"/../share/X11/xkb/rules/evdev.xml ]; then
        mkdir -p "$OUTPUT_DIR/share/X11"
        cp -r "$_WLD"/../share/X11/xkb "$OUTPUT_DIR/share/X11/"
        echo "Bundled xkeyboard-config into wcp share/X11/xkb ($(du -sh "$OUTPUT_DIR/share/X11/xkb" | cut -f1))"
      fi
      # Mesa's EGL (Wayland platform) + Zink for OpenGL, from the same build as that Turnip,
      # with the libwayland-server its EGL links.
      if [ -f "$_WLD"/libEGL.so.1 ]; then
        cp "$_WLD"/libEGL.so.1 "$_WLD"/libGLESv2.so.2 "$_WLD"/libgallium-*.so \
           "$OUTPUT_DIR/lib/"
        echo "Bundled Mesa EGL + Zink into wcp"
      fi
    fi

    # Strip the packaged binaries to shrink the tree. llvm-strip ($STRIP) is arm64ec/COFF-aware AND
    # handles ELF, so it strips both the PE DLLs/EXEs and the unix .so loaders. --strip-all keeps the
    # PE export directory + ELF .dynsym (so DLLs still resolve and .so still loads); falls back to
    # --strip-debug. Non-fatal per file so an unexpected format can never fail the build.
    echo "Stripping binaries with llvm-strip to shrink the tree..."
    before_mb=$(du -sm "$OUTPUT_DIR" 2>/dev/null | cut -f1)
    find "$OUTPUT_DIR/lib" "$OUTPUT_DIR/bin" -type f \
      \( -name '*.dll' -o -name '*.exe' -o -name '*.drv' -o -name '*.so' -o -name 'wine' -o -name 'wine-preloader' \) \
      -print0 2>/dev/null | while IFS= read -r -d '' f; do
        "$STRIP" --strip-all "$f" 2>/dev/null || "$STRIP" --strip-debug "$f" 2>/dev/null || true
      done
    after_mb=$(du -sm "$OUTPUT_DIR" 2>/dev/null | cut -f1)
    echo "OUTPUT tree: ${before_mb}MB -> ${after_mb}MB after strip."

    # CRITICAL: the new-layout wine loader lives at lib/wine/aarch64-unix/{wine,wine-preloader};
    # bin/wine must be a symlink to it (all the bin/* tool stubs point at bin/wine). The proton_10.0
    # --install did NOT create these, so bin/wine was ABSENT -> every bin/* symlink dangled and the
    # app's `exec .../bin/wine` failed with ENOENT (looked like a boot crash but wine never ran).
    # Mirror the proton_11.0 --install and create them explicitly (idempotent).
    ln -sf ../lib/wine/aarch64-unix/wine           "$install_dir/bin/wine"
    ln -sf ../lib/wine/aarch64-unix/wine           "$OUTPUT_DIR/bin/wine"
    ln -sf ../lib/wine/aarch64-unix/wine-preloader "$install_dir/bin/wine-preloader"
    ln -sf ../lib/wine/aarch64-unix/wine-preloader "$OUTPUT_DIR/bin/wine-preloader"
    echo "Created bin/wine + bin/wine-preloader loader symlinks:"
    ls -la "$OUTPUT_DIR/bin/wine" "$OUTPUT_DIR/bin/wine-preloader"
  fi
done
