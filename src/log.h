//---------------------------------------------------------------------------
// Log tab of the More Info pane
//---------------------------------------------------------------------------
#ifndef _LOG_H
#define _LOG_H

#include "cwndproc.h"

//
// Mods and the engine use OutputDebugString.  There can only be one program at a
// time that listens to that, and it slows down everybody who writes something,
// so don't do it for longer than necessary.
//
class CLogCapture
{
public:
    CLogCapture();
    ~CLogCapture();

    // Only collects the lines of one mod.  fEngine is for the ones of the engine
    // as well, they don't say which mod they are about.  Returns an error code,
    // that is ERROR_ALREADY_EXISTS if somebody else is listening.
    LONG Start(LPCTSTR pszId, BOOL fEngine);
    void Stop();
    BOOL IsRunning() const { return _hThread != NULL; }

    // Everything that has arrived since the last time.  Free it with LocalFree.
    // NULL if there is nothing.
    LPTSTR TakeText();

private:
    // What OutputDebugString writes to.  The layout is up to the system.
    typedef struct tagDEBUGBUFFER
    {
        DWORD   dwProcess;
        char    szText[4096 - sizeof(DWORD)];
    } DEBUGBUFFER;

    typedef struct tagCHANNEL
    {
        HANDLE  hevReady;           // the buffer is free
        HANDLE  hevData;            // there is something in it
        HANDLE  hmap;
        const DEBUGBUFFER *pdb;
    } CHANNEL;

    // One for the programs of the user, and one for services
    enum { CHANNEL_MAX = 2 };

    static LONG _Open(CHANNEL *pch, LPCTSTR pszNamespace);
    static void _Close(CHANNEL *pch);
    static DWORD WINAPI s_ThreadProc(LPVOID pv);
    void _Listen();
    void _OnData(const DEBUGBUFFER *pdb);
    LPCTSTR _FindMessage(LPCTSTR pszLine);
    void _FindProcess(DWORD dwProcess);
    void _AddText(LPCTSTR psz);

    CHANNEL     _rgch[CHANNEL_MAX];
    HANDLE      _hThread;
    HANDLE      _hevStop;
    TCHAR       _szId[256];
    BOOL        _fEngine;

    // Only for the thread
    DWORD       _dwProcess;         // the last one, they tend to come in a row
    TCHAR       _szProcess[80];

    // For both threads
    CRITICAL_SECTION _cs;
    LPTSTR      _pszText;           // CCH_MAXPENDING, NULL if there is nothing
    int         _cch;
    int         _cLost;             // messages that didn't fit anymore
};

class CLogPage : public CImpDlgProc
{
public:
    CLogPage();

    // iLogging is the value of ADV_LOGGING.  The log only starts over if this is
    // another mod than before.
    void SetMod(LPCTSTR pszId, int iLogging);

protected:
    // *** CImpDlgProc override ***
    INT_PTR v_DlgProc(HWND hwnd, UINT uMsg, WPARAM wParam, LPARAM lParam);

    void _Layout();
    void _OnTimer();
    void _Flush();
    void _Append(LPCTSTR psz);
    void _SetState(UINT ids);

    CLogCapture _capture;
    TCHAR       _szId[256];
    int         _iLogging;
    UINT        _idsState;          // the text at the bottom
};

#endif  // _LOG_H
