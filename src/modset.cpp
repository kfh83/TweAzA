#include "precomp.h"
#include "modset.h"
#include "yaml.h"

#define CSETTINGSGROW       16

// Every setting gets a window or two, and there are only 10000 for a process
#define MAX_SETTINGS        2000

//
// This is what the text looks like:
//
//      - size: 10                      a setting, with its default value
//        $name: Size
//        $description: How large it is
//      - color: red                    one with a list of choices
//        $options:
//        - red: Red
//        - blue: Blue
//      - names: [one, two]             a list of values
//      - border:                       a group of settings
//        - width: 1
//        - visible: true
//      - rules:                        a list of groups
//        - - from: ""
//          - to: ""
//
// Names can end in the language they are for, like $name:de.  We only have
// English, and that is the one without a language.
//
class CSettingsBuilder
{
public:
    CSettingsBuilder(const CStoredValues *pstore, const CStoredValues *pstoreMore);
    ~CSettingsBuilder();

    BOOL AddGroup(const YAMLNODE *pnGroup, LPCTSTR pszPrefix, LPCTSTR pszDescription, int iLevel);
    void Detach(MODSETTING **ppSettings, int *pcSettings, SETTINGVALUE **ppsv);

    static BOOL GetDefaults(const YAMLNODE *pnGroup, LPCTSTR pszPrefix, CStoredValues *pstore);

private:
    static const YAMLNODE *_GetSetting(const YAMLNODE *pn);
    static LPCTSTR _GetString(const YAMLNODE *pn, LPCTSTR pszKey);
    static BOOL _IsBool(const YAMLNODE *pn);
    static BOOL _GetNumber(const YAMLNODE *pn, int *pi);
    static BOOL _IsNumber(const YAMLNODE *pn) { int i; return _GetNumber(pn, &i); }
    static BOOL _GetDefault(const YAMLNODE *pn, LPCTSTR pszKey, CStoredValues *pstore);
    static const YAMLNODE *_GetOnlyText(const YAMLNODE *pnGroup);

    MODSETTING *_Add(int iType, LPCTSTR pszName, LPCTSTR pszDescription, LPCTSTR pszKey, int iLevel);
    BOOL _AddScalar(const YAMLNODE *pn, const YAMLNODE *pnOptions, LPCTSTR pszName,
                    LPCTSTR pszDescription, LPCTSTR pszKey, int iLevel);
    BOOL _SetChoices(MODSETTING *pss, const YAMLNODE *pnOptions);
    BOOL _AddList(const YAMLNODE *pnList, LPCTSTR pszName, LPCTSTR pszDescription,
                  LPCTSTR pszKey, int iLevel);

    const CStoredValues *_pstore;
    const CStoredValues *_pstoreMore;
    MODSETTING      *_pSettings;
    SETTINGVALUE    *_psv;
    int             _cSettings;
    int             _cAllocated;
};

CSettingsBuilder::CSettingsBuilder(const CStoredValues *pstore, const CStoredValues *pstoreMore) :
    _pstore(pstore), _pstoreMore(pstoreMore), _pSettings(NULL), _psv(NULL), _cSettings(0), _cAllocated(0)
{
}

CSettingsBuilder::~CSettingsBuilder()
{
    ModSettings_Free(_pSettings, _cSettings);
    LocalFree(_psv);
}

void CSettingsBuilder::Detach(MODSETTING **ppSettings, int *pcSettings, SETTINGVALUE **ppsv)
{
    *ppSettings = _pSettings;
    *pcSettings = _cSettings;
    *ppsv = _psv;

    _pSettings = NULL;
    _psv = NULL;
    _cSettings = _cAllocated = 0;
}

//****************************************************************************
//
//  Text
//

// returns:
//      the setting itself, its key is the first one without a $
const YAMLNODE *CSettingsBuilder::_GetSetting(const YAMLNODE *pn)
{
    pn = (pn->iType == YN_MAPPING) ? pn->pnFirst : NULL;
    while (pn && pn->pszKey[0] == TEXT('$'))
    {
        pn = pn->pnNext;
    }
    return pn;
}

LPCTSTR CSettingsBuilder::_GetString(const YAMLNODE *pn, LPCTSTR pszKey)
{
    pn = Yaml_Find(pn, pszKey);
    return (pn && pn->iType == YN_SCALAR && pn->pszValue[0]) ? pn->pszValue : NULL;
}

