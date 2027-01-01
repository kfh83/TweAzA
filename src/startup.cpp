#include "precomp.h"
#include "startup.h"
#include "util.h"
#include <taskschd.h>

////////////////////////////////////////////////////////////////////////////
//
// startup.cpp
//
// This is a scheduled task.  Windows doesn't start anything from the usual places that
// wants to be an administrator, and we do, see app.manifest.
//
// Every user has a task of his own in our folder, with his SID as the name.  The setup
// program removes all of them, see RemoveTasks in twsetup.cpp.
//
////////////////////////////////////////////////////////////////////////////

// NO Localize
static const WCHAR c_wzTaskFolder[] = L"TweAzA";

//
// NO Localize.  Most of this is about not stopping us again: by default a task ends after
// three days, and as soon as a laptop is on battery.  The delay is for the network, we look
// for updates right away.  The names are the SID twice, the path of the exe and the argument.
//
static const WCHAR c_wzTask[] =
    L"<Task version=\"1.2\" xmlns=\"http://schemas.microsoft.com/windows/2004/02/mit/task\">"
    L"<RegistrationInfo><Description>Starts TweAzA when you log on.</Description></RegistrationInfo>"
    L"<Triggers><LogonTrigger><UserId>%s</UserId><Delay>PT30S</Delay></LogonTrigger></Triggers>"
    L"<Principals><Principal id=\"Author\"><UserId>%s</UserId><LogonType>InteractiveToken</LogonType>"
    L"<RunLevel>HighestAvailable</RunLevel></Principal></Principals>"
    L"<Settings><MultipleInstancesPolicy>IgnoreNew</MultipleInstancesPolicy>"
    L"<DisallowStartIfOnBatteries>false</DisallowStartIfOnBatteries>"
    L"<StopIfGoingOnBatteries>false</StopIfGoingOnBatteries>"
    L"<ExecutionTimeLimit>PT0S</ExecutionTimeLimit><Priority>5</Priority></Settings>"
    L"<Actions Context=\"Author\"><Exec><Command>%s</Command><Arguments>%s</Arguments></Exec></Actions>"
    L"</Task>";

#define CCH_MAXTASK         4096

// Root folder of all tasks.  Release it.
static HRESULT _OpenRoot(ITaskFolder **pptf)
{
    *pptf = NULL;
    ITaskService *pts;
    HRESULT hr = CoCreateInstance(CLSID_TaskScheduler, NULL, CLSCTX_INPROC_SERVER, IID_ITaskService, (void **)&pts);
    if (SUCCEEDED(hr))
    {
        VARIANT varEmpty;
        VariantInit(&varEmpty);
        BSTR bstrRoot = SysAllocString(L"\\");
        hr = pts->Connect(varEmpty, varEmpty, varEmpty, varEmpty);
        if (SUCCEEDED(hr))
        {
            hr = pts->GetFolder(bstrRoot, pptf);
        }
        SysFreeString(bstrRoot);
        pts->Release();
    }
    return hr;
}

// Path of our task, below the root.  Free it with SysFreeString.
static BSTR _GetTaskPath()
{
    WCHAR wzPath[MAX_PATH];
    TCHAR szSid[CCH_MAXSID];
    if (!Util_GetUserSid(szSid, ARRAYSIZE(szSid)))
    {
        return NULL;
    }
    wnsprintfW(wzPath, ARRAYSIZE(wzPath), L"%s\\%s", c_wzTaskFolder, szSid);
    return SysAllocString(wzPath);
}

// What the task starts
static HRESULT _GetProgram(IRegisteredTask *prt, LPWSTR pwzPath, int cchPath)
{
    ITaskDefinition *ptd;
    HRESULT hr = prt->get_Definition(&ptd);
    if (FAILED(hr))
    {
        return hr;
    }

    IActionCollection *pac;
    hr = ptd->get_Actions(&pac);
    if (SUCCEEDED(hr))
    {
        // n.b. the first one is 1
        IAction *pa;
        hr = pac->get_Item(1, &pa);
        if (SUCCEEDED(hr))
        {
            IExecAction *pea;
            hr = pa->QueryInterface(IID_IExecAction, (void **)&pea);
            if (SUCCEEDED(hr))
            {
                BSTR bstr = NULL;
                hr = pea->get_Path(&bstr);
                StrCpyNW(pwzPath, bstr ? bstr : L"", cchPath);
                SysFreeString(bstr);
                pea->Release();
            }
            pa->Release();
        }
        pac->Release();
    }
    ptd->Release();
    return hr;
}

