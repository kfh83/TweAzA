//---------------------------------------------------------------------------
// Lets the user choose the columns of a list, and their order.  Also sorts the list
// when somebody clicks a column.
//
// Hidden columns stay in the list with a width of 0, behind all the others.
// That way the index of a column is always the one in its COLUMNDEF array.
//---------------------------------------------------------------------------
#ifndef _COLUMNS_H
#define _COLUMNS_H

#include "util.h"

// WM_NOTIFY codes that the parent of the list gets after a change
#define LCN_CHANGED         1       // other columns
#define LCN_SORTED          2       // the user has clicked a header

// The list must have all of the columns already.  This adds the shortcut menu
// for the header, and takes care of dragging columns around.  The user gets back what he
// had the last time.  That is saved as pszOption when the list is destroyed, or gets
// WM_ENDSESSION.
void ListColumns_Attach(HWND hwndList, const COLUMNDEF *pcd, int ccd, LPCTSTR pszOption);

//
// For columns where the text is not enough, like dates.  This gets the lParam of two
// items and returns FALSE for all others.  *piResult is less than, equal to or greater
// than 0, without looking at the direction.
//
typedef BOOL (*PFNLISTCOMPARE)(LPARAM lParam1, LPARAM lParam2, int iColumn, int *piResult);

// Without this the headers are not buttons.  pfnCompare can be NULL.  Everybody who
// looks for a row has to do it by its lParam then, see ListView_FindParam.
void ListColumns_EnableSort(HWND hwndList, PFNLISTCOMPARE pfnCompare);

// -1 is for the order that the rows have been added in.  This doesn't move anything.
void ListColumns_SetSortColumn(HWND hwndList, int iColumn);

// Call this after adding rows, they go to the end otherwise
void ListColumns_Sort(HWND hwndList);

// Only the header and the colors of the skin, for a list in a dialog.  The function above
// does that too.  Calling it again does nothing.
void ListColumns_AttachSkin(HWND hwndList);

// Shows the Choose Columns dialog
void ListColumns_Choose(HWND hwndList);

#endif  // _COLUMNS_H
