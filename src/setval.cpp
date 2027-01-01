#include "precomp.h"
#include "setval.h"
#include "json.h"
#include "resource.h"
#include "util.h"

#define CVALUESGROW         32

//****************************************************************************
//
//  CStoredValues
//

void CStoredValues::Clear()
{
    if (_hdpaValues)
    {
        for (int i = GetCount() - 1; i >= 0; i--)
        {
            LocalFree(DPA_DeletePtr(_hdpaValues, i));
        }
        DPA_Destroy(_hdpaValues);
        _hdpaValues = NULL;
    }
}

void CStoredValues::TakeFrom(CStoredValues *pstore)
{
    Clear();
    _hdpaValues = pstore->_hdpaValues;
    pstore->_hdpaValues = NULL;
}

BOOL CStoredValues::Add(LPCTSTR pszKey, LPCTSTR pszValue, BOOL fNumber)
{
    if (!_hdpaValues)
    {
        _hdpaValues = DPA_Create(CVALUESGROW);
    }

    int cchKey = lstrlen(pszKey) + 1;
    int cchValue = lstrlen(pszValue) + 1;
    STOREDVALUE *pval = (STOREDVALUE *)LocalAlloc(LMEM_FIXED,
                            sizeof(*pval) + (cchKey + cchValue) * sizeof(TCHAR));
    if (pval)
    {
        LPTSTR pszTo = pval->szKey + cchKey;
        CopyMemory(pval->szKey, pszKey, cchKey * sizeof(TCHAR));
        CopyMemory(pszTo, pszValue, cchValue * sizeof(TCHAR));
        pval->pszValue = pszTo;
        pval->fNumber  = fNumber;

        if (_hdpaValues && DPA_AppendPtr(_hdpaValues, pval) >= 0)
        {
            return TRUE;
        }
        LocalFree(pval);
    }
    return FALSE;
}

BOOL CStoredValues::CopyFrom(const CStoredValues *pstore)
{
    Clear();
    BOOL fOK = TRUE;
    for (int i = 0; i < pstore->GetCount() && fOK; i++)
    {
        const STOREDVALUE *pval = pstore->GetValue(i);
        fOK = Add(pval->szKey, pval->pszValue, pval->fNumber);
    }
    return fOK;
}

BOOL CStoredValues::Set(LPCTSTR pszKey, LPCTSTR pszValue, BOOL fNumber)
{
    for (int i = GetCount() - 1; i >= 0; i--)
    {
        if (StrCmpI(GetValue(i)->szKey, pszKey) == 0)
        {
            _Delete(i);
        }
    }
    return Add(pszKey, pszValue, fNumber);
}

BOOL CStoredValues::IsEqual(const CStoredValues *pstore) const
{
    BOOL fEqual = (GetCount() == pstore->GetCount());
    for (int i = GetCount() - 1; i >= 0 && fEqual; i--)
    {
        LPCTSTR pszOther = pstore->Find(GetValue(i)->szKey);
        fEqual = pszOther && StrCmp(pszOther, GetValue(i)->pszValue) == 0;
    }
    return fEqual;
}

void CStoredValues::RemoveList(LPCTSTR pszKey)
{
    int cch = lstrlen(pszKey);
    for (int i = GetCount() - 1; i >= 0; i--)
    {
        LPCTSTR psz = GetValue(i)->szKey;
        if (StrCmpNI(psz, pszKey, cch) == 0 && psz[cch] == TEXT('['))
        {
            _Delete(i);
        }
    }
}

// "list[2]" ends in the number, which is the last one if the list is in another one
static LPCTSTR _GetElementNumber(LPCTSTR pszElement)
{
    LPCTSTR psz = StrRChr(pszElement, NULL, TEXT('['));
    ASSERT(psz);
    return psz + 1;
}

