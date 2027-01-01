//---------------------------------------------------------------------------
// The part of YAML that mods use to describe their settings
//
// No anchors, tags, flow mappings or documents.
//---------------------------------------------------------------------------
#ifndef _YAML_H
#define _YAML_H

enum
{
    YN_SCALAR = 0,
    YN_SEQUENCE,
    YN_MAPPING
};

typedef struct tagYAMLNODE
{
    int     iType;                  // YN_*
    LPTSTR  pszKey;                 // NULL if the parent is not a mapping
    LPTSTR  pszValue;               // only for scalars
    BOOL    fPlain;                 // no quotes, so it may be a number and such
    struct tagYAMLNODE *pnFirst;    // children
    struct tagYAMLNODE *pnNext;     // sibling
} YAMLNODE;

// pszText may only have line feeds, no carriage returns.  Returns NULL if there
// is something in it that we can't handle.  Free it with Yaml_Free.
YAMLNODE *Yaml_Parse(LPCTSTR pszText);
void Yaml_Free(YAMLNODE *pn);

// NULL if there is no such key
const YAMLNODE *Yaml_Find(const YAMLNODE *pnMapping, LPCTSTR pszKey);

#endif  // _YAML_H
