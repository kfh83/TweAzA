#include "precomp.h"
#include "compiler.h"
#include "file.h"
#include "windhawk.h"

////////////////////////////////////////////////////////////////////////////
//
// compiler.cpp
//
// A mod is one source file that becomes one DLL for every kind of process.  The
// arguments are the same ones that Windhawk uses, so that a mod doesn't notice
// who has compiled it.
//
// Since Windhawk 2.0 there is windhawk-cli.exe.  That one knows the arguments better
// than we do, but it can only compile a mod by installing it.  So it gets a portable
// Windhawk of its own, which is nothing but a windhawk.ini in an empty folder.  We take
// the DLLs from there, and install them in the same way as all others.
//
// The files in between are in the folder with the compiled mods.  Only
// administrators can write there, so nobody else can replace what ends up in
// all of the processes.
//
////////////////////////////////////////////////////////////////////////////

#define CCH_MAXCOMMAND      32767           // no process can get more than that
#define CCH_MAXOUTPUT       (256 * 1024)
#define CANCEL_TIMEOUT      5000            // ms

// Exit codes of windhawk-cli.exe
#define CLI_BADSOURCE       2               // it doesn't look like a mod
#define CLI_NOTCOMPILED     7

// NO Localize
static const struct
{
    LPCTSTR pszFolder;
    LPCTSTR pszTarget;
} c_rgTargets[] =
{
    { TEXT("32"),       TEXT("i686-w64-mingw32") },
    { TEXT("64"),       TEXT("x86_64-w64-mingw32") },
    { TEXT("arm64"),    TEXT("aarch64-w64-mingw32") },
};

//****************************************************************************
//
//  Command line
//

typedef struct tagCOMMAND
{
    LPTSTR  psz;                    // CCH_MAXCOMMAND
    int     cch;
    BOOL    fTooLong;
} COMMAND;

static void _AddChars(COMMAND *pcmd, TCHAR ch, int c)
{
    while (c-- > 0)
    {
        if (pcmd->cch < CCH_MAXCOMMAND - 1)
        {
            pcmd->psz[pcmd->cch++] = ch;
            pcmd->psz[pcmd->cch] = TEXT('\0');
        }
        else
        {
            pcmd->fTooLong = TRUE;
        }
    }
}

// Backslashes only mean something else in front of a quotation mark
static void _AddArgument(COMMAND *pcmd, LPCTSTR psz)
{
    if (pcmd->cch > 0)
    {
        _AddChars(pcmd, TEXT(' '), 1);
    }

    int cBackslashes = 0;
    _AddChars(pcmd, TEXT('"'), 1);
    for (; *psz; psz++)
    {
        if (*psz == TEXT('\\'))
        {
            cBackslashes++;
        }
        else
        {
            if (*psz == TEXT('"'))
            {
                _AddChars(pcmd, TEXT('\\'), cBackslashes + 1);
            }
            cBackslashes = 0;
        }
        _AddChars(pcmd, *psz, 1);
    }
    _AddChars(pcmd, TEXT('\\'), cBackslashes);
    _AddChars(pcmd, TEXT('"'), 1);
}

// -DWH_MOD_ID=L"some-id"
static void _AddDefine(COMMAND *pcmd, LPCTSTR pszName, LPCTSTR pszValue)
{
    TCHAR szDefine[512];
    wnsprintf(szDefine, ARRAYSIZE(szDefine), TEXT("-D%s=L\"%s\""), pszName, pszValue);
    _AddArgument(pcmd, szDefine);
}

