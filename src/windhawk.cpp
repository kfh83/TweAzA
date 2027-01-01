#include "precomp.h"
#include <sddl.h>       // for ConvertSidToStringSid
#include "windhawk.h"
#include "advanced.h"
#include "file.h"
#include "library.h"
#include "modset.h"
#include "modsrc.h"
#include "profile.h"

////////////////////////////////////////////////////////////////////////////
//
// windhawk.cpp
//
// windhawk.ini is next to windhawk.exe, and says where everything else is:
//
//      <RegistryKey>\Settings                      options of Windhawk
//      <RegistryKey>\Engine\Settings               ditto, for the engine
//      <RegistryKey>\Engine\Mods\<id>              options of the mod
//      <RegistryKey>\Engine\Mods\<id>\Settings     what the user has set
//      <RegistryKey>\Engine\Mods\<id>\Users\<SID>  see _OpenScope
//      <RegistryKey>\Engine\ModsWritable\<id>      what the mod itself has saved
//      <AppDataPath>\ModsSource\<id>.wh.cpp        source code
//      <AppDataPath>\EditorWorkspace\Drafts        the same for changes to local
//                                                  mods that are not compiled yet
//      <AppDataPath>\Engine\Mods\32                <id>_<version>_<number>.dll,
//                                                  also in 64 and arm64
//      <AppDataPath>\Engine\ModsWritable\mod-storage\<id>  files of the mod
//      <AppDataPath>\userprofile.json              see profile.h
//
// All of the keys are in the 64-bit part of the registry, even for a 32-bit
// process.
//
// The portable version has no service, and could be anywhere.  We don't look
// for that one.
//
////////////////////////////////////////////////////////////////////////////

#define CMODSGROW           32

// NO Localize
static const TCHAR c_szService[] = TEXT("Windhawk");

// NO Localize: values of a mod since Windhawk 2.0, see MODINFO
#define SZ_BLOCKEDVALUE     TEXT("Nuked")
#define SZ_NOUPDATESVALUE   TEXT("UpdatesDisabledForVersion")

// n.b. all of the mods in g_library are in one of these, see _GetInstalledMod
typedef struct tagINSTALLEDMOD
{
    MODINFO     mod;
    MODSOURCE   src;
    ULONGLONG   ullStamp;           // see _GetStamp
} INSTALLEDMOD;

static HDPA s_hdpaMods = NULL;      // INSTALLEDMOD *
static TCHAR s_szRootKey[MAX_PATH]; // below HKEY_LOCAL_MACHINE, same for the others
static TCHAR s_szModsKey[MAX_PATH];
static TCHAR s_szModsWritableKey[MAX_PATH];
static TCHAR s_szUserKey[200];      // below the one of a mod.  Empty if we don't know who we are.
static TCHAR s_szAppData[MAX_PATH];
static TCHAR s_szProgram[MAX_PATH]; // windhawk.exe
static TCHAR s_szCompiler[MAX_PATH];
static TCHAR s_szEngine[MAX_PATH];

// NO Localize: below AppDataPath
static const LPCTSTR c_rgpszFolders[] =
{
    TEXT("Engine\\Mods\\32"), TEXT("Engine\\Mods\\64"), TEXT("Engine\\Mods\\arm64")
};

C_ASSERT(ARRAYSIZE(c_rgpszFolders) == MAX_BINARIES);

//****************************************************************************
//
//  Service
//

// Opens the service, if there is one.  Close it with CloseServiceHandle.
static SC_HANDLE _OpenService(DWORD dwAccess)
{
    SC_HANDLE hsvc = NULL;
    SC_HANDLE hscm = OpenSCManager(NULL, NULL, SC_MANAGER_CONNECT);
    if (hscm)
    {
        hsvc = OpenService(hscm, c_szService, dwAccess);
        CloseServiceHandle(hscm);
    }
    return hsvc;
}

int Windhawk_GetStatus()
{
    int iStatus = WHS_NOTINSTALLED;
    SC_HANDLE hsvc = _OpenService(SERVICE_QUERY_STATUS);
    if (hsvc)
    {
        SERVICE_STATUS ss = { 0 };
        iStatus = (QueryServiceStatus(hsvc, &ss) && ss.dwCurrentState == SERVICE_RUNNING) ?
                  WHS_RUNNING : WHS_STOPPED;
        CloseServiceHandle(hsvc);
    }
    return iStatus;
}

// Full path of windhawk.ini
static BOOL _GetIniPath(LPTSTR pszPath, int cchPath)
{
    BOOL fRet = FALSE;
    SC_HANDLE hsvc = _OpenService(SERVICE_QUERY_CONFIG);
    if (hsvc)
    {
        DWORD cb = 0;
        QueryServiceConfig(hsvc, NULL, 0, &cb);
        QUERY_SERVICE_CONFIG *pqsc = (QUERY_SERVICE_CONFIG *)LocalAlloc(LPTR, cb);
        if (pqsc && QueryServiceConfig(hsvc, pqsc, cb, &cb))
        {
            // "C:\Program Files\Windhawk\windhawk.exe" -service
            StrCpyN(pszPath, pqsc->lpBinaryPathName, cchPath);
            PathRemoveArgs(pszPath);
            PathUnquoteSpaces(pszPath);
            fRet = PathRemoveFileSpec(pszPath) && PathAppend(pszPath, TEXT("windhawk.ini"));
        }
        LocalFree(pqsc);
        CloseServiceHandle(hsvc);
    }
    return fRet;
}

//****************************************************************************
//
//  Registry
//

static HKEY _OpenKey(HKEY hkeyParent, LPCTSTR pszKey)
{
    HKEY hkey;
    return (RegOpenKeyEx(hkeyParent, pszKey, 0, KEY_READ | KEY_WOW64_64KEY, &hkey) == ERROR_SUCCESS) ?
           hkey : NULL;
}

static ULONGLONG _Hash(ULONGLONG ull, const void *pv, DWORD cb)
{
    for (const BYTE *pb = (const BYTE *)pv; cb > 0; cb--)
    {
        ull = (ull ^ *pb++) * 1099511628211;    // FNV-1a
    }
    return ull;
}

// Has to come before adding up some of these.  Otherwise two values that go from 0 to 1,
// or back, can cancel each other out.
static ULONGLONG _MixHash(ULONGLONG ull)
{
    ull = (ull ^ (ull >> 33)) * 0xFF51AFD7ED558CCD;     // from MurmurHash3
    ull = (ull ^ (ull >> 33)) * 0xC4CEB9FE1A85EC53;
    return ull ^ (ull >> 33);
}

// All of the values together.  The order doesn't matter, Windhawk writes them
// again from the start when it saves the settings.
static ULONGLONG _HashValues(HKEY hkey, ULONGLONG ullStart)
{
    DWORD cchMaxName = 0;
    DWORD cbMaxData = 0;
    RegQueryInfoKey(hkey, NULL, NULL, NULL, NULL, NULL, NULL, NULL, &cchMaxName, &cbMaxData, NULL, NULL);
    LPTSTR pszName = (LPTSTR)LocalAlloc(LMEM_FIXED, (cchMaxName + 1) * sizeof(TCHAR));
    BYTE *pbData = (BYTE *)LocalAlloc(LMEM_FIXED, max(cbMaxData, 1));

    ULONGLONG ullSum = 0;
    for (DWORD i = 0; pszName && pbData; i++)
    {
        DWORD cchName = cchMaxName + 1;
        DWORD cbData = cbMaxData;
        DWORD dwType;
        LONG lRet = RegEnumValue(hkey, i, pszName, &cchName, NULL, &dwType, pbData, &cbData);
        if (lRet == ERROR_MORE_DATA)
        {
            continue;       // it is changing right now, there will be another message
        }
        if (lRet != ERROR_SUCCESS)
        {
            break;
        }

        // Saving the same settings again is not a change
        if (StrCmpI(pszName, TEXT("SettingsChangeTime")) != 0)
        {
            ULONGLONG ull = _Hash(ullStart, pszName, cchName * sizeof(TCHAR));
            ull = _Hash(ull, &dwType, sizeof(dwType));
            ullSum += _MixHash(_Hash(ull, pbData, cbData));
        }
    }
    LocalFree(pszName);
    LocalFree(pbData);
    return ullSum;
}

static ULONGLONG _HashOptions(HKEY hkeyOptions, ULONGLONG ullStart)
{
    ULONGLONG ull = _HashValues(hkeyOptions, ullStart);
    HKEY hkey = _OpenKey(hkeyOptions, TEXT("Settings"));
    if (hkey)
    {
        ull += _HashValues(hkey, ullStart + 1);
        RegCloseKey(hkey);
    }
    return ull;
}

// What the user who runs us has for the mod, no matter whether that is in use.  NULL
// if there is nothing.
static HKEY _OpenUserKey(HKEY hkeyMod)
{
    return s_szUserKey[0] ? _OpenKey(hkeyMod, s_szUserKey) : NULL;
}

// Different for everything that a mod can have in the registry
static ULONGLONG _GetStamp(HKEY hkeyMod)
{
    const ULONGLONG c_ullStart = 14695981039346656037;
    ULONGLONG ull = _HashOptions(hkeyMod, c_ullStart);
    HKEY hkeyUser = _OpenUserKey(hkeyMod);
    if (hkeyUser)
    {
        ull += _HashOptions(hkeyUser, c_ullStart + 2);
        RegCloseKey(hkeyUser);
    }
    return ull;
}

static INSTALLEDMOD *_GetInstalledMod(const MODINFO *pmod)
{
    return CONTAINING_RECORD(pmod, INSTALLEDMOD, mod);
}

