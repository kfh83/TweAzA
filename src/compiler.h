//---------------------------------------------------------------------------
// Runs the compiler that comes with Windhawk, in the background
//---------------------------------------------------------------------------
#ifndef _COMPILER_H
#define _COMPILER_H

#include "modsrc.h"
#include "windhawk.h"

typedef struct tagCOMPILE
{
    // The result, don't look at it before the message
    LONG    lError;                 // the compiler could not even be started
    MODBINARY rgmb[MAX_BINARIES];
    int     cmb;                    // 0 if the source code has errors
    BOOL    fAll;                   // these are all that the mod needs, o.w. there is only
                                    // the one for pszFolder
    char    *pchOutput;             // UTF-8, what the compiler has to say.  May be NULL.
    UINT    cchOutput;

    // Everything below is only for compiler.cpp
    LONG    cRef;
    volatile LONG fCanceled;
    HWND    hwndNotify;
    UINT    uMsg;
    HANDLE  hThread;
    HANDLE  hjob;                   // the compiler, and the linker that it starts
    char    *pchSource;
    UINT    cchSource;
    LPTSTR  pszCommand;             // everything except for the last few arguments
    LPCTSTR pszFolder;
    LPCTSTR pszTarget;
    TCHAR   szCompiler[MAX_PATH];   // its folder
    TCHAR   szEngine[MAX_PATH];
    TCHAR   szCommandLine[MAX_PATH];    // windhawk-cli.exe, or an empty string
} COMPILE;

//
// hwndNotify gets uMsg when it is done, with the COMPILE * in lParam.  Give that
// to Compile_Release, even if nobody is interested in it anymore.  What this
// returns is another reference, which needs a Compile_Release or a
// Compile_Cancel of its own.
//
// pszFolder is one of the names from Windhawk_GetFolders.  Windhawk 2.0 compiles the mod
// for all of them at once, see fAll.
//
// returns:
//      NULL if there is not going to be a uMsg
//
COMPILE *Compile_Start(HWND hwndNotify, UINT uMsg, const MODSOURCE *pms, LPCTSTR pszId,
                       LPCTSTR pszVersion, LPCTSTR pszFolder);
void Compile_Release(COMPILE *pc);
void Compile_Cancel(COMPILE *pc);

#endif  // _COMPILER_H
