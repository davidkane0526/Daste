#pragma once
#include "AdbTls.h"

namespace dk::sync::adb {
enum class PairingResult {
    paired,
    wrongPassword,   // mistyped code, or someone in between
    connectionLost,
    protocolError
};

struct PairingOutcome {
    PairingResult result = PairingResult::connectionLost;
    std::string deviceId;   // the phone's own id, also in its network announcements
};

// Android 11+ wireless-debugging pairing over an open connection to the
// pairing port. `password` is the six-digit code or the QR password. The phone
// accepts one attempt per code. `label` is shown in its list of paired devices.
PairingOutcome pairWithPhone(std::unique_ptr<apple::IByteStream> transport, const AdbKey& key,
                             std::string_view password, std::string_view label, int timeoutMs = 15000);
} // namespace dk::sync::adb