// 0 if it isn't there
static DWORD _ReadNumber(HKEY hkey, LPCTSTR pszValue)
{
    DWORD dw = 0;
    DWORD cb = sizeof(dw);
    return (RegGetValue(hkey, NULL, pszValue, RRF_RT_REG_DWORD, NULL, &dw, &cb) == ERROR_SUCCESS) ?
           dw : 0;
}

static void _FindUserKey()
{
    s_szUserKey[0] = TEXT('\0');

    HANDLE hToken;
    if (OpenProcessToken(GetCurrentProcess(), TOKEN_QUERY, &hToken))
    {
        union
        {
            TOKEN_USER  tu;
            BYTE        rgb[sizeof(TOKEN_USER) + SECURITY_MAX_SID_SIZE];
        } user;
        DWORD cb;
        LPTSTR pszSid;
        if (GetTokenInformation(hToken, TokenUser, &user, sizeof(user), &cb) &&
            ConvertSidToStringSid(user.tu.User.Sid, &pszSid))
        {
            wnsprintf(s_szUserKey, ARRAYSIZE(s_szUserKey), TEXT("Users\\%s"), pszSid);
            LocalFree(pszSid);
        }
        CloseHandle(hToken);
    }
}

// n.b. Windhawk writes this value last, and deletes it first.  Without it there is
// only a part of the others.
static BOOL _IsUserKeyComplete(HKEY hkeyUser)
{
    return RegGetValue(hkeyUser, NULL, TEXT("Disabled"), RRF_RT_REG_DWORD, NULL, NULL, NULL) == ERROR_SUCCESS;
}

//-----------------------------------------------------------------------------
// DESCRIPTION:  Opens the key with everything that the user can change.
//
//               Since Windhawk 2.0 a user can have all of that for himself, in a
//               key below the one of the mod.  The engine doesn't look at the other
//               one then.  What came with the mod, like its version and its list of
//               processes, is always in the key of the mod.
//
// PARAMETERS:   1. hkeyMod - the mod
//               2. samDesired - KEY_READ, and KEY_WRITE for changing something
//               3. phkey - gets the key, which may be the same one.  Close it.
//               4. pfUser - gets TRUE if it is only for this user
//
// RETURN:       An error code.
//-----------------------------------------------------------------------------
static LONG _OpenScope(HKEY hkeyMod, REGSAM samDesired, HKEY *phkey, BOOL *pfUser)
{
    HKEY hkeyUser = _OpenUserKey(hkeyMod);
    *pfUser = FALSE;
    if (hkeyUser)
    {
        *pfUser = _IsUserKeyComplete(hkeyUser) && _ReadNumber(hkeyUser, TEXT("UserScoped")) &&
                  Windhawk_IsVersion2();
        RegCloseKey(hkeyUser);
    }
    return RegOpenKeyEx(hkeyMod, *pfUser ? s_szUserKey : NULL, 0, samDesired | KEY_WOW64_64KEY, phkey);
}

typedef struct tagOPENMOD
{
    HKEY    hkey;
    HKEY    hkeyScope;              // both of these are from _OpenScope
    BOOL    fUser;
    BOOL    fCurrent;               // it is still the way that we know it
} OPENMOD;

// Never creates the key.  Something that isn't installed has to stay that way.  If this
// works it needs a _CloseMod.
static LONG _OpenModForWriting(const MODINFO *pmod, OPENMOD *pom)
{
    HKEY hkeyMods;
    LONG lRet = RegOpenKeyEx(HKEY_LOCAL_MACHINE, s_szModsKey, 0, KEY_READ | KEY_WOW64_64KEY, &hkeyMods);
    if (lRet == ERROR_SUCCESS)
    {
        lRet = RegOpenKeyEx(hkeyMods, pmod->pszId, 0, KEY_READ | KEY_WRITE | KEY_WOW64_64KEY, &pom->hkey);
        RegCloseKey(hkeyMods);
    }
    if (lRet == ERROR_SUCCESS)
    {
        lRet = _OpenScope(pom->hkey, KEY_READ | KEY_WRITE, &pom->hkeyScope, &pom->fUser);
        if (lRet == ERROR_SUCCESS)
        {
            pom->fCurrent = (_GetStamp(pom->hkey) == _GetInstalledMod(pmod)->ullStamp);
        }
        else
        {
            RegCloseKey(pom->hkey);
        }
    }
    return lRet;
}

// What we have written is not news.  But if somebody else has changed the mod as
// well, it still has to be loaded again.
static void _CloseMod(const OPENMOD *pom, const MODINFO *pmod)
{
    if (pom->fCurrent)
    {
        _GetInstalledMod(pmod)->ullStamp = _GetStamp(pom->hkey);
    }
    RegCloseKey(pom->hkeyScope);
    RegCloseKey(pom->hkey);
}

static LONG _WriteNumber(HKEY hkey, LPCTSTR pszValue, DWORD dw)
{
    return RegSetValueEx(hkey, pszValue, 0, REG_DWORD, (const BYTE *)&dw, sizeof(dw));
}

static LONG _WriteString(HKEY hkey, LPCTSTR pszValue, LPCTSTR psz)
{
    return RegSetValueEx(hkey, pszValue, 0, REG_SZ, (const BYTE *)psz, (lstrlen(psz) + 1) * sizeof(TCHAR));
}

// Windhawk puts all of the names in one string, with a | between them.
//
// returns:
//      the string with pszSeparator instead, or NULL if it isn't there.  Free it
//      with LocalFree.
static LPTSTR _ReadNames(HKEY hkey, LPCTSTR pszValue, LPCTSTR pszSeparator)
{
    DWORD cb = 0;
    if (RegGetValue(hkey, NULL, pszValue, RRF_RT_REG_SZ, NULL, NULL, &cb) != ERROR_SUCCESS)
    {
        return NULL;
    }

    LPTSTR pszNames = NULL;
    LPTSTR pszFrom = (LPTSTR)LocalAlloc(LPTR, cb);
    if (pszFrom && RegGetValue(hkey, NULL, pszValue, RRF_RT_REG_SZ, NULL, pszFrom, &cb) == ERROR_SUCCESS)
    {
        pszNames = (LPTSTR)LocalAlloc(LMEM_FIXED,
                       (lstrlen(pszFrom) * lstrlen(pszSeparator) + 1) * sizeof(TCHAR));
        if (pszNames)
        {
            LPTSTR pszTo = pszNames;
            for (LPCTSTR psz = pszFrom; *psz; psz++)
            {
                if (*psz == TEXT('|'))
                {
                    lstrcpy(pszTo, pszSeparator);
                    pszTo += lstrlen(pszTo);
                }
                else
                {
                    *pszTo++ = *psz;
                }
            }
            *pszTo = TEXT('\0');
        }
    }
    LocalFree(pszFrom);
    return pszNames;
}

static void _ReadSettings(HKEY hkeyMod, CStoredValues *pstore)
{
    HKEY hkey = _OpenKey(hkeyMod, TEXT("Settings"));
    if (!hkey)
    {
        return;
    }

    DWORD cchMaxName = 0;
    DWORD cbMaxData = 0;
    RegQueryInfoKey(hkey, NULL, NULL, NULL, NULL, NULL, NULL, NULL, &cchMaxName, &cbMaxData, NULL, NULL);

    // The data doesn't have to be terminated
    LPTSTR pszName = (LPTSTR)LocalAlloc(LMEM_FIXED, (cchMaxName + 1) * sizeof(TCHAR));
    BYTE *pbData = (BYTE *)LocalAlloc(LMEM_FIXED, cbMaxData + 2 * sizeof(TCHAR));
    for (DWORD i = 0; pszName && pbData; i++)
    {
        DWORD cchName = cchMaxName + 1;
        DWORD cbData = cbMaxData;
        DWORD dwType;
        LONG lRet = RegEnumValue(hkey, i, pszName, &cchName, NULL, &dwType, pbData, &cbData);
        if (lRet == ERROR_MORE_DATA)
        {
            continue;       // Windhawk has just changed this one
        }
        if (lRet != ERROR_SUCCESS)
        {
            break;
        }

        if (dwType == REG_DWORD && cbData == sizeof(DWORD))
        {
            TCHAR szNumber[16];
            wnsprintf(szNumber, ARRAYSIZE(szNumber), TEXT("%d"), *(const int *)pbData);
            pstore->Add(pszName, szNumber, TRUE);
        }
        else if (dwType == REG_SZ)
        {
            ZeroMemory(pbData + cbData, 2 * sizeof(TCHAR));
            pstore->Add(pszName, (LPCTSTR)pbData, FALSE);
        }
    }
    LocalFree(pszName);
    LocalFree(pbData);
    RegCloseKey(hkey);
}

// The lists of processes in Advanced
static const struct
{
    int     iSetting;
    LPCTSTR pszValue;
} c_rgNames[] =
{
    { ADV_INCLUDE,  TEXT("IncludeCustom") },
    { ADV_EXCLUDE,  TEXT("ExcludeCustom") },
};

static SETTINGVALUE *_ReadAdvanced(HKEY hkeyScope)
{
    SETTINGVALUE *psv;
    if (SettingValues_Create(ADV_MAX, NULL, &psv))
    {
        for (int i = 0; i < ARRAYSIZE(c_rgNames); i++)
        {
            LPTSTR psz = _ReadNames(hkeyScope, c_rgNames[i].pszValue, TEXT("\r\n"));
            if (psz)
            {
                StrCpyN(psv[c_rgNames[i].iSetting].szText, psz, ARRAYSIZE(psv->szText));
                LocalFree(psz);
            }
        }

        psv[ADV_LOGGING].iValue = _ReadNumber(hkeyScope, TEXT("DebugLoggingEnabled")) ? 2 :
                                  _ReadNumber(hkeyScope, TEXT("LoggingEnabled")) ? 1 : 0;
        psv[ADV_CUSTOMONLY].iValue = _ReadNumber(hkeyScope, TEXT("IncludeExcludeCustomOnly")) != 0;
        psv[ADV_PATTERNS].iValue = _ReadNumber(hkeyScope, TEXT("PatternsMatchCriticalSystemProcesses")) != 0;
    }
    return psv;
}

