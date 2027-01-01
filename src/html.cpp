#include "precomp.h"
#include "html.h"
#include "md4c\md4c.h"

#define CCH_FIRSTALLOC      4096

// NO Localize: copies of the images in readmes, on the web site with the mods
#define SZA_IMAGEMIRROR     "https://mods.windhawk.net/images/"

CHtml::CHtml() : _pch(NULL), _cch(0), _cchMax(0), _fFailed(FALSE)
{
}

CHtml::~CHtml()
{
    if (_pch)
    {
        LocalFree(_pch);
    }
}

void CHtml::AddRaw(const char *pch, UINT cch)
{
    if (cch > _cchMax - _cch && !_fFailed)
    {
        UINT cchNew = max(max(2 * _cchMax, _cch + cch), CCH_FIRSTALLOC);
        char *pchNew = (char *)(_pch ? LocalReAlloc(_pch, cchNew, LMEM_MOVEABLE) :
                                       LocalAlloc(LMEM_FIXED, cchNew));
        if (pchNew)
        {
            _pch = pchNew;
            _cchMax = cchNew;
        }
        else
        {
            _fFailed = TRUE;
        }
    }

    if (!_fFailed)
    {
        CopyMemory(_pch + _cch, pch, cch);
        _cch += cch;
    }
}

void CHtml::Add(LPCSTR psz)
{
    AddRaw(psz, lstrlenA(psz));
}

void CHtml::AddText(const char *pch, UINT cch)
{
    UINT ichStart = 0;
    for (UINT ich = 0; ich < cch; ich++)
    {
        LPCSTR pszEscaped = NULL;
        switch (pch[ich])
        {
        case '&':   pszEscaped = "&amp;";   break;
        case '<':   pszEscaped = "&lt;";    break;
        case '>':   pszEscaped = "&gt;";    break;
        case '"':   pszEscaped = "&quot;";  break;
        case '\'':  pszEscaped = "&#39;";   break;
        default:                            break;
        }

        if (pszEscaped)
        {
            AddRaw(pch + ichStart, ich - ichStart);
            Add(pszEscaped);
            ichStart = ich + 1;
        }
    }
    AddRaw(pch + ichStart, cch - ichStart);
}

void CHtml::AddText(LPCTSTR psz)
{
    // n.b. the length includes the terminator
    int cch = WideCharToMultiByte(CP_UTF8, 0, psz, -1, NULL, 0, NULL, NULL);
    char *pch = (char *)LocalAlloc(LMEM_FIXED, max(cch, 1));
    if (pch && cch > 0)
    {
        WideCharToMultiByte(CP_UTF8, 0, psz, -1, pch, cch, NULL, NULL);
        AddText(pch, cch - 1);
    }
    else
    {
        _fFailed = TRUE;
    }
    LocalFree(pch);
}

char *CHtml::Detach()
{
    char *pch = _pch;
    _pch = NULL;
    _cch = _cchMax = 0;
    return pch;
}

//****************************************************************************
//
//  HTML
//

#define CTAGS_VOID          2       // the first ones have no end tag
#define CMAXOPEN            32

// NO Localize
static const LPCSTR c_rgpszTags[] =
{
    "br", "hr",
    "p", "h1", "h2", "h3", "h4", "h5", "h6", "ul", "ol", "li", "strong", "b", "em", "i", "del", "s",
    "code", "pre", "kbd", "blockquote", "table", "thead", "tbody", "tr", "th", "td", "a"
};

// The text inside of these is not for people
static const LPCSTR c_rgpszSkip[] = { "script", "style", "title", "textarea", "svg" };

static BOOL _IsHtmlSpace(char ch)
{
    return ch == ' ' || ch == '\t' || ch == '\r' || ch == '\n' || ch == '\f';
}

static int _FindTag(const LPCSTR *ppsz, int cpsz, const char *pchName, int cchName)
{
    for (int i = 0; i < cpsz; i++)
    {
        if (lstrlenA(ppsz[i]) == cchName && StrCmpNIA(ppsz[i], pchName, cchName) == 0)
        {
            return i;
        }
    }
    return -1;
}

// Finds the end of a name that starts at pch
static const char *_SkipName(const char *pch, const char *pchEnd)
{
    while (pch < pchEnd && !_IsHtmlSpace(*pch) && *pch != '>' && *pch != '/' && *pch != '=')
    {
        pch++;
    }
    return pch;
}

