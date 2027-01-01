//---------------------------------------------------------------------------
// Atom feeds, which is how web sites publish their news
//---------------------------------------------------------------------------
#ifndef _FEED_H
#define _FEED_H

// Any of the strings can be NULL, if the feed doesn't have it
typedef struct tagFEEDITEM
{
    LPWSTR      pszTitle;
    LPWSTR      pszUrl;
    LPWSTR      pszAuthor;
    LPWSTR      pszDate;            // like 2026-12-31T12:00:00Z
    LPWSTR      pszContent;         // HTML, from a stranger.  See CHtml::AddHtml.
} FEEDITEM;

// returns:
//      FEEDITEM * in the same order as in the feed, or NULL if it can't be read
HDPA Feed_Load(const char *pch, UINT cch);
void Feed_Free(HDPA hdpaItems);

#endif  // _FEED_H
