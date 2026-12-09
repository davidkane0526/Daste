#pragma once
#include <cstdint>
namespace dk {
enum class BackendTrialPhase : std::uint8_t { legacy, prepared, armed, running, accepted, rolledBack };
enum class BackendTrialEvent : std::uint8_t { prepare, arm, begin, accept, rollback };
struct BackendTrialGates{
 bool sourcePreserved=false,archiveVerified=false,explicitConsent=false,legacyStopped=false,portsReady=false,syncIsolated=false,formatParity=false;
};
inline bool backendTrialReady(const BackendTrialGates& g)noexcept{return g.sourcePreserved&&g.archiveVerified&&g.explicitConsent&&g.legacyStopped&&g.portsReady&&g.syncIsolated&&g.formatParity;}
inline bool backendTrialTransition(BackendTrialPhase& phase,BackendTrialEvent event,const BackendTrialGates& gates={})noexcept{
 using P=BackendTrialPhase;using E=BackendTrialEvent;
 if(event==E::rollback&&phase!=P::legacy){phase=P::rolledBack;return true;}
 if(event==E::prepare&&(phase==P::legacy||phase==P::rolledBack)&&gates.sourcePreserved&&gates.archiveVerified){phase=P::prepared;return true;}
 if(event==E::arm&&phase==P::prepared&&backendTrialReady(gates)){phase=P::armed;return true;}
 if(event==E::begin&&phase==P::armed&&backendTrialReady(gates)){phase=P::running;return true;}
 if(event==E::accept&&phase==P::running&&backendTrialReady(gates)){phase=P::accepted;return true;}
 return false;
}
// A prior running marker is an interrupted trial, not authorization.
// Even accepted state needs fresh process-local capability checks.
inline bool selectNativeAtStartup(BackendTrialPhase phase,const BackendTrialGates& gates)noexcept{return (phase==BackendTrialPhase::armed||phase==BackendTrialPhase::accepted)&&backendTrialReady(gates);}
}