BOOL CSettingsBuilder::_IsBool(const YAMLNODE *pn)
{
    return pn->fPlain && (StrCmpI(pn->pszValue, TEXT("true")) == 0 ||
                          StrCmpI(pn->pszValue, TEXT("false")) == 0);
}

// Windhawk only has 32 bits for a number, and cuts off everything that is not
// a part of that
BOOL CSettingsBuilder::_GetNumber(const YAMLNODE *pn, int *pi)
{
    static const TCHAR c_szDigits[] = TEXT("0123456789");
    LPCTSTR psz = pn->pszValue;
    LONGLONG ll = 0;
    if (!pn->fPlain)
    {
        return FALSE;
    }

    if (StrCmpNI(psz, TEXT("0x"), 2) == 0)
    {
        if (!psz[2] || psz[2 + StrSpn(psz + 2, TEXT("0123456789ABCDEFabcdef"))])
        {
            return FALSE;
        }
        StrToInt64Ex(psz, STIF_SUPPORT_HEX, &ll);
    }
    else
    {
        LPCTSTR pszDigits = (*psz == TEXT('-') || *psz == TEXT('+')) ? psz + 1 : psz;
        int cWhole = StrSpn(pszDigits, c_szDigits);
        int cPart = 0;
        LPCTSTR pszEnd = pszDigits + cWhole;
        if (*pszEnd == TEXT('.'))
        {
            cPart = StrSpn(pszEnd + 1, c_szDigits);
            pszEnd += cPart + 1;
        }
        if (*pszEnd || cWhole + cPart == 0)
        {
            return FALSE;
        }

        // n.b. this stops at the decimal point
        StrToInt64Ex(pszDigits, STIF_DEFAULT, &ll);
        if (*psz == TEXT('-'))
        {
            ll = -ll;
        }
    }
    *pi = (int)(DWORD)ll;
    return TRUE;
}

// For a list of groups that could just as well be a list of values, because
// there is only one text in the group
const YAMLNODE *CSettingsBuilder::_GetOnlyText(const YAMLNODE *pnGroup)
{
    const YAMLNODE *pnItem = pnGroup->pnFirst;
    const YAMLNODE *pn = (pnItem && !pnItem->pnNext) ? _GetSetting(pnItem) : NULL;
    return (pn && pn->iType == YN_SCALAR && !_IsBool(pn) &&
            !Yaml_Find(pnItem, TEXT("$options"))) ? pn : NULL;
}

//****************************************************************************
//
//  Settings
//

static BOOL _Duplicate(LPCTSTR psz, LPCTSTR *ppsz)
{
    *ppsz = psz ? StrDup(psz) : NULL;
    return *ppsz || !psz;
}

// returns:
//      the new setting, or NULL if there is no room for it.  Its value is the
//      last one in _psv.
MODSETTING *CSettingsBuilder::_Add(int iType, LPCTSTR pszName, LPCTSTR pszDescription,
                                   LPCTSTR pszKey, int iLevel)
{
    if (_cSettings == _cAllocated)
    {
        int cNew = _cAllocated + CSETTINGSGROW;
        if (cNew > MAX_SETTINGS)
        {
            return NULL;
        }

        // n.b. LocalReAlloc can't start with NULL
        MODSETTING *pSettings = (MODSETTING *)(_pSettings ?
            LocalReAlloc(_pSettings, cNew * sizeof(*_pSettings), LMEM_MOVEABLE | LMEM_ZEROINIT) :
            LocalAlloc(LPTR, cNew * sizeof(*_pSettings)));
        if (!pSettings)
        {
            return NULL;
        }
        _pSettings = pSettings;

        SETTINGVALUE *psv = (SETTINGVALUE *)(_psv ?
            LocalReAlloc(_psv, cNew * sizeof(*_psv), LMEM_MOVEABLE | LMEM_ZEROINIT) :
            LocalAlloc(LPTR, cNew * sizeof(*_psv)));
        if (!psv)
        {
            return NULL;
        }
        _psv = psv;
        _cAllocated = cNew;
    }

    // It counts from here on, so that the destructor frees the strings
    MODSETTING *pss = &_pSettings[_cSettings++];
    pss->iType  = iType;
    pss->iLevel = iLevel;
    return (_Duplicate(pszName, &pss->pszName) && _Duplicate(pszDescription, &pss->pszDescription) &&
            _Duplicate(pszKey, &pss->pszKey)) ? pss : NULL;
}

