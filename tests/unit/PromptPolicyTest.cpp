#include "PromptPolicy.h"
using dk::promptPolicy;
static_assert(promptPolicy(MB_OK).defaultId==IDOK);
static_assert(promptPolicy(MB_OKCANCEL).closeId==IDCANCEL);
static_assert(promptPolicy(MB_OKCANCEL).defaultId==IDCANCEL);
static_assert(promptPolicy(MB_YESNO|MB_ICONWARNING).count==2);
static_assert(promptPolicy(MB_YESNO).defaultId==IDNO);
static_assert(promptPolicy(MB_YESNO).closeId==IDNO);
static_assert(!promptPolicy(MB_YESNO).accepts(IDCANCEL));
static_assert(promptPolicy(MB_YESNOCANCEL|MB_DEFBUTTON2).defaultId==IDNO);
static_assert(promptPolicy(MB_YESNOCANCEL|MB_DEFBUTTON3).defaultId==IDCANCEL);
static_assert(promptPolicy(MB_YESNOCANCEL).defaultId==IDCANCEL);
static_assert(promptPolicy(MB_YESNOCANCEL).closeId==IDCANCEL);
static_assert(promptPolicy(MB_YESNOCANCEL).accepts(IDYES));
static_assert(promptPolicy(MB_YESNOCANCEL).accepts(IDNO));
static_assert(promptPolicy(MB_YESNOCANCEL).accepts(IDCANCEL));
static_assert(!promptPolicy(MB_YESNOCANCEL).accepts(0));
static_assert(promptPolicy(MB_RETRYCANCEL).count==0);
int main(){return 0;}