//***   _ReadAttributes
// NOTES
//  Moves *ppch behind the tag.  The only attribute that we care about is href, and
//  only if it goes to a web site.  *ppchUrl is NULL o.w.
static void _ReadAttributes(const char **ppch, const char *pchEnd, const char **ppchUrl, UINT *pcchUrl)
{
    const char *pch = *ppch;
    *ppchUrl = NULL;
    *pcchUrl = 0;
    while (pch < pchEnd && *pch != '>')
    {
        const char *pchName = pch;
        pch = _SkipName(pch, pchEnd);
        UINT cchName = (UINT)(pch - pchName);
        if (cchName == 0)
        {
            pch++;          // between the names
            continue;
        }

        while (pch < pchEnd && _IsHtmlSpace(*pch))
        {
            pch++;
        }
        if (pch == pchEnd || *pch != '=')
        {
            continue;       // without a value
        }

        pch++;
        while (pch < pchEnd && _IsHtmlSpace(*pch))
        {
            pch++;
        }
        char chQuote = (pch < pchEnd && (*pch == '"' || *pch == '\'')) ? *pch++ : '\0';
        const char *pchValue = pch;
        while (pch < pchEnd && (chQuote ? *pch != chQuote : (!_IsHtmlSpace(*pch) && *pch != '>')))
        {
            pch++;
        }
        UINT cchValue = (UINT)(pch - pchValue);
        if (chQuote && pch < pchEnd)
        {
            pch++;
        }

        if (!*ppchUrl && cchName == 4 && StrCmpNIA(pchName, "href", 4) == 0 && cchValue > 8 &&
            (StrCmpNIA(pchValue, "https://", 8) == 0 || StrCmpNIA(pchValue, "http://", 7) == 0))
        {
            *ppchUrl = pchValue;
            *pcchUrl = cchValue;
        }
    }
    *ppch = (pch < pchEnd) ? pch + 1 : pchEnd;
}

// Adds what is escaped already, and makes sure that it can't end the attribute or
// the tag that it is in
static void _AddEscaped(CHtml *phtml, const char *pch, UINT cch)
{
    for (; cch > 0; pch++, cch--)
    {
        switch (*pch)
        {
        case '<':   phtml->Add("&lt;");         break;
        case '>':   phtml->Add("&gt;");         break;
        case '"':   phtml->Add("&quot;");       break;
        default:    phtml->AddRaw(pch, 1);      break;
        }
    }
}

static void _AddTag(CHtml *phtml, LPCSTR pszStart, int iTag)
{
    phtml->Add(pszStart);
    phtml->Add(c_rgpszTags[iTag]);
    phtml->Add(">");
}

//***   CHtml::_AddHtml
// NOTES
//  Nothing from the original goes into the page as it is, except for the text
//  between the tags.  The tags are written again from c_rgpszTags.
void CHtml::_AddHtml(const char *pch, const char *pchEnd)
{
    int rgiOpen[CMAXOPEN];
    int cOpen = 0;
    while (pch < pchEnd)
    {
        const char *pchText = pch;
        while (pch < pchEnd && *pch != '<')
        {
            pch++;
        }
        _AddEscaped(this, pchText, (UINT)(pch - pchText));
        if (pch == pchEnd)
        {
            break;
        }

        pch++;
        if (pchEnd - pch >= 3 && StrCmpNA(pch, "!--", 3) == 0)
        {
            while (pch < pchEnd && !(pchEnd - pch >= 3 && StrCmpNA(pch, "-->", 3) == 0))
            {
                pch++;
            }
            pch = min(pch + 3, pchEnd);
            continue;
        }

        BOOL fEnd = (pch < pchEnd && *pch == '/');
        const char *pchName = fEnd ? pch + 1 : pch;
        if (pchName == pchEnd || !((*pchName >= 'a' && *pchName <= 'z') || (*pchName >= 'A' && *pchName <= 'Z') ||
                                   *pchName == '!' || *pchName == '?'))
        {
            Add("&lt;");        // this is not a tag
            continue;
        }

        pch = _SkipName(pchName, pchEnd);
        int cchName = (int)(pch - pchName);
        const char *pchUrl;
        UINT cchUrl;
        _ReadAttributes(&pch, pchEnd, &pchUrl, &cchUrl);

        int iTag = _FindTag(c_rgpszTags, ARRAYSIZE(c_rgpszTags), pchName, cchName);
        int iSkip = _FindTag(c_rgpszSkip, ARRAYSIZE(c_rgpszSkip), pchName, cchName);
        if (iSkip >= 0 && !fEnd)
        {
            while (pch < pchEnd && !(pchEnd - pch >= cchName + 2 && pch[0] == '<' && pch[1] == '/' &&
                                     StrCmpNIA(pch + 2, c_rgpszSkip[iSkip], cchName) == 0))
            {
                pch++;
            }
        }
        else if (iTag >= 0 && iTag < CTAGS_VOID)
        {
            _AddTag(this, "<", iTag);
        }
        else if (iTag >= 0 && fEnd)
        {
            // Also ends everything that is still open in there.  If there is no
            // start for it, it doesn't exist.
            int iOpen = cOpen - 1;
            while (iOpen >= 0 && rgiOpen[iOpen] != iTag)
            {
                iOpen--;
            }
            while (iOpen >= 0 && cOpen > iOpen)
            {
                _AddTag(this, "</", rgiOpen[--cOpen]);
            }
        }
        else if (iTag >= 0 && cOpen < CMAXOPEN)
        {
            rgiOpen[cOpen++] = iTag;
            if (pchUrl && StrCmpA(c_rgpszTags[iTag], "a") == 0)
            {
                Add("<a href=\"");
                _AddEscaped(this, pchUrl, cchUrl);
                Add("\">");
            }
            else
            {
                _AddTag(this, "<", iTag);
            }
        }
    }

    while (cOpen > 0)
    {
        _AddTag(this, "</", rgiOpen[--cOpen]);
    }
}

