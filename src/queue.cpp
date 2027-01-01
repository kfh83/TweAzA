#include "precomp.h"
#include "queue.h"
#include "modfile.h"
#include "resource.h"

#define CQUEUEGROW          8

CQueue g_queue;

CQueue::CQueue() : _hdpaItems(NULL), _hdpaFinished(NULL), _cStarted(0), _cWorked(0), _cFailed(0),
                   _hwndNotify(NULL)
{
}

BOOL CQueue::Initialize()
{
    _hdpaItems = DPA_Create(CQUEUEGROW);
    _hdpaFinished = DPA_Create(CQUEUEGROW);
    return _hdpaItems && _hdpaFinished;
}

void CQueue::Terminate()
{
    if (_hdpaItems)
    {
        _DeleteAll(_hdpaItems);
        DPA_Destroy(_hdpaItems);
        _hdpaItems = NULL;
    }

    if (_hdpaFinished)
    {
        _DeleteAll(_hdpaFinished);
        DPA_Destroy(_hdpaFinished);
        _hdpaFinished = NULL;
    }
}

void CQueue::_FreeItem(QUEUEITEM *pqi)
{
    LocalFree(pqi->pszDetails);
    LocalFree(pqi);
}

void CQueue::_DeleteAll(HDPA hdpa)
{
    for (int i = DPA_GetPtrCount(hdpa) - 1; i >= 0; i--)
    {
        _FreeItem((QUEUEITEM *)DPA_DeletePtr(hdpa, i));
    }
}

BOOL CQueue::_Append(const MODINFO *pmod)
{
    QUEUEITEM *pqi = (QUEUEITEM *)LocalAlloc(LPTR, sizeof(*pqi));
    if (pqi)
    {
        pqi->pmod     = pmod;
        pqi->fChecked = TRUE;
        if (DPA_AppendPtr(_hdpaItems, pqi) < 0)
        {
            LocalFree(pqi);
            pqi = NULL;
        }
    }
    return pqi != NULL;
}

void CQueue::_MoveItem(int iFrom, int iTo)
{
    void *pv = DPA_DeletePtr(_hdpaItems, iFrom);

    // n.b. can't fail, the array still has room for the one we just took out
    DPA_InsertPtr(_hdpaItems, iTo, pv);
}

void CQueue::_Notify(UINT uMsg, WPARAM wParam, LPARAM lParam)
{
    if (_hwndNotify)
    {
        SendMessage(_hwndNotify, uMsg, wParam, lParam);
    }
}

// *** Queued items ***

UINT CQueue::GetStateString(int iItem) const
{
    if (iItem >= _cStarted)
    {
        return IDS_STATE_QUEUED;
    }
    if (iItem > 0)
    {
        return IDS_STATE_WAITING;
    }
    return GetItem(iItem)->pmod->pfile ? IDS_STATE_COMPILING : IDS_STATE_INSTALLING;
}

// returns:
//      index of the item for the mod, or -1 if it isn't in the queue
int CQueue::Find(const MODINFO *pmod) const
{
    for (int i = 0; i < GetCount(); i++)
    {
        if (StrCmp(GetItem(i)->pmod->pszId, pmod->pszId) == 0)
        {
            return i;
        }
    }
    return -1;
}

//-----------------------------------------------------------------------------
// DESCRIPTION:  Adds a mod to the queue.  A mod can only be in there once.
//
// PARAMETERS:   1. pmod - the mod
//               2. fStart - TRUE = go right after the items that have been
//                  started, even if the mod is already in the queue.  pmod
//                  replaces that one then, it can be another version.
//
// RETURN:       TRUE if the queue has changed.
//-----------------------------------------------------------------------------
BOOL CQueue::Add(const MODINFO *pmod, BOOL fStart)
{
    BOOL fChanged = FALSE;

    int iItem = Find(pmod);
    if (iItem < 0 && _Append(pmod))
    {
        iItem = GetCount() - 1;
        fChanged = TRUE;
    }

    if (fStart && iItem >= _cStarted)
    {
        ((QUEUEITEM *)DPA_GetPtr(_hdpaItems, iItem))->pmod = pmod;
        _StartItem(iItem);
        fChanged = TRUE;
    }

    if (fChanged)
    {
        _Notify(FM_QUEUECHANGED);
    }
    return fChanged;
}

void CQueue::Remove(int iItem)
{
    QUEUEITEM *pqi = (QUEUEITEM *)DPA_DeletePtr(_hdpaItems, iItem);
    if (pqi)
    {
        _FreeItem(pqi);
        if (iItem < _cStarted)
        {
            _cStarted--;
        }
        _Notify(FM_QUEUECHANGED);
    }
}

