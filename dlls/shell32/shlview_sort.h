/*
 * Sorting and per-folder sort order of the shell view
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

#ifndef __WINE_SHLVIEW_SORT_H
#define __WINE_SHLVIEW_SORT_H

#include "shlobj.h"

struct shlview_sort;

struct shlview_sort *shlview_sort_create(HWND list, IShellFolder *folder, UINT columns);
void shlview_sort_destroy(struct shlview_sort *sort);
BOOL shlview_sort_apply(struct shlview_sort *sort);
void shlview_sort_update_arrows(struct shlview_sort *sort);
void shlview_sort_select_column(struct shlview_sort *sort, int column, BOOL toggle);
void shlview_sort_set_ascending(struct shlview_sort *sort, BOOL ascending);
void shlview_sort_check_menu(const struct shlview_sort *sort, HMENU menu, UINT offset);

#endif /* __WINE_SHLVIEW_SORT_H */
