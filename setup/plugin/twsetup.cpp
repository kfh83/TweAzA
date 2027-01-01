#define _WIN32_WINNT    0x0601

#include <windows.h>
#include <aclapi.h>
#include <bcrypt.h>
#include <sddl.h>
#include <shlwapi.h>
#include <taskschd.h>
#include <tlhelp32.h>
#include <winhttp.h>

////////////////////////////////////////////////////////////////////////////
//
// twsetup.cpp
//
// A plugin for the setup program, with everything that NSIS can't do by itself: a
// download that is checked, the Windhawk service, scheduled tasks, and permissions.
//
// All of the functions get their arguments from the stack.  Except for GetService and
// RemoveTasks they push an empty string if everything went well, and a message for the user
// otherwise.
// Nothing in here knows any names, so that the script can use others for a test.
//
////////////////////////////////////////////////////////////////////////////

#define CCH_MAXTEXT         1024
#define CB_BUFFER           65536
#define CB_SHA256           32
#define WAIT_SERVICE        30000   // in ms
#define WAIT_PROCESS        30000
#define WAIT_STEP           200

// Controls of the page that shows the progress, NSIS has no names for them
#define IDC_NSISSTATUS      1006

// What NSIS gives to a plugin.  Same as in its pluginapi.h.
typedef struct tagNSISSTACK
{
    struct tagNSISSTACK *pnext;
    WCHAR   wzText[1];
} NSISSTACK;

#define NSISFUNCTION(name) \
    extern "C" __declspec(dllexport) void __cdecl name(HWND hwndParent, int cchString, LPWSTR, \
                                                       NSISSTACK **ppstack, void *)

//****************************************************************************
//
//  Stack
//

static BOOL _Pop(NSISSTACK **ppstack, LPWSTR pwz, int cch)
{
    NSISSTACK *pitem = *ppstack;
    pwz[0] = L'\0';
    if (!pitem)
    {
        return FALSE;
    }
    StrCpyNW(pwz, pitem->wzText, cch);
    *ppstack = pitem->pnext;
    GlobalFree(pitem);
    return TRUE;
}

static void _Push(NSISSTACK **ppstack, int cchString, LPCWSTR pwz)
{
    NSISSTACK *pitem = (NSISSTACK *)GlobalAlloc(GPTR, sizeof(NSISSTACK) + cchString * sizeof(WCHAR));
    if (pitem)
    {
        StrCpyNW(pitem->wzText, pwz, cchString);
        pitem->pnext = *ppstack;
        *ppstack = pitem;
    }
}

static void _PushError(NSISSTACK **ppstack, int cchString, DWORD dwError)
{
    WCHAR wzText[CCH_MAXTEXT];
    wzText[0] = L'\0';
    if (dwError != ERROR_SUCCESS &&
        !FormatMessageW(FORMAT_MESSAGE_FROM_SYSTEM | FORMAT_MESSAGE_FROM_HMODULE | FORMAT_MESSAGE_IGNORE_INSERTS,
                        GetModuleHandleW(L"winhttp.dll"), dwError, 0, wzText, ARRAYSIZE(wzText), NULL))
    {
        wnsprintfW(wzText, ARRAYSIZE(wzText), L"Error %u", dwError);
    }
    StrTrimW(wzText, L"\r\n");
    _Push(ppstack, cchString, wzText);
}

//****************************************************************************
//
//  Download
//

typedef struct tagSHA256
{
    BCRYPT_ALG_HANDLE halg;
    BCRYPT_HASH_HANDLE hhash;
} SHA256;

static void _EndHash(SHA256 *psha)
{
    if (psha->hhash)
    {
        BCryptDestroyHash(psha->hhash);
    }
    if (psha->halg)
    {
        BCryptCloseAlgorithmProvider(psha->halg, 0);
    }
}

static BOOL _BeginHash(SHA256 *psha)
{
    ZeroMemory(psha, sizeof(*psha));
    return BCryptOpenAlgorithmProvider(&psha->halg, BCRYPT_SHA256_ALGORITHM, NULL, 0) >= 0 &&
           BCryptCreateHash(psha->halg, &psha->hhash, NULL, 0, NULL, 0, 0) >= 0;
}