BOOL Startup_IsEnabled()
{
    BOOL fRet = FALSE;
    ITaskFolder *ptf;
    BSTR bstrTask = _GetTaskPath();
    if (bstrTask && SUCCEEDED(_OpenRoot(&ptf)))
    {
        IRegisteredTask *prt;
        if (SUCCEEDED(ptf->GetTask(bstrTask, &prt)))
        {
            VARIANT_BOOL fEnabled = VARIANT_FALSE;
            WCHAR wzPath[MAX_PATH];
            WCHAR wzProgram[MAX_PATH];
            DWORD cch = GetModuleFileNameW(NULL, wzProgram, ARRAYSIZE(wzProgram));
            fRet = SUCCEEDED(prt->get_Enabled(&fEnabled)) && fEnabled &&
                   SUCCEEDED(_GetProgram(prt, wzPath, ARRAYSIZE(wzPath))) &&
                   cch > 0 && cch < ARRAYSIZE(wzProgram) && StrCmpIW(wzPath, wzProgram) == 0;
            prt->Release();
        }
        ptf->Release();
    }
    SysFreeString(bstrTask);
    return fRet;
}

// n.b. this is the only character of XML that can be in a path
static void _EscapePath(LPCWSTR pwzFrom, LPWSTR pwzTo, int cchTo)
{
    static const WCHAR c_wzAmpersand[] = L"&amp;";
    int cch = 0;
    for (; *pwzFrom && cch + (int)ARRAYSIZE(c_wzAmpersand) < cchTo; pwzFrom++)
    {
        if (*pwzFrom == L'&')
        {
            StrCpyNW(pwzTo + cch, c_wzAmpersand, cchTo - cch);
            cch += ARRAYSIZE(c_wzAmpersand) - 1;
        }
        else
        {
            pwzTo[cch++] = *pwzFrom;
        }
    }
    pwzTo[cch] = L'\0';
}

// Replaces the one that is there
static HRESULT _CreateTask(ITaskFolder *ptf, BSTR bstrTask)
{
    WCHAR wzProgram[MAX_PATH];
    WCHAR wzEscaped[5 * MAX_PATH];
    TCHAR szSid[CCH_MAXSID];
    DWORD cch = GetModuleFileNameW(NULL, wzProgram, ARRAYSIZE(wzProgram));
    LPWSTR pwzTask = (LPWSTR)LocalAlloc(LMEM_FIXED, CCH_MAXTASK * sizeof(WCHAR));
    if (cch == 0 || cch >= ARRAYSIZE(wzProgram) || !pwzTask || !Util_GetUserSid(szSid, ARRAYSIZE(szSid)))
    {
        LocalFree(pwzTask);
        return E_FAIL;
    }

    // n.b. not wnsprintfW, that one can't do more than 1024 characters
    LPCWSTR rgpwz[] = { szSid, szSid, wzEscaped, SZ_STARTUPARGUMENT };
    _EscapePath(wzProgram, wzEscaped, ARRAYSIZE(wzEscaped));
    int cchTask = 0;
    int iArgument = 0;
    for (LPCWSTR pwz = c_wzTask; *pwz; )
    {
        if (pwz[0] == L'%' && pwz[1] == L's')
        {
            StrCpyNW(pwzTask + cchTask, rgpwz[iArgument], CCH_MAXTASK - cchTask);
            cchTask += lstrlenW(rgpwz[iArgument++]);
            pwz += 2;
        }
        else
        {
            pwzTask[cchTask++] = *pwz++;
        }
    }
    pwzTask[cchTask] = L'\0';

    VARIANT varEmpty;
    VariantInit(&varEmpty);
    BSTR bstrXml = SysAllocString(pwzTask);
    IRegisteredTask *prt = NULL;
    HRESULT hr = ptf->RegisterTask(bstrTask, bstrXml, TASK_CREATE_OR_UPDATE, varEmpty, varEmpty,
                                   TASK_LOGON_INTERACTIVE_TOKEN, varEmpty, &prt);
    if (SUCCEEDED(hr))
    {
        prt->Release();
    }
    SysFreeString(bstrXml);
    LocalFree(pwzTask);
    return hr;
}

static HRESULT _DeleteTask(ITaskFolder *ptf, BSTR bstrTask)
{
    HRESULT hr = ptf->DeleteTask(bstrTask, 0);
    if (hr == HRESULT_FROM_WIN32(ERROR_FILE_NOT_FOUND) || hr == HRESULT_FROM_WIN32(ERROR_PATH_NOT_FOUND))
    {
        hr = S_OK;
    }

    // This only works if it is empty, so nobody else has a task in there
    BSTR bstrFolder = SysAllocString(c_wzTaskFolder);
    ptf->DeleteFolder(bstrFolder, 0);
    SysFreeString(bstrFolder);
    return hr;
}

LONG Startup_Enable(BOOL fEnable)
{
    ITaskFolder *ptf = NULL;
    BSTR bstrTask = _GetTaskPath();
    HRESULT hr = bstrTask ? _OpenRoot(&ptf) : E_FAIL;
    if (SUCCEEDED(hr))
    {
        hr = fEnable ? _CreateTask(ptf, bstrTask) : _DeleteTask(ptf, bstrTask);
        ptf->Release();
    }
    SysFreeString(bstrTask);
    return SUCCEEDED(hr) ? ERROR_SUCCESS : (HRESULT_FACILITY(hr) == FACILITY_WIN32) ? HRESULT_CODE(hr) : hr;
}
