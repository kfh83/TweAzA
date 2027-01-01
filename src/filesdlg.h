//---------------------------------------------------------------------------
// File > Install from Files
//---------------------------------------------------------------------------
#ifndef _FILESDLG_H
#define _FILESDLG_H

#include "cwndproc.h"
#include "mod.h"

//
// Shows what is in the files, before any of it gets installed
//
class CFilesDialog : public CImpDlgProc
{
public:
    CFilesDialog();

    // Lets the user pick some files first.  Returns TRUE if there is something new
    // in the queue, it is started already.
    BOOL Show(HWND hwndOwner);

protected:
    // *** CImpDlgProc override ***
    INT_PTR v_DlgProc(HWND hwnd, UINT uMsg, WPARAM wParam, LPARAM lParam);

    void _OnInitDialog();
    void _AddFile(LPCTSTR pszPath);
    void _GetStatus(const MODINFO *pmod, LPTSTR pszText, int cchText, BOOL *pfOK);
    const MODINFO *_GetMod(int iItem);
    void _UpdateButton();
    void _Install();

    LPTSTR      _pszFiles;          // from GetOpenFileName
    BOOL        _fLoading;          // ignore notifications while filling the list
};

#endif  // _FILESDLG_H
