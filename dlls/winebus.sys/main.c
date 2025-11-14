/*
 * WINE Platform native bus driver
 *
 * Copyright 2016 Aric Stewart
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

#include <stdarg.h>
#include <stdlib.h>
#include <assert.h>

#include "ntstatus.h"
#define WIN32_NO_STATUS
#include "windef.h"
#include "winbase.h"
#include "winnls.h"
#include "winternl.h"
#include "winioctl.h"
#include "hidusage.h"
#include "ddk/wdm.h"
#include "ddk/hidport.h"
#include "ddk/hidtypes.h"
#include "ddk/hidpddi.h"
#include "wine/asm.h"
#include "wine/debug.h"
#include "wine/list.h"
#include "wine/server.h"
#include "wine/unixlib.h"
#include "wine/hid.h"

#include "unixlib.h"

#include "initguid.h"
DEFINE_GUID(GUID_NULL,0,0,0,0,0,0,0,0,0,0,0);

WINE_DEFAULT_DEBUG_CHANNEL(hid);

static DRIVER_OBJECT *driver_obj;

static DEVICE_OBJECT *mouse_obj;
static DEVICE_OBJECT *keyboard_obj;

/* The root-enumerated device stack. */
static DEVICE_OBJECT *bus_pdo;
static DEVICE_OBJECT *bus_fdo;

static struct bus_options options = {.devices = LIST_INIT(options.devices)};
static HANDLE driver_key;

struct hid_report
{
    struct list entry;
    ULONG length;
    BYTE buffer[1];
};

enum device_state
{
    DEVICE_STATE_STOPPED,
    DEVICE_STATE_STARTED,
    DEVICE_STATE_REMOVED,
};

#define HIDRAW_FIXUP_DUALSHOCK_BT 0x1
#define HIDRAW_FIXUP_DUALSENSE_BT 0x2

#define DUALSHOCK4_INPUT_REPORT_SIZE 64
#define DUALSHOCK4_INPUT_REPORT_BT 0x11
#define DUALSHOCK4_INPUT_REPORT_BT_SIZE 78
#define DUALSHOCK4_INPUT_REPORT_BT_AUDIO_LAST 0x19
#define DUALSHOCK4_INPUT_REPORT_BT_STATE_SIZE 67
#define DUALSHOCK4_STATUS_MIC 0x40
#define DUALSHOCK4_OUTPUT_REPORT_USB 0x05
#define DUALSHOCK4_OUTPUT_REPORT_USB_SIZE 32
#define DUALSHOCK4_OUTPUT_REPORT_BT 0x11
#define DUALSHOCK4_OUTPUT_REPORT_BT_SIZE 78
#define DUALSHOCK4_OUTPUT_REPORT_BT_HW_CONTROL_OFFSET 1
#define DUALSHOCK4_OUTPUT_REPORT_BT_HW_CONTROL 0xc0
#define DUALSHOCK4_OUTPUT_REPORT_BT_COMMON_OFFSET 3
#define DUALSHOCK4_OUTPUT_REPORT_USB_COMMON_OFFSET 1
#define DUALSHOCK4_OUTPUT_VALID_FLAG0_OFFSET 1
#define DUALSHOCK4_OUTPUT_VALID_FLAG0_LIGHTBAR 0x02
#define DUALSHOCK4_OUTPUT_MOTOR_RIGHT_OFFSET 4
#define DUALSHOCK4_OUTPUT_MOTOR_LEFT_OFFSET 5
#define DUALSHOCK4_OUTPUT_LIGHTBAR_RED_OFFSET 6
#define DUALSHOCK4_FEATURE_REPORT_CALIBRATION 0x02
#define DUALSHOCK4_FEATURE_REPORT_CALIBRATION_SIZE 37
#define DUALSHOCK4_FEATURE_REPORT_CALIBRATION_BT 0x05
#define DUALSHOCK4_FEATURE_REPORT_CALIBRATION_BT_SIZE 41
#define DUALSHOCK4_FEATURE_REPORT_PAIRING_INFO 0x12
#define DUALSHOCK4_FEATURE_REPORT_PAIRING_INFO_SIZE 16
#define DUALSHOCK4_FEATURE_REPORT_MAC_ADDRESS 0x81
#define DUALSHOCK4_FEATURE_REPORT_MAC_ADDRESS_SIZE 7
#define DUALSHOCK4_FEATURE_REPORT_FIRMWARE_INFO 0xa3
#define DUALSHOCK4_FEATURE_REPORT_FIRMWARE_INFO_SIZE 49
#define DUALSHOCK4_FEATURE_REPORT_USB_INIT 0x14
#define DUALSHOCK4_FEATURE_REPORT_USB_INIT_SIZE 17

#define DUALSENSE_INPUT_REPORT_USB 0x01
#define DUALSENSE_INPUT_REPORT_USB_SIZE 64
#define DUALSENSE_INPUT_REPORT_BT 0x31
#define DUALSENSE_INPUT_REPORT_BT_SIZE 78
#define DUALSENSE_OUTPUT_REPORT_USB 0x02
#define DUALSENSE_OUTPUT_REPORT_USB_SIZE 63
#define DUALSENSE_OUTPUT_REPORT_BT 0x31
#define DUALSENSE_OUTPUT_REPORT_BT_SIZE 78
#define DUALSENSE_OUTPUT_REPORT_BT_TAG 0x10
#define DUALSENSE_OUTPUT_REPORT_COMMON_SIZE 47
#define DUALSENSE_OUTPUT_REPORT_BT_COMMON_OFFSET 3
#define DUALSENSE_OUTPUT_REPORT_USB_COMMON_OFFSET 1
#define DUALSENSE_OUTPUT_VALID_FLAG0_COMPATIBLE_VIBRATION 0x01
#define DUALSENSE_OUTPUT_VALID_FLAG0_HAPTICS_SELECT 0x02
#define DUALSENSE_OUTPUT_VALID_FLAG0_SPEAKER_VOLUME_ENABLE 0x20
#define DUALSENSE_OUTPUT_VALID_FLAG0_AUDIO_CONTROL_ENABLE 0x80
#define DUALSENSE_OUTPUT_VALID_FLAG1_POWER_SAVE_CONTROL_ENABLE 0x02
#define DUALSENSE_OUTPUT_VALID_FLAG1_AUDIO_CONTROL2_ENABLE 0x80
#define DUALSENSE_OUTPUT_VALID_FLAG2_COMPATIBLE_VIBRATION2 0x04
#define DUALSENSE_OUTPUT_VALID_FLAG0_OFFSET 1
#define DUALSENSE_OUTPUT_VALID_FLAG1_OFFSET 2
#define DUALSENSE_OUTPUT_VALID_FLAG2_OFFSET 39
#define DUALSENSE_OUTPUT_MOTOR_RIGHT_OFFSET 3
#define DUALSENSE_OUTPUT_MOTOR_LEFT_OFFSET 4
#define DUALSENSE_OUTPUT_SPEAKER_VOLUME_OFFSET 6
#define DUALSENSE_OUTPUT_AUDIO_CONTROL_OFFSET 8
#define DUALSENSE_OUTPUT_POWER_SAVE_CONTROL_OFFSET 10
#define DUALSENSE_OUTPUT_AUDIO_CONTROL2_OFFSET 38
#define DUALSENSE_OUTPUT_AUDIO_OUTPUT_PATH_MASK 0x30
#define DUALSENSE_OUTPUT_AUDIO_SYSTEM_INTERNAL_SPEAKER 0x30
#define DUALSENSE_OUTPUT_POWER_SAVE_SPEAKER_MUTE 0x20
#define DUALSENSE_OUTPUT_SPEAKER_GAIN_MASK 0x07
/* Matches hid-playstation's +6 dB internal-speaker preamp selection. */
#define DUALSENSE_OUTPUT_SPEAKER_GAIN 0x02
#define DUALSENSE_HID_HAPTICS_RUMBLE_OFFSET 13
#define DUALSENSE_HID_HAPTICS_BUZZ_OFFSET 24
#define DUALSENSE_OUTPUT_COMMON_VALID_FLAG0_OFFSET 0
#define DUALSENSE_OUTPUT_COMMON_VALID_FLAG1_OFFSET 1
#define DUALSENSE_OUTPUT_COMMON_MOTOR_RIGHT_OFFSET 2
#define DUALSENSE_OUTPUT_COMMON_MOTOR_LEFT_OFFSET 3
#define DUALSENSE_OUTPUT_COMMON_VALID_FLAG2_OFFSET 38
#define DUALSENSE_OUTPUT_COMMON_LIGHTBAR_RED_OFFSET 44
#define DUALSENSE_OUTPUT_VALID_FLAG1_LIGHTBAR_CONTROL_ENABLE 0x04
#define DUALSENSE_FEATURE_REPORT_CALIBRATION 0x05
#define DUALSENSE_FEATURE_REPORT_CALIBRATION_SIZE 41
#define DUALSENSE_FEATURE_REPORT_PAIRING_INFO 0x09
#define DUALSENSE_FEATURE_REPORT_PAIRING_INFO_SIZE 20
#define DUALSENSE_FEATURE_REPORT_FIRMWARE_INFO 0x20
#define DUALSENSE_FEATURE_REPORT_FIRMWARE_INFO_SIZE 64
#define SONY_OUTPUT_CRC32_SEED 0xa2

/* Report descriptor from a first-generation USB DualShock 4 (054c:05c4). */
static const BYTE dualshock4_v1_report_descriptor[] =
{
    0x05, 0x01, 0x09, 0x05, 0xa1, 0x01, 0x85, 0x01, 0x09, 0x30, 0x09, 0x31,
    0x09, 0x32, 0x09, 0x35, 0x15, 0x00, 0x26, 0xff, 0x00, 0x75, 0x08, 0x95,
    0x04, 0x81, 0x02, 0x09, 0x39, 0x15, 0x00, 0x25, 0x07, 0x35, 0x00, 0x46,
    0x3b, 0x01, 0x65, 0x14, 0x75, 0x04, 0x95, 0x01, 0x81, 0x42, 0x65, 0x00,
    0x05, 0x09, 0x19, 0x01, 0x29, 0x0e, 0x15, 0x00, 0x25, 0x01, 0x75, 0x01,
    0x95, 0x0e, 0x81, 0x02, 0x06, 0x00, 0xff, 0x09, 0x20, 0x75, 0x06, 0x95,
    0x01, 0x15, 0x00, 0x25, 0x7f, 0x81, 0x02, 0x05, 0x01, 0x09, 0x33, 0x09,
    0x34, 0x15, 0x00, 0x26, 0xff, 0x00, 0x75, 0x08, 0x95, 0x02, 0x81, 0x02,
    0x06, 0x00, 0xff, 0x09, 0x21, 0x95, 0x36, 0x81, 0x02, 0x85, 0x05, 0x09,
    0x22, 0x95, 0x1f, 0x91, 0x02, 0x85, 0x04, 0x09, 0x23, 0x95, 0x24, 0xb1,
    0x02, 0x85, 0x02, 0x09, 0x24, 0x95, 0x24, 0xb1, 0x02, 0x85, 0x08, 0x09,
    0x25, 0x95, 0x03, 0xb1, 0x02, 0x85, 0x10, 0x09, 0x26, 0x95, 0x04, 0xb1,
    0x02, 0x85, 0x11, 0x09, 0x27, 0x95, 0x02, 0xb1, 0x02, 0x85, 0x12, 0x06,
    0x02, 0xff, 0x09, 0x21, 0x95, 0x0f, 0xb1, 0x02, 0x85, 0x13, 0x09, 0x22,
    0x95, 0x16, 0xb1, 0x02, 0x85, 0x14, 0x06, 0x05, 0xff, 0x09, 0x20, 0x95,
    0x10, 0xb1, 0x02, 0x85, 0x15, 0x09, 0x21, 0x95, 0x2c, 0xb1, 0x02, 0x06,
    0x80, 0xff, 0x85, 0x80, 0x09, 0x20, 0x95, 0x06, 0xb1, 0x02, 0x85, 0x81,
    0x09, 0x21, 0x95, 0x06, 0xb1, 0x02, 0x85, 0x82, 0x09, 0x22, 0x95, 0x05,
    0xb1, 0x02, 0x85, 0x83, 0x09, 0x23, 0x95, 0x01, 0xb1, 0x02, 0x85, 0x84,
    0x09, 0x24, 0x95, 0x04, 0xb1, 0x02, 0x85, 0x85, 0x09, 0x25, 0x95, 0x06,
    0xb1, 0x02, 0x85, 0x86, 0x09, 0x26, 0x95, 0x06, 0xb1, 0x02, 0x85, 0x87,
    0x09, 0x27, 0x95, 0x23, 0xb1, 0x02, 0x85, 0x88, 0x09, 0x28, 0x95, 0x22,
    0xb1, 0x02, 0x85, 0x89, 0x09, 0x29, 0x95, 0x02, 0xb1, 0x02, 0x85, 0x90,
    0x09, 0x30, 0x95, 0x05, 0xb1, 0x02, 0x85, 0x91, 0x09, 0x31, 0x95, 0x03,
    0xb1, 0x02, 0x85, 0x92, 0x09, 0x32, 0x95, 0x03, 0xb1, 0x02, 0x85, 0x93,
    0x09, 0x33, 0x95, 0x0c, 0xb1, 0x02, 0x85, 0xa0, 0x09, 0x40, 0x95, 0x06,
    0xb1, 0x02, 0x85, 0xa1, 0x09, 0x41, 0x95, 0x01, 0xb1, 0x02, 0x85, 0xa2,
    0x09, 0x42, 0x95, 0x01, 0xb1, 0x02, 0x85, 0xa3, 0x09, 0x43, 0x95, 0x30,
    0xb1, 0x02, 0x85, 0xa4, 0x09, 0x44, 0x95, 0x0d, 0xb1, 0x02, 0x85, 0xa5,
    0x09, 0x45, 0x95, 0x15, 0xb1, 0x02, 0x85, 0xa6, 0x09, 0x46, 0x95, 0x15,
    0xb1, 0x02, 0x85, 0xf0, 0x09, 0x47, 0x95, 0x3f, 0xb1, 0x02, 0x85, 0xf1,
    0x09, 0x48, 0x95, 0x3f, 0xb1, 0x02, 0x85, 0xf2, 0x09, 0x49, 0x95, 0x0f,
    0xb1, 0x02, 0x85, 0xa7, 0x09, 0x4a, 0x95, 0x01, 0xb1, 0x02, 0x85, 0xa8,
    0x09, 0x4b, 0x95, 0x01, 0xb1, 0x02, 0x85, 0xa9, 0x09, 0x4c, 0x95, 0x08,
    0xb1, 0x02, 0x85, 0xaa, 0x09, 0x4e, 0x95, 0x01, 0xb1, 0x02, 0x85, 0xab,
    0x09, 0x4f, 0x95, 0x39, 0xb1, 0x02, 0x85, 0xac, 0x09, 0x50, 0x95, 0x39,
    0xb1, 0x02, 0x85, 0xad, 0x09, 0x51, 0x95, 0x0b, 0xb1, 0x02, 0x85, 0xae,
    0x09, 0x52, 0x95, 0x01, 0xb1, 0x02, 0x85, 0xaf, 0x09, 0x53, 0x95, 0x02,
    0xb1, 0x02, 0x85, 0xb0, 0x09, 0x54, 0x95, 0x3f, 0xb1, 0x02, 0x85, 0xb1,
    0x09, 0x55, 0x95, 0x02, 0xb1, 0x02, 0x85, 0xb2, 0x09, 0x56, 0x95, 0x02,
    0xb1, 0x02, 0xc0,
};

/* Report descriptor from a second-generation USB DualShock 4 (054c:09cc). */
static const BYTE dualshock4_v2_report_descriptor[] =
{
    0x05, 0x01, 0x09, 0x05, 0xa1, 0x01, 0x85, 0x01, 0x09, 0x30, 0x09, 0x31,
    0x09, 0x32, 0x09, 0x35, 0x15, 0x00, 0x26, 0xff, 0x00, 0x75, 0x08, 0x95,
    0x04, 0x81, 0x02, 0x09, 0x39, 0x15, 0x00, 0x25, 0x07, 0x35, 0x00, 0x46,
    0x3b, 0x01, 0x65, 0x14, 0x75, 0x04, 0x95, 0x01, 0x81, 0x42, 0x65, 0x00,
    0x05, 0x09, 0x19, 0x01, 0x29, 0x0e, 0x15, 0x00, 0x25, 0x01, 0x75, 0x01,
    0x95, 0x0e, 0x81, 0x02, 0x06, 0x00, 0xff, 0x09, 0x20, 0x75, 0x06, 0x95,
    0x01, 0x15, 0x00, 0x25, 0x7f, 0x81, 0x02, 0x05, 0x01, 0x09, 0x33, 0x09,
    0x34, 0x15, 0x00, 0x26, 0xff, 0x00, 0x75, 0x08, 0x95, 0x02, 0x81, 0x02,
    0x06, 0x00, 0xff, 0x09, 0x21, 0x95, 0x36, 0x81, 0x02, 0x85, 0x05, 0x09,
    0x22, 0x95, 0x1f, 0x91, 0x02, 0x85, 0x04, 0x09, 0x23, 0x95, 0x24, 0xb1,
    0x02, 0x85, 0x02, 0x09, 0x24, 0x95, 0x24, 0xb1, 0x02, 0x85, 0x08, 0x09,
    0x25, 0x95, 0x03, 0xb1, 0x02, 0x85, 0x10, 0x09, 0x26, 0x95, 0x04, 0xb1,
    0x02, 0x85, 0x11, 0x09, 0x27, 0x95, 0x02, 0xb1, 0x02, 0x85, 0x12, 0x06,
    0x02, 0xff, 0x09, 0x21, 0x95, 0x0f, 0xb1, 0x02, 0x85, 0x13, 0x09, 0x22,
    0x95, 0x16, 0xb1, 0x02, 0x85, 0x14, 0x06, 0x05, 0xff, 0x09, 0x20, 0x95,
    0x10, 0xb1, 0x02, 0x85, 0x15, 0x09, 0x21, 0x95, 0x2c, 0xb1, 0x02, 0x06,
    0x80, 0xff, 0x85, 0x80, 0x09, 0x20, 0x95, 0x06, 0xb1, 0x02, 0x85, 0x81,
    0x09, 0x21, 0x95, 0x06, 0xb1, 0x02, 0x85, 0x82, 0x09, 0x22, 0x95, 0x05,
    0xb1, 0x02, 0x85, 0x83, 0x09, 0x23, 0x95, 0x01, 0xb1, 0x02, 0x85, 0x84,
    0x09, 0x24, 0x95, 0x04, 0xb1, 0x02, 0x85, 0x85, 0x09, 0x25, 0x95, 0x06,
    0xb1, 0x02, 0x85, 0x86, 0x09, 0x26, 0x95, 0x06, 0xb1, 0x02, 0x85, 0x87,
    0x09, 0x27, 0x95, 0x23, 0xb1, 0x02, 0x85, 0x88, 0x09, 0x28, 0x95, 0x3f,
    0xb1, 0x02, 0x85, 0x89, 0x09, 0x29, 0x95, 0x02, 0xb1, 0x02, 0x85, 0x90,
    0x09, 0x30, 0x95, 0x05, 0xb1, 0x02, 0x85, 0x91, 0x09, 0x31, 0x95, 0x03,
    0xb1, 0x02, 0x85, 0x92, 0x09, 0x32, 0x95, 0x03, 0xb1, 0x02, 0x85, 0x93,
    0x09, 0x33, 0x95, 0x0c, 0xb1, 0x02, 0x85, 0x94, 0x09, 0x34, 0x95, 0x3f,
    0xb1, 0x02, 0x85, 0xa0, 0x09, 0x40, 0x95, 0x06, 0xb1, 0x02, 0x85, 0xa1,
    0x09, 0x41, 0x95, 0x01, 0xb1, 0x02, 0x85, 0xa2, 0x09, 0x42, 0x95, 0x01,
    0xb1, 0x02, 0x85, 0xa3, 0x09, 0x43, 0x95, 0x30, 0xb1, 0x02, 0x85, 0xa4,
    0x09, 0x44, 0x95, 0x0d, 0xb1, 0x02, 0x85, 0xf0, 0x09, 0x47, 0x95, 0x3f,
    0xb1, 0x02, 0x85, 0xf1, 0x09, 0x48, 0x95, 0x3f, 0xb1, 0x02, 0x85, 0xf2,
    0x09, 0x49, 0x95, 0x0f, 0xb1, 0x02, 0x85, 0xa7, 0x09, 0x4a, 0x95, 0x01,
    0xb1, 0x02, 0x85, 0xa8, 0x09, 0x4b, 0x95, 0x01, 0xb1, 0x02, 0x85, 0xa9,
    0x09, 0x4c, 0x95, 0x08, 0xb1, 0x02, 0x85, 0xaa, 0x09, 0x4e, 0x95, 0x01,
    0xb1, 0x02, 0x85, 0xab, 0x09, 0x4f, 0x95, 0x39, 0xb1, 0x02, 0x85, 0xac,
    0x09, 0x50, 0x95, 0x39, 0xb1, 0x02, 0x85, 0xad, 0x09, 0x51, 0x95, 0x0b,
    0xb1, 0x02, 0x85, 0xae, 0x09, 0x52, 0x95, 0x01, 0xb1, 0x02, 0x85, 0xaf,
    0x09, 0x53, 0x95, 0x02, 0xb1, 0x02, 0x85, 0xb0, 0x09, 0x54, 0x95, 0x3f,
    0xb1, 0x02, 0x85, 0xe0, 0x09, 0x57, 0x95, 0x02, 0xb1, 0x02, 0x85, 0xb3,
    0x09, 0x55, 0x95, 0x3f, 0xb1, 0x02, 0x85, 0xb4, 0x09, 0x55, 0x95, 0x3f,
    0xb1, 0x02, 0x85, 0xb5, 0x09, 0x56, 0x95, 0x3f, 0xb1, 0x02, 0x85, 0xd0,
    0x09, 0x58, 0x95, 0x3f, 0xb1, 0x02, 0x85, 0xd4, 0x09, 0x59, 0x95, 0x3f,
    0xb1, 0x02, 0xc0,
};

