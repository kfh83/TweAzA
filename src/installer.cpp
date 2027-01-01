#include "precomp.h"
#include "installer.h"
#include "editor.h"
#include "json.h"
#include "library.h"
#include "modfile.h"
#include "modver.h"
#include "queue.h"
#include "resource.h"

// n.b. without a DOWNLOAD this says that there isn't going to be one
#define INM_DOWNLOAD        (WM_APP + 1)    // from Download_Start
#define INM_FILE            (WM_APP + 2)    // load it now
#define INM_COMPILED        (WM_APP + 3)    // from Compile_Start.  Same as for the first.

const TCHAR c_szInstallerClass[] = TEXT("TweAzAInstaller");

CInstaller::CInstaller() : _pmod(NULL), _iStep(STEP_SOURCE), _idDownload(0), _pCompile(NULL),
                           _pszDetails(NULL), _pszVersion(NULL), _cmb(0)
{
    ZeroMemory(&_src, sizeof(_src));
    ZeroMemory(_rgmb, sizeof(_rgmb));
}

BOOL CInstaller::Create(HWND hwndParent)
{
    return _CreateWindow(c_szInstallerClass, NULL, 0, WS_CHILD, 0, 0, 0, hwndParent, NULL) != NULL;
}

// Forgets about the current mod.  Nothing has been installed before the last
// step, so there is nothing to clean up.
void CInstaller::_Reset()
{
    _pmod = NULL;
    _idDownload = 0;
    _iStep = STEP_SOURCE;
    if (_pCompile)
    {
        Compile_Cancel(_pCompile);
        _pCompile = NULL;
    }

    LocalFree(_pszDetails);
    _pszDetails = NULL;
    LocalFree(_src.pch);
    LocalFree(_pszVersion);
    ZeroMemory(&_src, sizeof(_src));
    _pszVersion = NULL;
    for (int i = 0; i < _cmb; i++)
    {
        LocalFree(_rgmb[i].pch);
    }
    ZeroMemory(_rgmb, sizeof(_rgmb));
    _cmb = 0;
}

void CInstaller::OnQueueChanged()
{
    const MODINFO *pmod = (g_queue.GetStartedCount() > 0) ? g_queue.GetItem(0)->pmod : NULL;
    if (pmod != _pmod)
    {
        // The user may have stopped or removed the last one
        _Reset();
        _pmod = pmod;
        if (_pmod)
        {
            _src.pszId = (LPTSTR)_pmod->pszId;
            _StartStep();
        }
    }
}

void CInstaller::_StartStep()
{
    if (_pmod->pfile)
    {
        // The queue may be in the middle of telling everybody about a change
        if (_iStep == STEP_SOURCE)
        {
            PostMessage(_hwnd, INM_FILE, 0, 0);
            return;
        }
        _pCompile = Compile_Start(_hwnd, INM_COMPILED, &_src, _pmod->pszId, _pszVersion,
                                  _rgmb[_iStep - STEP_FIRSTBINARY].pszFolder);
        if (!_pCompile)
        {
            PostMessage(_hwnd, INM_COMPILED, 0, 0);
        }
        return;
    }

    WCHAR wzPath[256];
    switch (_iStep)
    {
    case STEP_SOURCE:
        // n.b. not the one from g_sources, there may be a new version by now
        if (_pmod->fThisVersion)
        {
            wnsprintfW(wzPath, ARRAYSIZE(wzPath), L"/mods/%s/%s.wh.cpp", _pmod->pszId, _pmod->pszVersion);
        }
        else
        {
            wnsprintfW(wzPath, ARRAYSIZE(wzPath), L"/mods/%s.wh.cpp", _pmod->pszId);
        }
        break;

    case STEP_VERSIONS:
        ModVersion_GetListPath(_pmod->pszId, wzPath, ARRAYSIZE(wzPath));
        break;

    default:
        wnsprintfW(wzPath, ARRAYSIZE(wzPath), L"/mods/%s/%s_%s.dll", _pmod->pszId, _pszVersion,
                   _rgmb[_iStep - STEP_FIRSTBINARY].pszFolder);
        break;
    }

    _idDownload = Download_Start(_hwnd, INM_DOWNLOAD, SZ_MODSHOST, wzPath);
    if (!_idDownload)
    {
        PostMessage(_hwnd, INM_DOWNLOAD, 0, 0);     // same reason as above
    }
}

// n.b. the queue calls OnQueueChanged, which starts with the next one
void CInstaller::_Finish(UINT idsError)
{
    LPTSTR pszDetails = _pszDetails;
    const MODINFO *pmod = _pmod;
    _pszDetails = NULL;
    _Reset();
    g_queue.FinishCurrent(idsError, pszDetails);
    if (pmod->pfile && (pmod->pfile->uFlags & FMF_DRAFT))
    {
        PostMessage(GetParent(_hwnd), idsError ? FM_DRAFTFAILED : FM_DRAFTINSTALLED, 0, (LPARAM)pmod);
    }
}

