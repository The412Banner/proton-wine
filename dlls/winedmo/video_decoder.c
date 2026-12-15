/* Generic Video Decoder Transform
 *
 * Copyright 2022 Rémi Bernon for CodeWeavers
 * Copyright 2023 Shaun Ren for CodeWeavers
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

#include "ntstatus.h"
#define WIN32_NO_STATUS
#include "winedmo_private.h"

#include "mfapi.h"
#include "mferror.h"
#include "mfobjects.h"
#include "mftransform.h"
#include "mediaerr.h"
#include "wmcodecdsp.h"

#include "wine/debug.h"
#include "wine/winedmo.h"

#include "initguid.h"
#include "codecapi.h"

WINE_DEFAULT_DEBUG_CHANNEL(mfplat);
WINE_DECLARE_DEBUG_CHANNEL(winediag);

static const GUID IID_IDirect3DDeviceManager9 = {0xa0cade0f, 0x06d5, 0x4cf4, {0xa1, 0xc7, 0xf3, 0xcd, 0xd7, 0x25, 0xaa, 0x75}};

#define DMO_INPUT_STREAMF_WHOLE_SAMPLES            0x00000001
#define DMO_INPUT_STREAMF_SINGLE_SAMPLE_PER_BUFFER 0x00000002
#define DMO_OUTPUT_STREAMF_WHOLE_SAMPLES           0x00000001
#define DMO_OUTPUT_STREAMF_SINGLE_SAMPLE_PER_BUFFER 0x00000002
#define DMO_OUTPUT_STREAMF_FIXED_SAMPLE_SIZE       0x00000004

extern const GUID MFVideoFormat_theora;

struct subtype_info
{
    const GUID *subtype;
    WORD bpp;
    DWORD compression;
};

static const struct subtype_info subtype_info_list[] =
{
    { &MFVideoFormat_NV12,   12, MAKEFOURCC('N', 'V', '1', '2') },
    { &MFVideoFormat_YV12,   12, MAKEFOURCC('Y', 'V', '1', '2') },
    { &MFVideoFormat_IYUV,   12, MAKEFOURCC('I', 'Y', 'U', 'V') },
    { &MFVideoFormat_I420,   12, MAKEFOURCC('I', '4', '2', '0') },
    { &MFVideoFormat_YUY2,   16, MAKEFOURCC('Y', 'U', 'Y', '2') },
    { &MFVideoFormat_UYVY,   16, MAKEFOURCC('U', 'Y', 'V', 'Y') },
    { &MFVideoFormat_YVYU,   16, MAKEFOURCC('Y', 'V', 'Y', 'U') },
    { &MFVideoFormat_NV11,   12, MAKEFOURCC('N', 'V', '1', '1') },
    { &MFVideoFormat_P010,   24, MAKEFOURCC('P', '0', '1', '0') },
    { &MFVideoFormat_RGB8,   8,  BI_RGB },
    { &MFVideoFormat_RGB555, 16, BI_RGB },
    { &MFVideoFormat_RGB565, 16, BI_BITFIELDS },
    { &MFVideoFormat_RGB24,  24, BI_RGB },
    { &MFVideoFormat_ARGB32, 32, BI_RGB },
    { &MFVideoFormat_RGB32,  32, BI_RGB },
    { &MEDIASUBTYPE_RGB8,    8,  BI_RGB },
    { &MEDIASUBTYPE_RGB555,  16, BI_RGB },
    { &MEDIASUBTYPE_RGB565,  16, BI_BITFIELDS },
    { &MEDIASUBTYPE_RGB24,   24, BI_RGB },
    { &MEDIASUBTYPE_ARGB32,  32, BI_RGB },
    { &MEDIASUBTYPE_RGB32,   32, BI_RGB },
};

static const GUID *const video_decoder_output_types[] =
{
    &MFVideoFormat_NV12,
    &MFVideoFormat_YV12,
    &MFVideoFormat_IYUV,
    &MFVideoFormat_I420,
    &MFVideoFormat_YUY2,
    &MFVideoFormat_YUY2,
    &MFVideoFormat_RGB24,
    &MFVideoFormat_ARGB32,
    &MFVideoFormat_RGB32,
};
static const GUID *const mpeg4_part2_decoder_output_types[] =
{
    &MFVideoFormat_YUY2,
    &MFVideoFormat_YUY2,
    &MFVideoFormat_RGB32,
    &MFVideoFormat_IYUV,
    &MFVideoFormat_I420,
    &MFVideoFormat_YV12,
};

struct video_decoder
{
    IUnknown IUnknown_inner;
    IMFTransform IMFTransform_iface;
    IMediaObject IMediaObject_iface;
    IPropertyBag IPropertyBag_iface;
    IPropertyStore IPropertyStore_iface;
    IUnknown *outer;
    LONG refcount;

    IMFAttributes *attributes;
    IMFAttributes *output_attributes;

    UINT input_type_count;
    const GUID *const *input_types;
    UINT output_type_count;
    const GUID *const *output_types;
    UINT default_output_type_count;
    const GUID *const *default_output_types;

    UINT64 sample_time;
    /* the last input timestamp, INT64_MIN when none */
    LONGLONG last_input_time;
    IMFMediaType *input_type;
    MFT_INPUT_STREAM_INFO input_info;
    IMFMediaType *output_type;
    MFT_OUTPUT_STREAM_INFO output_info;
    IMFMediaType *stream_type;
    /* report the first format of an H.264 stream as a stream change */
    BOOL report_first_stream_change;

    struct winedmo_transform winedmo_transform;

    IMFVideoSampleAllocatorEx *allocator;
    BOOL allocator_initialized;
    BOOL d3d_manager;
    IMFTransform *copier;
    IMFMediaBuffer *temp_buffer;

    DMO_MEDIA_TYPE dmo_input_type;
    DMO_MEDIA_TYPE dmo_output_type;

    INT32 previous_stride;
    LONGLONG last_output_pts;
    LONGLONG observed_output_duration;
};

static UINT mf_output_type_count(const struct video_decoder *decoder)
{
    if (decoder->output_types == video_decoder_output_types)
        return 5;

    return decoder->output_type_count;
}

static BOOL is_mpeg4_part2_decoder(struct video_decoder *decoder)
{
    GUID subtype;

    if (!decoder->input_type || FAILED(IMFMediaType_GetGUID(decoder->input_type, &MF_MT_SUBTYPE, &subtype)))
        return FALSE;

    switch (subtype.Data1)
    {
        case MAKEFOURCC('M','4','S','2'):
        case MAKEFOURCC('M','P','4','S'):
        case MAKEFOURCC('M','P','4','V'):
        case MAKEFOURCC('m','p','4','v'):
        case MAKEFOURCC('D','I','V','X'):
        case MAKEFOURCC('D','X','5','0'):
        case MAKEFOURCC('F','M','P','4'):
        case MAKEFOURCC('X','V','I','D'):
            return TRUE;
    }

    return FALSE;
}

static INT64 clamp_runaway_video_pts(struct video_decoder *decoder, INT64 pts, INT64 duration)
{
    INT64 expected, threshold;

    if (pts == INT64_MIN || decoder->sample_time == -1) return pts;
    if (!is_mpeg4_part2_decoder(decoder)) return pts;

    expected = decoder->sample_time;

    if (pts <= expected) return expected;

    threshold = duration > 0 ? duration * 4 : 1000000;
    if (threshold < 1000000) threshold = 1000000;

    if (pts > expected + threshold)
        return expected;

    return pts;
}

static void video_decoder_update_observed_duration(struct video_decoder *decoder, INT64 pts, INT64 *duration)
{
    LONGLONG delta;

    if (pts == INT64_MIN)
        return;

    if (decoder->last_output_pts != INT64_MIN)
    {
        delta = pts - decoder->last_output_pts;
        if (delta > 0 && delta < 1000000 && delta > decoder->observed_output_duration)
            decoder->observed_output_duration = delta;
    }

    decoder->last_output_pts = pts;

    if (decoder->observed_output_duration > 0
            && (*duration == INT64_MIN || *duration <= 0))
        *duration = decoder->observed_output_duration;
}

static inline struct video_decoder *impl_from_IUnknown(IUnknown *iface)
{
    return CONTAINING_RECORD(iface, struct video_decoder, IUnknown_inner);
}

static HRESULT WINAPI unknown_QueryInterface(IUnknown *iface, REFIID iid, void **out)
{
    struct video_decoder *decoder = impl_from_IUnknown(iface);

    TRACE("iface %p, iid %s, out %p.\n", iface, debugstr_guid(iid), out);

    if (IsEqualGUID(iid, &IID_IUnknown))
        *out = &decoder->IUnknown_inner;
    else if (IsEqualGUID(iid, &IID_IMFTransform))
        *out = &decoder->IMFTransform_iface;
    else if (IsEqualGUID(iid, &IID_IMediaObject) && decoder->IMediaObject_iface.lpVtbl)
        *out = &decoder->IMediaObject_iface;
    else if (IsEqualGUID(iid, &IID_IPropertyBag) && decoder->IPropertyBag_iface.lpVtbl)
        *out = &decoder->IPropertyBag_iface;
    else if (IsEqualGUID(iid, &IID_IPropertyStore) && decoder->IPropertyStore_iface.lpVtbl)
        *out = &decoder->IPropertyStore_iface;
    else
    {
        *out = NULL;
        WARN("%s not implemented, returning E_NOINTERFACE.\n", debugstr_guid(iid));
        return E_NOINTERFACE;
    }

    IUnknown_AddRef((IUnknown *)*out);
    return S_OK;
}

static ULONG WINAPI unknown_AddRef(IUnknown *iface)
{
    struct video_decoder *decoder = impl_from_IUnknown(iface);
    ULONG refcount = InterlockedIncrement(&decoder->refcount);

    TRACE("iface %p increasing refcount to %lu.\n", decoder, refcount);

    return refcount;
}

static ULONG WINAPI unknown_Release(IUnknown *iface)
{
    struct video_decoder *decoder = impl_from_IUnknown(iface);
    ULONG refcount = InterlockedDecrement(&decoder->refcount);

    TRACE("iface %p decreasing refcount to %lu.\n", decoder, refcount);

    if (!refcount)
    {
        IMFTransform_Release(decoder->copier);
        IMFVideoSampleAllocatorEx_Release(decoder->allocator);
        if (decoder->temp_buffer)
            IMFMediaBuffer_Release(decoder->temp_buffer);
        if (decoder->winedmo_transform.handle)
            winedmo_transform_destroy(decoder->winedmo_transform);
        if (decoder->input_type)
            IMFMediaType_Release(decoder->input_type);
        if (decoder->output_type)
            IMFMediaType_Release(decoder->output_type);
        if (decoder->output_attributes)
            IMFAttributes_Release(decoder->output_attributes);
        if (decoder->attributes)
            IMFAttributes_Release(decoder->attributes);
        free(decoder);
    }

    return refcount;
}

static const IUnknownVtbl unknown_vtbl =
{
    unknown_QueryInterface,
    unknown_AddRef,
    unknown_Release,
};

static WORD get_subtype_bpp(const GUID *subtype)
{
    unsigned int i;

    for (i = 0; i < ARRAY_SIZE(subtype_info_list); ++i)
    {
        if (IsEqualGUID(subtype, subtype_info_list[i].subtype))
            return subtype_info_list[i].bpp;
    }

    return 0;
}

static DWORD get_subtype_compression(const GUID *subtype)
{
    unsigned int i;

    for (i = 0; i < ARRAY_SIZE(subtype_info_list); ++i)
    {
        if (IsEqualGUID(subtype, subtype_info_list[i].subtype))
            return subtype_info_list[i].compression;
    }

    return 0;
}

static const GUID *get_dmo_subtype(const GUID *subtype)
{
    if (IsEqualGUID(subtype, &MFVideoFormat_RGB8))
        return &MEDIASUBTYPE_RGB8;
    else if (IsEqualGUID(subtype, &MFVideoFormat_RGB555))
        return &MEDIASUBTYPE_RGB555;
    else if (IsEqualGUID(subtype, &MFVideoFormat_RGB565))
        return &MEDIASUBTYPE_RGB565;
    else if (IsEqualGUID(subtype, &MFVideoFormat_RGB24))
        return &MEDIASUBTYPE_RGB24;
    else if (IsEqualGUID(subtype, &MFVideoFormat_ARGB32))
        return &MEDIASUBTYPE_ARGB32;
    else if (IsEqualGUID(subtype, &MFVideoFormat_RGB32))
        return &MEDIASUBTYPE_RGB32;
    else
        return subtype;
}

static BOOL is_dmo_rgb_subtype(const GUID *subtype)
{
    return IsEqualGUID(subtype, &MEDIASUBTYPE_RGB8)
            || IsEqualGUID(subtype, &MEDIASUBTYPE_RGB555)
            || IsEqualGUID(subtype, &MEDIASUBTYPE_RGB565)
            || IsEqualGUID(subtype, &MEDIASUBTYPE_RGB24)
            || IsEqualGUID(subtype, &MEDIASUBTYPE_RGB32)
            || IsEqualGUID(subtype, &MEDIASUBTYPE_ARGB32);
}

static void flip_bottom_up_rgb_rows(BYTE *data, DWORD size, const DMO_MEDIA_TYPE *type)
{
    const VIDEOINFOHEADER *info;
    LONG width, height, stride;
    BYTE *tmp;

    if (!type->pbFormat || type->cbFormat < sizeof(*info) || !is_dmo_rgb_subtype(&type->subtype))
        return;

    info = (const VIDEOINFOHEADER *)type->pbFormat;
    if (info->bmiHeader.biHeight <= 0)
        return;

    width = info->bmiHeader.biWidth;
    height = info->bmiHeader.biHeight;
    stride = ((width * info->bmiHeader.biBitCount + 31) / 32) * 4;
    if (!width || height <= 1 || !stride || size < stride * height)
        return;

    if (!(tmp = malloc(stride)))
        return;

    for (LONG y = 0; y < height / 2; ++y)
    {
        BYTE *top = data + y * stride;
        BYTE *bottom = data + (height - y - 1) * stride;

        memcpy(tmp, top, stride);
        memcpy(top, bottom, stride);
        memcpy(bottom, tmp, stride);
    }

    free(tmp);
}

static void fill_32bit_alpha_bytes(BYTE *data, DWORD size)
{
    /* Texture renderers commonly treat the high RGB32 byte as alpha. */
    for (DWORD i = 3; i < size; i += 4)
        data[i] = 0xff;
}

