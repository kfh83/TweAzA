//---------------------------------------------------------------------------
// Shows what is in a modpack from somebody else, before it gets added
//---------------------------------------------------------------------------
#ifndef _PACKREV_H
#define _PACKREV_H

#include "cwndproc.h"
#include "library.h"

class CPackReviewDialog : public CImpDlgProc
{
public:
    CPackReviewDialog();

    //
    // ppack is the one from the file, number iPack of cPacks.  ppackOld is another
    // version of it that the user already has, or NULL.
    //
    // returns:
    //      IDOK to add it, or to put it in the place of ppackOld.  IDNO to add it and
    //      keep ppackOld too.  IDCANCEL if the user doesn't want it.
    //
    int Show(HWND hwndOwner, const MODPACK *ppack, const MODPACK *ppackOld, int iPack, int cPacks);

protected:
    // *** CImpDlgProc override ***
    INT_PTR v_DlgProc(HWND hwnd, UINT uMsg, WPARAM wParam, LPARAM lParam);

    void _OnInitDialog();
    void _ShowPack();
    void _ShowOldPack();
    void _AddMod(const PACKMOD *ppm, UINT idsStatus);
    void _FillMods();
    const PACKMOD *_GetSelectedMod();
    void _FillSettings();
    void _ShowValue();

    const MODPACK *_ppack;
    const MODPACK *_ppackOld;
    int         _iPack;
    int         _cPacks;
    BOOL        _fAlert;            // the value below the list is one to look at
    BOOL        _fLoading;          // ignore notifications while filling the lists
};

#endif  // _PACKREV_H
