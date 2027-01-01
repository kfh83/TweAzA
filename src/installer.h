//---------------------------------------------------------------------------
// Installs the mods that are started in g_queue, one after the other
//---------------------------------------------------------------------------
#ifndef _INSTALLER_H
#define _INSTALLER_H

#include "compiler.h"
#include "cwndproc.h"
#include "download.h"
#include "modsrc.h"
#include "windhawk.h"

// The parent gets this if a draft can't be installed.  Posted, lParam = const
// MODINFO *.  The reason is in g_queue.
#define FM_DRAFTFAILED      (WM_APP + 11)

// The same if it has worked
#define FM_DRAFTINSTALLED   (WM_APP + 12)

//
// Most of the mods come from the same web site that Windhawk uses, and it already
// has the compiled ones.  The others are files on this computer, those have to be
// compiled first.  The window is never visible, it is only for the messages about
// all of that.
//
class CInstaller : public CImpWndProc
{
public:
    CInstaller();
    BOOL Create(HWND hwndParent);

    // Call this whenever the queue has changed
    void OnQueueChanged();

protected:
    // What we have to get, in this order.  The compiled mods are the rest.
    enum
    {
        STEP_SOURCE = 0,
        STEP_VERSIONS,              // not for a file
        STEP_FIRSTBINARY
    };

    // *** CImpWndProc override ***
    LRESULT v_WndProc(HWND hwnd, UINT uMsg, WPARAM wParam, LPARAM lParam);

    void _Reset();
    void _StartStep();
    void _EndStep(UINT idsError);
    void _OnDownload(DOWNLOAD *pdl);
    void _OnFile();
    void _OnCompiled(COMPILE *pc);
    void _Finish(UINT idsError);
    void _AddDetails(const char *pch, UINT cch);

    // All of these return a string with what is wrong, or 0
    UINT _OnSource(DOWNLOAD *pdl);
    UINT _LoadSource();
    UINT _CheckSource();
    UINT _OnVersions(const DOWNLOAD *pdl);
    UINT _OnBinary(char **ppch, UINT cch);
    UINT _OnBinaries(COMPILE *pc);
    UINT _Install();

    const MODINFO   *_pmod;             // NULL if there is nothing to do
    int             _iStep;
    UINT            _idDownload;
    COMPILE         *_pCompile;         // NULL if the compiler isn't running
    LPTSTR          _pszDetails;        // from the compiler, or NULL
    MODSOURCE       _src;               // pszId is not our copy
    LPTSTR          _pszVersion;
    MODBINARY       _rgmb[MAX_BINARIES];
    int             _cmb;
};

#endif  // _INSTALLER_H
