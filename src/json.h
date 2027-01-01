//---------------------------------------------------------------------------
// Reads JSON from front to back, without keeping any of it in memory
//
//      CJsonReader json(pch, cch);
//      if (json.BeginObject())
//      {
//          while (json.NextMember(szName, ARRAYSIZE(szName)))
//          {
//              // read the value with one of the others, or Skip it
//          }
//      }
//      if (json.IsValid()) ...
//
// After an error everything returns FALSE, so that all of the loops come to an
// end.
//---------------------------------------------------------------------------
#ifndef _JSON_H
#define _JSON_H

class CJsonReader
{
public:
    // UTF-8.  The text has to stay around for as long as we do.
    CJsonReader(const char *pch, UINT cch);

    BOOL BeginObject();
    BOOL NextMember(LPTSTR pszName, int cchName);
    BOOL BeginArray();
    BOOL NextElement();

    // A string, or the text of a number, true, false or null.  What doesn't fit
    // is cut off.  Objects and arrays are skipped, and return FALSE.
    BOOL ReadValue(LPTSTR pszValue, int cchValue);
    BOOL ReadNumber(double *pd);

    // A string of any length, in UTF-8.  Free it with LocalFree, it isn't terminated.
    // An empty one is NULL.
    BOOL ReadUtf8(char **ppch, UINT *pcch);
    void Skip();

    // First character of the next value, which says what it is.  0 at the end.
    char Peek();

    // Whether there were no errors, and nothing is left
    BOOL IsValid();

private:
    BOOL _Fail();
    void _SkipSpace();
    BOOL _Begin(char ch);
    BOOL _Next(char chEnd);
    BOOL _ReadString(LPTSTR psz, int cch);
    BOOL _ReadEscape(TCHAR *pch);
    UINT _ReadChar();

    const char  *_pch;
    const char  *_pchEnd;
    BOOL        _fFirst;            // right after a BeginXxx, there is no comma
    BOOL        _fFailed;
};

//
// The other way around, with a line for every value
//
//      CJsonWriter json;
//      json.BeginObject();
//      json.WriteName(TEXT("name"));
//      json.WriteString(szName);
//      json.EndObject();
//      LPTSTR psz = json.Detach();
//
class CJsonWriter
{
public:
    CJsonWriter();
    ~CJsonWriter();

    void BeginObject() { _Begin(TEXT('{')); }
    void EndObject() { _End(TEXT('}')); }
    void BeginArray() { _Begin(TEXT('[')); }
    void EndArray() { _End(TEXT(']')); }
    void WriteName(LPCTSTR pszName);
    void WriteString(LPCTSTR psz);
    void WriteNumber(LPCTSTR pszNumber);
    void WriteUtf8(const char *pch, UINT cch);

    // Free it with LocalFree.  NULL if there wasn't enough memory for all of it.
    LPTSTR Detach();

    // Replaces the file, in UTF-8.  Returns an error code.  Afterwards there is
    // nothing left in here.
    LONG Save(LPCTSTR pszPath);

private:
    void _AddChar(TCHAR ch);
    void _AddText(LPCTSTR psz);
    void _AddQuoted(LPCTSTR psz);
    void _AddLine();
    void _Separate();
    void _Begin(TCHAR ch);
    void _End(TCHAR ch);

    LPTSTR      _psz;
    int         _cch;
    int         _cchAllocated;
    int         _cDepth;
    BOOL        _fFirst;            // right after a BeginXxx
    BOOL        _fAfterName;
    BOOL        _fFailed;
};

#endif  // _JSON_H
