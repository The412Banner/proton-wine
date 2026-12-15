/*
 * File name suggestions for the file dialogs
 *
 * The file name box of both dialogs gets the shell's autocomplete object,
 * like SHAutoComplete gives it on Windows. The source lists the entries of
 * the folder the dialog shows, or of the folder typed so far ("sub\" or
 * "C:\dir\"). Like Windows, it lists every file and folder (or only folders
 * when FOS_PICKFOLDERS is set), whatever the file type filter, and leaves
 * out hidden ones.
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
#include <string.h>

#define COBJMACROS

#include "windef.h"
#include "winbase.h"
#include "wingdi.h"
#include "winuser.h"
#include "commctrl.h"
#include "commdlg.h"
#include "objbase.h"
#include "shlobj.h"
#include "shldisp.h"
#include "shlguid.h"
#include "shlwapi.h"

#include "cdlg.h"

#include "wine/debug.h"

WINE_DEFAULT_DEBUG_CHANNEL(commdlg);

static const WCHAR source_prop[] = L"Wine.FileNameSource";

struct name_source
{
    IEnumString IEnumString_iface;
    IACList IACList_iface;
    LONG ref;
    HWND edit;
    /* not a reference: the autocomplete object owns this source */
    IAutoCompleteDropDown *dropdown;
    WCHAR *folder;      /* the dialog's folder, NULL outside the file system */
    WCHAR *expand;      /* a typed prefix ending in '\', or NULL */
    BOOL dirs_only;
    HANDLE find;
    WIN32_FIND_DATAW data;
    BOOL have_data;
    BOOL started;
};

static inline struct name_source *impl_from_IEnumString(IEnumString *iface)
{
    return CONTAINING_RECORD(iface, struct name_source, IEnumString_iface);
}

static inline struct name_source *impl_from_IACList(IACList *iface)
{
    return CONTAINING_RECORD(iface, struct name_source, IACList_iface);
}

static void close_find(struct name_source *src)
{
    if (src->find != INVALID_HANDLE_VALUE)
    {
        FindClose(src->find);
        src->find = INVALID_HANDLE_VALUE;
    }
    src->have_data = FALSE;
    src->started = FALSE;
}

static void advance_find(struct name_source *src)
{
    if (src->find == INVALID_HANDLE_VALUE)
    {
        src->have_data = FALSE;
        return;
    }
    if (!FindNextFileW(src->find, &src->data))
    {
        FindClose(src->find);
        src->find = INVALID_HANDLE_VALUE;
        src->have_data = FALSE;
    }
}

static void open_find(struct name_source *src)
{
    const WCHAR *prefix = src->expand ? src->expand : L"";
    WCHAR *pattern = NULL;
    DWORD old_mode = 0;
    BOOL changed_mode;
    size_t len;
    HANDLE find;

    src->started = TRUE;
    /* FILEDLG95_ValidatePathAction rejects '/', so only expand Windows '\' paths */
    if (src->expand && wcschr(src->expand, '/')) return;

    if (src->expand && (!PathIsRelativeW(src->expand) || src->expand[0] == '\\'))
    {
        if (src->expand[0] == '\\' && src->expand[1] != '\\')
        {
            /* "\dir\" is relative to the root of the dialog's folder (drive or UNC share),
               which need not be the process's current drive in the item dialog */
            if (src->folder && src->folder[0] && src->folder[1] == ':')
            {
                len = wcslen(src->expand) + 5;
                if (!(pattern = malloc(len * sizeof(WCHAR)))) return;
                pattern[0] = src->folder[0];
                pattern[1] = ':';
                wcscpy(pattern + 2, src->expand);
            }
            else if (src->folder && src->folder[0] == '\\' && src->folder[1] == '\\')
            {
                const WCHAR *server_end = wcschr(src->folder + 2, '\\');
                const WCHAR *share_end = (server_end && server_end[1]) ? wcschr(server_end + 1, '\\') : NULL;
                size_t root_len = share_end ? (size_t)(share_end - src->folder)
                        : ((server_end && server_end[1]) ? wcslen(src->folder) : 0);

                if (!root_len) return;
                len = root_len + wcslen(src->expand) + 3;
                if (!(pattern = malloc(len * sizeof(WCHAR)))) return;
                memcpy(pattern, src->folder, root_len * sizeof(WCHAR));
                wcscpy(pattern + root_len, src->expand);
            }
            else return;
        }
        else
        {
            len = wcslen(src->expand) + 3;
            if (!(pattern = malloc(len * sizeof(WCHAR)))) return;
            wcscpy(pattern, src->expand);
        }
    }
    else
    {
        if (!src->folder) return;
        len = wcslen(src->folder) + wcslen(prefix) + 4;
        if (!(pattern = malloc(len * sizeof(WCHAR)))) return;
        wcscpy(pattern, src->folder);
        if (*prefix)
        {
            if (pattern[0] && pattern[wcslen(pattern) - 1] != '\\')
                wcscat(pattern, L"\\");
            wcscat(pattern, prefix);
        }
    }
    if (pattern[0] && pattern[wcslen(pattern) - 1] != '\\')
        wcscat(pattern, L"\\");
    wcscat(pattern, L"*");

    changed_mode = SetThreadErrorMode(SEM_FAILCRITICALERRORS, &old_mode);
    find = FindFirstFileExW(pattern, FindExInfoBasic, &src->data, FindExSearchNameMatch, NULL,
                            FIND_FIRST_EX_LARGE_FETCH);
    if (changed_mode) SetThreadErrorMode(old_mode, NULL);

    TRACE("%s: %p\n", debugstr_w(pattern), find);
    free(pattern);
    if (find == INVALID_HANDLE_VALUE) return;
    src->find = find;
    src->have_data = TRUE;
}

