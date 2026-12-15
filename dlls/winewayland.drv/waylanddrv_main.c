/*
 * WAYLANDDRV initialization code
 *
 * Copyright 2020 Alexandre Frantzis for Collabora Ltd
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the Free Software Foundation; either
 * version 2.1 of the License, or (at your option) any later version.
 *
 * This library is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
 * Lesser General Public License for more details.
 *
 * You should have received a copy of the GNU Lesser General Public
 * License along with this library; if not, write to the Free Software
 * Foundation, Inc., 51 Franklin St, Fifth Floor, Boston, MA 02110-1301, USA
 */

#if 0
#pragma makedep unix
#endif

#include "config.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <errno.h>
#include <poll.h>
#include <pthread.h>
#include <stdint.h>
#include <unistd.h>
#include <sys/eventfd.h>

#include "ntstatus.h"
#define WIN32_NO_STATUS

#include "waylanddrv.h"

WINE_DEFAULT_DEBUG_CHANNEL(waylanddrv);

char *process_name = NULL;
char *process_app_id = NULL;
char *process_activate_token = NULL;

static UINT WAYLAND_GetForeignGdiSurfaceCaps(void)
{
    return process_wayland.wl_shm ? WINE_GDI_FOREIGN_SURFACE_SHM : 0;
}

static const struct user_driver_funcs waylanddrv_funcs =
{
    .pActivateWindow = WAYLAND_ActivateWindow,
    .pClipboardWindowProc = WAYLAND_ClipboardWindowProc,
    .pClipCursor = WAYLAND_ClipCursor,
    .pDesktopWindowProc = WAYLAND_DesktopWindowProc,
    .pDestroyWindow = WAYLAND_DestroyWindow,
    .pFlashWindowEx = WAYLAND_FlashWindowEx,
    .pSetIMECompositionRect = WAYLAND_SetIMECompositionRect,
    .pEnableIMEContext = WAYLAND_EnableIMEContext,
    .pKbdLayerDescriptor = WAYLAND_KbdLayerDescriptor,
    .pReleaseKbdTables = WAYLAND_ReleaseKbdTables,
    .pSetCursor = WAYLAND_SetCursor,
    .pSetCursorPos = WAYLAND_SetCursorPos,
    .pSetLayeredWindowAttributes = WAYLAND_SetLayeredWindowAttributes,
    .pSetWindowIcons = WAYLAND_SetWindowIcons,
    .pSetWindowStyle = WAYLAND_SetWindowStyle,
    .pSetWindowText = WAYLAND_SetWindowText,
    .pSysCommand = WAYLAND_SysCommand,
    .pUpdateLayeredWindow = WAYLAND_UpdateLayeredWindow,
    .pUpdateDisplayDevices = WAYLAND_UpdateDisplayDevices,
    .pWindowMessage = WAYLAND_WindowMessage,
    .pWindowPosChanged = WAYLAND_WindowPosChanged,
    .pWindowPosChanging = WAYLAND_WindowPosChanging,
    .pCreateWindowSurface = WAYLAND_CreateWindowSurface,
    .pGetForeignGdiSurfaceCaps = WAYLAND_GetForeignGdiSurfaceCaps,
    .pGetWindowStyleMasks = WAYLAND_GetWindowStyleMasks,
    .pGetWindowStateUpdates = WAYLAND_GetWindowStateUpdates,
    .pGetWindowMaxTrackSize = WAYLAND_GetWindowMaxTrackSize,
    .pHasWindowManager = WAYLAND_HasWindowManager,
    .pVulkanInit = WAYLAND_VulkanInit,
    .pOpenGLInit = WAYLAND_OpenGLInit,
};

static void wayland_init_process_name(void)
{
    WCHAR *p, *appname;
    WCHAR appname_lower[MAX_PATH];
    DWORD appname_len;
    DWORD appnamez_size;
    DWORD utf8_size;
    int i;

    appname = NtCurrentTeb()->Peb->ProcessParameters->ImagePathName.Buffer;
    if ((p = wcsrchr(appname, '/'))) appname = p + 1;
    if ((p = wcsrchr(appname, '\\'))) appname = p + 1;
    appname_len = lstrlenW(appname);

    if (appname_len == 0 || appname_len >= MAX_PATH) return;

    for (i = 0; appname[i]; i++) appname_lower[i] = RtlDowncaseUnicodeChar(appname[i]);
    appname_lower[i] = 0;

    appnamez_size = (appname_len + 1) * sizeof(WCHAR);

    if (!RtlUnicodeToUTF8N(NULL, 0, &utf8_size, appname_lower, appnamez_size) &&
        (process_name = malloc(utf8_size)))
    {
        RtlUnicodeToUTF8N(process_name, utf8_size, &utf8_size, appname_lower, appnamez_size);
    }
}