static void fill_32bit_alpha(BYTE *data, DWORD size, const DMO_MEDIA_TYPE *type)
{
    const VIDEOINFOHEADER *info;

    if (!type->pbFormat || type->cbFormat < sizeof(*info)
            || (!IsEqualGUID(&type->subtype, &MEDIASUBTYPE_RGB32)
                    && !IsEqualGUID(&type->subtype, &MEDIASUBTYPE_ARGB32)))
        return;

    info = (const VIDEOINFOHEADER *)type->pbFormat;
    if (info->bmiHeader.biBitCount != 32 || info->bmiHeader.biCompression != BI_RGB)
        return;

    fill_32bit_alpha_bytes(data, size);
}

static REFERENCE_TIME dmo_output_sample_duration(const DMO_MEDIA_TYPE *type)
{
    if (IsEqualGUID(&type->formattype, &FORMAT_VideoInfo)
            && type->pbFormat && type->cbFormat >= sizeof(VIDEOINFOHEADER))
    {
        const VIDEOINFOHEADER *info = (const VIDEOINFOHEADER *)type->pbFormat;

        if (info->AvgTimePerFrame)
            return info->AvgTimePerFrame;
    }
    else if (IsEqualGUID(&type->formattype, &FORMAT_VideoInfo2)
            && type->pbFormat && type->cbFormat >= sizeof(VIDEOINFOHEADER2))
    {
        const VIDEOINFOHEADER2 *info = (const VIDEOINFOHEADER2 *)type->pbFormat;

        if (info->AvgTimePerFrame)
            return info->AvgTimePerFrame;
    }

    return 333667;
}

static struct video_decoder *impl_from_IMFTransform(IMFTransform *iface)
{
    return CONTAINING_RECORD(iface, struct video_decoder, IMFTransform_iface);
}

static HRESULT set_previous_stride(struct video_decoder *decoder)
{
    INT32 requested_stride;
    LONG default_stride;
    UINT64 ratio;
    UINT32 width;
    GUID subtype;
    HRESULT hr;

    if (FAILED(hr = IMFMediaType_GetGUID(decoder->output_type, &MF_MT_SUBTYPE, &subtype)))
        return hr;

    if (FAILED(IMFMediaType_GetUINT64(decoder->output_type, &MF_MT_FRAME_SIZE, &ratio)))
        ratio = (UINT64)1920 << 32 | 1080;

    width = ratio >> 32;

    if (FAILED(hr = MFGetStrideForBitmapInfoHeader(subtype.Data1, width, &default_stride)))
        return hr;

    if (FAILED(IMFMediaType_GetUINT32(decoder->output_type, &MF_MT_DEFAULT_STRIDE, (UINT32*)&requested_stride)))
        requested_stride = 0;

    if (default_stride > 0 || requested_stride < 0)
        decoder->previous_stride = -abs(default_stride);
    else
        decoder->previous_stride = abs(default_stride);

    return S_OK;
}

static HRESULT normalize_stride(struct video_decoder *decoder, IMFMediaType **ret)
{
    IMFMediaType *media_type = decoder->output_type;
    INT32 default_stride, requested_stride;
    DMO_MEDIA_TYPE amt;
    HRESULT hr;

    if (SUCCEEDED(hr = MFInitAMMediaTypeFromMFMediaType(media_type, FORMAT_VideoInfo, &amt)))
    {
        VIDEOINFOHEADER *vih = (VIDEOINFOHEADER *)amt.pbFormat;
        vih->bmiHeader.biHeight = abs(vih->bmiHeader.biHeight);
        hr = MFCreateMediaTypeFromRepresentation(AM_MEDIA_TYPE_REPRESENTATION, &amt, ret);
        FreeMediaType(&amt);

        /* Stride must always be positive for YUV formats. Otherwise:
         * 1. if this is the first time an output type has been specified, it must either:
         *  a. match the sign of the requested MF_MT_DEFAULT_STRIDE value; or
         *  b. default to positive; or
         * 2. If an output type was previously specified and input sent it must:
         *  a. be negative if it was previously a YUV format; or
         *  b. match the sign of the previously requested MF_MT_DEFAULT_STRIDE attribute
         *     (defaulting to positive if it had not been provided)
         */

        if (SUCCEEDED(hr = IMFMediaType_GetUINT32(*ret, &MF_MT_DEFAULT_STRIDE, (UINT32*)&default_stride)))
        {
            if (FAILED(IMFMediaType_GetUINT32(media_type, &MF_MT_DEFAULT_STRIDE, (UINT32*)&requested_stride)))
                requested_stride = 0;

            /* default stride less than 0 means an RGB format */
            if (default_stride < 0 && (decoder->previous_stride > 0
                    || (!decoder->previous_stride && requested_stride >= 0)))
                hr = IMFMediaType_SetUINT32(*ret, &MF_MT_DEFAULT_STRIDE, abs(default_stride));
        }
    }

    return hr;
}

static HRESULT fill_mfvideoformat(IMFMediaType *type, MFVIDEOFORMAT *fmt)
{
    UINT64 frame_size, frame_rate;
    INT32 stride;
    GUID subtype;
    HRESULT hr;

    memset(fmt, 0, sizeof(*fmt));
    fmt->dwSize = sizeof(*fmt);

    if (FAILED(hr = IMFMediaType_GetGUID(type, &MF_MT_SUBTYPE, &subtype)))
        return hr;
    fmt->guidFormat = subtype;

    if (SUCCEEDED(IMFMediaType_GetUINT64(type, &MF_MT_FRAME_SIZE, &frame_size)))
    {
        fmt->videoInfo.dwWidth  = frame_size >> 32;
        fmt->videoInfo.dwHeight = (UINT32)frame_size;
    }
    if (SUCCEEDED(IMFMediaType_GetUINT64(type, &MF_MT_FRAME_RATE, &frame_rate)) && (UINT32)frame_rate)
    {
        fmt->videoInfo.FramesPerSecond.Numerator   = frame_rate >> 32;
        fmt->videoInfo.FramesPerSecond.Denominator = (UINT32)frame_rate;
    }
    /* a negative default stride: RGB rows bottom-up */
    if (SUCCEEDED(IMFMediaType_GetUINT32(type, &MF_MT_DEFAULT_STRIDE, (UINT32 *)&stride)) && stride < 0)
        fmt->videoInfo.VideoFlags |= MFVideoFlag_BottomUpLinearRep;
    return S_OK;
}

static HRESULT create_mfvideoformat(IMFMediaType *type, union winedmo_format **format, UINT32 *format_size)
{
    UINT32 user_data_size = 0, size = sizeof(MFVIDEOFORMAT);
    union winedmo_format *fmt;
    HRESULT hr;

    if (SUCCEEDED(IMFMediaType_GetBlobSize(type, &MF_MT_USER_DATA, &user_data_size)))
        size += user_data_size;

    if (!(fmt = calloc(1, size)))
        return E_OUTOFMEMORY;

    hr = fill_mfvideoformat(type, &fmt->video);
    if (SUCCEEDED(hr))
    {
        fmt->video.dwSize = size;
        if (user_data_size)
            hr = IMFMediaType_GetBlob(type, &MF_MT_USER_DATA, (BYTE *)(fmt + 1), user_data_size, NULL);
    }

    if (FAILED(hr))
    {
        free(fmt);
        return hr;
    }

    *format = fmt;
    *format_size = size;
    return S_OK;
}

static HRESULT create_mfvideoformat_from_dmo(const DMO_MEDIA_TYPE *dmo_type, union winedmo_format **format,
        UINT32 *format_size)
{
    IMFMediaType *mf_type;
    HRESULT hr;

    if (FAILED(hr = MFCreateMediaTypeFromRepresentation(AM_MEDIA_TYPE_REPRESENTATION, (void *)dmo_type, &mf_type)))
        return hr;
    hr = create_mfvideoformat(mf_type, format, format_size);
    IMFMediaType_Release(mf_type);
    /* the DMO output path flips bottom-up RGB itself (flip_bottom_up_rgb_rows),
     * keep the transform's output top-down so the rows aren't flipped twice */
    if (SUCCEEDED(hr))
        (*format)->video.videoInfo.VideoFlags &= ~MFVideoFlag_BottomUpLinearRep;
    return hr;
}

static HRESULT try_create_winedmo_transform(struct video_decoder *decoder, IMFMediaType *output_type)
{
    union winedmo_format *input_fmt = NULL, *output_fmt = NULL;
    UINT32 input_size, output_size;
    UINT32 low_latency = FALSE;
    GUID input_subtype;
    NTSTATUS status;
    HRESULT hr;

    if (decoder->winedmo_transform.handle)
    {
        winedmo_transform_destroy(decoder->winedmo_transform);
        decoder->winedmo_transform.handle = 0;
    }

    if (FAILED(hr = create_mfvideoformat(decoder->input_type, &input_fmt, &input_size)))
        goto done;
    if (FAILED(hr = create_mfvideoformat(output_type, &output_fmt, &output_size)))
        goto done;

    IMFAttributes_GetUINT32(decoder->attributes, &MF_LOW_LATENCY, &low_latency);
    status = winedmo_transform_create_with_latency(MFMediaType_Video,
            input_fmt, input_size, output_fmt, output_size,
            low_latency, &decoder->winedmo_transform);
    if (status) WARN("winedmo_transform_create failed, status %#lx\n", status);
    decoder->report_first_stream_change = !status
            && SUCCEEDED(IMFMediaType_GetGUID(decoder->input_type, &MF_MT_SUBTYPE, &input_subtype))
            && (IsEqualGUID(&input_subtype, &MFVideoFormat_H264) || IsEqualGUID(&input_subtype, &MFVideoFormat_H264_ES));
    hr = status ? E_FAIL : S_OK;

done:
    free(output_fmt);
    free(input_fmt);
    return hr;
}

static HRESULT create_output_media_type(struct video_decoder *decoder, const GUID *subtype,
        IMFMediaType *output_type, IMFMediaType **media_type)
{
    IMFMediaType *default_type = decoder->output_type, *stream_type = output_type ? output_type : decoder->stream_type;
    MFVideoArea default_aperture = {{0}}, aperture;
    IMFVideoMediaType *video_type;
    LONG default_stride, stride;
    UINT32 value, width, height;
    UINT64 ratio;
    HRESULT hr;

    if (FAILED(hr = MFCreateVideoMediaTypeFromSubtype(subtype, &video_type)))
        return hr;

    if (FAILED(IMFMediaType_GetUINT64(stream_type, &MF_MT_FRAME_SIZE, &ratio)))
        ratio = (UINT64)1920 << 32 | 1080;
    if (FAILED(hr = IMFVideoMediaType_SetUINT64(video_type, &MF_MT_FRAME_SIZE, ratio)))
        goto done;
    width = ratio >> 32;
    height = ratio;

    default_aperture.Area.cx = width;
    default_aperture.Area.cy = height;

    if (FAILED(IMFMediaType_GetUINT64(stream_type, &MF_MT_FRAME_RATE, &ratio)))
        ratio = (UINT64)30000 << 32 | 1001;
    if (FAILED(hr = IMFVideoMediaType_SetUINT64(video_type, &MF_MT_FRAME_RATE, ratio)))
        goto done;

    if (FAILED(IMFMediaType_GetUINT64(stream_type, &MF_MT_PIXEL_ASPECT_RATIO, &ratio)))
        ratio = (UINT64)1 << 32 | 1;
    if (FAILED(hr = IMFVideoMediaType_SetUINT64(video_type, &MF_MT_PIXEL_ASPECT_RATIO, ratio)))
        goto done;

    if (!output_type || FAILED(IMFMediaType_GetUINT32(output_type, &MF_MT_SAMPLE_SIZE, &value)))
        hr = MFCalculateImageSize(subtype, width, height, &value);
    if (FAILED(hr) || FAILED(hr = IMFVideoMediaType_SetUINT32(video_type, &MF_MT_SAMPLE_SIZE, value)))
        goto done;

    /* WMV decoder uses positive stride by default, and enforces it for YUV formats,
     * accepts negative stride for RGB if specified */
    if (FAILED(hr = MFGetStrideForBitmapInfoHeader(subtype->Data1, width, &default_stride)))
        goto done;
    if (!output_type || FAILED(IMFMediaType_GetUINT32(output_type, &MF_MT_DEFAULT_STRIDE, (UINT32 *)&stride)))
        stride = abs(default_stride);
    else if (default_stride > 0)
        stride = abs(stride);
    if (FAILED(hr) || FAILED(hr = IMFVideoMediaType_SetUINT32(video_type, &MF_MT_DEFAULT_STRIDE, stride)))
        goto done;

    if (!output_type || FAILED(IMFMediaType_GetUINT32(output_type, &MF_MT_VIDEO_NOMINAL_RANGE, (UINT32 *)&value)))
        value = MFNominalRange_Wide;
    if (FAILED(hr = IMFVideoMediaType_SetUINT32(video_type, &MF_MT_VIDEO_NOMINAL_RANGE, value)))
        goto done;

    if (!default_type || FAILED(IMFMediaType_GetUINT32(default_type, &MF_MT_INTERLACE_MODE, &value)))
        value = MFVideoInterlace_MixedInterlaceOrProgressive;
    if (FAILED(hr = IMFVideoMediaType_SetUINT32(video_type, &MF_MT_INTERLACE_MODE, value)))
        goto done;

    if (!default_type || FAILED(IMFMediaType_GetUINT32(default_type, &MF_MT_ALL_SAMPLES_INDEPENDENT, &value)))
        value = 1;
    if (FAILED(hr = IMFVideoMediaType_SetUINT32(video_type, &MF_MT_ALL_SAMPLES_INDEPENDENT, value)))
        goto done;

    if (!default_type || FAILED(IMFMediaType_GetUINT32(default_type, &MF_MT_VIDEO_ROTATION, &value)))
        value = 0;
    if (FAILED(hr = IMFVideoMediaType_SetUINT32(video_type, &MF_MT_VIDEO_ROTATION, value)))
        goto done;

    if (!default_type || FAILED(IMFMediaType_GetUINT32(default_type, &MF_MT_FIXED_SIZE_SAMPLES, &value)))
        value = 1;
    if (FAILED(hr = IMFVideoMediaType_SetUINT32(video_type, &MF_MT_FIXED_SIZE_SAMPLES, value)))
        goto done;

    if (FAILED(IMFMediaType_GetBlob(stream_type, &MF_MT_MINIMUM_DISPLAY_APERTURE, (BYTE *)&aperture, sizeof(aperture), &value)))
        aperture = default_aperture;
    if (FAILED(hr = IMFVideoMediaType_SetBlob(video_type, &MF_MT_MINIMUM_DISPLAY_APERTURE, (BYTE *)&aperture, sizeof(aperture))))
        goto done;

    if (FAILED(IMFMediaType_GetBlob(stream_type, &MF_MT_GEOMETRIC_APERTURE, (BYTE *)&aperture, sizeof(aperture), &value)))
        aperture = default_aperture;
    if (FAILED(hr = IMFVideoMediaType_SetBlob(video_type, &MF_MT_GEOMETRIC_APERTURE, (BYTE *)&aperture, sizeof(aperture))))
        goto done;

    if (FAILED(IMFMediaType_GetBlob(stream_type, &MF_MT_PAN_SCAN_APERTURE, (BYTE *)&aperture, sizeof(aperture), &value)))
        aperture = default_aperture;
    if (FAILED(hr = IMFVideoMediaType_SetBlob(video_type, &MF_MT_PAN_SCAN_APERTURE, (BYTE *)&aperture, sizeof(aperture))))
        goto done;

done:
    if (SUCCEEDED(hr))
        *media_type = (IMFMediaType *)video_type;
    else
    {
        IMFVideoMediaType_Release(video_type);
        *media_type = NULL;
    }

    return hr;
}

