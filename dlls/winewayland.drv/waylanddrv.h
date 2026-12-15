/*
 * Wayland driver
 *
 * Copyright 2020 Alexandros Frantzis for Collabora Ltd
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

#ifndef __WINE_WAYLANDDRV_H
#define __WINE_WAYLANDDRV_H

#ifndef __WINE_CONFIG_H
# error You must include config.h to use this header
#endif

#include <pthread.h>
#include <wayland-client-core.h>
#include "wayland-client-protocol.h"
#include "wlr-layer-shell-unstable-v1-client-protocol.h"
#include <xkbcommon/xkbcommon.h>
#include <xkbcommon/xkbregistry.h>
#ifdef HAVE_XKBCOMMON_XKBCOMMON_COMPOSE_H
#include <xkbcommon/xkbcommon-compose.h>
#else
struct xkb_compose_table;
#endif
#include "cursor-shape-v1-client-protocol.h"
#include "pointer-constraints-unstable-v1-client-protocol.h"
#include "relative-pointer-unstable-v1-client-protocol.h"
#include "text-input-unstable-v3-client-protocol.h"
#include "viewporter-client-protocol.h"
#include "linux-dmabuf-unstable-v1-client-protocol.h"
#include "xdg-output-unstable-v1-client-protocol.h"
#include "xdg-shell-client-protocol.h"
#include "ext-data-control-v1-client-protocol.h"
#include "xdg-toplevel-icon-v1-client-protocol.h"
#include "pointer-warp-v1-client-protocol.h"
#include "alpha-modifier-v1-client-protocol.h"
#include "fractional-scale-v1-client-protocol.h"
#include "xdg-toplevel-tag-v1-client-protocol.h"
#include "content-type-v1-client-protocol.h"
#include "xdg-decoration-unstable-v1-client-protocol.h"
#include "color-management-v1-client-protocol.h"
#include "xdg-activation-v1-client-protocol.h"
#include "keyboard-shortcuts-inhibit-unstable-v1-client-protocol.h"

#include "windef.h"
#include "winbase.h"
#include "ntgdi.h"
#include "wine/gdi_driver.h"
#include "wine/list.h"
#include "wine/rbtree.h"

#include "unixlib.h"

/* We only use 4 byte formats. */
#define WINEWAYLAND_BYTES_PER_PIXEL 4

/**********************************************************************
 *          Globals
 */

extern char *process_activate_token;
extern char *process_name;
extern char *process_app_id;
extern struct wayland process_wayland;

/**********************************************************************
 *          Definitions for wayland types
 */

enum wayland_window_message
{
    WM_WAYLAND_INIT_DISPLAY_DEVICES = WM_WINE_FIRST_DRIVER_MSG,
    WM_WAYLAND_CONFIGURE,
    WM_WAYLAND_SET_FOREGROUND,
    WM_WAYLAND_DMABUF_FRAME,
    WM_WAYLAND_EXPOSE,
    WM_WAYLAND_RECALC_CLIENT_RECT,
    WM_WAYLAND_RESTACK_CLIENTS,
    WM_WAYLAND_MINIMIZE,
};

enum wayland_surface_config_state
{
    WAYLAND_SURFACE_CONFIG_STATE_MAXIMIZED = (1 << 0),
    WAYLAND_SURFACE_CONFIG_STATE_RESIZING = (1 << 1),
    WAYLAND_SURFACE_CONFIG_STATE_TILED = (1 << 2),
    WAYLAND_SURFACE_CONFIG_STATE_FULLSCREEN = (1 << 3),
    WAYLAND_SURFACE_CONFIG_STATE_SUSPENDED = (1 << 4)
};

enum wayland_surface_role
{
    WAYLAND_SURFACE_ROLE_NONE,
    WAYLAND_SURFACE_ROLE_TOPLEVEL,
    WAYLAND_SURFACE_ROLE_SUBSURFACE,
    WAYLAND_SURFACE_ROLE_POPUP,
    WAYLAND_SURFACE_ROLE_LAYER,
};

enum wayland_surface_wm_caps
{
    WAYLAND_SURFACE_WM_CAPS_CHANGED = (1 << 0),
    WAYLAND_SURFACE_WM_CAPS_SHOW_WINDOW = (1 << 1),
    WAYLAND_SURFACE_WM_CAPS_MAXIMIZE = (1 << 2),
    WAYLAND_SURFACE_WM_CAPS_FULLSCREEN = (1 << 3),
    WAYLAND_SURFACE_WM_CAPS_MINIMIZE = (1 << 4)
};

enum wayland_surface_ensure_type
{
    WAYLAND_SURFACE_NOT_ENSURED = 0,
    WAYLAND_SURFACE_ENSURED_FLUSH,
    WAYLAND_SURFACE_ENSURED_DUMMY_BUFFER,
};

