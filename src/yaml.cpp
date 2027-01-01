#include "precomp.h"
#include "yaml.h"

#define MAX_DEPTH           40

//
// _psz is always at the start of something, and _iColumn is how far that is
// from the start of its line.  A line like
//
//      - - name: value
//
// is handled as if every piece of it was on a line of its own, with the same
// indentation that it has now.
//
class CYamlParser
{
public:
    CYamlParser(LPCTSTR pszText);
    ~CYamlParser();
    YAMLNODE *Parse();

private:
    BOOL _IsBreak(TCHAR ch) const { return ch == TEXT('\n') || ch == TEXT('\0'); }
    BOOL _IsBlank(TCHAR ch) const { return ch == TEXT(' ') || ch == TEXT('\t'); }
    BOOL _IsDash() const { return _psz[0] == TEXT('-') && (_IsBlank(_psz[1]) || _IsBreak(_psz[1])); }
    BOOL _IsRestEmpty() const;
    void _SkipBlanks();
    void _NextLine();
    BOOL _EndLine();
    LPCTSTR _FindColon() const;

    YAMLNODE *_NewNode(int iType);
    YAMLNODE *_NewScalar(LPCTSTR psz, int cch, BOOL fPlain);
    YAMLNODE *_ParseNode();
    YAMLNODE *_ParseSequence();
    YAMLNODE *_ParseMapping();
    YAMLNODE *_ParseInline(int iParent);
    YAMLNODE *_ParseFlowSequence();
    YAMLNODE *_ParsePlain(int iParent);
    YAMLNODE *_ParseBlock(int iParent);
    int _ReadQuoted();
    BOOL _ReadEscape(int *pcch);
    int _FoldBreak(int cch);

    LPCTSTR _psz;
    int     _iColumn;
    int     _cDepth;
    LPTSTR  _pszBuffer;             // for one scalar, those never get longer
};

CYamlParser::CYamlParser(LPCTSTR pszText) : _psz(pszText), _iColumn(0), _cDepth(0)
{
    _pszBuffer = (LPTSTR)LocalAlloc(LMEM_FIXED, (lstrlen(pszText) + 2) * sizeof(TCHAR));
}

CYamlParser::~CYamlParser()
{
    LocalFree(_pszBuffer);
}

YAMLNODE *CYamlParser::Parse()
{
    if (!_pszBuffer)
    {
        return NULL;
    }

    // Get to the first line that has something on it
    _iColumn = 0;
    _SkipBlanks();
    if (_IsBreak(*_psz) || *_psz == TEXT('#'))
    {
        _NextLine();
    }

    YAMLNODE *pn = _ParseNode();
    if (pn && *_psz)
    {
        Yaml_Free(pn);
        pn = NULL;
    }
    return pn;
}

//****************************************************************************
//
//  Lines
//

// Whether there is nothing but a comment up to the end of the line
BOOL CYamlParser::_IsRestEmpty() const
{
    LPCTSTR psz = _psz;
    while (_IsBlank(*psz))
    {
        psz++;
    }
    return _IsBreak(*psz) || (*psz == TEXT('#') && (psz > _psz || _iColumn == 0));
}

void CYamlParser::_SkipBlanks()
{
    while (_IsBlank(*_psz))
    {
        _psz++;
        _iColumn++;
    }
}

// Goes to the next line that is not empty, and not only a comment
void CYamlParser::_NextLine()
{
    do
    {
        while (!_IsBreak(*_psz))
        {
            _psz++;
        }
        if (*_psz)
        {
            _psz++;
        }
        _iColumn = 0;
        _SkipBlanks();
    }
    while (*_psz == TEXT('\n') || *_psz == TEXT('#'));
}

// FALSE if there is something left on this line that doesn't belong there
BOOL CYamlParser::_EndLine()
{
    if (!_IsRestEmpty())
    {
        return FALSE;
    }
    _NextLine();
    return TRUE;
}

