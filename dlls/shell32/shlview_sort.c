/*
 * Sorting and per-folder sort order of the shell view
 *
 * Owns the shell view's list-view comparator, details-header sort arrows,
 * background-menu radio state and per-folder persistence under
 * HKCU\Software\Wine\Shell\FolderSort (one value per folder named after its
 * desktop-absolute parsing name, capped at MAX_FOLDERS via LRU pruning).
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
#include "winuser.h"
#include "winreg.h"
#include "objbase.h"
#include "commctrl.h"
#include "shlobj.h"
#include "shlwapi.h"
#include "wine/debug.h"

#include "pidl.h"
#include "shresdef.h"
#include "shlview_sort.h"

WINE_DEFAULT_DEBUG_CHANNEL(shell);

#define MAX_FOLDERS 500

#define LISTVIEW_COLUMN_NAME   0
#define LISTVIEW_COLUMN_SIZE   1
#define LISTVIEW_COLUMN_TYPE   2
#define LISTVIEW_COLUMN_TIME   3
#define LISTVIEW_COLUMN_ATTRIB 4

static const WCHAR folder_sort_path[] = L"Software\\Wine\\Shell\\FolderSort";

struct folder_sort_record
{
    DWORD column;
    DWORD ascending;
    FILETIME saved;
};

struct shlview_sort
{
    HWND list;
    WCHAR *key;
    UINT columns;
    int column;      /* -1 while unsorted (default shell folder order) */
    BOOL ascending;
};

static WCHAR *folder_sort_key(IShellFolder *folder)
{
    IPersistFolder2 *persist;
    WCHAR *name, *key = NULL;
    ITEMIDLIST *pidl = NULL;

    if (!folder || FAILED(IShellFolder_QueryInterface(folder, &IID_IPersistFolder2, (void **)&persist)))
        return NULL;
    if (IPersistFolder2_GetCurFolder(persist, &pidl) == S_OK && pidl)
    {
        if (SUCCEEDED(SHGetNameFromIDList(pidl, SIGDN_DESKTOPABSOLUTEPARSING, &name)))
        {
            if (name[0]) key = wcsdup(name);
            CoTaskMemFree(name);
        }
        ILFree(pidl);
    }
    IPersistFolder2_Release(persist);
    return key;
}

static BOOL folder_sort_load(const WCHAR *key, int *column, BOOL *ascending)
{
    struct folder_sort_record rec;
    DWORD size = sizeof(rec);

    if (!key || RegGetValueW(HKEY_CURRENT_USER, folder_sort_path, key, RRF_RT_REG_BINARY, NULL, &rec, &size)
            || size != sizeof(rec))
        return FALSE;

    TRACE("%s: column %lu, ascending %lu\n", debugstr_w(key), rec.column, rec.ascending);
    *column = (int)rec.column;
    *ascending = !!rec.ascending;
    return TRUE;
}

struct saved_folder
{
    WCHAR *name;
    FILETIME saved;
};

static int __cdecl compare_saved(const void *a, const void *b)
{
    return CompareFileTime(&((const struct saved_folder *)a)->saved, &((const struct saved_folder *)b)->saved);
}

/* drop the folders sorted longest ago */
static void prune_folders(HKEY hkey, DWORD count, DWORD max_name)
{
    struct saved_folder *folders;
    struct folder_sort_record rec;
    DWORD i, found = 0, drop, name_len, size, type;
    LSTATUS ret;

    if (!(folders = calloc(count, sizeof(*folders)))) return;
    for (i = 0; i < count; i++)
    {
        if (!(folders[found].name = malloc((max_name + 1) * sizeof(WCHAR)))) break;
        name_len = max_name + 1;
        size = sizeof(rec);
        type = 0;
        ret = RegEnumValueW(hkey, i, folders[found].name, &name_len, NULL, &type, (BYTE *)&rec, &size);
        if (ret == ERROR_NO_MORE_ITEMS)
        {
            free(folders[found].name);
            break;
        }
        if (ret || type != REG_BINARY || size != sizeof(rec))
        {
            free(folders[found].name);
            continue;
        }
        folders[found++].saved = rec.saved;
    }

    qsort(folders, found, sizeof(*folders), compare_saved);
    drop = found > MAX_FOLDERS * 9 / 10 ? found - MAX_FOLDERS * 9 / 10 : 0;
    for (i = 0; i < found; i++)
    {
        if (i < drop) RegDeleteValueW(hkey, folders[i].name);
        free(folders[i].name);
    }
    free(folders);
}