// Adds d to the numbers of the elements from iFirst on, in the same list as pszElement
BOOL CStoredValues::_MoveElements(LPCTSTR pszElement, int iFirst, int d)
{
    int cch = (int)(_GetElementNumber(pszElement) - pszElement);
    for (int i = GetCount() - 1; i >= 0; i--)
    {
        const STOREDVALUE *pval = GetValue(i);
        LPCTSTR pszRest = pval->szKey + cch;
        int iElement = (StrCmpNI(pval->szKey, pszElement, cch) == 0) ? StrToInt(pszRest) : -1;
        pszRest = (iElement >= iFirst) ? StrChr(pszRest, TEXT(']')) : NULL;
        if (pszRest)
        {
            // It has to be a new one, because the key is a part of it.  That one goes to
            // the end, where this loop doesn't come by again.
            TCHAR szKey[CCH_SETTINGKEY];
            StrCpyN(szKey, pszElement, cch + 1);
            wnsprintf(szKey + cch, ARRAYSIZE(szKey) - cch, TEXT("%d%s"), iElement + d, pszRest);
            if (!Add(szKey, pval->pszValue, pval->fNumber))
            {
                return FALSE;
            }
            _Delete(i);
        }
    }
    return TRUE;
}

BOOL CStoredValues::InsertElement(LPCTSTR pszElement)
{
    return _MoveElements(pszElement, StrToInt(_GetElementNumber(pszElement)), 1);
}

BOOL CStoredValues::RemoveElement(LPCTSTR pszElement)
{
    int cch = lstrlen(pszElement);
    for (int i = GetCount() - 1; i >= 0; i--)
    {
        if (StrCmpNI(GetValue(i)->szKey, pszElement, cch) == 0)
        {
            _Delete(i);
        }
    }
    return _MoveElements(pszElement, StrToInt(_GetElementNumber(pszElement)) + 1, -1);
}

// The names of registry values are not case sensitive, so this isn't either.
// If somebody has typed a key twice, the last one counts.
LPCTSTR CStoredValues::Find(LPCTSTR pszKey) const
{
    for (int i = GetCount() - 1; i >= 0; i--)
    {
        if (StrCmpI(GetValue(i)->szKey, pszKey) == 0)
        {
            return GetValue(i)->pszValue;
        }
    }
    return NULL;
}

int CStoredValues::GetElementCount(LPCTSTR pszKey) const
{
    LPCTSTR pszIndex = StrStr(pszKey, TEXT("[]"));
    int cch = pszIndex ? (int)(pszIndex - pszKey) : lstrlen(pszKey);
    int cValues = GetCount();
    int cElements = 0;

    for (int i = 0; i < cValues; i++)
    {
        LPCTSTR psz = GetValue(i)->szKey;
        if (StrCmpNI(psz, pszKey, cch) == 0 && psz[cch] == TEXT('['))
        {
            int iElement = StrToInt(psz + cch + 1);

            // Every element has at least one value.  A larger number than that
            // didn't come from Windhawk.
            if (iElement >= cElements && iElement < cValues)
            {
                cElements = iElement + 1;
            }
        }
    }
    return cElements;
}

BOOL CStoredValues::IsPastEnd(LPCTSTR pszKey) const
{
    for (LPCTSTR psz = StrChr(pszKey, TEXT('[')); psz; psz = StrChr(psz + 1, TEXT('[')))
    {
        // n.b. "[]" is for the lines of ST_LINES, they are all in one setting
        if (psz[1] != TEXT(']'))
        {
            TCHAR szList[CCH_SETTINGKEY];
            StrCpyN(szList, pszKey, min(ARRAYSIZE(szList), (int)(psz - pszKey) + 1));
            int cElements = GetElementCount(szList);
            if (cElements > 0 && StrToInt(psz + 1) >= cElements)
            {
                return TRUE;
            }
        }
    }
    return FALSE;
}

BOOL CStoredValues::ReadJson(CJsonReader *pjson)
{
    TCHAR szKey[CCH_SETTINGKEY];

    // n.b. one more than there is room for, to find out that it is too long
    TCHAR szText[ARRAYSIZE(((SETTINGVALUE *)NULL)->szText) + 1];
    BOOL fOK = pjson->BeginObject();
    while (fOK && pjson->NextMember(szKey, ARRAYSIZE(szKey)))
    {
        BOOL fNumber = (pjson->Peek() != '"');
        fOK = pjson->ReadValue(szText, ARRAYSIZE(szText)) && lstrlen(szText) < ARRAYSIZE(szText) - 1 &&
              Add(szKey, szText, fNumber);
    }
    return fOK;
}