struct wayland_keyboard
{
    struct wl_keyboard *wl_keyboard;
    struct xkb_context *xkb_context;
    struct xkb_state *xkb_state;
    HWND focused_hwnd;
    pthread_mutex_t mutex;
    /* scancode -> keystate mapping. The keyboard state is the same across every instance of a seat.
     * We bind to the first seat each time, and this first bind seat should be the same every time. */
    unsigned char keystate[0x300];
};

struct wayland_cursor_frame
{
    struct wayland_shm_buffer *shm_buffer;
    int hotspot_x, hotspot_y;
    UINT delay_ms;
};

struct wayland_cursor
{
    struct wayland_shm_buffer *shm_buffer;
    struct wl_surface *wl_surface;
    struct wp_viewport *wp_viewport;
    int hotspot_x, hotspot_y;
    double scale;
    /* Frames of an animated cursor, NULL for a static one. */
    struct wayland_cursor_frame *frames;
    UINT num_frames, current_frame;
};

enum wayland_pointer_frame_flags
{
    WAYLAND_POINTER_FRAME_RELATIVE = (1 << 0),
    WAYLAND_POINTER_FRAME_ABSOLUTE = (1 << 1),
    WAYLAND_POINTER_FRAME_DISCRETE_WHEEL = (1 << 2),
    WAYLAND_POINTER_FRAME_DISCRETE_WHEEL_HORZ = (1 << 3),
    WAYLAND_POINTER_FRAME_AXIS = (1 << 4),
    WAYLAND_POINTER_FRAME_AXIS_HORZ = (1 << 5),
    WAYLAND_POINTER_FRAME_AXIS_STOP = (1 << 6),
    WAYLAND_POINTER_FRAME_AXIS_HORZ_STOP = (1 << 7)
};

struct wayland_pointer_frame
{
    LONG x, y;
    double dx, dy;
    double dx_raw, dy_raw;
    double axis, horz_axis;
    LONG scroll, horz_scroll;

    enum wayland_pointer_frame_flags flags;
};

struct wayland_pointer
{
    struct wl_pointer *wl_pointer;
    struct zwp_confined_pointer_v1 *zwp_confined_pointer_v1;
    struct zwp_locked_pointer_v1 *zwp_locked_pointer_v1;
    struct zwp_relative_pointer_v1 *zwp_relative_pointer_v1;
    struct wp_cursor_shape_device_v1 *wp_cursor_shape_device_v1;
    HWND focused_hwnd;
    HWND constraint_hwnd;
    BOOL pending_warp;
    POINT warp;
    uint32_t enter_serial;
    uint32_t button_serial;
    uint32_t popup_serial;
    HWND popup_serial_hwnd;
    UINT64 popup_serial_time;
    struct wayland_cursor cursor;
    struct wayland_pointer_frame frame;
    pthread_mutex_t mutex;
};

struct wayland_touch_point
{
    struct wl_list link;
    LPARAM xy;
    HWND focused_hwnd;
    int32_t id;
};

struct wayland_touch
{
    struct wl_touch *wl_touch;
    struct wl_list touch_points;
};

struct wayland_text_input
{
    struct zwp_text_input_v3 *zwp_text_input_v3;
    struct
    {
        WCHAR *string;
        DWORD cursor_pos;
    } preedit, current_preedit;
    WCHAR *commit_string;
    HWND focused_hwnd;
    pthread_mutex_t mutex;
    BOOL enabled;
};

struct wayland_seat
{
    struct wl_seat *wl_seat;
    uint32_t global_id;
    pthread_mutex_t mutex;
};

struct wayland_data_device
{
    union
    {
        struct
        {
            struct ext_data_control_device_v1 *ext_data_control_device_v1;
            struct ext_data_control_source_v1 *ext_data_control_source_v1;
            struct ext_data_control_offer_v1 *clipboard_ext_data_control_offer_v1;
        };
        struct
        {
            struct wl_data_device *wl_data_device;
            struct wl_data_source *wl_data_source;
            struct wl_data_offer *clipboard_wl_data_offer;
        };
    };
    pthread_mutex_t mutex;
};

struct wayland_dmabuf_format
{
    struct wl_list link;
    uint32_t format;
    uint32_t tranche_index;
    uint32_t tranche_flags;
    uint64_t modifier;
};

#define DRM_FORMAT_MOD_INVALID 0x00ffffffffffffffull

struct wayland_dmabuf_feedback_format
{
    uint32_t format;
    uint32_t padding;
    uint64_t modifier;
};

struct wayland_dmabuf_feedback
{
    struct zwp_linux_dmabuf_feedback_v1 *zwp_linux_dmabuf_feedback_v1;
    struct wayland_dmabuf_feedback_format *format_table;
    size_t format_table_count;
    struct wl_list pending_formats;
    uint32_t tranche_index;
    uint32_t tranche_flags;
    unsigned int main_pci_address;
    unsigned int main_device_major;
    unsigned int main_device_minor;
    BOOL valid;
};