static HRESULT init_allocator(struct video_decoder *decoder)
{
    HRESULT hr;

    if (decoder->allocator_initialized)
        return S_OK;

    if (FAILED(hr = IMFTransform_SetInputType(decoder->copier, 0, decoder->output_type, 0)))
        return hr;
    if (FAILED(hr = IMFTransform_SetOutputType(decoder->copier, 0, decoder->output_type, 0)))
        return hr;

    if (FAILED(hr = IMFVideoSampleAllocatorEx_InitializeSampleAllocatorEx(decoder->allocator, 10, 10,
            decoder->attributes, decoder->output_type)))
    {
        /* The D3D device may not create textures of the output format (YUY2 with DXVK):
         * output system memory samples instead, as a decoder without a D3D manager. */
        WARN("Failed to allocate D3D samples, hr %#lx, using system memory samples.\n", hr);
        if (FAILED(hr = IMFVideoSampleAllocatorEx_SetDirectXManager(decoder->allocator, NULL)))
            return hr;
        if (FAILED(hr = IMFVideoSampleAllocatorEx_InitializeSampleAllocatorEx(decoder->allocator, 10, 10,
                decoder->attributes, decoder->output_type)))
            return hr;
    }
    decoder->allocator_initialized = TRUE;
    return S_OK;
}

static void uninit_allocator(struct video_decoder *decoder)
{
    IMFVideoSampleAllocatorEx_UninitializeSampleAllocator(decoder->allocator);
    decoder->allocator_initialized = FALSE;
}

static HRESULT WINAPI transform_QueryInterface(IMFTransform *iface, REFIID iid, void **out)
{
    return IUnknown_QueryInterface(impl_from_IMFTransform(iface)->outer, iid, out);
}

static ULONG WINAPI transform_AddRef(IMFTransform *iface)
{
    return IUnknown_AddRef(impl_from_IMFTransform(iface)->outer);
}

static ULONG WINAPI transform_Release(IMFTransform *iface)
{
    return IUnknown_Release(impl_from_IMFTransform(iface)->outer);
}

static HRESULT WINAPI transform_GetStreamLimits(IMFTransform *iface, DWORD *input_minimum,
        DWORD *input_maximum, DWORD *output_minimum, DWORD *output_maximum)
{
    TRACE("iface %p, input_minimum %p, input_maximum %p, output_minimum %p, output_maximum %p.\n",
            iface, input_minimum, input_maximum, output_minimum, output_maximum);
    *input_minimum = *input_maximum = *output_minimum = *output_maximum = 1;
    return S_OK;
}

static HRESULT WINAPI transform_GetStreamCount(IMFTransform *iface, DWORD *inputs, DWORD *outputs)
{
    TRACE("iface %p, inputs %p, outputs %p.\n", iface, inputs, outputs);
    *inputs = *outputs = 1;
    return S_OK;
}

static HRESULT WINAPI transform_GetStreamIDs(IMFTransform *iface, DWORD input_size, DWORD *inputs,
        DWORD output_size, DWORD *outputs)
{
    TRACE("iface %p, input_size %lu, inputs %p, output_size %lu, outputs %p.\n", iface,
            input_size, inputs, output_size, outputs);
    return E_NOTIMPL;
}

static HRESULT WINAPI transform_GetInputStreamInfo(IMFTransform *iface, DWORD id, MFT_INPUT_STREAM_INFO *info)
{
    struct video_decoder *decoder = impl_from_IMFTransform(iface);

    TRACE("iface %p, id %#lx, info %p.\n", iface, id, info);

    *info = decoder->input_info;
    return S_OK;
}

static HRESULT WINAPI transform_GetOutputStreamInfo(IMFTransform *iface, DWORD id, MFT_OUTPUT_STREAM_INFO *info)
{
    struct video_decoder *decoder = impl_from_IMFTransform(iface);

    TRACE("iface %p, id %#lx, info %p.\n", iface, id, info);

    *info = decoder->output_info;
    return S_OK;
}

static HRESULT WINAPI transform_GetAttributes(IMFTransform *iface, IMFAttributes **attributes)
{
    struct video_decoder *decoder = impl_from_IMFTransform(iface);

    FIXME("iface %p, attributes %p semi-stub!\n", iface, attributes);

    if (!attributes)
        return E_POINTER;

    IMFAttributes_AddRef((*attributes = decoder->attributes));
    return S_OK;
}

static HRESULT WINAPI transform_GetInputStreamAttributes(IMFTransform *iface, DWORD id, IMFAttributes **attributes)
{
    TRACE("iface %p, id %#lx, attributes %p.\n", iface, id, attributes);
    return E_NOTIMPL;
}

static HRESULT WINAPI transform_GetOutputStreamAttributes(IMFTransform *iface, DWORD id, IMFAttributes **attributes)
{
    struct video_decoder *decoder = impl_from_IMFTransform(iface);

    FIXME("iface %p, id %#lx, attributes %p semi-stub!\n", iface, id, attributes);

    if (!attributes)
        return E_POINTER;
    if (id)
        return MF_E_INVALIDSTREAMNUMBER;

    IMFAttributes_AddRef((*attributes = decoder->output_attributes));
    return S_OK;
}

static HRESULT WINAPI transform_DeleteInputStream(IMFTransform *iface, DWORD id)
{
    TRACE("iface %p, id %#lx.\n", iface, id);
    return E_NOTIMPL;
}

static HRESULT WINAPI transform_AddInputStreams(IMFTransform *iface, DWORD streams, DWORD *ids)
{
    TRACE("iface %p, streams %lu, ids %p.\n", iface, streams, ids);
    return E_NOTIMPL;
}

static HRESULT WINAPI transform_GetInputAvailableType(IMFTransform *iface, DWORD id, DWORD index,
        IMFMediaType **type)
{
    struct video_decoder *decoder = impl_from_IMFTransform(iface);

    TRACE("iface %p, id %#lx, index %#lx, type %p.\n", iface, id, index, type);

    *type = NULL;
    if (index >= decoder->input_type_count)
        return MF_E_NO_MORE_TYPES;
    return MFCreateVideoMediaTypeFromSubtype(decoder->input_types[index], (IMFVideoMediaType **)type);
}

static HRESULT WINAPI transform_GetOutputAvailableType(IMFTransform *iface, DWORD id,
        DWORD index, IMFMediaType **type)
{
    struct video_decoder *decoder = impl_from_IMFTransform(iface);

    TRACE("iface %p, id %#lx, index %#lx, type %p.\n", iface, id, index, type);

    *type = NULL;
    if (!decoder->input_type)
        return MF_E_TRANSFORM_TYPE_NOT_SET;
    if (index >= mf_output_type_count(decoder))
        return MF_E_NO_MORE_TYPES;
    return create_output_media_type(decoder, decoder->output_types[index], NULL, type);
}

static HRESULT update_output_info_size(struct video_decoder *decoder, UINT32 width, UINT32 height)
{
    HRESULT hr = E_FAIL;
    UINT32 i, size;

    decoder->output_info.cbSize = 0;

    for (i = 0; i < mf_output_type_count(decoder); ++i)
    {
        if (FAILED(hr = MFCalculateImageSize(decoder->output_types[i], width, height, &size)))
            return hr;
        decoder->output_info.cbSize = max(size, decoder->output_info.cbSize);
    }

    return hr;
}

static HRESULT WINAPI transform_SetInputType(IMFTransform *iface, DWORD id, IMFMediaType *type, DWORD flags)
{
    struct video_decoder *decoder = impl_from_IMFTransform(iface);
    GUID major, subtype;
    UINT64 frame_size;
    HRESULT hr;
    ULONG i;

    TRACE("iface %p, id %#lx, type %p, flags %#lx.\n", iface, id, type, flags);

    if (!type)
    {
        if (decoder->input_type)
        {
            IMFMediaType_Release(decoder->input_type);
            decoder->input_type = NULL;
        }
        decoder->output_type_count = decoder->default_output_type_count;
        decoder->output_types = decoder->default_output_types;
        if (decoder->output_type)
        {
            IMFMediaType_Release(decoder->output_type);
            decoder->output_type = NULL;
        }
        if (decoder->winedmo_transform.handle)
        {
            winedmo_transform_destroy(decoder->winedmo_transform);
            decoder->winedmo_transform.handle = 0;
        }

        return S_OK;
    }

    if (FAILED(hr = IMFMediaType_GetGUID(type, &MF_MT_MAJOR_TYPE, &major)) ||
            FAILED(hr = IMFMediaType_GetGUID(type, &MF_MT_SUBTYPE, &subtype)))
        return E_INVALIDARG;

    if (!IsEqualGUID(&major, &MFMediaType_Video))
        return MF_E_INVALIDMEDIATYPE;

    for (i = 0; i < decoder->input_type_count; ++i)
        if (IsEqualGUID(&subtype, decoder->input_types[i]))
            break;
    if (i == decoder->input_type_count)
        return MF_E_INVALIDMEDIATYPE;
    if (flags & MFT_SET_TYPE_TEST_ONLY)
        return S_OK;

    if (decoder->output_type)
    {
        IMFMediaType_Release(decoder->output_type);
        decoder->output_type = NULL;
    }

    if (decoder->input_type)
        IMFMediaType_Release(decoder->input_type);
    IMFMediaType_AddRef((decoder->input_type = type));

    if (is_mpeg4_part2_decoder(decoder))
    {
        decoder->output_type_count = ARRAY_SIZE(mpeg4_part2_decoder_output_types);
        decoder->output_types = mpeg4_part2_decoder_output_types;
    }
    else
    {
        decoder->output_type_count = decoder->default_output_type_count;
        decoder->output_types = decoder->default_output_types;
    }

    if (SUCCEEDED(IMFMediaType_GetUINT64(type, &MF_MT_FRAME_SIZE, &frame_size)))
    {
        if (FAILED(hr = IMFMediaType_SetUINT64(decoder->stream_type, &MF_MT_FRAME_SIZE, frame_size)))
            WARN("Failed to update stream type frame size, hr %#lx\n", hr);
        if (FAILED(hr = update_output_info_size(decoder, frame_size >> 32, frame_size)))
            return hr;
    }

    if (decoder->winedmo_transform.handle)
    {
        winedmo_transform_destroy(decoder->winedmo_transform);
        decoder->winedmo_transform.handle = 0;
    }
    return S_OK;
}

static HRESULT WINAPI transform_SetOutputType(IMFTransform *iface, DWORD id, IMFMediaType *type, DWORD flags)
{
    struct video_decoder *decoder = impl_from_IMFTransform(iface);
    UINT64 frame_size, stream_frame_size;
    IMFMediaType *output_type;
    GUID major, subtype;
    HRESULT hr;
    ULONG i;

    TRACE("iface %p, id %#lx, type %p, flags %#lx.\n", iface, id, type, flags);

    if (!type)
    {
        if (decoder->output_type)
        {
            IMFMediaType_Release(decoder->output_type);
            decoder->output_type = NULL;
        }
        if (decoder->winedmo_transform.handle)
        {
            winedmo_transform_destroy(decoder->winedmo_transform);
            decoder->winedmo_transform.handle = 0;
        }

        return S_OK;
    }

    if (!decoder->input_type)
        return MF_E_TRANSFORM_TYPE_NOT_SET;

    if (FAILED(hr = IMFMediaType_GetGUID(type, &MF_MT_MAJOR_TYPE, &major)) ||
            FAILED(hr = IMFMediaType_GetGUID(type, &MF_MT_SUBTYPE, &subtype)))
        return hr;

    if (!IsEqualGUID(&major, &MFMediaType_Video))
        return MF_E_INVALIDMEDIATYPE;

    for (i = 0; i < mf_output_type_count(decoder); ++i)
        if (IsEqualGUID(&subtype, decoder->output_types[i]))
            break;
    if (i == mf_output_type_count(decoder))
        return MF_E_INVALIDMEDIATYPE;

    if (FAILED(hr = IMFMediaType_GetUINT64(type, &MF_MT_FRAME_SIZE, &frame_size)))
        return MF_E_INVALIDMEDIATYPE;
    if (SUCCEEDED(IMFMediaType_GetUINT64(decoder->stream_type, &MF_MT_FRAME_SIZE, &stream_frame_size))
            && frame_size != stream_frame_size)
        return MF_E_INVALIDMEDIATYPE;
    if (flags & MFT_SET_TYPE_TEST_ONLY)
        return S_OK;

    if (decoder->output_type)
        IMFMediaType_Release(decoder->output_type);
    IMFMediaType_AddRef((decoder->output_type = type));

    /* WMV decoder outputs RGB formats with default stride forced to negative, likely a
     * result of internal conversion to DMO media type */
    if (!decoder->IMediaObject_iface.lpVtbl)
    {
        output_type = decoder->output_type;
        IMFMediaType_AddRef(output_type);
    }
    else if (FAILED(hr = normalize_stride(decoder, &output_type)))
    {
        IMFMediaType_Release(decoder->output_type);
        decoder->output_type = NULL;
        return hr;
    }

    if (decoder->winedmo_transform.handle)
    {
        union winedmo_format *output_fmt;
        UINT32 output_size;

        if (SUCCEEDED(create_mfvideoformat(output_type, &output_fmt, &output_size)))
        {
            winedmo_transform_set_output_format(decoder->winedmo_transform, output_fmt, output_size);
            free(output_fmt);
        }
        hr = S_OK;
    }
    else
        hr = try_create_winedmo_transform(decoder, output_type);

    IMFMediaType_Release(output_type);

    if (FAILED(hr))
    {
        IMFMediaType_Release(decoder->output_type);
        decoder->output_type = NULL;
    }
    return hr;
}