/* USB HID report descriptors of the DualSense (0x0ce6) and DualSense Edge
 * (0x0df2), used to present Bluetooth controllers as wired ones. Byte arrays
 * taken from vDS (https://github.com/hurryman2212/vds, MIT license),
 * include/vds/ds5_usb.h. */
static const BYTE dualsense_usb_report_descriptor[] =
{
    0x05, 0x01, 0x09, 0x05, 0xa1, 0x01, 0x85, 0x01, 0x09, 0x30, 0x09, 0x31,
    0x09, 0x32, 0x09, 0x35, 0x09, 0x33, 0x09, 0x34, 0x15, 0x00, 0x26, 0xff,
    0x00, 0x75, 0x08, 0x95, 0x06, 0x81, 0x02, 0x06, 0x00, 0xff, 0x09, 0x20,
    0x95, 0x01, 0x81, 0x02, 0x05, 0x01, 0x09, 0x39, 0x15, 0x00, 0x25, 0x07,
    0x35, 0x00, 0x46, 0x3b, 0x01, 0x65, 0x14, 0x75, 0x04, 0x95, 0x01, 0x81,
    0x42, 0x65, 0x00, 0x05, 0x09, 0x19, 0x01, 0x29, 0x0f, 0x15, 0x00, 0x25,
    0x01, 0x75, 0x01, 0x95, 0x0f, 0x81, 0x02, 0x06, 0x00, 0xff, 0x09, 0x21,
    0x95, 0x0d, 0x81, 0x02, 0x06, 0x00, 0xff, 0x09, 0x22, 0x15, 0x00, 0x26,
    0xff, 0x00, 0x75, 0x08, 0x95, 0x34, 0x81, 0x02, 0x85, 0x02, 0x09, 0x23,
    0x95, 0x2f, 0x91, 0x02, 0x85, 0x05, 0x09, 0x33, 0x95, 0x28, 0xb1, 0x02,
    0x85, 0x08, 0x09, 0x34, 0x95, 0x2f, 0xb1, 0x02, 0x85, 0x09, 0x09, 0x24,
    0x95, 0x13, 0xb1, 0x02, 0x85, 0x0a, 0x09, 0x25, 0x95, 0x1a, 0xb1, 0x02,
    0x85, 0x0b, 0x09, 0x41, 0x95, 0x29, 0xb1, 0x02, 0x85, 0x0c, 0x09, 0x42,
    0x95, 0x29, 0xb1, 0x02, 0x85, 0x20, 0x09, 0x26, 0x95, 0x3f, 0xb1, 0x02,
    0x85, 0x21, 0x09, 0x27, 0x95, 0x04, 0xb1, 0x02, 0x85, 0x22, 0x09, 0x40,
    0x95, 0x3f, 0xb1, 0x02, 0x85, 0x80, 0x09, 0x28, 0x95, 0x3f, 0xb1, 0x02,
    0x85, 0x81, 0x09, 0x29, 0x95, 0x3f, 0xb1, 0x02, 0x85, 0x82, 0x09, 0x2a,
    0x95, 0x09, 0xb1, 0x02, 0x85, 0x83, 0x09, 0x2b, 0x95, 0x3f, 0xb1, 0x02,
    0x85, 0x84, 0x09, 0x2c, 0x95, 0x3f, 0xb1, 0x02, 0x85, 0x85, 0x09, 0x2d,
    0x95, 0x02, 0xb1, 0x02, 0x85, 0xa0, 0x09, 0x2e, 0x95, 0x01, 0xb1, 0x02,
    0x85, 0xe0, 0x09, 0x2f, 0x95, 0x3f, 0xb1, 0x02, 0x85, 0xf0, 0x09, 0x30,
    0x95, 0x3f, 0xb1, 0x02, 0x85, 0xf1, 0x09, 0x31, 0x95, 0x3f, 0xb1, 0x02,
    0x85, 0xf2, 0x09, 0x32, 0x95, 0x0f, 0xb1, 0x02, 0x85, 0xf4, 0x09, 0x35,
    0x95, 0x3f, 0xb1, 0x02, 0x85, 0xf5, 0x09, 0x36, 0x95, 0x03, 0xb1, 0x02,
    0xc0,
};

static const BYTE dualsense_edge_usb_report_descriptor[] =
{
    0x05, 0x01, 0x09, 0x05, 0xa1, 0x01, 0x85, 0x01, 0x09, 0x30, 0x09, 0x31,
    0x09, 0x32, 0x09, 0x35, 0x09, 0x33, 0x09, 0x34, 0x15, 0x00, 0x26, 0xff,
    0x00, 0x75, 0x08, 0x95, 0x06, 0x81, 0x02, 0x06, 0x00, 0xff, 0x09, 0x20,
    0x95, 0x01, 0x81, 0x02, 0x05, 0x01, 0x09, 0x39, 0x15, 0x00, 0x25, 0x07,
    0x35, 0x00, 0x46, 0x3b, 0x01, 0x65, 0x14, 0x75, 0x04, 0x95, 0x01, 0x81,
    0x42, 0x65, 0x00, 0x05, 0x09, 0x19, 0x01, 0x29, 0x0f, 0x15, 0x00, 0x25,
    0x01, 0x75, 0x01, 0x95, 0x0f, 0x81, 0x02, 0x06, 0x00, 0xff, 0x09, 0x21,
    0x95, 0x0d, 0x81, 0x02, 0x06, 0x00, 0xff, 0x09, 0x22, 0x15, 0x00, 0x26,
    0xff, 0x00, 0x75, 0x08, 0x95, 0x34, 0x81, 0x02, 0x85, 0x02, 0x09, 0x23,
    0x95, 0x3f, 0x91, 0x02, 0x85, 0x05, 0x09, 0x33, 0x95, 0x28, 0xb1, 0x02,
    0x85, 0x08, 0x09, 0x34, 0x95, 0x2f, 0xb1, 0x02, 0x85, 0x09, 0x09, 0x24,
    0x95, 0x13, 0xb1, 0x02, 0x85, 0x0a, 0x09, 0x25, 0x95, 0x1a, 0xb1, 0x02,
    0x85, 0x0b, 0x09, 0x41, 0x95, 0x29, 0xb1, 0x02, 0x85, 0x0c, 0x09, 0x42,
    0x95, 0x29, 0xb1, 0x02, 0x85, 0x20, 0x09, 0x26, 0x95, 0x3f, 0xb1, 0x02,
    0x85, 0x21, 0x09, 0x27, 0x95, 0x04, 0xb1, 0x02, 0x85, 0x22, 0x09, 0x40,
    0x95, 0x3f, 0xb1, 0x02, 0x85, 0x80, 0x09, 0x28, 0x95, 0x3f, 0xb1, 0x02,
    0x85, 0x81, 0x09, 0x29, 0x95, 0x3f, 0xb1, 0x02, 0x85, 0x82, 0x09, 0x2a,
    0x95, 0x09, 0xb1, 0x02, 0x85, 0x83, 0x09, 0x2b, 0x95, 0x3f, 0xb1, 0x02,
    0x85, 0x84, 0x09, 0x2c, 0x95, 0x3f, 0xb1, 0x02, 0x85, 0x85, 0x09, 0x2d,
    0x95, 0x02, 0xb1, 0x02, 0x85, 0xa0, 0x09, 0x2e, 0x95, 0x01, 0xb1, 0x02,
    0x85, 0xe0, 0x09, 0x2f, 0x95, 0x3f, 0xb1, 0x02, 0x85, 0xf0, 0x09, 0x30,
    0x95, 0x3f, 0xb1, 0x02, 0x85, 0xf1, 0x09, 0x31, 0x95, 0x3f, 0xb1, 0x02,
    0x85, 0xf2, 0x09, 0x32, 0x95, 0x34, 0xb1, 0x02, 0x85, 0xf4, 0x09, 0x35,
    0x95, 0x3f, 0xb1, 0x02, 0x85, 0xf5, 0x09, 0x36, 0x95, 0x03, 0xb1, 0x02,
    0x85, 0x60, 0x09, 0x41, 0x95, 0x3f, 0xb1, 0x02, 0x85, 0x61, 0x09, 0x42,
    0xb1, 0x02, 0x85, 0x62, 0x09, 0x43, 0xb1, 0x02, 0x85, 0x63, 0x09, 0x44,
    0xb1, 0x02, 0x85, 0x64, 0x09, 0x45, 0xb1, 0x02, 0x85, 0x65, 0x09, 0x46,
    0xb1, 0x02, 0x85, 0x68, 0x09, 0x47, 0xb1, 0x02, 0x85, 0x70, 0x09, 0x48,
    0xb1, 0x02, 0x85, 0x71, 0x09, 0x49, 0xb1, 0x02, 0x85, 0x72, 0x09, 0x4a,
    0xb1, 0x02, 0x85, 0x73, 0x09, 0x4b, 0xb1, 0x02, 0x85, 0x74, 0x09, 0x4c,
    0xb1, 0x02, 0x85, 0x75, 0x09, 0x4d, 0xb1, 0x02, 0x85, 0x76, 0x09, 0x4e,
    0xb1, 0x02, 0x85, 0x77, 0x09, 0x4f, 0xb1, 0x02, 0x85, 0x78, 0x09, 0x50,
    0xb1, 0x02, 0x85, 0x79, 0x09, 0x51, 0xb1, 0x02, 0x85, 0x7a, 0x09, 0x52,
    0xb1, 0x02, 0x85, 0x7b, 0x09, 0x53, 0xb1, 0x02, 0xc0,
};

/* A valid CUH-ZCT1 firmware report. */
static const BYTE dualshock4_v1_firmware_info[] =
{
    0xa3, 'A', 'p', 'r', ' ', ' ', '8', ' ', '2', '0', '1', '4', 0x00, 0x00, 0x00, 0x00,
    0x00, '0', '9', ':', '4', '6', ':', '0', '6', 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x01, 0x00, 0x43, 0x03, 0x00, 0x00, 0x00, 0x51, 0x00, 0x05, 0x00, 0x00, 0x80, 0x03,
    0x00,
};

/* A valid CUH-ZCT2 firmware report. DualSense firmware reports use a
 * different layout, and exposing those fields under report ID 0xa3 makes
 * DS4-aware applications reject the otherwise spoofed controller. */
static const BYTE dualshock4_v2_firmware_info[] =
{
    0xa3, 'M', 'a', 'r', ' ', '2', '5', ' ', '2', '0', '1', '6', 0x00, 0x00, 0x00, 0x00,
    0x00, '0', '1', ':', '5', '0', ':', '2', '2', 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x01, 0x14, 0x64, 0x01, 0x00, 0x00, 0x00, 0x07, 0x70, 0x00, 0x02, 0x00, 0x80, 0x03,
    0x00,
};

struct device_extension
{
    struct list entry;
    DEVICE_OBJECT *device;

    CRITICAL_SECTION cs;
    enum device_state state;

    struct device_desc desc;
    GUID container_id;
    DWORD index;

    BYTE *report_desc;
    UINT report_desc_length;
    HIDP_DEVICE_DESC collection_desc;

    struct hid_report *last_reports[256];
    struct list reports;
    IRP *pending_read;

    UINT32 report_fixups;
    BYTE sony_input_seq;
    BYTE sony_output_seq;
    BYTE sony_control_state[9];
    BOOL sony_control_state_valid;
    BYTE sony_bt_output[4][DUALSENSE_OUTPUT_REPORT_COMMON_SIZE];
    UINT sony_bt_output_count;
    ULONGLONG sony_bt_output_time;
    BYTE sony_ds4_bt_output[DUALSHOCK4_OUTPUT_REPORT_USB_SIZE - 1];
    BOOL sony_ds4_bt_output_pending;
    BOOL sony_ds4_mic_present;
    UINT64 unix_device;
};

static CRITICAL_SECTION device_list_cs;
static CRITICAL_SECTION_DEBUG critsect_debug =
{
    0, 0, &device_list_cs,
    { &critsect_debug.ProcessLocksList, &critsect_debug.ProcessLocksList },
      0, 0, { (DWORD_PTR)(__FILE__ ": device_list_cs") }
};
static CRITICAL_SECTION device_list_cs = { &critsect_debug, -1, 0, 0, 0, 0 };

static struct list device_list = LIST_INIT(device_list);

static GUID sony_active_controller;
static BOOL sony_active_controller_valid;

static NTSTATUS winebus_call(unsigned int code, void *args)
{
    return WINE_UNIX_CALL(code, args);
}

static const GUID *sony_physical_container_id(const struct device_extension *ext)
{
    if (!IsEqualGUID(&ext->desc.bus_container_id, &GUID_NULL))
        return &ext->desc.bus_container_id;
    return &ext->container_id;
}

static BOOL is_sony_hidraw_gamepad(const struct device_extension *ext)
{
    return ext->desc.is_hidraw && ext->desc.vid == 0x054c &&
            (is_dualshock4_gamepad(ext->desc.vid, ext->desc.pid) ||
             is_dualsense_gamepad(ext->desc.vid, ext->desc.pid));
}

static NTSTATUS sony_active_controller_update(const GUID *container_id, BOOL valid)
{
    unsigned int data[4];
    NTSTATUS status;

    C_ASSERT(sizeof(data) == sizeof(*container_id));
    memcpy(data, container_id, sizeof(data));

    SERVER_START_REQ(set_sony_active_controller)
    {
        req->container0 = data[0];
        req->container1 = data[1];
        req->container2 = data[2];
        req->container3 = data[3];
        req->valid = valid;
        status = wine_server_call(req);
    }
    SERVER_END_REQ;

    return status;
}

static void sony_active_controller_publish(const struct device_extension *ext)
{
    const GUID *container_id;
    NTSTATUS status;

    if (!is_sony_hidraw_gamepad(ext))
        return;

    container_id = sony_physical_container_id(ext);
    if (IsEqualGUID(container_id, &GUID_NULL))
        return;

    if (sony_active_controller_valid && IsEqualGUID(container_id, &sony_active_controller))
        return;

    if ((status = sony_active_controller_update(container_id, TRUE)))
    {
        WARN("Failed to publish active Sony controller %s, status %#lx.\n",
                debugstr_guid(container_id), status);
        return;
    }

    sony_active_controller = *container_id;
    sony_active_controller_valid = TRUE;
    TRACE("Sony controller input is now active on container %s.\n", debugstr_guid(container_id));
}

static void sony_active_controller_remove(const struct device_extension *ext)
{
    const GUID *container_id;

    if (!sony_active_controller_valid || !is_sony_hidraw_gamepad(ext))
        return;

    container_id = sony_physical_container_id(ext);
    if (!IsEqualGUID(container_id, &sony_active_controller))
        return;

    if (sony_active_controller_update(container_id, FALSE))
        WARN("Failed to clear removed Sony controller %s from shared state.\n",
                debugstr_guid(container_id));
    sony_active_controller = GUID_NULL;
    sony_active_controller_valid = FALSE;
    TRACE("Cleared active Sony controller container %s after removal.\n",
            debugstr_guid(container_id));
}

static BOOL get_sony_control_state(const struct device_extension *ext,
        const BYTE *report, DWORD report_len, BYTE state[9])
{
    const BYTE *data;
    BOOL common_layout = FALSE;

    if (!is_sony_hidraw_gamepad(ext) || !report_len)
        return FALSE;

    if (is_dualsense_gamepad(ext->desc.vid, ext->desc.pid))
    {
        if (ext->desc.bus_type == BUS_TYPE_BLUETOOTH && report[0] == DUALSENSE_INPUT_REPORT_BT &&
                report_len >= 12)
        {
            data = report + 2;
            common_layout = TRUE;
        }
        else if (ext->desc.bus_type != BUS_TYPE_BLUETOOTH &&
                report[0] == DUALSENSE_INPUT_REPORT_USB && report_len >= 11)
        {
            data = report + 1;
            common_layout = TRUE;
        }
        else if (report[0] == DUALSENSE_INPUT_REPORT_USB && report_len >= 10)
            data = report + 1;
        else
            return FALSE;
    }
    else if (report[0] >= DUALSHOCK4_INPUT_REPORT_BT && report[0] <= 0x19 && report_len >= 12)
        data = report + 3;
    else if (report[0] == 0x01 && report_len >= 10)
        data = report + 1;
    else
        return FALSE;

    memcpy(state, data, 4);
    if (common_layout)
    {
        memcpy(state + 4, data + 4, 2);
        memcpy(state + 6, data + 7, 3);
    }
    else
    {
        memcpy(state + 4, data + 7, 2);
        memcpy(state + 6, data + 4, 3);
    }

    /* The upper six bits are a packet counter, not controller buttons. */
    state[8] &= 0x03;
    return TRUE;
}

static unsigned int sony_control_delta(BYTE first, BYTE second)
{
    return first > second ? first - second : second - first;
}

static BOOL sony_controls_became_active(struct device_extension *ext,
        const BYTE *report, DWORD report_len)
{
    BYTE state[ARRAY_SIZE(ext->sony_control_state)];
    BOOL active = FALSE;
    unsigned int i;

    if (!get_sony_control_state(ext, report, report_len, state))
        return FALSE;

    if (!ext->sony_control_state_valid)
    {
        memcpy(ext->sony_control_state, state, sizeof(state));
        ext->sony_control_state_valid = TRUE;
        return FALSE;
    }

    if (memcmp(ext->sony_control_state + 6, state + 6, 3))
        active = TRUE;
    for (i = 0; i < 2 && !active; ++i)
        active = sony_control_delta(ext->sony_control_state[4 + i], state[4 + i]) >= 8;
    for (i = 0; i < 4 && !active; ++i)
        active = sony_control_delta(ext->sony_control_state[i], state[i]) >= 12;

    if (active)
        memcpy(ext->sony_control_state, state, sizeof(state));
    return active;
}

static void unix_device_remove(DEVICE_OBJECT *device)
{
    struct device_extension *ext = (struct device_extension *)device->DeviceExtension;
    struct device_remove_params params = {.device = ext->unix_device};

    sony_active_controller_remove(ext);
    winebus_call(device_remove, &params);
}

static NTSTATUS unix_device_start(DEVICE_OBJECT *device)
{
    struct device_extension *ext = (struct device_extension *)device->DeviceExtension;
    struct device_start_params params = {.device = ext->unix_device};
    return winebus_call(device_start, &params);
}

static void unix_device_set_output_report(DEVICE_OBJECT *device, HID_XFER_PACKET *packet, IO_STATUS_BLOCK *io)
{
    struct device_extension *ext = (struct device_extension *)device->DeviceExtension;
    struct device_report_params params =
    {
        .device = ext->unix_device,
        .packet = packet,
        .io = io,
    };
    winebus_call(device_set_output_report, &params);
}

static void unix_device_get_feature_report(DEVICE_OBJECT *device, HID_XFER_PACKET *packet, IO_STATUS_BLOCK *io)
{
    struct device_extension *ext = (struct device_extension *)device->DeviceExtension;
    struct device_report_params params =
    {
        .device = ext->unix_device,
        .packet = packet,
        .io = io,
    };
    winebus_call(device_get_feature_report, &params);
}

static void unix_device_set_feature_report(DEVICE_OBJECT *device, HID_XFER_PACKET *packet, IO_STATUS_BLOCK *io)
{
    struct device_extension *ext = (struct device_extension *)device->DeviceExtension;
    struct device_report_params params =
    {
        .device = ext->unix_device,
        .packet = packet,
        .io = io,
    };
    winebus_call(device_set_feature_report, &params);
}

static DWORD get_device_index(struct device_desc *desc, struct list **before)
{
    struct device_extension *ext;
    DWORD index = 0;

    *before = NULL;

    /* The device list is sorted, so just increment the index until it doesn't match an index already in the list */
    LIST_FOR_EACH_ENTRY(ext, &device_list, struct device_extension, entry)
    {
        if (ext->desc.vid == desc->vid && ext->desc.pid == desc->pid && ext->desc.input == desc->input)
        {
            if (ext->index != index)
            {
                *before = &ext->entry;
                break;
            }
            index++;
        }
    }

    return index;
}

static WCHAR *get_instance_id(DEVICE_OBJECT *device)
{
    struct device_extension *ext = (struct device_extension *)device->DeviceExtension;
    DWORD len = wcslen(ext->desc.serialnumber) + 33;
    WCHAR *dst;

    if ((dst = ExAllocatePool(PagedPool, len * sizeof(WCHAR))))
    {
        swprintf(dst, len, L"%u&%s&%x&%u&%u", ext->desc.version, ext->desc.serialnumber,
                 ext->desc.uid, ext->index, ext->desc.is_gamepad);
    }

    return dst;
}

static const WCHAR *bus_type_str[] =
{
    L"WINEBUS", /* BUS_TYPE_UNKNOWN */
    L"USB", /* BUS_TYPE_USB */
    L"BTHENUM", /* BUS_TYPE_BLUETOOTH */
};

static UINT get_windows_vendor_id(const struct device_extension *ext)
{
    if (ext->desc.use_xbox_identity) return 0x045e;
    return ext->desc.vid;
}

static UINT get_windows_product_id(const struct device_extension *ext)
{
    if (ext->desc.use_xbox_identity) return 0x028e;
    if (ext->desc.spoof_dualshock4_v1) return 0x05c4;
    if (ext->desc.spoof_dualshock4) return 0x09cc;
    if (ext->desc.spoof_dualsense) return 0x0ce6;
    return ext->desc.pid;
}

static const WCHAR *get_windows_product_string(const struct device_extension *ext)
{
    if (ext->desc.use_xbox_identity) return L"Xbox 360 Controller for Windows";
    if (ext->desc.spoof_dualshock4 || ext->desc.spoof_dualshock4_v1)
        return L"Wireless Controller";
    if (ext->desc.spoof_dualsense) return L"DualSense Wireless Controller";
    return ext->desc.product;
}

static WCHAR *get_device_id(DEVICE_OBJECT *device)
{
    static const WCHAR input_format[] = L"&MI_%02u";
    static const WCHAR winebus_format[] = L"%s\\VID_%04X&PID_%04X";
    struct device_extension *ext = (struct device_extension *)device->DeviceExtension;
    DWORD pos = 0, len = 0, input_len = 0, winebus_len = 18;
    const WCHAR *bus_str;
    WCHAR *dst;

    assert(ext->desc.bus_type < BUS_TYPE_COUNT);
    bus_str = bus_type_str[ext->desc.spoof_dualsense_usb || ext->desc.spoof_dualshock4_usb
            ? BUS_TYPE_USB : ext->desc.bus_type];
    if (ext->desc.input != -1) input_len = 14;

    len += winebus_len + input_len + wcslen(bus_str) + 1;

    if ((dst = ExAllocatePool(PagedPool, len * sizeof(WCHAR))))
    {
        pos += swprintf(dst + pos, len - pos, winebus_format, bus_str,
                get_windows_vendor_id(ext), get_windows_product_id(ext));
        if (input_len) pos += swprintf(dst + pos, len - pos, input_format, ext->desc.input);
    }

    return dst;
}

