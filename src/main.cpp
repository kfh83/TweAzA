#include "precomp.h"
#include "catalog.h"
#include "editor.h"
#include "frame.h"
#include "library.h"
#include "modfile.h"
#include "modver.h"
#include "modsrc.h"
#include "queue.h"
#include "resource.h"
#include "startup.h"
#include "util.h"
#include "windhawk.h"

////////////////////////////////////////////////////////////////////////////
//
// main.cpp
//
// TweAzA is a Windhawk frontend in the spirit of the KaZaA Media Desktop.
//
// The mods and options are real, and changing them changes Windhawk.
//
////////////////////////////////////////////////////////////////////////////

// NO Localize: there is one of these for every user that is logged on
static const TCHAR c_szMutex[] = TEXT("Local\\TweAzA");

#define WAIT_FRAME          5000    // for the window of the other one, in ms
#define WAIT_SEND           10000

// What somebody has double-clicked, if that is how we were started.  FALSE if there is
// nothing, and for anything that looks like an option.  *pfBackground is TRUE if Windows has
// started us.
static BOOL _GetFileToOpen(LPTSTR pszPath, int cchPath, BOOL *pfBackground)
{
    BOOL fRet = FALSE;
    *pfBackground = FALSE;
    int cArgs;
    LPWSTR *ppwzArgs = CommandLineToArgvW(GetCommandLineW(), &cArgs);
    if (ppwzArgs)
    {
        if (cArgs > 1 && ppwzArgs[1][0] && ppwzArgs[1][0] != L'/' && ppwzArgs[1][0] != L'-')
        {
            // The other one may have another current directory
            DWORD cch = GetFullPathName(ppwzArgs[1], cchPath, pszPath, NULL);
            fRet = (cch > 0 && cch < (DWORD)cchPath);
        }
        else if (cArgs > 1)
        {
            *pfBackground = (StrCmpI(ppwzArgs[1], SZ_STARTUPARGUMENT) == 0);
        }
        LocalFree(ppwzArgs);
    }
    return fRet;
}

// Two of them would overwrite each other's modpacks.
//
// returns:
//      TRUE if there is another instance already, it has the focus now.  It also opens
//      pszFile, which can be NULL.  With fBackground nobody wants to see it.
static BOOL _SwitchToFirstInstance(LPCTSTR pszFile, BOOL fBackground)
{
    // n.b. nobody closes this, it has to stay around until we exit.  Access is
    // denied if the other one is running as an administrator and we are not.
    if (CreateMutex(NULL, FALSE, c_szMutex) ? GetLastError() != ERROR_ALREADY_EXISTS :
                                              GetLastError() != ERROR_ACCESS_DENIED)
    {
        return FALSE;
    }
    if (fBackground)
    {
        return TRUE;
    }

    // It may not have a window yet, or not anymore
    HWND hwndFrame = FindWindow(c_szFrameClass, NULL);
    for (int i = 0; !hwndFrame && pszFile && i < WAIT_FRAME; i += 100)
    {
        Sleep(100);
        hwndFrame = FindWindow(c_szFrameClass, NULL);
    }
    if (hwndFrame)
    {
        // It is hidden if the user has closed it, see CTrayIcon.  It knows best how to come
        // back, but it doesn't get the message if it is an administrator and we are not.
        SendMessageTimeout(hwndFrame, WM_COMMAND, IDM_TRAY_OPEN, 0, SMTO_ABORTIFHUNG, WAIT_SEND, NULL);
        if (!IsWindowVisible(hwndFrame) || IsIconic(hwndFrame))
        {
            ShowWindow(hwndFrame, IsIconic(hwndFrame) ? SW_RESTORE : SW_SHOW);
        }

        // There may be a dialog in front of it
        SetForegroundWindow(GetLastActivePopup(hwndFrame));

        if (pszFile)
        {
            COPYDATASTRUCT cds;
            cds.dwData = FCD_OPENFILE;
            cds.cbData = (lstrlen(pszFile) + 1) * sizeof(TCHAR);
            cds.lpData = (void *)pszFile;
            SendMessageTimeout(hwndFrame, WM_COPYDATA, 0, (LPARAM)&cds, SMTO_ABORTIFHUNG, WAIT_SEND, NULL);
        }
    }
    return TRUE;
}

static int _RunMessageLoop(CFrame *pframe)
{
    HWND hwndFrame = pframe->GetWindow();
    HACCEL haccel = LoadAccelerators(g_hinst, MAKEINTRESOURCE(IDR_MAINACCEL));
    MSG msg;

    while (GetMessage(&msg, NULL, 0, 0) > 0)
    {
        // IsDialogMessage does TAB and the access keys for the nested windows
        if (!pframe->IsMenuMessage(&msg) &&
            !TranslateAccelerator(hwndFrame, haccel, &msg) &&
            !CReadme::IsBrowserMessage(&msg) &&
            !IsDialogMessage(hwndFrame, &msg))
        {
            TranslateMessage(&msg);
            DispatchMessage(&msg);
        }
    }

    return (int)msg.wParam;
}

int WINAPI _tWinMain(_In_ HINSTANCE hinst, _In_opt_ HINSTANCE hinstPrev,
                     _In_ LPTSTR pszCmdLine, _In_ int nCmdShow)
{
    UNREFERENCED_PARAMETER(hinstPrev);
    UNREFERENCED_PARAMETER(pszCmdLine);

    TCHAR szFile[MAX_PATH];
    BOOL fBackground;
    BOOL fFile = _GetFileToOpen(szFile, ARRAYSIZE(szFile), &fBackground);
    if (_SwitchToFirstInstance(fFile ? szFile : NULL, fBackground))
    {
        return 0;
    }

    int iRet = 1;

    INITCOMMONCONTROLSEX icc;
    icc.dwSize = sizeof(icc);
    icc.dwICC  = ICC_WIN95_CLASSES | ICC_COOL_CLASSES | ICC_STANDARD_CLASSES;

    // For the browser with the readmes.  It says so itself if this fails.
    HRESULT hrOle = OleInitialize(NULL);

    if (InitCommonControlsEx(&icc) && Util_Initialize(hinst) &&
        g_library.Initialize() && g_queue.Initialize())
    {
        g_library.LoadPacks();
        Windhawk_LoadMods();

        CFrame frame;
        if (frame.Create(nCmdShow, fBackground))
        {
            if (fFile)
            {
                frame.OpenFile(szFile);
            }
            iRet = _RunMessageLoop(&frame);
        }
    }

    // n.b. the first three hold on to mods that belong to the others
    Editor_Terminate();
    g_queue.Terminate();
    g_library.Terminate();
    ModFile_Terminate();
    ModVersion_Terminate();
    g_catalog.Terminate();
    g_sources.Terminate();
    Windhawk_Terminate();
    Util_Terminate();

    if (SUCCEEDED(hrOle))
    {
        OleUninitialize();
    }
    return iRet;
}
