#pragma once
#include <atomic>
namespace dk::app {
// Protect the original copy worker while the explicitly authorized native
// trial owns capture. Never changes the persisted legacy capture preference.
inline std::atomic_bool nativeTrialOwnsCapture{false};
}