struct wayland
{
    BOOL initialized;
    struct wl_display *wl_display;
    struct wl_event_queue *wl_event_queue;
    struct wl_registry *wl_registry;
    struct zxdg_output_manager_v1 *zxdg_output_manager_v1;
    struct wl_compositor *wl_compositor;
    struct xdg_wm_base *xdg_wm_base;
    struct wl_shm *wl_shm;
    struct wp_viewporter *wp_viewporter;
    struct wl_subcompositor *wl_subcompositor;
    struct wl_fixes *wl_fixes;
    struct zwp_linux_dmabuf_v1 *zwp_linux_dmabuf_v1;
    struct wayland_dmabuf_feedback dmabuf_default_feedback;
    struct wl_list dmabuf_formats;
    unsigned int dmabuf_main_pci_address;
    unsigned int dmabuf_main_device_major;
    unsigned int dmabuf_main_device_minor;
    pthread_mutex_t dmabuf_mutex;
    struct wp_fractional_scale_manager_v1 *wp_fractional_scale_manager_v1;
    struct zwp_pointer_constraints_v1 *zwp_pointer_constraints_v1;
    struct zwp_relative_pointer_manager_v1 *zwp_relative_pointer_manager_v1;
    struct zwp_text_input_manager_v3 *zwp_text_input_manager_v3;
    struct zwlr_layer_shell_v1 *zwlr_layer_shell_v1;
    struct ext_data_control_manager_v1 *ext_data_control_manager_v1;
    struct wl_data_device_manager *wl_data_device_manager;
    struct xdg_toplevel_icon_manager_v1 *xdg_toplevel_icon_manager_v1;
    struct wp_cursor_shape_manager_v1 *wp_cursor_shape_manager_v1;
    struct wp_pointer_warp_v1 *wp_pointer_warp_v1;
    struct wp_alpha_modifier_v1 *wp_alpha_modifier_v1;
    struct xdg_toplevel_tag_manager_v1 *xdg_toplevel_tag_manager_v1;
    struct wp_content_type_manager_v1 *wp_content_type_manager_v1;
    struct zxdg_decoration_manager_v1 *zxdg_decoration_manager_v1;
    struct wp_color_manager_v1 *wp_color_manager_v1;
    struct xdg_activation_v1 *xdg_activation_v1;
    struct zwp_keyboard_shortcuts_inhibit_manager_v1* zwp_keyboard_shortcuts_inhibit_manager_v1;
    uint32_t wp_fifo_manager_v1_id; /* not bound here, see wayland_client_surface_has_newer_sibling() */
    struct wayland_seat seat;
    struct wayland_keyboard keyboard;
    struct wayland_pointer pointer;
    struct wayland_touch touch;
    struct wayland_text_input text_input;
    struct wayland_data_device data_device;
    struct wl_array output_array;
    /* Protects the output_array, and the wayland_output.current states. */
    pthread_mutex_t output_mutex;
    LONG input_serial;
    BOOL supports_win_scrgb;
    BOOL supports_win_pq;
};

struct wayland_output_mode
{
    struct rb_entry entry;
    int32_t width;
    int32_t height;
    int32_t refresh;
};

#define WAYLAND_OUTPUT_MODES        0x01
#define WAYLAND_OUTPUT_NAME         0x02
#define WAYLAND_OUTPUT_LOGICAL_XY   0x04
#define WAYLAND_OUTPUT_LOGICAL_WH   0x08
#define WAYLAND_OUTPUT_GEOMETRY     0x10
#define WAYLAND_OUTPUT_PRIMARIES    0x20
#define WAYLAND_OUTPUT_FALL         0x40
#define WAYLAND_OUTPUT_CLL          0x80
#define WAYLAND_OUTPUT_LUMINANCES   0x100

struct wayland_primaries
{
    int32_t r_x;
    int32_t r_y;
    int32_t g_x;
    int32_t g_y;
    int32_t b_x;
    int32_t b_y;
    int32_t w_x;
    int32_t w_y;
};

struct wayland_output_state
{
    int modes_count;
    struct rb_tree modes;
    struct wayland_output_mode *current_mode;
    struct wayland_primaries primaries;
    char *name;
    char *make;
    char *model;
    int logical_x, logical_y;
    int logical_w, logical_h;
    int physical_x, physical_y;
    int physical_w, physical_h;
    int transform;
    uint32_t max_fall;
    uint32_t max_cll;
    uint32_t max_lum;
    uint32_t ref_lum;
    BOOL supports_hdr;
    unsigned int flags;
};

struct wayland_output
{
    struct wl_list link;
    struct wl_output *wl_output;
    struct zxdg_output_v1 *zxdg_output_v1;
    struct wp_image_description_v1 *wp_image_description_v1;
    struct wp_color_management_output_v1 *wp_color_management_output_v1;
    uint32_t global_id;
    LONG ref;
    struct wayland_output_state pending, current;
};

struct wayland_surface_config
{
    RECT rect;
    int32_t bounds_width, bounds_height;
    enum wayland_surface_config_state state;
    enum zxdg_toplevel_decoration_v1_mode decor;
    enum wayland_surface_wm_caps caps;
    uint32_t serial;
    BOOL processed;
    BOOL bounds_set;
};