static WCHAR *get_hardware_ids(DEVICE_OBJECT *device)
{
    static const WCHAR input_format[] = L"&MI_%02u";
    static const WCHAR winebus_format[] = L"WINEBUS\\VID_%04X&PID_%04X";
    struct device_extension *ext = (struct device_extension *)device->DeviceExtension;
    DWORD pos = 0, len = 0, input_len = 0, winebus_len = 25;
    WCHAR *dst;

    if (ext->desc.input != -1) input_len = 14;

    len += winebus_len + input_len + 1;

    if ((dst = ExAllocatePool(PagedPool, (len + 1) * sizeof(WCHAR))))
    {
        pos += swprintf(dst + pos, len - pos, winebus_format,
                get_windows_vendor_id(ext), get_windows_product_id(ext));
        if (input_len) pos += swprintf(dst + pos, len - pos, input_format, ext->desc.input);
        pos += 1;
        dst[pos] = 0;
    }

    return dst;
}

static WCHAR *get_compatible_ids(DEVICE_OBJECT *device)
{
    static const WCHAR xinput_compat[] = L"WINEBUS\\WINE_COMP_XINPUT";
    static const WCHAR hid_compat[] = L"WINEBUS\\WINE_COMP_HID";
    struct device_extension *ext = (struct device_extension *)device->DeviceExtension;
    DWORD size = sizeof(hid_compat);
    WCHAR *dst;

    if (ext->desc.is_gamepad) size += sizeof(xinput_compat);

    if ((dst = ExAllocatePool(PagedPool, size + sizeof(WCHAR))))
    {
        if (ext->desc.is_gamepad) memcpy(dst, xinput_compat, sizeof(xinput_compat));
        memcpy((char *)dst + size - sizeof(hid_compat), hid_compat, sizeof(hid_compat));
        dst[size / sizeof(WCHAR)] = 0;
    }

    return dst;
}

static BOOL use_windows_sony_controller_names(void)
{
    return TRUE;
}

static WCHAR *get_device_text(DEVICE_OBJECT *device)
{
    struct device_extension *ext = device->DeviceExtension;
    const WCHAR *src = ext->desc.product;
    DWORD size;
    WCHAR *dst;

    if (use_windows_sony_controller_names() && ext->desc.vid == 0x054c &&
            (ext->desc.pid == 0x05c4 || ext->desc.pid == 0x09cc ||
            ext->desc.pid == 0x0ba0 || ext->desc.pid == 0x0ce6 ||
            ext->desc.pid == 0x0df2))
    {
        src = L"Wireless Controller";
    }
    else if (ext->desc.vid == 0x054c && ext->desc.pid == 0x0ce6)
        src = L"DualSense Wireless Controller";

    size = (wcslen(src) + 1) * sizeof(WCHAR);
    if ((dst = ExAllocatePool( PagedPool, size )))
        memcpy( dst, src, size );

    TRACE("Returning %s.\n", debugstr_w(dst));
    return dst;
}

#define GUID_STRING_LENGTH 39
static WCHAR *get_container_id(DEVICE_OBJECT *device)
{
    struct device_extension *ext = (struct device_extension *)device->DeviceExtension;
    GUID *guid = &ext->container_id;
    WCHAR *dst;

    /* Check if we have a bus provided container ID override. */
    if (!IsEqualGUID(&ext->desc.bus_container_id, &GUID_NULL)) guid = &ext->desc.bus_container_id;
    if ((dst = ExAllocatePool(PagedPool, GUID_STRING_LENGTH * sizeof(WCHAR))))
    {
        swprintf(dst, GUID_STRING_LENGTH, L"{%08lX-%04X-%04X-%02X%02X-%02X%02X%02X%02X%02X%02X}",
                guid->Data1, guid->Data2, guid->Data3, guid->Data4[0], guid->Data4[1], guid->Data4[2], guid->Data4[3],
                guid->Data4[4], guid->Data4[5], guid->Data4[6], guid->Data4[7]);
    }

    TRACE("Returning container ID %s.\n", debugstr_w(dst));
    return dst;
}

static IRP *pop_pending_read(struct device_extension *ext)
{
    IRP *pending;

    RtlEnterCriticalSection(&ext->cs);
    pending = ext->pending_read;
    ext->pending_read = NULL;
    RtlLeaveCriticalSection(&ext->cs);

    return pending;
}

static void remove_pending_irps(DEVICE_OBJECT *device)
{
    struct device_extension *ext = device->DeviceExtension;
    IRP *pending;

    if ((pending = pop_pending_read(ext)))
    {
        pending->IoStatus.Status = STATUS_DELETE_PENDING;
        pending->IoStatus.Information = 0;
        IoCompleteRequest(pending, IO_NO_INCREMENT);
    }
}

static void make_unique_serial(struct device_extension *device)
{
    struct device_extension *ext;

    LIST_FOR_EACH_ENTRY(ext, &device_list, struct device_extension, entry)
        if (!wcscmp(device->desc.serialnumber, ext->desc.serialnumber)) break;
    if (&ext->entry == &device_list && *device->desc.serialnumber) return;

    swprintf(device->desc.serialnumber, ARRAY_SIZE(device->desc.serialnumber), L"%04x%08x%04x%04x",
             device->index, device->desc.input, device->desc.pid, device->desc.vid);
}

static void make_unique_container_id(struct device_extension *device)
{
    struct device_extension *ext;
    LARGE_INTEGER ticks;

    LIST_FOR_EACH_ENTRY(ext, &device_list, struct device_extension, entry)
        if (IsEqualGUID(&device->container_id, &ext->container_id)) break;
    if (&ext->entry == &device_list && !IsEqualGUID(&device->container_id, &GUID_NULL)) return;

    device->container_id.Data1 = MAKELONG(device->desc.vid, device->desc.pid);
    device->container_id.Data2 = device->index;
    device->container_id.Data3 = device->desc.input;
    QueryPerformanceCounter(&ticks);
    memcpy(device->container_id.Data4, &ticks.QuadPart, sizeof(device->container_id.Data4));
}

static DEVICE_OBJECT *bus_create_hid_device(struct device_desc *desc, UINT64 unix_device)
{
    struct device_extension *ext;
    DEVICE_OBJECT *device;
    UNICODE_STRING nameW;
    WCHAR dev_name[256];
    struct list *before;
    NTSTATUS status;

    TRACE("desc %s, unix_device %#I64x\n", debugstr_device_desc(desc), unix_device);

    swprintf(dev_name, ARRAY_SIZE(dev_name), L"\\Device\\WINEBUS#%p", unix_device);
    RtlInitUnicodeString(&nameW, dev_name);
    status = IoCreateDevice(driver_obj, sizeof(struct device_extension), &nameW, 0, 0, FALSE, &device);
    if (status)
    {
        FIXME("failed to create device error %#lx\n", status);
        return NULL;
    }

    RtlEnterCriticalSection(&device_list_cs);

    /* fill out device_extension struct */
    ext = (struct device_extension *)device->DeviceExtension;
    ext->device             = device;
    ext->desc               = *desc;
    ext->index              = get_device_index(desc, &before);
    ext->unix_device        = unix_device;
    list_init(&ext->reports);

    if (desc->is_hidraw && (desc->bus_type == BUS_TYPE_BLUETOOTH) && is_dualshock4_gamepad(desc->vid, desc->pid) &&
            !desc->spoof_dualshock4_usb)
    {
        TRACE("Enabling report fixup for Bluetooth DualShock4 device %p\n", device);
        ext->report_fixups |= HIDRAW_FIXUP_DUALSHOCK_BT;
    }
    if (desc->is_hidraw && (desc->bus_type == BUS_TYPE_BLUETOOTH) && is_dualsense_gamepad(desc->vid, desc->pid) &&
            !desc->spoof_dualsense_usb)
    {
        TRACE("Enabling report fixup for Bluetooth DualSense device %p\n", device);
        ext->report_fixups |= HIDRAW_FIXUP_DUALSENSE_BT;
    }

    InitializeCriticalSectionEx(&ext->cs, 0, RTL_CRITICAL_SECTION_FLAG_FORCE_DEBUG_INFO);
    ext->cs.DebugInfo->Spare[0] = (DWORD_PTR)(__FILE__ ": cs");

    /* Overcooked! All You Can Eat only adds controllers with unique serial numbers
     * Prefer keeping serial numbers unique over keeping them consistent across runs */
    make_unique_serial(ext);

    /*
     * Some games use container ID to match the bus device to the HID
     * device in order to get things like DEVPKEY_Device_BusReportedDeviceDesc.
     * Create a unique container ID to facilitate this.
     */
    make_unique_container_id(ext);

    /* add to list of pnp devices */
    if (before)
        list_add_before(before, &ext->entry);
    else
        list_add_tail(&device_list, &ext->entry);

    RtlLeaveCriticalSection(&device_list_cs);

    TRACE("created device %p/%#I64x\n", device, unix_device);
    return device;
}

static DEVICE_OBJECT *bus_find_unix_device(UINT64 unix_device)
{
    struct device_extension *ext;

    LIST_FOR_EACH_ENTRY(ext, &device_list, struct device_extension, entry)
        if (ext->unix_device == unix_device) return ext->device;

    return NULL;
}

static USAGE_AND_PAGE get_device_usages(UINT64 unix_device, UINT *buttons);

static DEVICE_OBJECT *bus_find_device_from_vid_pid(const BOOL is_hidraw, struct device_desc *desc, USAGE_AND_PAGE *usages)
{
    struct device_extension *ext;
    UINT buttons;
    USAGE_AND_PAGE found_usages;

    LIST_FOR_EACH_ENTRY(ext, &device_list, struct device_extension, entry)
    {
        found_usages = get_device_usages(ext->unix_device, &buttons);
        if (ext->desc.is_hidraw == is_hidraw && ext->desc.vid == desc->vid &&
            ext->desc.pid == desc->pid && found_usages.UsagePage == usages->UsagePage &&
            found_usages.Usage == usages->Usage) return ext->device;
    }

    return NULL;
}

static void bus_unlink_hid_device(DEVICE_OBJECT *device)
{
    struct device_extension *ext = (struct device_extension *)device->DeviceExtension;

    RtlEnterCriticalSection(&device_list_cs);
    list_remove(&ext->entry);
    RtlLeaveCriticalSection(&device_list_cs);
}

static BOOL device_desc_has_stable_serial(const struct device_desc *desc)
{
    return desc->serialnumber[0] && wcscmp(desc->serialnumber, L"0000");
}

static BOOL device_desc_matches_physical_device(const struct device_desc *left,
        const struct device_desc *right)
{
    if (left->bus_type != right->bus_type) return FALSE;

    if (device_desc_has_stable_serial(left) && device_desc_has_stable_serial(right))
        return !wcscmp(left->serialnumber, right->serialnumber);

    if (left->bus_type == BUS_TYPE_USB &&
            !IsEqualGUID(&left->bus_container_id, &GUID_NULL) &&
            !IsEqualGUID(&right->bus_container_id, &GUID_NULL))
        return IsEqualGUID(&left->bus_container_id, &right->bus_container_id);

    return FALSE;
}

static DEVICE_OBJECT *bus_find_device_from_identity(const BOOL is_hidraw,
        struct device_desc *desc, USAGE_AND_PAGE *usages)
{
    struct device_extension *ext;
    UINT buttons;
    USAGE_AND_PAGE found_usages;

    LIST_FOR_EACH_ENTRY(ext, &device_list, struct device_extension, entry)
    {
        found_usages = get_device_usages(ext->unix_device, &buttons);
        if (ext->desc.is_hidraw == is_hidraw && ext->desc.vid == desc->vid &&
                ext->desc.pid == desc->pid && found_usages.UsagePage == usages->UsagePage &&
                found_usages.Usage == usages->Usage &&
                device_desc_matches_physical_device(&ext->desc, desc))
            return ext->device;
    }

    return NULL;
}

static void bus_unlink_devices_from_identity(struct device_desc *desc, USAGE_AND_PAGE *usages)
{
    DEVICE_OBJECT *device;

    while ((device = bus_find_device_from_identity(FALSE, desc, usages)))
        bus_unlink_hid_device(device);

    /* Fast USB reconnect can create a new hidraw node before the old removal event
     * is processed. Remove stale matching hidraw devices before exposing the new one. */
    while ((device = bus_find_device_from_identity(TRUE, desc, usages)))
        bus_unlink_hid_device(device);
}

static void hidraw_enable_dualsense_usb_haptics(DEVICE_OBJECT *device)
{
    struct device_extension *ext = (struct device_extension *)device->DeviceExtension;
    const char *raw_haptics = getenv("PROTON_DUALSENSE_HAPTICS_PREFER_NON_EVENT");
    const char *death_stranding = getenv("PROTON_DEATH_STRANDING_CONTROLLER_EFFECTS");
    BOOL enable_speaker = (raw_haptics && raw_haptics[0] == '1' && !raw_haptics[1]) ||
            (death_stranding && death_stranding[0] == '1' && !death_stranding[1]);
    HID_XFER_PACKET packet;
    IO_STATUS_BLOCK io = {0};
    BYTE report[DUALSENSE_OUTPUT_REPORT_USB_SIZE] = {0};

    if (!ext->desc.is_hidraw || ext->desc.bus_type == BUS_TYPE_BLUETOOTH)
        return;
    if (!is_dualsense_gamepad(ext->desc.vid, ext->desc.pid))
        return;

    report[0] = DUALSENSE_OUTPUT_REPORT_USB;
    report[DUALSENSE_OUTPUT_VALID_FLAG0_OFFSET] =
            DUALSENSE_OUTPUT_VALID_FLAG0_COMPATIBLE_VIBRATION | DUALSENSE_OUTPUT_VALID_FLAG0_HAPTICS_SELECT;
    report[DUALSENSE_OUTPUT_VALID_FLAG2_OFFSET] = DUALSENSE_OUTPUT_VALID_FLAG2_COMPATIBLE_VIBRATION2;
    packet.reportId = DUALSENSE_OUTPUT_REPORT_USB;
    packet.reportBuffer = report;
    packet.reportBufferLen = sizeof(report);

    TRACE("Enabling DualSense USB haptics mode on device %p.\n", device);
    unix_device_set_output_report(device, &packet, &io);
    if (io.Status)
        WARN("Failed to enable DualSense USB haptics mode on device %p: %#lx\n", device, io.Status);

    if (!enable_speaker)
        return;

    /* Match hid-playstation's internal-speaker report exactly. Audio routing
     * is an independent controller update and must not be folded into the
     * haptics-selection report above. */
    memset(report, 0, sizeof(report));
    report[0] = DUALSENSE_OUTPUT_REPORT_USB;
    report[DUALSENSE_OUTPUT_VALID_FLAG0_OFFSET] =
            DUALSENSE_OUTPUT_VALID_FLAG0_SPEAKER_VOLUME_ENABLE |
            DUALSENSE_OUTPUT_VALID_FLAG0_AUDIO_CONTROL_ENABLE;
    report[DUALSENSE_OUTPUT_VALID_FLAG1_OFFSET] =
            DUALSENSE_OUTPUT_VALID_FLAG1_AUDIO_CONTROL2_ENABLE;
    report[DUALSENSE_OUTPUT_SPEAKER_VOLUME_OFFSET] = 0x64;
    report[DUALSENSE_OUTPUT_AUDIO_CONTROL_OFFSET] = DUALSENSE_OUTPUT_AUDIO_SYSTEM_INTERNAL_SPEAKER;
    report[DUALSENSE_OUTPUT_AUDIO_CONTROL2_OFFSET] = DUALSENSE_OUTPUT_SPEAKER_GAIN;
    memset(&io, 0, sizeof(io));

    TRACE("Selecting DualSense USB internal speaker on device %p.\n", device);
    unix_device_set_output_report(device, &packet, &io);
    if (io.Status)
        WARN("Failed to select DualSense USB internal speaker on device %p: %#lx\n", device, io.Status);
}

static void hidraw_preserve_dualsense_usb_speaker_route(struct device_extension *ext,
        HID_XFER_PACKET *packet)
{
    const char *raw_haptics = getenv("PROTON_DUALSENSE_HAPTICS_PREFER_NON_EVENT");
    const char *death_stranding = getenv("PROTON_DEATH_STRANDING_CONTROLLER_EFFECTS");
    BYTE *report = packet->reportBuffer;

    if ((!raw_haptics || raw_haptics[0] != '1' || raw_haptics[1]) &&
            (!death_stranding || death_stranding[0] != '1' || death_stranding[1]))
        return;
    if (!ext->desc.is_hidraw || ext->desc.bus_type == BUS_TYPE_BLUETOOTH)
        return;
    if (!is_dualsense_gamepad(ext->desc.vid, ext->desc.pid))
        return;
    if (packet->reportId != DUALSENSE_OUTPUT_REPORT_USB ||
            packet->reportBufferLen < DUALSENSE_OUTPUT_REPORT_USB_SIZE ||
            report[0] != DUALSENSE_OUTPUT_REPORT_USB)
        return;

    /* Leave trigger, lightbar, and compatibility-rumble reports untouched.
     * Only correct a report that explicitly updates the speaker controls. */
    if (!(report[DUALSENSE_OUTPUT_VALID_FLAG0_OFFSET] &
            (DUALSENSE_OUTPUT_VALID_FLAG0_SPEAKER_VOLUME_ENABLE |
             DUALSENSE_OUTPUT_VALID_FLAG0_AUDIO_CONTROL_ENABLE)) &&
            !(report[DUALSENSE_OUTPUT_VALID_FLAG1_OFFSET] &
              DUALSENSE_OUTPUT_VALID_FLAG1_AUDIO_CONTROL2_ENABLE))
        return;

    report[DUALSENSE_OUTPUT_VALID_FLAG0_OFFSET] |=
            DUALSENSE_OUTPUT_VALID_FLAG0_SPEAKER_VOLUME_ENABLE |
            DUALSENSE_OUTPUT_VALID_FLAG0_AUDIO_CONTROL_ENABLE;
    report[DUALSENSE_OUTPUT_VALID_FLAG1_OFFSET] |=
            DUALSENSE_OUTPUT_VALID_FLAG1_AUDIO_CONTROL2_ENABLE;
    report[DUALSENSE_OUTPUT_SPEAKER_VOLUME_OFFSET] = 0x64;
    report[DUALSENSE_OUTPUT_AUDIO_CONTROL_OFFSET] =
            (report[DUALSENSE_OUTPUT_AUDIO_CONTROL_OFFSET] & ~DUALSENSE_OUTPUT_AUDIO_OUTPUT_PATH_MASK) |
            DUALSENSE_OUTPUT_AUDIO_SYSTEM_INTERNAL_SPEAKER;
    report[DUALSENSE_OUTPUT_AUDIO_CONTROL2_OFFSET] =
            (report[DUALSENSE_OUTPUT_AUDIO_CONTROL2_OFFSET] & ~DUALSENSE_OUTPUT_SPEAKER_GAIN_MASK) |
            DUALSENSE_OUTPUT_SPEAKER_GAIN;
}

#ifdef __ASM_USE_FASTCALL_WRAPPER
extern void * WINAPI wrap_fastcall_func1(void *func, const void *a);
__ASM_STDCALL_FUNC(wrap_fastcall_func1, 8,
                   "popl %ecx\n\t"
                   "popl %eax\n\t"
                   "xchgl (%esp),%ecx\n\t"
                   "jmp *%eax");
#define call_fastcall_func1(func,a) wrap_fastcall_func1(func,a)
#else
#define call_fastcall_func1(func,a) func(a)
#endif

static NTSTATUS build_device_relations(DEVICE_RELATIONS **devices)
{
    struct device_extension *ext;
    int i;

    RtlEnterCriticalSection(&device_list_cs);
    *devices = ExAllocatePool(PagedPool, offsetof(DEVICE_RELATIONS, Objects[list_count(&device_list)]));

    if (!*devices)
    {
        RtlLeaveCriticalSection(&device_list_cs);
        return STATUS_INSUFFICIENT_RESOURCES;
    }

    i = 0;
    LIST_FOR_EACH_ENTRY(ext, &device_list, struct device_extension, entry)
    {
        (*devices)->Objects[i] = ext->device;
        call_fastcall_func1(ObfReferenceObject, ext->device);
        i++;
    }
    RtlLeaveCriticalSection(&device_list_cs);
    (*devices)->Count = i;
    return STATUS_SUCCESS;
}

static DWORD check_bus_option(const WCHAR *option, DWORD default_value)
{
    char buffer[FIELD_OFFSET(KEY_VALUE_PARTIAL_INFORMATION, Data[sizeof(DWORD)])];
    KEY_VALUE_PARTIAL_INFORMATION *info = (KEY_VALUE_PARTIAL_INFORMATION *)buffer;
    UNICODE_STRING str;
    DWORD size;

    /* @@ Wine registry key: HKLM\System\CurrentControlSet\Services\WineBus */
    RtlInitUnicodeString(&str, option);
    if (NtQueryValueKey(driver_key, &str, KeyValuePartialInformation, info, sizeof(buffer), &size) == STATUS_SUCCESS)
    {
        if (info->Type == REG_DWORD) return *(DWORD *)info->Data;
    }

    return default_value;
}

static const WCHAR *wcscasestr(const WCHAR *search, const WCHAR *needle)
{
    UNICODE_STRING search_str, needle_str;

    RtlInitUnicodeString(&search_str, search);
    RtlInitUnicodeString(&needle_str, needle);

    while (needle_str.Length <= search_str.Length)
    {
        UNICODE_STRING tmp;

        tmp.Buffer = search_str.Buffer;
        tmp.Length = tmp.MaximumLength = needle_str.Length;

        if (!RtlCompareUnicodeString(&tmp, &needle_str, TRUE)) return search_str.Buffer;
        search_str.Length -= sizeof(WCHAR);
        search_str.Buffer += 1;
    }

    return NULL;
}