void CStoredValues::WriteJson(CJsonWriter *pjson) const
{
    pjson->BeginObject();
    for (int i = 0; i < GetCount(); i++)
    {
        const STOREDVALUE *pval = GetValue(i);
        pjson->WriteName(pval->szKey);
        if (pval->fNumber)
        {
            pjson->WriteNumber(pval->pszValue);
        }
        else
        {
            pjson->WriteString(pval->pszValue);
        }
    }
    pjson->EndObject();
}

//****************************************************************************
//
//  Values
//

BOOL SettingValues_Create(int cSettings, const SETTINGVALUE *psvFrom, SETTINGVALUE **ppsv)
{
    *ppsv = NULL;
    if (cSettings == 0)
    {
        return TRUE;
    }

    *ppsv = (SETTINGVALUE *)LocalAlloc(psvFrom ? LMEM_FIXED : LPTR, cSettings * sizeof(**ppsv));
    if (*ppsv && psvFrom)
    {
        CopyMemory(*ppsv, psvFrom, cSettings * sizeof(**ppsv));
    }
    return *ppsv != NULL;
}

// iChoice has to be in the list
static LPCTSTR _GetChoice(LPCTSTR pszList, int iChoice)
{
    while (iChoice-- > 0)
    {
        pszList += lstrlen(pszList) + 1;
    }
    return pszList;
}

void SettingValue_GetLineKey(const MODSETTING *pss, int iLine, LPTSTR pszKey, int cchKey)
{
    LPCTSTR pszIndex = StrStr(pss->pszKey, TEXT("[]"));
    ASSERT(pszIndex);

    StrCpyN(pszKey, pss->pszKey, min(cchKey, (int)(pszIndex - pss->pszKey) + 1));
    int cch = lstrlen(pszKey);
    wnsprintf(pszKey + cch, cchKey - cch, TEXT("[%d]%s"), iLine, pszIndex + 2);
}

BOOL SettingValue_Read(const MODSETTING *pss, const CStoredValues *pstore, SETTINGVALUE *psv)
{
    if (pss->iType == ST_LINES)
    {
        BOOL fFits = TRUE;
        int cch = 0;
        int cLines = pstore->GetElementCount(pss->pszKey);
        if (cLines > 0)
        {
            psv->szText[0] = TEXT('\0');
        }
        for (int i = 0; i < cLines; i++)
        {
            TCHAR szKey[CCH_SETTINGKEY];
            SettingValue_GetLineKey(pss, i, szKey, ARRAYSIZE(szKey));
            LPCTSTR pszValue = pstore->Find(szKey);
            if (i > 0)
            {
                StrCatBuff(psv->szText, TEXT("\r\n"), ARRAYSIZE(psv->szText));
                cch += 2;
            }
            if (pszValue)
            {
                StrCatBuff(psv->szText, pszValue, ARRAYSIZE(psv->szText));
                cch += lstrlen(pszValue);

                // This would turn into two values
                if (pszValue[StrCSpn(pszValue, TEXT("\r\n"))])
                {
                    fFits = FALSE;
                }
            }
        }
        return fFits && cch < ARRAYSIZE(psv->szText);
    }

    LPCTSTR pszValue = pss->pszKey ? pstore->Find(pss->pszKey) : NULL;
    if (!pszValue)
    {
        return TRUE;
    }

    switch (pss->iType)
    {
    case ST_BOOL:
        psv->iValue = (StrCmp(pszValue, TEXT("true")) == 0 || StrToInt(pszValue) != 0);
        break;

    case ST_ENUM:
        {
            LPCTSTR psz = pss->pszChoiceKeys;
            for (int i = 0; i < pss->cChoices; i++)
            {
                if (StrCmp(psz, pszValue) == 0)
                {
                    psv->iValue = i;
                    break;
                }
                psz += lstrlen(psz) + 1;
            }
        }
        break;

    case ST_TEXT:
        StrCpyN(psv->szText, pszValue, ARRAYSIZE(psv->szText));
        return lstrlen(pszValue) < ARRAYSIZE(psv->szText);

    default:
        break;
    }
    return TRUE;
}

// The user may have replaced a number with something else
static BOOL _WriteText(const MODSETTING *pss, LPCTSTR pszKey, LPCTSTR pszText, CStoredValues *pstore)
{
    return pstore->Add(pszKey, pszText, pss->fNumber && SettingText_IsNumber(pszText));
}