struct wayland_toplevel_size_limits
{
    int min_width, min_height;
    int max_width, max_height;
    BOOL valid;
};

enum wayland_child_visibility
{
    WAYLAND_CHILD_VISIBILITY_AS_IS,
    WAYLAND_CHILD_VISIBILITY_CROPPED,
    WAYLAND_CHILD_VISIBILITY_UNMASKABLE,
};

struct wayland_visual_constraint
{
    BOOL valid;
    enum wayland_child_visibility visibility;
    RECT dst;
    RECT rect;
    unsigned int rect_count;
};

struct wayland_window_config
{
    RECT rect;
    RECT window_rect;
    RECT client_rect;
    DWORD exstyle;
    enum wayland_surface_config_state state;
    /* The scale (i.e., normalized dpi) the window is rendering at. */
    double scale;
    BOOL visible;
    BOOL managed;
    BOOL resizeable;
    BOOL minimized;
};

struct wayland_client_surface
{
    struct client_surface client;
    struct list hwnd_entry;
    HWND toplevel;
    HANDLE throttle;
    LONG attachment_generation;
    RECT viewport_rect;
    struct wl_callback *wl_callback;
    BOOL hwnd_dmabuf_producer;
    RECT rect;
    struct wl_surface *wl_surface;
    const struct wl_surface *toplevel_wl_surface;
    /* serial of the toplevel wayland_surface: libwayland reuses proxy addresses */
    unsigned int toplevel_serial;
    struct wl_subsurface *wl_subsurface;
    BOOL stack_above_parent;
    /* when the surface was last placed below its parent, see
     * wayland_client_surface_raise_owner() */
    LONG below_stamp;
    /* when the surface got its sub-surface, see
     * wayland_client_surface_has_newer_sibling() */
    LONG subsurface_stamp;
    BOOL renew_subsurface;
    /* win32u can discard the frames that host WSI swapchains present to the
     * surface, known from the first of them */
    BOOL discardable;
    /* lost the window to a presenter that presents at the same time, see
     * wayland_client_surface_prepare_present() */
    BOOL retired;
    /* a frame is on its way to the surface through host WSI: from
     * wayland_client_surface_prepare_present() until the present is reported,
     * or is over without that, see wayland_client_surface_finish_present().
     * The surface keeps its place in the stack for that long. */
    BOOL host_present;
    struct wp_color_management_surface_v1 *wp_color_management_surface_v1;
    struct wp_viewport *wp_viewport;
    struct wp_content_type_v1 *wp_content_type_v1;
    struct zwp_linux_dmabuf_feedback_v1 *dmabuf_feedback;
    /* if true then the client surface has an alpha channel controlling transparency */
    BOOL has_alpha;
    BOOL has_presented;
    /* tick count of the last frame presented as presentation owner, or of
     * when the surface became the owner */
    LONG last_present_time;
    /* order of the latest frame presented to the surface through host WSI
     * among all client surfaces, 0 before the first */
    LONG present_serial;
    /* frames discarded as a locally retired presenter since the owner's last
     * frame, and the tick count of the last one */
    UINT retired_frames;
    DWORD retired_present_time;
    struct wayland_visual_constraint visual_constraint;
};

struct wayland_shm_buffer
{
    struct wl_list link;
    struct wl_buffer *wl_buffer;
    int width, height;
    uint32_t format;
    void *map_data;
    size_t map_size;
    BOOL busy;
    LONG ref;
    HRGN damage_region;
};

struct surface_output_entry
{
    struct wl_list entry;
    struct wayland_output *output;
};

struct wayland_hwnd_dmabuf_surface;
struct wayland_win_data;

struct wayland_surface
{
    HWND hwnd;
    unsigned int serial;

    struct wl_surface *wl_surface;
    struct wp_viewport *wp_viewport;
    struct wp_viewport *configured_wp_viewport;
    int viewport_dest_width, viewport_dest_height;
    struct wp_fractional_scale_v1 *wp_fractional_scale_v1;
    struct zwp_keyboard_shortcuts_inhibitor_v1* zwp_keyboard_shortcuts_inhibitor_v1;
    struct wayland_shm_buffer *small_icon_buffer;
    struct wayland_shm_buffer *big_icon_buffer;

    enum wayland_surface_role role;

    struct xdg_surface *xdg_surface;
    HWND owner_hwnd;