static BOOL is_hidraw_enabled(WORD vid, WORD pid, const USAGE_AND_PAGE *usages, UINT buttons)
{
    char buffer[FIELD_OFFSET(KEY_VALUE_PARTIAL_INFORMATION, Data[1024])];
    KEY_VALUE_PARTIAL_INFORMATION *info = (KEY_VALUE_PARTIAL_INFORMATION *)buffer;
    struct device_options *device;
    WCHAR vidpid[MAX_PATH], *tmp, value[1024];
    BOOL prefer_hidraw = FALSE;
    UNICODE_STRING str;
    SIZE_T len;
    DWORD size;

    if (options.disable_hidraw) return FALSE;

    if (!RtlQueryEnvironmentVariable(NULL, L"PROTON_DISABLE_HIDRAW", 21, value, ARRAY_SIZE(value) - 1, &len))
    {
        value[len] = 0;
        if (!wcscmp(value, L"1")) return FALSE;
        swprintf(vidpid, ARRAY_SIZE(vidpid), L"0x%04X/0x%04X", vid, pid);
        if (wcscasestr(value, vidpid)) return FALSE;
    }

    LIST_FOR_EACH_ENTRY(device, &options.devices, struct device_options, entry)
    {
        if (device->vid != vid) continue;
        if (device->pid != -1 && device->pid != pid) continue;
        if (device->hidraw == -1) continue;
        return !!device->hidraw;
    }

    if (usages->UsagePage == HID_USAGE_PAGE_DIGITIZER)
    {
        WARN("Ignoring unsupported %04X:%04X hidraw touchscreen\n", vid, pid);
        return FALSE;
    }

    if (!RtlQueryEnvironmentVariable(NULL, L"PROTON_ENABLE_HIDRAW", 20, value, ARRAY_SIZE(value) - 1, &len))
    {
        value[len] = 0;
        if (!wcscmp(value, L"1")) return TRUE;
        swprintf(vidpid, ARRAY_SIZE(vidpid), L"0x%04X/0x%04X", vid, pid);
        if (wcscasestr(value, vidpid)) return TRUE;
    }

    if (usages->UsagePage == HID_USAGE_PAGE_DIGITIZER)
    {
        WARN("Ignoring unsupported %04X:%04X hidraw touchscreen\n", vid, pid);
        return FALSE;
    }
    if (usages->UsagePage != HID_USAGE_PAGE_GENERIC) return TRUE;
    if (usages->Usage == HID_USAGE_GENERIC_MOUSE || usages->Usage == HID_USAGE_GENERIC_KEYBOARD)
    {
        WARN("Ignoring unsupported %04X:%04X hidraw mouse/keyboard\n", vid, pid);
        return FALSE;
    }
    if (usages->Usage != HID_USAGE_GENERIC_GAMEPAD && usages->Usage != HID_USAGE_GENERIC_JOYSTICK) return TRUE;

    if (options.disable_sdl && options.disable_input) prefer_hidraw = TRUE;
    if (is_dualshock4_gamepad(vid, pid)) prefer_hidraw = TRUE;
    if (is_dualsense_gamepad(vid, pid)) prefer_hidraw = TRUE;
    if (is_vitapad_gamepad(vid, pid)) prefer_hidraw = TRUE;

    switch (vid)
    {
    case 0x044f:
        if (pid == 0xb679) prefer_hidraw = TRUE; /* ThrustMaster T-Rudder */
        if (pid == 0xb687) prefer_hidraw = TRUE; /* ThrustMaster TWCS Throttle */
        if (pid == 0xb10a) prefer_hidraw = TRUE; /* ThrustMaster T.16000M Joystick */
        break;
    case 0x16d0:
        if (pid == 0x0d61) prefer_hidraw = TRUE; /* Simucube 2 Sport */
        if (pid == 0x0d60) prefer_hidraw = TRUE; /* Simucube 2 Pro */
        if (pid == 0x0d5f) prefer_hidraw = TRUE; /* Simucube 2 Ultimate */
        if (pid == 0x0d5a) prefer_hidraw = TRUE; /* Simucube 1 */
        break;
    case 0x0eb7:
        if (pid == 0x183b) prefer_hidraw = TRUE; /* Fanatec ClubSport Pedals v3 */
        if (pid == 0x1839) prefer_hidraw = TRUE; /* Fanatec ClubSport Pedals v1/v2 */
        if (pid == 0x0e03) prefer_hidraw = TRUE; /* Fanatec CSL Elite */
        if (pid == 0x0005) prefer_hidraw = TRUE; /* Fanatec CSL Elite PS4 */
        if (pid == 0x0020) prefer_hidraw = TRUE; /* Fanatec CSL DD / DD Pro / ClubSport DD */
        if (pid == 0x0001) prefer_hidraw = TRUE; /* Fanatec ClubSport V2 */
        if (pid == 0x0004) prefer_hidraw = TRUE; /* Fanatec ClubSport V2.5 */
        if (pid == 0x0006) prefer_hidraw = TRUE; /* Fanatec Podium DD1 */
        if (pid == 0x0007) prefer_hidraw = TRUE; /* Fanatec Podium DD2 */
        if (pid == 0x0011) prefer_hidraw = TRUE; /* Fanatec CSR Elite / Forza Motorsport */
        if (pid == 0xe0fe) prefer_hidraw = TRUE; /* CS-WB-DD (FW update mode) */
        break;
    case 0x231d:
        /* comes with 128 buttons in the default configuration */
        if (buttons == 128) prefer_hidraw = TRUE;
        /* if customized, less than 128 buttons may be shown, decide by PID */
        if (pid == 0x0200) prefer_hidraw = TRUE; /* VKBsim Gladiator EVO Right Grip */
        if (pid == 0x0201) prefer_hidraw = TRUE; /* VKBsim Gladiator EVO Left Grip */
        if (pid == 0x0126) prefer_hidraw = TRUE; /* VKB-Sim Space Gunfighter */
        if (pid == 0x0127) prefer_hidraw = TRUE; /* VKB-Sim Space Gunfighter L */
        break;
    case 0x3344:
        /* all VPC devices require hidraw, have variable numbers of axis/buttons, & in many cases
         * have functionally random PID. due to this, the only safe way to grab all VPC devices is
         * a catch-all on VID and exclude any hypothetical future device that wants hidraw=false */
        prefer_hidraw = TRUE;
        break;
    case 0x03eb:
        /* users may have configured button limits, usually 32/50/64 */
        if ((buttons == 32) || (buttons == 50) || (buttons == 64)) prefer_hidraw = TRUE;
        if (pid == 0x2055) prefer_hidraw = TRUE; /* ATMEL/VIRPIL/200325 VPC Throttle MT-50 CM2 */
        break;
    }

    RtlInitUnicodeString(&str, L"EnableHidraw");
    if (!NtQueryValueKey(driver_key, &str, KeyValuePartialInformation, info,
                         sizeof(buffer) - sizeof(WCHAR), &size))
    {
        UINT len = swprintf(vidpid, ARRAY_SIZE(vidpid), L"%04X:%04X", vid, pid);
        size -= FIELD_OFFSET(KEY_VALUE_PARTIAL_INFORMATION, Data[0]);
        tmp = (WCHAR *)info->Data;

        while (size >= len * sizeof(WCHAR))
        {
            if (!wcsnicmp(tmp, vidpid, len)) prefer_hidraw = TRUE;
            size -= (len + 1) * sizeof(WCHAR);
            tmp += len + 1;
        }
    }

    return prefer_hidraw;
}

static BOOL deliver_next_report(struct device_extension *ext, IRP *irp)
{
    struct hid_report *report;
    struct list *entry;
    ULONG i;

    if (!(entry = list_head(&ext->reports))) return FALSE;
    report = LIST_ENTRY(entry, struct hid_report, entry);
    list_remove(&report->entry);

    memcpy(irp->UserBuffer, report->buffer, report->length);
    irp->IoStatus.Information = report->length;
    irp->IoStatus.Status = STATUS_SUCCESS;

    if (TRACE_ON(hid))
    {
        TRACE("device %p/%#I64x input report length %lu:\n", ext->device, ext->unix_device, report->length);
        for (i = 0; i < report->length;)
        {
            char buffer[256], *buf = buffer;
            buf += sprintf(buf, "%08lx ", i);
            do { buf += sprintf(buf, " %02x", report->buffer[i]); }
            while (++i % 16 && i < report->length);
            TRACE("%s\n", buffer);
        }
    }

    RtlFreeHeap(GetProcessHeap(), 0, report);
    return TRUE;
}

/* VitaPad v.2.0.0 uses four signed stick axes and sixteen digital buttons.
 * The unreleased upstream layout differs; keep the released firmware ordering. */
static BOOL vitapad_to_dualshock4(const BYTE *input, ULONG length, BYTE sequence,
        ULONGLONG ticks, BYTE *output)
{
    static const BYTE hats[3][3] = {{7, 0, 1}, {6, 8, 2}, {5, 4, 3}};
    WORD buttons, timestamp;
    int x, y;
    unsigned int i;

    if (length != 7 || input[0] != 1) return FALSE;

    buttons = input[1] | ((WORD)input[2] << 8);
    x = !!(buttons & 0x4000) - !!(buttons & 0x8000);
    y = !!(buttons & 0x2000) - !!(buttons & 0x1000);
    timestamp = ticks * 375 / 2; /* DS4 sensor clock: 16/3 microseconds. */

    memset(output, 0, DUALSHOCK4_INPUT_REPORT_SIZE);
    output[0] = 1;
    for (i = 0; i < 4; ++i) output[1 + i] = input[3 + i] ^ 0x80;
    output[5] = ((buttons & 0x000f) << 4) | hats[y + 1][x + 1];
    output[6] = (buttons >> 4) & 0xff;
    output[7] = (sequence & 0x3f) << 2;
    output[8] = (buttons & 0x0040) ? 255 : 0;
    output[9] = (buttons & 0x0080) ? 255 : 0;
    output[10] = timestamp;
    output[11] = timestamp >> 8;
    output[24] = 0x20; /* Stationary accelerometer, +1g on Z; no gyro samples. */
    output[30] = 0x1a; /* USB power; VitaPad has no battery report. */
    output[33] = 1;
    output[34] = sequence;
    output[35] = output[39] = 0x80; /* Both DS4 touch contacts are inactive. */
    return TRUE;
}

static BOOL hidraw_fixup_input_as_dualshock4(struct device_extension *ext,
        struct hid_report *report)
{
    BYTE translated[DUALSHOCK4_INPUT_REPORT_SIZE] = {0};
    const BYTE *state;
    DWORD sensor_timestamp;
    BYTE sequence;

    if (!ext->desc.spoof_dualshock4) return TRUE;

    if (is_vitapad_gamepad(ext->desc.vid, ext->desc.pid))
    {
        if (!vitapad_to_dualshock4(report->buffer, report->length, ext->sony_input_seq++,
                GetTickCount64(), translated))
        {
            WARN("Ignoring malformed VitaPad input report, length %lu.\n", report->length);
            return FALSE;
        }
        goto done;
    }

    if (report->buffer[0] == DUALSENSE_INPUT_REPORT_USB &&
            ext->desc.bus_type == BUS_TYPE_BLUETOOTH && report->length >= 10)
    {
        /* The Bluetooth basic report already uses the DS4 control ordering,
         * but it does not carry the packet counter expected by the complete
         * DS4 input descriptor. */
        memcpy(translated, report->buffer, 10);
        translated[7] = (translated[7] & 0x03) | ((ext->sony_input_seq++ & 0x3f) << 2);
        goto done;
    }

    if (report->buffer[0] == DUALSENSE_INPUT_REPORT_USB &&
            ext->desc.bus_type != BUS_TYPE_BLUETOOTH &&
            report->length >= DUALSENSE_INPUT_REPORT_USB_SIZE)
    {
        state = report->buffer + 1;
    }
    else if (report->buffer[0] == DUALSENSE_INPUT_REPORT_BT &&
            ext->desc.bus_type == BUS_TYPE_BLUETOOTH &&
            report->length >= DUALSENSE_INPUT_REPORT_BT_SIZE)
    {
        /* Extended Bluetooth input has one transport byte before the common
         * DualSense state and four CRC bytes after it. */
        state = report->buffer + 2;
    }
    else
    {
        WARN("Ignoring unexpected DualSense input report %#x/%lu while spoofing DualShock 4.\n",
                report->buffer[0], report->length);
        return FALSE;
    }

    translated[0] = 0x01;
    memcpy(translated + 1, state, 4);                 /* sticks */
    translated[5] = state[7];                        /* face buttons and hat */
    translated[6] = state[8];                        /* shoulder and menu buttons */
    /* Over USB the DualSense counter in state[6] increments with every
     * report. In the Bluetooth report #0x31 that byte stays constant (the
     * transport sequence lives in the high nibble of byte 1 instead), and a
     * frozen DS4 counter makes some games drop held buttons, so count the
     * reports ourselves there. */
    if (ext->desc.bus_type == BUS_TYPE_BLUETOOTH) sequence = ext->sony_input_seq++;
    else sequence = state[6];
    translated[7] = (state[9] & 0x03) | ((sequence & 0x3f) << 2);
    translated[8] = state[4];                        /* left trigger */
    translated[9] = state[5];                        /* right trigger */

    /* DualSense timestamps use 1/3 microsecond units while DualShock 4 uses
     * 16/3 microsecond units. Preserve motion timing instead of publishing a
     * permanently zero DS4 sensor clock. */
    sensor_timestamp = (DWORD)state[27] | ((DWORD)state[28] << 8) |
            ((DWORD)state[29] << 16) | ((DWORD)state[30] << 24);
    sensor_timestamp /= 16;
    translated[10] = sensor_timestamp;
    translated[11] = sensor_timestamp >> 8;
    translated[12] = state[31];                      /* sensor temperature */
    memcpy(translated + 13, state + 15, 12);         /* gyro and accelerometer */

    /* Both devices use the low nibble for battery capacity. DS4 uses bit 4
     * for external power, whereas DualSense reports charging state in the
     * high nibble. A USB-spoofed device is necessarily externally powered. */
    translated[30] = min(state[52] & 0x0f, 10);
    if (ext->desc.bus_type != BUS_TYPE_BLUETOOTH || (state[52] >> 4)) translated[30] |= 0x10;

    /* The packed touch point representation is shared by both generations.
     * Publish the current DS5 contacts as one DS4 touch history sample. */
    translated[33] = 1;
    translated[34] = sequence;
    memcpy(translated + 35, state + 32, 8);

done:
    memcpy(report->buffer, translated, sizeof(translated));
    report->length = sizeof(translated);
    return TRUE;
}

/* A physical Bluetooth DualShock 4 presented with a USB DualShock 4 report
 * descriptor, of either generation. */
static BOOL is_bluetooth_dualshock4_as_usb(const struct device_extension *ext)
{
    return ext->desc.is_hidraw && ext->desc.bus_type == BUS_TYPE_BLUETOOTH && !ext->desc.spoof_dualshock4 &&
            (ext->desc.spoof_dualshock4_v1 || ext->desc.spoof_dualshock4_usb);
}

/* Bluetooth DualShock 4 input as the USB report #1. The extended Bluetooth
 * report #0x11 carries the USB payload after a two byte header, followed by a
 * fourth touch sample and a CRC; the basic report #1 sent before the controller
 * is switched to it is the start of the USB report. Layouts as in the Linux
 * hid-playstation driver and DS4Dongle (https://github.com/snipem/DS4Dongle,
 * MIT license), which bridges a Bluetooth DS4 to USB. */
static BOOL hidraw_fixup_bluetooth_dualshock4_input_as_usb(struct device_extension *ext,
        struct hid_report *report)
{
    BYTE translated[DUALSHOCK4_INPUT_REPORT_SIZE] = {0};
    BYTE touch_reports;

    if (!is_bluetooth_dualshock4_as_usb(ext))
        return TRUE;

    if (report->buffer[0] == 0x01 && report->length >= 10)
    {
        memcpy(translated, report->buffer, min(report->length, sizeof(translated)));
    }
    else if (report->buffer[0] >= DUALSHOCK4_INPUT_REPORT_BT && report->buffer[0] <= DUALSHOCK4_INPUT_REPORT_BT_AUDIO_LAST &&
            report->length >= DUALSHOCK4_INPUT_REPORT_BT_STATE_SIZE)
    {
        /* With the headset microphone enabled, the controller sends reports
         * #0x12 to #0x19, the #0x11 state followed by microphone audio, which
         * winepulse decodes. DS4Dongle saw some carry a different state
         * block, recognizable by an invalid touch report count. */
        if (report->buffer[0] != DUALSHOCK4_INPUT_REPORT_BT && report->buffer[35] > 4)
            return FALSE;
        ext->sony_ds4_mic_present = !!(report->buffer[32] & DUALSHOCK4_STATUS_MIC);
        translated[0] = 0x01;
        memcpy(translated + 1, report->buffer + 3, 32);
        touch_reports = min(report->buffer[35], 3);
        translated[33] = touch_reports;
        memcpy(translated + 34, report->buffer + 36, touch_reports * 9);
    }
    else
    {
        WARN("Ignoring unexpected Bluetooth DualShock 4 input report %#x/%lu while presenting it as USB.\n",
                report->buffer[0], report->length);
        return FALSE;
    }

    memcpy(report->buffer, translated, sizeof(translated));
    report->length = sizeof(translated);
    return TRUE;
}

/* Bluetooth DualSense input as the USB report #1. The extended Bluetooth
 * report #0x31 carries the complete USB payload after a one byte header,
 * followed by a CRC. Before the controller is switched to extended reports it
 * sends a ten byte report #1 with a different field order. The report buffer
 * must hold DUALSENSE_INPUT_REPORT_USB_SIZE bytes. */
static BOOL hidraw_fixup_bluetooth_dualsense_input_as_usb(struct device_extension *ext,
        struct hid_report *report)
{
    BYTE *buf = report->buffer;

    if (!ext->desc.spoof_dualsense_usb) return TRUE;

    if (buf[0] == DUALSENSE_INPUT_REPORT_BT &&
            report->length >= 2 + DUALSENSE_INPUT_REPORT_USB_SIZE - 1)
    {
        /* Payload type 2 carries microphone audio instead of controller state. */
        if ((buf[1] & 0x0f) == 0x02) return FALSE;
        memmove(buf + 1, buf + 2, DUALSENSE_INPUT_REPORT_USB_SIZE - 1);
        buf[0] = DUALSENSE_INPUT_REPORT_USB;
        /* The counter byte is constant over Bluetooth; a wired DualSense
         * increments it with every report. */
        buf[7] = ext->sony_input_seq++;
        report->length = DUALSENSE_INPUT_REPORT_USB_SIZE;
        return TRUE;
    }

    if (buf[0] == DUALSENSE_INPUT_REPORT_USB && report->length >= 10 &&
            report->length < DUALSENSE_INPUT_REPORT_USB_SIZE)
    {
        BYTE basic[10];

        /* Basic: id, LX, LY, RX, RY, Buttons[3], L2, R2.
         * USB:   id, LX, LY, RX, RY, L2, R2, Counter, Buttons[4], ... */
        memcpy(basic, buf, sizeof(basic));
        memset(buf, 0, DUALSENSE_INPUT_REPORT_USB_SIZE);
        buf[0] = DUALSENSE_INPUT_REPORT_USB;
        memcpy(buf + 1, basic + 1, 4);
        buf[5] = basic[8];
        buf[6] = basic[9];
        buf[7] = ext->sony_input_seq++;
        memcpy(buf + 8, basic + 5, 3);
        /* Mark both touch points as inactive. */
        buf[33] = 0x80;
        buf[37] = 0x80;
        report->length = DUALSENSE_INPUT_REPORT_USB_SIZE;
        return TRUE;
    }

    return FALSE;
}

static void sony_bt_flush_output(DEVICE_OBJECT *device, struct device_extension *ext, BOOL force);
static void sony_ds4_bt_flush_output(DEVICE_OBJECT *device, struct device_extension *ext, BOOL force);