// A value that the mod doesn't know becomes one more choice, so that it is
// still there afterwards
BOOL CSettingsBuilder::_SetChoices(MODSETTING *pss, const YAMLNODE *pnOptions)
{
    LPCTSTR pszValue = _pstore->Find(pss->pszKey);
    if (!pszValue)
    {
        pszValue = pss->fNumber ? TEXT("0") : TEXT("");
    }

    int cchValue = lstrlen(pszValue) + 1;
    int cchKeys = cchValue;
    int cchChoices = cchValue;
    for (const YAMLNODE *pn = pnOptions->pnFirst; pn; pn = pn->pnNext)
    {
        const YAMLNODE *pnOption = (pn->iType == YN_MAPPING) ? pn->pnFirst : NULL;
        if (pnOption && pnOption->iType == YN_SCALAR)
        {
            cchKeys += lstrlen(pnOption->pszKey) + 1;
            cchChoices += lstrlen(pnOption->pszValue) + 1;
        }
    }

    LPTSTR pszKeys = (LPTSTR)LocalAlloc(LMEM_FIXED, cchKeys * sizeof(TCHAR));
    LPTSTR pszChoices = (LPTSTR)LocalAlloc(LMEM_FIXED, cchChoices * sizeof(TCHAR));
    pss->pszChoiceKeys = pszKeys;
    pss->pszChoices    = pszChoices;
    if (!pszKeys || !pszChoices)
    {
        return FALSE;
    }

    int iValue = -1;
    for (const YAMLNODE *pn = pnOptions->pnFirst; pn; pn = pn->pnNext)
    {
        const YAMLNODE *pnOption = (pn->iType == YN_MAPPING) ? pn->pnFirst : NULL;
        if (pnOption && pnOption->iType == YN_SCALAR)
        {
            if (iValue < 0 && StrCmp(pnOption->pszKey, pszValue) == 0)
            {
                iValue = pss->cChoices;
            }
            lstrcpy(pszKeys, pnOption->pszKey);
            lstrcpy(pszChoices, pnOption->pszValue);
            pszKeys += lstrlen(pszKeys) + 1;
            pszChoices += lstrlen(pszChoices) + 1;
            pss->cChoices++;
        }
    }

    if (iValue < 0)
    {
        iValue = pss->cChoices++;
        lstrcpy(pszKeys, pszValue);
        lstrcpy(pszChoices, pszValue);
    }
    _psv[_cSettings - 1].iValue = iValue;
    return TRUE;
}

BOOL CSettingsBuilder::_AddScalar(const YAMLNODE *pn, const YAMLNODE *pnOptions, LPCTSTR pszName,
                                  LPCTSTR pszDescription, LPCTSTR pszKey, int iLevel)
{
    int iType = pnOptions ? ST_ENUM : _IsBool(pn) ? ST_BOOL : ST_TEXT;
    MODSETTING *pss = _Add(iType, pszName, pszDescription, pszKey, iLevel);
    if (!pss)
    {
        return FALSE;
    }

    pss->fNumber = _IsNumber(pn);
    if (pnOptions)
    {
        return _SetChoices(pss, pnOptions);
    }

    SETTINGVALUE *psv = &_psv[_cSettings - 1];
    if (pss->fNumber)
    {
        StrCpyN(psv->szText, TEXT("0"), ARRAYSIZE(psv->szText));
    }
    pss->fReadOnly = !SettingValue_Read(pss, _pstore, psv);
    return TRUE;
}