    union
    {
        struct
        {
            struct xdg_toplevel *xdg_toplevel;
            struct xdg_toplevel_icon_v1 *xdg_toplevel_icon;
            struct zxdg_toplevel_decoration_v1 *zxdg_toplevel_decoration_v1;
            BOOL server_decoration; /* the decoration mode we asked for */
            enum zxdg_toplevel_decoration_v1_mode decoration_mode; /* the last one the compositor sent */
            const struct wl_output *requested_output;
            BOOL fullscreen_requested; /* we asked for the fullscreen state, the compositor did not choose it */
            BOOL minimize_posted; /* WM_WAYLAND_MINIMIZE is on its way, see wayland_surface_minimize() */
            DWORD minimize_post_time; /* when it was posted, see wayland_minimize_overdue() */
            /* we asked the compositor to leave the fullscreen state, see
             * wayland_surface_config_is_stale_fullscreen() */
            BOOL leaving_fullscreen;
            struct wl_callback *leaving_fullscreen_sync; /* sent after the request */
            int leaving_fullscreen_round; /* of that sync, 1 or 2 */
            uint32_t leaving_fullscreen_stale_serial; /* the newest configure before the first round */
            struct wayland_surface_config leaving_fullscreen_dropped; /* the newest one not applied */
            uint32_t last_configure_serial; /* the newest configure received */
        };
        struct
        {
            struct xdg_popup *xdg_popup;
            BOOL xdg_popup_grabbed;
        };
        struct
        {
            struct wl_subsurface *wl_subsurface;
            HWND toplevel_hwnd;
            unsigned int parent_serial;
            BOOL stack_below_parent;
        };
        struct
        {
            struct zwlr_layer_surface_v1 *zwlr_layer_surface_v1;
            struct wl_output *layer_output;
            BOOL layer_menu;
        };
    };
    struct wp_alpha_modifier_surface_v1 *wp_alpha_modifier_surface_v1;
    struct wl_list output_list;
    struct wayland_surface_config pending, requested, processing, current;
    struct wayland_toplevel_size_limits toplevel_size_limits;
    BOOL resizing;
    UINT resize_edge; /* WMSZ_* for a resize initiated through WM_SYSCOMMAND */
    /* TODO: We can remove this once FSHack is implemented in opengl and vulkan upstream for all drivers.
     * The opengl implementation is already merged. Then we would only need to ensure contents via expose. */
    enum wayland_surface_ensure_type ensured_contents;
    struct wl_list hwnd_dmabuf_surfaces;
    struct wayland_hwnd_dmabuf_surface *direct_dmabuf_surface;
    /* Bottom of the below-main dmabuf subsurface chain. Client subsurfaces
     * anchor below this so children stay above their parent's client content. */
    struct wl_surface *dmabuf_bottom;
    BOOL carrier_attached;
    BOOL carrier_opaque;
    BOOL carrier_single_pixel;
    int carrier_width, carrier_height;
    HRGN child_region;
    BOOL shaped;
    BOOL occlusion_clipped;
    struct wayland_window_config window, comitted;
    RECT geometry;
    int content_width, content_height;
    /* the toplevel got its first buffer while the window was minimized, see
     * ensure_window_surface_contents(), and the window was not restored since */
    BOOL mapped_minimized;
    UINT32 alpha_multiplier;
};

BOOL wayland_dmabuf_format_supported(uint32_t format, uint64_t modifier);

/**********************************************************************
 *          Wayland initialization
 */

BOOL wayland_process_init(void);

/**********************************************************************
 *          Wayland output
 */

void wayland_output_add_ref(struct wayland_output *output);
BOOL wayland_output_create(uint32_t id, uint32_t version);
void wayland_output_release(struct wayland_output *output);
BOOL wayland_output_remove(uint32_t id);
void wayland_output_use_xdg_extension(struct wayland_output *output);
void wayland_output_use_image_description(struct wayland_output *output);
struct wayland_output *wayland_output_for_rect(const RECT *rect);
void wayland_output_array_arrange_physical_coords(void);

/**********************************************************************
 *          Wayland surface
 */

unsigned long long wayland_time_ms(void);
struct wayland_surface *wayland_surface_create(HWND hwnd);
void wayland_surface_destroy(struct wayland_surface *surface);
void wayland_surface_make_toplevel(struct wayland_surface *surface, BOOL server_decor);
void wayland_surface_resend_decoration_mode(struct wayland_surface *surface);
void wayland_surface_make_subsurface(struct wayland_surface *surface,
                                     struct wayland_surface *parent,
                                     BOOL stack_below_parent);
void wayland_surface_make_popup(struct wayland_surface *surface,
                                struct wayland_surface *owner);
void wayland_surface_make_layer(struct wayland_surface *surface, const RECT *rect, BOOL menu);
void wayland_surface_clear_role(struct wayland_surface *surface);
void wayland_surface_attach_shm(struct wayland_surface *surface,
                                struct wayland_shm_buffer *shm_buffer,
                                HRGN surface_damage_region);
BOOL wayland_surface_reconfigure(struct wayland_surface *surface);
BOOL wayland_surface_config_is_stale_fullscreen(struct wayland_surface *surface,
                                                const struct wayland_surface_config *conf);
void wayland_surface_leave_fullscreen(struct wayland_surface *surface);
void wayland_surface_end_leaving_fullscreen(struct wayland_surface *surface);
BOOL wayland_surface_config_is_compatible(struct wayland_surface_config *conf, RECT rect,
                                          enum wayland_surface_config_state state);