static void process_hid_report(DEVICE_OBJECT *device, BYTE *report_buf, DWORD report_len)
{
    struct device_extension *ext = (struct device_extension *)device->DeviceExtension;
    BOOL translate = ext->desc.spoof_dualshock4 || ext->desc.spoof_dualshock4_v1 ||
            ext->desc.spoof_dualsense_usb || ext->desc.spoof_dualshock4_usb;
    struct hid_report *report, *last_report;
    ULONG size;
    IRP *irp;

    TRACE("device %p report_buf %p (%#x), report_len %#lx\n", device, report_buf, *report_buf, report_len);

    RtlEnterCriticalSection(&ext->cs);

    if (ext->state != DEVICE_STATE_STARTED)
    {
        RtlLeaveCriticalSection(&ext->cs);
        return;
    }

    /* Input reports arrive every few milliseconds, send queued output. */
    if (ext->desc.spoof_dualsense_usb) sony_bt_flush_output(device, ext, FALSE);
    if (is_bluetooth_dualshock4_as_usb(ext)) sony_ds4_bt_flush_output(device, ext, FALSE);

    /* Spoofed reports only match the DS4 descriptor once translated, so
     * their declared report is looked up after the translation below. */
    if (translate) last_report = NULL;
    else if (!ext->collection_desc.ReportIDs[0].ReportID) last_report = ext->last_reports[0];
    else last_report = ext->last_reports[report_buf[0]];
    if (!last_report && !translate)
    {
        WARN("Ignoring report with unexpected id %#x\n", *report_buf);
        RtlLeaveCriticalSection(&ext->cs);
        return;
    }

    /* Devices may send more data than their report declares, but the cached report
     * and hidclass.sys buffers are only sized to hold the declared size. */
    if (last_report && report_len > last_report->length)
    {
        WARN("overlong report %#x length %lu truncated to declared length %lu\n", *report_buf, report_len, last_report->length);
        report_len = last_report->length;
    }

    size = offsetof(struct hid_report, buffer[max(report_len, translate ?
            max(DUALSHOCK4_INPUT_REPORT_SIZE, DUALSENSE_INPUT_REPORT_USB_SIZE) : 0)]);
    if (!(report = RtlAllocateHeap(GetProcessHeap(), 0, size)))
    {
        RtlLeaveCriticalSection(&ext->cs);
        return;
    }
    memcpy(report->buffer, report_buf, report_len);
    report->length = report_len;

    /* Preserve the complete DualSense state before the generic Bluetooth
     * compatibility fixup reduces extended reports to their ten-byte form. */
    if (!hidraw_fixup_input_as_dualshock4(ext, report))
    {
        RtlLeaveCriticalSection(&ext->cs);
        RtlFreeHeap(GetProcessHeap(), 0, report);
        return;
    }
    if (!hidraw_fixup_bluetooth_dualshock4_input_as_usb(ext, report))
    {
        RtlLeaveCriticalSection(&ext->cs);
        RtlFreeHeap(GetProcessHeap(), 0, report);
        return;
    }
    if (!hidraw_fixup_bluetooth_dualsense_input_as_usb(ext, report))
    {
        RtlLeaveCriticalSection(&ext->cs);
        RtlFreeHeap(GetProcessHeap(), 0, report);
        return;
    }

    if (translate)
    {
        if (!ext->collection_desc.ReportIDs[0].ReportID) last_report = ext->last_reports[0];
        else last_report = ext->last_reports[report->buffer[0]];
        if (!last_report)
        {
            WARN("Ignoring report with unexpected id %#x\n", report->buffer[0]);
            RtlLeaveCriticalSection(&ext->cs);
            RtlFreeHeap(GetProcessHeap(), 0, report);
            return;
        }
        report->length = min(report->length, last_report->length);
    }

    if (ext->report_fixups & HIDRAW_FIXUP_DUALSHOCK_BT)
    {
        /* As described in the Linux kernel driver, when connected over bluetooth, DS4 controllers
         * start sending input through report #17 as soon as they receive a feature report #2, which
         * the kernel sends anyway for calibration.
         *
         * Input report #17 is the same as the default input report #1, with additional gyro data and
         * two additional bytes in front, but is only described as vendor specific in the report descriptor,
         * and applications aren't expecting it.
         *
         * We have to translate it to input report #1, like native driver does.
         */
        if (report->buffer[0] == 0x11 && report->length >= 12)
        {
            memmove(report->buffer, report->buffer + 2, 10);
            report->buffer[0] = 1; /* fake report #1 */
            report->length = 10;
        }
    }

    if (ext->report_fixups & HIDRAW_FIXUP_DUALSENSE_BT)
    {
        /* The behavior of DualSense is very similar to DS4 described above with a few exceptions.
         *
         * The report number #41 is used for the extended bluetooth input report. The report comes
         * with only one extra byte in front and the format is not exactly the same as the one used
         * for the report #1 so we need to shuffle a few bytes around.
         *
         * Basic #1 report:
         *   X  Y  Z  RZ  Buttons[3]  TriggerLeft  TriggerRight
         *
         * Extended #41 report:
         *   Prefix X  Y  Z  Rz  TriggerLeft  TriggerRight  Counter  Buttons[3] ...
         */
        if (report->buffer[0] == 0x31 && report->length >= 12)
        {
            BYTE trigger[2];

            memmove(report->buffer, report->buffer + 1, 11);
            report->buffer[0] = 1; /* fake report #1 */
            report->length = 10;

            trigger[0] = report->buffer[5]; /* TriggerLeft*/
            trigger[1] = report->buffer[6]; /* TriggerRight */

            report->buffer[5] = report->buffer[8];  /* Buttons[0] */
            report->buffer[6] = report->buffer[9];  /* Buttons[1] */
            report->buffer[7] = report->buffer[10]; /* Buttons[2] */
            report->buffer[8] = trigger[0]; /* TriggerLeft */
            report->buffer[9] = trigger[1]; /* TirggerRight */
        }
    }

    if (sony_controls_became_active(ext, report_buf, report_len))
        sony_active_controller_publish(ext);

    list_add_tail(&ext->reports, &report->entry);

    if (translate)
        memcpy(last_report->buffer, report->buffer, report->length);
    else
        memcpy(last_report->buffer, report_buf, report_len);

    if ((irp = pop_pending_read(ext)))
    {
        deliver_next_report(ext, irp);
        IoCompleteRequest(irp, IO_NO_INCREMENT);
    }
    RtlLeaveCriticalSection(&ext->cs);
}

static NTSTATUS handle_IRP_MN_QUERY_DEVICE_RELATIONS(IRP *irp)
{
    NTSTATUS status = irp->IoStatus.Status;
    IO_STACK_LOCATION *irpsp = IoGetCurrentIrpStackLocation( irp );

    TRACE("IRP_MN_QUERY_DEVICE_RELATIONS\n");
    switch (irpsp->Parameters.QueryDeviceRelations.Type)
    {
        case EjectionRelations:
        case RemovalRelations:
        case TargetDeviceRelation:
        case PowerRelations:
            FIXME("Unhandled Device Relation %x\n",irpsp->Parameters.QueryDeviceRelations.Type);
            break;
        case BusRelations:
            status = build_device_relations((DEVICE_RELATIONS**)&irp->IoStatus.Information);
            break;
        default:
            FIXME("Unknown Device Relation %x\n",irpsp->Parameters.QueryDeviceRelations.Type);
            break;
    }

    return status;
}

static NTSTATUS handle_IRP_MN_QUERY_ID(DEVICE_OBJECT *device, IRP *irp)
{
    NTSTATUS status = irp->IoStatus.Status;
    IO_STACK_LOCATION *irpsp = IoGetCurrentIrpStackLocation( irp );
    BUS_QUERY_ID_TYPE type = irpsp->Parameters.QueryId.IdType;

    TRACE("(%p, %p)\n", device, irp);

    switch (type)
    {
        case BusQueryHardwareIDs:
            TRACE("BusQueryHardwareIDs\n");
            irp->IoStatus.Information = (ULONG_PTR)get_hardware_ids(device);
            break;
        case BusQueryCompatibleIDs:
            TRACE("BusQueryCompatibleIDs\n");
            irp->IoStatus.Information = (ULONG_PTR)get_compatible_ids(device);
            break;
        case BusQueryDeviceID:
            TRACE("BusQueryDeviceID\n");
            irp->IoStatus.Information = (ULONG_PTR)get_device_id(device);
            break;
        case BusQueryInstanceID:
            TRACE("BusQueryInstanceID\n");
            irp->IoStatus.Information = (ULONG_PTR)get_instance_id(device);
            break;
        case BusQueryContainerID:
            TRACE("BusQueryContainerID\n");
            irp->IoStatus.Information = (ULONG_PTR)get_container_id(device);
            break;
        default:
            WARN("Unhandled type %08x\n", type);
            return status;
    }

    status = irp->IoStatus.Information ? STATUS_SUCCESS : STATUS_NO_MEMORY;
    return status;
}

static NTSTATUS handle_IRP_MN_QUERY_DEVICE_TEXT(DEVICE_OBJECT *device, IRP *irp)
{
    IO_STACK_LOCATION *irpsp = IoGetCurrentIrpStackLocation( irp );
    DEVICE_TEXT_TYPE type = irpsp->Parameters.QueryDeviceText.DeviceTextType;
    NTSTATUS status = irp->IoStatus.Status;

    TRACE("(%p, %p)\n", device, irp);

    switch (type)
    {
        case DeviceTextDescription:
            TRACE("DeviceTextDescription.\n");
            irp->IoStatus.Information = (ULONG_PTR)get_device_text(device);
            break;

        default:
            WARN("Unhandled type %08x.\n", type);
            return status;
    }

    status = irp->IoStatus.Information ? STATUS_SUCCESS : STATUS_NO_MEMORY;
    return status;
}

static void mouse_device_create(void)
{
    struct device_create_params params = {{0}};

    if (winebus_call(mouse_create, &params)) return;
    mouse_obj = bus_create_hid_device(&params.desc, params.device);
    IoInvalidateDeviceRelations(bus_pdo, BusRelations);
}

static void keyboard_device_create(void)
{
    struct device_create_params params = {{0}};

    if (winebus_call(keyboard_create, &params)) return;
    keyboard_obj = bus_create_hid_device(&params.desc, params.device);
    IoInvalidateDeviceRelations(bus_pdo, BusRelations);
}

static NTSTATUS get_device_descriptors(UINT64 unix_device, BYTE **report_desc, UINT *report_desc_length,
                                       HIDP_DEVICE_DESC *device_desc)
{
    struct device_descriptor_params params =
    {
        .device = unix_device,
        .out_length = report_desc_length,
    };
    NTSTATUS status;

    status = winebus_call(device_get_report_descriptor, &params);
    if (status != STATUS_SUCCESS && status != STATUS_BUFFER_TOO_SMALL)
    {
        ERR("Failed to get device %#I64x report descriptor, status %#lx\n", unix_device, status);
        return status;
    }

    if (!(params.buffer = RtlAllocateHeap(GetProcessHeap(), 0, *report_desc_length)))
        return STATUS_NO_MEMORY;
    params.length = *report_desc_length;

    if ((status = winebus_call(device_get_report_descriptor, &params)))
    {
        ERR("Failed to get device %#I64x report descriptor, status %#lx\n", unix_device, status);
        RtlFreeHeap(GetProcessHeap(), 0, params.buffer);
        return status;
    }

    params.length = *report_desc_length;
    status = HidP_GetCollectionDescription(params.buffer, params.length, PagedPool, device_desc);
    if (status != HIDP_STATUS_SUCCESS)
    {
        ERR("Failed to get device %#I64x report descriptor, status %#lx\n", unix_device, status);
        RtlFreeHeap(GetProcessHeap(), 0, params.buffer);
        return status;
    }

    *report_desc = params.buffer;
    return STATUS_SUCCESS;
}

static NTSTATUS get_windows_device_descriptors(struct device_extension *ext, BYTE **report_desc,
        UINT *report_desc_length, HIDP_DEVICE_DESC *device_desc)
{
    const BYTE *spoofed_report_desc;
    const char *generation;
    NTSTATUS status;

    if (ext->desc.spoof_dualshock4_v1)
    {
        spoofed_report_desc = dualshock4_v1_report_descriptor;
        *report_desc_length = sizeof(dualshock4_v1_report_descriptor);
        generation = "DualShock 4 v1";
    }
    else if (ext->desc.spoof_dualshock4)
    {
        spoofed_report_desc = dualshock4_v2_report_descriptor;
        *report_desc_length = sizeof(dualshock4_v2_report_descriptor);
        generation = "DualShock 4 v2";
    }
    else if (ext->desc.spoof_dualshock4_usb && ext->desc.pid == 0x05c4)
    {
        spoofed_report_desc = dualshock4_v1_report_descriptor;
        *report_desc_length = sizeof(dualshock4_v1_report_descriptor);
        generation = "DualShock 4 v1 USB";
    }
    else if (ext->desc.spoof_dualshock4_usb)
    {
        spoofed_report_desc = dualshock4_v2_report_descriptor;
        *report_desc_length = sizeof(dualshock4_v2_report_descriptor);
        generation = "DualShock 4 v2 USB";
    }
    else if (ext->desc.spoof_dualsense_usb && ext->desc.pid == 0x0df2 && !ext->desc.spoof_dualsense)
    {
        spoofed_report_desc = dualsense_edge_usb_report_descriptor;
        *report_desc_length = sizeof(dualsense_edge_usb_report_descriptor);
        generation = "DualSense Edge USB";
    }
    else if (ext->desc.spoof_dualsense_usb)
    {
        spoofed_report_desc = dualsense_usb_report_descriptor;
        *report_desc_length = sizeof(dualsense_usb_report_descriptor);
        generation = "DualSense USB";
    }
    else
        return get_device_descriptors(ext->unix_device, report_desc, report_desc_length, device_desc);

    if (!(*report_desc = RtlAllocateHeap(GetProcessHeap(), 0, *report_desc_length)))
        return STATUS_NO_MEMORY;
    memcpy(*report_desc, spoofed_report_desc, *report_desc_length);

    status = HidP_GetCollectionDescription(*report_desc, *report_desc_length, PagedPool, device_desc);
    if (status != HIDP_STATUS_SUCCESS)
    {
        ERR("Failed to parse spoofed DualShock 4 report descriptor, status %#lx\n", status);
        RtlFreeHeap(GetProcessHeap(), 0, *report_desc);
        *report_desc = NULL;
        return status;
    }

    TRACE("Using %s report descriptor for physical Sony device %04x:%04x.\n",
            generation, ext->desc.vid, ext->desc.pid);
    return STATUS_SUCCESS;
}

static USAGE_AND_PAGE get_device_usages(UINT64 unix_device, UINT *buttons)
{
    HIDP_DEVICE_DESC device_desc;
    USAGE_AND_PAGE usages = {0};
    UINT i, count = 0, report_desc_length;
    HIDP_BUTTON_CAPS *button_caps;
    BYTE *report_desc;
    NTSTATUS status;
    HIDP_CAPS caps;

    if (!(status = get_device_descriptors(unix_device, &report_desc, &report_desc_length, &device_desc)))
    {
        PHIDP_PREPARSED_DATA preparsed = device_desc.CollectionDesc[0].PreparsedData;
        usages.UsagePage = device_desc.CollectionDesc[0].UsagePage;
        usages.Usage = device_desc.CollectionDesc[0].Usage;

        if ((status = HidP_GetCaps(preparsed, &caps)) == HIDP_STATUS_SUCCESS &&
            (button_caps = malloc(sizeof(*button_caps) * caps.NumberInputButtonCaps)))
        {
            status = HidP_GetButtonCaps(HidP_Input, button_caps, &caps.NumberInputButtonCaps, preparsed);
            if (status != HIDP_STATUS_SUCCESS) WARN("HidP_GetButtonCaps returned %#lx\n", status);
            else for (i = 0; i < caps.NumberInputButtonCaps; i++)
            {
                if (button_caps[i].UsagePage != HID_USAGE_PAGE_BUTTON) continue;
                if (button_caps[i].IsRange) count = max(count, button_caps[i].Range.UsageMax);
                else count = max(count, button_caps[i].NotRange.Usage);
            }
            free(button_caps);
        }

        HidP_FreeCollectionDescription(&device_desc);
        RtlFreeHeap(GetProcessHeap(), 0, report_desc);
    }

    *buttons = count;
    return usages;
}

static DWORD bus_count;
static HANDLE bus_thread[16];

struct bus_main_params
{
    const WCHAR *name;

    void *init_args;
    HANDLE init_done;
    NTSTATUS *init_status;
    unsigned int init_code;
    unsigned int wait_code;
    struct bus_event *bus_event;
};

static DWORD CALLBACK bus_main_thread(void *args)
{
    struct bus_main_params bus = *(struct bus_main_params *)args;
    DEVICE_OBJECT *device;
    NTSTATUS status;

    TRACE("%s main loop starting\n", debugstr_w(bus.name));
    status = winebus_call(bus.init_code, bus.init_args);
    *bus.init_status = status;
    SetEvent(bus.init_done);
    TRACE("%s main loop started\n", debugstr_w(bus.name));

    bus.bus_event->type = BUS_EVENT_TYPE_NONE;
    if (status) WARN("%s bus init returned status %#lx\n", debugstr_w(bus.name), status);
    else while ((status = winebus_call(bus.wait_code, bus.bus_event)) == STATUS_PENDING)
    {
        struct bus_event *event = bus.bus_event;
        switch (event->type)
        {
        case BUS_EVENT_TYPE_NONE: break;
        case BUS_EVENT_TYPE_DEVICE_REMOVED:
            RtlEnterCriticalSection(&device_list_cs);
            device = bus_find_unix_device(event->device);
            if (!device) WARN("could not find device for %s bus device %#I64x\n", debugstr_w(bus.name), event->device);
            else bus_unlink_hid_device(device);
            RtlLeaveCriticalSection(&device_list_cs);
            IoInvalidateDeviceRelations(bus_pdo, BusRelations);
            break;
        case BUS_EVENT_TYPE_DEVICE_CREATED:
        {
            struct device_desc desc = event->device_created.desc;
            USAGE_AND_PAGE usages;
            UINT buttons;
            BOOL hidraw_enabled;

            usages = get_device_usages(event->device, &buttons);
            hidraw_enabled = is_hidraw_enabled(desc.vid, desc.pid, &usages, buttons);
            if (desc.is_hidraw && !hidraw_enabled)
            {
                struct device_remove_params params = {.device = event->device};
                WARN("ignoring %shidraw device %04x:%04x with usages %04x:%04x\n", desc.is_hidraw ? "" : "non-",
                     desc.vid, desc.pid, usages.UsagePage, usages.Usage);
                winebus_call(device_remove, &params);
                break;
            }
            else if (desc.is_hidraw && hidraw_enabled)
            {
                RtlEnterCriticalSection(&device_list_cs);
                if (is_dualsense_gamepad(desc.vid, desc.pid))
                    bus_unlink_devices_from_identity(&event->device_created.desc, &usages);
                else if ((device = bus_find_device_from_vid_pid(FALSE, &event->device_created.desc, &usages)))
                    bus_unlink_hid_device(device);
                device = bus_create_hid_device(&event->device_created.desc, event->device);
                RtlLeaveCriticalSection(&device_list_cs);
                if (device && is_dualsense_gamepad(desc.vid, desc.pid))
                    hidraw_enable_dualsense_usb_haptics(device);
            }
            else /* desc.is_hidraw == FALSE */
            {
                RtlEnterCriticalSection(&device_list_cs);
                /* hidraw takes DualSense pads, unless it is disabled for them */
                if (hidraw_enabled && is_dualsense_gamepad(desc.vid, desc.pid)) device = NULL;
                else if (hidraw_enabled && bus_find_device_from_vid_pid(TRUE, &event->device_created.desc, &usages)) device = NULL;
                else device = bus_create_hid_device(&event->device_created.desc, event->device);
                RtlLeaveCriticalSection(&device_list_cs);
            }


            if (device)
                TRACE("creating %shidraw device %04x:%04x with usages %04x:%04x\n", desc.is_hidraw ? "" : "non-",
                      desc.vid, desc.pid, usages.UsagePage, usages.Usage);

            if (device) IoInvalidateDeviceRelations(bus_pdo, BusRelations);
            else
            {
                struct device_remove_params params = {.device = event->device};
                WARN("failed to create device for %s bus device %#I64x\n", debugstr_w(bus.name), event->device);
                winebus_call(device_remove, &params);
            }
            break;
        }
        case BUS_EVENT_TYPE_INPUT_REPORT:
            RtlEnterCriticalSection(&device_list_cs);
            device = bus_find_unix_device(event->device);
            if (!device) WARN("could not find device for %s bus device %#I64x\n", debugstr_w(bus.name), event->device);
            else process_hid_report(device, event->input_report.buffer, event->input_report.length);
            RtlLeaveCriticalSection(&device_list_cs);
            break;
        }
    }

    if (status) WARN("%s bus wait returned status %#lx\n", debugstr_w(bus.name), status);
    else TRACE("%s main loop exited\n", debugstr_w(bus.name));
    RtlFreeHeap(GetProcessHeap(), 0, bus.bus_event);
    return status;
}

static NTSTATUS bus_main_thread_start(struct bus_main_params *bus)
{
    DWORD i = bus_count++, max_size;
    NTSTATUS status;

    if (!(bus->init_done = CreateEventW(NULL, FALSE, FALSE, NULL)))
    {
        ERR("failed to create %s bus init done event.\n", debugstr_w(bus->name));
        bus_count--;
        return STATUS_UNSUCCESSFUL;
    }

    max_size = offsetof(struct bus_event, input_report.buffer[0x10000]);
    if (!(bus->bus_event = RtlAllocateHeap(GetProcessHeap(), 0, max_size)))
    {
        ERR("failed to allocate %s bus event.\n", debugstr_w(bus->name));
        CloseHandle(bus->init_done);
        bus_count--;
        return STATUS_UNSUCCESSFUL;
    }

    bus->init_status = &status;
    if (!(bus_thread[i] = CreateThread(NULL, 0, bus_main_thread, bus, 0, NULL)))
    {
        ERR("failed to create %s bus thread.\n", debugstr_w(bus->name));
        CloseHandle(bus->init_done);
        bus_count--;
        return STATUS_UNSUCCESSFUL;
    }

    WaitForSingleObject(bus->init_done, INFINITE);
    CloseHandle(bus->init_done);
    return status;
}

static void sdl_bus_free_mappings(struct bus_options *options)
{
    DWORD count = options->mappings_count;
    char **mappings = options->mappings;

    while (count) RtlFreeHeap(GetProcessHeap(), 0, mappings[--count]);
    RtlFreeHeap(GetProcessHeap(), 0, mappings);
}

static void sdl_bus_load_mappings(struct bus_options *options)
{
    ULONG idx = 0, len, count = 0, capacity, info_size, info_max_size;
    UNICODE_STRING path = RTL_CONSTANT_STRING(L"map");
    KEY_VALUE_FULL_INFORMATION *info;
    OBJECT_ATTRIBUTES attr = {0};
    char **mappings = NULL;
    NTSTATUS status;
    HANDLE key;

    options->mappings_count = 0;
    options->mappings = NULL;

    InitializeObjectAttributes(&attr, &path, OBJ_CASE_INSENSITIVE | OBJ_KERNEL_HANDLE, driver_key, NULL);
    status = NtOpenKey(&key, KEY_ALL_ACCESS, &attr);
    if (status) return;

    capacity = 1024;
    mappings = RtlAllocateHeap(GetProcessHeap(), 0, capacity * sizeof(*mappings));
    info_max_size = offsetof(KEY_VALUE_FULL_INFORMATION, Name) + 512;
    info = RtlAllocateHeap(GetProcessHeap(), 0, info_max_size);

    while (!status && info && mappings)
    {
        status = NtEnumerateValueKey(key, idx, KeyValueFullInformation, info, info_max_size, &info_size);
        while (status == STATUS_BUFFER_OVERFLOW)
        {
            info_max_size = info_size;
            if (!(info = RtlReAllocateHeap(GetProcessHeap(), 0, info, info_max_size))) break;
            status = NtEnumerateValueKey(key, idx, KeyValueFullInformation, info, info_max_size, &info_size);
        }

        if (status == STATUS_NO_MORE_ENTRIES)
        {
            options->mappings_count = count;
            options->mappings = mappings;
            goto done;
        }

        idx++;
        if (status) break;
        if (info->Type != REG_SZ) continue;

        RtlUnicodeToMultiByteSize(&len, (WCHAR *)((char *)info + info->DataOffset), info_size - info->DataOffset);
        if (!len) continue;

        if (!(mappings[count++] = RtlAllocateHeap(GetProcessHeap(), 0, len + 1))) break;
        if (count > capacity)
        {
            capacity = capacity * 3 / 2;
            if (!(mappings = RtlReAllocateHeap(GetProcessHeap(), 0, mappings, capacity * sizeof(*mappings))))
                break;
        }

        RtlUnicodeToMultiByteN(mappings[count], len, NULL, (WCHAR *)((char *)info + info->DataOffset),
                               info_size - info->DataOffset);
        if (mappings[len - 1]) mappings[len] = 0;
    }

    if (mappings) while (count) RtlFreeHeap(GetProcessHeap(), 0, mappings[--count]);
    RtlFreeHeap(GetProcessHeap(), 0, mappings);

done:
    RtlFreeHeap(GetProcessHeap(), 0, info);
    NtClose(key);
}

