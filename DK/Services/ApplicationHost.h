#pragma once
#include <cstdint>
namespace dk {
// Owner-thread lifecycle. No implicit worker ownership or native handles.
// Each host invocation must stop services before destroying its UI/host.
enum class HostPhase { cold, starting, running, stopping, stopped };
class HostLifecycle{
 HostPhase phase_=HostPhase::cold;
public:
 HostPhase phase()const noexcept{return phase_;}
 template<class Start> bool start(Start&& startServices){
  if(phase_!=HostPhase::cold)return false;
  phase_=HostPhase::starting;
  try{startServices();phase_=HostPhase::running;return true;}
  catch(...){phase_=HostPhase::running;throw;} // caller must drain partial start
 }
 template<class Stop> bool stop(Stop&& stopServices){
  if(phase_!=HostPhase::running&&phase_!=HostPhase::cold)return false;
  phase_=HostPhase::stopping;
  try{stopServices();phase_=HostPhase::stopped;return true;}
  catch(...){phase_=HostPhase::running;throw;}
 }
};
// A menu command is host-local and opaque; only dispatch a selected nonzero ID.
class ITrayCommandPort{
public:
 virtual ~ITrayCommandPort()=default;
 virtual bool dispatch(std::uint32_t command)noexcept=0;
};
inline bool dispatchTraySelection(ITrayCommandPort& port,std::uint32_t selection)noexcept{return selection&&port.dispatch(selection);}
enum class StartupState { disabled, enabled, otherOrUnavailable };
enum class StartupChange { changed, unavailable, failed };
class IStartupPort{
public:
 virtual ~IStartupPort()=default;
 virtual StartupState state()=0;
 virtual bool canChange(StartupState)const noexcept{return true;}
 // Explicit confirmation to remove a foreign/mismatched entry remains UI work.
 virtual StartupChange setEnabled(bool enabled)=0;
};
class ICaptureControl{
public:
 virtual ~ICaptureControl()=default;
 virtual bool requested()=0;
 virtual bool connected()=0;
 virtual void setRequested(bool)=0;
};
}
