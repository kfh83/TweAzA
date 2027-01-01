//---------------------------------------------------------------------------
// The readme of a mod or the news, in an Internet Explorer control
//---------------------------------------------------------------------------
#ifndef _README_H
#define _README_H

#include "cwndproc.h"

class CHtml;

//
// The control is only created once somebody gets to see the page, because that
// takes longer than everything else in the frame together.
//
class CReadme : public CImpWndProc,
                public IOleClientSite,
                public IOleInPlaceSite,
                public IOleInPlaceFrame,
                public IDocHostUIHandler,
                public IDispatch
{
public:
    CReadme();

    BOOL Create(HWND hwndParent);

    // Shows some Markdown or what goes into the body of a page, or one of our
    // strings.  The first two have to stay around.
    void SetMarkdown(const char *pch, UINT cch) { _SetPage(pch, cch, FALSE, 0); }
    void SetHtml(const char *pch, UINT cch) { _SetPage(pch, cch, TRUE, 0); }
    void SetMessage(UINT ids) { _SetPage(NULL, 0, FALSE, ids); }

    // For the message loop.  TRUE if it was a key for the browser.
    static BOOL IsBrowserMessage(MSG *pmsg);

    // IOleWindow has one with the same name
    using CImpWndProc::GetWindow;

    // *** IUnknown methods ***
    STDMETHODIMP QueryInterface(REFIID riid, void **ppv);
    STDMETHODIMP_(ULONG) AddRef();
    STDMETHODIMP_(ULONG) Release();

    // *** IOleClientSite methods ***
    STDMETHODIMP SaveObject() { return E_NOTIMPL; }
    STDMETHODIMP GetMoniker(DWORD, DWORD, IMoniker **ppmk);
    STDMETHODIMP GetContainer(IOleContainer **ppContainer);
    STDMETHODIMP ShowObject() { return S_OK; }
    STDMETHODIMP OnShowWindow(BOOL) { return S_OK; }
    STDMETHODIMP RequestNewObjectLayout() { return E_NOTIMPL; }

    // *** IOleWindow methods ***
    STDMETHODIMP GetWindow(HWND *phwnd);
    STDMETHODIMP ContextSensitiveHelp(BOOL) { return E_NOTIMPL; }

    // *** IOleInPlaceSite methods ***
    STDMETHODIMP CanInPlaceActivate() { return S_OK; }
    STDMETHODIMP OnInPlaceActivate() { return S_OK; }
    STDMETHODIMP OnUIActivate();
    STDMETHODIMP GetWindowContext(IOleInPlaceFrame **ppFrame, IOleInPlaceUIWindow **ppDoc,
                                  LPRECT prcPos, LPRECT prcClip, LPOLEINPLACEFRAMEINFO pfi);
    STDMETHODIMP Scroll(SIZE) { return E_NOTIMPL; }
    STDMETHODIMP OnUIDeactivate(BOOL);
    STDMETHODIMP OnInPlaceDeactivate() { return S_OK; }
    STDMETHODIMP DiscardUndoState() { return E_NOTIMPL; }
    STDMETHODIMP DeactivateAndUndo() { return E_NOTIMPL; }
    STDMETHODIMP OnPosRectChange(LPCRECT) { return S_OK; }

    // *** IOleInPlaceUIWindow methods ***
    STDMETHODIMP GetBorder(LPRECT) { return INPLACE_E_NOTOOLSPACE; }
    STDMETHODIMP RequestBorderSpace(LPCBORDERWIDTHS) { return INPLACE_E_NOTOOLSPACE; }
    STDMETHODIMP SetBorderSpace(LPCBORDERWIDTHS) { return S_OK; }
    STDMETHODIMP SetActiveObject(IOleInPlaceActiveObject *, LPCOLESTR) { return S_OK; }

    // *** IOleInPlaceFrame methods ***
    STDMETHODIMP InsertMenus(HMENU, LPOLEMENUGROUPWIDTHS) { return E_NOTIMPL; }
    STDMETHODIMP SetMenu(HMENU, HOLEMENU, HWND) { return S_OK; }
    STDMETHODIMP RemoveMenus(HMENU) { return E_NOTIMPL; }
    STDMETHODIMP SetStatusText(LPCOLESTR) { return S_OK; }
    STDMETHODIMP EnableModeless(BOOL) { return S_OK; }      // IDocHostUIHandler has it too
    STDMETHODIMP TranslateAccelerator(LPMSG, WORD) { return S_FALSE; }

    // *** IDocHostUIHandler methods ***
    STDMETHODIMP ShowContextMenu(DWORD dwID, POINT *ppt, IUnknown *pcmdt, IDispatch *pdisp);
    STDMETHODIMP GetHostInfo(DOCHOSTUIINFO *pInfo);
    STDMETHODIMP ShowUI(DWORD, IOleInPlaceActiveObject *, IOleCommandTarget *,
                        IOleInPlaceFrame *, IOleInPlaceUIWindow *) { return S_FALSE; }
    STDMETHODIMP HideUI() { return S_OK; }
    STDMETHODIMP UpdateUI() { return S_OK; }
    STDMETHODIMP OnDocWindowActivate(BOOL) { return S_OK; }
    STDMETHODIMP OnFrameWindowActivate(BOOL) { return S_OK; }
    STDMETHODIMP ResizeBorder(LPCRECT, IOleInPlaceUIWindow *, BOOL) { return S_OK; }
    STDMETHODIMP TranslateAccelerator(LPMSG, const GUID *, DWORD) { return S_FALSE; }
    STDMETHODIMP GetOptionKeyPath(LPOLESTR *ppszKey, DWORD);
    STDMETHODIMP GetDropTarget(IDropTarget *, IDropTarget **) { return E_NOTIMPL; }
    STDMETHODIMP GetExternal(IDispatch **ppdisp);
    STDMETHODIMP TranslateUrl(DWORD, LPWSTR, LPWSTR *ppszOut);
    STDMETHODIMP FilterDataObject(IDataObject *, IDataObject **ppdoRet);

    // *** IDispatch methods ***
    STDMETHODIMP GetTypeInfoCount(UINT *pctinfo);
    STDMETHODIMP GetTypeInfo(UINT, LCID, ITypeInfo **ppti);
    STDMETHODIMP GetIDsOfNames(REFIID, LPOLESTR *, UINT, LCID, DISPID *) { return E_NOTIMPL; }
    STDMETHODIMP Invoke(DISPID dispid, REFIID riid, LCID lcid, WORD wFlags, DISPPARAMS *pdp,
                        VARIANT *pvarResult, EXCEPINFO *pei, UINT *puArgErr);

protected:
    // *** CImpWndProc override ***
    LRESULT v_WndProc(HWND hwnd, UINT uMsg, WPARAM wParam, LPARAM lParam);

    // The user has clicked a link.  Return FALSE to have the browser of the user open
    // it.  n.b. we are in the middle of an event from the control.
    virtual BOOL v_OnLink(LPCWSTR) { return FALSE; }

    void _OnPaint();
    HRESULT _CreateBrowser();
    void _DestroyBrowser();
    void _SetPage(const char *pch, UINT cch, BOOL fHtml, UINT idsMessage);
    void _Refresh();
    void _LoadPage();
    void _DeactivateIfUnfocused();
    void _AddStyles(CHtml *phtml);
    void _AddSkinStyles(CHtml *phtml);
    void _OpenLink(LPCWSTR pszUrl);

    static CReadme *s_prmActive;            // the one with the focus

    const char      *_pch;                  // NULL for a message
    UINT            _cch;
    BOOL            _fHtml;                 // not Markdown
    UINT            _idsMessage;
    IWebBrowser2    *_pwb;                  // NULL until the page has been visible
    IConnectionPoint *_pcp;
    DWORD           _dwCookie;
    BOOL            _fFailed;               // there is no Internet Explorer
    BOOL            _fReady;                // about:blank is there
    BOOL            _fDirty;                // the browser doesn't show it yet
};

#endif  // _README_H