void wayland_surface_update_toplevel_parent(struct wayland_surface *surface);
RECT map_rect_to_surface(struct wayland_surface *surface, RECT rect);
POINT map_point_to_surface(struct wayland_surface *surface, POINT point);
RECT map_rect_from_surface(struct wayland_surface *surface, RECT rect);
POINT map_point_from_surface(struct wayland_surface *surface, POINT point);
BOOL wayland_surface_get_max_track_size(struct wayland_surface *surface, SIZE *size);
BOOL wayland_surface_has_hwnd_dmabuf_content(struct wayland_surface *surface);
BOOL wayland_surface_client_is_unmaskable(struct wayland_surface *surface);
void wayland_surface_sync_window_regions(struct wayland_surface *surface,
                                         struct window_surface *window_surface);
BOOL wayland_surface_attach_transparent_carrier(struct wayland_surface *surface);
void wayland_surface_prepare_direct_dmabuf_shm_commit(struct wayland_surface *surface);
void wayland_surface_finish_direct_dmabuf_shm_commit(struct wayland_surface *surface);
void wayland_surface_reannounce_hwnd_dmabuf_consumers(struct wayland_surface *surface);
void wayland_surface_update_hwnd_dmabufs(struct wayland_surface *surface);
BOOL wayland_surface_restack_client(struct wayland_surface *surface, struct wayland_client_surface *client);
BOOL wayland_surface_can_restack_clients(struct wayland_surface *surface);
void wayland_surface_coords_from_window(struct wayland_surface *surface,
                                        int window_x, int window_y,
                                        int *surface_x, int *surface_y);
void wayland_surface_coords_to_window(struct wayland_surface *surface,
                                      double surface_x, double surface_y,
                                      int *window_x, int *window_y);
struct wayland_client_surface *wayland_client_surface_create(HWND hwnd);
void wayland_client_surface_attach(struct wayland_client_surface *client, HWND toplevel);
void wayland_client_surface_attach_image_description(struct wayland_client_surface *surface,
                                                     struct wp_image_description_v1 *image_desc);
struct wayland_client_surface *impl_from_client_surface(struct client_surface *client);
void wayland_client_surface_set_alpha(struct client_surface *client, BOOL alpha);
void wayland_surface_ensure_contents(struct wayland_surface *surface,
                                     struct wayland_client_surface *client);
void wayland_surface_set_title(struct wayland_surface *surface, LPCWSTR title);
void wayland_surface_assign_icon(struct wayland_surface *surface);
void wayland_surface_set_icon_buffer(struct wayland_surface *surface, UINT type, const ICONINFO *ii);
UINT32 wayland_alpha_multiplier(BYTE alpha, UINT flags);
void wayland_surface_set_opacity(struct wayland_surface *surface, BYTE alpha, UINT flags);
void wayland_surface_flash_window(struct wayland_surface *surface);
void wayland_surface_activate(struct wayland_surface *surface);
void wayland_surface_refresh_token(struct wayland_surface *surface);
void wayland_surface_shortcut_control(struct wayland_surface *surface, BOOL inhibit);
void wayland_surface_sync_alpha(struct wayland_surface *surface);
BOOL wayland_is_popup_menu_class(HWND hwnd);
BOOL wayland_is_menu_popup_candidate(HWND hwnd);
BOOL wayland_is_menu_popup(HWND hwnd);
BOOL wayland_is_layer_menu_hwnd(HWND hwnd);
void wayland_set_layer_menu_hwnd(HWND hwnd);
void wayland_clear_layer_menu_hwnd(HWND hwnd);
void wayland_cancel_layer_menu(HWND hwnd);
void wayland_cancel_layer_menu_if_needed(HWND hwnd);
void wayland_win_data_set_popup_suppressed(struct wayland_win_data *data, BOOL suppressed);

static inline BOOL wayland_surface_is_toplevel(struct wayland_surface *surface)
{
    return surface->role == WAYLAND_SURFACE_ROLE_TOPLEVEL && surface->xdg_toplevel;
}

static inline BOOL wayland_surface_supports_minimize(const struct wayland_surface *surface)
{
    enum wayland_surface_wm_caps caps = surface->pending.caps;

    /* Capabilities may arrive before the configure carrying them is applied. */
    if (!caps) caps = surface->requested.caps;
    if (!caps) caps = surface->processing.caps;
    if (!caps) caps = surface->current.caps;

    return !caps || (caps & WAYLAND_SURFACE_WM_CAPS_MINIMIZE);
}

/* Whether the surface has had a buffer since it got its role: the content
 * size is set with every buffer and cleared with the role. */
static inline BOOL wayland_surface_has_buffer(const struct wayland_surface *surface)
{
    return surface->content_width && surface->content_height;
}

static inline BOOL wayland_surface_is_popup(struct wayland_surface *surface)
{
    return surface->role == WAYLAND_SURFACE_ROLE_POPUP && surface->xdg_popup;
}