// The options that the mod itself wants to have.  They have spaces between them,
// both kinds of quotation marks can be around one that has a space in it.
static void _AddOptions(COMMAND *pcmd, LPTSTR pszOptions)
{
    LPCTSTR psz = pszOptions;
    while (*psz)
    {
        // Every option gets shorter, so it can go to where it has been
        LPTSTR pszTo = pszOptions;
        TCHAR chQuote = TEXT('\0');
        for (; *psz && (chQuote || (*psz != TEXT(' ') && *psz != TEXT('\t'))); psz++)
        {
            if (*psz == chQuote)
            {
                chQuote = TEXT('\0');
            }
            else if (!chQuote && (*psz == TEXT('"') || *psz == TEXT('\'')))
            {
                chQuote = *psz;
            }
            else
            {
                *pszTo++ = *psz;
            }
        }
        if (*psz)
        {
            psz++;
        }

        // n.b. psz is behind this
        if (pszTo > pszOptions)
        {
            *pszTo = TEXT('\0');
            _AddArgument(pcmd, pszOptions);
        }
    }
}

// Only the name of the program.  Same as below.
static LPTSTR _CreateCliCommand(const COMPILE *pc)
{
    COMMAND cmd = { 0 };
    cmd.psz = (LPTSTR)LocalAlloc(LMEM_FIXED, CCH_MAXCOMMAND * sizeof(TCHAR));
    if (cmd.psz)
    {
        _AddArgument(&cmd, pc->szCommandLine);
    }
    return cmd.psz;
}

// Everything except for the output.  Free it with LocalFree.
static LPTSTR _CreateCommand(const COMPILE *pc, const MODSOURCE *pms, LPCTSTR pszId, LPCTSTR pszVersion)
{
    static const LPCTSTR c_rgpszBefore[] =
    {
        TEXT("-std=c++23"), TEXT("-O2"), TEXT("-shared"), TEXT("-DUNICODE"), TEXT("-D_UNICODE"),
        TEXT("-DWINVER=0x0A00"), TEXT("-D_WIN32_WINNT=0x0A00"), TEXT("-D_WIN32_IE=0x0A00"),
        TEXT("-DNTDDI_VERSION=0x0A000008"), TEXT("-D__USE_MINGW_ANSI_STDIO=0"), TEXT("-DWH_MOD")
    };
    static const LPCTSTR c_rgpszAfter[] =
    {
        TEXT("-x"), TEXT("c++"), TEXT("-"), TEXT("-include"), TEXT("windhawk_api.h"),
        TEXT("-Wl,--export-all-symbols"), TEXT("-target")
    };

    COMMAND cmd = { 0 };
    cmd.psz = (LPTSTR)LocalAlloc(LMEM_FIXED, CCH_MAXCOMMAND * sizeof(TCHAR));
    if (!cmd.psz)
    {
        return NULL;
    }

    TCHAR szPath[MAX_PATH];
    PathCombine(szPath, pc->szCompiler, TEXT("bin\\clang++.exe"));
    _AddArgument(&cmd, szPath);
    for (int i = 0; i < ARRAYSIZE(c_rgpszBefore); i++)
    {
        _AddArgument(&cmd, c_rgpszBefore[i]);
    }
    _AddDefine(&cmd, TEXT("WH_MOD_ID"), pszId);
    _AddDefine(&cmd, TEXT("WH_MOD_VERSION"), pszVersion);
    wnsprintf(szPath, ARRAYSIZE(szPath), TEXT("%s\\%s\\windhawk.lib"), pc->szEngine, pc->pszFolder);
    _AddArgument(&cmd, szPath);
    for (int i = 0; i < ARRAYSIZE(c_rgpszAfter); i++)
    {
        _AddArgument(&cmd, c_rgpszAfter[i]);
    }
    _AddArgument(&cmd, pc->pszTarget);

    LPTSTR pszOptions = ModSource_GetMetadata(pms, "compilerOptions", TEXT(" "));
    if (pszOptions)
    {
        _AddOptions(&cmd, pszOptions);
        LocalFree(pszOptions);
    }

    // There has to be room for the output as well
    if (cmd.fTooLong || cmd.cch + MAX_PATH + 16 > CCH_MAXCOMMAND)
    {
        LocalFree(cmd.psz);
        cmd.psz = NULL;
    }
    return cmd.psz;
}