// Copies one line to pszLine, which has to be as large as the text
//
// returns:
//      the next line, or NULL if everything after this one is empty
static LPCTSTR _GetLine(LPCTSTR psz, LPTSTR pszLine)
{
    int cch = StrCSpn(psz, TEXT("\r\n"));
    StrCpyN(pszLine, psz, cch + 1);

    psz += cch;
    if (*psz == TEXT('\r'))
    {
        psz++;
    }
    if (*psz == TEXT('\n'))
    {
        psz++;
    }
    return psz[StrSpn(psz, TEXT("\r\n"))] ? psz : NULL;
}

BOOL SettingValue_Write(const MODSETTING *pss, const SETTINGVALUE *psv, CStoredValues *pstore)
{
    switch (pss->iType)
    {
    case ST_BOOL:
        return pstore->Add(pss->pszKey, psv->iValue ? TEXT("1") : TEXT("0"), TRUE);

    case ST_ENUM:
        return _WriteText(pss, pss->pszKey, _GetChoice(pss->pszChoiceKeys, psv->iValue), pstore);

    case ST_TEXT:
        return _WriteText(pss, pss->pszKey, psv->szText, pstore);

    case ST_LINES:
        {
            LPCTSTR psz = psv->szText;
            for (int i = 0; psz; i++)
            {
                TCHAR szKey[CCH_SETTINGKEY];
                TCHAR szLine[ARRAYSIZE(psv->szText)];
                SettingValue_GetLineKey(pss, i, szKey, ARRAYSIZE(szKey));
                psz = _GetLine(psz, szLine);
                if (!_WriteText(pss, szKey, szLine, pstore))
                {
                    return FALSE;
                }
            }
        }
        return TRUE;

    default:
        return TRUE;
    }
}

BOOL SettingValue_Replace(const MODSETTING *pss, const SETTINGVALUE *psv, CStoredValues *pstore)
{
    CStoredValues store;
    if (!SettingValue_Write(pss, psv, &store))
    {
        return FALSE;
    }

    // There may have been more lines before
    if (pss->iType == ST_LINES)
    {
        TCHAR szList[CCH_SETTINGKEY];
        StrCpyN(szList, pss->pszKey, min(ARRAYSIZE(szList),
                                         (int)(StrStr(pss->pszKey, TEXT("[]")) - pss->pszKey) + 1));
        pstore->RemoveList(szList);
    }

    BOOL fOK = TRUE;
    for (int i = 0; i < store.GetCount() && fOK; i++)
    {
        const STOREDVALUE *pval = store.GetValue(i);
        fOK = pstore->Set(pval->szKey, pval->pszValue, pval->fNumber);
    }
    return fOK;
}

BOOL SettingValue_IsValid(const MODSETTING *pss, const SETTINGVALUE *psv)
{
    if (!pss->fNumber)
    {
        return TRUE;
    }

    if (pss->iType == ST_LINES)
    {
        LPCTSTR psz = psv->szText;
        while (psz)
        {
            TCHAR szLine[ARRAYSIZE(psv->szText)];
            psz = _GetLine(psz, szLine);
            if (szLine[0] && !SettingText_IsNumber(szLine))
            {
                return FALSE;
            }
        }
        return TRUE;
    }
    return pss->iType != ST_TEXT || SettingText_IsNumber(psv->szText);
}

BOOL SettingValue_IsEqual(const MODSETTING *pss, const SETTINGVALUE *psv1, const SETTINGVALUE *psv2)
{
    switch (pss->iType)
    {
    case ST_BOOL:
    case ST_ENUM:
        return psv1->iValue == psv2->iValue;

    case ST_TEXT:
    case ST_LINES:
        return StrCmp(psv1->szText, psv2->szText) == 0;

    default:
        return TRUE;        // the others don't have a value
    }
}

BOOL SettingValues_AreEqual(const MODSETTING *pSettings, int cSettings,
                            const SETTINGVALUE *psv1, const SETTINGVALUE *psv2)
{
    for (int i = 0; i < cSettings; i++)
    {
        if (!SettingValue_IsEqual(&pSettings[i], &psv1[i], &psv2[i]))
        {
            return FALSE;
        }
    }
    return TRUE;
}