static void folder_sort_save(const WCHAR *key, int column, BOOL ascending)
{
    struct folder_sort_record rec;
    DWORD count, max_name;
    HKEY hkey;

    if (!key || RegCreateKeyExW(HKEY_CURRENT_USER, folder_sort_path, 0, NULL, 0,
            KEY_READ | KEY_WRITE, NULL, &hkey, NULL))
        return;

    TRACE("%s: column %d, ascending %d\n", debugstr_w(key), column, ascending);
    rec.column = column;
    rec.ascending = ascending;
    GetSystemTimeAsFileTime(&rec.saved);
    RegSetValueExW(hkey, key, 0, REG_BINARY, (const BYTE *)&rec, sizeof(rec));

    if (!RegQueryInfoKeyW(hkey, NULL, NULL, NULL, NULL, NULL, NULL, &count, &max_name, NULL, NULL, NULL)
            && count > MAX_FOLDERS)
        prune_folders(hkey, count, max_name);
    RegCloseKey(hkey);
}

static INT compare_item_names(LPCITEMIDLIST pidl1, LPCITEMIDLIST pidl2)
{
    WCHAR name1[MAX_PATH], name2[MAX_PATH];

    name1[0] = name2[0] = 0;
    _ILSimpleGetTextW(pidl1, name1, MAX_PATH);
    _ILSimpleGetTextW(pidl2, name2, MAX_PATH);
    /* "file2" before "file10", like Explorer */
    return StrCmpLogicalW(name1, name2);
}

static BOOL is_folder_item(LPCITEMIDLIST pidl)
{
    return _ILIsFolder(pidl) || _ILIsSpecialFolder(pidl);
}

static INT CALLBACK compare_items(LPARAM lparam1, LPARAM lparam2, LPARAM data)
{
    const struct shlview_sort *sort = (const struct shlview_sort *)data;
    LPITEMIDLIST pidl1 = (LPITEMIDLIST)lparam1;
    LPITEMIDLIST pidl2 = (LPITEMIDLIST)lparam2;
    BOOL is_folder1 = is_folder_item(pidl1);
    BOOL is_folder2 = is_folder_item(pidl2);
    char str1[MAX_PATH], str2[MAX_PATH];
    FILETIME fd1 = { 0 }, fd2 = { 0 };
    DWORD size1, size2;
    INT diff = 0;

    /* Folders always stay above files, regardless of ascending or descending order. */
    if (is_folder1 != is_folder2)
        return is_folder1 ? -1 : 1;

    if (sort->column == LISTVIEW_COLUMN_TIME)
    {
        if (!_ILGetFileDateTime(pidl1, &fd1)) memset(&fd1, 0, sizeof(fd1));
        if (!_ILGetFileDateTime(pidl2, &fd2)) memset(&fd2, 0, sizeof(fd2));
        diff = CompareFileTime(&fd1, &fd2);
    }
    else if (sort->column == LISTVIEW_COLUMN_ATTRIB)
    {
        str1[0] = str2[0] = 0;
        _ILGetFileAttributes(pidl1, str1, MAX_PATH);
        _ILGetFileAttributes(pidl2, str2, MAX_PATH);
        diff = lstrcmpiA(str1, str2);
    }
    else if (sort->column == LISTVIEW_COLUMN_NAME || (is_folder1 && is_folder2))
    {
        diff = compare_item_names(pidl1, pidl2);
    }
    else if (sort->column == LISTVIEW_COLUMN_SIZE)
    {
        size1 = _ILGetFileSize(pidl1, NULL, 0);
        size2 = _ILGetFileSize(pidl2, NULL, 0);
        diff = size1 < size2 ? -1 : size1 > size2;
    }
    else if (sort->column == LISTVIEW_COLUMN_TYPE)
    {
        str1[0] = str2[0] = 0;
        _ILGetFileType(pidl1, str1, MAX_PATH);
        _ILGetFileType(pidl2, str2, MAX_PATH);
        diff = lstrcmpiA(str1, str2);
    }

    if (!diff)
        diff = compare_item_names(pidl1, pidl2);

    return sort->ascending ? diff : -diff;
}

