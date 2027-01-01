//---------------------------------------------------------------------------
// Values for the settings of a mod
//
// There is one SETTINGVALUE for every MODSETTING of the mod, in the same
// order.  Mods without settings have NULL instead of an array.
//---------------------------------------------------------------------------
#ifndef _SETVAL_H
#define _SETVAL_H

#include "mod.h"

class CJsonReader;
class CJsonWriter;

// WARNING!  What doesn't fit into szText is cut off.  MODSETTING.fReadOnly says
// when that has happened, the value must not be saved then.
typedef struct tagSETTINGVALUE
{
    int     iValue;                 // ST_BOOL: checked, ST_ENUM: selection
    TCHAR   szText[4096];           // ST_TEXT and ST_LINES
} SETTINGVALUE;

// Longest key of a setting, with the names of all the groups that it is in
#define CCH_SETTINGKEY      256

//
// Settings the way that Windhawk saves them: a flat list of keys and values.
// Whatever is inside of a group or a list has a key like "group.name" or
// "list[2].name".
//
typedef struct tagSTOREDVALUE
{
    BOOL    fNumber;                // pszValue is the text of a number, no quotes
    LPCTSTR pszValue;               // in the same block of memory, after the key
    TCHAR   szKey[1];
} STOREDVALUE;

// n.b. all zeros is an empty one, so this can also be in a structure that comes
// from LocalAlloc.  Call Clear before freeing that.
class CStoredValues
{
public:
    CStoredValues() : _hdpaValues(NULL) {}
    ~CStoredValues() { Clear(); }
    void Clear();

    // Replaces everything in here, and leaves the other one empty
    void TakeFrom(CStoredValues *pstore);

    // FALSE if we are out of memory, some of them are missing then
    BOOL CopyFrom(const CStoredValues *pstore);

    BOOL Add(LPCTSTR pszKey, LPCTSTR pszValue, BOOL fNumber);

    // The same, but the key is only in here once after this
    BOOL Set(LPCTSTR pszKey, LPCTSTR pszValue, BOOL fNumber);

    // Whether both have the same keys and values, in any order
    BOOL IsEqual(const CStoredValues *pstore) const;

    // Takes out all elements of a list.  The key ends where the number goes.
    void RemoveList(LPCTSTR pszKey);

    //
    // For one element, the key is like "list[2]".  The first one makes room for a new
    // element with this key, which isn't there before somebody adds its values.  In
    // both cases the ones after it get other numbers.  FALSE if we are out of memory,
    // the list is not good for anything then.
    //
    BOOL InsertElement(LPCTSTR pszElement);
    BOOL RemoveElement(LPCTSTR pszElement);

    int GetCount() const { return _hdpaValues ? DPA_GetPtrCount(_hdpaValues) : 0; }
    const STOREDVALUE *GetValue(int i) const { return (const STOREDVALUE *)DPA_GetPtr(_hdpaValues, i); }

    // NULL if it isn't there
    LPCTSTR Find(LPCTSTR pszKey) const;

    // How many elements a list has.  The key ends where the number goes, or
    // has "[]" there.
    int GetElementCount(LPCTSTR pszKey) const;

    // Whether the key belongs to an element of a list, and that list is in here
    // but ends before it
    BOOL IsPastEnd(LPCTSTR pszKey) const;

    // One object, and all of the values in it are strings or numbers.  This is
    // the same as in Windhawk.  FALSE if there is something else in there, or if
    // it is too long for a SETTINGVALUE.
    BOOL ReadJson(CJsonReader *pjson);
    void WriteJson(CJsonWriter *pjson) const;

private:
    void _Delete(int i) { LocalFree(DPA_DeletePtr(_hdpaValues, i)); }
    BOOL _MoveElements(LPCTSTR pszElement, int iFirst, int d);

    HDPA        _hdpaValues;        // STOREDVALUE *
};

// Makes a copy of psvFrom.  If that is NULL, everything is off or empty.  Free
// it with LocalFree.  FALSE if we are out of memory.
BOOL SettingValues_Create(int cSettings, const SETTINGVALUE *psvFrom, SETTINGVALUE **ppsv);

// Stays the same if there is nothing stored for the setting.  FALSE if there is
// more than psv can hold.
BOOL SettingValue_Read(const MODSETTING *pss, const CStoredValues *pstore, SETTINGVALUE *psv);

// The other way around.  ST_LINES adds a value for every line, and always at
// least one.  FALSE if we are out of memory.
BOOL SettingValue_Write(const MODSETTING *pss, const SETTINGVALUE *psv, CStoredValues *pstore);

// The same, but replaces what is in pstore for this setting
BOOL SettingValue_Replace(const MODSETTING *pss, const SETTINGVALUE *psv, CStoredValues *pstore);

// Key for one of the lines of ST_LINES
void SettingValue_GetLineKey(const MODSETTING *pss, int iLine, LPTSTR pszKey, int cchKey);

// FALSE if the mod wants a number, and this isn't one
BOOL SettingValue_IsValid(const MODSETTING *pss, const SETTINGVALUE *psv);

BOOL SettingValue_IsEqual(const MODSETTING *pss, const SETTINGVALUE *psv1, const SETTINGVALUE *psv2);
BOOL SettingValues_AreEqual(const MODSETTING *pSettings, int cSettings,
                            const SETTINGVALUE *psv1, const SETTINGVALUE *psv2);

// The same text that Windhawk has in Advanced, a JSON object with the keys of
// the settings.  Free it with LocalFree.  NULL if we are out of memory.
LPTSTR SettingValues_ToJson(const MODINFO *pmod, const SETTINGVALUE *psv);

// Settings that are not in the text stay the same.  FALSE if it isn't valid or
// if something in it is too long, some of them may have been changed by then.
BOOL SettingValues_FromJson(const MODINFO *pmod, LPCTSTR psz, SETTINGVALUE *psv);

// Text to show to the user
void SettingValue_Format(const MODSETTING *pss, const SETTINGVALUE *psv, LPTSTR pszText, int cchText);

// Whether there is something like a program, a path or a web address in it.  This is only
// for showing the user where to look first, it can't find everything.
BOOL SettingText_IsSuspicious(LPCTSTR psz);

// Whether the text is nothing but a number that Windhawk can save as one
BOOL SettingText_IsNumber(LPCTSTR psz);

#endif  // _SETVAL_H