void SettingValue_Format(const MODSETTING *pss, const SETTINGVALUE *psv, LPTSTR pszText, int cchText)
{
    pszText[0] = TEXT('\0');

    switch (pss->iType)
    {
    case ST_BOOL:
        LoadString(g_hinst, psv->iValue ? IDS_PACK_ON : IDS_PACK_OFF, pszText, cchText);
        return;

    case ST_ENUM:
        StrCpyN(pszText, _GetChoice(pss->pszChoices, psv->iValue), cchText);
        break;

    case ST_TEXT:
        StrCpyN(pszText, psv->szText, cchText);
        break;

    case ST_LINES:
        {
            // All of it on one line
            LPCTSTR psz = psv->szText;
            int cch = 0;
            for (; *psz && cch < cchText - 1; psz++)
            {
                if (*psz == TEXT('\r'))
                {
                    pszText[cch++] = TEXT(';');
                }
                else
                {
                    pszText[cch++] = (*psz == TEXT('\n')) ? TEXT(' ') : *psz;
                }
            }
            pszText[cch] = TEXT('\0');
        }
        break;

    default:
        return;
    }

    if (!pszText[0])
    {
        LoadString(g_hinst, IDS_VALUE_BLANK, pszText, cchText);
    }
}

BOOL SettingText_IsSuspicious(LPCTSTR psz)
{
    // NO Localize
    static const LPCTSTR c_rgpsz[] =
    {
        TEXT("\\"), TEXT(":/"), TEXT("www."), TEXT(".exe"), TEXT(".dll"), TEXT(".cmd"), TEXT(".bat"),
        TEXT(".ps1"), TEXT(".vbs"), TEXT(".msi"), TEXT(".scr"), TEXT(".lnk"), TEXT("powershell"),
    };
    for (int i = 0; i < ARRAYSIZE(c_rgpsz); i++)
    {
        if (StrStrI(psz, c_rgpsz[i]))
        {
            return TRUE;
        }
    }
    return FALSE;
}

BOOL SettingText_IsNumber(LPCTSTR psz)
{
    LPCTSTR pszDigits = (*psz == TEXT('-')) ? psz + 1 : psz;
    int cDigits = 0;
    while (pszDigits[cDigits] >= TEXT('0') && pszDigits[cDigits] <= TEXT('9'))
    {
        cDigits++;
    }

    // JSON doesn't allow zeros in front of it
    if (cDigits == 0 || cDigits > 10 || pszDigits[cDigits] || (cDigits > 1 && *pszDigits == TEXT('0')))
    {
        return FALSE;
    }

    LONGLONG ll = 0;
    return StrToInt64Ex(psz, STIF_DEFAULT, &ll) && ll >= INT_MIN && ll <= INT_MAX;
}

LPTSTR SettingValues_ToJson(const MODINFO *pmod, const SETTINGVALUE *psv)
{
    CStoredValues store;
    for (int i = 0; i < pmod->cSettings; i++)
    {
        if (!SettingValue_Write(&pmod->pSettings[i], &psv[i], &store))
        {
            return NULL;
        }
    }

    CJsonWriter json;
    store.WriteJson(&json);
    return json.Detach();
}

BOOL SettingValues_FromJson(const MODINFO *pmod, LPCTSTR psz, SETTINGVALUE *psv)
{
    // n.b. the length includes the terminator
    int cch = WideCharToMultiByte(CP_UTF8, 0, psz, -1, NULL, 0, NULL, NULL);
    char *pch = (cch > 0) ? (char *)LocalAlloc(LMEM_FIXED, cch) : NULL;
    if (!pch)
    {
        return FALSE;
    }
    WideCharToMultiByte(CP_UTF8, 0, psz, -1, pch, cch, NULL, NULL);

    CJsonReader json(pch, cch - 1);
    CStoredValues store;
    BOOL fOK = store.ReadJson(&json) && json.IsValid();
    LocalFree(pch);

    // The ones that the mod doesn't have may be from another version of it
    for (int i = 0; i < pmod->cSettings && fOK; i++)
    {
        fOK = SettingValue_Read(&pmod->pSettings[i], &store, &psv[i]);
    }
    return fOK;
}