static inline BOOL wayland_surface_is_layer(struct wayland_surface *surface)
{
    return surface->role == WAYLAND_SURFACE_ROLE_LAYER && surface->zwlr_layer_surface_v1;
}

/**********************************************************************
 *          Wayland SHM buffer
 */

struct wayland_shm_buffer *wayland_shm_buffer_create(int width, int height,
                                                     enum wl_shm_format format);
struct wayland_shm_buffer *wayland_shm_buffer_from_color_bitmaps(HDC hdc, HBITMAP color,
                                                                 HBITMAP mask, BOOL allow_padding);
void wayland_shm_buffer_ref(struct wayland_shm_buffer *shm_buffer);
void wayland_shm_buffer_unref(struct wayland_shm_buffer *shm_buffer);

/**********************************************************************
 *          Wayland Window
 */

/* private window data */
struct wayland_win_data
{
    struct rb_entry entry;
    /* hwnd that this private data belongs to */
    HWND hwnd;
    /* last driver cursor, including NULL, survives Wayland surface recreation */
    HCURSOR hcursor;
    /* last buffer that was set as window contents */
    struct wayland_shm_buffer *window_contents;
    /* whether GDI pixels need to be composited above accelerated content */
    BOOL content_over_producer;
    /* wayland surface (if any) for this window */
    struct wayland_surface *wayland_surface;
    /* wayland client surface (if any) for this window */
    struct wayland_client_surface *client_surface;
    /* all graphics clients targeting this HWND, oldest to newest */
    struct list client_surfaces;
    /* position of this window in the Win32 Z order of client_stack_toplevel,
     * bottom to top, for stacking client surfaces; 0 if unknown */
    HWND client_stack_toplevel;
    UINT client_stack_pos;
    /* for a toplevel: a client surface was attached since the Z order of
     * its windows was last recorded */
    BOOL client_stack_dirty;
    /* host WSI presenters that took the window over by presenting, see
     * wayland_client_surface_prepare_present() */
    DWORD presenter_switch_time;
    UINT presenter_switches;
    /* track a stale client surface to ensure DMABUF modifiers stay valid */
    struct wayland_client_surface *stashed_client;
    /* window rects, relative to parent client area */
    struct window_rects rects;
    BOOL is_fullscreen;
    BOOL managed;
    BOOL layered_attribs_set;
    int ime_ref;
    BOOL ime_enabled;
    int num_ime_children;
    UINT32 alpha_multiplier;

    UINT state_update_cmd;
    UINT state_update_swp_flags;
    RECT state_update_rect;
    HWND state_update_foreground;

    /* Popup dismissed by the compositor at popup_dismissed_rect, with its owner
     * at popup_dismissed_owner_rect, at popup_dismissed_time. If dismissed again
     * there soon after being recreated, it's suppressed: not recreated there. */
    BOOL popup_dismissed;
    BOOL popup_suppressed;
    DWORD popup_dismissed_time;
    HWND popup_dismissed_owner;
    RECT popup_dismissed_rect;
    RECT popup_dismissed_owner_rect;
};

struct wayland_win_data *wayland_win_data_get_nolock(HWND hwnd);
struct wayland_win_data *wayland_win_data_get(HWND hwnd);
void wayland_win_data_release(struct wayland_win_data *data);
void wayland_win_data_for_each_nolock(void (*callback)(struct wayland_win_data *data, void *context),
                                      void *context);
void wayland_win_data_clear_owned_popups(HWND owner);
void wayland_win_data_update_subsurfaces(HWND parent);
int wayland_minimize_overdue(void);
void wayland_dispatcher_wake(void);

struct wayland_client_surface *get_client_surface(HWND hwnd);
void set_client_surface(HWND hwnd, struct wayland_client_surface *client);
void wayland_client_surfaces_attach(struct wayland_win_data *data, HWND toplevel);
BOOL set_window_surface_contents(HWND hwnd, struct wayland_shm_buffer *shm_buffer,
                                 HRGN damage_region, BOOL content_over_producer);
struct wayland_shm_buffer *get_window_surface_contents(HWND hwnd);
void ensure_window_surface_contents(HWND hwnd);
void wayland_window_init(void);
BOOL wayland_is_popup_menu_class(HWND hwnd);
BOOL wayland_is_layer_menu_hwnd(HWND hwnd);
void wayland_set_layer_menu_hwnd(HWND hwnd);
void wayland_clear_layer_menu_hwnd(HWND hwnd);
void wayland_cancel_layer_menu(HWND hwnd);
void wayland_cancel_layer_menu_if_needed(HWND hwnd);

/**********************************************************************
 *          Wayland Keyboard
 */

void wayland_keyboard_init(struct wl_keyboard *wl_keyboard);
void wayland_keyboard_deinit(void);
BOOL wayland_disable_focus_loss(void);
const KBDTABLES *WAYLAND_KbdLayerDescriptor(HKL hkl);
void WAYLAND_ReleaseKbdTables(const KBDTABLES *);