/* dates and sizes start with the newest and biggest, like Explorer */
static BOOL default_sort_ascending(int column)
{
    return column != LISTVIEW_COLUMN_TIME && column != LISTVIEW_COLUMN_SIZE;
}

static BOOL column_valid(const struct shlview_sort *sort, int column)
{
    return column >= 0 && (sort->columns ? (UINT)column < sort->columns : column <= LISTVIEW_COLUMN_ATTRIB);
}

struct shlview_sort *shlview_sort_create(HWND list, IShellFolder *folder, UINT columns)
{
    struct shlview_sort *sort;
    int column;
    BOOL ascending;

    if (!(sort = calloc(1, sizeof(*sort)))) return NULL;
    sort->list = list;
    sort->columns = columns;
    sort->column = -1;
    sort->ascending = TRUE;
    sort->key = folder_sort_key(folder);

    if (folder_sort_load(sort->key, &column, &ascending) && column_valid(sort, column))
    {
        sort->column = column;
        sort->ascending = ascending;
    }
    return sort;
}

void shlview_sort_destroy(struct shlview_sort *sort)
{
    if (!sort) return;
    free(sort->key);
    free(sort);
}

void shlview_sort_update_arrows(struct shlview_sort *sort)
{
    HWND header;
    int i, count;
    HDITEMW item;

    if (!sort || !sort->list) return;
    header = (HWND)SendMessageW(sort->list, LVM_GETHEADER, 0, 0);
    if (!header) return;

    count = SendMessageW(header, HDM_GETITEMCOUNT, 0, 0);
    for (i = 0; i < count; i++)
    {
        item.mask = HDI_FORMAT;
        if (!SendMessageW(header, HDM_GETITEMW, i, (LPARAM)&item)) continue;
        item.fmt &= ~(HDF_SORTUP | HDF_SORTDOWN);
        if (i == sort->column)
            item.fmt |= sort->ascending ? HDF_SORTUP : HDF_SORTDOWN;
        SendMessageW(header, HDM_SETITEMW, i, (LPARAM)&item);
    }
}

BOOL shlview_sort_apply(struct shlview_sort *sort)
{
    if (!sort || !sort->list || sort->column < 0) return FALSE;
    SendMessageW(sort->list, LVM_SORTITEMS, (WPARAM)sort, (LPARAM)compare_items);
    shlview_sort_update_arrows(sort);
    return TRUE;
}

static void set_sort(struct shlview_sort *sort, int column, BOOL ascending)
{
    if (!sort || !column_valid(sort, column)) return;
    sort->column = column;
    sort->ascending = ascending;
    shlview_sort_apply(sort);
    folder_sort_save(sort->key, column, ascending);
}

void shlview_sort_select_column(struct shlview_sort *sort, int column, BOOL toggle)
{
    BOOL ascending;

    if (!sort || !column_valid(sort, column)) return;
    if (column == sort->column)
        ascending = toggle ? !sort->ascending : sort->ascending;
    else
        ascending = default_sort_ascending(column);
    set_sort(sort, column, ascending);
}

void shlview_sort_set_ascending(struct shlview_sort *sort, BOOL ascending)
{
    int column;

    if (!sort) return;
    column = sort->column >= 0 ? sort->column : LISTVIEW_COLUMN_NAME;
    set_sort(sort, column, ascending);
}

void shlview_sort_check_menu(const struct shlview_sort *sort, HMENU menu, UINT offset)
{
    int column = sort && sort->column >= 0 ? sort->column : LISTVIEW_COLUMN_NAME;
    BOOL ascending = sort ? sort->ascending : TRUE;

    if (column <= LISTVIEW_COLUMN_TIME)
        CheckMenuRadioItem(menu, IDM_SHVIEW_SORT_NAME + offset, IDM_SHVIEW_SORT_DATE + offset,
                IDM_SHVIEW_SORT_NAME + column + offset, MF_BYCOMMAND);
    CheckMenuRadioItem(menu, IDM_SHVIEW_SORT_ASCENDING + offset, IDM_SHVIEW_SORT_DESCENDING + offset,
            (ascending ? IDM_SHVIEW_SORT_ASCENDING : IDM_SHVIEW_SORT_DESCENDING) + offset,
            MF_BYCOMMAND);
}