//****************************************************************************
//
//  Saving
//

// Windhawk doesn't keep track of the mods that the user has made
static BOOL _GetProfilePath(LPCTSTR pszId, LPTSTR pszPath)
{
    return !ModInfo_IsLocal(pszId) && PathCombine(pszPath, s_szAppData, TEXT("userprofile.json"));
}

static void _UpdateProfile(LPCTSTR pszId, int iChange, LPCTSTR pszVersion)
{
    TCHAR szPath[MAX_PATH];
    if (_GetProfilePath(pszId, szPath))
    {
        Profile_UpdateMod(szPath, pszId, iChange, pszVersion);
    }
}

LONG Windhawk_EnableMod(const MODINFO *pmod, BOOL fEnable)
{
    OPENMOD om;
    LONG lRet = _OpenModForWriting(pmod, &om);
    if (lRet == ERROR_SUCCESS)
    {
        lRet = _WriteNumber(om.hkeyScope, TEXT("Disabled"), !fEnable);
        _CloseMod(&om, pmod);

        // The profile is about the whole computer
        if (lRet == ERROR_SUCCESS && !om.fUser)
        {
            _UpdateProfile(pmod->pszId, fEnable ? PROFILE_ENABLED : PROFILE_DISABLED, NULL);
        }
    }
    return lRet;
}

LONG Windhawk_HoldMod(const MODINFO *pmod, BOOL fHold)
{
    OPENMOD om;
    LONG lRet = _OpenModForWriting(pmod, &om);
    if (lRet == ERROR_SUCCESS)
    {
        // n.b. this is for all users, there is only one version of a mod
        lRet = _WriteString(om.hkey, SZ_NOUPDATESVALUE, fHold ? SZ_NOUPDATES : TEXT(""));
        _CloseMod(&om, pmod);
    }
    if (lRet == ERROR_SUCCESS)
    {
        _UpdateProfile(pmod->pszId, fHold ? PROFILE_HELD : PROFILE_NOTHELD, NULL);
    }
    return lRet;
}

static LONG _OpenSettingsForWriting(HKEY hkeyMod, HKEY *phkey)
{
    return RegCreateKeyEx(hkeyMod, TEXT("Settings"), 0, NULL, 0, KEY_READ | KEY_WRITE | KEY_WOW64_64KEY,
                          NULL, phkey, NULL);
}

static LONG _WriteValues(HKEY hkeySettings, const CStoredValues *pstore)
{
    LONG lRet = ERROR_SUCCESS;
    for (int i = 0; i < pstore->GetCount() && lRet == ERROR_SUCCESS; i++)
    {
        const STOREDVALUE *pval = pstore->GetValue(i);
        lRet = pval->fNumber ? _WriteNumber(hkeySettings, pval->szKey, (DWORD)StrToInt(pval->pszValue)) :
                               _WriteString(hkeySettings, pval->szKey, pval->pszValue);
    }
    return lRet;
}

// The engine only reads the settings again when this is different, so call it
// after changing them.  It is in seconds since 1970, the user can be faster than
// that.
static LONG _TouchSettings(HKEY hkeyMod)
{
    FILETIME ft;
    GetSystemTimeAsFileTime(&ft);
    ULARGE_INTEGER uli;
    uli.LowPart  = ft.dwLowDateTime;
    uli.HighPart = ft.dwHighDateTime;
    DWORD dwTime = (DWORD)(uli.QuadPart / 10000000 - 11644473600) & 0x7FFFFFFF;
    if (dwTime == _ReadNumber(hkeyMod, TEXT("SettingsChangeTime")))
    {
        dwTime++;
    }
    return _WriteNumber(hkeyMod, TEXT("SettingsChangeTime"), dwTime);
}

// Writes all of the values in pstore, and takes out the lines that a list
// doesn't have anymore
static LONG _WriteSettings(HKEY hkeyScope, const MODINFO *pmod, const SETTINGVALUE *psvOld,
                           const SETTINGVALUE *psvNew, const CStoredValues *pstore)
{
    CStoredValues storeOld;
    _ReadSettings(hkeyScope, &storeOld);

    HKEY hkey;
    LONG lRet = _OpenSettingsForWriting(hkeyScope, &hkey);
    if (lRet != ERROR_SUCCESS)
    {
        return lRet;
    }

    lRet = _WriteValues(hkey, pstore);
    for (int i = 0; i < pmod->cSettings && lRet == ERROR_SUCCESS; i++)
    {
        const MODSETTING *pss = &pmod->pSettings[i];
        if (pss->iType == ST_LINES && !SettingValue_IsEqual(pss, &psvOld[i], &psvNew[i]))
        {
            int cOld = storeOld.GetElementCount(pss->pszKey);
            for (int j = pstore->GetElementCount(pss->pszKey); j < cOld; j++)
            {
                TCHAR szKey[CCH_SETTINGKEY];
                SettingValue_GetLineKey(pss, j, szKey, ARRAYSIZE(szKey));
                RegDeleteValue(hkey, szKey);
            }
        }
    }
    RegCloseKey(hkey);
    return lRet;
}

LONG Windhawk_SaveSettings(const MODINFO *pmod, const SETTINGVALUE *psvOld, const SETTINGVALUE *psvNew)
{
    CStoredValues store;
    for (int i = 0; i < pmod->cSettings; i++)
    {
        const MODSETTING *pss = &pmod->pSettings[i];
        if (!SettingValue_IsEqual(pss, &psvOld[i], &psvNew[i]))
        {
            if (pss->fReadOnly)
            {
                return ERROR_MORE_DATA;
            }
            if (!SettingValue_Write(pss, &psvNew[i], &store))
            {
                return ERROR_OUTOFMEMORY;
            }
        }
    }
    if (store.GetCount() == 0)
    {
        return ERROR_SUCCESS;
    }

    OPENMOD om;
    LONG lRet = _OpenModForWriting(pmod, &om);
    if (lRet == ERROR_SUCCESS)
    {
        lRet = _WriteSettings(om.hkeyScope, pmod, psvOld, psvNew, &store);

        // Also after an error, some of them may have changed by then
        LONG lRetTime = _TouchSettings(om.hkeyScope);
        if (lRet == ERROR_SUCCESS)
        {
            lRet = lRetTime;
        }
        _CloseMod(&om, pmod);
    }
    return lRet;
}

LONG Windhawk_ReplaceSettings(const MODINFO *pmod, const CStoredValues *pstore)
{
    OPENMOD om;
    HKEY hkey;
    LONG lRet = _OpenModForWriting(pmod, &om);
    if (lRet != ERROR_SUCCESS)
    {
        return lRet;
    }

    CStoredValues storeOld;
    _ReadSettings(om.hkeyScope, &storeOld);
    lRet = _OpenSettingsForWriting(om.hkeyScope, &hkey);
    if (lRet == ERROR_SUCCESS)
    {
        lRet = _WriteValues(hkey, pstore);
        for (int i = 0; i < storeOld.GetCount() && lRet == ERROR_SUCCESS; i++)
        {
            LPCTSTR pszKey = storeOld.GetValue(i)->szKey;
            if (!pstore->Find(pszKey))
            {
                RegDeleteValue(hkey, pszKey);
            }
        }
        RegCloseKey(hkey);

        // Also after an error, some of them may have changed by then
        LONG lRetTime = _TouchSettings(om.hkeyScope);
        if (lRet == ERROR_SUCCESS)
        {
            lRet = lRetTime;
        }
    }
    _CloseMod(&om, pmod);
    return lRet;
}

void Windhawk_ReadSettings(const MODINFO *pmod, CStoredValues *pstore)
{
    pstore->Clear();
    HKEY hkeyMods = s_szModsKey[0] ? _OpenKey(HKEY_LOCAL_MACHINE, s_szModsKey) : NULL;
    HKEY hkeyMod = hkeyMods ? _OpenKey(hkeyMods, pmod->pszId) : NULL;
    if (hkeyMod)
    {
        HKEY hkeyScope;
        BOOL fUser;
        if (_OpenScope(hkeyMod, KEY_READ, &hkeyScope, &fUser) == ERROR_SUCCESS)
        {
            _ReadSettings(hkeyScope, pstore);
            RegCloseKey(hkeyScope);
        }
        RegCloseKey(hkeyMod);
    }
    if (hkeyMods)
    {
        RegCloseKey(hkeyMods);
    }
}

// Turns the lines into one string with a | between them, without the characters
// that can't be in a path.  Windhawk leaves out the same ones.
//
// returns:
//      an error code
static LONG _WriteNames(HKEY hkey, LPCTSTR pszValue, LPCTSTR pszLines)
{
    LPTSTR pszNames = (LPTSTR)LocalAlloc(LMEM_FIXED, (lstrlen(pszLines) + 1) * sizeof(TCHAR));
    if (!pszNames)
    {
        return ERROR_OUTOFMEMORY;
    }

    LPTSTR pszTo = pszNames;
    while (*pszLines)
    {
        LPTSTR pszName = pszTo;
        if (pszTo > pszNames)
        {
            *pszTo++ = TEXT('|');
        }

        LPTSTR pszFirst = pszTo;
        for (; *pszLines && *pszLines != TEXT('\r') && *pszLines != TEXT('\n'); pszLines++)
        {
            BOOL fSpace = (*pszLines == TEXT(' ') || *pszLines == TEXT('\t'));
            if (!StrChr(TEXT("\"/<>|"), *pszLines) && !(fSpace && pszTo == pszFirst))
            {
                *pszTo++ = *pszLines;
            }
        }
        while (pszTo > pszFirst && (pszTo[-1] == TEXT(' ') || pszTo[-1] == TEXT('\t')))
        {
            pszTo--;
        }
        if (pszTo == pszFirst)
        {
            pszTo = pszName;        // an empty line
        }
        while (*pszLines == TEXT('\r') || *pszLines == TEXT('\n'))
        {
            pszLines++;
        }
    }
    *pszTo = TEXT('\0');

    LONG lRet = _WriteString(hkey, pszValue, pszNames);
    LocalFree(pszNames);
    return lRet;
}

