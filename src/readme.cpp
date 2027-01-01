#include "precomp.h"
#include "html.h"
#include "readme.h"
#include "resource.h"
#include "skinart.h"
#include "util.h"

// Posted to ourselves when there is something to see
#define RWM_CREATEBROWSER   (WM_APP + 1)

const TCHAR c_szReadmeClass[] = TEXT("TweAzAReadme");

CReadme *CReadme::s_prmActive = NULL;

CReadme::CReadme() : _pch(NULL), _cch(0), _fHtml(FALSE), _idsMessage(0), _pwb(NULL), _pcp(NULL), _dwCookie(0),
                     _fFailed(FALSE), _fReady(FALSE), _fDirty(FALSE)
{
}

BOOL CReadme::Create(HWND hwndParent)
{
    return _CreateWindow(c_szReadmeClass, NULL, 0,
                         WS_CHILD | WS_TABSTOP | WS_CLIPCHILDREN | WS_CLIPSIBLINGS,
                         0, 0, 0, hwndParent, NULL) != NULL;
}

void CReadme::_SetPage(const char *pch, UINT cch, BOOL fHtml, UINT idsMessage)
{
    if (pch != _pch || idsMessage != _idsMessage)
    {
        _pch = pch;
        _cch = cch;
        _fHtml = fHtml;
        _idsMessage = idsMessage;
        _Refresh();
    }
}

// Loads the page again, now or when somebody gets to see it
void CReadme::_Refresh()
{
    _fDirty = TRUE;
    if (!_pwb)
    {
        InvalidateRect(_hwnd, NULL, TRUE);      // see _OnPaint
    }
    else if (GetWindowStyle(_hwnd) & WS_VISIBLE)
    {
        _LoadPage();
    }
}

//****************************************************************************
//
//  Page
//

// Everything is relative to the font and the colors of the user
void CReadme::_AddStyles(CHtml *phtml)
{
    LOGFONT lf = { 0 };
    GetObject(g_hfontUI, sizeof(lf), &lf);

    // n.b. the browser does the scaling from 96 DPI
    char szSize[16];
    wnsprintfA(szSize, ARRAYSIZE(szSize), "%dpx ", MulDiv(abs(lf.lfHeight), 96, ScaleX(96)));

    phtml->Add("<style>body{margin:8px 10px;color:windowtext;background:window;font:");
    phtml->Add(szSize);
    phtml->Add("'");
    phtml->AddText(lf.lfFaceName);
    phtml->Add("',sans-serif;line-height:1.4;word-wrap:break-word}"
               "h1{font-size:1.5em}h2{font-size:1.25em}h3,h4,h5,h6{font-size:1.1em}"
               "h1,h2,h3,h4,h5,h6{margin:1em 0 .4em}"
               "p,ul,ol,pre,blockquote,table{margin:.5em 0}"
               "ul,ol{padding-left:2em}li>p{margin:.2em 0}"
               "a[href]{color:-ms-hotlight}"
               "img{max-width:100%;border:0}"
               // A percentage doesn't work in a table.  This is enough for two
               // screenshots next to each other.
               "th img,td img{max-width:40vw}"
               "code{font-family:Consolas,'Courier New',monospace;font-size:1em}"
               "pre{padding:6px;overflow:auto;border:1px solid threedshadow}"
               "blockquote{padding-left:8px;border-left:3px solid threedshadow}"
               "table{border-collapse:collapse}"
               "th,td{padding:3px 6px;border:1px solid threedshadow}"
               "hr{height:0;border:0;border-top:1px solid threedshadow}"
               "body>:first-child{margin-top:0}"
               "</style>");
    _AddSkinStyles(phtml);
}

