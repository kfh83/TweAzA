#include "precomp.h"
#include "reviews.h"
#include "html.h"
#include "json.h"
#include "resource.h"
#include "util.h"

////////////////////////////////////////////////////////////////////////////
//
// reviews.cpp
//
//      {
//        "modId": "some-mod",
//        "reviews": [
//          {
//            "id": 2,
//            "parentId": null,         the id of a review if this is a reply
//            "authorName": "Somebody",
//            "modVersion": "1.0",
//            "timestamp": 1797716853,  seconds since 1970
//            "votes": 3,               people who found it helpful
//            "content": "Markdown"
//          }
//        ]
//      }
//
// All of them have been read by somebody before they get there.  Writing one needs an
// e-mail address, so that is up to the web site.
//
////////////////////////////////////////////////////////////////////////////

#define CREVIEWGROW         16

// NO Localize
static const WCHAR c_wzModPage[] = L"https://windhawk.net/mods/%s";

// The classes have the same names as in the news, CReadme knows their colors in a skin.
// n.b. many people don't know that Markdown takes out the line breaks.
static const char c_szStyles[] =
    "<style>"
    ".i{margin:0 0 .8em;padding:0 0 .6em;border-bottom:1px solid threedlightshadow}"
    ".i h1,.i h2,.i h3,.i h4,.i h5,.i h6{font-size:1em;margin:.4em 0 .2em}"
    ".i p{margin:.3em 0;white-space:pre-line}"
    ".i .n{margin:0}"
    ".i .d{margin:0;color:graytext}"
    ".i blockquote{margin:.6em 0 0 1em}"
    "</style>";

typedef struct tagREVIEW
{
    int     id;
    int     idParent;               // 0 if this isn't a reply
    int     cVotes;
    double  dTime;                  // seconds since 1970
    TCHAR   szAuthor[128];
    TCHAR   szVersion[64];
    char    *pchContent;            // Markdown in UTF-8, may be NULL
    UINT    cchContent;
} REVIEW;

static void _FreeReviews(HDPA hdpa)
{
    for (int i = DPA_GetPtrCount(hdpa) - 1; i >= 0; i--)
    {
        REVIEW *prv = (REVIEW *)DPA_GetPtr(hdpa, i);
        LocalFree(prv->pchContent);
        LocalFree(prv);
    }
    DPA_Destroy(hdpa);
}

static void _ReadReview(CJsonReader *pjson, REVIEW *prv)
{
    TCHAR szName[40];
    pjson->BeginObject();
    while (pjson->NextMember(szName, ARRAYSIZE(szName)))
    {
        // n.b. d stays 0 for a null.  NO Localize
        double d = 0;
        if (StrCmp(szName, TEXT("id")) == 0)
        {
            pjson->ReadNumber(&d);
            prv->id = (int)d;
        }
        else if (StrCmp(szName, TEXT("parentId")) == 0)
        {
            pjson->ReadNumber(&d);
            prv->idParent = (int)d;
        }
        else if (StrCmp(szName, TEXT("votes")) == 0)
        {
            pjson->ReadNumber(&d);
            prv->cVotes = (int)d;
        }
        else if (StrCmp(szName, TEXT("timestamp")) == 0)
        {
            pjson->ReadNumber(&prv->dTime);
        }
        else if (StrCmp(szName, TEXT("authorName")) == 0 && pjson->Peek() == '"')
        {
            pjson->ReadValue(prv->szAuthor, ARRAYSIZE(prv->szAuthor));
        }
        else if (StrCmp(szName, TEXT("modVersion")) == 0 && pjson->Peek() == '"')
        {
            pjson->ReadValue(prv->szVersion, ARRAYSIZE(prv->szVersion));
        }
        else if (StrCmp(szName, TEXT("content")) == 0 && pjson->Peek() == '"' && !prv->pchContent)
        {
            pjson->ReadUtf8(&prv->pchContent, &prv->cchContent);
        }
        else
        {
            pjson->Skip();
        }
    }
}

// returns:
//      REVIEW * in the order of the file, or NULL if there is something wrong with it
static HDPA _LoadReviews(const char *pch, UINT cch)
{
    HDPA hdpa = DPA_Create(CREVIEWGROW);
    if (!hdpa)
    {
        return NULL;
    }

    BOOL fOK = TRUE;
    TCHAR szName[40];
    CJsonReader json(pch, cch);
    json.BeginObject();
    while (fOK && json.NextMember(szName, ARRAYSIZE(szName)))
    {
        if (StrCmp(szName, TEXT("reviews")) != 0)       // NO Localize
        {
            json.Skip();
            continue;
        }

        json.BeginArray();
        while (fOK && json.NextElement())
        {
            REVIEW *prv = (REVIEW *)LocalAlloc(LPTR, sizeof(*prv));
            fOK = (prv && DPA_AppendPtr(hdpa, prv) >= 0);
            if (fOK)
            {
                _ReadReview(&json, prv);
            }
            else
            {
                LocalFree(prv);
            }
        }
    }

    if (!fOK || !json.IsValid())
    {
        _FreeReviews(hdpa);
        hdpa = NULL;
    }
    return hdpa;
}