static LONG _WriteModNames(HKEY hkeyScope, LPCTSTR pszValue, LPCTSTR pszLines)
{
    // The user has only seen the beginning of it if it is too long
    LPTSTR pszOld = _ReadNames(hkeyScope, pszValue, TEXT("\r\n"));
    BOOL fFits = (!pszOld || lstrlen(pszOld) < ARRAYSIZE(((SETTINGVALUE *)NULL)->szText));
    LocalFree(pszOld);
    return fFits ? _WriteNames(hkeyScope, pszValue, pszLines) : ERROR_MORE_DATA;
}

LONG Windhawk_SaveAdvanced(const MODINFO *pmod, const SETTINGVALUE *psvOld, const SETTINGVALUE *psvNew)
{
    OPENMOD om;
    LONG lRet = _OpenModForWriting(pmod, &om);
    if (lRet != ERROR_SUCCESS)
    {
        return lRet;
    }

    for (int i = 0; i < ARRAYSIZE(c_rgNames) && lRet == ERROR_SUCCESS; i++)
    {
        int iSetting = c_rgNames[i].iSetting;
        if (StrCmp(psvOld[iSetting].szText, psvNew[iSetting].szText) != 0)
        {
            lRet = _WriteModNames(om.hkeyScope, c_rgNames[i].pszValue, psvNew[iSetting].szText);
        }
    }

    int iLogging = psvNew[ADV_LOGGING].iValue;
    const struct
    {
        int     iSetting;
        LPCTSTR pszValue;
        BOOL    fValue;
    } rgFlags[] =
    {
        { ADV_LOGGING,      TEXT("LoggingEnabled"),             iLogging == 1 },
        { ADV_LOGGING,      TEXT("DebugLoggingEnabled"),        iLogging == 2 },
        { ADV_CUSTOMONLY,   TEXT("IncludeExcludeCustomOnly"),   psvNew[ADV_CUSTOMONLY].iValue != 0 },
        { ADV_PATTERNS,     TEXT("PatternsMatchCriticalSystemProcesses"), psvNew[ADV_PATTERNS].iValue != 0 },
    };
    for (int i = 0; i < ARRAYSIZE(rgFlags) && lRet == ERROR_SUCCESS; i++)
    {
        if (psvOld[rgFlags[i].iSetting].iValue != psvNew[rgFlags[i].iSetting].iValue)
        {
            lRet = _WriteNumber(om.hkeyScope, rgFlags[i].pszValue, rgFlags[i].fValue);
        }
    }
    _CloseMod(&om, pmod);
    return lRet;
}

//****************************************************************************
//
//  Options
//

// Creates the key if it is for writing
static LONG _OpenOptions(int iGroup, BOOL fWrite, HKEY *phkey)
{
    TCHAR szKey[MAX_PATH];
    if (!s_szRootKey[0] ||
        !PathCombine(szKey, s_szRootKey, (iGroup == WHO_APP) ? TEXT("Settings") : TEXT("Engine\\Settings")))
    {
        return ERROR_FILE_NOT_FOUND;
    }
    return fWrite ? RegCreateKeyEx(HKEY_LOCAL_MACHINE, szKey, 0, NULL, 0, KEY_SET_VALUE | KEY_WOW64_64KEY,
                                   NULL, phkey, NULL) :
                    RegOpenKeyEx(HKEY_LOCAL_MACHINE, szKey, 0, KEY_READ | KEY_WOW64_64KEY, phkey);
}

BOOL Windhawk_ReadOption(int iGroup, LPCTSTR pszName, int *pi)
{
    HKEY hkey;
    if (_OpenOptions(iGroup, FALSE, &hkey) != ERROR_SUCCESS)
    {
        return FALSE;
    }

    DWORD dw;
    DWORD cb = sizeof(dw);
    LONG lRet = RegGetValue(hkey, NULL, pszName, RRF_RT_REG_DWORD, NULL, &dw, &cb);
    RegCloseKey(hkey);
    if (lRet == ERROR_SUCCESS)
    {
        *pi = (int)dw;
    }
    return lRet == ERROR_SUCCESS;
}

LONG Windhawk_WriteOption(int iGroup, LPCTSTR pszName, int i)
{
    HKEY hkey;
    LONG lRet = _OpenOptions(iGroup, TRUE, &hkey);
    if (lRet == ERROR_SUCCESS)
    {
        lRet = _WriteNumber(hkey, pszName, (DWORD)i);
        RegCloseKey(hkey);
    }
    return lRet;
}

LPTSTR Windhawk_ReadOptionNames(int iGroup, LPCTSTR pszName)
{
    LPTSTR psz = NULL;
    HKEY hkey;
    if (_OpenOptions(iGroup, FALSE, &hkey) == ERROR_SUCCESS)
    {
        psz = _ReadNames(hkey, pszName, TEXT("\r\n"));
        RegCloseKey(hkey);
    }
    return psz;
}

LONG Windhawk_WriteOptionNames(int iGroup, LPCTSTR pszName, LPCTSTR pszLines)
{
    HKEY hkey;
    LONG lRet = _OpenOptions(iGroup, TRUE, &hkey);
    if (lRet == ERROR_SUCCESS)
    {
        lRet = _WriteNames(hkey, pszName, pszLines);
        RegCloseKey(hkey);
    }
    return lRet;
}

// n.b. the setup program is a 32-bit one, this is the only value in that part of
// the registry
void Windhawk_SetSetupLanguage(WORD wLanguage)
{
    HKEY hkey;
    if (RegCreateKeyEx(HKEY_LOCAL_MACHINE, s_szRootKey, 0, NULL, 0, KEY_SET_VALUE | KEY_WOW64_32KEY,
                       NULL, &hkey, NULL) == ERROR_SUCCESS)
    {
        _WriteNumber(hkey, TEXT("language"), wLanguage);
        RegCloseKey(hkey);
    }
}

// Runs a program without a window
//
// returns:
//      FALSE if it can't be started, or if it has failed within dwWait ms
static BOOL _Run(LPCTSTR pszProgram, LPCTSTR pszArguments, DWORD dwWait)
{
    TCHAR szCommand[2 * MAX_PATH];
    wnsprintf(szCommand, ARRAYSIZE(szCommand), TEXT("\"%s\" %s"), pszProgram, pszArguments);

    STARTUPINFO si = { sizeof(si) };
    PROCESS_INFORMATION pi;
    if (!CreateProcess(pszProgram, szCommand, NULL, NULL, FALSE, CREATE_NO_WINDOW, NULL, NULL, &si, &pi))
    {
        return FALSE;
    }

    DWORD dwExit = 0;
    if (dwWait > 0 && WaitForSingleObject(pi.hProcess, dwWait) == WAIT_OBJECT_0)
    {
        GetExitCodeProcess(pi.hProcess, &dwExit);
    }
    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);
    return dwExit == 0;
}

BOOL Windhawk_EnableTask(LPCTSTR pszTask, BOOL fEnable)
{
    TCHAR szProgram[MAX_PATH];
    TCHAR szArguments[128];
    UINT cch = GetSystemDirectory(szProgram, ARRAYSIZE(szProgram));
    if (cch == 0 || cch >= ARRAYSIZE(szProgram) || !PathAppend(szProgram, TEXT("schtasks.exe")))
    {
        return FALSE;
    }

    wnsprintf(szArguments, ARRAYSIZE(szArguments), TEXT("/query /tn \"%s\""), pszTask);
    if (!_Run(szProgram, szArguments, 10000))
    {
        return TRUE;
    }
    wnsprintf(szArguments, ARRAYSIZE(szArguments), TEXT("/change /tn \"%s\" %s"),
              pszTask, fEnable ? TEXT("/enable") : TEXT("/disable"));
    return _Run(szProgram, szArguments, 10000);
}

void Windhawk_ApplyOptions(BOOL fRestart)
{
    // n.b. these don't do anything themselves, they find the tray program and
    // tell it to
    _Run(s_szProgram, fRestart ? TEXT("-restart-bg") : TEXT("-app-settings-changed"), 0);
}

//****************************************************************************
//
//  Removing
//

// The id becomes a part of what gets deleted, so this is strict.  Windhawk
// doesn't allow anything else either.
static BOOL _IsValidId(LPCTSTR pszId)
{
    LPCTSTR psz = ModInfo_IsLocal(pszId) ? pszId + ARRAYSIZE(SZ_LOCALPREFIX) - 1 : pszId;
    return *psz && !psz[StrSpn(psz, TEXT("0123456789abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ-"))];
}

// Opens a key that we can delete the ones below of
static LONG _OpenParentKey(LPCTSTR pszKey, HKEY *phkey)
{
    return RegOpenKeyEx(HKEY_LOCAL_MACHINE, pszKey, 0, KEY_READ | KEY_WRITE | DELETE | KEY_WOW64_64KEY, phkey);
}

// For a file, or a folder with everything in it.  pszFolder is below AppDataPath.
//
// returns:
//      FALSE if it is still there
static BOOL _DeletePath(LPCTSTR pszFolder, LPCTSTR pszName, BOOL fRecycle)
{
    TCHAR szFolder[MAX_PATH];
    TCHAR szPath[MAX_PATH];
    return PathCombine(szFolder, s_szAppData, pszFolder) && PathCombine(szPath, szFolder, pszName) &&
           DeletePath(szPath, fRecycle);
}

