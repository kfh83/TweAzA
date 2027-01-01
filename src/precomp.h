//---------------------------------------------------------------------------
// Precompiled header for TweAzA
//---------------------------------------------------------------------------
#ifndef _PRECOMP_H
#define _PRECOMP_H

/* This project builds clean at /W4 /WX.  Do not disable any level 4 warnings. */

#define _WIN32_WINNT    0x0601      // Windhawk 1.x runs on Windows 7 and up
#define _WIN32_IE       0x0800

#include <windows.h>
#include <windowsx.h>
#include <commctrl.h>
#include <shellapi.h>   // for ShellExecute
#include <shlobj.h>     // for SHGetFolderPath
#include <shlwapi.h>    // for StrCpyN, wnsprintf
#include <uxtheme.h>
#include <vssym32.h>    // for theme parts and states
#include <ole2.h>
#include <exdisp.h>     // for IWebBrowser2
#include <exdispid.h>
#include <mshtmhst.h>   // for IDocHostUIHandler
#include <mshtmdid.h>   // for DISPID_AMBIENT_DLCONTROL
#include <crtdbg.h>
#include <tchar.h>      // for _tWinMain

#define ASSERT(f)       _ASSERTE(f)

#endif  // _PRECOMP_H