static struct device_options *add_device_options(UINT vid, UINT pid)
{
    struct device_options *device, *next;

    LIST_FOR_EACH_ENTRY(device, &options.devices, struct device_options, entry)
        if (device->vid == vid && device->pid == pid) return device;

    if (!(device = calloc(1, sizeof(*device)))) return NULL;
    device->vid = vid;
    device->pid = pid;
    device->hidraw = -1;

    LIST_FOR_EACH_ENTRY(next, &options.devices, struct device_options, entry)
        if (next->vid > vid || (next->vid == vid && next->pid > pid)) break;
    list_add_before(&next->entry, &device->entry);

    return device;
}

static void load_device_options(void)
{
    char buffer[FIELD_OFFSET(KEY_VALUE_PARTIAL_INFORMATION, Data[1024])];
    KEY_VALUE_PARTIAL_INFORMATION *info = (KEY_VALUE_PARTIAL_INFORMATION *)buffer;
    UNICODE_STRING path = RTL_CONSTANT_STRING(L"Devices");
    ULONG idx = 0, size, name_max_size;
    OBJECT_ATTRIBUTES attr = {0};
    KEY_NAME_INFORMATION *name;
    WCHAR name_buffer[32];
    HANDLE key, subkey;
    NTSTATUS status;

    /* @@ Wine registry key: HKLM\System\CurrentControlSet\Services\WineBus\Devices */
    InitializeObjectAttributes(&attr, &path, OBJ_CASE_INSENSITIVE | OBJ_KERNEL_HANDLE, driver_key, NULL);
    status = NtOpenKey(&key, KEY_ALL_ACCESS, &attr);
    if (status) return;

    name_max_size = offsetof(KEY_NAME_INFORMATION, Name) + 512;
    name = RtlAllocateHeap(GetProcessHeap(), 0, name_max_size);

    while (!status && name)
    {
        static const UNICODE_STRING hidraw = RTL_CONSTANT_STRING(L"Hidraw");
        static const UNICODE_STRING backslash = RTL_CONSTANT_STRING(L"\\");
        struct device_options *device;
        UNICODE_STRING name_str;
        UINT vid, pid;
        USHORT pos;
        int ret;

        status = NtEnumerateKey(key, idx, KeyNameInformation, name, name_max_size, &size);
        while (status == STATUS_BUFFER_OVERFLOW)
        {
            name_max_size = size;
            if (!(name = RtlReAllocateHeap(GetProcessHeap(), 0, name, name_max_size))) break;
            status = NtEnumerateKey(key, idx, KeyNameInformation, name, name_max_size, &size);
        }
        if (status == STATUS_NO_MORE_ENTRIES) break;
        idx++;

        /* @@ Wine registry key: HKLM\System\CurrentControlSet\Services\WineBus\Devices\<VID[/PID]> */
        name_str.Buffer = name->Name;
        name_str.Length = name->NameLength;
        InitializeObjectAttributes(&attr, &name_str, OBJ_CASE_INSENSITIVE | OBJ_KERNEL_HANDLE, 0, NULL);
        if (NtOpenKey(&subkey, KEY_ALL_ACCESS, &attr)) continue;

        if (!RtlFindCharInUnicodeString(1, &name_str, &backslash, &pos)) pos += sizeof(WCHAR);
        if (name->NameLength - pos >= sizeof(name_buffer)) continue;

        memcpy(name_buffer, name->Name + pos / sizeof(WCHAR), name->NameLength - pos);
        name_buffer[(name->NameLength - pos) / sizeof(WCHAR)] = 0;

        if ((ret = swscanf(name_buffer, L"%04x/%04x", &vid, &pid)) < 1) continue;
        if (!(device = add_device_options(vid, ret == 1 ? -1 : pid))) continue;

        if (!NtQueryValueKey(subkey, &hidraw, KeyValuePartialInformation, info, sizeof(buffer), &size) && info->Type == REG_DWORD)
            device->hidraw = *(DWORD *)info->Data;
        if (device->hidraw != -1) TRACE("- %04x/%04x: %sabling hidraw\n", device->vid, device->pid, device->hidraw ? "en" : "dis");

        NtClose(subkey);
    }

    RtlFreeHeap(GetProcessHeap(), 0, name);
    NtClose(key);
}

static void bus_options_init(void)
{
    options.disable_sdl = !check_bus_option(L"Enable SDL", 1);
    if (options.disable_sdl) TRACE("SDL devices disabled in registry\n");
    options.disable_hidraw = check_bus_option(L"DisableHidraw", 0);
    if (options.disable_hidraw) TRACE("UDEV hidraw devices disabled in registry\n");
    options.disable_input = check_bus_option(L"DisableInput", 0);
    if (options.disable_input) TRACE("UDEV input devices disabled in registry\n");
    options.disable_udevd = check_bus_option(L"DisableUdevd", 0);
    if (options.disable_udevd) TRACE("UDEV udevd use disabled in registry\n");

    if (!options.disable_sdl)
    {
        options.split_controllers = check_bus_option(L"Split Controllers", 0);
        if (options.split_controllers) TRACE("SDL controller splitting enabled\n");
        options.map_controllers = check_bus_option(L"Map Controllers", 1);
        if (!options.map_controllers) TRACE("SDL controller to XInput HID gamepad mapping disabled\n");
        sdl_bus_load_mappings(&options);
    }

    load_device_options();
}

static void bus_options_cleanup(void)
{
    struct device_options *device, *next;

    if (!options.disable_sdl) sdl_bus_free_mappings(&options);

    LIST_FOR_EACH_ENTRY_SAFE(device, next, &options.devices, struct device_options, entry)
    {
        list_remove(&device->entry);
        free(device);
    }

    memset(&options, 0, sizeof(options));
    list_init(&options.devices);
}

static NTSTATUS sdl_driver_init(void)
{
    struct bus_main_params bus =
    {
        .name = L"SDL",
        .init_args = &options,
        .init_code = sdl_init,
        .wait_code = sdl_wait,
    };
    if (options.disable_sdl) return STATUS_NOT_SUPPORTED;
    return bus_main_thread_start(&bus);
}

static NTSTATUS udev_driver_init(void)
{
    struct bus_main_params bus =
    {
        .name = L"UDEV",
        .init_args = &options,
        .init_code = udev_init,
        .wait_code = udev_wait,
    };
    return bus_main_thread_start(&bus);
}

static NTSTATUS iohid_driver_init(void)
{
    struct bus_main_params bus =
    {
        .name = L"IOHID",
        .init_args = &options,
        .init_code = iohid_init,
        .wait_code = iohid_wait,
    };
    if (options.disable_hidraw) return STATUS_SUCCESS;
    return bus_main_thread_start(&bus);
}

static NTSTATUS fdo_pnp_dispatch(DEVICE_OBJECT *device, IRP *irp)
{
    IO_STACK_LOCATION *irpsp = IoGetCurrentIrpStackLocation(irp);
    NTSTATUS ret;

    switch (irpsp->MinorFunction)
    {
    case IRP_MN_QUERY_DEVICE_RELATIONS:
        irp->IoStatus.Status = handle_IRP_MN_QUERY_DEVICE_RELATIONS(irp);
        break;
    case IRP_MN_START_DEVICE:
        bus_options_init();

        mouse_device_create();
        keyboard_device_create();

        udev_driver_init();
        sdl_driver_init();
        iohid_driver_init();

        irp->IoStatus.Status = STATUS_SUCCESS;
        break;
    case IRP_MN_SURPRISE_REMOVAL:
        irp->IoStatus.Status = STATUS_SUCCESS;
        break;
    case IRP_MN_REMOVE_DEVICE:
        winebus_call(sdl_stop, NULL);
        winebus_call(udev_stop, NULL);
        winebus_call(iohid_stop, NULL);

        WaitForMultipleObjects(bus_count, bus_thread, TRUE, INFINITE);
        while (bus_count--) CloseHandle(bus_thread[bus_count]);

        irp->IoStatus.Status = STATUS_SUCCESS;
        IoSkipCurrentIrpStackLocation(irp);
        ret = IoCallDriver(bus_pdo, irp);
        IoDetachDevice(bus_pdo);
        IoDeleteDevice(device);

        bus_options_cleanup();
        return ret;
    case IRP_MN_QUERY_ID:
        break;
    default:
        FIXME("Unhandled minor function %#x.\n", irpsp->MinorFunction);
    }

    IoSkipCurrentIrpStackLocation(irp);
    return IoCallDriver(bus_pdo, irp);
}

static NTSTATUS pdo_pnp_dispatch(DEVICE_OBJECT *device, IRP *irp)
{
    struct device_extension *ext = device->DeviceExtension;
    NTSTATUS status = irp->IoStatus.Status;
    IO_STACK_LOCATION *irpsp = IoGetCurrentIrpStackLocation(irp);
    struct hid_report *report, *next;
    HIDP_REPORT_IDS *reports;
    ULONG i, size;

    TRACE("device %p, irp %p, minor function %#x.\n", device, irp, irpsp->MinorFunction);

    switch (irpsp->MinorFunction)
    {
        case IRP_MN_QUERY_ID:
            status = handle_IRP_MN_QUERY_ID(device, irp);
            break;

        case IRP_MN_QUERY_DEVICE_TEXT:
            status = handle_IRP_MN_QUERY_DEVICE_TEXT(device, irp);
            break;

        case IRP_MN_QUERY_CAPABILITIES:
            status = STATUS_SUCCESS;
            break;

        case IRP_MN_START_DEVICE:
            RtlEnterCriticalSection(&ext->cs);
            if (ext->state != DEVICE_STATE_STOPPED) status = STATUS_SUCCESS;
            else if (ext->state == DEVICE_STATE_REMOVED) status = STATUS_DELETE_PENDING;
            else if ((status = unix_device_start(device)))
                ERR("Failed to start device %p, status %#lx\n", device, status);
            else if (!(status = get_windows_device_descriptors(ext, &ext->report_desc, &ext->report_desc_length,
                                                               &ext->collection_desc)))
            {
                status = STATUS_SUCCESS;
                reports = ext->collection_desc.ReportIDs;
                for (i = 0; i < ext->collection_desc.ReportIDsLength; ++i)
                {
                    if (!(size = reports[i].InputLength)) continue;
                    size = offsetof( struct hid_report, buffer[size] );
                    if (!(report = RtlAllocateHeap(GetProcessHeap(), HEAP_ZERO_MEMORY, size))) status = STATUS_NO_MEMORY;
                    else
                    {
                        report->length = reports[i].InputLength;
                        report->buffer[0] = reports[i].ReportID;
                        if (ext->desc.spoof_dualshock4 && is_vitapad_gamepad(ext->desc.vid, ext->desc.pid) &&
                                reports[i].ReportID == 1 && report->length == DUALSHOCK4_INPUT_REPORT_SIZE)
                        {
                            static const BYTE neutral[] = {1, 0, 0, 0, 0, 0, 0};
                            vitapad_to_dualshock4(neutral, sizeof(neutral), 0, GetTickCount64(), report->buffer);
                        }
                        ext->last_reports[reports[i].ReportID] = report;
                    }
                }
                if (!status) ext->state = DEVICE_STATE_STARTED;
            }
            RtlLeaveCriticalSection(&ext->cs);
            break;

        case IRP_MN_SURPRISE_REMOVAL:
            RtlEnterCriticalSection(&ext->cs);
            remove_pending_irps(device);
            ext->state = DEVICE_STATE_REMOVED;
            RtlLeaveCriticalSection(&ext->cs);
            status = STATUS_SUCCESS;
            break;

        case IRP_MN_REMOVE_DEVICE:
            remove_pending_irps(device);

            bus_unlink_hid_device(device);
            unix_device_remove(device);

            ext->cs.DebugInfo->Spare[0] = 0;
            DeleteCriticalSection(&ext->cs);

            irp->IoStatus.Status = STATUS_SUCCESS;
            IoCompleteRequest(irp, IO_NO_INCREMENT);

            LIST_FOR_EACH_ENTRY_SAFE(report, next, &ext->reports, struct hid_report, entry)
                RtlFreeHeap(GetProcessHeap(), 0, report);

            reports = ext->collection_desc.ReportIDs;
            for (i = 0; i < ext->collection_desc.ReportIDsLength; ++i)
            {
                if (!reports[i].InputLength) continue;
                RtlFreeHeap(GetProcessHeap(), 0, ext->last_reports[reports[i].ReportID]);
            }
            HidP_FreeCollectionDescription(&ext->collection_desc);
            RtlFreeHeap(GetProcessHeap(), 0, ext->report_desc);

            IoDeleteDevice(device);
            return STATUS_SUCCESS;

        default:
            FIXME("Unhandled function %08x\n", irpsp->MinorFunction);
            /* fall through */

        case IRP_MN_QUERY_DEVICE_RELATIONS:
            break;
    }

    irp->IoStatus.Status = status;
    IoCompleteRequest(irp, IO_NO_INCREMENT);
    return status;
}

static NTSTATUS WINAPI common_pnp_dispatch(DEVICE_OBJECT *device, IRP *irp)
{
    if (device == bus_fdo)
        return fdo_pnp_dispatch(device, irp);
    return pdo_pnp_dispatch(device, irp);
}

static NTSTATUS hid_get_device_string(DEVICE_OBJECT *device, DWORD index, WCHAR *buffer, DWORD buffer_len)
{
    struct device_extension *ext = (struct device_extension *)device->DeviceExtension;
    const WCHAR *product;
    DWORD len;

    switch (index)
    {
    case HID_STRING_ID_IMANUFACTURER:
        len = (wcslen(ext->desc.manufacturer) + 1) * sizeof(WCHAR);
        if (len > buffer_len) return STATUS_BUFFER_TOO_SMALL;
        else memcpy(buffer, ext->desc.manufacturer, len);
        return STATUS_SUCCESS;
    case HID_STRING_ID_IPRODUCT:
        product = get_windows_product_string(ext);
        len = (wcslen(product) + 1) * sizeof(WCHAR);
        if (len > buffer_len) return STATUS_BUFFER_TOO_SMALL;
        else memcpy(buffer, product, len);
        return STATUS_SUCCESS;
    case HID_STRING_ID_ISERIALNUMBER:
        if (!*ext->desc.serialnumber) return STATUS_INVALID_PARAMETER;
        len = (wcslen(ext->desc.serialnumber) + 1) * sizeof(WCHAR);
        if (len > buffer_len) return STATUS_BUFFER_TOO_SMALL;
        else memcpy(buffer, ext->desc.serialnumber, len);
        return STATUS_SUCCESS;
    }

    return STATUS_NOT_IMPLEMENTED;
}

static BOOL sony_hidraw_xinput_enabled(void)
{
    const char *env = getenv("PROTON_SONY_HIDRAW_XINPUT");

    return env && env[0] == '1' && !env[1];
}

static void hidraw_disable_report_fixups(DEVICE_OBJECT *device)
{
    struct device_extension *ext = (struct device_extension *)device->DeviceExtension;

    /* XInput consumes the translated basic input report even after sending a
     * valid Bluetooth output report, which switches Sony controllers to their
     * extended input report. */
    if (sony_hidraw_xinput_enabled() || ext->desc.spoof_dualshock4 ||
            ext->desc.spoof_dualshock4_v1 || ext->desc.spoof_dualshock4_usb) return;

    /* FIXME: we may want to validate CRC at the end of the outbound HID reports,
     * as controllers do not switch modes if it is incorrect.
     */

    if ((ext->report_fixups & HIDRAW_FIXUP_DUALSHOCK_BT))
    {
        TRACE("Disabling report fixup for Bluetooth DualShock4 device %p\n", device);
        ext->report_fixups &= ~HIDRAW_FIXUP_DUALSHOCK_BT;
    }

    if ((ext->report_fixups & HIDRAW_FIXUP_DUALSENSE_BT))
    {
        TRACE("Disabling report fixup for Bluetooth DualSense device %p\n", device);
        ext->report_fixups &= ~HIDRAW_FIXUP_DUALSENSE_BT;
    }
}

static BYTE dualsense_hid_haptics_intensity_to_motor(BYTE lo, BYTE hi)
{
    USHORT value = lo | (hi << 8);

    return value <= 0xff ? value : value / 257;
}

static void sony_set_output_report_crc(BYTE *report, ULONG report_len)
{
    const BYTE seed = SONY_OUTPUT_CRC32_SEED;
    DWORD crc;

    crc = RtlComputeCrc32(0, &seed, sizeof(seed));
    crc = RtlComputeCrc32(crc, report, report_len - sizeof(crc));
    report[report_len - 4] = crc;
    report[report_len - 3] = crc >> 8;
    report[report_len - 2] = crc >> 16;
    report[report_len - 1] = crc >> 24;
}

/* Bluetooth DualSense feature reports end with a CRC32 seeded with the HIDP
 * SET_REPORT header, the controller ignores them otherwise. */
static void sony_set_feature_report_crc(BYTE *report, ULONG report_len)
{
    const BYTE seed = 0x53;
    DWORD crc;

    crc = RtlComputeCrc32(0, &seed, sizeof(seed));
    crc = RtlComputeCrc32(crc, report, report_len - sizeof(crc));
    report[report_len - 4] = crc;
    report[report_len - 3] = crc >> 8;
    report[report_len - 2] = crc >> 16;
    report[report_len - 1] = crc >> 24;
}

/* winepulse plays the haptics of a Bluetooth DualSense presented as USB
 * through report #0x32, unless PROTON_DUALSENSE_BT_HAPTICS=0. */
static BOOL dualsense_bluetooth_haptics_enabled(void)
{
    const char *env = getenv("PROTON_DUALSENSE_BT_HAPTICS");

    return !env || strcmp(env, "0");
}

/* Games write the USB output report #2 to a DualSense presented as USB. Over
 * Bluetooth the same 47 byte state block goes in report #0x31 after a sequence
 * number and tag, followed by a CRC. */
static BOOL hidraw_fixup_bluetooth_dualsense_usb_output_report(struct device_extension *ext,
        HID_XFER_PACKET *packet, HID_XFER_PACKET *fixed_packet, BYTE *fixed_report)
{
    BYTE *common;

    if (!ext->desc.spoof_dualsense_usb) return FALSE;
    if (packet->reportId != DUALSENSE_OUTPUT_REPORT_USB
            || packet->reportBufferLen < DUALSENSE_OUTPUT_REPORT_USB_COMMON_OFFSET + DUALSENSE_OUTPUT_REPORT_COMMON_SIZE
            || packet->reportBuffer[0] != DUALSENSE_OUTPUT_REPORT_USB)
        return FALSE;

    memset(fixed_report, 0, DUALSENSE_OUTPUT_REPORT_BT_SIZE);
    fixed_report[0] = DUALSENSE_OUTPUT_REPORT_BT;
    fixed_report[1] = (ext->sony_output_seq++ & 0x0f) << 4;
    fixed_report[2] = DUALSENSE_OUTPUT_REPORT_BT_TAG;
    memcpy(fixed_report + DUALSENSE_OUTPUT_REPORT_BT_COMMON_OFFSET,
            packet->reportBuffer + DUALSENSE_OUTPUT_REPORT_USB_COMMON_OFFSET,
            DUALSENSE_OUTPUT_REPORT_COMMON_SIZE);

    /* Over USB, games can request compatible vibration while haptics play
     * through the audio interface. Without Bluetooth haptics, select the motor
     * emulation like the Linux driver does so that these games still rumble;
     * the DualSense Edge and newer DualSense firmware use the v2 vibration
     * mode. With Bluetooth haptics, leave the flags as the game set them, as
     * over USB: selecting the emulation would replace the haptics with
     * classic rumble (Death Stranding: Director's Cut, GE-Proton #1025). */
    common = fixed_report + DUALSENSE_OUTPUT_REPORT_BT_COMMON_OFFSET;
    if ((common[DUALSENSE_OUTPUT_COMMON_VALID_FLAG0_OFFSET] & DUALSENSE_OUTPUT_VALID_FLAG0_COMPATIBLE_VIBRATION) &&
            !dualsense_bluetooth_haptics_enabled())
    {
        common[DUALSENSE_OUTPUT_COMMON_VALID_FLAG0_OFFSET] |= DUALSENSE_OUTPUT_VALID_FLAG0_HAPTICS_SELECT;
        common[DUALSENSE_OUTPUT_COMMON_VALID_FLAG2_OFFSET] |= DUALSENSE_OUTPUT_VALID_FLAG2_COMPATIBLE_VIBRATION2;
    }
    sony_set_output_report_crc(fixed_report, DUALSENSE_OUTPUT_REPORT_BT_SIZE);

    *fixed_packet = *packet;
    fixed_packet->reportId = DUALSENSE_OUTPUT_REPORT_BT;
    fixed_packet->reportBuffer = fixed_report;
    fixed_packet->reportBufferLen = DUALSENSE_OUTPUT_REPORT_BT_SIZE;
    TRACE("translated USB DualSense output report to Bluetooth report %#x.\n", DUALSENSE_OUTPUT_REPORT_BT);
    return TRUE;
}

/* Over USB, games may write output reports every few milliseconds, for
 * example to animate the lightbar. A Bluetooth controller can't keep up with
 * that next to the haptics and speaker audio reports: the link backs up and
 * the controller drops its HID connection (100 state reports/s next to the
 * speaker stream did that within seconds, 30/s held). Queue the state
 * blocks instead, one per set of valid flags, so a newer block replaces an
 * older one that changes the same fields, and send them at most every 33 ms. Sending them in
 * the order of their latest update keeps the final state the same as sending
 * every report. */
