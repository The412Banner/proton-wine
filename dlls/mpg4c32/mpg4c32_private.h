/*
 * Based on ir50_32: Copyright 2023 Shaun Ren for CodeWeavers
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

#ifndef __MPG4C32_PRIVATE_H
#define __MPG4C32_PRIVATE_H

#include <windef.h>

#include "mfapi.h"
#include "mferror.h"
#include "mfobjects.h"
#include "mfidl.h"
#include "mftransform.h"

HRESULT WINAPI winedmo_create_wmv_decoder(IMFTransform **out);

#define IDS_NAME        100
#define IDS_DESCRIPTION 101

#endif /* __MPG4C32_PRIVATE_H */