// The colors of the skin.  Without it the browser knows the ones of the system.
// n.b. the news have their own styles in the page, which come after these.  The html in
// front of everything is what makes ours win.
void CReadme::_AddSkinStyles(CHtml *phtml)
{
    static const struct
    {
        int     iColor;             // SKC_*
        LPCSTR  pszFormat;
    } c_rgStyles[] =
    {
        { SKC_LIST,     "html body{background:#%02x%02x%02x}" },
        { SKC_LIST,     "html .c:after{background:linear-gradient(transparent,#%02x%02x%02x)}" },
        { SKC_LISTTEXT, "html body,html .c h1,html .c h2,html .c h3,html .c h4,html .c h5,html .c h6"
                        "{color:#%02x%02x%02x}" },
        { SKC_LISTGRAY, "html .d{color:#%02x%02x%02x}" },
        { SKC_LINK,     "html a[href]{color:#%02x%02x%02x}" },
        { SKC_BORDER,   "html pre,html blockquote,html th,html td,html hr,html .i"
                        "{border-color:#%02x%02x%02x}" },
    };

    phtml->Add("<style>");
    for (int i = 0; i < ARRAYSIZE(c_rgStyles); i++)
    {
        if (g_skin.IsColorSet(c_rgStyles[i].iColor))
        {
            char szStyle[200];
            COLORREF clr = g_skin.GetColor(c_rgStyles[i].iColor);
            wnsprintfA(szStyle, ARRAYSIZE(szStyle), c_rgStyles[i].pszFormat,
                       GetRValue(clr), GetGValue(clr), GetBValue(clr));
            phtml->Add(szStyle);
        }
    }
    phtml->Add("</style>");
}

void CReadme::_LoadPage()
{
    if (!_fReady || (!_pch && !_idsMessage))
    {
        return;     // _fDirty is still set, DocumentComplete comes back here
    }
    _fDirty = FALSE;

    // n.b. X-UA-Compatible has to come before the styles.  Without it we would
    // get the same page as in Internet Explorer 7.
    CHtml html;
    html.Add("<!DOCTYPE html><html><head><meta charset=\"utf-8\">"
             "<meta http-equiv=\"X-UA-Compatible\" content=\"IE=edge\">");
    _AddStyles(&html);
    html.Add("</head><body>");

    if (_pch && _fHtml)
    {
        html.AddRaw(_pch, _cch);
    }
    else if (_pch)
    {
        html.AddMarkdown(_pch, _cch);
    }
    else
    {
        TCHAR szText[256];
        LoadString(g_hinst, _idsMessage, szText, ARRAYSIZE(szText));
        html.Add("<p>");
        html.AddText(szText);
        html.Add("</p>");
    }
    html.Add("</body></html>");

    IDispatch *pdisp = NULL;
    if (html.IsValid() && SUCCEEDED(_pwb->get_Document(&pdisp)) && pdisp)
    {
        IPersistStreamInit *ppsi;
        if (SUCCEEDED(pdisp->QueryInterface(IID_PPV_ARGS(&ppsi))))
        {
            IStream *pstm = SHCreateMemStream(html.GetData(), html.GetLength());
            if (pstm)
            {
                _DeactivateIfUnfocused();
                ppsi->InitNew();
                ppsi->Load(pstm);
                pstm->Release();
            }
            ppsi->Release();
        }
        pdisp->Release();
    }
}

// Only web pages, and those go to the browser of the user
void CReadme::_OpenLink(LPCWSTR pszUrl)
{
    if (!v_OnLink(pszUrl) &&
        (StrCmpNIW(pszUrl, L"https://", 8) == 0 || StrCmpNIW(pszUrl, L"http://", 7) == 0))
    {
        ShellExecuteW(GetAncestor(_hwnd, GA_ROOT), NULL, pszUrl, NULL, NULL, SW_SHOWNORMAL);
    }
}

//****************************************************************************
//
//  Browser
//

HRESULT CReadme::_CreateBrowser()
{
    HRESULT hr = CoCreateInstance(CLSID_WebBrowser, NULL, CLSCTX_INPROC_SERVER,
                                  IID_PPV_ARGS(&_pwb));
    if (SUCCEEDED(hr))
    {
        IOleObject *pole;
        hr = _pwb->QueryInterface(IID_PPV_ARGS(&pole));
        if (SUCCEEDED(hr))
        {
            RECT rc;
            GetClientRect(_hwnd, &rc);

            hr = pole->SetClientSite(this);
            if (SUCCEEDED(hr))
            {
                hr = pole->DoVerb(OLEIVERB_INPLACEACTIVATE, NULL, this, 0, _hwnd, &rc);
            }
            pole->Release();
        }
    }

    if (SUCCEEDED(hr))
    {
        hr = ConnectToConnectionPoint(static_cast<IDispatch *>(this), DIID_DWebBrowserEvents2,
                                      TRUE, _pwb, &_dwCookie, &_pcp);
    }

    if (SUCCEEDED(hr))
    {
        // O.w. files that are dropped on it replace the page
        _pwb->put_RegisterAsDropTarget(VARIANT_FALSE);
        _pwb->put_Silent(VARIANT_TRUE);

        // There has to be a document before anything can be loaded into it
        VARIANT varEmpty;
        VariantInit(&varEmpty);
        BSTR bstrUrl = SysAllocString(L"about:blank");
        hr = bstrUrl ? _pwb->Navigate(bstrUrl, &varEmpty, &varEmpty, &varEmpty, &varEmpty) :
                       E_OUTOFMEMORY;
        SysFreeString(bstrUrl);
    }

    if (FAILED(hr))
    {
        _DestroyBrowser();
    }
    return hr;
}