// The replies, which are a conversation
static int CALLBACK _CompareTimes(LPVOID pv1, LPVOID pv2, LPARAM)
{
    double d = ((const REVIEW *)pv1)->dTime - ((const REVIEW *)pv2)->dTime;
    return (d < 0) ? -1 : (d > 0) ? 1 : 0;
}

// The ones that most people found helpful come first, and then the newest ones.  Same as on
// the web site.
static int CALLBACK _CompareVotes(LPVOID pv1, LPVOID pv2, LPARAM lParam)
{
    int iRet = ((const REVIEW *)pv2)->cVotes - ((const REVIEW *)pv1)->cVotes;
    return iRet ? iRet : _CompareTimes(pv2, pv1, lParam);
}

static void _AddReview(CHtml *phtml, const REVIEW *prv)
{
    TCHAR szFormat[80];
    TCHAR szDate[40];
    TCHAR szText[200];
    phtml->Add("<p class=\"n\"><b>");
    phtml->AddText(prv->szAuthor);
    phtml->Add("</b></p><p class=\"d\">");

    FormatDate(prv->dTime * 1000, szDate, ARRAYSIZE(szDate));
    LoadString(g_hinst, prv->szVersion[0] ? IDS_REVIEW_BYLINE : IDS_NEWS_DATE, szFormat, ARRAYSIZE(szFormat));
    wnsprintf(szText, ARRAYSIZE(szText), szFormat, szDate, prv->szVersion);
    phtml->AddText(szText);
    phtml->Add("</p>");

    phtml->AddMarkdown(prv->pchContent ? prv->pchContent : "", prv->cchContent);

    if (prv->cVotes > 0)
    {
        // n.b. only the first one has something to format
        LoadString(g_hinst, (prv->cVotes > 1) ? IDS_REVIEW_HELPFUL : IDS_REVIEW_HELPFULONE,
                   szFormat, ARRAYSIZE(szFormat));
        wnsprintf(szText, ARRAYSIZE(szText), szFormat, prv->cVotes);
        phtml->Add("<p class=\"d\">");
        phtml->AddText(szText);
        phtml->Add("</p>");
    }
}

int Reviews_MakePage(const char *pch, UINT cch, LPCTSTR pszId, CHtml *phtml)
{
    HDPA hdpaAll = _LoadReviews(pch, cch);
    HDPA hdpaReviews = hdpaAll ? DPA_Create(CREVIEWGROW) : NULL;
    if (!hdpaReviews)
    {
        if (hdpaAll)
        {
            _FreeReviews(hdpaAll);
        }
        return -1;
    }

    int cAll = DPA_GetPtrCount(hdpaAll);
    DPA_Sort(hdpaAll, _CompareTimes, 0);
    for (int i = 0; i < cAll; i++)
    {
        REVIEW *prv = (REVIEW *)DPA_GetPtr(hdpaAll, i);
        if (prv->idParent == 0)
        {
            DPA_AppendPtr(hdpaReviews, prv);
        }
    }
    DPA_Sort(hdpaReviews, _CompareVotes, 0);

    phtml->Add(c_szStyles);
    int cReviews = DPA_GetPtrCount(hdpaReviews);
    for (int i = 0; i < cReviews; i++)
    {
        const REVIEW *prv = (const REVIEW *)DPA_GetPtr(hdpaReviews, i);
        phtml->Add("<div class=\"i\">");
        _AddReview(phtml, prv);
        for (int j = 0; j < cAll; j++)
        {
            const REVIEW *prvReply = (const REVIEW *)DPA_GetPtr(hdpaAll, j);
            if (prvReply->idParent != 0 && prvReply->idParent == prv->id)
            {
                phtml->Add("<blockquote>");
                _AddReview(phtml, prvReply);
                phtml->Add("</blockquote>");
            }
        }
        phtml->Add("</div>");
    }

    WCHAR wzUrl[256];
    TCHAR szText[80];
    wnsprintfW(wzUrl, ARRAYSIZE(wzUrl), c_wzModPage, pszId);
    LoadString(g_hinst, IDS_REVIEW_WRITE, szText, ARRAYSIZE(szText));
    phtml->Add("<p>");
    phtml->AddLink(wzUrl, szText);
    phtml->Add("</p>");

    DPA_Destroy(hdpaReviews);
    _FreeReviews(hdpaAll);
    return cReviews;
}