// Deletes the compiled mod, all versions except for pszExcept.  That can be
// NULL.  A process that still has it loaded keeps the file, Windhawk leaves it
// there too in that case.
static void _DeleteBinaries(LPCTSTR pszId, LPCTSTR pszFolder, LPCTSTR pszExcept)
{
    TCHAR szFolder[MAX_PATH];
    TCHAR szPath[MAX_PATH];
    if (!PathCombine(szFolder, s_szAppData, pszFolder) || !PathCombine(szPath, szFolder, TEXT("*.dll")))
    {
        return;
    }

    WIN32_FIND_DATA fd;
    HANDLE hfind = FindFirstFile(szPath, &fd);
    if (hfind == INVALID_HANDLE_VALUE)
    {
        return;
    }

    int cchId = lstrlen(pszId);
    do
    {
        // n.b. there can't be an underscore in an id, so this is not the start
        // of another one
        LPCTSTR psz = fd.cFileName;
        if (StrCmpNI(psz, pszId, cchId) == 0 && psz[cchId] == TEXT('_'))
        {
            LPCTSTR pszNumber = StrRChr(psz, NULL, TEXT('_')) + 1;
            int cDigits = StrSpn(pszNumber, TEXT("0123456789"));
            if (cDigits > 0 && StrCmpI(pszNumber + cDigits, TEXT(".dll")) == 0 &&
                !(pszExcept && StrCmpI(psz, pszExcept) == 0) && PathCombine(szPath, szFolder, psz))
            {
                DeleteFile(szPath);
            }
        }
    }
    while (FindNextFile(hfind, &fd));
    FindClose(hfind);
}

LONG Windhawk_RemoveMod(LPCTSTR pszId)
{
    if (!_IsValidId(pszId))
    {
        return ERROR_INVALID_NAME;
    }

    // Find out whether we are allowed to do this before anything is gone
    HKEY hkeyMods;
    HKEY hkey;
    LONG lRet = _OpenParentKey(s_szModsKey, &hkeyMods);
    if (lRet != ERROR_SUCCESS)
    {
        return lRet;
    }
    lRet = RegOpenKeyEx(hkeyMods, pszId, 0, KEY_READ | KEY_WRITE | DELETE | KEY_WOW64_64KEY, &hkey);
    if (lRet != ERROR_SUCCESS)
    {
        RegCloseKey(hkeyMods);
        return (lRet == ERROR_FILE_NOT_FOUND) ? ERROR_SUCCESS : lRet;
    }
    RegCloseKey(hkey);

    // The source code goes first, because somebody may have it open.  Without
    // it the mod would still work.
    BOOL fLocal = ModInfo_IsLocal(pszId);
    TCHAR szFile[MAX_PATH];
    wnsprintf(szFile, ARRAYSIZE(szFile), TEXT("%s.wh.cpp"), pszId);
    if (!_DeletePath(TEXT("ModsSource"), szFile, fLocal))
    {
        lRet = ERROR_SHARING_VIOLATION;
    }
    else
    {
        // The engine unloads the mod now
        lRet = RegDeleteTree(hkeyMods, pszId);
    }
    RegCloseKey(hkeyMods);

    if (lRet == ERROR_SUCCESS)
    {
        // The mod is gone.  Whatever can't be deleted from here on doesn't hurt
        // anybody.
        if (fLocal)
        {
            _DeletePath(TEXT("EditorWorkspace\\Drafts"), szFile + ARRAYSIZE(SZ_LOCALPREFIX) - 1, TRUE);
        }

        for (int i = 0; i < ARRAYSIZE(c_rgpszFolders); i++)
        {
            _DeleteBinaries(pszId, c_rgpszFolders[i], NULL);
        }

        if (_OpenParentKey(s_szModsWritableKey, &hkeyMods) == ERROR_SUCCESS)
        {
            RegDeleteTree(hkeyMods, pszId);
            RegCloseKey(hkeyMods);
        }
        _DeletePath(TEXT("Engine\\ModsWritable\\mod-storage"), pszId, FALSE);
        _UpdateProfile(pszId, PROFILE_REMOVED, NULL);
    }
    return lRet;
}

//****************************************************************************
//
//  Installing
//

BOOL Windhawk_GetCompiler(LPTSTR pszCompiler, LPTSTR pszEngine)
{
    TCHAR szPath[MAX_PATH];
    StrCpyN(pszCompiler, s_szCompiler, MAX_PATH);
    StrCpyN(pszEngine, s_szEngine, MAX_PATH);
    return s_szCompiler[0] && s_szEngine[0] &&
           PathCombine(szPath, s_szCompiler, TEXT("bin\\clang++.exe")) && PathFileExists(szPath);
}

BOOL Windhawk_GetCommandLine(LPTSTR pszPath)
{
    StrCpyN(pszPath, s_szProgram, MAX_PATH);
    BOOL fRet = pszPath[0] && PathRemoveFileSpec(pszPath) &&
                PathAppend(pszPath, TEXT("windhawk-cli.exe")) && PathFileExists(pszPath);
    if (!fRet)
    {
        pszPath[0] = TEXT('\0');
    }
    return fRet;
}

LONG Windhawk_GetModsFolder(LPCTSTR pszFolder, LPTSTR pszPath, int cchPath)
{
    wnsprintf(pszPath, cchPath, TEXT("%s\\Engine\\Mods\\%s"), s_szAppData, pszFolder);
    LONG lRet = SHCreateDirectoryEx(NULL, pszPath, NULL);
    return (lRet == ERROR_ALREADY_EXISTS || lRet == ERROR_FILE_EXISTS) ? ERROR_SUCCESS : lRet;
}

BOOL Windhawk_GetSourcePath(LPCTSTR pszId, LPTSTR pszPath)
{
    wnsprintf(pszPath, MAX_PATH, TEXT("%s\\ModsSource\\%s.wh.cpp"), s_szAppData, pszId);
    return s_szModsKey[0] != TEXT('\0');
}

BOOL Windhawk_GetDraftsFolder(LPTSTR pszPath)
{
    return s_szModsKey[0] && PathCombine(pszPath, s_szAppData, TEXT("EditorWorkspace\\Drafts"));
}

// n.b. IsWow64Process2 is only there on Windows 10 and up, like Windows on ARM
static BOOL _IsArm64()
{
    typedef BOOL (WINAPI *PFNISWOW64PROCESS2)(HANDLE, USHORT *, USHORT *);
    PFNISWOW64PROCESS2 pfn = (PFNISWOW64PROCESS2)GetProcAddress(GetModuleHandle(TEXT("kernel32.dll")),
                                                                "IsWow64Process2");
    USHORT uProcess;
    USHORT uNative;
    return pfn && pfn(GetCurrentProcess(), &uProcess, &uNative) && uNative == IMAGE_FILE_MACHINE_ARM64;
}

int Windhawk_GetFolders(LPCTSTR pszArchitectures, LPCTSTR *ppszFolders)
{
    // WARNING!  Must be in the same order as c_rgpszFolders
    static const LPCTSTR c_rgpszNames[] = { TEXT("32"), TEXT("64"), TEXT("arm64") };
    C_ASSERT(ARRAYSIZE(c_rgpszNames) == MAX_BINARIES);

    BOOL rgfNeeded[MAX_BINARIES] = { FALSE };
    BOOL fArm64 = _IsArm64();
    LPCTSTR psz = (pszArchitectures && pszArchitectures[0]) ? pszArchitectures : TEXT("x86|x86-64");
    while (*psz)
    {
        TCHAR szName[16];
        int cch = StrCSpn(psz, TEXT("|"));
        StrCpyN(szName, psz, min(cch + 1, ARRAYSIZE(szName)));
        psz += cch;
        if (*psz)
        {
            psz++;
        }

        // amd64 is for the mods that don't want to be in ARM64 processes
        if (StrCmp(szName, TEXT("x86")) == 0)
        {
            rgfNeeded[0] = TRUE;
        }
        else if (StrCmp(szName, TEXT("x86-64")) == 0)
        {
            rgfNeeded[1] = TRUE;
            rgfNeeded[2] = fArm64;
        }
        else if (StrCmp(szName, TEXT("amd64")) == 0)
        {
            rgfNeeded[1] = TRUE;
        }
        else if (StrCmp(szName, TEXT("arm64")) == 0)
        {
            rgfNeeded[2] = fArm64;
        }
        else
        {
            return 0;
        }
    }

    int cFolders = 0;
    for (int i = 0; i < MAX_BINARIES; i++)
    {
        if (rgfNeeded[i])
        {
            ppszFolders[cFolders++] = c_rgpszNames[i];
        }
    }
    return cFolders;
}

BOOL Windhawk_GetVersion(int *prgiVersion)
{
    DWORD dwUnused;
    DWORD cb = GetFileVersionInfoSize(s_szProgram, &dwUnused);
    void *pv = cb ? LocalAlloc(LMEM_FIXED, cb) : NULL;
    VS_FIXEDFILEINFO *pffi = NULL;
    UINT cbffi;
    BOOL fRet = pv && GetFileVersionInfo(s_szProgram, 0, cb, pv) &&
                VerQueryValue(pv, TEXT("\\"), (void **)&pffi, &cbffi);
    if (fRet)
    {
        prgiVersion[0] = HIWORD(pffi->dwFileVersionMS);
        prgiVersion[1] = LOWORD(pffi->dwFileVersionMS);
        prgiVersion[2] = HIWORD(pffi->dwFileVersionLS);
    }
    LocalFree(pv);
    return fRet;
}

BOOL Windhawk_IsVersion2()
{
    int rgiVersion[CWINDHAWKVERSION];
    return Windhawk_GetVersion(rgiVersion) && rgiVersion[0] >= 2;
}

