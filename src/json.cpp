#include "precomp.h"
#include "json.h"
#include "file.h"

#define CH_REPLACEMENT      0xFFFD

CJsonReader::CJsonReader(const char *pch, UINT cch) : _pch(pch), _pchEnd(pch + cch),
                                                      _fFirst(FALSE), _fFailed(FALSE)
{
}

BOOL CJsonReader::_Fail()
{
    _fFailed = TRUE;
    _pch = _pchEnd;
    return FALSE;
}

void CJsonReader::_SkipSpace()
{
    while (_pch < _pchEnd && (*_pch == ' ' || *_pch == '\t' || *_pch == '\r' || *_pch == '\n'))
    {
        _pch++;
    }
}

BOOL CJsonReader::IsValid()
{
    _SkipSpace();
    return !_fFailed && _pch == _pchEnd;
}

char CJsonReader::Peek()
{
    _SkipSpace();
    return (_pch < _pchEnd) ? *_pch : '\0';
}

//****************************************************************************
//
//  Objects and arrays
//

BOOL CJsonReader::_Begin(char ch)
{
    _SkipSpace();
    if (_pch == _pchEnd || *_pch != ch)
    {
        return _Fail();
    }
    _pch++;
    _fFirst = TRUE;
    return TRUE;
}

// returns:
//      FALSE after the last one
BOOL CJsonReader::_Next(char chEnd)
{
    BOOL fFirst = _fFirst;
    _fFirst = FALSE;

    _SkipSpace();
    if (_pch == _pchEnd)
    {
        return _Fail();
    }
    if (*_pch == chEnd)
    {
        _pch++;
        return FALSE;
    }
    if (!fFirst)
    {
        if (*_pch != ',')
        {
            return _Fail();
        }
        _pch++;
        _SkipSpace();
    }
    return TRUE;
}

BOOL CJsonReader::BeginObject()
{
    return _Begin('{');
}

BOOL CJsonReader::NextMember(LPTSTR pszName, int cchName)
{
    if (!_Next('}') || !_ReadString(pszName, cchName))
    {
        return FALSE;
    }

    _SkipSpace();
    if (_pch == _pchEnd || *_pch != ':')
    {
        return _Fail();
    }
    _pch++;
    return TRUE;
}

BOOL CJsonReader::BeginArray()
{
    return _Begin('[');
}

BOOL CJsonReader::NextElement()
{
    return _Next(']');
}

//****************************************************************************
//
//  Values
//

// Decodes one character of UTF-8.  Anything that is wrong with it turns into a
// replacement character.
UINT CJsonReader::_ReadChar()
{
    UINT ch = (BYTE)*_pch++;
    int cMore = 0;
    if (ch >= 0xF0)
    {
        cMore = 3;
        ch &= 0x07;
    }
    else if (ch >= 0xE0)
    {
        cMore = 2;
        ch &= 0x0F;
    }
    else if (ch >= 0xC0)
    {
        cMore = 1;
        ch &= 0x1F;
    }
    else if (ch >= 0x80)
    {
        return CH_REPLACEMENT;
    }

    while (cMore-- > 0)
    {
        if (_pch == _pchEnd || ((BYTE)*_pch & 0xC0) != 0x80)
        {
            return CH_REPLACEMENT;
        }
        ch = (ch << 6) | ((BYTE)*_pch++ & 0x3F);
    }
    return (ch > 0x10FFFF) ? CH_REPLACEMENT : ch;
}

static int _GetHexDigit(char ch)
{
    if (ch >= '0' && ch <= '9')
    {
        return ch - '0';
    }
    ch |= 0x20;     // lower case
    return (ch >= 'a' && ch <= 'f') ? ch - 'a' + 10 : -1;
}

// What comes after the backslash.  n.b. \u has half of a surrogate pair, the
// other half is another one of these.
BOOL CJsonReader::_ReadEscape(TCHAR *pch)
{
    if (_pch == _pchEnd)
    {
        return _Fail();
    }

    char ch = *_pch++;
    switch (ch)
    {
    case '"':
    case '\\':
    case '/':
        *pch = ch;
        return TRUE;

    case 'b':   *pch = TEXT('\b');  return TRUE;
    case 'f':   *pch = TEXT('\f');  return TRUE;
    case 'n':   *pch = TEXT('\n');  return TRUE;
    case 'r':   *pch = TEXT('\r');  return TRUE;
    case 't':   *pch = TEXT('\t');  return TRUE;

    case 'u':
        *pch = 0;
        for (int i = 0; i < 4; i++)
        {
            int iDigit = (_pch < _pchEnd) ? _GetHexDigit(*_pch) : -1;
            if (iDigit < 0)
            {
                return _Fail();
            }
            *pch = (TCHAR)(*pch * 16 + iDigit);
            _pch++;
        }
        return TRUE;

    default:
        return _Fail();
    }
}