static BOOL next_entry(struct name_source *src)
{
    if (!src->started) open_find(src);
    while (src->have_data)
    {
        const WCHAR *name = src->data.cFileName;

        if (wcscmp(name, L".") && wcscmp(name, L"..")
                && !(src->data.dwFileAttributes & FILE_ATTRIBUTE_HIDDEN)
                && (!src->dirs_only || (src->data.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)))
            return TRUE;
        advance_find(src);
    }
    return FALSE;
}

static HRESULT WINAPI source_QueryInterface(IEnumString *iface, REFIID riid, void **out)
{
    struct name_source *src = impl_from_IEnumString(iface);

    if (IsEqualIID(riid, &IID_IUnknown) || IsEqualIID(riid, &IID_IEnumString))
        *out = &src->IEnumString_iface;
    else if (IsEqualIID(riid, &IID_IACList))
        *out = &src->IACList_iface;
    else
    {
        *out = NULL;
        return E_NOINTERFACE;
    }
    IUnknown_AddRef((IUnknown *)*out);
    return S_OK;
}

static ULONG WINAPI source_AddRef(IEnumString *iface)
{
    struct name_source *src = impl_from_IEnumString(iface);
    return InterlockedIncrement(&src->ref);
}

static ULONG WINAPI source_Release(IEnumString *iface)
{
    struct name_source *src = impl_from_IEnumString(iface);
    ULONG ref = InterlockedDecrement(&src->ref);

    if (!ref)
    {
        if (src->edit && GetPropW(src->edit, source_prop) == src)
            RemovePropW(src->edit, source_prop);
        close_find(src);
        free(src->folder);
        free(src->expand);
        free(src);
    }
    return ref;
}

static HRESULT WINAPI source_Next(IEnumString *iface, ULONG count, LPOLESTR *out, ULONG *fetched)
{
    struct name_source *src = impl_from_IEnumString(iface);
    const WCHAR *prefix = src->expand ? src->expand : L"";
    size_t prefix_len = wcslen(prefix);
    ULONG done = 0;

    while (done < count && next_entry(src))
    {
        size_t name_len = wcslen(src->data.cFileName);
        WCHAR *str = CoTaskMemAlloc((prefix_len + name_len + 1) * sizeof(WCHAR));

        if (!str)
        {
            while (done) CoTaskMemFree(out[--done]);
            if (fetched) *fetched = 0;
            return E_OUTOFMEMORY;
        }
        memcpy(str, prefix, prefix_len * sizeof(WCHAR));
        memcpy(str + prefix_len, src->data.cFileName, (name_len + 1) * sizeof(WCHAR));
        out[done++] = str;
        advance_find(src);
    }
    if (fetched) *fetched = done;
    return done == count ? S_OK : S_FALSE;
}

static HRESULT WINAPI source_Skip(IEnumString *iface, ULONG count)
{
    struct name_source *src = impl_from_IEnumString(iface);
    ULONG done = 0;

    while (done < count && next_entry(src))
    {
        advance_find(src);
        done++;
    }
    return done == count ? S_OK : S_FALSE;
}

/* the autocomplete object resets before every new listing, and before
   Expand when the typed text has a folder in it, so this starts over in the
   dialog's folder; the directory is read again on the next Next */
static HRESULT WINAPI source_Reset(IEnumString *iface)
{
    struct name_source *src = impl_from_IEnumString(iface);

    close_find(src);
    free(src->expand);
    src->expand = NULL;
    return S_OK;
}

static HRESULT WINAPI source_Clone(IEnumString *iface, IEnumString **out)
{
    *out = NULL;
    return E_NOTIMPL;
}

static const IEnumStringVtbl source_vtbl =
{
    source_QueryInterface,
    source_AddRef,
    source_Release,
    source_Next,
    source_Skip,
    source_Reset,
    source_Clone,
};

