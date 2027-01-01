#include "precomp.h"
#include "file.h"

#define CB_MAXFILE          (16 * 1024 * 1024)

LONG LoadFile(LPCTSTR pszPath, char **ppch, UINT *pcch)
{
    *ppch = NULL;
    *pcch = 0;

    // Somebody may be editing it right now
    HANDLE hfile = CreateFile(pszPath, GENERIC_READ,
                              FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
                              NULL, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
    if (hfile == INVALID_HANDLE_VALUE)
    {
        return GetLastError();
    }

    LONG lRet = ERROR_SUCCESS;
    LARGE_INTEGER li;
    if (!GetFileSizeEx(hfile, &li))
    {
        lRet = GetLastError();
    }
    else if (li.QuadPart == 0 || li.QuadPart > CB_MAXFILE)
    {
        lRet = ERROR_INVALID_DATA;
    }
    else
    {
        char *pch = (char *)LocalAlloc(LMEM_FIXED, li.LowPart);
        DWORD cb;
        if (!pch)
        {
            lRet = ERROR_OUTOFMEMORY;
        }
        else if (!ReadFile(hfile, pch, li.LowPart, &cb, NULL))
        {
            lRet = GetLastError();
            LocalFree(pch);
        }
        else
        {
            *ppch = pch;
            *pcch = cb;
        }
    }
    CloseHandle(hfile);
    return lRet;
}

LONG SaveFile(LPCTSTR pszPath, const char *pch, UINT cch)
{
    TCHAR szTemp[MAX_PATH];
    if (lstrlen(pszPath) + 4 >= ARRAYSIZE(szTemp))
    {
        return ERROR_FILENAME_EXCED_RANGE;
    }
    wnsprintf(szTemp, ARRAYSIZE(szTemp), TEXT("%s.tmp"), pszPath);

    HANDLE hfile = CreateFile(szTemp, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
    if (hfile == INVALID_HANDLE_VALUE)
    {
        return GetLastError();
    }

    // The new name must not get to the disk before the data does
    DWORD cchWritten;
    LONG lRet = (WriteFile(hfile, pch, cch, &cchWritten, NULL) && FlushFileBuffers(hfile)) ?
                ERROR_SUCCESS : GetLastError();
    CloseHandle(hfile);

    if (lRet == ERROR_SUCCESS &&
        !MoveFileEx(szTemp, pszPath, MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH))
    {
        // We may write to the folder, so this only means that somebody has the
        // file open
        lRet = GetLastError();
        if (lRet == ERROR_ACCESS_DENIED)
        {
            lRet = ERROR_SHARING_VIOLATION;
        }
    }
    if (lRet != ERROR_SUCCESS)
    {
        DeleteFile(szTemp);
    }
    return lRet;
}

BOOL DeletePath(LPCTSTR pszPath, BOOL fRecycle)
{
    if (!PathFileExists(pszPath))
    {
        return TRUE;
    }

    // n.b. this is a list, with one more null at the end
    TCHAR szPath[MAX_PATH + 1];
    ZeroMemory(szPath, sizeof(szPath));
    StrCpyN(szPath, pszPath, MAX_PATH);

    SHFILEOPSTRUCT sfo = { 0 };
    sfo.wFunc  = FO_DELETE;
    sfo.pFrom  = szPath;
    sfo.fFlags = FOF_SILENT | FOF_NOCONFIRMATION | FOF_NOERRORUI;
    if (fRecycle)
    {
        sfo.fFlags |= FOF_ALLOWUNDO;
    }
    return SHFileOperation(&sfo) == 0 && !PathFileExists(szPath);
}