BOOL CSettingsBuilder::_AddList(const YAMLNODE *pnList, LPCTSTR pszName, LPCTSTR pszDescription,
                                LPCTSTR pszKey, int iLevel)
{
    const YAMLNODE *pnFirst = pnList->pnFirst;
    TCHAR szKey[CCH_SETTINGKEY];

    if (pnFirst && pnFirst->iType == YN_MAPPING)
    {
        wnsprintf(szKey, ARRAYSIZE(szKey), TEXT("%s."), pszKey);
        return _Add(ST_GROUP, pszName, pszDescription, NULL, iLevel) &&
               AddGroup(pnList, szKey, pszDescription, iLevel + 1);
    }

    const YAMLNODE *pnText = pnFirst;
    if (pnFirst && pnFirst->iType == YN_SEQUENCE)
    {
        pnText = _GetOnlyText(pnFirst);
        if (!pnText)
        {
            // The first group in the text is the pattern for all of them
            int cElements = max(_pstore->GetElementCount(pszKey), 1);
            int cMore = _pstoreMore->GetElementCount(pszKey);
            cElements = max(cElements, cMore);
            for (int i = 0; i < cElements; i++)
            {
                TCHAR szName[256];
                wnsprintf(szName, ARRAYSIZE(szName), TEXT("%s %d"), pszName, i + 1);
                wnsprintf(szKey, ARRAYSIZE(szKey), TEXT("%s[%d]."), pszKey, i);
                MODSETTING *pssGroup = _Add(ST_GROUP, szName, pszDescription, NULL, iLevel);
                TCHAR szElement[CCH_SETTINGKEY];
                wnsprintf(szElement, ARRAYSIZE(szElement), TEXT("%s[%d]"), pszKey, i);
                if (!pssGroup || !_Duplicate(szElement, &pssGroup->pszElement))
                {
                    return FALSE;
                }

                // n.b. the next one can move all of them to another place
                pssGroup->cElements = cElements;
                if (!AddGroup(pnFirst, szKey, pszDescription, iLevel + 1))
                {
                    return FALSE;
                }
            }
            return TRUE;
        }
        wnsprintf(szKey, ARRAYSIZE(szKey), TEXT("%s[].%s"), pszKey, pnText->pszKey);
    }
    else
    {
        wnsprintf(szKey, ARRAYSIZE(szKey), TEXT("%s[]"), pszKey);
    }

    MODSETTING *pss = _Add(ST_LINES, pszName, pszDescription, szKey, iLevel);
    if (!pss)
    {
        return FALSE;
    }
    pss->fNumber = pnText && _IsNumber(pnText);
    pss->fReadOnly = !SettingValue_Read(pss, _pstore, &_psv[_cSettings - 1]);
    return TRUE;
}

//-----------------------------------------------------------------------------
// DESCRIPTION:  Adds all of the settings in a group, and in the groups that are
//               in there.
//
// PARAMETERS:   1. pnGroup - list of settings
//               2. pszPrefix - what goes in front of their keys
//               3. pszDescription - for the ones that don't have their own.  May
//                  be NULL.
//               4. iLevel - number of groups around it
//
// RETURN:       FALSE if they don't make sense, or if we are out of memory.
//-----------------------------------------------------------------------------
BOOL CSettingsBuilder::AddGroup(const YAMLNODE *pnGroup, LPCTSTR pszPrefix,
                                LPCTSTR pszDescription, int iLevel)
{
    if (pnGroup->iType != YN_SEQUENCE)
    {
        return FALSE;
    }

    for (const YAMLNODE *pnItem = pnGroup->pnFirst; pnItem; pnItem = pnItem->pnNext)
    {
        const YAMLNODE *pn = _GetSetting(pnItem);
        if (!pn || pn->iType == YN_MAPPING)
        {
            return FALSE;
        }

        LPCTSTR pszName = _GetString(pnItem, TEXT("$name"));
        LPCTSTR pszOwn = _GetString(pnItem, TEXT("$description"));
        TCHAR szKey[CCH_SETTINGKEY];
        wnsprintf(szKey, ARRAYSIZE(szKey), TEXT("%s%s"), pszPrefix, pn->pszKey);
        if (!pszName)
        {
            pszName = pn->pszKey;
        }
        if (!pszOwn)
        {
            pszOwn = pszDescription;
        }

        BOOL fOK;
        if (pn->iType == YN_SEQUENCE)
        {
            // n.b. some lists have $options too.  We don't offer those, the user
            // has to type what the description says.
            fOK = _AddList(pn, pszName, pszOwn, szKey, iLevel);
        }
        else
        {
            const YAMLNODE *pnOptions = Yaml_Find(pnItem, TEXT("$options"));
            if (pnOptions && pnOptions->iType != YN_SEQUENCE)
            {
                pnOptions = NULL;
            }
            fOK = _AddScalar(pn, pnOptions, pszName, pszOwn, szKey, iLevel);
        }

        if (!fOK)
        {
            return FALSE;
        }
    }
    return TRUE;
}

//****************************************************************************
//
//  Defaults
//