//****************************************************************************
//
//  Runtime library
//

static BOOL _GetFileTime(LPCTSTR pszPath, FILETIME *pft)
{
    WIN32_FILE_ATTRIBUTE_DATA fad;
    BOOL fRet = GetFileAttributesEx(pszPath, GetFileExInfoStandard, &fad);
    if (fRet)
    {
        *pft = fad.ftLastWriteTime;
    }
    return fRet;
}

// Makes sure that pszTo is the same file as pszFrom.  Most of the time it
// already is, but there may be a new version of Windhawk.
static LONG _CopyLibrary(LPCTSTR pszFrom, LPCTSTR pszTo)
{
    FILETIME ftFrom;
    FILETIME ftTo;
    BOOL fExists = _GetFileTime(pszTo, &ftTo);
    if (!_GetFileTime(pszFrom, &ftFrom))
    {
        return ERROR_FILE_NOT_FOUND;
    }
    if ((fExists && CompareFileTime(&ftFrom, &ftTo) == 0) || CopyFile(pszFrom, pszTo, FALSE))
    {
        return ERROR_SUCCESS;
    }

    LONG lRet = GetLastError();
    if (fExists)
    {
        // Every process with a mod has it loaded, but it can still get another
        // name
        LPCTSTR pszExtension = PathFindExtension(pszTo);
        for (int i = 1; i < 1000; i++)
        {
            TCHAR szOld[MAX_PATH];
            TCHAR szBase[MAX_PATH];
            StrCpyN(szBase, pszTo, (int)(pszExtension - pszTo) + 1);
            wnsprintf(szOld, ARRAYSIZE(szOld), TEXT("%s_temp%d%s"), szBase, i, pszExtension);
            if (MoveFile(pszTo, szOld))
            {
                lRet = CopyFile(pszFrom, pszTo, FALSE) ? ERROR_SUCCESS : GetLastError();
                break;
            }
            if (!PathFileExists(szOld))
            {
                break;
            }
        }
    }
    return lRet;
}

// The compiled mods don't start without these.  Windhawk does the same whenever
// its window opens.
static LONG _CopyLibraries(const COMPILE *pc, LPCTSTR pszModsFolder)
{
    static const struct
    {
        LPCTSTR pszFrom;
        LPCTSTR pszTo;
        BOOL    fOld;               // only if it is there, from an older Windhawk
    } c_rgLibraries[] =
    {
        { TEXT("libc++.dll"),               TEXT("libc++.whl"),             FALSE },
        { TEXT("libunwind.dll"),            TEXT("libunwind.whl"),          FALSE },
        { TEXT("windhawk-mod-shim.dll"),    TEXT("windhawk-mod-shim.dll"),  FALSE },
        { TEXT("libc++.dll"),               TEXT("libc++.dll"),             TRUE },
        { TEXT("libunwind.dll"),            TEXT("libunwind.dll"),          TRUE },
    };

    LONG lRet = ERROR_SUCCESS;
    for (int i = 0; i < ARRAYSIZE(c_rgLibraries) && lRet == ERROR_SUCCESS; i++)
    {
        TCHAR szFrom[MAX_PATH];
        TCHAR szTo[MAX_PATH];
        wnsprintf(szFrom, ARRAYSIZE(szFrom), TEXT("%s\\%s\\bin\\%s"),
                  pc->szCompiler, pc->pszTarget, c_rgLibraries[i].pszFrom);
        wnsprintf(szTo, ARRAYSIZE(szTo), TEXT("%s\\%s"), pszModsFolder, c_rgLibraries[i].pszTo);
        if (!c_rgLibraries[i].fOld || PathFileExists(szTo))
        {
            lRet = _CopyLibrary(szFrom, szTo);
        }
    }
    return lRet;
}

//****************************************************************************
//
//  Compiler
//