static void wayland_init_app_id(void)
{
    const char *steam_app_id = getenv("SteamAppId");
    size_t size;

    /* Match the WM_CLASS winex11 sets, so games are identified the same way
     * on Wayland and XWayland. SteamAppId=0 or "default" comes from launchers
     * outside of Steam (umu) and is shared by every game they run. */
    if (steam_app_id && *steam_app_id && strcmp(steam_app_id, "0") &&
        strcmp(steam_app_id, "default"))
    {
        size = sizeof("steam_app_") + strlen(steam_app_id);
        if ((process_app_id = malloc(size)))
        {
            snprintf(process_app_id, size, "steam_app_%s", steam_app_id);
            return;
        }
    }

    process_app_id = process_name;
}

static void wayland_init_activation_token(void)
{
    char *env;

    if ((env = getenv("XDG_ACTIVATION_TOKEN")))
        process_activate_token = strdup(env);
    else if ((env = getenv("DESKTOP_STARTUP_ID")))
        process_activate_token = strdup(env);

    unsetenv("DESKTOP_STARTUP_ID");
    unsetenv("XDG_ACTIVATION_TOKEN");

    TRACE("activation token %s\n", debugstr_a(process_activate_token));
}

static NTSTATUS waylanddrv_unix_read_events(void *arg);

static void WINAPI wayland_event_dispatcher(void *arg)
{
    const THREAD_NAME_INFORMATION info = {RTL_CONSTANT_STRING(L"winewayland_dispatcher")};
    NTSTATUS status;

    NtSetInformationThread(GetCurrentThread(), ThreadNameInformation, &info, sizeof(info));
    status = waylanddrv_unix_read_events(NULL);

    /* The Wayland connection is process-global. No window can recover after
     * its event queue fails, so terminate without returning through PE code. */
    NtTerminateProcess(NtCurrentProcess(), status);
}

static NTSTATUS waylanddrv_unix_init(void *arg)
{
    HANDLE thread;
    NTSTATUS status;

    /* Set the user driver functions now so that they are available during
     * our initialization. We clear them on error. */
    __wine_set_user_driver(&waylanddrv_funcs, WINE_GDI_DRIVER_VERSION);

    wayland_init_process_name();
    wayland_init_app_id();
    wayland_init_activation_token();

    if (!wayland_process_init()) goto err;

    status = PsCreateSystemThread(&thread, SYNCHRONIZE, NULL, NtCurrentProcess(),
                                  NULL, wayland_event_dispatcher, NULL);
    if (status)
    {
        ERR("Failed to create Wayland event dispatcher, status %#lx\n",
            (unsigned long)status);
        goto err;
    }
    NtClose(thread);

    return 0;

err:
    __wine_set_user_driver(NULL, WINE_GDI_DRIVER_VERSION);
    return STATUS_UNSUCCESSFUL;
}

/* Set while the dispatcher thread has called wl_display_prepare_read_queue()
 * and not yet wl_display_read_events(). */
static pthread_key_t dispatcher_read_key;

/* ExitProcess terminates the other threads before DLLs get their detach
 * notification, and a terminated thread exits through pthread_exit(). If the
 * dispatcher is killed while it waits for events, its read intent would stay
 * registered, and every later wl_display_read_events() call would wait for it
 * forever, for example Mesa's roundtrip when a DLL destroys its Vulkan
 * swapchain in its detach notification. Withdraw the intent instead. */
static void dispatcher_cancel_read(void *arg)
{
    wl_display_cancel_read(process_wayland.wl_display);
}

/* Wakes the dispatcher thread up, see wayland_dispatcher_wake(). */
static int dispatcher_wake_fd = -1;

/***********************************************************************
 *           wayland_dispatcher_wake
 *
 * Have the dispatcher thread check when it has to wake up next, see
 * wayland_minimize_overdue().
 */
