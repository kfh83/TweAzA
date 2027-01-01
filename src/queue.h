//
//  The queue of mods to install, and the ones that are done.
//
//  Adding something to the queue doesn't start it.  The items that have been
//  started always come first, followed by the ones that have not:
//
//      0                       in progress
//      1 .. _cStarted - 1      waiting for their turn
//      _cStarted ..            not started
//
//  Items can be moved around inside of the last two groups.
//
//  Everybody who changes the queue does it through g_queue.  The frame gets
//  FM_QUEUECHANGED after every change, and tells the views about it.
//
#ifndef _QUEUE_H
#define _QUEUE_H

#include "mod.h"

#define FM_QUEUECHANGED     (WM_APP + 2)
#define FM_QUEUEPROGRESS    (WM_APP + 3)    // only iPercent of the first item

// After the last FM_QUEUECHANGED, when everything that has been started is done.  Not
// when the user has stopped it.  wParam = how many have worked, lParam = how many
// have failed.
#define FM_QUEUEDONE        (WM_APP + 16)

typedef struct tagQUEUEITEM
{
    const MODINFO *pmod;
    int     iPercent;
    BOOL    fChecked;               // Start includes this one
    UINT    idsError;               // only for finished items, 0 if it has worked
    LPTSTR  pszDetails;             // ditto, from the compiler.  May be NULL.
} QUEUEITEM;

class CQueue
{
public:
    CQueue();

    BOOL Initialize();
    void Terminate();
    void SetNotify(HWND hwndNotify) { _hwndNotify = hwndNotify; }

    // *** Queued items ***
    int GetCount() const { return DPA_GetPtrCount(_hdpaItems); }
    const QUEUEITEM *GetItem(int iItem) const { return (const QUEUEITEM *)DPA_GetPtr(_hdpaItems, iItem); }
    UINT GetStateString(int iItem) const;
    int Find(const MODINFO *pmod) const;
    BOOL Add(const MODINFO *pmod, BOOL fStart);
    void Remove(int iItem);
    BOOL CanMove(int iItem, int dItem) const;
    void Move(int iItem, int dItem);
    void SetChecked(int iItem, BOOL fChecked);

    // *** Started items ***
    int GetStartedCount() const { return _cStarted; }
    BOOL CanStart() const;
    void Start();
    void Stop();
    void SetProgress(int iPercent);
    void FinishCurrent(UINT idsError, LPTSTR pszDetails);

    // *** Finished items ***
    int GetFinishedCount() const { return DPA_GetPtrCount(_hdpaFinished); }
    const QUEUEITEM *GetFinishedItem(int iItem) const { return (const QUEUEITEM *)DPA_GetPtr(_hdpaFinished, iItem); }
    BOOL CanRetry(int iItem) const;
    void Retry(int iItem);
    void ClearFinished();

protected:
    BOOL _Append(const MODINFO *pmod);
    static void _FreeItem(QUEUEITEM *pqi);
    static void _DeleteAll(HDPA hdpa);
    void _MoveItem(int iFrom, int iTo);
    void _StartItem(int iItem);
    void _Notify(UINT uMsg, WPARAM wParam = 0, LPARAM lParam = 0);

    HDPA        _hdpaItems;         // QUEUEITEM *, in the order they will run
    HDPA        _hdpaFinished;      // QUEUEITEM *, oldest first
    int         _cStarted;
    int         _cWorked;           // since the queue has been started
    int         _cFailed;           // ditto
    HWND        _hwndNotify;
};

extern CQueue g_queue;

#endif  // _QUEUE_H