static LONG _AddBinary(COMPILE *pc, LPCTSTR pszFolder, LPCTSTR pszPath)
{
    MODBINARY *pmb = &pc->rgmb[pc->cmb];
    LONG lRet = LoadFile(pszPath, &pmb->pch, &pmb->cch);
    if (lRet == ERROR_SUCCESS)
    {
        pmb->pszFolder = pszFolder;
        pc->cmb++;
    }
    return lRet;
}

static void _ReadOutput(COMPILE *pc, HANDLE hRead)
{
    pc->pchOutput = (char *)LocalAlloc(LMEM_FIXED, CCH_MAXOUTPUT);
    for (;;)
    {
        // It has to be read until the end, even if nobody wants to have it.  The
        // compiler would wait for us forever.
        char szBuffer[4096];
        DWORD cb;
        if (!ReadFile(hRead, szBuffer, sizeof(szBuffer), &cb, NULL) || cb == 0)
        {
            break;
        }
        if (pc->pchOutput)
        {
            cb = min(cb, CCH_MAXOUTPUT - pc->cchOutput);
            CopyMemory(pc->pchOutput + pc->cchOutput, szBuffer, cb);
            pc->cchOutput += cb;
        }
    }
}

//-----------------------------------------------------------------------------
// DESCRIPTION:  Runs the command, and waits until it is done.
//
// PARAMETERS:   1. pc - gets what the program has to say
//               2. pszProgram - path of the program
//               3. hSource - the source code, for the program to read
//               4. hOutput - for the normal output, if only the errors matter.  NULL
//                  for both.
//               5. pdwExit - gets the exit code
//
// RETURN:       An error code, or ERROR_SUCCESS if the program has been running.
//-----------------------------------------------------------------------------
static LONG _RunProgram(COMPILE *pc, LPCTSTR pszProgram, HANDLE hSource, HANDLE hOutput, DWORD *pdwExit)
{
    SECURITY_ATTRIBUTES sa = { sizeof(sa), NULL, TRUE };
    HANDLE hRead;
    HANDLE hWrite;
    if (!CreatePipe(&hRead, &hWrite, &sa, 0))
    {
        return GetLastError();
    }
    SetHandleInformation(hRead, HANDLE_FLAG_INHERIT, 0);

    STARTUPINFO si = { sizeof(si) };
    si.dwFlags    = STARTF_USESTDHANDLES;
    si.hStdInput  = hSource;
    si.hStdOutput = hOutput ? hOutput : hWrite;
    si.hStdError  = hWrite;

    LONG lRet = ERROR_SUCCESS;
    PROCESS_INFORMATION pi;
    BOOL fStarted = CreateProcess(pszProgram, pc->pszCommand, NULL, NULL, TRUE,
                                  CREATE_NO_WINDOW | CREATE_SUSPENDED, NULL, pc->szCompiler, &si, &pi);
    if (!fStarted)
    {
        lRet = GetLastError();
    }

    // The end of the output is when nobody has this one open anymore
    CloseHandle(hWrite);
    if (fStarted)
    {
        // n.b. Compile_Cancel sets the flag first, so one of us stops it
        if (pc->hjob)
        {
            AssignProcessToJobObject(pc->hjob, pi.hProcess);
        }
        if (pc->fCanceled)
        {
            TerminateProcess(pi.hProcess, 1);
        }
        ResumeThread(pi.hThread);
        _ReadOutput(pc, hRead);
        WaitForSingleObject(pi.hProcess, INFINITE);
        GetExitCodeProcess(pi.hProcess, pdwExit);
        CloseHandle(pi.hThread);
        CloseHandle(pi.hProcess);
    }
    CloseHandle(hRead);
    return lRet;
}