// returns:
//      the colon after the key that we are at, or NULL if it isn't a key
LPCTSTR CYamlParser::_FindColon() const
{
    LPCTSTR psz = _psz;
    if (*psz == TEXT('"') || *psz == TEXT('\''))
    {
        TCHAR chQuote = *psz++;
        while (!_IsBreak(*psz) && *psz != chQuote)
        {
            psz += (chQuote == TEXT('"') && psz[0] == TEXT('\\') && !_IsBreak(psz[1])) ? 2 : 1;
        }
        if (_IsBreak(*psz))
        {
            return NULL;
        }
        psz++;
        while (_IsBlank(*psz))
        {
            psz++;
        }
        return (*psz == TEXT(':') && (_IsBlank(psz[1]) || _IsBreak(psz[1]))) ? psz : NULL;
    }

    for (; !_IsBreak(*psz); psz++)
    {
        if (*psz == TEXT(':') && (_IsBlank(psz[1]) || _IsBreak(psz[1])))
        {
            return psz;
        }
        if (*psz == TEXT('#') && psz > _psz && _IsBlank(psz[-1]))
        {
            return NULL;
        }
    }
    return NULL;
}

//****************************************************************************
//
//  Nodes
//

YAMLNODE *CYamlParser::_NewNode(int iType)
{
    YAMLNODE *pn = (YAMLNODE *)LocalAlloc(LPTR, sizeof(*pn));
    if (pn)
    {
        pn->iType = iType;
    }
    return pn;
}

YAMLNODE *CYamlParser::_NewScalar(LPCTSTR psz, int cch, BOOL fPlain)
{
    YAMLNODE *pn = _NewNode(YN_SCALAR);
    if (pn)
    {
        pn->fPlain = fPlain;
        pn->pszValue = (LPTSTR)LocalAlloc(LMEM_FIXED, (cch + 1) * sizeof(TCHAR));
        if (!pn->pszValue)
        {
            LocalFree(pn);
            return NULL;
        }
        CopyMemory(pn->pszValue, psz, cch * sizeof(TCHAR));
        pn->pszValue[cch] = TEXT('\0');
    }
    return pn;
}

YAMLNODE *CYamlParser::_ParseNode()
{
    YAMLNODE *pn = NULL;
    if (*_psz && _cDepth < MAX_DEPTH)
    {
        _cDepth++;
        if (_IsDash())
        {
            pn = _ParseSequence();
        }
        else if (_FindColon())
        {
            pn = _ParseMapping();
        }
        else
        {
            pn = _ParseInline(_iColumn - 1);
        }
        _cDepth--;
    }
    return pn;
}

YAMLNODE *CYamlParser::_ParseSequence()
{
    int iColumn = _iColumn;
    YAMLNODE *pnSequence = _NewNode(YN_SEQUENCE);
    YAMLNODE **ppnNext = pnSequence ? &pnSequence->pnFirst : NULL;

    while (ppnNext && *_psz && _iColumn == iColumn && _IsDash())
    {
        _psz++;
        _iColumn++;

        if (!_IsRestEmpty())
        {
            _SkipBlanks();
            *ppnNext = (_IsDash() || _FindColon()) ? _ParseNode() : _ParseInline(iColumn);
        }
        else
        {
            _NextLine();
            *ppnNext = (*_psz && _iColumn > iColumn) ? _ParseNode() : _NewScalar(TEXT(""), 0, TRUE);
        }
        ppnNext = *ppnNext ? &(*ppnNext)->pnNext : NULL;
    }

    // Whatever comes next has to be for one of our parents
    if (pnSequence && (!ppnNext || (*_psz && _iColumn > iColumn)))
    {
        Yaml_Free(pnSequence);
        return NULL;
    }
    return pnSequence;
}

