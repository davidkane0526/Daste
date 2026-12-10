#pragma once
#include <cstdint>
namespace dk::app {
// Owner-thread lifecycle. Each stage must be safe to stop after a partial
// start. No callbacks into a destroyed UI; no implicit legacy fallback.
class INativeApplicationParts {
public:
 virtual ~INativeApplicationParts()=default;
 virtual bool openUi()=0;
 virtual bool openShell()=0;
 virtual bool openCapture()=0;
 virtual void closeCapture()noexcept=0;
 virtual void closeShell()noexcept=0;
 virtual void closeUi()noexcept=0;
};
enum class NativeApplicationState:std::uint8_t { cold, starting, running, stopping, stopped, failed };
class NativeApplicationLifecycle {
 INativeApplicationParts& parts_;
 NativeApplicationState state_=NativeApplicationState::cold;
 bool ui_=false,shell_=false,capture_=false;
 void drain()noexcept{
  if(capture_){parts_.closeCapture();capture_=false;}
  if(shell_){parts_.closeShell();shell_=false;}
  if(ui_){parts_.closeUi();ui_=false;}
 }
public:
 explicit NativeApplicationLifecycle(INativeApplicationParts& parts):parts_(parts){}
 NativeApplicationLifecycle(const NativeApplicationLifecycle&)=delete;
 NativeApplicationLifecycle& operator=(const NativeApplicationLifecycle&)=delete;
 ~NativeApplicationLifecycle(){stop();}
 NativeApplicationState state()const noexcept{return state_;}
 bool start(bool authorized,bool legacyStopped)noexcept{
  if(state_!=NativeApplicationState::cold||!authorized||!legacyStopped)return false;
  state_=NativeApplicationState::starting;
  try{
   ui_=true;if(parts_.openUi()){
    shell_=true;if(parts_.openShell()){
     capture_=true;if(parts_.openCapture()){state_=NativeApplicationState::running;return true;}
    }
   }
  }catch(...){}
  drain();state_=NativeApplicationState::failed;return false;
 }
 bool stop()noexcept{
  if(state_!=NativeApplicationState::running)return false;
  state_=NativeApplicationState::stopping;drain();state_=NativeApplicationState::stopped;return true;
 }
};
}