// Saves the source code, and opens it for the program that is going to read it
static LONG _OpenSource(const COMPILE *pc, LPCTSTR pszPath, HANDLE *phSource)
{
    LONG lRet = SaveFile(pszPath, pc->pchSource, pc->cchSource);
    if (lRet == ERROR_SUCCESS)
    {
        SECURITY_ATTRIBUTES sa = { sizeof(sa), NULL, TRUE };
        *phSource = CreateFile(pszPath, GENERIC_READ, FILE_SHARE_READ, &sa, OPEN_EXISTING,
                               FILE_ATTRIBUTE_NORMAL, NULL);
        if (*phSource == INVALID_HANDLE_VALUE)
        {
            lRet = GetLastError();
        }
    }
    return lRet;
}

static LONG _Compile(COMPILE *pc)
{
    TCHAR szFolder[MAX_PATH];
    TCHAR szSource[MAX_PATH];
    TCHAR szOutput[MAX_PATH];
    LONG lRet = Windhawk_GetModsFolder(pc->pszFolder, szFolder, ARRAYSIZE(szFolder));
    if (lRet == ERROR_SUCCESS)
    {
        lRet = _CopyLibraries(pc, szFolder);
    }
    if (lRet != ERROR_SUCCESS)
    {
        return lRet;
    }

    // n.b. these also create the files
    if (!GetTempFileName(szFolder, TEXT("khs"), 0, szSource))
    {
        return GetLastError();
    }
    if (!GetTempFileName(szFolder, TEXT("kho"), 0, szOutput))
    {
        lRet = GetLastError();
        DeleteFile(szSource);
        return lRet;
    }

    HANDLE hSource;
    lRet = _OpenSource(pc, szSource, &hSource);
    if (lRet == ERROR_SUCCESS)
    {
        // n.b. _CreateCommand has left room for this
        COMMAND cmd = { pc->pszCommand, lstrlen(pc->pszCommand), FALSE };
        DWORD dwExit = 1;
        TCHAR szProgram[MAX_PATH];
        PathCombine(szProgram, pc->szCompiler, TEXT("bin\\clang++.exe"));
        _AddArgument(&cmd, TEXT("-o"));
        _AddArgument(&cmd, szOutput);
        lRet = _RunProgram(pc, szProgram, hSource, NULL, &dwExit);
        CloseHandle(hSource);
        if (lRet == ERROR_SUCCESS && dwExit == 0)
        {
            lRet = _AddBinary(pc, pc->pszFolder, szOutput);
        }
    }
    DeleteFile(szSource);
    DeleteFile(szOutput);
    return lRet;
}

//****************************************************************************
//
//  windhawk-cli.exe
//

// The folder that is going to be the other Windhawk
static LONG _CreateRoot(const COMPILE *pc, LPTSTR pszRoot)
{
    TCHAR szFolder[MAX_PATH];
    LONG lRet = Windhawk_GetModsFolder(pc->pszFolder, szFolder, ARRAYSIZE(szFolder));
    if (lRet != ERROR_SUCCESS)
    {
        return lRet;
    }

    // n.b. this also creates a file with the name
    if (!GetTempFileName(szFolder, TEXT("khr"), 0, pszRoot) || !DeleteFile(pszRoot) ||
        !CreateDirectory(pszRoot, NULL))
    {
        return GetLastError();
    }
    return ERROR_SUCCESS;
}

// NO Localize
static LONG _WriteIni(const COMPILE *pc, LPCTSTR pszRoot)
{
    const struct
    {
        LPCTSTR pszName;
        LPCTSTR pszValue;
    } rgValues[] =
    {
        { TEXT("Portable"),     TEXT("1") },
        { TEXT("AppDataPath"),  TEXT("Data") },
        { TEXT("EnginePath"),   pc->szEngine },
        { TEXT("CompilerPath"), pc->szCompiler },
    };

    // Without the byte order mark it could only have the characters of one language
    TCHAR szIni[MAX_PATH];
    PathCombine(szIni, pszRoot, TEXT("windhawk.ini"));
    LONG lRet = SaveFile(szIni, "\xFF\xFE", 2);
    for (int i = 0; i < ARRAYSIZE(rgValues) && lRet == ERROR_SUCCESS; i++)
    {
        if (!WritePrivateProfileString(TEXT("Storage"), rgValues[i].pszName, rgValues[i].pszValue, szIni))
        {
            lRet = GetLastError();
        }
    }
    return lRet;
}