#define DUALSENSE_BT_OUTPUT_INTERVAL_MS 33

static ULONGLONG sony_bt_output_clock(void)
{
    LARGE_INTEGER counter, freq;

    NtQueryPerformanceCounter(&counter, &freq);
    return counter.QuadPart * 1000 / freq.QuadPart;
}

static void sony_bt_send_output(DEVICE_OBJECT *device, struct device_extension *ext, const BYTE *common)
{
    BYTE report[DUALSENSE_OUTPUT_REPORT_BT_SIZE] = {0};
    HID_XFER_PACKET packet = {0};
    IO_STATUS_BLOCK io;

    report[0] = DUALSENSE_OUTPUT_REPORT_BT;
    report[1] = (ext->sony_output_seq++ & 0x0f) << 4;
    report[2] = DUALSENSE_OUTPUT_REPORT_BT_TAG;
    memcpy(report + DUALSENSE_OUTPUT_REPORT_BT_COMMON_OFFSET, common, DUALSENSE_OUTPUT_REPORT_COMMON_SIZE);
    sony_set_output_report_crc(report, sizeof(report));

    packet.reportId = DUALSENSE_OUTPUT_REPORT_BT;
    packet.reportBuffer = report;
    packet.reportBufferLen = sizeof(report);
    unix_device_set_output_report(device, &packet, &io);
    if (io.Status) WARN("Failed to send Bluetooth DualSense output report, status %#lx.\n", io.Status);
    ext->sony_bt_output_time = sony_bt_output_clock();
}

static void sony_bt_flush_output(DEVICE_OBJECT *device, struct device_extension *ext, BOOL force)
{
    if (!ext->sony_bt_output_count) return;
    if (!force && sony_bt_output_clock() - ext->sony_bt_output_time < DUALSENSE_BT_OUTPUT_INTERVAL_MS) return;

    sony_bt_send_output(device, ext, ext->sony_bt_output[0]);
    memmove(ext->sony_bt_output[0], ext->sony_bt_output[1],
            --ext->sony_bt_output_count * sizeof(ext->sony_bt_output[0]));
}

static void sony_bt_queue_output(DEVICE_OBJECT *device, struct device_extension *ext, const BYTE *common)
{
    UINT i;

    for (i = 0; i < ext->sony_bt_output_count; ++i)
    {
        const BYTE *slot = ext->sony_bt_output[i];

        if (slot[DUALSENSE_OUTPUT_COMMON_VALID_FLAG0_OFFSET] == common[DUALSENSE_OUTPUT_COMMON_VALID_FLAG0_OFFSET] &&
                slot[DUALSENSE_OUTPUT_COMMON_VALID_FLAG1_OFFSET] == common[DUALSENSE_OUTPUT_COMMON_VALID_FLAG1_OFFSET] &&
                slot[DUALSENSE_OUTPUT_COMMON_VALID_FLAG2_OFFSET] == common[DUALSENSE_OUTPUT_COMMON_VALID_FLAG2_OFFSET])
        {
            memmove(ext->sony_bt_output[i], ext->sony_bt_output[i + 1],
                    (--ext->sony_bt_output_count - i) * sizeof(ext->sony_bt_output[0]));
            break;
        }
    }
    if (ext->sony_bt_output_count == ARRAY_SIZE(ext->sony_bt_output))
        sony_bt_flush_output(device, ext, TRUE);
    memcpy(ext->sony_bt_output[ext->sony_bt_output_count++], common, DUALSENSE_OUTPUT_REPORT_COMMON_SIZE);
    sony_bt_flush_output(device, ext, FALSE);
}

/* Games write the USB output report #5 to a Bluetooth DualShock 4 presented
 * as USB. Its payload goes in Bluetooth report #0x11 after the HID / CRC and
 * audio control bytes, followed by a CRC, as in DS4Dongle. Like for the
 * DualSense, the Bluetooth link can't keep up with games writing every few
 * milliseconds next to winepulse's speaker audio reports, so send at most one
 * report every DUALSENSE_BT_OUTPUT_INTERVAL_MS, merging the fields of reports
 * written in between by their valid flags. */
#define DUALSHOCK4_OUTPUT_VALID_FLAG_MOTORS 0x01
#define DUALSHOCK4_OUTPUT_VALID_FLAG_LIGHTBAR 0x02
#define DUALSHOCK4_OUTPUT_VALID_FLAG_BLINK 0x04

static void sony_ds4_bt_send_output(DEVICE_OBJECT *device, struct device_extension *ext)
{
    BYTE report[DUALSHOCK4_OUTPUT_REPORT_BT_SIZE] = {0};
    HID_XFER_PACKET packet = {0};
    IO_STATUS_BLOCK io;

    report[0] = DUALSHOCK4_OUTPUT_REPORT_BT;
    report[DUALSHOCK4_OUTPUT_REPORT_BT_HW_CONTROL_OFFSET] = DUALSHOCK4_OUTPUT_REPORT_BT_HW_CONTROL;
    /* Bit 2 keeps the headset microphone enabled, winepulse sets it the same
     * way from the same status bit. */
    report[2] = 0x20 | (ext->sony_ds4_mic_present ? 0x04 : 0);
    memcpy(report + DUALSHOCK4_OUTPUT_REPORT_BT_COMMON_OFFSET, ext->sony_ds4_bt_output,
            sizeof(ext->sony_ds4_bt_output));
    sony_set_output_report_crc(report, sizeof(report));

    packet.reportId = DUALSHOCK4_OUTPUT_REPORT_BT;
    packet.reportBuffer = report;
    packet.reportBufferLen = sizeof(report);
    unix_device_set_output_report(device, &packet, &io);
    if (io.Status) WARN("Failed to send Bluetooth DualShock 4 output report, status %#lx.\n", io.Status);
    ext->sony_ds4_bt_output_pending = FALSE;
    ext->sony_bt_output_time = sony_bt_output_clock();
}

static void sony_ds4_bt_flush_output(DEVICE_OBJECT *device, struct device_extension *ext, BOOL force)
{
    if (!ext->sony_ds4_bt_output_pending) return;
    if (!force && sony_bt_output_clock() - ext->sony_bt_output_time < DUALSENSE_BT_OUTPUT_INTERVAL_MS) return;
    sony_ds4_bt_send_output(device, ext);
}

static void sony_ds4_bt_queue_output(DEVICE_OBJECT *device, struct device_extension *ext, const BYTE *payload)
{
    static const struct { BYTE flag, offset, size; } fields[] =
    {
        {DUALSHOCK4_OUTPUT_VALID_FLAG_MOTORS, 3, 2},
        {DUALSHOCK4_OUTPUT_VALID_FLAG_LIGHTBAR, 5, 3},
        {DUALSHOCK4_OUTPUT_VALID_FLAG_BLINK, 8, 2},
        {0x10, 18, 1}, /* headset left volume */
        {0x20, 19, 1}, /* headset right volume */
        {0x40, 20, 1}, /* microphone volume */
        {0x80, 21, 1}, /* speaker volume */
    };
    BYTE merged[sizeof(ext->sony_ds4_bt_output)];
    UINT i;

    memcpy(merged, payload, sizeof(merged));
    for (i = 0; i < ARRAY_SIZE(fields); ++i)
    {
        BYTE flag = fields[i].flag;

        /* Keep the fields the pending report updates and this one doesn't.
         * Rumble and lightbar are kept from the reports already sent as well:
         * over Bluetooth the controller takes the lightbar colour from every
         * report, whatever its valid flags say, so a report that only sets
         * rumble turned the lightbar off (Diablo IV). The Linux
         * hid-playstation driver always sends both together too. A blink
         * isn't sent again, that would restart it. */
        if (!ext->sony_ds4_bt_output_pending &&
                !(flag & (DUALSHOCK4_OUTPUT_VALID_FLAG_MOTORS | DUALSHOCK4_OUTPUT_VALID_FLAG_LIGHTBAR)))
            continue;
        if (!(ext->sony_ds4_bt_output[0] & flag) || (payload[0] & flag)) continue;
        memcpy(merged + fields[i].offset, ext->sony_ds4_bt_output + fields[i].offset, fields[i].size);
        merged[0] |= flag;
    }
    /* Motors that no report has set yet are off. */
    if ((merged[0] & DUALSHOCK4_OUTPUT_VALID_FLAG_LIGHTBAR) && !(merged[0] & DUALSHOCK4_OUTPUT_VALID_FLAG_MOTORS))
    {
        memset(merged + 3, 0, 2);
        merged[0] |= DUALSHOCK4_OUTPUT_VALID_FLAG_MOTORS;
    }
    memcpy(ext->sony_ds4_bt_output, merged, sizeof(merged));
    ext->sony_ds4_bt_output_pending = TRUE;
    sony_ds4_bt_flush_output(device, ext, FALSE);
}

static void hidraw_get_vitapad_feature_report(struct device_extension *ext,
        HID_XFER_PACKET *packet, IO_STATUS_BLOCK *io)
{
    /* Neutral DS4 USB calibration with nonzero gyro/accelerometer ranges. */
    static const BYTE calibration[DUALSHOCK4_FEATURE_REPORT_CALIBRATION_SIZE] =
    {
        0x02, 0, 0, 0, 0, 0, 0,
        0x00, 0x20, 0x00, 0xe0, 0x00, 0x20, 0x00, 0xe0, 0x00, 0x20, 0x00, 0xe0,
        0x00, 0x02, 0x00, 0x02,
        0x00, 0x20, 0x00, 0xe0, 0x00, 0x20, 0x00, 0xe0, 0x00, 0x20, 0x00, 0xe0, 0, 0,
    };
    ULONG size;
    DWORD address;

    io->Information = 0;
    switch (packet->reportId)
    {
        case DUALSHOCK4_FEATURE_REPORT_CALIBRATION: size = sizeof(calibration); break;
        case DUALSHOCK4_FEATURE_REPORT_PAIRING_INFO: size = DUALSHOCK4_FEATURE_REPORT_PAIRING_INFO_SIZE; break;
        default:
            io->Status = STATUS_NOT_IMPLEMENTED;
            return;
    }

    if (packet->reportBufferLen < size)
    {
        io->Status = STATUS_BUFFER_TOO_SMALL;
        return;
    }

    memset(packet->reportBuffer, 0, packet->reportBufferLen);
    if (packet->reportId == DUALSHOCK4_FEATURE_REPORT_CALIBRATION)
        memcpy(packet->reportBuffer, calibration, size);
    else
    {
        /* A per-device, locally administered synthetic address, stored LSB first. */
        address = RtlComputeCrc32(0, (BYTE *)&ext->container_id, sizeof(ext->container_id));
        packet->reportBuffer[0] = packet->reportId;
        packet->reportBuffer[1] = address;
        packet->reportBuffer[2] = address >> 8;
        packet->reportBuffer[3] = address >> 16;
        packet->reportBuffer[4] = address >> 24;
        packet->reportBuffer[6] = 0x02;
    }
    io->Information = size;
    io->Status = STATUS_SUCCESS;
}

/* USB DualShock 4 feature reports with no Bluetooth equivalent, or a different
 * Bluetooth size, as DS4Dongle answers them: the controller MAC reports #0x12
 * and #0x81 come from the Bluetooth address, and the Bluetooth firmware report
 * #0xa3 is shorter than the USB one and ends with a CRC. */
static BOOL hidraw_get_bluetooth_dualshock4_usb_feature_report(DEVICE_OBJECT *device,
        struct device_extension *ext, HID_XFER_PACKET *packet, IO_STATUS_BLOCK *io)
{
    BYTE native_report[64] = {0};
    HID_XFER_PACKET native_packet = {.reportBuffer = native_report};
    IO_STATUS_BLOCK native_io = {0};
    const WCHAR *str;
    WCHAR *end;
    ULONG mac[6], size, i;

    switch (packet->reportId)
    {
        case DUALSHOCK4_FEATURE_REPORT_PAIRING_INFO: size = DUALSHOCK4_FEATURE_REPORT_PAIRING_INFO_SIZE; break;
        case DUALSHOCK4_FEATURE_REPORT_MAC_ADDRESS: size = DUALSHOCK4_FEATURE_REPORT_MAC_ADDRESS_SIZE; break;
        case DUALSHOCK4_FEATURE_REPORT_FIRMWARE_INFO: size = DUALSHOCK4_FEATURE_REPORT_FIRMWARE_INFO_SIZE; break;
        default: return FALSE;
    }

    if (packet->reportBufferLen < size)
    {
        io->Information = 0;
        io->Status = STATUS_BUFFER_TOO_SMALL;
        return TRUE;
    }

    if (packet->reportId == DUALSHOCK4_FEATURE_REPORT_FIRMWARE_INFO)
    {
        native_packet.reportId = DUALSHOCK4_FEATURE_REPORT_FIRMWARE_INFO;
        native_packet.reportBufferLen = sizeof(native_report);
        native_report[0] = native_packet.reportId;
        unix_device_get_feature_report(device, &native_packet, &native_io);
        if (native_io.Status || native_io.Information <= 1 + sizeof(DWORD))
        {
            WARN("Failed to retrieve Bluetooth DualShock 4 firmware report, status %#lx.\n", native_io.Status);
            return FALSE;
        }
        memset(packet->reportBuffer, 0, packet->reportBufferLen);
        memcpy(packet->reportBuffer, native_report, min(native_io.Information - sizeof(DWORD), size));
    }
    else
    {
        /* hidraw reports the Bluetooth address as the serial number. */
        for (i = 0, str = ext->desc.serialnumber; i < 6; ++i, str = end + 1)
        {
            mac[i] = wcstoul(str, &end, 16);
            if (end == str || mac[i] > 0xff || *end != (i < 5 ? ':' : 0)) return FALSE;
        }
        memset(packet->reportBuffer, 0, packet->reportBufferLen);
        packet->reportBuffer[0] = packet->reportId;
        /* The address is stored least significant byte first. The pairing
         * report continues with the paired host address, which is unknown. */
        for (i = 0; i < 6; ++i) packet->reportBuffer[1 + i] = mac[5 - i];
        if (packet->reportId == DUALSHOCK4_FEATURE_REPORT_PAIRING_INFO)
        {
            packet->reportBuffer[7] = 0x08;
            packet->reportBuffer[8] = 0x25;
        }
    }

    io->Information = size;
    io->Status = STATUS_SUCCESS;
    TRACE("returned USB DualShock 4 feature report %#x for Bluetooth device %04x:%04x.\n",
            packet->reportId, ext->desc.vid, ext->desc.pid);
    return TRUE;
}

static BOOL hidraw_get_spoofed_dualshock4_feature_report(DEVICE_OBJECT *device,
        HID_XFER_PACKET *packet, IO_STATUS_BLOCK *io)
{
    struct device_extension *ext = (struct device_extension *)device->DeviceExtension;
    const BYTE *firmware_info;
    ULONG firmware_info_size;
    BYTE native_report[DUALSENSE_FEATURE_REPORT_FIRMWARE_INFO_SIZE] = {0};
    HID_XFER_PACKET native_packet =
    {
        .reportBuffer = native_report,
    };
    IO_STATUS_BLOCK native_io = {0};
    ULONG response_size;

    if (!ext->desc.is_hidraw ||
            (!ext->desc.spoof_dualshock4 && !ext->desc.spoof_dualshock4_v1 && !ext->desc.spoof_dualshock4_usb))
        return FALSE;

    if (packet->reportId == DUALSHOCK4_FEATURE_REPORT_FIRMWARE_INFO &&
            (ext->desc.spoof_dualshock4 || ext->desc.spoof_dualshock4_v1))
    {
        if (ext->desc.spoof_dualshock4_v1)
        {
            firmware_info = dualshock4_v1_firmware_info;
            firmware_info_size = sizeof(dualshock4_v1_firmware_info);
        }
        else
        {
            firmware_info = dualshock4_v2_firmware_info;
            firmware_info_size = sizeof(dualshock4_v2_firmware_info);
        }

        if (packet->reportBufferLen < firmware_info_size)
        {
            io->Information = 0;
            io->Status = STATUS_BUFFER_TOO_SMALL;
            return TRUE;
        }

        memset(packet->reportBuffer, 0, packet->reportBufferLen);
        memcpy(packet->reportBuffer, firmware_info, firmware_info_size);
        io->Information = firmware_info_size;
        io->Status = STATUS_SUCCESS;
        TRACE("returned synthetic DualShock 4 %s firmware report for physical Sony device %04x:%04x.\n",
                ext->desc.spoof_dualshock4_v1 ? "v1" : "v2", ext->desc.vid, ext->desc.pid);
        return TRUE;
    }

    if (is_vitapad_gamepad(ext->desc.vid, ext->desc.pid))
    {
        hidraw_get_vitapad_feature_report(ext, packet, io);
        return TRUE;
    }

    if (is_bluetooth_dualshock4_as_usb(ext) &&
            hidraw_get_bluetooth_dualshock4_usb_feature_report(device, ext, packet, io))
        return TRUE;

    if (!ext->desc.spoof_dualshock4)
    {
        /* DS4 v1 and v2 share their report layout. Bluetooth calibration is
         * the only feature report whose transport ID and size differ. */
        if (ext->desc.bus_type != BUS_TYPE_BLUETOOTH ||
                packet->reportId != DUALSHOCK4_FEATURE_REPORT_CALIBRATION)
            return FALSE;

        native_packet.reportId = DUALSHOCK4_FEATURE_REPORT_CALIBRATION_BT;
        native_packet.reportBufferLen = DUALSHOCK4_FEATURE_REPORT_CALIBRATION_BT_SIZE;
        response_size = DUALSHOCK4_FEATURE_REPORT_CALIBRATION_SIZE;
    }
    else
    {
        switch (packet->reportId)
        {
            case DUALSHOCK4_FEATURE_REPORT_CALIBRATION:
                native_packet.reportId = DUALSENSE_FEATURE_REPORT_CALIBRATION;
                native_packet.reportBufferLen = DUALSENSE_FEATURE_REPORT_CALIBRATION_SIZE;
                response_size = DUALSHOCK4_FEATURE_REPORT_CALIBRATION_SIZE;
                break;
            case DUALSHOCK4_FEATURE_REPORT_PAIRING_INFO:
                native_packet.reportId = DUALSENSE_FEATURE_REPORT_PAIRING_INFO;
                native_packet.reportBufferLen = DUALSENSE_FEATURE_REPORT_PAIRING_INFO_SIZE;
                response_size = DUALSHOCK4_FEATURE_REPORT_PAIRING_INFO_SIZE;
                break;
            default:
                return FALSE;
        }
    }

    if (packet->reportBufferLen < response_size)
    {
        io->Information = 0;
        io->Status = STATUS_BUFFER_TOO_SMALL;
        return TRUE;
    }

    native_report[0] = native_packet.reportId;
    unix_device_get_feature_report(device, &native_packet, &native_io);
    if (native_io.Status)
    {
        WARN("Failed to retrieve physical Sony feature report %#x for spoofed DualShock 4 report %#x, status %#lx.\n",
                native_packet.reportId, packet->reportId, native_io.Status);
        *io = native_io;
        return TRUE;
    }

    memset(packet->reportBuffer, 0, packet->reportBufferLen);
    packet->reportBuffer[0] = packet->reportId;

    switch (packet->reportId)
    {
        case DUALSHOCK4_FEATURE_REPORT_CALIBRATION:
            if (!ext->desc.spoof_dualshock4 && ext->desc.bus_type == BUS_TYPE_BLUETOOTH)
            {
                memcpy(packet->reportBuffer + 1, native_report + 1, 6);
                memcpy(packet->reportBuffer + 7, native_report + 7, 2);   /* pitch plus */
                memcpy(packet->reportBuffer + 9, native_report + 13, 2);  /* pitch minus */
                memcpy(packet->reportBuffer + 11, native_report + 9, 2);  /* yaw plus */
                memcpy(packet->reportBuffer + 13, native_report + 15, 2); /* yaw minus */
                memcpy(packet->reportBuffer + 15, native_report + 11, 2); /* roll plus */
                memcpy(packet->reportBuffer + 17, native_report + 17, 20);
            }
            else
            {
                /* USB DS4 and DualSense calibration fields share offsets 1-36. */
                memcpy(packet->reportBuffer + 1, native_report + 1, 36);
            }
            break;
        case DUALSHOCK4_FEATURE_REPORT_PAIRING_INFO:
            /* Both reports store the controller MAC in little-endian order at offset 1. */
            memcpy(packet->reportBuffer + 1, native_report + 1, 6);
            break;
    }

    io->Information = response_size;
    io->Status = STATUS_SUCCESS;

    TRACE("translated physical Sony feature report %#x to spoofed DualShock 4 report %#x.\n",
            native_packet.reportId, packet->reportId);
    return TRUE;
}

static BOOL hidraw_set_spoofed_dualshock4_feature_report(struct device_extension *ext,
        HID_XFER_PACKET *packet, IO_STATUS_BLOCK *io)
{
    if ((!ext->desc.spoof_dualshock4 && !is_bluetooth_dualshock4_as_usb(ext)) || !ext->desc.is_hidraw)
        return FALSE;

    if (packet->reportId != DUALSHOCK4_FEATURE_REPORT_USB_INIT)
    {
        if (!is_vitapad_gamepad(ext->desc.vid, ext->desc.pid)) return FALSE;
        io->Information = 0;
        io->Status = STATUS_NOT_IMPLEMENTED;
        return TRUE;
    }

    if (packet->reportBufferLen != DUALSHOCK4_FEATURE_REPORT_USB_INIT_SIZE ||
            packet->reportBuffer[0] != DUALSHOCK4_FEATURE_REPORT_USB_INIT)
    {
        io->Information = 0;
        io->Status = STATUS_INVALID_PARAMETER;
        return TRUE;
    }

    /* Report 0x14 initializes a DS4 over USB and has no DualSense equivalent.
     * The native controller is already streaming complete reports, so consume
     * it instead of sending an invalid feature request to the hardware. */
    io->Information = packet->reportBufferLen;
    io->Status = STATUS_SUCCESS;
    TRACE("consumed spoofed DualShock 4 USB initialization feature report.\n");
    return TRUE;
}

