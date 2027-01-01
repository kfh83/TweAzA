//---------------------------------------------------------------------------
// New versions of TweAzA itself
//---------------------------------------------------------------------------
#ifndef _UPDATE_H
#define _UPDATE_H

#include "download.h"

typedef struct tagAPPUPDATE
{
    TCHAR   szVersion[40];
    UINT    cbSetup;
    TCHAR   szHash[65];             // SHA-256 of the setup program, in hex
} APPUPDATE;

enum
{
    AU_FAILED = 0,                  // no answer, or not one that we understand
    AU_NONE,                        // we are up to date
    AU_AVAILABLE
};

// Looks for a new version in the background.  Same as Download_Start, and Update_Read is for
// the DOWNLOAD that comes back.  It returns one of the values above, and only fills in *pau
// for the last one.
UINT Update_Check(HWND hwndNotify, UINT uMsg);
int Update_Read(const DOWNLOAD *pdl, APPUPDATE *pau);

// Whether the user doesn't want to be asked about this one again
BOOL Update_IsSkipped(const APPUPDATE *pau);

// Asks the user about the new version, and installs it.  pau is NULL if the user wants to
// know whether there is one.
//
// returns:
//      TRUE if the setup program is running now.  We have to exit then, it starts us again
//      when it is done.
BOOL Update_Show(HWND hwndOwner, const APPUPDATE *pau);

// Path of the setup program that has installed us, with room for MAX_PATH characters.  FALSE
// if there is none, somebody can also have only the exe.
BOOL Update_GetSetupPath(LPTSTR pszPath);

#endif  // _UPDATE_H