BOOL Windhawk_IsVersion(LPCTSTR pszVersion)
{
    // If we can't find out it is up to the user, same as in Windhawk
    BOOL fRet = TRUE;
    int rgiHave[CWINDHAWKVERSION];
    if (Windhawk_GetVersion(rgiHave))
    {
        for (int i = 0; i < ARRAYSIZE(rgiHave); i++)
        {
            int iNeeded = StrToInt(pszVersion);
            if (rgiHave[i] != iNeeded)
            {
                fRet = (rgiHave[i] > iNeeded);
                break;
            }
            pszVersion += StrCSpn(pszVersion, TEXT("."));
            if (*pszVersion)
            {
                pszVersion++;
            }
        }
    }
    return fRet;
}

// Whether there is a value for the same setting.  All elements of a list count
// as one, otherwise a new version would bring back the ones that the user has
// taken out.
static BOOL _HasSetting(const CStoredValues *pstore, LPCTSTR pszKey)
{
    int cch = StrCSpn(pszKey, TEXT("["));
    for (int i = 0; i < pstore->GetCount(); i++)
    {
        LPCTSTR psz = pstore->GetValue(i)->szKey;
        if (StrCSpn(psz, TEXT("[")) == cch && StrCmpN(psz, pszKey, cch) == 0 && psz[cch] == pszKey[cch])
        {
            return TRUE;
        }
    }
    return FALSE;
}

static BOOL _GetDefaults(const MODSOURCE *pms, CStoredValues *pstore)
{
    BOOL fOK = TRUE;
    LPWSTR pwzYaml = ModSource_GetSettings(pms);
    if (pwzYaml)
    {
        fOK = ModSettings_GetDefaults(pwzYaml, pstore);
        LocalFree(pwzYaml);
    }
    return fOK;
}

//-----------------------------------------------------------------------------
// DESCRIPTION:  Finds the settings that have to be written for a new version of
//               a mod.  Windhawk does it in the same way.
//
// PARAMETERS:   1. hkeyScope - has the settings that there are
//               2. pstoreNew - what the new version starts out with
//               3. pstoreOld - the same for the version before it
//               4. pstore - gets the settings
//-----------------------------------------------------------------------------
static void _GetNewSettings(HKEY hkeyScope, const CStoredValues *pstoreNew,
                            const CStoredValues *pstoreOld, CStoredValues *pstore)
{
    CStoredValues storeHave;
    _ReadSettings(hkeyScope, &storeHave);

    for (int i = 0; i < pstoreNew->GetCount(); i++)
    {
        const STOREDVALUE *pval = pstoreNew->GetValue(i);
        if (!_HasSetting(&storeHave, pval->szKey) && !_HasSetting(pstoreOld, pval->szKey))
        {
            pstore->Add(pval->szKey, pval->pszValue, pval->fNumber);
        }
    }

    // If there are any new ones, this is also the time for the ones that have
    // been missing before
    if (pstore->GetCount() > 0)
    {
        for (int i = 0; i < pstoreOld->GetCount(); i++)
        {
            const STOREDVALUE *pval = pstoreOld->GetValue(i);
            if (!storeHave.Find(pval->szKey))
            {
                pstore->Add(pval->szKey, pval->pszValue, pval->fNumber);
            }
        }
    }
}

static LONG _AddSettings(HKEY hkeyScope, const CStoredValues *pstore)
{
    HKEY hkey;
    LONG lRet = _OpenSettingsForWriting(hkeyScope, &hkey);
    if (lRet == ERROR_SUCCESS)
    {
        lRet = _WriteValues(hkey, pstore);
        RegCloseKey(hkey);
    }
    return (lRet == ERROR_SUCCESS) ? _TouchSettings(hkeyScope) : lRet;
}

static LONG _UpdateSettings(HKEY hkeyScope, const CStoredValues *pstoreNew, const CStoredValues *pstoreOld)
{
    CStoredValues store;
    _GetNewSettings(hkeyScope, pstoreNew, pstoreOld, &store);
    return (store.GetCount() > 0) ? _AddSettings(hkeyScope, &store) : ERROR_SUCCESS;
}

// The same for everybody who has settings of his own, see _OpenScope.  Also for the ones
// that are not in use right now.
static LONG _UpdateUserSettings(HKEY hkeyMod, const CStoredValues *pstoreNew, const CStoredValues *pstoreOld)
{
    LONG lRet = ERROR_SUCCESS;
    HKEY hkeyUsers = _OpenKey(hkeyMod, TEXT("Users"));
    for (DWORD i = 0; hkeyUsers && lRet == ERROR_SUCCESS; i++)
    {
        TCHAR szSid[256];
        DWORD cchSid = ARRAYSIZE(szSid);
        HKEY hkeyUser;
        if (RegEnumKeyEx(hkeyUsers, i, szSid, &cchSid, NULL, NULL, NULL, NULL) != ERROR_SUCCESS)
        {
            break;
        }
        lRet = RegOpenKeyEx(hkeyUsers, szSid, 0, KEY_READ | KEY_WRITE | KEY_WOW64_64KEY, &hkeyUser);
        if (lRet == ERROR_SUCCESS)
        {
            if (_IsUserKeyComplete(hkeyUser))
            {
                lRet = _UpdateSettings(hkeyUser, pstoreNew, pstoreOld);
            }
            RegCloseKey(hkeyUser);
        }
    }
    if (hkeyUsers)
    {
        RegCloseKey(hkeyUsers);
    }
    return lRet;
}

static void _DeleteNewBinaries(LPCTSTR pszFile, const MODBINARY *prgmb, int cmb)
{
    for (int i = 0; i < cmb; i++)
    {
        TCHAR szPath[MAX_PATH];
        wnsprintf(szPath, ARRAYSIZE(szPath), TEXT("%s\\Engine\\Mods\\%s\\%s"),
                  s_szAppData, prgmb[i].pszFolder, pszFile);
        DeleteFile(szPath);
    }
}

// All of them get the same name, which is the one that goes into the registry
static LONG _WriteBinaries(LPCTSTR pszFile, const MODBINARY *prgmb, int cmb)
{
    LONG lRet = ERROR_SUCCESS;
    for (int i = 0; i < cmb && lRet == ERROR_SUCCESS; i++)
    {
        TCHAR szPath[MAX_PATH];
        lRet = Windhawk_GetModsFolder(prgmb[i].pszFolder, szPath, ARRAYSIZE(szPath));
        if (lRet == ERROR_SUCCESS)
        {
            // n.b. this doesn't replace anything, see Windhawk_InstallMod
            lRet = PathAppend(szPath, pszFile) ? SaveFile(szPath, prgmb[i].pch, prgmb[i].cch) :
                                                 ERROR_FILENAME_EXCED_RANGE;
        }
    }
    if (lRet != ERROR_SUCCESS)
    {
        _DeleteNewBinaries(pszFile, prgmb, cmb);
    }
    return lRet;
}

static BOOL _IsFileNameTaken(LPCTSTR pszFile)
{
    for (int i = 0; i < ARRAYSIZE(c_rgpszFolders); i++)
    {
        TCHAR szPath[MAX_PATH];
        wnsprintf(szPath, ARRAYSIZE(szPath), TEXT("%s\\%s\\%s"), s_szAppData, c_rgpszFolders[i], pszFile);
        if (PathFileExists(szPath))
        {
            return TRUE;
        }
    }
    return FALSE;
}

static LONG _WriteMetadata(HKEY hkeyMod, const MODSOURCE *pms, LPCSTR pszName, LPCTSTR pszValue)
{
    LPTSTR psz = ModSource_GetMetadata(pms, pszName, TEXT("|"));
    LONG lRet = _WriteString(hkeyMod, pszValue, psz ? psz : TEXT(""));
    LocalFree(psz);
    return lRet;
}

// Everything that belongs in the registry.  The engine loads the mod as soon as
// it has a file name, so that comes last.
static LONG _WriteMod(HKEY hkeyMod, const MODSOURCE *pms, LPCTSTR pszFile, BOOL fNew,
                      const CStoredValues *pstoreNew, const CStoredValues *pstoreOld)
{
    LONG lRet;
    if (fNew)
    {
        // These can only be left over from the last time that it was installed
        RegDeleteTree(hkeyMod, TEXT("Settings"));
        RegDeleteTree(hkeyMod, TEXT("Users"));
        lRet = _WriteNumber(hkeyMod, TEXT("Disabled"), 0);
        if (lRet == ERROR_SUCCESS)
        {
            lRet = _AddSettings(hkeyMod, pstoreNew);
        }
    }
    else
    {
        lRet = _UpdateSettings(hkeyMod, pstoreNew, pstoreOld);
        if (lRet == ERROR_SUCCESS)
        {
            lRet = _UpdateUserSettings(hkeyMod, pstoreNew, pstoreOld);
        }
    }

    // The user didn't want to have some other version, that is over now
    LPTSTR pszNoUpdates = _ReadNames(hkeyMod, SZ_NOUPDATESVALUE, TEXT("|"));
    if (lRet == ERROR_SUCCESS && pszNoUpdates && pszNoUpdates[0] == CH_SKIPVERSION)
    {
        lRet = _WriteString(hkeyMod, SZ_NOUPDATESVALUE, TEXT(""));
    }
    LocalFree(pszNoUpdates);

    static const struct
    {
        LPCSTR  pszName;
        LPCTSTR pszValue;
    } c_rgMetadata[] =
    {
        { "include",        TEXT("Include") },
        { "exclude",        TEXT("Exclude") },
        { "architecture",   TEXT("Architecture") },
        { "version",        TEXT("Version") },
    };
    for (int i = 0; i < ARRAYSIZE(c_rgMetadata) && lRet == ERROR_SUCCESS; i++)
    {
        lRet = _WriteMetadata(hkeyMod, pms, c_rgMetadata[i].pszName, c_rgMetadata[i].pszValue);
    }
    if (lRet == ERROR_SUCCESS)
    {
        lRet = _WriteString(hkeyMod, TEXT("LibraryFileName"), pszFile);
    }
    return lRet;
}