static HRESULT WINAPI transform_GetInputCurrentType(IMFTransform *iface, DWORD id, IMFMediaType **type)
{
    struct video_decoder *decoder = impl_from_IMFTransform(iface);
    HRESULT hr;

    TRACE("iface %p, id %#lx, type %p\n", iface, id, type);

    if (!decoder->input_type)
        return MF_E_TRANSFORM_TYPE_NOT_SET;

    if (FAILED(hr = MFCreateMediaType(type)))
        return hr;

    return IMFMediaType_CopyAllItems(decoder->input_type, (IMFAttributes *)*type);
}

static HRESULT WINAPI transform_GetOutputCurrentType(IMFTransform *iface, DWORD id, IMFMediaType **type)
{
    struct video_decoder *decoder = impl_from_IMFTransform(iface);
    GUID subtype;
    HRESULT hr;

    TRACE("iface %p, id %#lx, type %p\n", iface, id, type);

    if (!decoder->output_type)
        return MF_E_TRANSFORM_TYPE_NOT_SET;
    if (FAILED(hr = IMFMediaType_GetGUID(decoder->output_type, &MF_MT_SUBTYPE, &subtype)))
        return hr;
    return create_output_media_type(decoder, &subtype, decoder->output_type, type);
}

static HRESULT WINAPI transform_GetInputStatus(IMFTransform *iface, DWORD id, DWORD *flags)
{
    struct video_decoder *decoder = impl_from_IMFTransform(iface);

    TRACE("iface %p, id %#lx, flags %p.\n", iface, id, flags);

    if (!decoder->winedmo_transform.handle)
        return MF_E_TRANSFORM_TYPE_NOT_SET;

    *flags = MFT_INPUT_STATUS_ACCEPT_DATA;
    return S_OK;
}

static HRESULT WINAPI transform_GetOutputStatus(IMFTransform *iface, DWORD *flags)
{
    FIXME("iface %p, flags %p stub!\n", iface, flags);
    return E_NOTIMPL;
}

static HRESULT WINAPI transform_SetOutputBounds(IMFTransform *iface, LONGLONG lower, LONGLONG upper)
{
    TRACE("iface %p, lower %I64d, upper %I64d.\n", iface, lower, upper);
    return E_NOTIMPL;
}

static HRESULT WINAPI transform_ProcessEvent(IMFTransform *iface, DWORD id, IMFMediaEvent *event)
{
    FIXME("iface %p, id %#lx, event %p stub!\n", iface, id, event);
    return E_NOTIMPL;
}

static HRESULT WINAPI transform_ProcessMessage(IMFTransform *iface, MFT_MESSAGE_TYPE message, ULONG_PTR param)
{
    struct video_decoder *decoder = impl_from_IMFTransform(iface);
    IUnknown *d3d9_manager;
    HRESULT hr;

    TRACE("iface %p, message %#x, param %Ix.\n", iface, message, param);

    switch (message)
    {
    case MFT_MESSAGE_SET_D3D_MANAGER:
        if (FAILED(hr = IMFVideoSampleAllocatorEx_SetDirectXManager(decoder->allocator, (IUnknown *)param)))
            return hr;

        uninit_allocator(decoder);
        decoder->d3d_manager = !!param;
        decoder->output_info.dwFlags |= MFT_OUTPUT_STREAM_CAN_PROVIDE_SAMPLES;
        decoder->output_info.dwFlags &= ~MFT_OUTPUT_STREAM_PROVIDES_SAMPLES;
        if (param)
        {
            if (SUCCEEDED(IUnknown_QueryInterface((IUnknown *)param, &IID_IDirect3DDeviceManager9,
                    (void **)&d3d9_manager)))
            {
                IUnknown_Release(d3d9_manager);
                decoder->output_info.dwFlags &= ~MFT_OUTPUT_STREAM_CAN_PROVIDE_SAMPLES;
            }
            else
            {
                decoder->output_info.dwFlags |= MFT_OUTPUT_STREAM_PROVIDES_SAMPLES;
            }
        }
        return S_OK;

    case MFT_MESSAGE_COMMAND_DRAIN:
        if (!decoder->winedmo_transform.handle) return MF_E_TRANSFORM_TYPE_NOT_SET;
        return winedmo_transform_drain(decoder->winedmo_transform) ? E_FAIL : S_OK;

    case MFT_MESSAGE_COMMAND_FLUSH:
        if (!decoder->winedmo_transform.handle) return MF_E_TRANSFORM_TYPE_NOT_SET;
        decoder->sample_time = -1;
        decoder->last_input_time = INT64_MIN;
        decoder->last_output_pts = INT64_MIN;
        decoder->observed_output_duration = 0;
        return winedmo_transform_flush(decoder->winedmo_transform) ? E_FAIL : S_OK;

    case MFT_MESSAGE_NOTIFY_START_OF_STREAM:
        decoder->sample_time = -1;
        decoder->last_input_time = INT64_MIN;
        decoder->last_output_pts = INT64_MIN;
        decoder->observed_output_duration = 0;
        return S_OK;

    default:
        FIXME("Ignoring message %#x.\n", message);
        return S_OK;
    }
}

static HRESULT WINAPI transform_ProcessInput(IMFTransform *iface, DWORD id, IMFSample *sample, DWORD flags)
{
    struct video_decoder *decoder = impl_from_IMFTransform(iface);
    IMFMediaBuffer *buffer;
    LONGLONG time, dts, duration;
    UINT64 decode_timestamp;
    BYTE *data;
    DWORD size, push_flags = 0;
    UINT32 value;
    NTSTATUS status;
    HRESULT hr;

    TRACE("iface %p, id %#lx, sample %p, flags %#lx.\n", iface, id, sample, flags);

    if (!decoder->winedmo_transform.handle)
        return MF_E_TRANSFORM_TYPE_NOT_SET;

    if (decoder->sample_time == -1 && FAILED(IMFSample_GetSampleTime(sample, (LONGLONG *)&decoder->sample_time)))
        decoder->sample_time = 0;

    if (!decoder->previous_stride)
        set_previous_stride(decoder);

    if (FAILED(hr = IMFSample_ConvertToContiguousBuffer(sample, &buffer)))
        return hr;
    if (FAILED(hr = IMFMediaBuffer_Lock(buffer, &data, NULL, &size)))
    {
        IMFMediaBuffer_Release(buffer);
        return hr;
    }

    if (FAILED(IMFSample_GetSampleTime(sample, &time))) time = INT64_MIN;
    if (SUCCEEDED(IMFSample_GetUINT64(sample, &MFSampleExtension_DecodeTimestamp, &decode_timestamp)))
        dts = decode_timestamp;
    else
        dts = INT64_MIN;
    if (FAILED(IMFSample_GetSampleDuration(sample, &duration))) duration = INT64_MIN;
    if (SUCCEEDED(IMFSample_GetUINT32(sample, &MFSampleExtension_CleanPoint, &value)) && value)
        push_flags |= WINEDMO_SAMPLE_FLAG_SYNC_POINT;
    if (SUCCEEDED(IMFSample_GetUINT32(sample, &MFSampleExtension_Discontinuity, &value)) && value)
        push_flags |= WINEDMO_SAMPLE_FLAG_DISCONTINUITY;

    /* Also compared with the previous input: the output time (pts + duration) runs ahead after a
     * gap in the stream's timestamps (a WMV frame lasting up to the largest input delta seen),
     * while H.264 input in decode order can go back from the previous input on B-frames. */
    if (time != INT64_MIN && decoder->sample_time != -1 && time + 2000000 < decoder->sample_time
            && decoder->last_input_time != INT64_MIN && time + 2000000 < decoder->last_input_time)
    {
        TRACE("Resetting decoder timeline on backward input timestamp %s -> %s.\n",
                wine_dbgstr_longlong(decoder->last_input_time), wine_dbgstr_longlong(time));
        decoder->sample_time = -1;
        winedmo_transform_flush(decoder->winedmo_transform);
        push_flags |= WINEDMO_SAMPLE_FLAG_DISCONTINUITY;
    }

    if (time != INT64_MIN)
        decoder->last_input_time = time;
    status = winedmo_transform_push_input(decoder->winedmo_transform, data, size, time, dts, duration, push_flags);
    IMFMediaBuffer_Unlock(buffer);
    IMFMediaBuffer_Release(buffer);

    if (status == STATUS_DEVICE_BUSY) return MF_E_NOTACCEPTING;
    return status ? E_FAIL : S_OK;
}

static void video_decoder_copy_output_sample_metadata(IMFSample *dst_sample, IMFSample *src_sample)
{
    LONGLONG value;
    UINT64 value64;
    UINT32 value32;

    if (SUCCEEDED(IMFSample_GetSampleTime(src_sample, &value)))
        IMFSample_SetSampleTime(dst_sample, value);
    if (SUCCEEDED(IMFSample_GetSampleDuration(src_sample, &value)))
        IMFSample_SetSampleDuration(dst_sample, value);
    if (SUCCEEDED(IMFSample_GetUINT64(src_sample, &MFSampleExtension_DecodeTimestamp, &value64)))
        IMFSample_SetUINT64(dst_sample, &MFSampleExtension_DecodeTimestamp, value64);
    if (SUCCEEDED(IMFSample_GetUINT32(src_sample, &MFSampleExtension_CleanPoint, &value32)))
        IMFSample_SetUINT32(dst_sample, &MFSampleExtension_CleanPoint, value32);
    if (SUCCEEDED(IMFSample_GetUINT32(src_sample, &MFSampleExtension_Discontinuity, &value32)))
        IMFSample_SetUINT32(dst_sample, &MFSampleExtension_Discontinuity, value32);
}

static HRESULT output_sample(struct video_decoder *decoder, IMFSample **out, IMFSample *src_sample)
{
    MFT_OUTPUT_DATA_BUFFER output = {0};
    IMFSample *sample;
    DWORD status;
    HRESULT hr;

    if (FAILED(hr = init_allocator(decoder)))
    {
        ERR("Failed to initialize allocator, hr %#lx.\n", hr);
        return hr;
    }
    if (FAILED(hr = IMFVideoSampleAllocatorEx_AllocateSample(decoder->allocator, &sample)))
        return hr;

    if (FAILED(hr = IMFTransform_ProcessInput(decoder->copier, 0, src_sample, 0)))
    {
        IMFSample_Release(sample);
        return hr;
    }
    output.pSample = sample;
    if (FAILED(hr = IMFTransform_ProcessOutput(decoder->copier, 0, 1, &output, &status)))
    {
        IMFSample_Release(sample);
        return hr;
    }
    video_decoder_copy_output_sample_metadata(sample, src_sample);
    *out = sample;
    return S_OK;
}

static HRESULT copy_output_sample(struct video_decoder *decoder, IMFSample *dst_sample, IMFSample *src_sample)
{
    MFT_OUTPUT_DATA_BUFFER output = {0};
    DWORD status;
    HRESULT hr;

    if (FAILED(hr = init_allocator(decoder)))
    {
        ERR("Failed to initialize allocator, hr %#lx.\n", hr);
        return hr;
    }

    if (FAILED(hr = IMFTransform_ProcessInput(decoder->copier, 0, src_sample, 0)))
        return hr;

    output.pSample = dst_sample;
    if (FAILED(hr = IMFTransform_ProcessOutput(decoder->copier, 0, 1, &output, &status)))
        return hr;

    video_decoder_copy_output_sample_metadata(dst_sample, src_sample);

    return S_OK;
}

static HRESULT create_decoder_output_sample(struct video_decoder *decoder, const GUID *subtype, UINT64 frame_size,
        UINT32 sample_size, IMFSample **out)
{
    UINT32 height = (UINT32)frame_size, stride, width = frame_size >> 32;
    BOOL use_compact_buffer = IsEqualGUID(subtype, &MFVideoFormat_NV12) && (width % 16 || height % 16);
    IMFMediaBuffer *buffer = NULL;
    DWORD size;
    HRESULT hr;

    if (decoder->temp_buffer)
    {
        if (FAILED(IMFMediaBuffer_GetMaxLength(decoder->temp_buffer, &size)) || size < sample_size)
        {
            IMFMediaBuffer_Release(decoder->temp_buffer);
            decoder->temp_buffer = NULL;
        }
    }
    if (!decoder->temp_buffer)
    {
        if (use_compact_buffer)
            hr = MFCreateMemoryBuffer(sample_size, &decoder->temp_buffer);
        else
            hr = MFCreate2DMediaBuffer(width, height, subtype->Data1,
                    SUCCEEDED(IMFMediaType_GetUINT32(decoder->output_type, &MF_MT_DEFAULT_STRIDE, &stride))
                    && (INT32)stride < 0, &decoder->temp_buffer);
        if (FAILED(hr) && FAILED(hr = MFCreateMemoryBuffer(sample_size, &decoder->temp_buffer)))
            return hr;
    }

    if (FAILED(hr = MFCreateSample(out)))
        return hr;
    if (FAILED(hr = IMFSample_AddBuffer(*out, decoder->temp_buffer)))
    {
        IMFSample_Release(*out);
        *out = NULL;
        return hr;
    }

    if (SUCCEEDED(IMFSample_ConvertToContiguousBuffer(*out, &buffer)))
    {
        IMFMediaBuffer_SetCurrentLength(buffer, 0);
        IMFMediaBuffer_Release(buffer);
    }

    return S_OK;
}

static BOOL video_decoder_media_type_guid_changed(IMFMediaType *old_type, IMFMediaType *new_type, REFGUID key)
{
    GUID old_value, new_value;
    HRESULT old_hr, new_hr;

    old_hr = IMFMediaType_GetGUID(old_type, key, &old_value);
    new_hr = IMFMediaType_GetGUID(new_type, key, &new_value);
    return old_hr != new_hr || (SUCCEEDED(old_hr) && !IsEqualGUID(&old_value, &new_value));
}

static BOOL video_decoder_media_type_uint32_changed(IMFMediaType *old_type, IMFMediaType *new_type, REFGUID key)
{
    UINT32 old_value, new_value;
    HRESULT old_hr, new_hr;

    old_hr = IMFMediaType_GetUINT32(old_type, key, &old_value);
    new_hr = IMFMediaType_GetUINT32(new_type, key, &new_value);
    return old_hr != new_hr || (SUCCEEDED(old_hr) && old_value != new_value);
}