void wayland_dispatcher_wake(void)
{
    uint64_t value = 1;
    ssize_t ret;

    if (dispatcher_wake_fd == -1) return;
    ret = write(dispatcher_wake_fd, &value, sizeof(value));
    (void)ret;
}

/* Like wl_display_dispatch_queue(), except that the read intent is only held
 * while waiting in poll(), not while flushing, so that the destructor above
 * never runs with the display lock held. */
static int dispatcher_dispatch(struct wl_display *display, struct wl_event_queue *queue)
{
    struct pollfd pfd[2] = {{.fd = wl_display_get_fd(display)}, {.fd = dispatcher_wake_fd, .events = POLLIN}};
    int ret, timeout;

    if (wl_display_dispatch_queue_pending(display, queue) == -1) return -1;
    /* without a read intent: this takes the window data lock */
    timeout = wayland_minimize_overdue();

    for (;;)
    {
        if (wl_display_flush(display) != -1 || errno != EAGAIN) break;
        pfd[0].events = POLLOUT;
        if (poll(pfd, 1, -1) == -1 && errno != EINTR) return -1;
    }

    if (wl_display_prepare_read_queue(display, queue) == -1)
        return wl_display_dispatch_queue_pending(display, queue);

    pthread_setspecific(dispatcher_read_key, display);
    pfd[0].events = POLLIN;
    while ((ret = poll(pfd, dispatcher_wake_fd == -1 ? 1 : 2, timeout)) == -1 && errno == EINTR)
        continue;
    pthread_setspecific(dispatcher_read_key, NULL);

    if (ret == -1)
    {
        wl_display_cancel_read(display);
        return -1;
    }
    if (pfd[1].revents & POLLIN)
    {
        uint64_t value;
        ssize_t size = read(dispatcher_wake_fd, &value, sizeof(value));
        (void)size;
    }
    /* woken up or timed out, without events */
    if (!pfd[0].revents)
    {
        wl_display_cancel_read(display);
        return 0;
    }
    if (wl_display_read_events(display) == -1) return -1;
    return wl_display_dispatch_queue_pending(display, queue);
}

static NTSTATUS waylanddrv_unix_read_events(void *arg)
{
    int error;
    uint32_t id, proto_err;
    const struct wl_interface *interface;

    if (!pthread_key_create(&dispatcher_read_key, dispatcher_cancel_read))
    {
        dispatcher_wake_fd = eventfd(0, EFD_CLOEXEC | EFD_NONBLOCK);
        while (dispatcher_dispatch(process_wayland.wl_display,
                                   process_wayland.wl_event_queue) != -1)
            continue;
    }
    else
    {
        while (wl_display_dispatch_queue(process_wayland.wl_display,
                                         process_wayland.wl_event_queue) != -1)
            continue;
    }
    /* This function only returns on a fatal error, e.g., if our connection
     * to the Wayland server is lost. */

    error = wl_display_get_error(process_wayland.wl_display);

    if (error == EPROTO)
    {
        proto_err = wl_display_get_protocol_error(process_wayland.wl_display,
                                                  &interface, &id);
        ERR("Protocol error on %s#%u with code %u\n",
            (interface && interface->name) ? interface->name : "Unknown", id, proto_err);
    }
    else ERR("%s when dispatching event queue\n", strerror(error));

    return STATUS_UNSUCCESSFUL;
}

static NTSTATUS waylanddrv_unix_init_clipboard(void *arg)
{
    /* If the compositor supports ext_data_control_manager_v1, we don't need
     * per-process clipboard window and handling, we can use the default clipboard
     * window from the desktop process. */
    if (process_wayland.ext_data_control_manager_v1) return STATUS_UNSUCCESSFUL;
    return STATUS_SUCCESS;
}

const unixlib_entry_t __wine_unix_call_funcs[] =
{
    waylanddrv_unix_init,
    waylanddrv_unix_read_events,
    waylanddrv_unix_init_clipboard,
};

C_ASSERT(ARRAYSIZE(__wine_unix_call_funcs) == waylanddrv_unix_func_count);

#ifdef _WIN64

const unixlib_entry_t __wine_unix_call_wow64_funcs[] =
{
    waylanddrv_unix_init,
    waylanddrv_unix_read_events,
    waylanddrv_unix_init_clipboard,
};

C_ASSERT(ARRAYSIZE(__wine_unix_call_wow64_funcs) == waylanddrv_unix_func_count);

#endif /* _WIN64 */
