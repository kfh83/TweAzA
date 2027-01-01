#include "precomp.h"
#include "tray.h"
#include "resource.h"
#include "skin.h"
#include "util.h"

#define ID_TRAYICON         1

// NO Localize
static const TCHAR c_szHideIcon[] = TEXT("HideTrayIcon");
static const TCHAR c_szTipShown[] = TEXT("TrayTipShown");

BOOL Tray_IsEnabled()
{
    return !UserOption_Read(c_szHideIcon, FALSE);
}

LONG Tray_Enable(BOOL fEnable)
{
    return UserOption_Write(c_szHideIcon, !fEnable);
}

CTrayIcon::CTrayIcon() : _hwnd(NULL), _uMsg(0), _uTaskbarCreated(0), _hicon(NULL), _fVisible(FALSE)
{
}

void CTrayIcon::Create(HWND hwnd, UINT uMsg)
{
    _hwnd = hwnd;
    _uMsg = uMsg;
    _uTaskbarCreated = RegisterWindowMessage(TEXT("TaskbarCreated"));
    UpdateIcon();

    // The taskbar is not running as an administrator, but we may be
    ChangeWindowMessageFilterEx(hwnd, _uTaskbarCreated, MSGFLT_ALLOW, NULL);
    ChangeWindowMessageFilterEx(hwnd, _uMsg, MSGFLT_ALLOW, NULL);
    Update();
}

void CTrayIcon::Destroy()
{
    if (_fVisible)
    {
        NOTIFYICONDATA nid;
        _InitData(&nid);
        Shell_NotifyIcon(NIM_DELETE, &nid);
        _fVisible = FALSE;
    }
    if (_hicon)
    {
        DestroyIcon(_hicon);
        _hicon = NULL;
    }
}

void CTrayIcon::_InitData(NOTIFYICONDATA *pnid)
{
    ZeroMemory(pnid, sizeof(*pnid));
    pnid->cbSize = sizeof(*pnid);
    pnid->hWnd   = _hwnd;
    pnid->uID    = ID_TRAYICON;
}

void CTrayIcon::UpdateIcon()
{
    HICON hicon;
    if (SUCCEEDED(Skin_LoadIcon(NULL, IDI_MAINAPP, GetSystemMetrics(SM_CXSMICON), &hicon)))
    {
        if (_fVisible)
        {
            NOTIFYICONDATA nid;
            _InitData(&nid);
            nid.uFlags = NIF_ICON;
            nid.hIcon  = hicon;
            Shell_NotifyIcon(NIM_MODIFY, &nid);
        }
        if (_hicon)
        {
            DestroyIcon(_hicon);
        }
        _hicon = hicon;
    }
}

void CTrayIcon::Update()
{
    BOOL fEnabled = Tray_IsEnabled();
    if (fEnabled == _fVisible)
    {
        return;
    }

    NOTIFYICONDATA nid;
    _InitData(&nid);
    if (fEnabled)
    {
        nid.uFlags           = NIF_MESSAGE | NIF_ICON | NIF_TIP;
        nid.uCallbackMessage = _uMsg;
        nid.hIcon            = _hicon;
        LoadString(g_hinst, IDS_TRAYTIP, nid.szTip, ARRAYSIZE(nid.szTip));
        _fVisible = Shell_NotifyIcon(NIM_ADD, &nid);

        // For WM_CONTEXTMENU, and for the keyboard
        nid.uVersion = NOTIFYICON_VERSION;
        Shell_NotifyIcon(NIM_SETVERSION, &nid);
    }
    else
    {
        Shell_NotifyIcon(NIM_DELETE, &nid);
        _fVisible = FALSE;
    }
}

void CTrayIcon::ShowTip(LPCTSTR pszText)
{
    if (_fVisible)
    {
        NOTIFYICONDATA nid;
        _InitData(&nid);
        nid.uFlags      = NIF_INFO;
        nid.dwInfoFlags = NIIF_INFO;
        LoadString(g_hinst, IDS_APPTITLE, nid.szInfoTitle, ARRAYSIZE(nid.szInfoTitle));
        StrCpyN(nid.szInfo, pszText, ARRAYSIZE(nid.szInfo));
        Shell_NotifyIcon(NIM_MODIFY, &nid);
    }
}

void CTrayIcon::ShowFirstTip()
{
    if (!UserOption_Read(c_szTipShown, FALSE))
    {
        TCHAR szText[256];
        LoadString(g_hinst, IDS_TRAYFIRSTTIP, szText, ARRAYSIZE(szText));
        ShowTip(szText);
        UserOption_Write(c_szTipShown, TRUE);
    }
}

BOOL CTrayIcon::OnMessage(UINT uMsg)
{
    if (!_uTaskbarCreated || uMsg != _uTaskbarCreated)
    {
        return FALSE;
    }

    // It also says so when the size of everything has changed.  The icon is still
    // there in that case, and adding it again would fail.
    NOTIFYICONDATA nid;
    _InitData(&nid);
    Shell_NotifyIcon(NIM_DELETE, &nid);
    _fVisible = FALSE;
    Update();
    return TRUE;
}