BOOL CSettingsBuilder::_GetDefault(const YAMLNODE *pn, LPCTSTR pszKey, CStoredValues *pstore)
{
    if (_IsBool(pn))
    {
        return pstore->Add(pszKey, (StrCmpI(pn->pszValue, TEXT("true")) == 0) ? TEXT("1") : TEXT("0"), TRUE);
    }

    int iNumber;
    if (_GetNumber(pn, &iNumber))
    {
        TCHAR szNumber[16];
        wnsprintf(szNumber, ARRAYSIZE(szNumber), TEXT("%d"), iNumber);
        return pstore->Add(pszKey, szNumber, TRUE);
    }
    return pstore->Add(pszKey, pn->pszValue, FALSE);
}

BOOL CSettingsBuilder::GetDefaults(const YAMLNODE *pnGroup, LPCTSTR pszPrefix, CStoredValues *pstore)
{
    if (pnGroup->iType != YN_SEQUENCE)
    {
        return FALSE;
    }

    for (const YAMLNODE *pnItem = pnGroup->pnFirst; pnItem; pnItem = pnItem->pnNext)
    {
        const YAMLNODE *pn = _GetSetting(pnItem);
        if (!pn || pn->iType == YN_MAPPING)
        {
            return FALSE;
        }

        TCHAR szName[CCH_SETTINGKEY];
        TCHAR szKey[CCH_SETTINGKEY];
        BOOL fOK = TRUE;
        wnsprintf(szName, ARRAYSIZE(szName), TEXT("%s%s"), pszPrefix, pn->pszKey);
        if (pn->iType == YN_SCALAR)
        {
            fOK = _GetDefault(pn, szName, pstore);
        }
        else if (pn->pnFirst && pn->pnFirst->iType == YN_MAPPING)
        {
            wnsprintf(szKey, ARRAYSIZE(szKey), TEXT("%s."), szName);
            fOK = GetDefaults(pn, szKey, pstore);
        }
        else
        {
            // Values or groups with a number
            int i = 0;
            for (const YAMLNODE *pnElement = pn->pnFirst; pnElement && fOK; pnElement = pnElement->pnNext)
            {
                BOOL fScalar = (pnElement->iType == YN_SCALAR);
                wnsprintf(szKey, ARRAYSIZE(szKey), fScalar ? TEXT("%s[%d]") : TEXT("%s[%d]."), szName, i++);
                fOK = fScalar ? _GetDefault(pnElement, szKey, pstore) : GetDefaults(pnElement, szKey, pstore);
            }
        }
        if (!fOK)
        {
            return FALSE;
        }
    }
    return TRUE;
}

BOOL ModSettings_GetDefaults(LPCTSTR pszYaml, CStoredValues *pstore)
{
    YAMLNODE *pn = Yaml_Parse(pszYaml);
    BOOL fOK = pn && CSettingsBuilder::GetDefaults(pn, TEXT(""), pstore);
    Yaml_Free(pn);
    return fOK;
}

//****************************************************************************

BOOL ModSettings_Create(LPCTSTR pszYaml, const CStoredValues *pstore, const CStoredValues *pstoreMore,
                        MODSETTING **ppSettings, int *pcSettings, SETTINGVALUE **ppsv)
{
    *ppSettings = NULL;
    *pcSettings = 0;
    *ppsv = NULL;

    BOOL fOK = FALSE;
    YAMLNODE *pn = Yaml_Parse(pszYaml);
    if (pn)
    {
        CSettingsBuilder builder(pstore, pstoreMore);
        fOK = builder.AddGroup(pn, TEXT(""), NULL, 0);
        if (fOK)
        {
            builder.Detach(ppSettings, pcSettings, ppsv);
        }
        Yaml_Free(pn);
    }
    return fOK;
}

void ModSettings_Free(MODSETTING *pSettings, int cSettings)
{
    for (int i = 0; i < cSettings && pSettings; i++)
    {
        LocalFree((LPTSTR)pSettings[i].pszName);
        LocalFree((LPTSTR)pSettings[i].pszDescription);
        LocalFree((LPTSTR)pSettings[i].pszKey);
        LocalFree((LPTSTR)pSettings[i].pszElement);
        LocalFree((LPTSTR)pSettings[i].pszChoices);
        LocalFree((LPTSTR)pSettings[i].pszChoiceKeys);
    }
    LocalFree(pSettings);
}