void CHtml::AddHtml(LPCWSTR psz)
{
    // n.b. the length includes the terminator
    int cch = WideCharToMultiByte(CP_UTF8, 0, psz, -1, NULL, 0, NULL, NULL);
    char *pch = (char *)LocalAlloc(LMEM_FIXED, max(cch, 1));
    if (pch && cch > 0)
    {
        WideCharToMultiByte(CP_UTF8, 0, psz, -1, pch, cch, NULL, NULL);
        _AddHtml(pch, pch + cch - 1);
    }
    else
    {
        _fFailed = TRUE;
    }
    LocalFree(pch);
}

void CHtml::AddLink(LPCWSTR pszUrl, LPCWSTR pszText)
{
    BOOL fLink = pszUrl && (StrCmpNIW(pszUrl, L"https://", 8) == 0 || StrCmpNIW(pszUrl, L"http://", 7) == 0);
    if (fLink)
    {
        Add("<a href=\"");
        AddText(pszUrl);
        Add("\">");
    }
    if (pszText)
    {
        AddText(pszText);
    }
    if (fLink)
    {
        Add("</a>");
    }
}

//****************************************************************************
//
//  Markdown
//
//  md4c does the parsing, and calls these for everything that it finds.
//

typedef struct tagMARKDOWN
{
    CHtml   *phtml;
    int     cImages;                // > 0 inside of the text for an image
} MARKDOWN;

// Attributes can have entities in them, which are fine as they are.  cchSkip is
// what to leave out at the start, that can only be plain text.
static void _AddAttribute(CHtml *phtml, const MD_ATTRIBUTE *pattr, UINT cchSkip)
{
    for (int i = 0; pattr->substr_offsets[i] < pattr->size; i++)
    {
        const char *pch = pattr->text + pattr->substr_offsets[i];
        UINT cch = pattr->substr_offsets[i + 1] - pattr->substr_offsets[i];
        if (i == 0)
        {
            pch += cchSkip;
            cch -= cchSkip;
        }
        if (pattr->substr_types[i] == MD_TEXT_ENTITY)
        {
            phtml->AddRaw(pch, cch);
        }
        else
        {
            phtml->AddText(pch, cch);
        }
    }
}

//
// Readmes come from strangers.  An image on a network share would send them the
// name and the password hash of the user, and there is no good use for any of
// the other kinds of addresses.
//
static BOOL _IsPrefix(LPCSTR pszPrefix, const MD_ATTRIBUTE *pattr)
{
    // n.b. an entity ends the first piece, so none of these can be one
    UINT cch = lstrlenA(pszPrefix);
    return pattr->size >= cch && pattr->substr_types[0] != MD_TEXT_ENTITY &&
           pattr->substr_offsets[1] >= cch && StrCmpNIA(pattr->text, pszPrefix, cch) == 0;
}

static void _AddAddress(CHtml *phtml, LPCSTR pszAttribute, const MD_ATTRIBUTE *pattr)
{
    if (_IsPrefix("https://", pattr) || _IsPrefix("http://", pattr))
    {
        phtml->Add(pszAttribute);
        phtml->Add("=\"");
        _AddAttribute(phtml, pattr, 0);
        phtml->Add("\"");
    }
}