BOOL CJsonReader::_ReadString(LPTSTR psz, int cch)
{
    _SkipSpace();
    if (_pch == _pchEnd || *_pch != '"')
    {
        return _Fail();
    }
    _pch++;

    int ich = 0;
    for (;;)
    {
        // n.b. control characters are not allowed in here
        if (_pch == _pchEnd || (BYTE)*_pch < ' ')
        {
            return _Fail();
        }
        if (*_pch == '"')
        {
            _pch++;
            psz[ich] = TEXT('\0');
            return TRUE;
        }

        TCHAR rgch[2];
        int c = 1;
        if (*_pch == '\\')
        {
            _pch++;
            if (!_ReadEscape(&rgch[0]))
            {
                return FALSE;
            }
        }
        else
        {
            UINT ch = _ReadChar();
            if (ch >= 0x10000)
            {
                rgch[0] = (TCHAR)(0xD800 + ((ch - 0x10000) >> 10));
                rgch[1] = (TCHAR)(0xDC00 + ((ch - 0x10000) & 0x3FF));
                c = 2;
            }
            else
            {
                rgch[0] = (TCHAR)ch;
            }
        }

        if (ich + c < cch)
        {
            CopyMemory(&psz[ich], rgch, c * sizeof(TCHAR));
            ich += c;
        }
    }
}

// Whether it looks like a number to JSON.  No plus sign, and no leading zeros.
static BOOL _IsNumber(LPCTSTR psz)
{
    if (*psz == TEXT('-'))
    {
        psz++;
    }
    if (*psz < TEXT('0') || *psz > TEXT('9') ||
        (*psz == TEXT('0') && psz[1] >= TEXT('0') && psz[1] <= TEXT('9')))
    {
        return FALSE;
    }

    LPTSTR pszEnd;
    _tcstod(psz, &pszEnd);
    return *pszEnd == TEXT('\0');
}

BOOL CJsonReader::ReadValue(LPTSTR pszValue, int cchValue)
{
    pszValue[0] = TEXT('\0');

    _SkipSpace();
    if (_pch == _pchEnd)
    {
        return _Fail();
    }
    if (*_pch == '"')
    {
        return _ReadString(pszValue, cchValue);
    }
    if (*_pch == '{' || *_pch == '[')
    {
        Skip();
        return FALSE;
    }

    TCHAR szText[40];
    int cch = 0;
    while (_pch < _pchEnd && cch < ARRAYSIZE(szText) - 1 &&
           (IsCharAlphaNumericA(*_pch) || *_pch == '-' || *_pch == '+' || *_pch == '.'))
    {
        szText[cch++] = *_pch++;
    }
    szText[cch] = TEXT('\0');

    if (StrCmp(szText, TEXT("true")) != 0 && StrCmp(szText, TEXT("false")) != 0 &&
        StrCmp(szText, TEXT("null")) != 0 && !_IsNumber(szText))
    {
        return _Fail();
    }
    StrCpyN(pszValue, szText, cchValue);
    return TRUE;
}

BOOL CJsonReader::ReadNumber(double *pd)
{
    TCHAR szText[40];
    if (!ReadValue(szText, ARRAYSIZE(szText)) || !_IsNumber(szText))
    {
        return FALSE;
    }
    *pd = _tcstod(szText, NULL);
    return TRUE;
}

BOOL CJsonReader::ReadUtf8(char **ppch, UINT *pcch)
{
    *ppch = NULL;
    *pcch = 0;

    // Look for the end first.  Decoding never makes it longer, so there is room for
    // all of it.
    _SkipSpace();
    int cchMax = 1;
    for (const char *pch = _pch; pch < _pchEnd && (pch == _pch || *pch != '"'); pch++)
    {
        if (*pch == '\\')
        {
            pch++;
        }
        cchMax++;
    }

    LPTSTR psz = (LPTSTR)LocalAlloc(LMEM_FIXED, cchMax * sizeof(TCHAR));
    if (!psz)
    {
        return _Fail();
    }

    BOOL fRet = _ReadString(psz, cchMax);
    int cwch = fRet ? lstrlen(psz) : 0;
    if (cwch > 0)
    {
        int cch = WideCharToMultiByte(CP_UTF8, 0, psz, cwch, NULL, 0, NULL, NULL);
        *ppch = (cch > 0) ? (char *)LocalAlloc(LMEM_FIXED, cch) : NULL;
        if (*ppch)
        {
            WideCharToMultiByte(CP_UTF8, 0, psz, cwch, *ppch, cch, NULL, NULL);
            *pcch = cch;
        }
        else
        {
            fRet = _Fail();
        }
    }
    LocalFree(psz);
    return fRet;
}

// n.b. this doesn't look at what is inside of an object, only for the end of it
void CJsonReader::Skip()
{
    TCHAR szText[2];
    int cOpen = 0;
    do
    {
        _SkipSpace();
        if (_pch == _pchEnd)
        {
            _Fail();
            return;
        }

        switch (*_pch)
        {
        case '{':
        case '[':
            cOpen++;
            _pch++;
            break;

        case '}':
        case ']':
            cOpen--;
            _pch++;
            break;

        case ',':
        case ':':
            _pch++;
            break;

        default:
            if (!ReadValue(szText, ARRAYSIZE(szText)))
            {
                return;
            }
            break;
        }
    }
    while (cOpen > 0);

    if (cOpen < 0)
    {
        _Fail();
    }
}

