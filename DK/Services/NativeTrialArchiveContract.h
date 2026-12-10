#pragma once
#include "NativeTrialLifecycle.h"
#include "ApplicationBackend.h"
#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
namespace dk::app {
class INativeTrialSession:public INativeTrialCapture {
public:
 virtual std::string historyPathUtf8()const=0;
 virtual std::string sidecarPathUtf8()const=0;
 virtual std::shared_ptr<IHistoryReadSession> reader()=0;
 virtual std::unique_ptr<IHistoryViewRepository> repository()=0;
 virtual std::unique_ptr<IClipboardLoadPort> loader()=0;
 virtual std::optional<HistoryEditRequest> prepareEdit(std::int64_t,std::u16string_view,const std::string&,const PreviewSnapshot&)=0;
};
}
