//---------------------------------------------------------------------------
// What we know about a mod, no matter where that comes from
//---------------------------------------------------------------------------
#ifndef _MOD_H
#define _MOD_H

enum
{
    ST_BOOL = 0,                    // check box
    ST_TEXT,                        // edit, used for strings and numbers
    ST_ENUM,                        // drop-down list
    ST_LINES,                       // edit with one value on every line
    ST_GROUP,                       // heading for the ones below it.  Not a value.
    ST_JSON                         // edit with Load and Save.  Ditto.
};

typedef struct tagMODSETTING
{
    int         iType;              // ST_*
    int         iLevel;             // number of groups that it is in
    LPCTSTR     pszName;            // NULL for one that the form doesn't show
    LPCTSTR     pszDescription;     // may be NULL

    // What Windhawk calls the setting, NULL for ST_GROUP.  The values of
    // ST_LINES are numbered, "[]" in the key is where the number goes.
    LPCTSTR     pszKey;
    BOOL        fNumber;            // Windhawk saves it as a number
    BOOL        fReadOnly;          // a SETTINGVALUE can't hold all of the value

    // Only for a ST_GROUP that is an element of a list, like "rules[2]".  NULL for
    // all others.
    LPCTSTR     pszElement;
    int         cElements;          // in that list

    // Only for ST_ENUM.  Both of these have cChoices strings, one right behind
    // the other.  Any of them can be empty, so there is no other way to find
    // the end.
    int         cChoices;
    LPCTSTR     pszChoices;         // for the user
    LPCTSTR     pszChoiceKeys;      // for Windhawk
} MODSETTING;

//
// The same mod can have more than one of these, e.g. from the catalog and from
// the installed one.  Compare pszId to find out.
//
typedef struct tagMODINFO
{
    LPCTSTR     pszId;
    LPCTSTR     pszTitle;
    LPCTSTR     pszAuthor;
    LPCTSTR     pszVersion;
    LPCTSTR     pszProcesses;
    LPCTSTR     pszArchitecture;
    LPCTSTR     pszDescription;
    const MODSETTING *pSettings;    // NULL if the mod has none
    int         cSettings;
    BOOL        fBadSettings;       // it has some, but we can't read them
    const struct tagMODSOURCE *psrc;    // NULL if we don't have the file
    const struct tagFILEMOD *pfile;     // only if it gets installed from one
    BOOL        fThisVersion;       // install pszVersion, not the latest one.  See modver.h.

    // Only for the installed ones, and only since Windhawk 2.0
    LPCTSTR     pszBlocked;         // why Windhawk doesn't let it run, or NULL
    LPCTSTR     pszNoUpdates;       // SZ_NOUPDATES, or CH_SKIPVERSION and a version that the
                                    // user doesn't want to have.  NULL for all others.
    BOOL        fUserSettings;      // the settings are only for the user who runs us
} MODINFO;

// NO Localize: for pszNoUpdates
#define SZ_NOUPDATES        TEXT("*")
#define CH_SKIPVERSION      TEXT('=')

// NO Localize: pszProcesses of the mods that don't have a list of names
#define SZ_ALLPROCESSES     TEXT("All processes")
#define SZ_NOPROCESSES      TEXT("None")

// NO Localize: pszAuthor of the installed mods that don't say who made them
#define SZ_NOAUTHOR         TEXT("Unknown")

// NO Localize: the ids of the mods that the user has made start with this
#define SZ_LOCALPREFIX      TEXT("local@")

BOOL ModInfo_IsLocal(LPCTSTR pszId);

// For searching.  TRUE if every one of the words is somewhere in the title, the
// description, the author or the id.  Also if there are none.
BOOL ModInfo_HasWords(const MODINFO *pmod, LPCTSTR pszWords);

// For whoever fills in one of these.  All of the strings have to come from
// LocalAlloc.  The first one replaces what is missing, and returns FALSE if
// that can't be done.
BOOL ModInfo_Finish(MODINFO *pmod);
void ModInfo_FreeStrings(MODINFO *pmod);

#endif  // _MOD_H