// Windhawk has copies of the images from these two.  Not everybody can get to
// the originals.
static void _AddImageAddress(CHtml *phtml, const MD_ATTRIBUTE *pattr)
{
    if (_IsPrefix("https://i.imgur.com/", pattr) ||
        (_IsPrefix("https://raw.githubusercontent.com/", pattr) &&
         !_IsPrefix("https://raw.githubusercontent.com/ramensoftware/", pattr)))
    {
        phtml->Add(" src=\"" SZA_IMAGEMIRROR);
        _AddAttribute(phtml, pattr, lstrlenA("https://"));
        phtml->Add("\"");
    }
    else
    {
        _AddAddress(phtml, " src", pattr);
    }
}

static void _AddTitle(CHtml *phtml, const MD_ATTRIBUTE *pattr)
{
    if (pattr->size > 0)
    {
        phtml->Add(" title=\"");
        _AddAttribute(phtml, pattr, 0);
        phtml->Add("\"");
    }
}

static void _AddCell(CHtml *phtml, LPCSTR pszTag, const MD_BLOCK_TD_DETAIL *ptd)
{
    phtml->Add(pszTag);
    switch (ptd->align)
    {
    case MD_ALIGN_LEFT:     phtml->Add(" align=\"left\"");      break;
    case MD_ALIGN_CENTER:   phtml->Add(" align=\"center\"");    break;
    case MD_ALIGN_RIGHT:    phtml->Add(" align=\"right\"");     break;
    default:                                                    break;
    }
    phtml->Add(">");
}

static int _OnEnterBlock(MD_BLOCKTYPE type, void *pvDetail, void *pvUser)
{
    CHtml *phtml = ((MARKDOWN *)pvUser)->phtml;
    char szTag[40];

    switch (type)
    {
    case MD_BLOCK_QUOTE:    phtml->Add("<blockquote>");     break;
    case MD_BLOCK_UL:       phtml->Add("<ul>");             break;
    case MD_BLOCK_HR:       phtml->Add("<hr>");             break;
    case MD_BLOCK_CODE:     phtml->Add("<pre><code>");      break;
    case MD_BLOCK_P:        phtml->Add("<p>");              break;
    case MD_BLOCK_TABLE:    phtml->Add("<table>");          break;
    case MD_BLOCK_THEAD:    phtml->Add("<thead>");          break;
    case MD_BLOCK_TBODY:    phtml->Add("<tbody>");          break;
    case MD_BLOCK_TR:       phtml->Add("<tr>");             break;

    case MD_BLOCK_TH:
        _AddCell(phtml, "<th", (const MD_BLOCK_TD_DETAIL *)pvDetail);
        break;

    case MD_BLOCK_TD:
        _AddCell(phtml, "<td", (const MD_BLOCK_TD_DETAIL *)pvDetail);
        break;

    case MD_BLOCK_OL:
        wnsprintfA(szTag, ARRAYSIZE(szTag), "<ol start=\"%u\">",
                   ((const MD_BLOCK_OL_DETAIL *)pvDetail)->start);
        phtml->Add(szTag);
        break;

    case MD_BLOCK_LI:
        {
            const MD_BLOCK_LI_DETAIL *pli = (const MD_BLOCK_LI_DETAIL *)pvDetail;
            phtml->Add("<li>");
            if (pli->is_task)
            {
                phtml->Add((pli->task_mark == ' ') ? "<input type=\"checkbox\" disabled>" :
                                                     "<input type=\"checkbox\" disabled checked>");
            }
        }
        break;

    case MD_BLOCK_H:
        wnsprintfA(szTag, ARRAYSIZE(szTag), "<h%u>", ((const MD_BLOCK_H_DETAIL *)pvDetail)->level);
        phtml->Add(szTag);
        break;

    default:
        break;
    }
    return 0;
}