// Takes the compiled mods out of the other Windhawk.  There can be less of them than
// Windhawk_GetFolders says, it leaves out the ones that nobody would load.
static LONG _LoadBinaries(COMPILE *pc, LPCTSTR pszRoot)
{
    LONG lRet = ERROR_SUCCESS;
    for (int i = 0; i < ARRAYSIZE(c_rgTargets) && lRet == ERROR_SUCCESS; i++)
    {
        TCHAR szPath[MAX_PATH];
        WIN32_FIND_DATA fd;
        wnsprintf(szPath, ARRAYSIZE(szPath), TEXT("%s\\Data\\Engine\\Mods\\%s\\%s*.dll"),
                  pszRoot, c_rgTargets[i].pszFolder, SZ_LOCALPREFIX);
        HANDLE hfind = FindFirstFile(szPath, &fd);
        if (hfind != INVALID_HANDLE_VALUE)
        {
            FindClose(hfind);
            PathRemoveFileSpec(szPath);
            lRet = PathAppend(szPath, fd.cFileName) ? _AddBinary(pc, c_rgTargets[i].pszFolder, szPath) :
                                                      ERROR_FILENAME_EXCED_RANGE;
        }
    }
    return (lRet == ERROR_SUCCESS && pc->cmb == 0) ? ERROR_GEN_FAILURE : lRet;
}

static LONG _RunCli(COMPILE *pc, LPCTSTR pszRoot, HANDLE hSource)
{
    SECURITY_ATTRIBUTES sa = { sizeof(sa), NULL, TRUE };
    HANDLE hOutput = CreateFile(TEXT("NUL"), GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE, &sa,
                                OPEN_EXISTING, 0, NULL);
    if (hOutput == INVALID_HANDLE_VALUE)
    {
        return GetLastError();
    }

    // NO Localize.  A dash is for reading the source code from us.
    const LPCTSTR rgpszArguments[] =
    {
        TEXT("--app-root"), pszRoot, TEXT("--quiet"), TEXT("mod"), TEXT("install"), TEXT("--file"), TEXT("-")
    };
    COMMAND cmd = { pc->pszCommand, lstrlen(pc->pszCommand), FALSE };
    for (int i = 0; i < ARRAYSIZE(rgpszArguments); i++)
    {
        _AddArgument(&cmd, rgpszArguments[i]);
    }

    DWORD dwExit = 1;
    LONG lRet = _RunProgram(pc, pc->szCommandLine, hSource, hOutput, &dwExit);
    CloseHandle(hOutput);
    if (lRet == ERROR_SUCCESS)
    {
        switch (dwExit)
        {
        case 0:
            lRet = _LoadBinaries(pc, pszRoot);
            break;

        case CLI_BADSOURCE:
        case CLI_NOTCOMPILED:
            break;

        default:
            lRet = ERROR_GEN_FAILURE;       // the output says more
            break;
        }
    }
    return lRet;
}

static LONG _CompileAll(COMPILE *pc)
{
    TCHAR szRoot[MAX_PATH];
    TCHAR szSource[MAX_PATH];
    LONG lRet = _CreateRoot(pc, szRoot);
    if (lRet != ERROR_SUCCESS)
    {
        return lRet;
    }

    lRet = _WriteIni(pc, szRoot);
    if (lRet == ERROR_SUCCESS)
    {
        HANDLE hSource;
        PathCombine(szSource, szRoot, TEXT("mod.wh.cpp"));
        lRet = _OpenSource(pc, szSource, &hSource);
        if (lRet == ERROR_SUCCESS)
        {
            lRet = _RunCli(pc, szRoot, hSource);
            CloseHandle(hSource);
        }
    }

    // If the user has stopped it, the compiler may need a moment to let go of its files
    for (int i = 0; !DeletePath(szRoot, FALSE) && i < 10; i++)
    {
        Sleep(100);
    }
    return lRet;
}

