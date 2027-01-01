//---------------------------------------------------------------------------
// The frame and the colors of a skin for dialogs
//
// Without a skin everything in here leaves the drawing to the system.  Somebody can
// change the skin while a dialog is open, so they all have to be attached anyway.
//---------------------------------------------------------------------------
#ifndef _SKINDLG_H
#define _SKINDLG_H

// CImpDlgProc calls these for all of its dialogs.  The second one returns the brush for a
// WM_CTLCOLOR* message, or 0 if the system should do it.
void SkinDialog_Init(HWND hwnd);
INT_PTR SkinDialog_GetColor(UINT uMsg, HDC hdc);

// For a dialog that isn't one of our own, like a property sheet
void SkinDialog_Attach(HWND hwnd);

// What is behind the tabs of a tab control.  The ones in a dialog already have it.
void SkinTabs_Attach(HWND hwndTabs);

// Call this after g_skin has changed
void SkinDialog_UpdateAll();

// Same as MessageBox
int SkinMessageBox(HWND hwndOwner, LPCTSTR pszText, LPCTSTR pszTitle, UINT uType);

#endif  // _SKINDLG_H
