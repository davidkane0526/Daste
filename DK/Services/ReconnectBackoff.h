#pragma once
#include <chrono>
#include <cstdint>
namespace dk::sync {
// Bounded deterministic exponential backoff. Clock-independent; caller waits
// with a monotonic clock and cancellation. Reset only after a verified heartbeat.
class ReconnectBackoff {
 unsigned failures_=0;
public:
 std::chrono::milliseconds failed() noexcept {
  const auto shift=failures_<6?failures_:6;
  if(failures_<6)++failures_;
  const auto ms=500u<<shift;
  return std::chrono::milliseconds(ms>30000u?30000u:ms);
 }
 void verified() noexcept {failures_=0;}
};
}
