//---------------------------------------------------------------------------
// Dialogs for modpacks
//---------------------------------------------------------------------------
#ifndef _PACKDLG_H
#define _PACKDLG_H

#include "cwndproc.h"
#include "library.h"
#include "mod.h"

// Asks for a file, and saves the modpack there for somebody else.  The user decides
// which of the local mods are in it.
void Pack_Export(HWND hwnd, const MODPACK *ppack);

// Returns the modpacks in a file.  This is a list of MODPACK * for CLibrary::AddPack, or
// NULL.  Asks for the file if pszPath is NULL.
HDPA Pack_Import(HWND hwnd, LPCTSTR pszPath);

// Whether the file of the modpack had the source code for a mod in it, and that is
// not what is installed
BOOL Pack_HasNewSources(const MODPACK *ppack);

//
// The local mods in a modpack, and which of them should be shared
//
class CPackExportDialog : public CImpDlgProc
{
public:
    CPackExportDialog();

    // Adds what the user has selected to hdpaShared, see PackFile_Export.  FALSE if
    // the user has canceled.
    BOOL Show(HWND hwndOwner, const MODPACK *ppack, HDPA hdpaShared);

protected:
    // *** CImpDlgProc override ***
    INT_PTR v_DlgProc(HWND hwnd, UINT uMsg, WPARAM wParam, LPARAM lParam);

    void _OnInitDialog();
    void _UpdateButton();
    void _Share();

    const MODPACK *_ppack;
    HDPA        _hdpaShared;
    BOOL        _fHasOthers;        // there is something to export without them
    BOOL        _fLoading;          // ignore notifications while filling the list
};

//
// What has to be installed for a modpack from somebody else.  Nothing from the file
// is checked before the user does it.
//
class CPackInstallDialog : public CImpDlgProc
{
public:
    CPackInstallDialog();

    // Puts what the user has selected in the queue, and starts it.  Does nothing if
    // everything is installed already.
    void Show(HWND hwndOwner, const MODPACK *ppack);

protected:
    // *** CImpDlgProc override ***
    INT_PTR v_DlgProc(HWND hwnd, UINT uMsg, WPARAM wParam, LPARAM lParam);

    void _OnInitDialog();
    void _AddMod(const PACKMOD *ppm);
    const MODINFO *_GetMod(int iItem);
    const MODINFO *_GetSelectedFileMod();
    void _UpdateButtons();
    void _Install();

    const MODPACK *_ppack;
    BOOL        _fLoading;          // ignore notifications while filling the list
};

//
// The name of a modpack and what else there is to say about it, and the mods in it
//
class CPackDialog : public CImpDlgProc
{
public:
    CPackDialog();

    // iPack is the modpack to edit, or -1 for a new one.  pmodFirst is a mod
    // that should already be checked in a new one, or NULL.  Returns the index
    // of the modpack, or -1 if the user has canceled.
    int Show(HWND hwndOwner, int iPack, const MODINFO *pmodFirst);

protected:
    // *** CImpDlgProc override ***
    INT_PTR v_DlgProc(HWND hwnd, UINT uMsg, WPARAM wParam, LPARAM lParam);

    void _OnInitDialog();
    void _GetText(int id, LPTSTR pszText, int cchText);
    void _UpdateButton();
    BOOL _Save();

    int         _iPack;
    const MODINFO *_pmodFirst;
};

//
// Asks whether to use the settings in a modpack, and shows what would change
//
class CPackSettingsDialog : public CImpDlgProc
{
public:
    CPackSettingsDialog();

    // Returns IDYES to use the ones in the modpack, IDNO to keep the ones that
    // the mods have now, or IDCANCEL
    int Show(HWND hwndOwner, int iPack);

protected:
    // *** CImpDlgProc override ***
    INT_PTR v_DlgProc(HWND hwnd, UINT uMsg, WPARAM wParam, LPARAM lParam);

    void _OnInitDialog();
    void _GetPacksValue(LPARAM lParam, LPTSTR pszText, int cchText);
    void _ShowValue();

    int         _iPack;
    BOOL        _fAlert;            // the value below the list is one to look at
};

#endif  // _PACKDLG_H