static BOOL _IsHash(const SHA256 *psha, LPCWSTR pwzWanted)
{
    BYTE rgb[CB_SHA256];
    WCHAR wzHash[2 * CB_SHA256 + 1];
    if (BCryptFinishHash(psha->hhash, rgb, sizeof(rgb), 0) < 0)
    {
        return FALSE;
    }
    for (int i = 0; i < CB_SHA256; i++)
    {
        wnsprintfW(&wzHash[2 * i], 3, L"%02x", rgb[i]);
    }
    return StrCmpIW(wzHash, pwzWanted) == 0;
}

static void _ShowProgress(HWND hwndParent, LPCWSTR pwzWhat, ULONGLONG cb, ULONGLONG cbTotal)
{
    HWND hwndPage = hwndParent ? FindWindowExW(hwndParent, NULL, L"#32770", NULL) : NULL;
    if (hwndPage)
    {
        WCHAR wzText[CCH_MAXTEXT];
        WCHAR wzDone[40];
        WCHAR wzTotal[40];
        StrFormatByteSizeW(cb, wzDone, ARRAYSIZE(wzDone));
        StrFormatByteSizeW(cbTotal, wzTotal, ARRAYSIZE(wzTotal));
        wnsprintfW(wzText, ARRAYSIZE(wzText), L"%s: %s of %s", pwzWhat, wzDone, wzTotal);
        SetDlgItemTextW(hwndPage, IDC_NSISSTATUS, wzText);
    }
}

// Everything after the connection is there
static DWORD _ReadFile(HINTERNET hrequest, HANDLE hfile, SHA256 *psha, HWND hwndParent, LPCWSTR pwzWhat,
                       ULONGLONG cbTotal)
{
    BYTE *pb = (BYTE *)LocalAlloc(LMEM_FIXED, CB_BUFFER);
    if (!pb)
    {
        return ERROR_OUTOFMEMORY;
    }

    DWORD dwRet = ERROR_SUCCESS;
    DWORD dwShown = 0;
    ULONGLONG cbDone = 0;
    for (;;)
    {
        DWORD cb;
        DWORD cbWritten;
        if (!WinHttpReadData(hrequest, pb, CB_BUFFER, &cb))
        {
            dwRet = GetLastError();
            break;
        }
        if (cb == 0)
        {
            break;
        }

        // Nobody needs more than what we expect
        cbDone += cb;
        if (cbDone > cbTotal || BCryptHashData(psha->hhash, pb, cb, 0) < 0)
        {
            dwRet = ERROR_INVALID_DATA;
            break;
        }
        if (!WriteFile(hfile, pb, cb, &cbWritten, NULL))
        {
            dwRet = GetLastError();
            break;
        }
        if (GetTickCount() - dwShown > WAIT_STEP)
        {
            _ShowProgress(hwndParent, pwzWhat, cbDone, cbTotal);
            dwShown = GetTickCount();
        }
    }
    LocalFree(pb);
    return dwRet;
}

static DWORD _Connect(HINTERNET hsession, LPCWSTR pwzUrl, HINTERNET *phconnect, HINTERNET *phrequest)
{
    WCHAR wzHost[256];
    WCHAR wzPath[CCH_MAXTEXT];
    URL_COMPONENTSW uc = { sizeof(uc) };
    uc.lpszHostName     = wzHost;
    uc.dwHostNameLength = ARRAYSIZE(wzHost);
    uc.lpszUrlPath      = wzPath;
    uc.dwUrlPathLength  = ARRAYSIZE(wzPath);
    if (!WinHttpCrackUrl(pwzUrl, 0, 0, &uc))
    {
        return GetLastError();
    }

    // Windows 7 doesn't do this by itself, and nobody offers the older ones
    DWORD dwProtocols = WINHTTP_FLAG_SECURE_PROTOCOL_TLS1_2;
    WinHttpSetOption(hsession, WINHTTP_OPTION_SECURE_PROTOCOLS, &dwProtocols, sizeof(dwProtocols));

    DWORD dwStatus = 0;
    DWORD cb = sizeof(dwStatus);
    *phconnect = WinHttpConnect(hsession, wzHost, uc.nPort, 0);
    *phrequest = *phconnect ? WinHttpOpenRequest(*phconnect, L"GET", wzPath, NULL, WINHTTP_NO_REFERER,
                                                 WINHTTP_DEFAULT_ACCEPT_TYPES,
                                                 (uc.nScheme == INTERNET_SCHEME_HTTPS) ? WINHTTP_FLAG_SECURE : 0) :
                              NULL;
    if (!*phrequest ||
        !WinHttpSendRequest(*phrequest, WINHTTP_NO_ADDITIONAL_HEADERS, 0, WINHTTP_NO_REQUEST_DATA, 0, 0, 0) ||
        !WinHttpReceiveResponse(*phrequest, NULL) ||
        !WinHttpQueryHeaders(*phrequest, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER,
                             WINHTTP_HEADER_NAME_BY_INDEX, &dwStatus, &cb, WINHTTP_NO_HEADER_INDEX))
    {
        return GetLastError();
    }
    return (dwStatus == HTTP_STATUS_OK) ? ERROR_SUCCESS : ERROR_FILE_NOT_FOUND;
}