static BOOL video_decoder_media_type_uint64_changed(IMFMediaType *old_type, IMFMediaType *new_type, REFGUID key)
{
    UINT64 old_value, new_value;
    HRESULT old_hr, new_hr;

    old_hr = IMFMediaType_GetUINT64(old_type, key, &old_value);
    new_hr = IMFMediaType_GetUINT64(new_type, key, &new_value);
    return old_hr != new_hr || (SUCCEEDED(old_hr) && old_value != new_value);
}

static BOOL video_decoder_needs_stream_change(struct video_decoder *decoder, IMFMediaType *new_type)
{
    IMFMediaType *old_type = decoder->output_type;

    if (!old_type)
        return TRUE;

    return video_decoder_media_type_guid_changed(old_type, new_type, &MF_MT_SUBTYPE)
            || video_decoder_media_type_uint64_changed(old_type, new_type, &MF_MT_FRAME_SIZE)
            || video_decoder_media_type_uint64_changed(old_type, new_type, &MF_MT_FRAME_RATE)
            || video_decoder_media_type_uint32_changed(old_type, new_type, &MF_MT_DEFAULT_STRIDE)
            || video_decoder_media_type_uint32_changed(old_type, new_type, &MF_MT_SAMPLE_SIZE);
}

static HRESULT handle_stream_type_change(struct video_decoder *decoder, BOOL *changed)
{
    union winedmo_format *format;
    IMFMediaType *new_type = NULL;
    UINT64 frame_size, frame_rate;
    UINT32 sample_size;
    LONG stride;
    GUID major;
    GUID subtype;
    HRESULT hr;

    *changed = FALSE;

    if (FAILED(hr = winedmo_transform_get_output_format(decoder->winedmo_transform, &major, &format)))
    {
        WARN("Failed to get transform output format, hr %#lx\n", hr);
        return hr;
    }

    subtype = format->video.guidFormat;
    hr = MFCreateVideoMediaTypeFromSubtype(&subtype, (IMFVideoMediaType **)&new_type);
    if (SUCCEEDED(hr) && format->video.videoInfo.dwWidth && format->video.videoInfo.dwHeight)
    {
        UINT32 width = format->video.videoInfo.dwWidth;
        UINT32 height = format->video.videoInfo.dwHeight;
        UINT64 sz;

        /* Life Makeover's Beginner_pc_win10.mp4 needs codec-aligned NV12 output
         * dimensions; the smaller visible area is carried in the aperture blobs. */
        sz = ((UINT64)width << 32) | height;
        IMFMediaType_SetUINT64(new_type, &MF_MT_FRAME_SIZE, sz);
        IMFMediaType_SetBlob(new_type, &MF_MT_GEOMETRIC_APERTURE,
                (BYTE *)&format->video.videoInfo.GeometricAperture, sizeof(format->video.videoInfo.GeometricAperture));
        IMFMediaType_SetBlob(new_type, &MF_MT_MINIMUM_DISPLAY_APERTURE,
                (BYTE *)&format->video.videoInfo.MinimumDisplayAperture, sizeof(format->video.videoInfo.MinimumDisplayAperture));
        IMFMediaType_SetBlob(new_type, &MF_MT_PAN_SCAN_APERTURE,
                (BYTE *)&format->video.videoInfo.PanScanAperture, sizeof(format->video.videoInfo.PanScanAperture));
    }
    free(format);

    if (FAILED(hr))
        return hr;

    if (SUCCEEDED(IMFMediaType_GetUINT64(decoder->output_type, &MF_MT_FRAME_RATE, &frame_rate)))
        IMFMediaType_SetUINT64(new_type, &MF_MT_FRAME_RATE, frame_rate);
    if (SUCCEEDED(IMFMediaType_GetUINT64(new_type, &MF_MT_FRAME_SIZE, &frame_size)))
    {
        if (SUCCEEDED(MFGetStrideForBitmapInfoHeader(subtype.Data1, frame_size >> 32, &stride)))
            IMFMediaType_SetUINT32(new_type, &MF_MT_DEFAULT_STRIDE, abs(stride));
        if (SUCCEEDED(MFCalculateImageSize(&subtype, frame_size >> 32, frame_size, &sample_size)))
            IMFMediaType_SetUINT32(new_type, &MF_MT_SAMPLE_SIZE, sample_size);
    }

    /* The Windows H.264 decoder reports the first format of the stream as a stream change,
     * even when it matches the output type: Max: The Curse of Brotherhood reads the frame
     * rate of its videos on that MF_E_TRANSFORM_STREAM_CHANGE and divides by it. The WMV
     * and MPEG-4 decoders return the first frame directly. */
    *changed = decoder->report_first_stream_change || video_decoder_needs_stream_change(decoder, new_type);
    decoder->report_first_stream_change = FALSE;

    if (!*changed)
    {
        IMFMediaType_Release(new_type);
        return S_OK;
    }

    if (decoder->stream_type)
        IMFMediaType_Release(decoder->stream_type);
    decoder->stream_type = new_type;

    /* Advertise the new format without replacing the type selected by the caller.
     * The source reader compares that old type against the renegotiated type to
     * decide whether to notify the application of changed frame dimensions. */

    if (FAILED(hr = IMFMediaType_GetUINT64(decoder->stream_type, &MF_MT_FRAME_SIZE, &frame_size)))
        return hr;
    if (FAILED(hr = update_output_info_size(decoder, frame_size >> 32, frame_size)))
        return hr;
    uninit_allocator(decoder);

    return S_OK;
}

static HRESULT lock_decoder_output_buffer(IMFMediaBuffer *buffer, const GUID *subtype, UINT64 frame_size,
        UINT32 sample_size, BYTE **data, IMF2DBuffer2 **buffer_2d)
{
    UINT32 width = frame_size >> 32, height = frame_size;
    BYTE *scanline, *start;
    IMF2DBuffer2 *buffer2;
    DWORD length;
    LONG pitch;
    HRESULT hr;

    *buffer_2d = NULL;

    /* Lock() copies the whole 2D image both in and out, even when the decoder
     * has no frame ready. Write directly only if the NV12 planes match the
     * packed layout expected by the Unix decoder, including the UV offset. */
    if (IsEqualGUID(subtype, &MFVideoFormat_NV12) && !(width & 1) && !(height & 1)
            && SUCCEEDED(IMFMediaBuffer_QueryInterface(buffer, &IID_IMF2DBuffer2, (void **)&buffer2)))
    {
        hr = IMF2DBuffer2_Lock2DSize(buffer2, MF2DBuffer_LockFlags_Write, &scanline, &pitch, &start, &length);
        if (SUCCEEDED(hr))
        {
            if (pitch > 0 && pitch == width && scanline == start && length == sample_size)
            {
                *data = start;
                *buffer_2d = buffer2;
                return S_OK;
            }
            IMF2DBuffer2_Unlock2D(buffer2);
        }
        IMF2DBuffer2_Release(buffer2);
    }

    return IMFMediaBuffer_Lock(buffer, data, NULL, NULL);
}

static HRESULT WINAPI transform_ProcessOutput(IMFTransform *iface, DWORD flags, DWORD count,
        MFT_OUTPUT_DATA_BUFFER *samples, DWORD *status)
{
    struct video_decoder *decoder = impl_from_IMFTransform(iface);
    UINT32 sample_size;
    LONGLONG duration, sample_duration;
    IMFSample *sample, *provided_sample = NULL, *decode_sample = NULL;
    IMFMediaBuffer *buffer = NULL;
    IMF2DBuffer2 *buffer_2d;
    UINT64 frame_size, frame_rate;
    GUID subtype;
    BYTE *data;
    UINT32 out_size;
    INT64 pts, dur;
    INT64 output_pts, output_dur;
    DWORD out_flags;
    BOOL provide;
    NTSTATUS ntstatus;
    HRESULT hr;

    TRACE("iface %p, flags %#lx, count %lu, samples %p, status %p.\n", iface, flags, count, samples, status);

    if (count != 1)
        return E_INVALIDARG;

    if (!decoder->winedmo_transform.handle)
        return MF_E_TRANSFORM_TYPE_NOT_SET;

    *status = samples->dwStatus = 0;
    /* With a device manager, a caller passing no sample gets one from the allocator (Windows'
     * DXVA decoders provide their Direct3D surfaces). */
    provide = (decoder->output_info.dwFlags & MFT_OUTPUT_STREAM_PROVIDES_SAMPLES)
            || (!samples->pSample && decoder->d3d_manager);
    if (!(sample = samples->pSample) && !provide)
        return E_INVALIDARG;
    provided_sample = sample;

    if (FAILED(hr = IMFMediaType_GetGUID(decoder->output_type, &MF_MT_SUBTYPE, &subtype)))
        return hr;
    if (FAILED(hr = IMFMediaType_GetUINT64(decoder->output_type, &MF_MT_FRAME_SIZE, &frame_size)))
        return hr;
    if (FAILED(hr = MFCalculateImageSize(&subtype, frame_size >> 32, (UINT32)frame_size, &sample_size)))
        return hr;

    if (provide)
    {
        if (FAILED(hr = create_decoder_output_sample(decoder, &subtype, frame_size, sample_size, &sample)))
            return hr;
        decode_sample = sample;
    }

    if (FAILED(hr = IMFSample_ConvertToContiguousBuffer(sample, &buffer)) ||
            FAILED(hr = lock_decoder_output_buffer(buffer, &subtype, frame_size, sample_size, &data, &buffer_2d)))
    {
        if (decode_sample || FAILED(hr = create_decoder_output_sample(decoder, &subtype, frame_size, sample_size, &decode_sample)))
            goto done;

        if (buffer) IMFMediaBuffer_Release(buffer);
        buffer = NULL;
        sample = decode_sample;
        if (FAILED(hr = IMFSample_ConvertToContiguousBuffer(sample, &buffer)) ||
                FAILED(hr = lock_decoder_output_buffer(buffer, &subtype, frame_size, sample_size, &data, &buffer_2d)))
            goto done;
    }

    out_size = sample_size;
    ntstatus = winedmo_transform_get_output(decoder->winedmo_transform, data, &out_size,
            &pts, &dur, &out_flags);
    if (!ntstatus && !(out_flags & WINEDMO_SAMPLE_FLAG_FORMAT_CHANGED)
            && (IsEqualGUID(&subtype, &MFVideoFormat_RGB32) || IsEqualGUID(&subtype, &MFVideoFormat_ARGB32)))
        fill_32bit_alpha_bytes(data, out_size);
    if (buffer_2d)
    {
        IMF2DBuffer2_Unlock2D(buffer_2d);
        IMF2DBuffer2_Release(buffer_2d);
    }
    else
        IMFMediaBuffer_Unlock(buffer);

    if (!ntstatus && (out_flags & WINEDMO_SAMPLE_FLAG_FORMAT_CHANGED))
    {
        BOOL type_changed;

        if (FAILED(hr = handle_stream_type_change(decoder, &type_changed)))
            goto done;
        if (type_changed)
        {
            samples[0].dwStatus |= MFT_OUTPUT_DATA_BUFFER_FORMAT_CHANGE;
            *status |= MFT_OUTPUT_DATA_BUFFER_FORMAT_CHANGE;
            hr = MF_E_TRANSFORM_STREAM_CHANGE;
            goto done;
        }

        /* The decoder still holds the frame: output it now. Returning NEED_MORE_INPUT with
         * the frame pending makes the next ProcessInput fail with MF_E_NOTACCEPTING, and
         * callers dropping the refused samples without asking for output again (KanColle
         * Arcade's movie player) never get a frame. */
        TRACE("Ignoring no-op decoder output format change.\n");
        if (buffer)
            IMFMediaBuffer_Release(buffer);
        if (decode_sample)
            IMFSample_Release(decode_sample);
        return transform_ProcessOutput(iface, flags, count, samples, status);
    }

    if (!ntstatus)
    {
        IMFMediaBuffer_SetCurrentLength(buffer, out_size);

        if (FAILED(IMFMediaType_GetUINT64(decoder->input_type, &MF_MT_FRAME_RATE, &frame_rate)))
            frame_rate = (UINT64)30000 << 32 | 1001;
        duration = MulDiv(10000000, (UINT32)frame_rate, frame_rate >> 32);
        output_dur = dur > 0 ? dur : duration;
        output_pts = clamp_runaway_video_pts(decoder, pts, output_dur);

        {
            /* This is the IMFTransform output path. The DMO path below handles its own
             * timestamps separately, so checking IMediaObject_iface here is wrong. */
            if (output_pts != INT64_MIN)
            {
                IMFSample_SetSampleTime(sample, output_pts);
                video_decoder_update_observed_duration(decoder, output_pts, &output_dur);
                if (output_dur != INT64_MIN
                        && (FAILED(IMFSample_GetSampleDuration(sample, &sample_duration))
                        || !sample_duration || sample_duration < output_dur))
                    IMFSample_SetSampleDuration(sample, output_dur);
                decoder->sample_time = output_pts + output_dur;
            }
            else
            {
                IMFSample_SetSampleTime(sample, decoder->sample_time);
                IMFSample_SetSampleDuration(sample, duration);
                decoder->sample_time += duration;
            }
        }

        if (out_flags & WINEDMO_SAMPLE_FLAG_INCOMPLETE)
            samples->dwStatus |= MFT_OUTPUT_DATA_BUFFER_INCOMPLETE;
        if (decode_sample && provided_sample && FAILED(hr = copy_output_sample(decoder, provided_sample, decode_sample)))
            goto done;
        hr = S_OK;
    }
    else if (ntstatus == STATUS_MORE_PROCESSING_REQUIRED)
    {
        samples->dwStatus = MFT_OUTPUT_DATA_BUFFER_NO_SAMPLE;
        hr = MF_E_TRANSFORM_NEED_MORE_INPUT;
    }
    else if (ntstatus == STATUS_END_OF_FILE)
    {
        /* The drain is complete: the decoder takes input again, as after a flush (the source
         * reader may drain an empty decoder again, from a sample request racing a seek). */
        winedmo_transform_flush(decoder->winedmo_transform);
        samples->dwStatus = MFT_OUTPUT_DATA_BUFFER_NO_SAMPLE;
        hr = MF_E_TRANSFORM_NEED_MORE_INPUT;
    }
    else
    {
        samples->dwStatus = MFT_OUTPUT_DATA_BUFFER_NO_SAMPLE;
        hr = E_FAIL;
    }

done:
    if (buffer)
        IMFMediaBuffer_Release(buffer);

    if (provide)
    {
        if (hr == S_OK && FAILED(hr = output_sample(decoder, &samples->pSample, sample)))
            ERR("Failed to output sample, hr %#lx.\n", hr);
    }
    if (decode_sample)
        IMFSample_Release(decode_sample);

    return hr;
}