//****************************************************************************
//
//  CJsonWriter
//

CJsonWriter::CJsonWriter() : _psz(NULL), _cch(0), _cchAllocated(0), _cDepth(0),
                             _fFirst(TRUE), _fAfterName(FALSE), _fFailed(FALSE)
{
}

CJsonWriter::~CJsonWriter()
{
    LocalFree(_psz);
}

LPTSTR CJsonWriter::Detach()
{
    ASSERT(_cDepth == 0);

    _AddChar(TEXT('\0'));
    LPTSTR psz = _fFailed ? NULL : _psz;
    if (psz)
    {
        _psz = NULL;
        _cch = _cchAllocated = 0;
    }
    return psz;
}

LONG CJsonWriter::Save(LPCTSTR pszPath)
{
    LONG lRet = ERROR_OUTOFMEMORY;
    LPTSTR psz = Detach();
    if (psz)
    {
        int cwch = lstrlen(psz);
        int cch = WideCharToMultiByte(CP_UTF8, 0, psz, cwch, NULL, 0, NULL, NULL);
        char *pch = (cch > 0) ? (char *)LocalAlloc(LMEM_FIXED, cch) : NULL;
        if (pch)
        {
            WideCharToMultiByte(CP_UTF8, 0, psz, cwch, pch, cch, NULL, NULL);
            lRet = SaveFile(pszPath, pch, cch);
            LocalFree(pch);
        }
        LocalFree(psz);
    }
    return lRet;
}

void CJsonWriter::_AddChar(TCHAR ch)
{
    if (_cch == _cchAllocated && !_fFailed)
    {
        // n.b. LocalReAlloc can't start with NULL
        int cchNew = max(2 * _cchAllocated, 1024);
        LPTSTR psz = (LPTSTR)(_psz ? LocalReAlloc(_psz, cchNew * sizeof(TCHAR), LMEM_MOVEABLE) :
                                     LocalAlloc(LMEM_FIXED, cchNew * sizeof(TCHAR)));
        if (psz)
        {
            _psz = psz;
            _cchAllocated = cchNew;
        }
        else
        {
            _fFailed = TRUE;
        }
    }
    if (!_fFailed)
    {
        _psz[_cch++] = ch;
    }
}

void CJsonWriter::_AddText(LPCTSTR psz)
{
    while (*psz)
    {
        _AddChar(*psz++);
    }
}

void CJsonWriter::_AddQuoted(LPCTSTR psz)
{
    _AddChar(TEXT('"'));
    for (; *psz; psz++)
    {
        if (*psz < TEXT(' '))
        {
            TCHAR szEscape[8];
            wnsprintf(szEscape, ARRAYSIZE(szEscape), TEXT("\\u%04x"), *psz);
            _AddText(szEscape);
        }
        else
        {
            if (*psz == TEXT('"') || *psz == TEXT('\\'))
            {
                _AddChar(TEXT('\\'));
            }
            _AddChar(*psz);
        }
    }
    _AddChar(TEXT('"'));
}

void CJsonWriter::_AddLine()
{
    _AddText(TEXT("\r\n"));
    for (int i = 0; i < _cDepth; i++)
    {
        _AddText(TEXT("  "));
    }
}

// Everything goes on a line of its own, except for the value after a name
void CJsonWriter::_Separate()
{
    if (_fAfterName)
    {
        _fAfterName = FALSE;
        return;
    }

    if (!_fFirst)
    {
        _AddChar(TEXT(','));
    }
    if (_cDepth > 0)
    {
        _AddLine();
    }
    _fFirst = FALSE;
}

void CJsonWriter::_Begin(TCHAR ch)
{
    _Separate();
    _AddChar(ch);
    _cDepth++;
    _fFirst = TRUE;
}

void CJsonWriter::_End(TCHAR ch)
{
    _cDepth--;
    if (!_fFirst)
    {
        _AddLine();
    }
    _AddChar(ch);
    _fFirst = FALSE;
}

void CJsonWriter::WriteName(LPCTSTR pszName)
{
    _Separate();
    _AddQuoted(pszName);
    _AddText(TEXT(": "));
    _fAfterName = TRUE;
}

void CJsonWriter::WriteString(LPCTSTR psz)
{
    _Separate();
    _AddQuoted(psz);
}

void CJsonWriter::WriteNumber(LPCTSTR pszNumber)
{
    _Separate();
    _AddText(pszNumber);
}

void CJsonWriter::WriteUtf8(const char *pch, UINT cch)
{
    int cwch = MultiByteToWideChar(CP_UTF8, 0, pch, cch, NULL, 0);
    LPWSTR pwz = (LPWSTR)LocalAlloc(LMEM_FIXED, (cwch + 1) * sizeof(WCHAR));
    if (pwz)
    {
        MultiByteToWideChar(CP_UTF8, 0, pch, cch, pwz, cwch);
        pwz[cwch] = L'\0';
        WriteString(pwz);
        LocalFree(pwz);
    }
    else
    {
        _fFailed = TRUE;
    }
}
