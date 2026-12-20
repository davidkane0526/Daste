#pragma once
#include <array>
#include <cstdint>
#include <limits>

namespace dk::app {
// Deliberately no strings, handles, pointers, addresses, identities, profile
// settings or clip metadata. Adding a field requires a new wire contract.
enum class DiagnosticStatus : std::uint32_t { unavailable, live, stale, denied, invalid };
enum class ListenerState : std::uint32_t { unknown, running, paused, stopped };
enum class HostState : std::uint32_t { unknown, running, stopping };
struct NativeDiagnosticSnapshot {
 std::uint32_t version{},uptimeSeconds{},ageMs{};
 HostState host{};
 ListenerState listener{};
 std::uint32_t listenerRestarts{},syncWorkers{},syncOnline{};
 bool syncKnown{},syncEnabled{},syncFault{},trayVisible{};
 std::uint32_t handles{},workingSetMiB{};
 bool processKnown{};
 // Schema 2: private memory and Daste's own held sizes. Zero when unknown.
 std::uint32_t privateMiB{},privateWorkingSetMiB{},peakWorkingSetMiB{};
 std::uint32_t cardPreviewKiB{},openPreviewKiB{},renderCacheKiB{};
};
struct NativeDiagnosticResult {
 DiagnosticStatus status=DiagnosticStatus::unavailable;
 NativeDiagnosticSnapshot snapshot{};
};
struct DiagnosticSyncStats {
 std::uint32_t workers{},online{};
 bool known{},enabled{},fault{};
};
inline ListenerState diagnosticListener(bool running,bool requested,bool connected)noexcept{
 if(!running)return ListenerState::stopped;
 if(!requested)return ListenerState::paused;
 return connected?ListenerState::running:ListenerState::unknown;
}
namespace diagnostic_wire {
// Windows peers exchange exactly these little-endian words, not struct
// memory. Sample ticks stay on the local bridge and never reach MCP.
using Frame=std::array<std::uint32_t,20>;
static_assert(sizeof(Frame)==80);
inline constexpr std::uint32_t magic=0x31474444, schema=2, maxAgeMs=2500;
inline std::uint32_t bounded(std::uint64_t value)noexcept{
 constexpr auto cap=(std::numeric_limits<std::uint32_t>::max)();
 return value>cap?cap:static_cast<std::uint32_t>(value);
}
inline Frame encode(const NativeDiagnosticSnapshot& s,std::uint64_t tick)noexcept{
 return {magic,schema,s.version,s.uptimeSeconds,static_cast<std::uint32_t>(tick),
         static_cast<std::uint32_t>(tick>>32),static_cast<std::uint32_t>(s.host),
         static_cast<std::uint32_t>(s.listener),s.listenerRestarts,s.syncWorkers,s.syncOnline,
         (s.syncKnown?1u:0u)|(s.syncEnabled?2u:0u)|(s.syncFault?4u:0u)|
         (s.trayVisible?8u:0u)|(s.processKnown?16u:0u),s.handles,s.workingSetMiB,
         s.privateMiB,s.privateWorkingSetMiB,s.peakWorkingSetMiB,
         s.cardPreviewKiB,s.openPreviewKiB,s.renderCacheKiB};
}
inline NativeDiagnosticResult decode(const Frame& f,std::uint64_t now)noexcept{
 const auto tick=(std::uint64_t{f[5]}<<32)|f[4];
 const auto flags=f[11];
 if(f[0]!=magic||f[1]!=schema||!f[2]||f[2]>1000000||!tick||now<tick||
    f[6]<1||f[6]>2||f[7]>3||f[8]>1||f[9]>8||f[10]>f[9]||flags>31||
    (!(flags&1)&&(f[9]||(flags&6)))||(!(flags&2)&&f[10])||((flags&2)&&!f[9])||
    (!(flags&16)&&(f[12]||f[13]||f[14]||f[15]||f[16]||f[17]||f[18]||f[19])))return {DiagnosticStatus::invalid,{}};
 if(now-tick>maxAgeMs)return {DiagnosticStatus::stale,{}};
 return {DiagnosticStatus::live,
         {f[2],f[3],static_cast<std::uint32_t>(now-tick),static_cast<HostState>(f[6]),
          static_cast<ListenerState>(f[7]),f[8],f[9],f[10],bool(flags&1),bool(flags&2),
          bool(flags&4),bool(flags&8),f[12],f[13],bool(flags&16),
          f[14],f[15],f[16],f[17],f[18],f[19]}};
}
}
}
