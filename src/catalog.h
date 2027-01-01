//---------------------------------------------------------------------------
// All of the mods that Windhawk has to offer
//---------------------------------------------------------------------------
#ifndef _CATALOG_H
#define _CATALOG_H

#include "mod.h"

typedef struct tagCATALOGMOD
{
    MODINFO     mod;
    int         cUsers;
    int         iRating;            // 0 to 10, two for every star
    int         cReviews;           // see reviews.h
    double      dPopularity;        // only good for sorting
    double      dTrend;             // ditto
    double      dPublished;         // ms since 1970
    double      dUpdated;           // ditto
} CATALOGMOD;

//
// The queue holds on to the MODINFOs in here, so all of them have to stay around
// until the end, even if there are newer ones.
//
class CCatalog
{
public:
    CCatalog();

    // Replaces what is in here.  FALSE if there is something wrong with the
    // file, nothing has changed then.
    BOOL Load(const char *pch, UINT cch);
    void Terminate();

    BOOL IsLoaded() const { return GetCount() > 0; }
    int GetCount() const { return _hdpaMods ? DPA_GetPtrCount(_hdpaMods) : 0; }
    const CATALOGMOD *GetMod(int iMod) const { return (const CATALOGMOD *)DPA_GetPtr(_hdpaMods, iMod); }

    // NULL if there is no such mod
    const MODINFO *Find(LPCTSTR pszId) const;

    // Also for mods that are not in here, those have none
    BOOL HasReviews(LPCTSTR pszId) const;

    // Whether there is another version of an installed mod.  Nobody knows as
    // long as the catalog isn't loaded, this returns FALSE then.  Only for
    // g_library, which knows if the user wants to have it.
    BOOL HasUpdate(const MODINFO *pmod) const;

private:
    const CATALOGMOD *_Find(LPCTSTR pszId) const;
    static void _FreeMod(CATALOGMOD *pcm);
    static void _FreeMods(HDPA hdpaMods);

    HDPA        _hdpaMods;          // CATALOGMOD *
    HDPA        _hdpaOld;           // CATALOGMOD *, from the times before
};

extern CCatalog g_catalog;

// NO Localize: file name on the web site, for Download_Start
#define SZ_CATALOGPATH      L"/catalog.json"

#endif  // _CATALOG_H
