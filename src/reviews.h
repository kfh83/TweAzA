//---------------------------------------------------------------------------
// What other people think about a mod, from the web site
//---------------------------------------------------------------------------
#ifndef _REVIEWS_H
#define _REVIEWS_H

class CHtml;

//-----------------------------------------------------------------------------
// DESCRIPTION:  Makes a page with all of the reviews, for CReadme::SetHtml.
//
// PARAMETERS:   1. pch, cch - /reviews/<id of the mod>.json from SZ_MODSHOST
//               2. pszId - the mod, for the link to its web page
//               3. phtml - the page gets added to this
//
// RETURN:       Number of reviews without the replies, or -1 if there is
//               something wrong with the file.
//-----------------------------------------------------------------------------
int Reviews_MakePage(const char *pch, UINT cch, LPCTSTR pszId, CHtml *phtml);

#endif  // _REVIEWS_H
