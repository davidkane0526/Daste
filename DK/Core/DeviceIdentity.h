#pragma once
#include <string>
#include <string_view>

namespace dk::core {
// C++17-compatible identity and validation, shared by native UI and C++20 transport.
inline bool validWireId(std::string_view s) noexcept {
    if (s.empty() || s.size()>128) return false;
    for (unsigned char c:s)
        if (!((c>='a'&&c<='z') || (c>='A'&&c<='Z') ||
              (c>='0'&&c<='9') || c=='-' || c=='_')) return false;
    return true;
}
// Identity uses the exact SHA-256 DER certificate pin, not an address or display name.
struct DeviceIdentity {
    std::string id, pin;
    bool operator==(const DeviceIdentity& other) const noexcept {return id==other.id&&pin==other.pin;}
    bool operator!=(const DeviceIdentity& other) const noexcept {return !(*this==other);}
};
inline bool validPin(std::string_view pin) noexcept {
    if (pin.size()!=64) return false;
    for (char v:pin) if (!((v>='0'&&v<='9')||(v>='a'&&v<='f'))) return false;
    return true;
}
inline bool validIdentity(const DeviceIdentity& device) noexcept {
    return validWireId(device.id)&&validPin(device.pin);
}
inline bool validDeviceName(std::string_view name) noexcept {
    if (name.empty()||name.size()>128) return false;
    for (unsigned char v:name) if (v<32||v==127) return false;
    return true;
}
struct PairCandidate {
    DeviceIdentity device;
    std::string name;
};
}