static const IMFTransformVtbl transform_vtbl =
{
    transform_QueryInterface,
    transform_AddRef,
    transform_Release,
    transform_GetStreamLimits,
    transform_GetStreamCount,
    transform_GetStreamIDs,
    transform_GetInputStreamInfo,
    transform_GetOutputStreamInfo,
    transform_GetAttributes,
    transform_GetInputStreamAttributes,
    transform_GetOutputStreamAttributes,
    transform_DeleteInputStream,
    transform_AddInputStreams,
    transform_GetInputAvailableType,
    transform_GetOutputAvailableType,
    transform_SetInputType,
    transform_SetOutputType,
    transform_GetInputCurrentType,
    transform_GetOutputCurrentType,
    transform_GetInputStatus,
    transform_GetOutputStatus,
    transform_SetOutputBounds,
    transform_ProcessEvent,
    transform_ProcessMessage,
    transform_ProcessInput,
    transform_ProcessOutput,
};

static inline struct video_decoder *impl_from_IMediaObject(IMediaObject *iface)
{
    return CONTAINING_RECORD(iface, struct video_decoder, IMediaObject_iface);
}

static HRESULT WINAPI media_object_QueryInterface(IMediaObject *iface, REFIID iid, void **obj)
{
    return IUnknown_QueryInterface(impl_from_IMediaObject(iface)->outer, iid, obj);
}

static ULONG WINAPI media_object_AddRef(IMediaObject *iface)
{
    return  IUnknown_AddRef(impl_from_IMediaObject(iface)->outer);
}

static ULONG WINAPI media_object_Release(IMediaObject *iface)
{
    return  IUnknown_Release(impl_from_IMediaObject(iface)->outer);
}

static HRESULT WINAPI media_object_GetStreamCount(IMediaObject *iface, DWORD *input, DWORD *output)
{
    TRACE("iface %p, input %p, output %p.\n", iface, input, output);

    if (!input || !output)
        return E_POINTER;

    *input = *output = 1;

    return S_OK;
}

static HRESULT WINAPI media_object_GetInputStreamInfo(IMediaObject *iface, DWORD index, DWORD *flags)
{
    TRACE("iface %p, index %lu, flags %p.\n", iface, index, flags);

    if (index > 0)
        return DMO_E_INVALIDSTREAMINDEX;
    if (!flags)
        return E_POINTER;

    *flags = DMO_INPUT_STREAMF_WHOLE_SAMPLES | DMO_INPUT_STREAMF_SINGLE_SAMPLE_PER_BUFFER;
    return S_OK;
}

static HRESULT WINAPI media_object_GetOutputStreamInfo(IMediaObject *iface, DWORD index, DWORD *flags)
{
    TRACE("iface %p, index %lu, flags %p.\n", iface, index, flags);

    if (index > 0)
        return DMO_E_INVALIDSTREAMINDEX;
    if (!flags)
        return E_POINTER;

    *flags = DMO_OUTPUT_STREAMF_WHOLE_SAMPLES | DMO_OUTPUT_STREAMF_SINGLE_SAMPLE_PER_BUFFER
            | DMO_OUTPUT_STREAMF_FIXED_SAMPLE_SIZE;
    return S_OK;
}

static HRESULT WINAPI media_object_GetInputType(IMediaObject *iface, DWORD index, DWORD type_index,
        DMO_MEDIA_TYPE *type)
{
    struct video_decoder *decoder = impl_from_IMediaObject(iface);

    TRACE("iface %p, index %lu, type_index %lu, type %p.\n", iface, index, type_index, type);

    if (index > 0)
        return DMO_E_INVALIDSTREAMINDEX;
    if (type_index >= decoder->input_type_count)
        return DMO_E_NO_MORE_ITEMS;
    if (!type)
        return S_OK;

    memset(type, 0, sizeof(*type));
    type->majortype = MFMediaType_Video;
    type->subtype = *get_dmo_subtype(decoder->input_types[type_index]);
    type->bFixedSizeSamples = FALSE;
    type->bTemporalCompression = TRUE;
    type->lSampleSize = 0;

    return S_OK;
}

static HRESULT WINAPI media_object_GetOutputType(IMediaObject *iface, DWORD index, DWORD type_index,
        DMO_MEDIA_TYPE *type)
{
    struct video_decoder *decoder = impl_from_IMediaObject(iface);
    UINT64 frame_size, frame_rate;
    IMFMediaType *media_type;
    VIDEOINFOHEADER *info = NULL;
    VIDEOINFOHEADER2 *info2 = NULL;
    BITMAPINFOHEADER *bmi;
    const GUID *subtype;
    BOOL use_vih2 = FALSE;
    LONG width, height;
    UINT32 image_size;
    HRESULT hr;

    TRACE("iface %p, index %lu, type_index %lu, type %p.\n", iface, index, type_index, type);

    if (index > 0)
        return DMO_E_INVALIDSTREAMINDEX;
    if (type_index >= decoder->output_type_count)
        return DMO_E_NO_MORE_ITEMS;
    if (!type)
        return S_OK;
    if (IsEqualGUID(&decoder->dmo_input_type.majortype, &GUID_NULL))
        return DMO_E_TYPE_NOT_SET;

    if (FAILED(hr = MFCreateMediaTypeFromRepresentation(AM_MEDIA_TYPE_REPRESENTATION,
            &decoder->dmo_input_type, &media_type)))
        return hr;

    if (FAILED(IMFMediaType_GetUINT64(media_type, &MF_MT_FRAME_SIZE, &frame_size)))
        frame_size = 0;
    if (FAILED(IMFMediaType_GetUINT64(media_type, &MF_MT_FRAME_RATE, &frame_rate)))
    {
        /* WMV/ASF streams can omit an average frame rate; match the MF output default. */
        frame_rate = (UINT64)30000 << 32 | 1001;
    }
    width = frame_size >> 32;
    height = (UINT32)frame_size;
    subtype = get_dmo_subtype(decoder->output_types[type_index]);
    use_vih2 = IsEqualGUID(subtype, &MEDIASUBTYPE_YUY2)
            && type_index + 1 < decoder->output_type_count
            && IsEqualGUID(decoder->output_types[type_index], decoder->output_types[type_index + 1]);
    if (FAILED(hr = MFCalculateImageSize(decoder->output_types[type_index], width, height, &image_size)))
    {
        FIXME("Failed to get image size of subtype %s.\n", debugstr_guid(subtype));
        IMFMediaType_Release(media_type);
        return hr;
    }

    memset(type, 0, sizeof(*type));
    type->majortype = MFMediaType_Video;
    type->subtype = *subtype;
    type->bFixedSizeSamples = TRUE;
    type->bTemporalCompression = FALSE;
    type->lSampleSize = image_size;
    type->formattype = use_vih2 ? FORMAT_VideoInfo2 : FORMAT_VideoInfo;
    type->cbFormat = use_vih2 ? sizeof(VIDEOINFOHEADER2) : sizeof(VIDEOINFOHEADER);
    type->pbFormat = CoTaskMemAlloc(type->cbFormat);
    memset(type->pbFormat, 0, type->cbFormat);

    if (use_vih2)
    {
        info2 = (VIDEOINFOHEADER2 *)type->pbFormat;
        info2->rcSource.right = info2->rcTarget.right = width;
        info2->rcSource.bottom = info2->rcTarget.bottom = height;
        info2->dwPictAspectRatioX = width;
        info2->dwPictAspectRatioY = height;
        bmi = &info2->bmiHeader;
    }
    else
    {
        info = (VIDEOINFOHEADER *)type->pbFormat;
        info->rcSource.right = info->rcTarget.right = width;
        info->rcSource.bottom = info->rcTarget.bottom = height;
        bmi = &info->bmiHeader;
    }
    if (frame_rate)
    {
        REFERENCE_TIME *avg_time = use_vih2 ? &info2->AvgTimePerFrame : &info->AvgTimePerFrame;

        MFFrameRateToAverageTimePerFrame(frame_rate >> 32, (UINT32)frame_rate, (UINT64 *)avg_time);
    }
    bmi->biSize = sizeof(*bmi);
    bmi->biWidth  = width;
    bmi->biHeight = height;
    bmi->biPlanes = 1;
    bmi->biBitCount = get_subtype_bpp(subtype);
    bmi->biCompression = get_subtype_compression(subtype);
    bmi->biSizeImage = image_size;

    IMFMediaType_Release(media_type);
    return S_OK;
}

static HRESULT WINAPI media_object_SetInputType(IMediaObject *iface, DWORD index,
        const DMO_MEDIA_TYPE *type, DWORD flags)
{
    struct video_decoder *decoder = impl_from_IMediaObject(iface);
    IMFMediaType *media_type;

    TRACE("iface %p, index %lu, type %p, flags %#lx.\n", iface, index, type, flags);

    if (index > 0)
        return DMO_E_INVALIDSTREAMINDEX;

    if (!type)
    {
        if (flags & DMO_SET_TYPEF_CLEAR)
        {
            FreeMediaType(&decoder->dmo_input_type);
            memset(&decoder->dmo_input_type, 0, sizeof(decoder->dmo_input_type));
            if (decoder->winedmo_transform.handle)
            {
                winedmo_transform_destroy(decoder->winedmo_transform);
                decoder->winedmo_transform.handle = 0;
            }
            return S_OK;
        }
        return DMO_E_TYPE_NOT_ACCEPTED;
    }

    if (!IsEqualGUID(&type->majortype, &MEDIATYPE_Video))
        return DMO_E_TYPE_NOT_ACCEPTED;

    if (FAILED(MFCreateMediaTypeFromRepresentation(AM_MEDIA_TYPE_REPRESENTATION,
            (void *)type, &media_type)))
        return DMO_E_TYPE_NOT_ACCEPTED;
    IMFMediaType_Release(media_type);

    if (flags & DMO_SET_TYPEF_TEST_ONLY)
        return S_OK;

    FreeMediaType(&decoder->dmo_input_type);
    CopyMediaType(&decoder->dmo_input_type, type);
    if (decoder->winedmo_transform.handle)
    {
        winedmo_transform_destroy(decoder->winedmo_transform);
        decoder->winedmo_transform.handle = 0;
    }

    return S_OK;
}

/* Same subtype and frame size, the row order (sign of biHeight) aside. */
static BOOL dmo_output_type_same_frames(const DMO_MEDIA_TYPE *a, const DMO_MEDIA_TYPE *b)
{
    const BITMAPINFOHEADER *ha, *hb;

    if (!IsEqualGUID(&a->majortype, &b->majortype) || !IsEqualGUID(&a->subtype, &b->subtype)
            || !IsEqualGUID(&a->formattype, &b->formattype) || !a->pbFormat || !b->pbFormat)
        return FALSE;
    if (IsEqualGUID(&a->formattype, &FORMAT_VideoInfo)
            && a->cbFormat >= sizeof(VIDEOINFOHEADER) && b->cbFormat >= sizeof(VIDEOINFOHEADER))
    {
        ha = &((const VIDEOINFOHEADER *)a->pbFormat)->bmiHeader;
        hb = &((const VIDEOINFOHEADER *)b->pbFormat)->bmiHeader;
    }
    else if (IsEqualGUID(&a->formattype, &FORMAT_VideoInfo2)
            && a->cbFormat >= sizeof(VIDEOINFOHEADER2) && b->cbFormat >= sizeof(VIDEOINFOHEADER2))
    {
        ha = &((const VIDEOINFOHEADER2 *)a->pbFormat)->bmiHeader;
        hb = &((const VIDEOINFOHEADER2 *)b->pbFormat)->bmiHeader;
    }
    else
        return FALSE;

    return ha->biWidth == hb->biWidth && abs(ha->biHeight) == abs(hb->biHeight)
            && ha->biBitCount == hb->biBitCount && ha->biCompression == hb->biCompression;
}

static HRESULT WINAPI media_object_SetOutputType(IMediaObject *iface, DWORD index,
        const DMO_MEDIA_TYPE *type, DWORD flags)
{
    struct video_decoder *decoder = impl_from_IMediaObject(iface);
    IMFMediaType *media_type;
    unsigned int i;
    HRESULT hr;

    TRACE("iface %p, index %lu, type %p, flags %#lx,\n", iface, index, type, flags);

    if (index > 0)
        return DMO_E_INVALIDSTREAMINDEX;

    if (!type)
    {
        if (flags & DMO_SET_TYPEF_CLEAR)
        {
            FreeMediaType(&decoder->dmo_output_type);
            memset(&decoder->dmo_output_type, 0, sizeof(decoder->dmo_output_type));
            if (decoder->winedmo_transform.handle)
            {
                winedmo_transform_destroy(decoder->winedmo_transform);
                decoder->winedmo_transform.handle = 0;
            }
            return S_OK;
        }
        return E_POINTER;
    }

    if (IsEqualGUID(&decoder->dmo_input_type.majortype, &GUID_NULL))
        return DMO_E_TYPE_NOT_SET;

    if (!IsEqualGUID(&type->majortype, &MEDIATYPE_Video))
        return DMO_E_TYPE_NOT_ACCEPTED;

    for (i = 0; i < decoder->output_type_count; ++i)
        if (IsEqualGUID(&type->subtype, get_dmo_subtype(decoder->output_types[i])))
            break;
    if (i == decoder->output_type_count)
        return DMO_E_TYPE_NOT_ACCEPTED;

    if (FAILED(MFCreateMediaTypeFromRepresentation(AM_MEDIA_TYPE_REPRESENTATION,
            (void *)type, &media_type)))
        return DMO_E_TYPE_NOT_ACCEPTED;
    IMFMediaType_Release(media_type);

    if (flags & DMO_SET_TYPEF_TEST_ONLY)
        return S_OK;

    /* A running decoder already holds input (e.g. the keyframe): when only the
     * row order changes, as for a dynamic format change from a DirectDraw
     * sample, change its output format in place. */
    if (decoder->winedmo_transform.handle && dmo_output_type_same_frames(&decoder->dmo_output_type, type))
    {
        union winedmo_format *output_fmt;
        UINT32 output_size;

        if (FAILED(hr = create_mfvideoformat_from_dmo(type, &output_fmt, &output_size)))
            return hr;
        winedmo_transform_set_output_format(decoder->winedmo_transform, output_fmt, output_size);
        free(output_fmt);

        FreeMediaType(&decoder->dmo_output_type);
        CopyMediaType(&decoder->dmo_output_type, type);
        return S_OK;
    }

    FreeMediaType(&decoder->dmo_output_type);
    CopyMediaType(&decoder->dmo_output_type, type);

    /* Set up winedmo transform. */
    if (decoder->winedmo_transform.handle)
    {
        winedmo_transform_destroy(decoder->winedmo_transform);
        decoder->winedmo_transform.handle = 0;
    }
    {
        union winedmo_format *input_fmt = NULL, *output_fmt = NULL;
        UINT32 input_size, output_size;
        NTSTATUS status;

        if (FAILED(hr = create_mfvideoformat_from_dmo(&decoder->dmo_input_type, &input_fmt, &input_size)))
            goto done;
        if (FAILED(hr = create_mfvideoformat_from_dmo(&decoder->dmo_output_type, &output_fmt, &output_size)))
            goto done;

        status = winedmo_transform_create(MFMediaType_Video,
                input_fmt, input_size, output_fmt, output_size,
                &decoder->winedmo_transform);
        hr = status ? E_FAIL : S_OK;

done:
        free(output_fmt);
        free(input_fmt);
        if (FAILED(hr))
            return hr;
    }

    return S_OK;
}