void CReadme::_DestroyBrowser()
{
    if (s_prmActive == this)
    {
        s_prmActive = NULL;
    }

    if (_pcp)
    {
        _pcp->Unadvise(_dwCookie);
        _pcp->Release();
        _pcp = NULL;
    }

    if (_pwb)
    {
        IOleObject *pole;
        if (SUCCEEDED(_pwb->QueryInterface(IID_PPV_ARGS(&pole))))
        {
            pole->Close(OLECLOSE_NOSAVE);
            pole->SetClientSite(NULL);
            pole->Release();
        }
        _pwb->Release();
        _pwb = NULL;
    }
    _fReady = FALSE;
}

// Once it has had the focus, the browser takes it back for every new page.  That
// would be in the middle of going through the list with the arrow keys.
void CReadme::_DeactivateIfUnfocused()
{
    IOleInPlaceObject *pipo;
    if (s_prmActive == this && !IsChild(_hwnd, GetFocus()) &&
        SUCCEEDED(_pwb->QueryInterface(IID_PPV_ARGS(&pipo))))
    {
        pipo->UIDeactivate();
        pipo->Release();
    }
}

//***   CReadme::IsBrowserMessage
// NOTES
//  IsDialogMessage would take the arrow keys, so the ones for scrolling have to
//  go to the browser before that.  We don't give it any of its other shortcuts,
//  like F5 for an empty page or CTRL+N for a new window.
BOOL CReadme::IsBrowserMessage(MSG *pmsg)
{
    if (!s_prmActive || pmsg->message != WM_KEYDOWN || !IsChild(s_prmActive->_hwnd, pmsg->hwnd))
    {
        return FALSE;
    }

    BOOL fControl = GetKeyState(VK_CONTROL) < 0;
    switch (pmsg->wParam)
    {
    case VK_UP:
    case VK_DOWN:
    case VK_LEFT:
    case VK_RIGHT:
    case VK_PRIOR:
    case VK_NEXT:
    case VK_HOME:
    case VK_END:
        break;

    case 'A':
    case 'C':
    case VK_INSERT:
        if (!fControl)
        {
            return FALSE;
        }
        break;

    default:
        return FALSE;
    }

    BOOL fHandled = FALSE;
    IOleInPlaceActiveObject *pao;
    if (SUCCEEDED(s_prmActive->_pwb->QueryInterface(IID_PPV_ARGS(&pao))))
    {
        fHandled = (pao->TranslateAccelerator(pmsg) == S_OK);
        pao->Release();
    }

    if (!fHandled)
    {
        TranslateMessage(pmsg);
        DispatchMessage(pmsg);
    }
    return TRUE;
}

void CReadme::_OnPaint()
{
    PAINTSTRUCT ps;
    HDC hdc = BeginPaint(_hwnd, &ps);
    if (hdc)
    {
        RECT rc;
        GetClientRect(_hwnd, &rc);
        FillRect(hdc, &rc, g_skin.GetBrush(SKC_LIST));

        if (_fFailed)
        {
            TCHAR szText[128];
            LoadString(g_hinst, IDS_NOBROWSER, szText, ARRAYSIZE(szText));

            InflateRect(&rc, -ScaleX(10), -ScaleX(8));
            HFONT hfontOld = SelectFont(hdc, g_hfontUI);
            SetTextColor(hdc, g_skin.GetColor(SKC_LISTTEXT));
            SetBkMode(hdc, TRANSPARENT);
            DrawText(hdc, szText, -1, &rc, DT_LEFT | DT_TOP | DT_WORDBREAK | DT_NOPREFIX);
            SelectFont(hdc, hfontOld);
        }
        EndPaint(_hwnd, &ps);
    }

    // We only get to paint if we are really visible, and the browser is not
    // there to cover us
    if (!_pwb && !_fFailed)
    {
        PostMessage(_hwnd, RWM_CREATEBROWSER, 0, 0);
    }
}