YAMLNODE *CYamlParser::_ParseMapping()
{
    int iColumn = _iColumn;
    YAMLNODE *pnMapping = _NewNode(YN_MAPPING);
    YAMLNODE **ppnNext = pnMapping ? &pnMapping->pnFirst : NULL;

    while (ppnNext && *_psz && _iColumn == iColumn && !_IsDash())
    {
        LPCTSTR pszColon = _FindColon();
        LPTSTR pszKey = NULL;
        if (pszColon)
        {
            LPCTSTR pszKeyFrom = _psz;
            int cch = (int)(pszColon - _psz);
            if (*_psz == TEXT('"') || *_psz == TEXT('\''))
            {
                cch = _ReadQuoted();
                pszKeyFrom = _pszBuffer;
            }
            else
            {
                while (cch > 0 && _IsBlank(pszKeyFrom[cch - 1]))
                {
                    cch--;
                }
            }
            if (cch >= 0)
            {
                pszKey = (LPTSTR)LocalAlloc(LMEM_FIXED, (cch + 1) * sizeof(TCHAR));
                if (pszKey)
                {
                    CopyMemory(pszKey, pszKeyFrom, cch * sizeof(TCHAR));
                    pszKey[cch] = TEXT('\0');
                }
            }
            _psz = pszColon + 1;
            _iColumn++;     // only has to be more than the column of the key
        }
        if (!pszKey)
        {
            ppnNext = NULL;
            break;
        }

        if (!_IsRestEmpty())
        {
            _SkipBlanks();
            *ppnNext = _ParseInline(iColumn);
        }
        else
        {
            // n.b. the dashes of a sequence may be right below the key
            _NextLine();
            *ppnNext = (*_psz && (_iColumn > iColumn || (_iColumn == iColumn && _IsDash()))) ?
                       _ParseNode() : _NewScalar(TEXT(""), 0, TRUE);
        }

        if (*ppnNext)
        {
            (*ppnNext)->pszKey = pszKey;
            ppnNext = &(*ppnNext)->pnNext;
        }
        else
        {
            LocalFree(pszKey);
            ppnNext = NULL;
        }
    }

    if (pnMapping && (!ppnNext || (*_psz && _iColumn > iColumn)))
    {
        Yaml_Free(pnMapping);
        return NULL;
    }
    return pnMapping;
}

//****************************************************************************
//
//  Scalars
//
//  All of these end up on the next line.  iParent is the column of what the
//  scalar belongs to, lines that go on with it are further to the right.
//

YAMLNODE *CYamlParser::_ParseInline(int iParent)
{
    switch (*_psz)
    {
    case TEXT('"'):
    case TEXT('\''):
        {
            int cch = _ReadQuoted();
            return (cch >= 0 && _EndLine()) ? _NewScalar(_pszBuffer, cch, FALSE) : NULL;
        }

    case TEXT('['):
        return _ParseFlowSequence();

    case TEXT('|'):
    case TEXT('>'):
        return _ParseBlock(iParent);

    case TEXT('{'):
    case TEXT('&'):
    case TEXT('*'):
    case TEXT('!'):
        return NULL;

    default:
        return _ParsePlain(iParent);
    }
}

// Handles the line breaks inside of a scalar.  One of them is a space, more of
// them are one less.  Returns the new length of what is in the buffer.
int CYamlParser::_FoldBreak(int cch)
{
    while (cch > 0 && _IsBlank(_pszBuffer[cch - 1]))
    {
        cch--;
    }

    int cBreaks = 0;
    while (*_psz == TEXT('\n') || _IsBlank(*_psz))
    {
        if (*_psz == TEXT('\n'))
        {
            cBreaks++;
        }
        _psz++;
    }

    if (cBreaks == 1)
    {
        _pszBuffer[cch++] = TEXT(' ');
    }
    for (int i = 1; i < cBreaks; i++)
    {
        _pszBuffer[cch++] = TEXT('\n');
    }
    return cch;
}

BOOL CYamlParser::_ReadEscape(int *pcch)
{
    static const TCHAR c_szFrom[] = TEXT("0abtnvfre \"/\\N_");
    static const TCHAR c_szTo[]   = TEXT("\0\a\b\t\n\v\f\r\x1b \"/\\\x85\xA0");

    TCHAR ch = *_psz;
    LPCTSTR pszFrom = ch ? StrChr(c_szFrom, ch) : NULL;
    if (pszFrom)
    {
        // n.b. nobody can do anything with a null in the middle of it
        TCHAR chTo = c_szTo[pszFrom - c_szFrom];
        _pszBuffer[(*pcch)++] = chTo ? chTo : TEXT(' ');
        _psz++;
        return TRUE;
    }

    int cDigits = (ch == TEXT('x')) ? 2 : (ch == TEXT('u')) ? 4 : (ch == TEXT('U')) ? 8 : 0;
    if (cDigits == 0)
    {
        return FALSE;
    }
    _psz++;

    UINT uChar = 0;
    for (int i = 0; i < cDigits; i++)
    {
        TCHAR chDigit = (TCHAR)(*_psz | 0x20);
        if (chDigit >= TEXT('0') && chDigit <= TEXT('9'))
        {
            uChar = uChar * 16 + chDigit - TEXT('0');
        }
        else if (chDigit >= TEXT('a') && chDigit <= TEXT('f'))
        {
            uChar = uChar * 16 + chDigit - TEXT('a') + 10;
        }
        else
        {
            return FALSE;
        }
        _psz++;
    }

    if (uChar == 0 || uChar > 0x10FFFF)
    {
        return FALSE;
    }
    if (uChar >= 0x10000)
    {
        _pszBuffer[(*pcch)++] = (TCHAR)(0xD800 + ((uChar - 0x10000) >> 10));
        uChar = 0xDC00 + ((uChar - 0x10000) & 0x3FF);
    }
    _pszBuffer[(*pcch)++] = (TCHAR)uChar;
    return TRUE;
}