//***   _RenameMod
// NOTES
//  Moves everything that the user can't get back.  The compiled mod keeps its old
//  name, the caller is about to replace it anyway.  It is not an error if there
//  is no such mod.
static LONG _RenameMod(LPCTSTR pszOldId, LPCTSTR pszNewId)
{
    TCHAR szOld[MAX_PATH];
    TCHAR szNew[MAX_PATH];
    HKEY hkeyMods;
    LONG lRet = _OpenParentKey(s_szModsKey, &hkeyMods);
    if (lRet == ERROR_SUCCESS)
    {
        HKEY hkey = _OpenKey(hkeyMods, pszNewId);
        if (hkey)
        {
            RegCloseKey(hkey);
            lRet = ERROR_ALREADY_EXISTS;
        }
        else
        {
            lRet = RegRenameKey(hkeyMods, pszOldId, pszNewId);
        }
        RegCloseKey(hkeyMods);
    }
    if (lRet == ERROR_SUCCESS)
    {
        Windhawk_GetSourcePath(pszOldId, szOld);
        Windhawk_GetSourcePath(pszNewId, szNew);
        MoveFileEx(szOld, szNew, MOVEFILE_REPLACE_EXISTING);

        if (_OpenParentKey(s_szModsWritableKey, &hkeyMods) == ERROR_SUCCESS)
        {
            RegRenameKey(hkeyMods, pszOldId, pszNewId);
            RegCloseKey(hkeyMods);
        }
        wnsprintf(szOld, ARRAYSIZE(szOld), TEXT("%s\\Engine\\ModsWritable\\mod-storage\\%s"), s_szAppData, pszOldId);
        wnsprintf(szNew, ARRAYSIZE(szNew), TEXT("%s\\Engine\\ModsWritable\\mod-storage\\%s"), s_szAppData, pszNewId);
        MoveFile(szOld, szNew);
    }
    return (lRet == ERROR_FILE_NOT_FOUND) ? ERROR_SUCCESS : lRet;
}

// Whether the file is there, with something else in it
static BOOL _IsOtherSource(LPCTSTR pszPath, const MODSOURCE *pms)
{
    char *pch;
    UINT cch;
    BOOL fRet = PathFileExists(pszPath);
    if (fRet && LoadFile(pszPath, &pch, &cch) == ERROR_SUCCESS)
    {
        fRet = (cch != pms->cch || memcmp(pch, pms->pch, cch) != 0);
        LocalFree(pch);
    }
    return fRet;
}

LONG Windhawk_InstallMod(const MODSOURCE *pms, LPCTSTR pszVersion, const MODBINARY *prgmb, int cmb,
                         LPCTSTR pszOldId, BOOL fRecycle)
{
    LPCTSTR pszId = pms->pszId;
    if (!_IsValidId(pszId) || !s_szModsKey[0] || (pszOldId && !_IsValidId(pszOldId)))
    {
        return ERROR_INVALID_NAME;
    }
    if (pszOldId)
    {
        LONG lRetRename = _RenameMod(pszOldId, pszId);
        if (lRetRename != ERROR_SUCCESS)
        {
            return lRetRename;
        }
    }

    // This also finds out whether we are allowed to do it.  The first key is
    // not there if there has never been a mod.
    HKEY hkeyMods;
    HKEY hkeyMod;
    DWORD dwDisposition;
    LONG lRet = RegCreateKeyEx(HKEY_LOCAL_MACHINE, s_szModsKey, 0, NULL, 0,
                               KEY_READ | KEY_WRITE | DELETE | KEY_WOW64_64KEY, NULL, &hkeyMods, NULL);
    if (lRet != ERROR_SUCCESS)
    {
        return lRet;
    }
    lRet = RegCreateKeyEx(hkeyMods, pszId, 0, NULL, 0, KEY_READ | KEY_WRITE | DELETE | KEY_WOW64_64KEY,
                          NULL, &hkeyMod, &dwDisposition);
    if (lRet != ERROR_SUCCESS)
    {
        RegCloseKey(hkeyMods);
        return lRet;
    }

    LPTSTR pszOldFile = _ReadNames(hkeyMod, TEXT("LibraryFileName"), TEXT("|"));
    BOOL fNew = (!pszOldFile || !pszOldFile[0]);
    LocalFree(pszOldFile);

    TCHAR szSource[MAX_PATH];
    wnsprintf(szSource, ARRAYSIZE(szSource), TEXT("%s\\ModsSource"), s_szAppData);
    SHCreateDirectoryEx(NULL, szSource, NULL);
    Windhawk_GetSourcePath(pszId, szSource);
    CStoredValues storeNew;
    CStoredValues storeOld;
    MODSOURCE msOld = { 0 };
    if (!_GetDefaults(pms, &storeNew))
    {
        lRet = ERROR_INVALID_DATA;
    }
    if (!fNew && LoadFile(szSource, &msOld.pch, &msOld.cch) == ERROR_SUCCESS)
    {
        _GetDefaults(&msOld, &storeOld);
        LocalFree(msOld.pch);
    }

    // The old version may still be loaded, so every one gets another name
    TCHAR szFile[MAX_PATH];
    DWORD dwNumber = GetTickCount();
    do
    {
        wnsprintf(szFile, ARRAYSIZE(szFile), TEXT("%s_%s_%d.dll"), pszId, pszVersion,
                  100000 + dwNumber++ % 900000);
    }
    while (_IsFileNameTaken(szFile));

    if (lRet == ERROR_SUCCESS)
    {
        lRet = _WriteBinaries(szFile, prgmb, cmb);
    }
    if (lRet == ERROR_SUCCESS)
    {
        lRet = (fRecycle && _IsOtherSource(szSource, pms) && !DeletePath(szSource, TRUE)) ?
               ERROR_SHARING_VIOLATION : SaveFile(szSource, pms->pch, pms->cch);
        if (lRet == ERROR_SUCCESS)
        {
            lRet = _WriteMod(hkeyMod, pms, szFile, fNew, &storeNew, &storeOld);
        }

        // If the version that we had was blocked, this one isn't.  Windhawk only offers
        // the ones that it has checked.
        TCHAR szProfile[MAX_PATH];
        if (lRet == ERROR_SUCCESS && _GetProfilePath(pszId, szProfile) &&
            Profile_IsLatest(szProfile, pszId, pszVersion))
        {
            RegDeleteValue(hkeyMod, SZ_BLOCKEDVALUE);
        }
        if (lRet != ERROR_SUCCESS)
        {
            _DeleteNewBinaries(szFile, prgmb, cmb);
        }
    }
    RegCloseKey(hkeyMod);

    if (lRet == ERROR_SUCCESS)
    {
        for (int i = 0; i < ARRAYSIZE(c_rgpszFolders); i++)
        {
            _DeleteBinaries(pszId, c_rgpszFolders[i], szFile);
            if (pszOldId)
            {
                _DeleteBinaries(pszOldId, c_rgpszFolders[i], NULL);
            }
        }
        _UpdateProfile(pszId, PROFILE_INSTALLED, pszVersion);
    }
    else if (dwDisposition == REG_CREATED_NEW_KEY)
    {
        RegDeleteTree(hkeyMods, pszId);
    }
    RegCloseKey(hkeyMods);
    return lRet;
}

//****************************************************************************
//
//  Mods
//

static void _FreeMod(INSTALLEDMOD *pim)
{
    ModInfo_FreeStrings(&pim->mod);
    ModSettings_Free((MODSETTING *)pim->mod.pSettings, pim->mod.cSettings);
    LocalFree(pim->src.pch);
    LocalFree(pim);
}

// Like _ReadNames, but an empty string is the same as none
static LPTSTR _ReadText(HKEY hkey, LPCTSTR pszValue)
{
    LPTSTR psz = _ReadNames(hkey, pszValue, TEXT("|"));
    if (psz && !psz[0])
    {
        LocalFree(psz);
        psz = NULL;
    }
    return psz;
}

