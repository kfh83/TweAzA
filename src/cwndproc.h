//---------------------------------------------------------------------------
// Base classes that route window and dialog messages to C++ objects
//---------------------------------------------------------------------------
#ifndef _CWNDPROC_H
#define _CWNDPROC_H

//
// Unlike the shell's CImpWndProc there is no refcount here.  Every window
// object is a member of the object that owns its parent window, so the object
// always outlives the HWND.
//
class CImpWndProc
{
public:
    HWND GetWindow() const { return _hwnd; }

protected:
    CImpWndProc() : _hwnd(NULL) { }
    virtual ~CImpWndProc() { }

    virtual LRESULT v_WndProc(HWND hwnd, UINT uMsg, WPARAM wParam, LPARAM lParam) PURE;

    HWND _CreateWindow(LPCTSTR pszClass, LPCTSTR pszTitle, UINT uClassStyle,
                       DWORD dwStyle, DWORD dwExStyle, int cx, int cy,
                       HWND hwndParent, HMENU hmenu);

    HWND        _hwnd;

private:
    static LRESULT CALLBACK s_WndProc(HWND hwnd, UINT uMsg, WPARAM wParam, LPARAM lParam);
};

class CImpDlgProc
{
public:
    HWND GetWindow() const { return _hwnd; }
    BOOL Create(HWND hwndParent, UINT idd);

    // Returns what v_DlgProc has passed to EndDialog
    INT_PTR DoModal(HWND hwndOwner, UINT idd);

    // Fills in *ppsp, to use this as a page of a property sheet
    void GetPropSheetPage(PROPSHEETPAGE *ppsp, UINT idd);

protected:
    CImpDlgProc() : _hwnd(NULL) { }
    virtual ~CImpDlgProc() { }

    virtual INT_PTR v_DlgProc(HWND hwnd, UINT uMsg, WPARAM wParam, LPARAM lParam) PURE;

    // Dialog units to pixels
    int _MapX(int dlu) const;
    int _MapY(int dlu) const;

    HWND        _hwnd;

private:
    static INT_PTR CALLBACK s_DlgProc(HWND hwnd, UINT uMsg, WPARAM wParam, LPARAM lParam);
    static INT_PTR CALLBACK s_PageProc(HWND hwnd, UINT uMsg, WPARAM wParam, LPARAM lParam);
};

#endif  // _CWNDPROC_H