// Puts the string in the buffer, and goes on right after it
//
// returns:
//      the length, or -1 if it has no end
int CYamlParser::_ReadQuoted()
{
    TCHAR chQuote = *_psz++;
    int cch = 0;
    for (;;)
    {
        TCHAR ch = *_psz;
        if (ch == TEXT('\0'))
        {
            return -1;
        }
        else if (ch == TEXT('\n'))
        {
            cch = _FoldBreak(cch);
        }
        else if (ch == chQuote)
        {
            _psz++;
            if (chQuote == TEXT('"') || *_psz != TEXT('\''))
            {
                _iColumn++;
                return cch;
            }
            _pszBuffer[cch++] = TEXT('\'');     // two of them stand for one
            _psz++;
        }
        else if (ch == TEXT('\\') && chQuote == TEXT('"'))
        {
            _psz++;
            if (*_psz == TEXT('\n'))
            {
                // The line goes on, without a space
                do
                {
                    _psz++;
                }
                while (_IsBlank(*_psz));
            }
            else if (!_ReadEscape(&cch))
            {
                return -1;
            }
        }
        else
        {
            _pszBuffer[cch++] = ch;
            _psz++;
        }
    }
}

YAMLNODE *CYamlParser::_ParsePlain(int iParent)
{
    int cch = 0;
    for (;;)
    {
        while (!_IsBreak(*_psz) && !(*_psz == TEXT('#') && cch > 0 && _IsBlank(_psz[-1])))
        {
            // A second key on the same line
            if (*_psz == TEXT(':') && (_IsBlank(_psz[1]) || _IsBreak(_psz[1])))
            {
                return NULL;
            }
            _pszBuffer[cch++] = *_psz++;
        }
        BOOL fComment = (*_psz == TEXT('#'));

        // See if the next line that isn't empty still belongs to it
        LPCTSTR psz = _psz;
        int iColumn = 0;
        while (!fComment && *psz == TEXT('\n'))
        {
            psz++;
            iColumn = 0;
            while (_IsBlank(*psz))
            {
                psz++;
                iColumn++;
            }
        }
        if (fComment || !*psz || iColumn <= iParent || *psz == TEXT('#'))
        {
            break;
        }
        cch = _FoldBreak(cch);
    }

    while (cch > 0 && _IsBlank(_pszBuffer[cch - 1]))
    {
        cch--;
    }
    _NextLine();
    return _NewScalar(_pszBuffer, cch, TRUE);
}

