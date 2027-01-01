//---------------------------------------------------------------------------
// Files from web sites, in the background
//---------------------------------------------------------------------------
#ifndef _DOWNLOAD_H
#define _DOWNLOAD_H

// NO Localize: the one with the mods, same as in Windhawk
#define SZ_MODSHOST         L"mods.windhawk.net"

typedef struct tagDOWNLOAD
{
    UINT    id;                     // what Download_Start has returned
    char    *pch;                   // NULL if it has failed
    UINT    cch;
    BOOL    fNotFound;              // it has failed because there is no such file
} DOWNLOAD;

//
// hwndNotify gets uMsg when it is done, with a DOWNLOAD * in lParam.  Give that
// to Download_Free, even if nobody is interested in it anymore.
//
// There is no way to cancel a download.  Forget its id instead, and compare it
// in uMsg.
//
// returns:
//      the id, or 0 if there is not going to be a uMsg
//
UINT Download_Start(HWND hwndNotify, UINT uMsg, LPCWSTR pszHost, LPCWSTR pszPath);
void Download_Free(DOWNLOAD *pdl);

// Asks SZ_MODSHOST for next to nothing, only to find out if it is there.  The answer
// goes to Download_SetNotify.  FALSE if there isn't going to be one.
BOOL Download_Ping();

// hwnd gets uMsg after every download from SZ_MODSHOST, right before the other one.
// wParam is TRUE if the web site was there, even if it doesn't have the file.  Call
// this before the first download.
void Download_SetNotify(HWND hwnd, UINT uMsg);

#endif  // _DOWNLOAD_H