static void _LoadMod(HKEY hkeyMod, LPCTSTR pszId)
{
    // Without this it is not installed, or somebody is just doing that
    LPTSTR pszFile = _ReadText(hkeyMod, TEXT("LibraryFileName"));
    BOOL fInstalled = (pszFile != NULL);
    LocalFree(pszFile);

    HKEY hkeyScope;
    BOOL fUser;
    if (!fInstalled || _OpenScope(hkeyMod, KEY_READ, &hkeyScope, &fUser) != ERROR_SUCCESS)
    {
        return;
    }
    INSTALLEDMOD *pim = (INSTALLEDMOD *)LocalAlloc(LPTR, sizeof(*pim));
    if (!pim)
    {
        RegCloseKey(hkeyScope);
        return;
    }

    // n.b. this goes first, so that we don't miss a change after it
    pim->ullStamp = _GetStamp(hkeyMod);

    MODINFO *pmod = &pim->mod;
    SETTINGVALUE *psv = NULL;
    pmod->pszId = StrDup(pszId);
    pmod->fUserSettings = fUser;

    // An older Windhawk doesn't know these.  They could still be there, from a newer one
    // that the user didn't like.
    pmod->pszBlocked   = _ReadText(hkeyMod, SZ_BLOCKEDVALUE);
    pmod->pszNoUpdates = _ReadText(hkeyMod, SZ_NOUPDATESVALUE);
    if ((pmod->pszBlocked || pmod->pszNoUpdates) && !Windhawk_IsVersion2())
    {
        LocalFree((LPTSTR)pmod->pszBlocked);
        LocalFree((LPTSTR)pmod->pszNoUpdates);
        pmod->pszBlocked = NULL;
        pmod->pszNoUpdates = NULL;
    }

    TCHAR szPath[MAX_PATH];
    Windhawk_GetSourcePath(pszId, szPath);
    if (LoadFile(szPath, &pim->src.pch, &pim->src.cch) == ERROR_SUCCESS)
    {
        const MODSOURCE *pms = &pim->src;
        pmod->psrc = pms;
        ModSource_GetInfo(pms, pmod);

        LPWSTR pwzYaml = ModSource_GetSettings(pms);
        if (pwzYaml)
        {
            CStoredValues store;
            CStoredValues storePacks;
            MODSETTING *pSettings;
            _ReadSettings(hkeyScope, &store);
            g_library.GetPackKeys(pszId, &storePacks);
            pmod->fBadSettings = !ModSettings_Create(pwzYaml, &store, &storePacks,
                                                     &pSettings, &pmod->cSettings, &psv);
            pmod->pSettings = pSettings;
            LocalFree(pwzYaml);
        }
    }
    else
    {
        // The mod works without its source code, but there is not much that we
        // know about it then
        pmod->pszVersion   = _ReadNames(hkeyMod, TEXT("Version"), TEXT("|"));
        pmod->pszProcesses = _ReadNames(hkeyMod, TEXT("Include"), TEXT(", "));
        pmod->pszAuthor    = StrDup(SZ_NOAUTHOR);
    }

    if (ModInfo_Finish(pmod) && DPA_AppendPtr(s_hdpaMods, pim) >= 0)
    {
        g_library.AddMod(pmod, !_ReadNumber(hkeyScope, TEXT("Disabled")) && !pmod->pszBlocked, psv,
                         _ReadAdvanced(hkeyScope));
    }
    else
    {
        LocalFree(psv);
        _FreeMod(pim);
    }
    RegCloseKey(hkeyScope);
}

// n.b. the one that was there before stays in s_hdpaMods, somebody may still have
// a pointer to it
void Windhawk_LoadMod(LPCTSTR pszId)
{
    HKEY hkeyMods = _OpenKey(HKEY_LOCAL_MACHINE, s_szModsKey);
    HKEY hkeyMod = hkeyMods ? _OpenKey(hkeyMods, pszId) : NULL;
    if (hkeyMod)
    {
        _LoadMod(hkeyMod, pszId);
        RegCloseKey(hkeyMod);
    }
    if (hkeyMods)
    {
        RegCloseKey(hkeyMods);
    }
}

// Relative paths in the file start at its own folder.  An empty string if there
// is nothing usable.
static void _ReadIniPath(LPCTSTR pszIni, LPCTSTR pszName, LPTSTR pszPath)
{
    TCHAR szValue[MAX_PATH];
    TCHAR szExpanded[MAX_PATH];
    TCHAR szFolder[MAX_PATH];
    GetPrivateProfileString(TEXT("Storage"), pszName, TEXT(""), szValue, ARRAYSIZE(szValue), pszIni);
    DWORD cch = ExpandEnvironmentStrings(szValue, szExpanded, ARRAYSIZE(szExpanded));
    StrCpyN(szFolder, pszIni, ARRAYSIZE(szFolder));
    PathRemoveFileSpec(szFolder);
    if (cch <= 1 || cch > ARRAYSIZE(szExpanded) || !PathCombine(pszPath, szFolder, szExpanded))
    {
        pszPath[0] = TEXT('\0');
    }
}

void Windhawk_LoadMods()
{
    // n.b. the registry key starts with the short name of its root
    static const TCHAR c_szRoot[] = TEXT("HKLM\\");
    TCHAR szIni[MAX_PATH];
    TCHAR szKey[MAX_PATH];
    TCHAR szAppData[MAX_PATH];
    TCHAR szWritableKey[MAX_PATH];

    s_hdpaMods = DPA_Create(CMODSGROW);
    if (!s_hdpaMods || !_GetIniPath(szIni, ARRAYSIZE(szIni)))
    {
        return;
    }
    GetPrivateProfileString(TEXT("Storage"), TEXT("RegistryKey"), TEXT(""), szKey, ARRAYSIZE(szKey), szIni);
    GetPrivateProfileString(TEXT("Storage"), TEXT("AppDataPath"), TEXT(""), szAppData, ARRAYSIZE(szAppData), szIni);
    DWORD cch = ExpandEnvironmentStrings(szAppData, s_szAppData, ARRAYSIZE(s_szAppData));
    if (StrCmpNI(szKey, c_szRoot, ARRAYSIZE(c_szRoot) - 1) != 0 ||
        !StrCpyN(s_szRootKey, szKey + ARRAYSIZE(c_szRoot) - 1, ARRAYSIZE(s_szRootKey)) ||
        !PathCombine(szWritableKey, szKey, TEXT("Engine\\ModsWritable")) ||
        !PathAppend(szKey, TEXT("Engine\\Mods")) ||
        cch == 0 || cch > ARRAYSIZE(s_szAppData) || PathIsRelative(s_szAppData))
    {
        return;
    }

    _FindUserKey();
    _ReadIniPath(szIni, TEXT("CompilerPath"), s_szCompiler);
    _ReadIniPath(szIni, TEXT("EnginePath"), s_szEngine);
    PathRemoveFileSpec(szIni);
    PathCombine(s_szProgram, szIni, TEXT("windhawk.exe"));
    StrCpyN(s_szModsKey, szKey + ARRAYSIZE(c_szRoot) - 1, ARRAYSIZE(s_szModsKey));
    StrCpyN(s_szModsWritableKey, szWritableKey + ARRAYSIZE(c_szRoot) - 1, ARRAYSIZE(s_szModsWritableKey));
    Windhawk_LoadNewMods();
}

void Windhawk_LoadNewMods()
{
    HKEY hkeyMods = s_szModsKey[0] ? _OpenKey(HKEY_LOCAL_MACHINE, s_szModsKey) : NULL;
    if (hkeyMods)
    {
        TCHAR szId[256];            // no key can have a longer name
        for (DWORD i = 0; ; i++)
        {
            DWORD cchId = ARRAYSIZE(szId);
            if (RegEnumKeyEx(hkeyMods, i, szId, &cchId, NULL, NULL, NULL, NULL) != ERROR_SUCCESS)
            {
                break;
            }

            MODINFO mod = { 0 };
            mod.pszId = szId;
            HKEY hkeyMod = (g_library.FindMod(&mod) < 0) ? _OpenKey(hkeyMods, szId) : NULL;
            if (hkeyMod)
            {
                _LoadMod(hkeyMod, szId);
                RegCloseKey(hkeyMod);
            }
        }
        RegCloseKey(hkeyMods);
    }
}

//****************************************************************************
//
//  Changes by other programs
//

static HKEY s_hkeyWatch = NULL;
static HANDLE s_hevWatch = NULL;
static HANDLE s_hWait = NULL;
static HWND s_hwndWatch = NULL;
static UINT s_uWatchMsg = 0;

BOOL Windhawk_HasChanged(const MODINFO *pmod)
{
    BOOL fChanged = TRUE;
    HKEY hkeyMods = _OpenKey(HKEY_LOCAL_MACHINE, s_szModsKey);
    if (hkeyMods)
    {
        HKEY hkeyMod = _OpenKey(hkeyMods, pmod->pszId);
        if (hkeyMod)
        {
            fChanged = (_GetStamp(hkeyMod) != _GetInstalledMod(pmod)->ullStamp);
            RegCloseKey(hkeyMod);
        }
        RegCloseKey(hkeyMods);
    }
    return fChanged;
}

// n.b. this is on another thread
static void CALLBACK _WatchProc(PVOID, BOOLEAN)
{
    PostMessage(s_hwndWatch, s_uWatchMsg, 0, 0);
}

static void _StopWatching()
{
    // n.b. waits until _WatchProc is done
    if (s_hWait)
    {
        UnregisterWaitEx(s_hWait, INVALID_HANDLE_VALUE);
        s_hWait = NULL;
    }
    if (s_hkeyWatch)
    {
        RegCloseKey(s_hkeyWatch);
        s_hkeyWatch = NULL;
    }
    if (s_hevWatch)
    {
        CloseHandle(s_hevWatch);
        s_hevWatch = NULL;
    }
}

BOOL Windhawk_Watch(HWND hwnd, UINT uMsg)
{
    s_hwndWatch = hwnd;
    s_uWatchMsg = uMsg;
    if (!s_hWait)
    {
        s_hkeyWatch = s_szModsKey[0] ? _OpenKey(HKEY_LOCAL_MACHINE, s_szModsKey) : NULL;
        s_hevWatch = s_hkeyWatch ? CreateEvent(NULL, FALSE, FALSE, NULL) : NULL;
        if (!s_hevWatch ||
            !RegisterWaitForSingleObject(&s_hWait, s_hevWatch, _WatchProc, NULL, INFINITE, WT_EXECUTEDEFAULT))
        {
            _StopWatching();
            return FALSE;
        }
    }

    if (RegNotifyChangeKeyValue(s_hkeyWatch, TRUE, REG_NOTIFY_CHANGE_NAME | REG_NOTIFY_CHANGE_LAST_SET,
                                s_hevWatch, TRUE) != ERROR_SUCCESS)
    {
        // Somebody has deleted the key
        _StopWatching();
        return FALSE;
    }
    return TRUE;
}

void Windhawk_Terminate()
{
    _StopWatching();
    if (s_hdpaMods)
    {
        for (int i = DPA_GetPtrCount(s_hdpaMods) - 1; i >= 0; i--)
        {
            _FreeMod((INSTALLEDMOD *)DPA_DeletePtr(s_hdpaMods, i));
        }
        DPA_Destroy(s_hdpaMods);
        s_hdpaMods = NULL;
    }
}
