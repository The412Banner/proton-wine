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
      --without-wayland \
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