static HRESULT WINAPI media_object_GetInputCurrentType(IMediaObject *iface, DWORD index, DMO_MEDIA_TYPE *type)
{
    struct video_decoder *decoder = impl_from_IMediaObject(iface);

    TRACE("iface %p, index %lu, type %p.\n", iface, index, type);

    if (index > 0)
        return DMO_E_INVALIDSTREAMINDEX;
    if (!type)
        return E_POINTER;
    if (IsEqualGUID(&decoder->dmo_input_type.majortype, &GUID_NULL))
        return DMO_E_TYPE_NOT_SET;

    return CopyMediaType(type, &decoder->dmo_input_type);
}

static HRESULT WINAPI media_object_GetOutputCurrentType(IMediaObject *iface, DWORD index, DMO_MEDIA_TYPE *type)
{
    struct video_decoder *decoder = impl_from_IMediaObject(iface);

    TRACE("iface %p, index %lu, type %p.\n", iface, index, type);

    if (index > 0)
        return DMO_E_INVALIDSTREAMINDEX;
    if (!type)
        return E_POINTER;
    if (IsEqualGUID(&decoder->dmo_output_type.majortype, &GUID_NULL))
        return DMO_E_TYPE_NOT_SET;

    return CopyMediaType(type, &decoder->dmo_output_type);
}

static HRESULT WINAPI media_object_GetInputSizeInfo(IMediaObject *iface, DWORD index, DWORD *size,
        DWORD *lookahead, DWORD *alignment)
{
    TRACE("iface %p, index %lu, size %p, lookahead %p, alignment %p.\n", iface, index, size,
            lookahead, alignment);

    if (index > 0)
        return DMO_E_INVALIDSTREAMINDEX;
    if (!size || !lookahead || !alignment)
        return E_POINTER;

    *size = 1;
    *lookahead = 0;
    *alignment = 1;
    return S_OK;
}

static HRESULT WINAPI media_object_GetOutputSizeInfo(IMediaObject *iface, DWORD index, DWORD *size, DWORD *alignment)
{
    struct video_decoder *decoder = impl_from_IMediaObject(iface);
    IMFMediaType *media_type;
    HRESULT hr;

    TRACE("iface %p, index %lu, size %p, alignment %p.\n", iface, index, size, alignment);

    if (index > 0)
        return DMO_E_INVALIDSTREAMINDEX;
    if (IsEqualGUID(&decoder->dmo_output_type.majortype, &GUID_NULL))
        return DMO_E_TYPE_NOT_SET;

    if (FAILED(hr = MFCreateMediaType(&media_type)))
        return hr;
    if (SUCCEEDED(hr = MFInitMediaTypeFromAMMediaType(media_type, &decoder->dmo_output_type))
            && SUCCEEDED(hr = IMFMediaType_GetUINT32(media_type, &MF_MT_SAMPLE_SIZE, (UINT32 *)size)))
        *alignment = 1;
    IMFMediaType_Release(media_type);

    return S_OK;
}

static HRESULT WINAPI media_object_GetInputMaxLatency(IMediaObject *iface, DWORD index, REFERENCE_TIME *latency)
{
    FIXME("iface %p, index %lu, latency %p stub!\n", iface, index, latency);
    return E_NOTIMPL;
}

static HRESULT WINAPI media_object_SetInputMaxLatency(IMediaObject *iface, DWORD index, REFERENCE_TIME latency)
{
    FIXME("iface %p, index %lu, latency %s stub!\n", iface, index, wine_dbgstr_longlong(latency));
    return E_NOTIMPL;
}

static HRESULT WINAPI media_object_Flush(IMediaObject *iface)
{
    struct video_decoder *decoder = impl_from_IMediaObject(iface);

    TRACE("iface %p.\n", iface);

    if (!decoder->winedmo_transform.handle)
        return DMO_E_TYPE_NOT_SET;

    decoder->sample_time = -1;
    decoder->last_input_time = INT64_MIN;
    if (winedmo_transform_flush(decoder->winedmo_transform))
        return E_FAIL;

    return S_OK;
}

static HRESULT WINAPI media_object_Discontinuity(IMediaObject *iface, DWORD index)
{
    TRACE("iface %p, index %lu.\n", iface, index);

    if (index > 0)
        return DMO_E_INVALIDSTREAMINDEX;

    return S_OK;
}

static HRESULT WINAPI media_object_AllocateStreamingResources(IMediaObject *iface)
{
    TRACE("iface %p.\n", iface);
    return S_OK;
}

static HRESULT WINAPI media_object_FreeStreamingResources(IMediaObject *iface)
{
    TRACE("iface %p.\n", iface);
    return S_OK;
}

static HRESULT WINAPI media_object_GetInputStatus(IMediaObject *iface, DWORD index, DWORD *flags)
{
    TRACE("iface %p, index %lu, flags %p.\n", iface, index, flags);

    if (index > 0)
        return DMO_E_INVALIDSTREAMINDEX;
    if (!flags)
        return E_POINTER;

    *flags = DMO_INPUT_STATUSF_ACCEPT_DATA;

    return S_OK;
}

static HRESULT WINAPI media_object_ProcessInput(IMediaObject *iface, DWORD index,
        IMediaBuffer *buffer, DWORD flags, REFERENCE_TIME timestamp, REFERENCE_TIME timelength)
{
    struct video_decoder *decoder = impl_from_IMediaObject(iface);
    BYTE *data;
    DWORD size;
    DWORD push_flags = 0;
    NTSTATUS status;
    HRESULT hr;

    TRACE("iface %p, index %lu, buffer %p, flags %#lx, timestamp %s, timelength %s.\n", iface,
             index, buffer, flags, wine_dbgstr_longlong(timestamp), wine_dbgstr_longlong(timelength));

    if (!decoder->winedmo_transform.handle)
        return DMO_E_TYPE_NOT_SET;

    if (FAILED(hr = IMediaBuffer_GetBufferAndLength(buffer, &data, &size)))
        return hr;

    if (flags & DMO_INPUT_DATA_BUFFERF_SYNCPOINT) push_flags |= WINEDMO_SAMPLE_FLAG_SYNC_POINT;
    if (flags & DMO_INPUT_DATA_BUFFERF_DISCONTINUITY) push_flags |= WINEDMO_SAMPLE_FLAG_DISCONTINUITY;

    if ((flags & DMO_INPUT_DATA_BUFFERF_TIME) && decoder->sample_time != -1
            && timestamp + 2000000 < decoder->sample_time
            && decoder->last_input_time != INT64_MIN && timestamp + 2000000 < decoder->last_input_time)
    {
        TRACE("Resetting decoder timeline on backward DMO input timestamp %s -> %s.\n",
                wine_dbgstr_longlong(decoder->last_input_time), wine_dbgstr_longlong(timestamp));
        decoder->sample_time = -1;
        winedmo_transform_flush(decoder->winedmo_transform);
        push_flags |= WINEDMO_SAMPLE_FLAG_DISCONTINUITY;
    }
    if (flags & DMO_INPUT_DATA_BUFFERF_TIME)
        decoder->last_input_time = timestamp;

    status = winedmo_transform_push_input(decoder->winedmo_transform, data, size,
            (flags & DMO_INPUT_DATA_BUFFERF_TIME) ? timestamp : INT64_MIN,
            INT64_MIN,
            (flags & DMO_INPUT_DATA_BUFFERF_TIMELENGTH) ? timelength : INT64_MIN,
            push_flags);
    if (status == STATUS_DEVICE_BUSY) return S_FALSE;
    return status ? E_FAIL : S_OK;
}

static HRESULT WINAPI media_object_ProcessOutput(IMediaObject *iface, DWORD flags, DWORD count,
        DMO_OUTPUT_DATA_BUFFER *buffers, DWORD *status)
{
    struct video_decoder *decoder = impl_from_IMediaObject(iface);
    IMediaBuffer *ibuffer = buffers[0].pBuffer;
    BYTE *data;
    DWORD max_size;
    UINT32 out_size;
    INT64 pts, duration;
    INT64 output_pts, output_dur;
    DWORD out_flags;
    NTSTATUS ntstatus;
    HRESULT hr;

    TRACE("iface %p, flags %#lx, count %lu, buffers %p, status %p.\n", iface, flags, count, buffers, status);

    if (!decoder->winedmo_transform.handle)
        return DMO_E_TYPE_NOT_SET;

    *status = buffers[0].dwStatus = 0;

    if (FAILED(hr = IMediaBuffer_GetMaxLength(ibuffer, &max_size)))
        return hr;
    if (FAILED(hr = IMediaBuffer_GetBufferAndLength(ibuffer, &data, NULL)))
        return hr;

retry:
    out_size = max_size;
    ntstatus = winedmo_transform_get_output(decoder->winedmo_transform, data, &out_size,
            &pts, &duration, &out_flags);

    if (!ntstatus && (out_flags & WINEDMO_SAMPLE_FLAG_FORMAT_CHANGED))
        goto retry;

    if (!ntstatus)
    {
        flip_bottom_up_rgb_rows(data, out_size, &decoder->dmo_output_type);
        fill_32bit_alpha(data, out_size, &decoder->dmo_output_type);
        IMediaBuffer_SetLength(ibuffer, out_size);
        buffers[0].dwStatus = DMO_OUTPUT_DATA_BUFFERF_SYNCPOINT;
        output_dur = duration > 0 ? duration : dmo_output_sample_duration(&decoder->dmo_output_type);
        output_pts = clamp_runaway_video_pts(decoder, pts, output_dur);
        if (output_pts != INT64_MIN)
        {
            video_decoder_update_observed_duration(decoder, output_pts, &output_dur);
            buffers[0].rtTimestamp = output_pts;
            buffers[0].dwStatus |= DMO_OUTPUT_DATA_BUFFERF_TIME;
            if (output_dur != INT64_MIN) decoder->sample_time = output_pts + output_dur;
        }
        if (output_dur != INT64_MIN)
        {
            buffers[0].rtTimelength = output_dur;
            buffers[0].dwStatus |= DMO_OUTPUT_DATA_BUFFERF_TIMELENGTH;
        }
        if (out_flags & WINEDMO_SAMPLE_FLAG_INCOMPLETE)
            buffers[0].dwStatus |= DMO_OUTPUT_DATA_BUFFERF_INCOMPLETE;
        return S_OK;
    }
    else if (ntstatus == STATUS_MORE_PROCESSING_REQUIRED)
        return S_FALSE;

    return E_FAIL;
}

static HRESULT WINAPI media_object_Lock(IMediaObject *iface, LONG lock)
{
    FIXME("iface %p, lock %ld stub!\n", iface, lock);
    return E_NOTIMPL;
}

static const IMediaObjectVtbl media_object_vtbl =
{
    media_object_QueryInterface,
    media_object_AddRef,
    media_object_Release,
    media_object_GetStreamCount,
    media_object_GetInputStreamInfo,
    media_object_GetOutputStreamInfo,
    media_object_GetInputType,
    media_object_GetOutputType,
    media_object_SetInputType,
    media_object_SetOutputType,
    media_object_GetInputCurrentType,
    media_object_GetOutputCurrentType,
    media_object_GetInputSizeInfo,
    media_object_GetOutputSizeInfo,
    media_object_GetInputMaxLatency,
    media_object_SetInputMaxLatency,
    media_object_Flush,
    media_object_Discontinuity,
    media_object_AllocateStreamingResources,
    media_object_FreeStreamingResources,
    media_object_GetInputStatus,
    media_object_ProcessInput,
    media_object_ProcessOutput,
    media_object_Lock,
};

static inline struct video_decoder *impl_from_IPropertyBag(IPropertyBag *iface)
{
    return CONTAINING_RECORD(iface, struct video_decoder, IPropertyBag_iface);
}

static HRESULT WINAPI property_bag_QueryInterface(IPropertyBag *iface, REFIID iid, void **out)
{
    return IUnknown_QueryInterface(impl_from_IPropertyBag(iface)->outer, iid, out);
}

static ULONG WINAPI property_bag_AddRef(IPropertyBag *iface)
{
    return IUnknown_AddRef(impl_from_IPropertyBag(iface)->outer);
}

static ULONG WINAPI property_bag_Release(IPropertyBag *iface)
{
    return IUnknown_Release(impl_from_IPropertyBag(iface)->outer);
}

static HRESULT WINAPI property_bag_Read(IPropertyBag *iface, const WCHAR *prop_name, VARIANT *value,
        IErrorLog *error_log)
{
    FIXME("iface %p, prop_name %s, value %p, error_log %p stub!\n", iface, debugstr_w(prop_name), value, error_log);
    return E_NOTIMPL;
}

static HRESULT WINAPI property_bag_Write(IPropertyBag *iface, const WCHAR *prop_name, VARIANT *value)
{
    FIXME("iface %p, prop_name %s, value %p stub!\n", iface, debugstr_w(prop_name), value);
    return S_OK;
}

static const IPropertyBagVtbl property_bag_vtbl =
{
    property_bag_QueryInterface,
    property_bag_AddRef,
    property_bag_Release,
    property_bag_Read,
    property_bag_Write,
};

static inline struct video_decoder *impl_from_IPropertyStore(IPropertyStore *iface)
{
    return CONTAINING_RECORD(iface, struct video_decoder, IPropertyStore_iface);
}

