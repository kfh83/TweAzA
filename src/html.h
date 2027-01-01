//---------------------------------------------------------------------------
// Buffer that an HTML page is put together in, as UTF-8
//---------------------------------------------------------------------------
#ifndef _HTML_H
#define _HTML_H

class CHtml
{
public:
    CHtml();
    ~CHtml();

    // Markup
    void Add(LPCSTR psz);
    void AddRaw(const char *pch, UINT cch);

    // Text, the characters that mean something in HTML get escaped
    void AddText(const char *pch, UINT cch);
    void AddText(LPCTSTR psz);

    // Never adds any markup that is in the text itself.  Links and images that
    // don't go to a web site lose their address.
    void AddMarkdown(const char *pch, UINT cch);

    // The same for HTML from somewhere else.  Only the tags for formatting get
    // through, and nothing can stay open at the end.
    void AddHtml(LPCWSTR psz);

    // Just the text if it doesn't go to a web site
    void AddLink(LPCWSTR pszUrl, LPCWSTR pszText);

    const BYTE *GetData() const { return (const BYTE *)_pch; }
    UINT GetLength() const { return _cch; }

    // Free it with LocalFree.  There is nothing left in here afterwards.
    char *Detach();

    // FALSE if there was not enough memory for all of it
    BOOL IsValid() const { return !_fFailed; }

private:
    void _AddHtml(const char *pch, const char *pchEnd);

    char        *_pch;
    UINT        _cch;
    UINT        _cchMax;
    BOOL        _fFailed;
};

#endif  // _HTML_H