LRESULT CReadme::v_WndProc(HWND hwnd, UINT uMsg, WPARAM wParam, LPARAM lParam)
{
    switch (uMsg)
    {
    case WM_DESTROY:
        _DestroyBrowser();
        return 0;

    case RWM_CREATEBROWSER:
        if (!_pwb && !_fFailed)
        {
            _fFailed = FAILED(_CreateBrowser());
            if (_fFailed)
            {
                InvalidateRect(hwnd, NULL, TRUE);
            }
        }
        return 0;

    case WM_SHOWWINDOW:
        if (wParam && _fDirty && _pwb)
        {
            _LoadPage();
        }
        return 0;

    case WM_SIZE:
        if (_pwb)
        {
            IOleInPlaceObject *pipo;
            if (SUCCEEDED(_pwb->QueryInterface(IID_PPV_ARGS(&pipo))))
            {
                RECT rc;
                GetClientRect(hwnd, &rc);
                pipo->SetObjectRects(&rc, &rc);
                pipo->Release();
            }
        }
        return 0;

    case WM_SETFOCUS:
        if (_pwb)
        {
            IOleObject *pole;
            if (SUCCEEDED(_pwb->QueryInterface(IID_PPV_ARGS(&pole))))
            {
                RECT rc;
                GetClientRect(hwnd, &rc);
                pole->DoVerb(OLEIVERB_UIACTIVATE, NULL, this, 0, hwnd, &rc);
                pole->Release();
            }
        }
        return 0;

    case WM_SETTINGCHANGE:
        _Refresh();     // the font may be a different one
        return 0;

    case WM_SYSCOLORCHANGE:
        // The system colors change by themselves, but not the ones of the skin.
        // n.b. that may be the one that is gone now
        _Refresh();
        return 0;

    case WM_ERASEBKGND:
        return 1;

    case WM_PAINT:
        _OnPaint();
        return 0;

    default:
        break;
    }

    return DefWindowProc(hwnd, uMsg, wParam, lParam);
}

//****************************************************************************
//
//  COM
//

// *** IUnknown methods ***

STDMETHODIMP CReadme::QueryInterface(REFIID riid, void **ppv)
{
    static const QITAB qit[] =
    {
        QITABENT(CReadme, IOleClientSite),
        QITABENT(CReadme, IOleInPlaceSite),
        QITABENTMULTI(CReadme, IOleWindow, IOleInPlaceSite),
        QITABENT(CReadme, IOleInPlaceFrame),
        QITABENTMULTI(CReadme, IOleInPlaceUIWindow, IOleInPlaceFrame),
        QITABENT(CReadme, IDocHostUIHandler),
        QITABENT(CReadme, IDispatch),
        QITABENTMULTI2(CReadme, DIID_DWebBrowserEvents2, IDispatch),
        { 0 },
    };
    return QISearch(this, qit, riid, ppv);
}

// There is no refcount.  We are a member of the object that owns our parent
// window, and _DestroyBrowser has the browser let go of us before that.
STDMETHODIMP_(ULONG) CReadme::AddRef()
{
    return 2;
}

STDMETHODIMP_(ULONG) CReadme::Release()
{
    return 1;
}

// *** IOleClientSite methods ***

STDMETHODIMP CReadme::GetMoniker(DWORD, DWORD, IMoniker **ppmk)
{
    *ppmk = NULL;
    return E_NOTIMPL;
}

STDMETHODIMP CReadme::GetContainer(IOleContainer **ppContainer)
{
    *ppContainer = NULL;
    return E_NOINTERFACE;
}

// *** IOleWindow methods ***

STDMETHODIMP CReadme::GetWindow(HWND *phwnd)
{
    *phwnd = _hwnd;
    return S_OK;
}

// *** IOleInPlaceSite methods ***

STDMETHODIMP CReadme::OnUIActivate()
{
    s_prmActive = this;
    return S_OK;
}

STDMETHODIMP CReadme::OnUIDeactivate(BOOL)
{
    if (s_prmActive == this)
    {
        s_prmActive = NULL;
    }
    return S_OK;
}

