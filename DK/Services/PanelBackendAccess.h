#pragma once
#include "ApplicationBackend.h"
namespace dk {
// The panel's data access depends only on the selected provider. Native
// window/rendering and legacy settings remain host-side. No runtime rebinding.
class PanelBackendAccess{
 IApplicationBackend& backend_;
public:
 explicit PanelBackendAccess(IApplicationBackend& backend):backend_(backend){}
 IApplicationBackend& provider()const noexcept{return backend_;}
 std::shared_ptr<IHistoryReadSession> reader(std::string scope)const{return backend_.openReadSession(std::move(scope));}
 std::unique_ptr<IHistoryViewRepository> history(std::string scope)const{return backend_.openHistory(std::move(scope));}
 std::unique_ptr<IClipboardLoadPort> loader(std::u16string_view script={})const{return backend_.clipboardLoader(script);}
};
}