BOOL CQueue::CanMove(int iItem, int dItem) const
{
    int iTo = iItem + dItem;

    if (iItem < 0 || iTo < 0 || iItem >= GetCount() || iTo >= GetCount())
    {
        return FALSE;
    }
    if (iItem >= _cStarted)
    {
        return iTo >= _cStarted;
    }

    // Neither the item in progress nor its place are up for grabs
    return iItem > 0 && iTo > 0 && iTo < _cStarted;
}

void CQueue::Move(int iItem, int dItem)
{
    if (CanMove(iItem, dItem))
    {
        _MoveItem(iItem, iItem + dItem);
        _Notify(FM_QUEUECHANGED);
    }
}

// n.b. no FM_QUEUECHANGED.  This is called by the list with the check boxes,
// which would fill itself again in the middle of its own notification.
void CQueue::SetChecked(int iItem, BOOL fChecked)
{
    QUEUEITEM *pqi = (QUEUEITEM *)DPA_GetPtr(_hdpaItems, iItem);
    if (pqi)
    {
        pqi->fChecked = fChecked;
    }
}

// *** Started items ***

void CQueue::_StartItem(int iItem)
{
    ASSERT(iItem >= _cStarted);

    if (_cStarted == 0)
    {
        _cWorked = _cFailed = 0;
    }

    // It keeps the check mark, so that Start picks it up again after a Stop
    SetChecked(iItem, TRUE);
    _MoveItem(iItem, _cStarted);
    _cStarted++;
}

BOOL CQueue::CanStart() const
{
    for (int i = _cStarted; i < GetCount(); i++)
    {
        if (GetItem(i)->fChecked)
        {
            return TRUE;
        }
    }
    return FALSE;
}

// Starts everything that is checked
void CQueue::Start()
{
    if (CanStart())
    {
        for (int i = _cStarted; i < GetCount(); i++)
        {
            if (GetItem(i)->fChecked)
            {
                _StartItem(i);
            }
        }
        _Notify(FM_QUEUECHANGED);
    }
}

// Puts everything back to not started, including the item in progress
void CQueue::Stop()
{
    if (_cStarted > 0)
    {
        ((QUEUEITEM *)DPA_GetPtr(_hdpaItems, 0))->iPercent = 0;
        _cStarted = 0;
        _Notify(FM_QUEUECHANGED);
    }
}

// Sets how far along the item in progress is
void CQueue::SetProgress(int iPercent)
{
    if (_cStarted > 0)
    {
        ((QUEUEITEM *)DPA_GetPtr(_hdpaItems, 0))->iPercent = iPercent;
        _Notify(FM_QUEUEPROGRESS);
    }
}

// The item in progress is done, on to the next one.  Takes over pszDetails, which
// may be NULL.
void CQueue::FinishCurrent(UINT idsError, LPTSTR pszDetails)
{
    if (_cStarted > 0)
    {
        QUEUEITEM *pqi = (QUEUEITEM *)DPA_DeletePtr(_hdpaItems, 0);
        _cStarted--;

        // Somebody who is working on a mod compiles it again and again, only the
        // last time matters
        LPCTSTR pszPath = pqi->pmod->pfile ? pqi->pmod->pfile->pszPath : NULL;
        for (int i = GetFinishedCount() - 1; i >= 0 && pszPath; i--)
        {
            const FILEMOD *pfm = GetFinishedItem(i)->pmod->pfile;
            if (pfm && pfm->pszPath && StrCmpI(pfm->pszPath, pszPath) == 0)
            {
                _FreeItem((QUEUEITEM *)DPA_DeletePtr(_hdpaFinished, i));
            }
        }

        pqi->idsError = idsError;
        pqi->pszDetails = pszDetails;
        if (DPA_AppendPtr(_hdpaFinished, pqi) < 0)
        {
            _FreeItem(pqi);
        }

        if (idsError)
        {
            _cFailed++;
        }
        else
        {
            _cWorked++;
        }
        _Notify(FM_QUEUECHANGED);
        if (_cStarted == 0)
        {
            _Notify(FM_QUEUEDONE, _cWorked, _cFailed);
        }
    }
    else
    {
        LocalFree(pszDetails);
    }
}

// *** Finished items ***

BOOL CQueue::CanRetry(int iItem) const
{
    const QUEUEITEM *pqi = GetFinishedItem(iItem);
    return pqi && pqi->idsError && Find(pqi->pmod) < 0;
}

// Starts a failed item again
void CQueue::Retry(int iItem)
{
    if (CanRetry(iItem))
    {
        QUEUEITEM *pqi = (QUEUEITEM *)DPA_DeletePtr(_hdpaFinished, iItem);
        Add(pqi->pmod, TRUE);
        _FreeItem(pqi);
    }
}

void CQueue::ClearFinished()
{
    _DeleteAll(_hdpaFinished);
    _Notify(FM_QUEUECHANGED);
}