static int _OnLeaveBlock(MD_BLOCKTYPE type, void *pvDetail, void *pvUser)
{
    CHtml *phtml = ((MARKDOWN *)pvUser)->phtml;
    char szTag[40];

    switch (type)
    {
    case MD_BLOCK_QUOTE:    phtml->Add("</blockquote>");    break;
    case MD_BLOCK_UL:       phtml->Add("</ul>");            break;
    case MD_BLOCK_OL:       phtml->Add("</ol>");            break;
    case MD_BLOCK_LI:       phtml->Add("</li>");            break;
    case MD_BLOCK_CODE:     phtml->Add("</code></pre>");    break;
    case MD_BLOCK_P:        phtml->Add("</p>");             break;
    case MD_BLOCK_TABLE:    phtml->Add("</table>");         break;
    case MD_BLOCK_THEAD:    phtml->Add("</thead>");         break;
    case MD_BLOCK_TBODY:    phtml->Add("</tbody>");         break;
    case MD_BLOCK_TR:       phtml->Add("</tr>");            break;
    case MD_BLOCK_TH:       phtml->Add("</th>");            break;
    case MD_BLOCK_TD:       phtml->Add("</td>");            break;

    case MD_BLOCK_H:
        wnsprintfA(szTag, ARRAYSIZE(szTag), "</h%u>", ((const MD_BLOCK_H_DETAIL *)pvDetail)->level);
        phtml->Add(szTag);
        break;

    default:
        break;
    }
    return 0;
}

// n.b. the text for an image ends up in an attribute, there can't be any tags
// in it
static int _OnEnterSpan(MD_SPANTYPE type, void *pvDetail, void *pvUser)
{
    MARKDOWN *pmd = (MARKDOWN *)pvUser;
    CHtml *phtml = pmd->phtml;

    if (type == MD_SPAN_IMG)
    {
        if (pmd->cImages++ == 0)
        {
            const MD_SPAN_IMG_DETAIL *pimg = (const MD_SPAN_IMG_DETAIL *)pvDetail;
            phtml->Add("<img");
            _AddImageAddress(phtml, &pimg->src);
            _AddTitle(phtml, &pimg->title);
            phtml->Add(" alt=\"");
        }
    }
    else if (pmd->cImages == 0)
    {
        switch (type)
        {
        case MD_SPAN_EM:        phtml->Add("<em>");         break;
        case MD_SPAN_STRONG:    phtml->Add("<strong>");     break;
        case MD_SPAN_CODE:      phtml->Add("<code>");       break;
        case MD_SPAN_DEL:       phtml->Add("<del>");        break;

        case MD_SPAN_A:
            {
                const MD_SPAN_A_DETAIL *pa = (const MD_SPAN_A_DETAIL *)pvDetail;
                phtml->Add("<a");
                _AddAddress(phtml, " href", &pa->href);
                _AddTitle(phtml, &pa->title);
                phtml->Add(">");
            }
            break;

        default:
            break;
        }
    }
    return 0;
}

static int _OnLeaveSpan(MD_SPANTYPE type, void *, void *pvUser)
{
    MARKDOWN *pmd = (MARKDOWN *)pvUser;
    CHtml *phtml = pmd->phtml;

    if (type == MD_SPAN_IMG)
    {
        if (--pmd->cImages == 0)
        {
            phtml->Add("\">");
        }
    }
    else if (pmd->cImages == 0)
    {
        switch (type)
        {
        case MD_SPAN_EM:        phtml->Add("</em>");        break;
        case MD_SPAN_STRONG:    phtml->Add("</strong>");    break;
        case MD_SPAN_CODE:      phtml->Add("</code>");      break;
        case MD_SPAN_DEL:       phtml->Add("</del>");       break;
        case MD_SPAN_A:         phtml->Add("</a>");         break;
        default:                                            break;
        }
    }
    return 0;
}

static int _OnText(MD_TEXTTYPE type, const MD_CHAR *pch, MD_SIZE cch, void *pvUser)
{
    MARKDOWN *pmd = (MARKDOWN *)pvUser;
    CHtml *phtml = pmd->phtml;

    switch (type)
    {
    case MD_TEXT_NULLCHAR:
        phtml->Add("&#65533;");
        break;

    case MD_TEXT_BR:
        phtml->Add(pmd->cImages ? " " : "<br>");
        break;

    case MD_TEXT_SOFTBR:
        phtml->Add(pmd->cImages ? " " : "\n");
        break;

    case MD_TEXT_ENTITY:
        phtml->AddRaw(pch, cch);
        break;

    default:
        phtml->AddText(pch, cch);
        break;
    }
    return 0;
}

void CHtml::AddMarkdown(const char *pch, UINT cch)
{
    MD_PARSER parser = { 0 };
    parser.flags       = MD_DIALECT_GITHUB | MD_FLAG_NOHTML;
    parser.enter_block = _OnEnterBlock;
    parser.leave_block = _OnLeaveBlock;
    parser.enter_span  = _OnEnterSpan;
    parser.leave_span  = _OnLeaveSpan;
    parser.text        = _OnText;

    MARKDOWN md = { this, 0 };
    if (md_parse(pch, cch, &parser, &md) != 0)
    {
        _fFailed = TRUE;
    }
}