static void _FreeBinaries(COMPILE *pc)
{
    for (int i = 0; i < pc->cmb; i++)
    {
        LocalFree(pc->rgmb[i].pch);
    }
}

static DWORD WINAPI _ThreadProc(LPVOID pv)
{
    COMPILE *pc = (COMPILE *)pv;
    pc->lError = pc->fAll ? _CompileAll(pc) : _Compile(pc);

    // The window may be gone by now
    if (!PostMessage(pc->hwndNotify, pc->uMsg, 0, (LPARAM)pc))
    {
        Compile_Release(pc);
    }
    return 0;
}

COMPILE *Compile_Start(HWND hwndNotify, UINT uMsg, const MODSOURCE *pms, LPCTSTR pszId,
                       LPCTSTR pszVersion, LPCTSTR pszFolder)
{
    COMPILE *pc = (COMPILE *)LocalAlloc(LPTR, sizeof(*pc));
    if (!pc)
    {
        return NULL;
    }

    pc->cRef       = 1;
    pc->hwndNotify = hwndNotify;
    pc->uMsg       = uMsg;
    for (int i = 0; i < ARRAYSIZE(c_rgTargets); i++)
    {
        if (StrCmp(c_rgTargets[i].pszFolder, pszFolder) == 0)
        {
            pc->pszFolder = c_rgTargets[i].pszFolder;
            pc->pszTarget = c_rgTargets[i].pszTarget;
        }
    }

    if (pc->pszFolder && Windhawk_GetCompiler(pc->szCompiler, pc->szEngine))
    {
        pc->fAll = Windhawk_GetCommandLine(pc->szCommandLine);
        pc->pszCommand = pc->fAll ? _CreateCliCommand(pc) : _CreateCommand(pc, pms, pszId, pszVersion);
        pc->pchSource = (char *)LocalAlloc(LMEM_FIXED, pms->cch);
    }
    if (pc->pszCommand && pc->pchSource)
    {
        CopyMemory(pc->pchSource, pms->pch, pms->cch);
        pc->cchSource = pms->cch;

        // Nobody has to wait for the compiler if we exit.  Without a job it would
        // just go on until it is done.
        pc->hjob = CreateJobObject(NULL, NULL);
        if (pc->hjob)
        {
            JOBOBJECT_EXTENDED_LIMIT_INFORMATION jeli = { 0 };
            jeli.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;
            SetInformationJobObject(pc->hjob, JobObjectExtendedLimitInformation, &jeli, sizeof(jeli));
        }

        pc->cRef++;             // for the thread, and then for the message
        pc->hThread = CreateThread(NULL, 0, _ThreadProc, pc, 0, NULL);
        if (pc->hThread)
        {
            return pc;
        }
        pc->cRef--;
    }
    Compile_Release(pc);
    return NULL;
}

void Compile_Release(COMPILE *pc)
{
    if (InterlockedDecrement(&pc->cRef) == 0)
    {
        if (pc->hThread)
        {
            CloseHandle(pc->hThread);
        }
        if (pc->hjob)
        {
            CloseHandle(pc->hjob);
        }
        _FreeBinaries(pc);
        LocalFree(pc->pchOutput);
        LocalFree(pc->pchSource);
        LocalFree(pc->pszCommand);
        LocalFree(pc);
    }
}

void Compile_Cancel(COMPILE *pc)
{
    InterlockedExchange(&pc->fCanceled, TRUE);
    if (pc->hjob)
    {
        TerminateJobObject(pc->hjob, 1);
    }

    // So that it can still delete its files if we are about to exit
    WaitForSingleObject(pc->hThread, CANCEL_TIMEOUT);
    Compile_Release(pc);
}