static HRESULT WINAPI aclist_QueryInterface(IACList *iface, REFIID riid, void **out)
{
    struct name_source *src = impl_from_IACList(iface);
    return source_QueryInterface(&src->IEnumString_iface, riid, out);
}

static ULONG WINAPI aclist_AddRef(IACList *iface)
{
    struct name_source *src = impl_from_IACList(iface);
    return source_AddRef(&src->IEnumString_iface);
}

static ULONG WINAPI aclist_Release(IACList *iface)
{
    struct name_source *src = impl_from_IACList(iface);
    return source_Release(&src->IEnumString_iface);
}

/* str is the text typed up to and including its last \ or / */
static HRESULT WINAPI aclist_Expand(IACList *iface, LPCOLESTR str)
{
    struct name_source *src = impl_from_IACList(iface);
    WCHAR *expand = NULL;

    TRACE("%s\n", debugstr_w(str));
    if (str && !(expand = wcsdup(str))) return E_OUTOFMEMORY;
    close_find(src);
    free(src->expand);
    src->expand = expand;
    return S_OK;
}

static const IACListVtbl aclist_vtbl =
{
    aclist_QueryInterface,
    aclist_AddRef,
    aclist_Release,
    aclist_Expand,
};

static WCHAR *folder_path(PCIDLIST_ABSOLUTE pidl)
{
    WCHAR path[MAX_PATH];

    if (!pidl || !SHGetPathFromIDListW(pidl, path) || !path[0]) return NULL;
    return wcsdup(path);
}

/* the file name control is an edit, or a ComboBoxEx with an edit in it */
static HWND name_edit(HWND control)
{
    WCHAR class[32];

    if (!control) return NULL;
    if (GetClassNameW(control, class, ARRAY_SIZE(class)) && !wcsicmp(class, WC_COMBOBOXEXW))
        return (HWND)SendMessageW(control, CBEM_GETEDITCONTROL, 0, 0);
    return control;
}

/* Give the file name control suggestions from the folder pidl. */
void COMDLG32_FileNameAutoComplete(HWND control, PCIDLIST_ABSOLUTE pidl, BOOL dirs_only)
{
    HWND edit = name_edit(control);
    struct name_source *src;
    IAutoComplete2 *ac;
    HRESULT hr;

    if (!edit || GetPropW(edit, source_prop)) return;
    if (!(src = calloc(1, sizeof(*src)))) return;
    src->IEnumString_iface.lpVtbl = &source_vtbl;
    src->IACList_iface.lpVtbl = &aclist_vtbl;
    src->ref = 1;
    src->folder = folder_path(pidl);
    src->dirs_only = dirs_only;
    src->find = INVALID_HANDLE_VALUE;

    /* SHCoCreateInstance creates shell32's autocomplete directly on this
       thread, so it works even when the caller is in an MTA (e.g. Unity). */
    hr = SHCoCreateInstance(NULL, &CLSID_AutoComplete, NULL, &IID_IAutoComplete2, (void **)&ac);
    if (FAILED(hr))
    {
        WARN("no autocomplete object, %#lx\n", hr);
        source_Release(&src->IEnumString_iface);
        return;
    }

    /* Windows suggests, but does not complete the text in place */
    IAutoComplete2_SetOptions(ac, ACO_AUTOSUGGEST);
    hr = IAutoComplete2_Init(ac, edit, (IUnknown *)&src->IEnumString_iface, NULL, NULL);
    if (SUCCEEDED(hr))
    {
        src->edit = edit;
        SetPropW(edit, source_prop, src);
        if (SUCCEEDED(IAutoComplete2_QueryInterface(ac, &IID_IAutoCompleteDropDown, (void **)&src->dropdown)))
            IAutoCompleteDropDown_Release(src->dropdown);
    }
    else
        WARN("autocomplete Init failed, %#lx\n", hr);

    /* the edit control keeps the autocomplete object, and it the source */
    IAutoComplete2_Release(ac);
    source_Release(&src->IEnumString_iface);
}

/* The dialog moved to the folder pidl. */
void COMDLG32_FileNameAutoCompleteFolder(HWND control, PCIDLIST_ABSOLUTE pidl)
{
    HWND edit = name_edit(control);
    struct name_source *src;
    WCHAR *path;

    if (!edit || !(src = GetPropW(edit, source_prop))) return;
    path = folder_path(pidl);
    if (path && src->folder && !wcscmp(path, src->folder))
    {
        free(path);
        return;
    }
    TRACE("%s\n", debugstr_w(path));
    free(src->folder);
    src->folder = path;
    free(src->expand);
    src->expand = NULL;
    close_find(src);
    SendMessageW(edit, CB_SHOWDROPDOWN, FALSE, 0);
    if (src->dropdown) IAutoCompleteDropDown_ResetEnumerator(src->dropdown);
}