/**********************************************************************
 *          Wayland pointer
 */

void wayland_pointer_init(struct wl_pointer *wl_pointer);
void wayland_pointer_deinit(void);
void wayland_pointer_clear_constraint(void);


/**********************************************************************
 *          Wayland touch
 */
void wayland_touch_init(struct wl_touch *wl_touch);
void wayland_touch_deinit(void);

/**********************************************************************
 *          Wayland text input
 */

void wayland_text_input_init(void);
void wayland_text_input_deinit(void);

/**********************************************************************
 *          Wayland data device
 */

void wayland_data_device_init(void);

/**********************************************************************
 *          Helpers
 */

static inline BOOL intersect_rect(RECT *dst, const RECT *src1, const RECT *src2)
{
    dst->left = max(src1->left, src2->left);
    dst->top = max(src1->top, src2->top);
    dst->right = min(src1->right, src2->right);
    dst->bottom = min(src1->bottom, src2->bottom);
    return !IsRectEmpty(dst);
}

static inline LRESULT send_message(HWND hwnd, UINT msg, WPARAM wparam, LPARAM lparam)
{
    return NtUserMessageCall(hwnd, msg, wparam, lparam, NULL, NtUserSendMessage, FALSE);
}

static inline BOOL is_decoration_enabled(DWORD style, DWORD ex_style)
{
    if (ex_style & WS_EX_TOOLWINDOW) return FALSE;
    if (ex_style & WS_EX_LAYERED) return FALSE;

    if ((style & WS_CAPTION) == WS_CAPTION)
        return TRUE;

    return FALSE;
}

RGNDATA *get_region_data(HRGN region);

/**********************************************************************
 *          USER driver functions
 */

void WAYLAND_ActivateWindow(HWND hwnd, HWND previous);
LRESULT WAYLAND_ClipboardWindowProc(HWND hwnd, UINT msg, WPARAM wparam, LPARAM lparam);
BOOL WAYLAND_ClipCursor(const RECT *clip, BOOL reset);
LRESULT WAYLAND_DesktopWindowProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp);
void WAYLAND_DestroyWindow(HWND hwnd);
void WAYLAND_FlashWindowEx(FLASHWINFO *info);
BOOL WAYLAND_SetIMECompositionRect(HWND hwnd, RECT rect);
void WAYLAND_EnableIMEContext(HWND hwnd, BOOL enabled);
void WAYLAND_SetCursor(HWND hwnd, HCURSOR hcursor);
BOOL WAYLAND_SetCursorPos(INT x, INT y);
void WAYLAND_SetLayeredWindowAttributes(HWND hwnd, COLORREF key, BYTE alpha, DWORD flags);
void WAYLAND_SetWindowIcons(HWND hwnd, HICON icon, const ICONINFO *ii, HICON icon_small, const ICONINFO *ii_small);
void WAYLAND_SetWindowStyle(HWND hwnd, INT offset, STYLESTRUCT *style);
void WAYLAND_SetWindowText(HWND hwnd, LPCWSTR text);
LRESULT WAYLAND_SysCommand(HWND hwnd, WPARAM wparam, LPARAM lparam, const POINT *pos);
void WAYLAND_UpdateLayeredWindow(HWND hwnd, BYTE alpha, UINT flags);
UINT WAYLAND_UpdateDisplayDevices(const struct gdi_device_manager *device_manager, void *param);
void WAYLAND_MapNotifyIconPoint(POINT *point);
LRESULT WAYLAND_WindowMessage(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp);
void WAYLAND_WindowPosChanged(HWND hwnd, HWND insert_after, HWND owner_hint, UINT swp_flags,
                              const struct window_rects *new_rects, struct window_surface *surface);
BOOL WAYLAND_WindowPosChanging(HWND hwnd, UINT swp_flags, BOOL shaped, const struct window_rects *rects);
BOOL WAYLAND_GetWindowStateUpdates(HWND hwnd, UINT *state_cmd, UINT *swp_flags, RECT *rect, HWND *foreground);
BOOL WAYLAND_GetWindowMaxTrackSize(HWND hwnd, SIZE *size);
BOOL WAYLAND_CreateWindowSurface(HWND hwnd, BOOL layered, const RECT *surface_rect, struct window_surface **surface);
BOOL WAYLAND_GetWindowStyleMasks(HWND hwnd,  UINT style, UINT ex_style, UINT *style_mask, UINT *ex_style_mask);
BOOL WAYLAND_HasWindowManager(const char *name);
UINT WAYLAND_VulkanInit(UINT version, void *vulkan_handle, const struct vulkan_driver_funcs **driver_funcs);
UINT WAYLAND_OpenGLInit(UINT version, const struct opengl_funcs *opengl_funcs, const struct opengl_driver_funcs **driver_funcs);

#endif /* __WINE_WAYLANDDRV_H */