// The current step is done, on to the next one
void CInstaller::_EndStep(UINT idsError)
{
    _iStep++;
    if (_iStep == STEP_VERSIONS && _pmod->pfile)
    {
        _iStep++;
    }

    if (idsError)
    {
        _Finish(idsError);
    }
    else if (_iStep < STEP_FIRSTBINARY + _cmb)
    {
        g_queue.SetProgress(MulDiv(100, _iStep, STEP_FIRSTBINARY + _cmb));
        _StartStep();
    }
    else
    {
        _Finish(_Install());
    }
}

void CInstaller::_OnDownload(DOWNLOAD *pdl)
{
    // Not if the user has stopped it in the meantime
    if (_pmod && _idDownload == (pdl ? pdl->id : 0))
    {
        UINT idsError = IDS_RESULT_NODOWNLOAD;
        _idDownload = 0;
        if (pdl && pdl->pch)
        {
            switch (_iStep)
            {
            case STEP_SOURCE:
                idsError = _OnSource(pdl);
                break;

            case STEP_VERSIONS:
                idsError = _OnVersions(pdl);
                break;

            default:
                idsError = _OnBinary(&pdl->pch, pdl->cch);
                break;
            }
        }
        _EndStep(idsError);
    }

    if (pdl)
    {
        Download_Free(pdl);
    }
}

void CInstaller::_OnFile()
{
    // Not if the user has stopped it in the meantime.  If it has been started
    // again after that, there is another message, but one of them is enough.
    if (_pmod && _pmod->pfile && _iStep == STEP_SOURCE)
    {
        _EndStep(_LoadSource());
    }
}

void CInstaller::_OnCompiled(COMPILE *pc)
{
    // Same here
    if (_pmod && _pmod->pfile && _iStep >= STEP_FIRSTBINARY && pc == _pCompile)
    {
        // Windhawk 2.0 can also be installed without it
        UINT idsError = Windhawk_IsVersion2() ? IDS_RESULT_NODEVTOOLS : IDS_RESULT_NOCOMPILER;
        if (pc)
        {
            _pCompile = NULL;
            _AddDetails(pc->pchOutput, pc->cchOutput);
            switch (pc->lError)
            {
            case ERROR_SUCCESS:
                idsError = (pc->cmb > 0) ? _OnBinaries(pc) : IDS_RESULT_NOTCOMPILED;
                break;

            case ERROR_ACCESS_DENIED:
                idsError = IDS_RESULT_DENIED;
                break;

            case ERROR_FILE_NOT_FOUND:
            case ERROR_PATH_NOT_FOUND:
                break;

            default:
                idsError = IDS_RESULT_FAILED;
                break;
            }
            Compile_Release(pc);
        }
        _EndStep(idsError);
    }

    if (pc)
    {
        Compile_Release(pc);
    }
}

// Adds what the compiler has said.  There can be warnings even if it has worked,
// and they are different for every kind of process.
void CInstaller::_AddDetails(const char *pch, UINT cch)
{
    MODSOURCE ms = { NULL, (char *)pch, cch };
    LPTSTR psz = (pch && cch > 0) ? ModSource_GetText(&ms) : NULL;
    if (psz && _pszDetails)
    {
        int cchAll = lstrlen(_pszDetails) + lstrlen(psz) + 3;
        LPTSTR pszAll = (LPTSTR)LocalAlloc(LMEM_FIXED, cchAll * sizeof(TCHAR));
        if (pszAll)
        {
            StrCpyN(pszAll, _pszDetails, cchAll);
            StrCatBuff(pszAll, TEXT("\r\n"), cchAll);
            StrCatBuff(pszAll, psz, cchAll);
            LocalFree(_pszDetails);
            _pszDetails = pszAll;
        }
        LocalFree(psz);
    }
    else if (psz)
    {
        _pszDetails = psz;
    }
}

UINT CInstaller::_OnSource(DOWNLOAD *pdl)
{
    _src.pch = pdl->pch;
    _src.cch = pdl->cch;
    pdl->pch = NULL;

    LPTSTR pszId = ModSource_GetMetadata(&_src, "id", TEXT("|"));
    BOOL fSame = pszId && StrCmp(pszId, _pmod->pszId) == 0;
    LocalFree(pszId);
    UINT ids = fSame ? _CheckSource() : IDS_RESULT_DAMAGED;
    if (!ids && _pmod->fThisVersion && StrCmp(_pszVersion, _pmod->pszVersion) != 0)
    {
        ids = IDS_RESULT_DAMAGED;
    }
    return (ids == IDS_RESULT_BADVERSION) ? IDS_RESULT_DAMAGED : ids;
}

UINT CInstaller::_LoadSource()
{
    MODSOURCE ms;
    LPTSTR pszId;
    UINT ids = ModFile_LoadSource(_pmod->pfile, &ms);
    if (ids)
    {
        return ids;
    }
    _src.pch = ms.pch;
    _src.cch = ms.cch;

    // It is not the same mod anymore if somebody has changed the id since then
    ids = ModFile_GetId(&_src, &pszId);
    if (!ids && StrCmp(pszId, _pmod->pszId) != 0)
    {
        ids = IDS_RESULT_OTHERID;
    }
    LocalFree(pszId);
    return ids ? ids : _CheckSource();
}