//***   CYamlParser::_ParseBlock
// NOTES
//  | keeps the line breaks, > turns them into spaces.  There can be a - to leave
//  out the last one, or a + to keep all of them.
YAMLNODE *CYamlParser::_ParseBlock(int iParent)
{
    BOOL fFold = (*_psz++ == TEXT('>'));
    TCHAR chKeep = TEXT('\0');
    int iIndent = -1;
    for (; !_IsBreak(*_psz) && !_IsBlank(*_psz); _psz++)
    {
        if (*_psz == TEXT('-') || *_psz == TEXT('+'))
        {
            chKeep = *_psz;
        }
        else if (*_psz >= TEXT('1') && *_psz <= TEXT('9'))
        {
            iIndent = max(iParent, 0) + *_psz - TEXT('0');
        }
        else
        {
            return NULL;
        }
    }
    if (!_IsRestEmpty())
    {
        return NULL;
    }
    while (!_IsBreak(*_psz))
    {
        _psz++;
    }

    int cch = 0;
    int cBreaks = 0;                // since the last line with something on it
    BOOL fMoreIndented = FALSE;     // that line, those don't get folded
    BOOL fFirst = TRUE;
    while (*_psz)
    {
        // At the end of a line, look at the next one
        LPCTSTR psz = _psz + 1;
        int iColumn = 0;
        while (*psz == TEXT(' ') && (iIndent < 0 || iColumn < iIndent))
        {
            psz++;
            iColumn++;
        }
        if (*psz == TEXT('\n') || (!*psz && psz > _psz + 1))
        {
            cBreaks++;
            _psz = psz;
            continue;
        }
        if (!*psz || iColumn <= iParent || (iIndent >= 0 && iColumn < iIndent))
        {
            break;
        }
        if (iIndent < 0)
        {
            iIndent = iColumn;
        }

        BOOL fMore = _IsBlank(*psz);
        if (fFirst)
        {
            for (int i = 0; i < cBreaks; i++)
            {
                _pszBuffer[cch++] = TEXT('\n');
            }
        }
        else if (fFold && !fMore && !fMoreIndented)
        {
            if (cBreaks == 0)
            {
                _pszBuffer[cch++] = TEXT(' ');
            }
            for (int i = 0; i < cBreaks; i++)
            {
                _pszBuffer[cch++] = TEXT('\n');
            }
        }
        else
        {
            for (int i = 0; i <= cBreaks; i++)
            {
                _pszBuffer[cch++] = TEXT('\n');
            }
        }

        while (!_IsBreak(*psz))
        {
            _pszBuffer[cch++] = *psz++;
        }
        _psz = psz;
        cBreaks = 0;
        fMoreIndented = fMore;
        fFirst = FALSE;
    }

    if (!fFirst && chKeep != TEXT('-'))
    {
        _pszBuffer[cch++] = TEXT('\n');
        for (int i = 0; i < cBreaks && chKeep == TEXT('+'); i++)
        {
            _pszBuffer[cch++] = TEXT('\n');
        }
    }
    _NextLine();
    return _NewScalar(_pszBuffer, cch, FALSE);
}

// Only with scalars in it
YAMLNODE *CYamlParser::_ParseFlowSequence()
{
    YAMLNODE *pnSequence = _NewNode(YN_SEQUENCE);
    YAMLNODE **ppnNext = pnSequence ? &pnSequence->pnFirst : NULL;
    BOOL fOK = (pnSequence != NULL);

    _psz++;
    while (fOK)
    {
        while (_IsBlank(*_psz) || *_psz == TEXT('\n'))
        {
            _psz++;
        }
        if (*_psz == TEXT(']'))
        {
            _psz++;
            break;
        }

        int cch = 0;
        BOOL fPlain = (*_psz != TEXT('"') && *_psz != TEXT('\''));
        if (!fPlain)
        {
            cch = _ReadQuoted();
        }
        else
        {
            while (!_IsBreak(*_psz) && !StrChr(TEXT(",[]{}#"), *_psz))
            {
                _pszBuffer[cch++] = *_psz++;
            }
            while (cch > 0 && _IsBlank(_pszBuffer[cch - 1]))
            {
                cch--;
            }
        }
        while (_IsBlank(*_psz) || *_psz == TEXT('\n'))
        {
            _psz++;
        }

        fOK = (cch > 0 || (cch == 0 && !fPlain)) && (*_psz == TEXT(',') || *_psz == TEXT(']'));
        if (fOK)
        {
            *ppnNext = _NewScalar(_pszBuffer, cch, fPlain);
            fOK = (*ppnNext != NULL);
            if (fOK)
            {
                ppnNext = &(*ppnNext)->pnNext;
            }
            if (*_psz == TEXT(','))
            {
                _psz++;
            }
        }
    }

    if (!fOK || !_EndLine())
    {
        Yaml_Free(pnSequence);
        return NULL;
    }
    return pnSequence;
}

//****************************************************************************

YAMLNODE *Yaml_Parse(LPCTSTR pszText)
{
    CYamlParser parser(pszText);
    return parser.Parse();
}

void Yaml_Free(YAMLNODE *pn)
{
    while (pn)
    {
        YAMLNODE *pnNext = pn->pnNext;
        Yaml_Free(pn->pnFirst);
        LocalFree(pn->pszKey);
        LocalFree(pn->pszValue);
        LocalFree(pn);
        pn = pnNext;
    }
}

const YAMLNODE *Yaml_Find(const YAMLNODE *pnMapping, LPCTSTR pszKey)
{
    const YAMLNODE *pn = pnMapping->pnFirst;
    while (pn && StrCmp(pn->pszKey, pszKey) != 0)
    {
        pn = pn->pnNext;
    }
    return pn;
}
