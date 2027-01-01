#include "precomp.h"
#include "feed.h"
#include <xmllite.h>

////////////////////////////////////////////////////////////////////////////
//
// feed.cpp
//
// This is what we need from a feed, there is a lot more in most of them:
//
//      <feed>
//        <entry>
//          <title>Name of the mod 1.0</title>
//          <link href="https://..."/>
//          <updated>2026-12-31T12:00:00Z</updated>
//          <author><name>Somebody</name></author>
//          <content type="html">&lt;p>What is new&lt;/p></content>
//        </entry>
//        ...
//      </feed>
//
////////////////////////////////////////////////////////////////////////////

#define CITEMSGROW          16
#define DEPTH_ENTRY         1       // of the elements, <feed> is 0

static void _FreeItem(FEEDITEM *pfi)
{
    LocalFree(pfi->pszTitle);
    LocalFree(pfi->pszUrl);
    LocalFree(pfi->pszAuthor);
    LocalFree(pfi->pszDate);
    LocalFree(pfi->pszContent);
    LocalFree(pfi);
}

void Feed_Free(HDPA hdpaItems)
{
    if (hdpaItems)
    {
        for (int i = DPA_GetPtrCount(hdpaItems) - 1; i >= 0; i--)
        {
            _FreeItem((FEEDITEM *)DPA_DeletePtr(hdpaItems, i));
        }
        DPA_Destroy(hdpaItems);
    }
}

// The text of one element can come in more than one piece
static HRESULT _Append(LPWSTR *ppsz, LPCWSTR psz, UINT cch)
{
    UINT cchOld = *ppsz ? lstrlenW(*ppsz) : 0;
    LPWSTR pszNew = (LPWSTR)LocalAlloc(LMEM_FIXED, (cchOld + cch + 1) * sizeof(WCHAR));
    if (!pszNew)
    {
        return E_OUTOFMEMORY;
    }
    if (*ppsz)
    {
        CopyMemory(pszNew, *ppsz, cchOld * sizeof(WCHAR));
        LocalFree(*ppsz);
    }
    CopyMemory(pszNew + cchOld, psz, cch * sizeof(WCHAR));
    pszNew[cchOld + cch] = L'\0';
    *ppsz = pszNew;
    return S_OK;
}

// returns:
//      where the text of the element goes, or NULL if we don't need it
static LPWSTR *_GetField(FEEDITEM *pfi, UINT uDepth, LPCWSTR pszName)
{
    if (uDepth == DEPTH_ENTRY + 1)
    {
        return (StrCmpW(pszName, L"title") == 0) ? &pfi->pszTitle :
               (StrCmpW(pszName, L"updated") == 0) ? &pfi->pszDate :
               (StrCmpW(pszName, L"content") == 0) ? &pfi->pszContent : NULL;
    }

    // n.b. nothing else has a name in it
    return (uDepth == DEPTH_ENTRY + 2 && StrCmpW(pszName, L"name") == 0) ? &pfi->pszAuthor : NULL;
}

static HRESULT _ReadLink(IXmlReader *pxr, FEEDITEM *pfi)
{
    LPCWSTR psz;
    UINT cch;
    HRESULT hr = S_OK;
    if (!pfi->pszUrl && pxr->MoveToAttributeByName(L"href", NULL) == S_OK)
    {
        hr = pxr->GetValue(&psz, &cch);
        if (SUCCEEDED(hr))
        {
            hr = _Append(&pfi->pszUrl, psz, cch);
        }
        pxr->MoveToElement();
    }
    return hr;
}

static HRESULT _ReadItems(IXmlReader *pxr, HDPA hdpaItems)
{
    FEEDITEM *pfi = NULL;           // the last one in hdpaItems, while we are in it
    LPWSTR *ppszField = NULL;
    XmlNodeType type;
    HRESULT hr;
    while ((hr = pxr->Read(&type)) == S_OK)
    {
        LPCWSTR psz;
        UINT cch;
        UINT uDepth = 0;
        switch (type)
        {
        case XmlNodeType_Element:
            pxr->GetDepth(&uDepth);
            hr = pxr->GetLocalName(&psz, NULL);
            ppszField = NULL;
            if (SUCCEEDED(hr) && uDepth == DEPTH_ENTRY)
            {
                pfi = NULL;
                if (StrCmpW(psz, L"entry") == 0)
                {
                    pfi = (FEEDITEM *)LocalAlloc(LPTR, sizeof(*pfi));
                    if (pfi && DPA_AppendPtr(hdpaItems, pfi) < 0)
                    {
                        LocalFree(pfi);
                        pfi = NULL;
                    }
                    hr = pfi ? S_OK : E_OUTOFMEMORY;
                }
            }
            else if (SUCCEEDED(hr) && pfi)
            {
                if (uDepth == DEPTH_ENTRY + 1 && StrCmpW(psz, L"link") == 0)
                {
                    hr = _ReadLink(pxr, pfi);
                }
                else if (!pxr->IsEmptyElement())
                {
                    ppszField = _GetField(pfi, uDepth, psz);
                }
            }
            break;

        case XmlNodeType_EndElement:
            ppszField = NULL;
            break;

        case XmlNodeType_Text:
        case XmlNodeType_CDATA:
        case XmlNodeType_Whitespace:
            if (ppszField)
            {
                hr = pxr->GetValue(&psz, &cch);
                if (SUCCEEDED(hr))
                {
                    hr = _Append(ppszField, psz, cch);
                }
            }
            break;

        default:
            break;
        }
        if (FAILED(hr))
        {
            break;
        }
    }
    return hr;
}

HDPA Feed_Load(const char *pch, UINT cch)
{
    HDPA hdpaItems = NULL;
    IXmlReader *pxr;
    IStream *pstm = SHCreateMemStream((const BYTE *)pch, cch);
    if (pstm)
    {
        // n.b. it doesn't allow a DTD unless somebody asks for that
        if (SUCCEEDED(CreateXmlReader(IID_PPV_ARGS(&pxr), NULL)))
        {
            hdpaItems = DPA_Create(CITEMSGROW);
            if (hdpaItems && (FAILED(pxr->SetInput(pstm)) || FAILED(_ReadItems(pxr, hdpaItems)) ||
                              DPA_GetPtrCount(hdpaItems) == 0))
            {
                Feed_Free(hdpaItems);
                hdpaItems = NULL;
            }
            pxr->Release();
        }
        pstm->Release();
    }
    return hdpaItems;
}