static DWORD _Download(HWND hwndParent, LPCWSTR pwzWhat, LPCWSTR pwzUrl, LPCWSTR pwzPath, ULONGLONG cbTotal,
                       LPCWSTR pwzHash)
{
    // Windows 8.1 and up can find the proxy of the user
    HINTERNET hsession = WinHttpOpen(L"TweAzA Setup", WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY,
                                     WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
    if (!hsession)
    {
        hsession = WinHttpOpen(L"TweAzA Setup", WINHTTP_ACCESS_TYPE_DEFAULT_PROXY,
                               WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
    }
    if (!hsession)
    {
        return GetLastError();
    }

    HINTERNET hconnect = NULL;
    HINTERNET hrequest = NULL;
    SHA256 sha = { 0 };
    DWORD dwRet = _Connect(hsession, pwzUrl, &hconnect, &hrequest);
    HANDLE hfile = INVALID_HANDLE_VALUE;
    if (dwRet == ERROR_SUCCESS)
    {
        hfile = CreateFileW(pwzPath, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
        dwRet = (hfile != INVALID_HANDLE_VALUE) ? ERROR_SUCCESS : GetLastError();
    }
    if (dwRet == ERROR_SUCCESS)
    {
        dwRet = _BeginHash(&sha) ? _ReadFile(hrequest, hfile, &sha, hwndParent, pwzWhat, cbTotal) :
                                   ERROR_INVALID_FUNCTION;
        if (dwRet == ERROR_SUCCESS && !_IsHash(&sha, pwzHash))
        {
            dwRet = ERROR_INVALID_DATA;
        }
    }

    _EndHash(&sha);
    if (hfile != INVALID_HANDLE_VALUE)
    {
        CloseHandle(hfile);
        if (dwRet != ERROR_SUCCESS)
        {
            DeleteFileW(pwzPath);
        }
    }
    if (hrequest)
    {
        WinHttpCloseHandle(hrequest);
    }
    if (hconnect)
    {
        WinHttpCloseHandle(hconnect);
    }
    WinHttpCloseHandle(hsession);
    return dwRet;
}

// What, address, path, size, SHA-256.  If this fails there is no file.
NSISFUNCTION(Download)
{
    WCHAR wzWhat[CCH_MAXTEXT];
    WCHAR wzUrl[CCH_MAXTEXT];
    WCHAR wzPath[CCH_MAXTEXT];
    WCHAR wzSize[40];
    WCHAR wzHash[CCH_MAXTEXT];
    LONGLONG cb = 0;
    _Pop(ppstack, wzWhat, ARRAYSIZE(wzWhat));
    _Pop(ppstack, wzUrl, ARRAYSIZE(wzUrl));
    _Pop(ppstack, wzPath, ARRAYSIZE(wzPath));
    _Pop(ppstack, wzSize, ARRAYSIZE(wzSize));
    _Pop(ppstack, wzHash, ARRAYSIZE(wzHash));
    StrToInt64ExW(wzSize, STIF_DEFAULT, &cb);
    _PushError(ppstack, cchString, _Download(hwndParent, wzWhat, wzUrl, wzPath, cb, wzHash));
}

//****************************************************************************
//
//  Service
//

// Close it with CloseServiceHandle
static SC_HANDLE _OpenService(LPCWSTR pwzName, DWORD dwAccess)
{
    SC_HANDLE hsvc = NULL;
    SC_HANDLE hscm = OpenSCManagerW(NULL, NULL, SC_MANAGER_CONNECT);
    if (hscm)
    {
        hsvc = OpenServiceW(hscm, pwzName, dwAccess);
        DWORD dwError = GetLastError();
        CloseServiceHandle(hscm);
        SetLastError(dwError);
    }
    return hsvc;
}

// The program that the service runs, without its arguments.  FALSE if there is no such
// service.
static BOOL _GetServiceProgram(LPCWSTR pwzName, LPWSTR pwzProgram, int cchProgram)
{
    pwzProgram[0] = L'\0';
    SC_HANDLE hsvc = _OpenService(pwzName, SERVICE_QUERY_CONFIG);
    if (!hsvc)
    {
        return FALSE;
    }

    DWORD cb = 0;
    QueryServiceConfigW(hsvc, NULL, 0, &cb);
    QUERY_SERVICE_CONFIGW *pqsc = (QUERY_SERVICE_CONFIGW *)LocalAlloc(LPTR, cb);
    if (pqsc && QueryServiceConfigW(hsvc, pqsc, cb, &cb))
    {
        StrCpyNW(pwzProgram, pqsc->lpBinaryPathName, cchProgram);
        PathRemoveArgsW(pwzProgram);
        PathUnquoteSpacesW(pwzProgram);
    }
    LocalFree(pqsc);
    CloseServiceHandle(hsvc);
    return TRUE;
}

static BOOL _IsOurs(LPCWSTR pwzName, LPCWSTR pwzProgram)
{
    WCHAR wzProgram[MAX_PATH];
    return _GetServiceProgram(pwzName, wzProgram, ARRAYSIZE(wzProgram)) && StrCmpIW(wzProgram, pwzProgram) == 0;
}

static DWORD _WaitForState(SC_HANDLE hsvc, DWORD dwState)
{
    for (int i = 0; i < WAIT_SERVICE; i += WAIT_STEP)
    {
        SERVICE_STATUS ss;
        if (!QueryServiceStatus(hsvc, &ss))
        {
            return GetLastError();
        }
        if (ss.dwCurrentState == dwState)
        {
            return ERROR_SUCCESS;
        }
        if (ss.dwCurrentState == SERVICE_STOPPED)
        {
            return ss.dwWin32ExitCode ? ss.dwWin32ExitCode : ERROR_SERVICE_NOT_ACTIVE;
        }
        Sleep(WAIT_STEP);
    }
    return ERROR_TIMEOUT;
}

// The service starts more of them, which go away by themselves when it stops
static BOOL _IsRunning(LPCWSTR pwzProgram)
{
    BOOL fRet = FALSE;
    HANDLE hsnap = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    if (hsnap != INVALID_HANDLE_VALUE)
    {
        PROCESSENTRY32W pe = { sizeof(pe) };
        for (BOOL fMore = Process32FirstW(hsnap, &pe); fMore && !fRet; fMore = Process32NextW(hsnap, &pe))
        {
            WCHAR wzPath[MAX_PATH];
            DWORD cch = ARRAYSIZE(wzPath);
            HANDLE hprocess = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pe.th32ProcessID);
            if (hprocess)
            {
                fRet = QueryFullProcessImageNameW(hprocess, 0, wzPath, &cch) && StrCmpIW(wzPath, pwzProgram) == 0;
                CloseHandle(hprocess);
            }
        }
        CloseHandle(hsnap);
    }
    return fRet;
}

static DWORD _StopService(LPCWSTR pwzName, LPCWSTR pwzProgram)
{
    DWORD dwRet = ERROR_SUCCESS;
    if (_IsOurs(pwzName, pwzProgram))
    {
        SC_HANDLE hsvc = _OpenService(pwzName, SERVICE_STOP | SERVICE_QUERY_STATUS);
        if (!hsvc)
        {
            return GetLastError();
        }
        SERVICE_STATUS ss;
        if (ControlService(hsvc, SERVICE_CONTROL_STOP, &ss))
        {
            dwRet = _WaitForState(hsvc, SERVICE_STOPPED);
        }
        else if (GetLastError() != ERROR_SERVICE_NOT_ACTIVE)
        {
            dwRet = GetLastError();
        }
        CloseServiceHandle(hsvc);
    }

    for (int i = 0; i < WAIT_PROCESS && dwRet == ERROR_SUCCESS && _IsRunning(pwzProgram); i += WAIT_STEP)
    {
        Sleep(WAIT_STEP);
    }
    return dwRet;
}

static DWORD _CreateService(LPCWSTR pwzName, LPCWSTR pwzTitle, LPCWSTR pwzProgram, LPCWSTR pwzArguments,
                            LPCWSTR pwzSecurity)
{
    WCHAR wzCommand[2 * MAX_PATH];
    wnsprintfW(wzCommand, ARRAYSIZE(wzCommand), L"\"%s\" %s", pwzProgram, pwzArguments);
    SC_HANDLE hscm = OpenSCManagerW(NULL, NULL, SC_MANAGER_CONNECT | SC_MANAGER_CREATE_SERVICE);
    if (!hscm)
    {
        return GetLastError();
    }

    // It is there already if somebody installs it again.  Never touch the one of another
    // program.
    SC_HANDLE hsvc;
    if (_IsOurs(pwzName, pwzProgram))
    {
        hsvc = OpenServiceW(hscm, pwzName, SERVICE_CHANGE_CONFIG | WRITE_DAC);
        if (hsvc && !ChangeServiceConfigW(hsvc, SERVICE_WIN32_OWN_PROCESS, SERVICE_AUTO_START,
                                          SERVICE_ERROR_NORMAL, wzCommand, NULL, NULL, NULL, NULL, NULL, pwzTitle))
        {
            DWORD dwError = GetLastError();
            CloseServiceHandle(hsvc);
            hsvc = NULL;
            SetLastError(dwError);
        }
    }
    else
    {
        hsvc = CreateServiceW(hscm, pwzName, pwzTitle, SERVICE_CHANGE_CONFIG | WRITE_DAC,
                              SERVICE_WIN32_OWN_PROCESS, SERVICE_AUTO_START, SERVICE_ERROR_NORMAL,
                              wzCommand, NULL, NULL, NULL, NULL, NULL);
    }

    DWORD dwRet = hsvc ? ERROR_SUCCESS : GetLastError();
    CloseServiceHandle(hscm);
    if (hsvc)
    {
        PSECURITY_DESCRIPTOR psd = NULL;
        if (!ConvertStringSecurityDescriptorToSecurityDescriptorW(pwzSecurity, SDDL_REVISION_1, &psd, NULL) ||
            !SetServiceObjectSecurity(hsvc, DACL_SECURITY_INFORMATION, psd))
        {
            dwRet = GetLastError();
        }
        LocalFree(psd);
        CloseServiceHandle(hsvc);
    }
    return dwRet;
}

// Name.  Pushes the full path of its program, or an empty string if there is no such
// service.
NSISFUNCTION(GetService)
{
    UNREFERENCED_PARAMETER(hwndParent);
    WCHAR wzName[256];
    WCHAR wzProgram[MAX_PATH];
    _Pop(ppstack, wzName, ARRAYSIZE(wzName));
    _GetServiceProgram(wzName, wzProgram, ARRAYSIZE(wzProgram));
    _Push(ppstack, cchString, wzProgram);
}

// Name, title, program, arguments, permissions.  This doesn't start it.
NSISFUNCTION(AddService)
{
    UNREFERENCED_PARAMETER(hwndParent);
    WCHAR wzName[256];
    WCHAR wzTitle[256];
    WCHAR wzProgram[MAX_PATH];
    WCHAR wzArguments[MAX_PATH];
    WCHAR wzSecurity[CCH_MAXTEXT];
    _Pop(ppstack, wzName, ARRAYSIZE(wzName));
    _Pop(ppstack, wzTitle, ARRAYSIZE(wzTitle));
    _Pop(ppstack, wzProgram, ARRAYSIZE(wzProgram));
    _Pop(ppstack, wzArguments, ARRAYSIZE(wzArguments));
    _Pop(ppstack, wzSecurity, ARRAYSIZE(wzSecurity));
    _PushError(ppstack, cchString, _CreateService(wzName, wzTitle, wzProgram, wzArguments, wzSecurity));
}

// Name
NSISFUNCTION(RunService)
{
    UNREFERENCED_PARAMETER(hwndParent);
    WCHAR wzName[256];
    _Pop(ppstack, wzName, ARRAYSIZE(wzName));
    DWORD dwRet;
    SC_HANDLE hsvc = _OpenService(wzName, SERVICE_START | SERVICE_QUERY_STATUS);
    if (!hsvc)
    {
        dwRet = GetLastError();
    }
    else
    {
        dwRet = (StartServiceW(hsvc, 0, NULL) || GetLastError() == ERROR_SERVICE_ALREADY_RUNNING) ?
                _WaitForState(hsvc, SERVICE_RUNNING) : GetLastError();
        CloseServiceHandle(hsvc);
    }
    _PushError(ppstack, cchString, dwRet);
}

// Name, program.  Waits until the program is gone.  Both of these do nothing to the service
// if it runs another program.
NSISFUNCTION(StopService)
{
    UNREFERENCED_PARAMETER(hwndParent);
    WCHAR wzName[256];
    WCHAR wzProgram[MAX_PATH];
    _Pop(ppstack, wzName, ARRAYSIZE(wzName));
    _Pop(ppstack, wzProgram, ARRAYSIZE(wzProgram));
    _PushError(ppstack, cchString, _StopService(wzName, wzProgram));
}

NSISFUNCTION(RemoveService)
{
    UNREFERENCED_PARAMETER(hwndParent);
    WCHAR wzName[256];
    WCHAR wzProgram[MAX_PATH];
    _Pop(ppstack, wzName, ARRAYSIZE(wzName));
    _Pop(ppstack, wzProgram, ARRAYSIZE(wzProgram));

    DWORD dwRet = ERROR_SUCCESS;
    if (_IsOurs(wzName, wzProgram))
    {
        dwRet = _StopService(wzName, wzProgram);
        SC_HANDLE hsvc = _OpenService(wzName, DELETE);
        if (!hsvc || !DeleteService(hsvc))
        {
            dwRet = GetLastError();
        }
        if (hsvc)
        {
            CloseServiceHandle(hsvc);
        }
    }
    _PushError(ppstack, cchString, dwRet);
}

//****************************************************************************
//
//  Scheduled tasks
//

static BOOL _IsTaskFor(IRegisteredTask *prt, LPCWSTR pwzProgram)
{
    BOOL fRet = FALSE;
    ITaskDefinition *ptd = NULL;
    IActionCollection *pac = NULL;
    IAction *pa = NULL;
    IExecAction *pea = NULL;
    BSTR bstrPath = NULL;
    if (SUCCEEDED(prt->get_Definition(&ptd)) && SUCCEEDED(ptd->get_Actions(&pac)) &&
        SUCCEEDED(pac->get_Item(1, &pa)) && SUCCEEDED(pa->QueryInterface(IID_IExecAction, (void **)&pea)) &&
        SUCCEEDED(pea->get_Path(&bstrPath)) && bstrPath)
    {
        fRet = (StrCmpIW(bstrPath, pwzProgram) == 0);
    }
    SysFreeString(bstrPath);

    IUnknown *rgpunk[] = { pea, pa, pac, ptd };
    for (int i = 0; i < ARRAYSIZE(rgpunk); i++)
    {
        if (rgpunk[i])
        {
            rgpunk[i]->Release();
        }
    }
    return fRet;
}

static void _RemoveTasks(ITaskFolder *ptf, LPCWSTR pwzProgram)
{
    IRegisteredTaskCollection *prtc;
    if (SUCCEEDED(ptf->GetTasks(TASK_ENUM_HIDDEN, &prtc)))
    {
        // n.b. the numbers start at 1.  This is a copy, so they don't change.
        LONG c = 0;
        prtc->get_Count(&c);
        for (LONG i = 1; i <= c; i++)
        {
            VARIANT varIndex;
            IRegisteredTask *prt;
            varIndex.vt   = VT_I4;
            varIndex.lVal = i;
            if (SUCCEEDED(prtc->get_Item(varIndex, &prt)))
            {
                BSTR bstrName = NULL;
                if (_IsTaskFor(prt, pwzProgram) && SUCCEEDED(prt->get_Name(&bstrName)))
                {
                    ptf->DeleteTask(bstrName, 0);
                    SysFreeString(bstrName);
                }
                prt->Release();
            }
        }
        prtc->Release();
    }
}

// Folder, program.  Removes the tasks of all users that start the program, and the folder if
// there is nothing else in it.  There is no result, they don't hurt anybody without it.
NSISFUNCTION(RemoveTasks)
{
    UNREFERENCED_PARAMETER(hwndParent);
    UNREFERENCED_PARAMETER(cchString);
    WCHAR wzFolder[256];
    WCHAR wzProgram[MAX_PATH];
    _Pop(ppstack, wzFolder, ARRAYSIZE(wzFolder));
    _Pop(ppstack, wzProgram, ARRAYSIZE(wzProgram));

    HRESULT hrInit = CoInitialize(NULL);
    ITaskService *pts;
    if (SUCCEEDED(CoCreateInstance(CLSID_TaskScheduler, NULL, CLSCTX_INPROC_SERVER, IID_ITaskService, (void **)&pts)))
    {
        VARIANT varEmpty;
        VariantInit(&varEmpty);
        BSTR bstrRoot = SysAllocString(L"\\");
        BSTR bstrFolder = SysAllocString(wzFolder);
        ITaskFolder *ptfRoot;
        if (SUCCEEDED(pts->Connect(varEmpty, varEmpty, varEmpty, varEmpty)) &&
            SUCCEEDED(pts->GetFolder(bstrRoot, &ptfRoot)))
        {
            ITaskFolder *ptf;
            if (SUCCEEDED(ptfRoot->GetFolder(bstrFolder, &ptf)))
            {
                _RemoveTasks(ptf, wzProgram);
                ptf->Release();
                ptfRoot->DeleteFolder(bstrFolder, 0);
            }
            ptfRoot->Release();
        }
        SysFreeString(bstrRoot);
        SysFreeString(bstrFolder);
        pts->Release();
    }
    if (SUCCEEDED(hrInit))
    {
        CoUninitialize();
    }
}

//****************************************************************************
//
//  Permissions
//

// Replaces all of them.  Nothing comes from the parent folder anymore.
static DWORD _SetAccess(LPWSTR pwzPath, LPCWSTR pwzSecurity)
{
    PSECURITY_DESCRIPTOR psd;
    PACL pacl;
    BOOL fPresent;
    BOOL fDefaulted;
    if (!ConvertStringSecurityDescriptorToSecurityDescriptorW(pwzSecurity, SDDL_REVISION_1, &psd, NULL))
    {
        return GetLastError();
    }
    DWORD dwRet = (GetSecurityDescriptorDacl(psd, &fPresent, &pacl, &fDefaulted) && fPresent) ?
                  SetNamedSecurityInfoW(pwzPath, SE_FILE_OBJECT,
                                        DACL_SECURITY_INFORMATION | PROTECTED_DACL_SECURITY_INFORMATION,
                                        NULL, NULL, pacl, NULL) :
                  ERROR_INVALID_PARAMETER;
    LocalFree(psd);
    return dwRet;
}

//***   _SetKeyAccess
// NOTES
//  SetSecurityInfo gets the inherited entries from the parent again.  We are a 32-bit
//  process, so it looks for the parent of a 64-bit key in the wrong place and finds
//  nothing, and then not even an administrator can write there.  This one takes the list
//  the way it is, with the inherited ones that have been in there before.
static DWORD _SetKeyAccess(HKEY hkey, PACL pacl)
{
    SECURITY_DESCRIPTOR sd;
    if (!InitializeSecurityDescriptor(&sd, SECURITY_DESCRIPTOR_REVISION) ||
        !SetSecurityDescriptorDacl(&sd, TRUE, pacl, FALSE))
    {
        return GetLastError();
    }
    return RegSetKeySecurity(hkey, DACL_SECURITY_INFORMATION, &sd);
}

// Everybody in pwzSecurity gets access, all others keep what they have
static DWORD _AddAccess(HANDLE h, SE_OBJECT_TYPE type, LPCWSTR pwzSecurity)
{
    PSECURITY_DESCRIPTOR psdNew = NULL;
    PSECURITY_DESCRIPTOR psdOld = NULL;
    PACL paclNew;
    PACL paclOld = NULL;
    BOOL fPresent;
    BOOL fDefaulted;
    if (!ConvertStringSecurityDescriptorToSecurityDescriptorW(pwzSecurity, SDDL_REVISION_1, &psdNew, NULL))
    {
        return GetLastError();
    }

    DWORD dwRet = (GetSecurityDescriptorDacl(psdNew, &fPresent, &paclNew, &fDefaulted) && fPresent) ?
                  GetSecurityInfo(h, type, DACL_SECURITY_INFORMATION, NULL, NULL, &paclOld, NULL, &psdOld) :
                  ERROR_INVALID_PARAMETER;
    EXPLICIT_ACCESSW rgea[8];
    int cea = 0;
    for (DWORD i = 0; dwRet == ERROR_SUCCESS && i < paclNew->AceCount; i++)
    {
        ACCESS_ALLOWED_ACE *pace;
        if (cea == ARRAYSIZE(rgea) || !GetAce(paclNew, i, (void **)&pace) ||
            pace->Header.AceType != ACCESS_ALLOWED_ACE_TYPE)
        {
            dwRet = ERROR_INVALID_PARAMETER;
            break;
        }
        ZeroMemory(&rgea[cea], sizeof(rgea[cea]));
        rgea[cea].grfAccessPermissions = pace->Mask;
        rgea[cea].grfAccessMode        = GRANT_ACCESS;
        rgea[cea].grfInheritance       = pace->Header.AceFlags;
        BuildTrusteeWithSidW(&rgea[cea].Trustee, (PSID)&pace->SidStart);
        cea++;
    }

    PACL paclAll = NULL;
    if (dwRet == ERROR_SUCCESS)
    {
        dwRet = SetEntriesInAclW(cea, rgea, paclOld, &paclAll);
    }
    if (dwRet == ERROR_SUCCESS)
    {
        dwRet = (type == SE_REGISTRY_KEY) ? _SetKeyAccess((HKEY)h, paclAll) :
                SetSecurityInfo(h, type, DACL_SECURITY_INFORMATION, NULL, NULL, paclAll, NULL);
    }
    LocalFree(paclAll);
    LocalFree(psdOld);
    LocalFree(psdNew);
    return dwRet;
}

// Folder, permissions
NSISFUNCTION(SetFolderAccess)
{
    UNREFERENCED_PARAMETER(hwndParent);
    WCHAR wzPath[MAX_PATH];
    WCHAR wzSecurity[CCH_MAXTEXT];
    _Pop(ppstack, wzPath, ARRAYSIZE(wzPath));
    _Pop(ppstack, wzSecurity, ARRAYSIZE(wzSecurity));
    _PushError(ppstack, cchString, _SetAccess(wzPath, wzSecurity));
}

// Folder, permissions
NSISFUNCTION(AddFolderAccess)
{
    UNREFERENCED_PARAMETER(hwndParent);
    WCHAR wzPath[MAX_PATH];
    WCHAR wzSecurity[CCH_MAXTEXT];
    _Pop(ppstack, wzPath, ARRAYSIZE(wzPath));
    _Pop(ppstack, wzSecurity, ARRAYSIZE(wzSecurity));

    DWORD dwRet;
    HANDLE h = CreateFileW(wzPath, READ_CONTROL | WRITE_DAC, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
                           NULL, OPEN_EXISTING, FILE_FLAG_BACKUP_SEMANTICS, NULL);
    if (h == INVALID_HANDLE_VALUE)
    {
        dwRet = GetLastError();
    }
    else
    {
        dwRet = _AddAccess(h, SE_FILE_OBJECT, wzSecurity);
        CloseHandle(h);
    }
    _PushError(ppstack, cchString, dwRet);
}

// Key below HKEY_LOCAL_MACHINE, permissions.  Always the 64-bit one if there are two.
NSISFUNCTION(AddKeyAccess)
{
    UNREFERENCED_PARAMETER(hwndParent);
    WCHAR wzKey[MAX_PATH];
    WCHAR wzSecurity[CCH_MAXTEXT];
    _Pop(ppstack, wzKey, ARRAYSIZE(wzKey));
    _Pop(ppstack, wzSecurity, ARRAYSIZE(wzSecurity));

    HKEY hkey;
    DWORD dwRet = RegOpenKeyExW(HKEY_LOCAL_MACHINE, wzKey, 0, READ_CONTROL | WRITE_DAC | KEY_READ | KEY_WOW64_64KEY,
                                &hkey);
    if (dwRet == ERROR_SUCCESS)
    {
        dwRet = _AddAccess(hkey, SE_REGISTRY_KEY, wzSecurity);
        RegCloseKey(hkey);
    }
    _PushError(ppstack, cchString, dwRet);
}

BOOL WINAPI DllMain(HINSTANCE hinst, DWORD dwReason, void *)
{
    if (dwReason == DLL_PROCESS_ATTACH)
    {
        DisableThreadLibraryCalls(hinst);
    }
    return TRUE;
}