static BOOL hidraw_fixup_spoofed_dualshock4_output_report(struct device_extension *ext,
        HID_XFER_PACKET *packet, HID_XFER_PACKET *fixed_packet, BYTE *fixed_report)
{
    BYTE *common;

    if (!ext->desc.is_hidraw ||
            (!ext->desc.spoof_dualshock4 && !ext->desc.spoof_dualshock4_v1 && !ext->desc.spoof_dualshock4_usb))
        return FALSE;
    if (packet->reportId != DUALSHOCK4_OUTPUT_REPORT_USB
            || packet->reportBufferLen != DUALSHOCK4_OUTPUT_REPORT_USB_SIZE
            || packet->reportBuffer[0] != DUALSHOCK4_OUTPUT_REPORT_USB)
        return FALSE;

    /* A physical Bluetooth DualShock 4 is written through sony_ds4_bt_queue_output(),
     * a physical USB one takes the report unchanged. */
    if (!ext->desc.spoof_dualshock4)
        return FALSE;

    memset(fixed_report, 0, DUALSENSE_OUTPUT_REPORT_BT_SIZE);
    *fixed_packet = *packet;

    if (ext->desc.bus_type == BUS_TYPE_BLUETOOTH)
    {
        fixed_report[0] = DUALSENSE_OUTPUT_REPORT_BT;
        fixed_report[1] = (ext->sony_output_seq++ & 0x0f) << 4;
        fixed_report[2] = DUALSENSE_OUTPUT_REPORT_BT_TAG;
        common = fixed_report + DUALSENSE_OUTPUT_REPORT_BT_COMMON_OFFSET;
        fixed_packet->reportId = DUALSENSE_OUTPUT_REPORT_BT;
        fixed_packet->reportBufferLen = DUALSENSE_OUTPUT_REPORT_BT_SIZE;
    }
    else
    {
        fixed_report[0] = DUALSENSE_OUTPUT_REPORT_USB;
        common = fixed_report + DUALSENSE_OUTPUT_REPORT_USB_COMMON_OFFSET;
        fixed_packet->reportId = DUALSENSE_OUTPUT_REPORT_USB;
        fixed_packet->reportBufferLen = DUALSENSE_OUTPUT_REPORT_USB_SIZE;
    }

    common[DUALSENSE_OUTPUT_COMMON_VALID_FLAG0_OFFSET] =
            DUALSENSE_OUTPUT_VALID_FLAG0_COMPATIBLE_VIBRATION |
            DUALSENSE_OUTPUT_VALID_FLAG0_HAPTICS_SELECT;
    common[DUALSENSE_OUTPUT_COMMON_MOTOR_RIGHT_OFFSET] =
            packet->reportBuffer[DUALSHOCK4_OUTPUT_MOTOR_RIGHT_OFFSET];
    common[DUALSENSE_OUTPUT_COMMON_MOTOR_LEFT_OFFSET] =
            packet->reportBuffer[DUALSHOCK4_OUTPUT_MOTOR_LEFT_OFFSET];
    common[DUALSENSE_OUTPUT_COMMON_VALID_FLAG2_OFFSET] =
            DUALSENSE_OUTPUT_VALID_FLAG2_COMPATIBLE_VIBRATION2;

    if (packet->reportBuffer[DUALSHOCK4_OUTPUT_VALID_FLAG0_OFFSET] &
            DUALSHOCK4_OUTPUT_VALID_FLAG0_LIGHTBAR)
    {
        common[DUALSENSE_OUTPUT_COMMON_VALID_FLAG1_OFFSET] |=
                DUALSENSE_OUTPUT_VALID_FLAG1_LIGHTBAR_CONTROL_ENABLE;
        memcpy(common + DUALSENSE_OUTPUT_COMMON_LIGHTBAR_RED_OFFSET,
                packet->reportBuffer + DUALSHOCK4_OUTPUT_LIGHTBAR_RED_OFFSET, 3);
    }

    fixed_packet->reportBuffer = fixed_report;
    if (ext->desc.bus_type == BUS_TYPE_BLUETOOTH)
        sony_set_output_report_crc(fixed_report, fixed_packet->reportBufferLen);

    TRACE("translated spoofed DualShock 4 output report to physical DualSense report %#x/%lu, motors %u/%u.\n",
            fixed_packet->reportId, fixed_packet->reportBufferLen,
            common[DUALSENSE_OUTPUT_COMMON_MOTOR_LEFT_OFFSET],
            common[DUALSENSE_OUTPUT_COMMON_MOTOR_RIGHT_OFFSET]);
    return TRUE;
}

static BOOL hidraw_fixup_dualsense_usb_output_report(struct device_extension *ext,
        HID_XFER_PACKET *packet, HID_XFER_PACKET *fixed_packet, BYTE *fixed_report)
{
    BYTE motor_left, motor_right;

    if (!ext->desc.is_hidraw || ext->desc.bus_type == BUS_TYPE_BLUETOOTH)
        return FALSE;
    if (!is_dualsense_gamepad(ext->desc.vid, ext->desc.pid))
        return FALSE;
    if (packet->reportId != DUALSENSE_OUTPUT_REPORT_BT
            || packet->reportBufferLen != DUALSENSE_OUTPUT_REPORT_BT_SIZE
            || packet->reportBuffer[0] != DUALSENSE_OUTPUT_REPORT_BT)
        return FALSE;

    memset(fixed_report, 0, DUALSENSE_OUTPUT_REPORT_USB_SIZE);
    fixed_report[0] = DUALSENSE_OUTPUT_REPORT_USB;
    memcpy(fixed_report + DUALSENSE_OUTPUT_REPORT_USB_COMMON_OFFSET,
            packet->reportBuffer + DUALSENSE_OUTPUT_REPORT_BT_COMMON_OFFSET,
            DUALSENSE_OUTPUT_REPORT_COMMON_SIZE);

    motor_left = dualsense_hid_haptics_intensity_to_motor(
            packet->reportBuffer[DUALSENSE_HID_HAPTICS_RUMBLE_OFFSET],
            packet->reportBuffer[DUALSENSE_HID_HAPTICS_RUMBLE_OFFSET + 1]);
    motor_right = dualsense_hid_haptics_intensity_to_motor(
            packet->reportBuffer[DUALSENSE_HID_HAPTICS_BUZZ_OFFSET],
            packet->reportBuffer[DUALSENSE_HID_HAPTICS_BUZZ_OFFSET + 1]);
    fixed_report[DUALSENSE_OUTPUT_VALID_FLAG0_OFFSET] |=
            DUALSENSE_OUTPUT_VALID_FLAG0_COMPATIBLE_VIBRATION | DUALSENSE_OUTPUT_VALID_FLAG0_HAPTICS_SELECT;
    fixed_report[DUALSENSE_OUTPUT_VALID_FLAG2_OFFSET] |= DUALSENSE_OUTPUT_VALID_FLAG2_COMPATIBLE_VIBRATION2;
    fixed_report[DUALSENSE_OUTPUT_MOTOR_LEFT_OFFSET] = motor_left;
    fixed_report[DUALSENSE_OUTPUT_MOTOR_RIGHT_OFFSET] = motor_right;
    *fixed_packet = *packet;
    fixed_packet->reportId = DUALSENSE_OUTPUT_REPORT_USB;
    fixed_packet->reportBuffer = fixed_report;
    fixed_packet->reportBufferLen = DUALSENSE_OUTPUT_REPORT_USB_SIZE;

    TRACE("translated DualSense USB output report %#x/%lu to %#x/%lu, motors %u/%u.\n",
            packet->reportId, packet->reportBufferLen,
            fixed_packet->reportId, fixed_packet->reportBufferLen, motor_left, motor_right);
    return TRUE;
}

static NTSTATUS WINAPI hid_internal_dispatch(DEVICE_OBJECT *device, IRP *irp)
{
    IO_STACK_LOCATION *irpsp = IoGetCurrentIrpStackLocation(irp);
    struct device_extension *ext = (struct device_extension *)device->DeviceExtension;
    ULONG i, code, buffer_len = irpsp->Parameters.DeviceIoControl.OutputBufferLength;
    NTSTATUS status;

    if (device == bus_fdo)
    {
        IoSkipCurrentIrpStackLocation(irp);
        return IoCallDriver(bus_pdo, irp);
    }

    RtlEnterCriticalSection(&ext->cs);

    if (ext->state == DEVICE_STATE_REMOVED)
    {
        RtlLeaveCriticalSection(&ext->cs);
        irp->IoStatus.Status = STATUS_DELETE_PENDING;
        IoCompleteRequest(irp, IO_NO_INCREMENT);
        return STATUS_DELETE_PENDING;
    }

    switch ((code = irpsp->Parameters.DeviceIoControl.IoControlCode))
    {
        case IOCTL_HID_GET_DEVICE_ATTRIBUTES:
        {
            HID_DEVICE_ATTRIBUTES *attr = (HID_DEVICE_ATTRIBUTES *)irp->UserBuffer;
            TRACE("IOCTL_HID_GET_DEVICE_ATTRIBUTES\n");

            if (buffer_len < sizeof(*attr))
            {
                irp->IoStatus.Status = STATUS_BUFFER_TOO_SMALL;
                break;
            }

            memset(attr, 0, sizeof(*attr));
            attr->Size = sizeof(*attr);
            attr->VendorID = get_windows_vendor_id(ext);
            attr->ProductID = get_windows_product_id(ext);
            attr->VersionNumber = (ext->desc.spoof_dualshock4 || ext->desc.spoof_dualshock4_v1 ||
                    ext->desc.spoof_dualshock4_usb) ? 0x0100 : ext->desc.version;

            irp->IoStatus.Status = STATUS_SUCCESS;
            irp->IoStatus.Information = sizeof(*attr);
            break;
        }
        case IOCTL_HID_GET_DEVICE_DESCRIPTOR:
        {
            HID_DESCRIPTOR *descriptor = (HID_DESCRIPTOR *)irp->UserBuffer;
            irp->IoStatus.Information = sizeof(*descriptor);
            if (buffer_len < sizeof(*descriptor)) irp->IoStatus.Status = STATUS_BUFFER_TOO_SMALL;
            else
            {
                memset(descriptor, 0, sizeof(*descriptor));
                descriptor->bLength = sizeof(*descriptor);
                descriptor->bDescriptorType = HID_HID_DESCRIPTOR_TYPE;
                descriptor->bcdHID = HID_REVISION;
                descriptor->bCountry = 0;
                descriptor->bNumDescriptors = 1;
                descriptor->DescriptorList[0].bReportType = HID_REPORT_DESCRIPTOR_TYPE;
                descriptor->DescriptorList[0].wReportLength = ext->report_desc_length;
                irp->IoStatus.Status = STATUS_SUCCESS;
            }
            break;
        }
        case IOCTL_HID_GET_REPORT_DESCRIPTOR:
            irp->IoStatus.Information = ext->report_desc_length;
            if (buffer_len < irp->IoStatus.Information)
                irp->IoStatus.Status = STATUS_BUFFER_TOO_SMALL;
            else
            {
                memcpy(irp->UserBuffer, ext->report_desc, ext->report_desc_length);
                irp->IoStatus.Status = STATUS_SUCCESS;
            }
            break;
        case IOCTL_HID_GET_STRING:
        {
            UINT index = (UINT_PTR)irpsp->Parameters.DeviceIoControl.Type3InputBuffer;
            TRACE("IOCTL_HID_GET_STRING[%08x]\n", index);

            irp->IoStatus.Status = hid_get_device_string(device, index, (WCHAR *)irp->UserBuffer, buffer_len);
            if (irp->IoStatus.Status == STATUS_SUCCESS)
                irp->IoStatus.Information = (wcslen((WCHAR *)irp->UserBuffer) + 1) * sizeof(WCHAR);
            break;
        }
        case IOCTL_HID_GET_INPUT_REPORT:
        {
            HID_XFER_PACKET *packet = (HID_XFER_PACKET *)irp->UserBuffer;
            struct hid_report *last_report = ext->last_reports[packet->reportId];
            memcpy(packet->reportBuffer, last_report->buffer, last_report->length);
            packet->reportBufferLen = last_report->length;
            irp->IoStatus.Information = packet->reportBufferLen;
            irp->IoStatus.Status = STATUS_SUCCESS;
            if (TRACE_ON(hid))
            {
                TRACE("read input report id %u length %lu:\n", packet->reportId, packet->reportBufferLen);
                for (i = 0; i < packet->reportBufferLen;)
                {
                    char buffer[256], *buf = buffer;
                    buf += sprintf(buf, "%08lx ", i);
                    do { buf += sprintf(buf, " %02x", packet->reportBuffer[i]); }
                    while (++i % 16 && i < packet->reportBufferLen);
                    TRACE("%s\n", buffer);
                }
            }
            break;
        }
        case IOCTL_HID_READ_REPORT:
        {
            if (!deliver_next_report(ext, irp))
            {
                /* hidclass.sys should guarantee this */
                assert(!ext->pending_read);
                ext->pending_read = irp;
                IoMarkIrpPending(irp);
                irp->IoStatus.Status = STATUS_PENDING;
            }
            break;
        }
        case IOCTL_HID_SET_OUTPUT_REPORT:
        case IOCTL_HID_WRITE_REPORT:
        case IOCTL_HID_WINE_SET_XINPUT_OUTPUT_REPORT:
        {
            HID_XFER_PACKET *packet = (HID_XFER_PACKET *)irp->UserBuffer;
            HID_XFER_PACKET fixed_packet;
            BYTE fixed_report[DUALSENSE_OUTPUT_REPORT_BT_SIZE];
            if (ext->desc.spoof_dualshock4 && is_vitapad_gamepad(ext->desc.vid, ext->desc.pid))
            {
                /* VitaPad has no output endpoint: never send DS4 commands to it. */
                irp->IoStatus.Information = 0;
                if (packet->reportId != DUALSHOCK4_OUTPUT_REPORT_USB)
                    irp->IoStatus.Status = STATUS_NOT_IMPLEMENTED;
                else if (packet->reportBufferLen != DUALSHOCK4_OUTPUT_REPORT_USB_SIZE ||
                        packet->reportBuffer[0] != DUALSHOCK4_OUTPUT_REPORT_USB)
                    irp->IoStatus.Status = STATUS_INVALID_PARAMETER;
                else
                {
                    irp->IoStatus.Information = packet->reportBufferLen;
                    irp->IoStatus.Status = STATUS_SUCCESS;
                }
                break;
            }
            if (TRACE_ON(hid))
            {
                TRACE("write output report id %u length %lu:\n", packet->reportId, packet->reportBufferLen);
                for (i = 0; i < packet->reportBufferLen;)
                {
                    char buffer[256], *buf = buffer;
                    buf += sprintf(buf, "%08lx ", i);
                    do { buf += sprintf(buf, " %02x", packet->reportBuffer[i]); }
                    while (++i % 16 && i < packet->reportBufferLen);
                    TRACE("%s\n", buffer);
                }
            }
            if (is_bluetooth_dualshock4_as_usb(ext) && packet->reportId == DUALSHOCK4_OUTPUT_REPORT_USB &&
                    packet->reportBufferLen == DUALSHOCK4_OUTPUT_REPORT_USB_SIZE &&
                    packet->reportBuffer[0] == DUALSHOCK4_OUTPUT_REPORT_USB)
            {
                sony_ds4_bt_queue_output(device, ext, packet->reportBuffer + DUALSHOCK4_OUTPUT_REPORT_USB_COMMON_OFFSET);
                irp->IoStatus.Information = packet->reportBufferLen;
                irp->IoStatus.Status = STATUS_SUCCESS;
                break;
            }
            if (hidraw_fixup_spoofed_dualshock4_output_report(ext, packet, &fixed_packet, fixed_report))
                packet = &fixed_packet;
            else if (hidraw_fixup_bluetooth_dualsense_usb_output_report(ext, packet, &fixed_packet, fixed_report))
            {
                sony_bt_queue_output(device, ext, fixed_report + DUALSENSE_OUTPUT_REPORT_BT_COMMON_OFFSET);
                irp->IoStatus.Information = packet->reportBufferLen;
                irp->IoStatus.Status = STATUS_SUCCESS;
                if (code != IOCTL_HID_WINE_SET_XINPUT_OUTPUT_REPORT)
                    hidraw_disable_report_fixups(device);
                break;
            }
            else if (hidraw_fixup_dualsense_usb_output_report(ext, packet, &fixed_packet, fixed_report))
                packet = &fixed_packet;
            hidraw_preserve_dualsense_usb_speaker_route(ext, packet);
            unix_device_set_output_report(device, packet, &irp->IoStatus);
            /* The XInput fallback reads the translated basic report, so its rumble
             * must not switch a Bluetooth controller to the extended report. */
            if (!irp->IoStatus.Status && code != IOCTL_HID_WINE_SET_XINPUT_OUTPUT_REPORT)
                hidraw_disable_report_fixups(device);
            break;
        }
        case IOCTL_HID_GET_FEATURE:
        {
            HID_XFER_PACKET *packet = (HID_XFER_PACKET *)irp->UserBuffer;
            if (!hidraw_get_spoofed_dualshock4_feature_report(device, packet, &irp->IoStatus))
            {
                unix_device_get_feature_report(device, packet, &irp->IoStatus);
                if (!irp->IoStatus.Status) hidraw_disable_report_fixups(device);
            }
            if (!irp->IoStatus.Status && TRACE_ON(hid))
            {
                TRACE("read feature report id %u length %lu:\n", packet->reportId, packet->reportBufferLen);
                for (i = 0; i < packet->reportBufferLen;)
                {
                    char buffer[256], *buf = buffer;
                    buf += sprintf(buf, "%08lx ", i);
                    do { buf += sprintf(buf, " %02x", packet->reportBuffer[i]); }
                    while (++i % 16 && i < packet->reportBufferLen);
                    TRACE("%s\n", buffer);
                }
            }
            break;
        }
        case IOCTL_HID_SET_FEATURE:
        {
            HID_XFER_PACKET *packet = (HID_XFER_PACKET *)irp->UserBuffer;
            if (TRACE_ON(hid))
            {
                TRACE("write feature report id %u length %lu:\n", packet->reportId, packet->reportBufferLen);
                for (i = 0; i < packet->reportBufferLen;)
                {
                    char buffer[256], *buf = buffer;
                    buf += sprintf(buf, "%08lx ", i);
                    do { buf += sprintf(buf, " %02x", packet->reportBuffer[i]); }
                    while (++i % 16 && i < packet->reportBufferLen);
                    TRACE("%s\n", buffer);
                }
            }
            if (!hidraw_set_spoofed_dualshock4_feature_report(ext, packet, &irp->IoStatus))
            {
                HID_XFER_PACKET fixed_packet;
                BYTE fixed_report[64];

                /* Over Bluetooth the controller stops answering and drops the
                 * connection after feature report 0x08 (Stellar Blade sends
                 * 08 02 while initializing a USB controller), so don't pass it on. */
                if (ext->desc.spoof_dualsense_usb && packet->reportId == 0x08)
                {
                    WARN("not forwarding feature report 0x08 to Bluetooth DualSense.\n");
                    irp->IoStatus.Information = packet->reportBufferLen;
                    irp->IoStatus.Status = STATUS_SUCCESS;
                    break;
                }
                if (ext->desc.spoof_dualsense_usb && packet->reportBufferLen > sizeof(DWORD) &&
                        packet->reportBufferLen <= sizeof(fixed_report))
                {
                    memcpy(fixed_report, packet->reportBuffer, packet->reportBufferLen);
                    sony_set_feature_report_crc(fixed_report, packet->reportBufferLen);
                    fixed_packet = *packet;
                    fixed_packet.reportBuffer = fixed_report;
                    packet = &fixed_packet;
                }
                unix_device_set_feature_report(device, packet, &irp->IoStatus);
                if (!irp->IoStatus.Status) hidraw_disable_report_fixups(device);
            }
            break;
        }
        default:
            FIXME("Unsupported ioctl %lx (device=%lx access=%lx func=%lx method=%lx)\n",
                  code, code >> 16, (code >> 14) & 3, (code >> 2) & 0xfff, code & 3);
            break;
    }

    status = irp->IoStatus.Status;
    RtlLeaveCriticalSection(&ext->cs);

    if (status != STATUS_PENDING) IoCompleteRequest(irp, IO_NO_INCREMENT);
    return status;
}

static NTSTATUS WINAPI driver_add_device(DRIVER_OBJECT *driver, DEVICE_OBJECT *pdo)
{
    NTSTATUS ret;

    TRACE("driver %p, pdo %p.\n", driver, pdo);

    if ((ret = IoCreateDevice(driver, 0, NULL, FILE_DEVICE_BUS_EXTENDER, 0, FALSE, &bus_fdo)))
    {
        ERR("Failed to create FDO, status %#lx.\n", ret);
        return ret;
    }

    IoAttachDeviceToDeviceStack(bus_fdo, pdo);
    bus_pdo = pdo;

    bus_fdo->Flags &= ~DO_DEVICE_INITIALIZING;

    return STATUS_SUCCESS;
}

static void WINAPI driver_unload(DRIVER_OBJECT *driver)
{
    sony_active_controller_update(&GUID_NULL, FALSE);
    NtClose(driver_key);
}

NTSTATUS WINAPI DriverEntry( DRIVER_OBJECT *driver, UNICODE_STRING *path )
{
    OBJECT_ATTRIBUTES attr = {0};
    NTSTATUS ret;

    TRACE( "(%p, %s)\n", driver, debugstr_w(path->Buffer) );

    if ((ret = __wine_init_unix_call())) return ret;

    if ((ret = sony_active_controller_update(&GUID_NULL, FALSE)))
        WARN("Failed to clear stale Sony controller activity state, status %#lx.\n", ret);

    attr.Length = sizeof(attr);
    attr.ObjectName = path;
    attr.Attributes = OBJ_CASE_INSENSITIVE | OBJ_KERNEL_HANDLE;
    if ((ret = NtOpenKey(&driver_key, KEY_ALL_ACCESS, &attr)) != STATUS_SUCCESS)
        ERR("Failed to open driver key, status %#lx.\n", ret);

    driver_obj = driver;

    driver->MajorFunction[IRP_MJ_PNP] = common_pnp_dispatch;
    driver->MajorFunction[IRP_MJ_INTERNAL_DEVICE_CONTROL] = hid_internal_dispatch;
    driver->DriverExtension->AddDevice = driver_add_device;
    driver->DriverUnload = driver_unload;

    return STATUS_SUCCESS;
}