STDMETHODIMP CReadme::GetWindowContext(IOleInPlaceFrame **ppFrame, IOleInPlaceUIWindow **ppDoc,
                                       LPRECT prcPos, LPRECT prcClip, LPOLEINPLACEFRAMEINFO pfi)
{
    *ppFrame = this;
    AddRef();
    *ppDoc = NULL;
    GetClientRect(_hwnd, prcPos);
    *prcClip = *prcPos;

    pfi->fMDIApp       = FALSE;
    pfi->hwndFrame     = GetAncestor(_hwnd, GA_ROOT);
    pfi->haccel        = NULL;
    pfi->cAccelEntries = 0;
    return S_OK;
}

// *** IDocHostUIHandler methods ***

STDMETHODIMP CReadme::ShowContextMenu(DWORD dwID, POINT *, IUnknown *, IDispatch *)
{
    // Only the one for selected text has something that makes sense here
    return (dwID == CONTEXT_MENU_TEXTSELECT) ? S_FALSE : S_OK;
}

STDMETHODIMP CReadme::GetHostInfo(DOCHOSTUIINFO *pInfo)
{
    pInfo->dwFlags = DOCHOSTUIFLAG_NO3DBORDER | DOCHOSTUIFLAG_THEME | DOCHOSTUIFLAG_DPI_AWARE |
                     DOCHOSTUIFLAG_DISABLE_HELP_MENU;
    pInfo->dwDoubleClick = DOCHOSTUIDBLCLK_DEFAULT;
    return S_OK;
}

STDMETHODIMP CReadme::GetOptionKeyPath(LPOLESTR *ppszKey, DWORD)
{
    *ppszKey = NULL;
    return S_FALSE;
}

STDMETHODIMP CReadme::GetExternal(IDispatch **ppdisp)
{
    *ppdisp = NULL;
    return E_NOTIMPL;
}

STDMETHODIMP CReadme::TranslateUrl(DWORD, LPWSTR, LPWSTR *ppszOut)
{
    *ppszOut = NULL;
    return S_FALSE;
}

STDMETHODIMP CReadme::FilterDataObject(IDataObject *, IDataObject **ppdoRet)
{
    *ppdoRet = NULL;
    return S_FALSE;
}

// *** IDispatch methods ***

STDMETHODIMP CReadme::GetTypeInfoCount(UINT *pctinfo)
{
    *pctinfo = 0;
    return S_OK;
}

STDMETHODIMP CReadme::GetTypeInfo(UINT, LCID, ITypeInfo **ppti)
{
    *ppti = NULL;
    return E_NOTIMPL;
}

//***   CReadme::Invoke
// NOTES
//  This gets the events, and the browser also asks us here for what it may
//  download.  The arguments of the events are in reverse order.
STDMETHODIMP CReadme::Invoke(DISPID dispid, REFIID, LCID, WORD, DISPPARAMS *pdp,
                             VARIANT *pvarResult, EXCEPINFO *, UINT *)
{
    switch (dispid)
    {
    case DISPID_AMBIENT_DLCONTROL:
        // AddMarkdown doesn't let any of these through, but better be safe
        pvarResult->vt   = VT_I4;
        pvarResult->lVal = DLCTL_DLIMAGES | DLCTL_NO_SCRIPTS | DLCTL_NO_JAVA |
                           DLCTL_NO_DLACTIVEXCTLS | DLCTL_NO_RUNACTIVEXCTLS | DLCTL_SILENT;
        return S_OK;

    case DISPID_BEFORENAVIGATE2:
        {
            LPCWSTR pszUrl = pdp->rgvarg[5].pvarVal->bstrVal;
            if (StrCmpNIW(pszUrl, L"about:blank", 11) != 0)
            {
                *pdp->rgvarg[0].pboolVal = VARIANT_TRUE;    // Cancel
                _OpenLink(pszUrl);
            }
        }
        return S_OK;

    case DISPID_NEWWINDOW3:
        // SHIFT+click
        *pdp->rgvarg[3].pboolVal = VARIANT_TRUE;            // Cancel
        _OpenLink(pdp->rgvarg[0].bstrVal);
        return S_OK;

    case DISPID_DOCUMENTCOMPLETE:
        // n.b. we also get this for every page that _LoadPage loads
        if (!_fReady)
        {
            _fReady = TRUE;
            _LoadPage();
            if (GetFocus() == _hwnd)
            {
                // There was nobody to give it to before
                SendMessage(_hwnd, WM_SETFOCUS, 0, 0);
            }
        }
        return S_OK;

    default:
        return DISP_E_MEMBERNOTFOUND;
    }
}