static HRESULT WINAPI property_store_QueryInterface(IPropertyStore *iface, REFIID iid, void **out)
{
    return IUnknown_QueryInterface(impl_from_IPropertyStore(iface)->outer, iid, out);
}

static ULONG WINAPI property_store_AddRef(IPropertyStore *iface)
{
    return IUnknown_AddRef(impl_from_IPropertyStore(iface)->outer);
}

static ULONG WINAPI property_store_Release(IPropertyStore *iface)
{
    return IUnknown_Release(impl_from_IPropertyStore(iface)->outer);
}

static HRESULT WINAPI property_store_GetCount(IPropertyStore *iface, DWORD *count)
{
    FIXME("iface %p, count %p stub!\n", iface, count);
    return E_NOTIMPL;
}

static HRESULT WINAPI property_store_GetAt(IPropertyStore *iface, DWORD index, PROPERTYKEY *key)
{
    FIXME("iface %p, index %lu, key %p stub!\n", iface, index, key);
    return E_NOTIMPL;
}

static HRESULT WINAPI property_store_GetValue(IPropertyStore *iface, REFPROPERTYKEY key, PROPVARIANT *value)
{
    FIXME("iface %p, key %p, value %p stub!\n", iface, key, value);
    return E_NOTIMPL;
}

static HRESULT WINAPI property_store_SetValue(IPropertyStore *iface, REFPROPERTYKEY key, REFPROPVARIANT value)
{
    FIXME("iface %p, key %p, value %p stub!\n", iface, key, value);
    return E_NOTIMPL;
}

static HRESULT WINAPI property_store_Commit(IPropertyStore *iface)
{
    FIXME("iface %p stub!\n", iface);
    return E_NOTIMPL;
}

static const IPropertyStoreVtbl property_store_vtbl =
{
    property_store_QueryInterface,
    property_store_AddRef,
    property_store_Release,
    property_store_GetCount,
    property_store_GetAt,
    property_store_GetValue,
    property_store_SetValue,
    property_store_Commit,
};

static HRESULT video_decoder_create_with_types(const GUID *const *input_types, UINT input_type_count,
        const GUID *const *output_types, UINT output_type_count, IUnknown *outer, struct video_decoder **out)
{
    struct video_decoder *decoder;
    HRESULT hr;

    if (!(decoder = calloc(1, sizeof(*decoder))))
        return E_OUTOFMEMORY;

    decoder->IUnknown_inner.lpVtbl = &unknown_vtbl;
    decoder->IMFTransform_iface.lpVtbl = &transform_vtbl;
    decoder->refcount = 1;
    decoder->outer = outer ? outer : &decoder->IUnknown_inner;

    decoder->input_type_count = input_type_count;
    decoder->input_types = input_types;
    decoder->output_type_count = output_type_count;
    decoder->output_types = output_types;
    decoder->default_output_type_count = output_type_count;
    decoder->default_output_types = output_types;
    decoder->last_output_pts = INT64_MIN;
    decoder->last_input_time = INT64_MIN;

    if (FAILED(hr = MFCreateMediaType(&decoder->stream_type)))
        goto failed;
    if (FAILED(hr = MFCreateAttributes(&decoder->attributes, 16)))
        goto failed;
    if (FAILED(hr = IMFAttributes_SetUINT32(decoder->attributes, &MF_LOW_LATENCY, FALSE))
            || FAILED(hr = IMFAttributes_SetUINT32(decoder->attributes, &MF_SA_D3D_AWARE, TRUE))
            || FAILED(hr = IMFAttributes_SetUINT32(decoder->attributes, &MF_SA_D3D11_AWARE, TRUE))
            || FAILED(hr = IMFAttributes_SetUINT32(decoder->attributes,
                    &MFT_DECODER_EXPOSE_OUTPUT_TYPES_IN_NATIVE_ORDER, FALSE)))
        goto failed;

    {
        const char *sgi;

        /* Phantom Blade Zero: 4K cutscene playback freezes through the D3D11 path. */
        if ((sgi = getenv("SteamGameId")) && !strcmp(sgi, "4115450"))
        {
            FIXME("HACK: setting MF_SA_D3D11_AWARE to FALSE.\n");
            IMFAttributes_SetUINT32(decoder->attributes, &MF_SA_D3D11_AWARE, FALSE);
        }
    }

    if (FAILED(hr = MFCreateAttributes(&decoder->output_attributes, 0)))
        goto failed;
    if (FAILED(hr = MFCreateVideoSampleAllocatorEx(&IID_IMFVideoSampleAllocatorEx, (void **)&decoder->allocator)))
        goto failed;
    if (FAILED(hr = MFCreateSampleCopierMFT(&decoder->copier)))
        goto failed;

    *out = decoder;
    TRACE("Created decoder %p\n", decoder);
    return S_OK;

failed:
    if (decoder->allocator)
        IMFVideoSampleAllocatorEx_Release(decoder->allocator);
    if (decoder->output_attributes)
        IMFAttributes_Release(decoder->output_attributes);
    if (decoder->attributes)
        IMFAttributes_Release(decoder->attributes);
    if (decoder->stream_type)
        IMFMediaType_Release(decoder->stream_type);
    free(decoder);
    return hr;
}

static const GUID MFVideoFormat_mp4v = {MAKEFOURCC('m','p','4','v'), 0x0000, 0x0010,
        {0x80, 0x00, 0x00, 0xaa, 0x00, 0x38, 0x9b, 0x71}};
static const GUID MFVideoFormat_DIVX = {MAKEFOURCC('D','I','V','X'), 0x0000, 0x0010,
        {0x80, 0x00, 0x00, 0xaa, 0x00, 0x38, 0x9b, 0x71}};
static const GUID MFVideoFormat_DX50 = {MAKEFOURCC('D','X','5','0'), 0x0000, 0x0010,
        {0x80, 0x00, 0x00, 0xaa, 0x00, 0x38, 0x9b, 0x71}};
static const GUID MFVideoFormat_FMP4 = {MAKEFOURCC('F','M','P','4'), 0x0000, 0x0010,
        {0x80, 0x00, 0x00, 0xaa, 0x00, 0x38, 0x9b, 0x71}};
static const GUID MFVideoFormat_XVID = {MAKEFOURCC('X','V','I','D'), 0x0000, 0x0010,
        {0x80, 0x00, 0x00, 0xaa, 0x00, 0x38, 0x9b, 0x71}};

static const GUID *const h264_decoder_input_types[] =
{
    &MFVideoFormat_H264,
    &MFVideoFormat_H264_ES,
    &MFVideoFormat_DIVX,
    &MFVideoFormat_DX50,
    &MFVideoFormat_FMP4,
    &MFVideoFormat_M4S2,
    &MFVideoFormat_MP4S,
    &MFVideoFormat_MP4V,
    &MFVideoFormat_XVID,
    &MFVideoFormat_mp4v,
};

HRESULT h264_decoder_create_aggregated(IUnknown *outer, REFIID riid, void **out)
{
    struct video_decoder *decoder;
    HRESULT hr;

    TRACE("outer %p, riid %s, out %p.\n", outer, debugstr_guid(riid), out);

    if (FAILED(hr = video_decoder_create_with_types(h264_decoder_input_types, ARRAY_SIZE(h264_decoder_input_types),
            video_decoder_output_types, ARRAY_SIZE(video_decoder_output_types), outer, &decoder)))
        return hr;

    if (FAILED(hr = IMFAttributes_SetUINT32(decoder->attributes, &CODECAPI_AVDecVideoAcceleration_H264, TRUE)))
    {
        IMFTransform_Release(&decoder->IMFTransform_iface);
        return hr;
    }

    decoder->input_info.dwFlags = MFT_INPUT_STREAM_WHOLE_SAMPLES | MFT_INPUT_STREAM_SINGLE_SAMPLE_PER_BUFFER
            | MFT_INPUT_STREAM_FIXED_SAMPLE_SIZE;
    decoder->input_info.cbSize = 0x1000;
    decoder->output_info.dwFlags = MFT_OUTPUT_STREAM_WHOLE_SAMPLES | MFT_OUTPUT_STREAM_SINGLE_SAMPLE_PER_BUFFER
            | MFT_OUTPUT_STREAM_FIXED_SAMPLE_SIZE;
    decoder->output_info.cbSize = 1920 * 1088 * 2;
    decoder->IMediaObject_iface.lpVtbl = &media_object_vtbl;

    TRACE("Created h264 transform %p.\n", &decoder->IMFTransform_iface);

    if (outer)
    {
        if (!IsEqualGUID(riid, &IID_IUnknown))
        {
            IUnknown_Release(&decoder->IUnknown_inner);
            *out = NULL;
            return E_NOINTERFACE;
        }

        *out = &decoder->IUnknown_inner;
        return S_OK;
    }

    hr = IMFTransform_QueryInterface(&decoder->IMFTransform_iface, riid, out);
    IMFTransform_Release(&decoder->IMFTransform_iface);
    return hr;
}

HRESULT h264_decoder_create(REFIID riid, void **out)
{
    return h264_decoder_create_aggregated(NULL, riid, out);
}

extern GUID MFVideoFormat_IV50;
static const GUID MFVideoFormat_IV31 = {MAKEFOURCC('I','V','3','1'), 0x0000, 0x0010,
        {0x80, 0x00, 0x00, 0xaa, 0x00, 0x38, 0x9b, 0x71}};
static const GUID MFVideoFormat_IV32 = {MAKEFOURCC('I','V','3','2'), 0x0000, 0x0010,
        {0x80, 0x00, 0x00, 0xaa, 0x00, 0x38, 0x9b, 0x71}};
static const GUID *const iv50_decoder_input_types[] =
{
    &MFVideoFormat_IV50,
    &MFVideoFormat_IV31,
    &MFVideoFormat_IV32,
};
static const GUID *const iv50_decoder_output_types[] =
{
    &MFVideoFormat_YV12,
    &MFVideoFormat_YUY2,
    &MFVideoFormat_NV11,
    &MFVideoFormat_NV12,
    &MFVideoFormat_RGB32,
    &MFVideoFormat_RGB24,
    &MFVideoFormat_RGB565,
    &MFVideoFormat_RGB555,
    &MFVideoFormat_RGB8,
};

HRESULT WINAPI winedmo_create_video_decoder(IMFTransform **out)
{
    struct video_decoder *decoder;
    HRESULT hr;

    TRACE("out %p.\n", out);

    if (FAILED(hr = video_decoder_create_with_types(iv50_decoder_input_types, ARRAY_SIZE(iv50_decoder_input_types),
            iv50_decoder_output_types, ARRAY_SIZE(iv50_decoder_output_types), NULL, &decoder)))
        return hr;

    TRACE("Created iv50 transform %p.\n", &decoder->IMFTransform_iface);

    *out = &decoder->IMFTransform_iface;
    return S_OK;
}

extern const GUID MEDIASUBTYPE_VC1S;
extern const GUID MEDIASUBTYPE_WMV_Unknown;
static const GUID MFVideoFormat_mp43 = {MAKEFOURCC('m','p','4','3'), 0x0000, 0x0010,
        {0x80, 0x00, 0x00, 0xaa, 0x00, 0x38, 0x9b, 0x71}};
static const GUID MFVideoFormat_MP42 = {MAKEFOURCC('M','P','4','2'), 0x0000, 0x0010,
        {0x80, 0x00, 0x00, 0xaa, 0x00, 0x38, 0x9b, 0x71}};
static const GUID MFVideoFormat_mp42 = {MAKEFOURCC('m','p','4','2'), 0x0000, 0x0010,
        {0x80, 0x00, 0x00, 0xaa, 0x00, 0x38, 0x9b, 0x71}};
static const GUID *const wmv_decoder_input_types[] =
{
    &MEDIASUBTYPE_WMV1,
    &MEDIASUBTYPE_WMV2,
    &MEDIASUBTYPE_WMVA,
    &MEDIASUBTYPE_WMVP,
    &MEDIASUBTYPE_WVP2,
    &MEDIASUBTYPE_WMV_Unknown,
    &MEDIASUBTYPE_WVC1,
    &MEDIASUBTYPE_WMV3,
    &MEDIASUBTYPE_VC1S,
    &MFVideoFormat_theora,
    &MFVideoFormat_AV1,
    &MFVideoFormat_VP90,
    &MFVideoFormat_MP43,
    &MFVideoFormat_mp43,
    &MFVideoFormat_MP42,
    &MFVideoFormat_mp42,
};
static const GUID *const wmv_decoder_output_types[] =
{
    &MFVideoFormat_NV12,
    &MFVideoFormat_YV12,
    &MFVideoFormat_IYUV,
    &MFVideoFormat_I420,
    &MFVideoFormat_YUY2,
    &MFVideoFormat_UYVY,
    &MFVideoFormat_YVYU,
    &MFVideoFormat_NV11,
    &MFVideoFormat_RGB32,
    &MFVideoFormat_RGB24,
    &MFVideoFormat_RGB565,
    &MFVideoFormat_RGB555,
    &MFVideoFormat_RGB8,
};

HRESULT wmv_decoder_create(IUnknown *outer, IUnknown **out)
{
    struct video_decoder *decoder;
    HRESULT hr;

    TRACE("outer %p, out %p.\n", outer, out);

    if (FAILED(hr = video_decoder_create_with_types(wmv_decoder_input_types, ARRAY_SIZE(wmv_decoder_input_types),
            wmv_decoder_output_types, ARRAY_SIZE(wmv_decoder_output_types), outer, &decoder)))
        return hr;

    decoder->IMediaObject_iface.lpVtbl = &media_object_vtbl;
    decoder->IPropertyBag_iface.lpVtbl = &property_bag_vtbl;
    decoder->IPropertyStore_iface.lpVtbl = &property_store_vtbl;

    TRACE("Created wmv transform %p, media object %p.\n",
            &decoder->IMFTransform_iface, &decoder->IMediaObject_iface);

    *out = &decoder->IUnknown_inner;
    return S_OK;
}

/* The WMV decoder MFT without COM, for callers such as mpg4c32's Video for
 * Windows driver, which runs on application threads that may not have
 * initialized COM. */
HRESULT WINAPI winedmo_create_wmv_decoder(IMFTransform **out)
{
    IUnknown *unknown;
    HRESULT hr;

    TRACE("out %p.\n", out);

    if (FAILED(hr = wmv_decoder_create(NULL, &unknown)))
        return hr;
    hr = IUnknown_QueryInterface(unknown, &IID_IMFTransform, (void **)out);
    IUnknown_Release(unknown);
    return hr;
}
