#pragma once
#include "ApplicationBackend.h"
#include <cstdint>
#include <memory>
#include <optional>
#include <utility>
#include <string>
#include <string_view>

namespace dk::app {
class INativeTrialCapture {
public:
 virtual ~INativeTrialCapture()=default;
 virtual bool valid()noexcept=0;
 virtual bool startCapture()noexcept=0;
 virtual bool capturing()const noexcept=0;
 virtual void stopCapture()noexcept=0;
};
class INativeTrialSession:public INativeTrialCapture {
public:
 virtual std::string historyPathUtf8()const=0;
 virtual std::string sidecarPathUtf8()const=0;
 virtual std::shared_ptr<IHistoryReadSession> reader()=0;
 virtual std::unique_ptr<IHistoryViewRepository> repository()=0;
 virtual std::unique_ptr<IClipboardLoadPort> loader()=0;
 virtual std::optional<HistoryEditRequest> prepareEdit(std::int64_t,std::u16string_view,const std::string&,const PreviewSnapshot&)=0;
};
enum class NativeTrialState:std::uint8_t{inactive,starting,active,stopping,failed};
// Single-owner-thread lifecycle coordinator; no Win32/MFC, path or settings dependency.
class NativeTrialController {
 std::shared_ptr<INativeTrialCapture> capture_;
 NativeTrialState state_=NativeTrialState::inactive;
 std::uint64_t generation_=0;
public:
 NativeTrialController()=default;
 NativeTrialController(const NativeTrialController&)=delete;
 NativeTrialController& operator=(const NativeTrialController&)=delete;
 bool start(std::shared_ptr<INativeTrialCapture> candidate,bool legacyRequested,bool legacyConnected)noexcept{
  if(state_==NativeTrialState::starting||state_==NativeTrialState::active||state_==NativeTrialState::stopping)return false;
  state_=NativeTrialState::starting;
  if(!candidate||legacyRequested||legacyConnected||!candidate->valid()){state_=NativeTrialState::failed;return false;}
  bool started=false;try{started=candidate->startCapture();}catch(...){started=false;}
  if(!started||!candidate->valid()||!candidate->capturing()){
   candidate->stopCapture();state_=NativeTrialState::failed;return false;
  }
  capture_=std::move(candidate);state_=NativeTrialState::active;++generation_;return true;
 }
 bool active()const noexcept{return state_==NativeTrialState::active&&capture_&&capture_->capturing();}
 bool owns(const INativeTrialCapture* candidate)const noexcept{return capture_&&capture_.get()==candidate;}
 NativeTrialState state()const noexcept{return state_;}
 std::uint64_t generation()const noexcept{return generation_;}
 bool stop()noexcept{
  if(state_==NativeTrialState::starting||state_==NativeTrialState::stopping)return false;
  if(capture_){state_=NativeTrialState::stopping;capture_->stopCapture();capture_.reset();state_=NativeTrialState::inactive;++generation_;return true;}
  const bool failed=state_==NativeTrialState::failed;state_=NativeTrialState::inactive;return failed;
 }
};
}