// Finds out what else we need
UINT CInstaller::_CheckSource()
{
    // The version is a part of the file names.  Windhawk doesn't mind if there is
    // none.
    _pszVersion = ModSource_GetMetadata(&_src, "version", TEXT("|"));
    if (!_pszVersion && _pmod->pfile)
    {
        _pszVersion = StrDup(TEXT(""));
    }
    if (!_pszVersion || (!ModVersion_IsValid(_pszVersion) && (_pszVersion[0] || !_pmod->pfile)))
    {
        return IDS_RESULT_BADVERSION;
    }

    LPCTSTR rgpszFolders[MAX_BINARIES];
    LPTSTR pszArchitecture = ModSource_GetMetadata(&_src, "architecture", TEXT("|"));
    _cmb = Windhawk_GetFolders(pszArchitecture, rgpszFolders);
    LocalFree(pszArchitecture);
    for (int i = 0; i < _cmb; i++)
    {
        _rgmb[i].pszFolder = rgpszFolders[i];
    }
    return (_cmb > 0) ? 0 : IDS_RESULT_UNSUPPORTED;
}

// Some of the versions say which version of Windhawk they need
UINT CInstaller::_OnVersions(const DOWNLOAD *pdl)
{
    CJsonReader json(pdl->pch, pdl->cch);
    MODVERSION mv;
    json.BeginArray();
    while (ModVersion_Read(&json, &mv))
    {
        if (StrCmp(mv.szVersion, _pszVersion) == 0 && mv.szNeeds[0] && !Windhawk_IsVersion(mv.szNeeds))
        {
            return IDS_RESULT_TOOOLD;
        }
    }
    return json.IsValid() ? 0 : IDS_RESULT_DAMAGED;
}

// Takes over *ppch, if there is nothing wrong with it
UINT CInstaller::_OnBinary(char **ppch, UINT cch)
{
    if (cch < 2 || (*ppch)[0] != 'M' || (*ppch)[1] != 'Z')
    {
        return IDS_RESULT_DAMAGED;
    }

    MODBINARY *pmb = &_rgmb[_iStep - STEP_FIRSTBINARY];
    pmb->pch = *ppch;
    pmb->cch = cch;
    *ppch = NULL;
    return 0;
}

// The same for everything that the compiler has made.  That can be more than this step is
// for, we are at the last one of them after it.
UINT CInstaller::_OnBinaries(COMPILE *pc)
{
    UINT idsError = 0;
    if (pc->fAll)
    {
        _cmb = pc->cmb;
    }
    for (int i = 0; i < pc->cmb && !idsError; i++)
    {
        if (i > 0)
        {
            _iStep++;
        }
        _rgmb[_iStep - STEP_FIRSTBINARY].pszFolder = pc->rgmb[i].pszFolder;
        idsError = _OnBinary(&pc->rgmb[i].pch, pc->rgmb[i].cch);
    }
    return idsError;
}

UINT CInstaller::_Install()
{
    if (Windhawk_GetStatus() == WHS_NOTINSTALLED)
    {
        return IDS_RESULT_NOWINDHAWK;
    }

    const FILEMOD *pfm = _pmod->pfile;
    UINT uFlags = pfm ? pfm->uFlags : 0;
    LPCTSTR pszOldId = pfm ? pfm->pszOldId : NULL;
    switch (Windhawk_InstallMod(&_src, _pszVersion, _rgmb, _cmb, pszOldId, pfm && !(uFlags & FMF_DRAFT)))
    {
    case ERROR_SUCCESS:
        if (uFlags & FMF_DRAFT)
        {
            Editor_OnInstalled(_pmod);
        }
        if (pszOldId)
        {
            g_library.ReloadMod(pszOldId);
        }
        g_library.ReloadMod(_pmod->pszId);
        return 0;

    case ERROR_ALREADY_EXISTS:
        return IDS_RESULT_IDTAKEN;

    case ERROR_ACCESS_DENIED:
        return IDS_RESULT_DENIED;

    case ERROR_INVALID_DATA:
        return pfm ? IDS_RESULT_BADSETTINGS : IDS_RESULT_DAMAGED;

    default:
        return IDS_RESULT_FAILED;
    }
}

LRESULT CInstaller::v_WndProc(HWND hwnd, UINT uMsg, WPARAM wParam, LPARAM lParam)
{
    switch (uMsg)
    {
    case WM_DESTROY:
        _Reset();
        return 0;

    case INM_DOWNLOAD:
        _OnDownload((DOWNLOAD *)lParam);
        return 0;

    case INM_FILE:
        _OnFile();
        return 0;

    case INM_COMPILED:
        _OnCompiled((COMPILE *)lParam);
        return 0;

    default:
        break;
    }

    return DefWindowProc(hwnd, uMsg, wParam, lParam);
}
