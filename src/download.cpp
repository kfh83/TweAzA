#include "precomp.h"
#include "download.h"
#include "version.h"
#include <winhttp.h>

// NO Localize
const WCHAR c_wzUserAgent[] = L"TweAzA/" VERSION_TEXT;

// NO Localize: any small file will do for Download_Ping
const WCHAR c_wzPingPath[] = L"/robots.txt";

#define CCH_FIRSTBUFFER     (64 * 1024)
#define CCH_MAXFILE         (32 * 1024 * 1024)

#define TIMEOUT_CONNECT     15000       // ms
#define TIMEOUT_TRANSFER    30000

typedef struct tagREQUEST
{
    HWND    hwndNotify;             // NULL for a ping, nobody wants to have the file
    UINT    uMsg;
    UINT    id;
    WCHAR   wzHost[80];
    WCHAR   wzPath[256];
} REQUEST;

static BOOL _ReadAll(HINTERNET hRequest, DOWNLOAD *pdl)
{
    UINT cchMax = 0;
    for (;;)
    {
        if (pdl->cch == cchMax)
        {
            cchMax = cchMax ? 2 * cchMax : CCH_FIRSTBUFFER;
            if (cchMax > CCH_MAXFILE)
            {
                return FALSE;
            }

            char *pch = (char *)(pdl->pch ? LocalReAlloc(pdl->pch, cchMax, LMEM_MOVEABLE) :
                                            LocalAlloc(LMEM_FIXED, cchMax));
            if (!pch)
            {
                return FALSE;
            }
            pdl->pch = pch;
        }

        DWORD cb = 0;
        if (!WinHttpReadData(hRequest, pdl->pch + pdl->cch, cchMax - pdl->cch, &cb))
        {
            return FALSE;
        }
        if (cb == 0)
        {
            return TRUE;
        }
        pdl->cch += cb;
    }
}

// *pdwStatus stays 0 if there was no answer
static BOOL _SendRequest(HINTERNET hRequest, DWORD *pdwStatus)
{
    // Only Windows 8.1 and up can unpack it, the others get the whole file
    DWORD dwDecompression = WINHTTP_DECOMPRESSION_FLAG_ALL;
    WinHttpSetOption(hRequest, WINHTTP_OPTION_DECOMPRESSION, &dwDecompression, sizeof(dwDecompression));

    DWORD cb = sizeof(*pdwStatus);
    return WinHttpSendRequest(hRequest, WINHTTP_NO_ADDITIONAL_HEADERS, 0,
                              WINHTTP_NO_REQUEST_DATA, 0, 0, 0) &&
           WinHttpReceiveResponse(hRequest, NULL) &&
           WinHttpQueryHeaders(hRequest, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER,
                               WINHTTP_HEADER_NAME_BY_INDEX, pdwStatus, &cb,
                               WINHTTP_NO_HEADER_INDEX) &&
           *pdwStatus == HTTP_STATUS_OK;
}

static BOOL _Download(const REQUEST *preq, DOWNLOAD *pdl, BOOL *pfConnected)
{
    BOOL fPing = !preq->hwndNotify;
    BOOL fRet = FALSE;
    DWORD dwStatus = 0;
    HINTERNET hSession = WinHttpOpen(c_wzUserAgent, WINHTTP_ACCESS_TYPE_DEFAULT_PROXY,
                                     WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
    if (hSession)
    {
        // Windows 7 has this one, but doesn't use it unless somebody asks
        DWORD dwProtocols = WINHTTP_FLAG_SECURE_PROTOCOL_TLS1_2;
        WinHttpSetOption(hSession, WINHTTP_OPTION_SECURE_PROTOCOLS, &dwProtocols, sizeof(dwProtocols));
        WinHttpSetTimeouts(hSession, TIMEOUT_CONNECT, TIMEOUT_CONNECT, TIMEOUT_TRANSFER, TIMEOUT_TRANSFER);

        HINTERNET hConnect = WinHttpConnect(hSession, preq->wzHost, INTERNET_DEFAULT_HTTPS_PORT, 0);
        if (hConnect)
        {
            HINTERNET hRequest = WinHttpOpenRequest(hConnect, fPing ? L"HEAD" : L"GET", preq->wzPath, NULL,
                                                    WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES,
                                                    WINHTTP_FLAG_SECURE);
            if (hRequest)
            {
                fRet = _SendRequest(hRequest, &dwStatus) && (fPing || _ReadAll(hRequest, pdl));
                WinHttpCloseHandle(hRequest);
            }
            WinHttpCloseHandle(hConnect);
        }
        WinHttpCloseHandle(hSession);
    }

    // Not every mod has every file, that is a fine answer too.  An error from the
    // proxy or from a broken server isn't.
    *pfConnected = fRet || (dwStatus >= HTTP_STATUS_BAD_REQUEST && dwStatus < HTTP_STATUS_SERVER_ERROR &&
                            dwStatus != HTTP_STATUS_PROXY_AUTH_REQ);
    pdl->fNotFound = (dwStatus == HTTP_STATUS_NOT_FOUND);
    return fRet;
}

// From Download_SetNotify
static HWND s_hwndConnection = NULL;
static UINT s_uConnectionMsg = 0;

void Download_SetNotify(HWND hwnd, UINT uMsg)
{
    s_hwndConnection = hwnd;
    s_uConnectionMsg = uMsg;
}

static DWORD WINAPI _ThreadProc(LPVOID pv)
{
    REQUEST *preq = (REQUEST *)pv;
    DOWNLOAD *pdl = (DOWNLOAD *)LocalAlloc(LPTR, sizeof(*pdl));
    if (pdl)
    {
        pdl->id = preq->id;
        BOOL fConnected;
        if (!_Download(preq, pdl, &fConnected))
        {
            LocalFree(pdl->pch);
            pdl->pch = NULL;
            pdl->cch = 0;
        }
        if (s_hwndConnection && StrCmpW(preq->wzHost, SZ_MODSHOST) == 0)
        {
            PostMessage(s_hwndConnection, s_uConnectionMsg, fConnected, 0);
        }

        // The window may be gone by now.  n.b. without one this would be a message for
        // our own thread.
        if (!preq->hwndNotify || !PostMessage(preq->hwndNotify, preq->uMsg, 0, (LPARAM)pdl))
        {
            Download_Free(pdl);
        }
    }
    LocalFree(preq);
    return 0;
}

UINT Download_Start(HWND hwndNotify, UINT uMsg, LPCWSTR pszHost, LPCWSTR pszPath)
{
    static UINT s_idLast = 0;

    UINT id = 0;
    REQUEST *preq = (REQUEST *)LocalAlloc(LPTR, sizeof(*preq));
    if (preq)
    {
        preq->hwndNotify = hwndNotify;
        preq->uMsg       = uMsg;
        preq->id         = ++s_idLast;
        StrCpyNW(preq->wzHost, pszHost, ARRAYSIZE(preq->wzHost));
        StrCpyNW(preq->wzPath, pszPath, ARRAYSIZE(preq->wzPath));

        // n.b. preq belongs to the thread after this
        id = preq->id;
        HANDLE hThread = CreateThread(NULL, 0, _ThreadProc, preq, 0, NULL);
        if (hThread)
        {
            CloseHandle(hThread);
        }
        else
        {
            LocalFree(preq);
            id = 0;
        }
    }
    return id;
}

BOOL Download_Ping()
{
    return Download_Start(NULL, 0, SZ_MODSHOST, c_wzPingPath) != 0;
}

void Download_Free(DOWNLOAD *pdl)
{
    LocalFree(pdl->pch);
    LocalFree(pdl);
}
