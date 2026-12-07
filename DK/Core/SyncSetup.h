#pragma once
#include "DeviceIdentity.h"
#include <cstddef>
#include <utility>
#include <vector>

namespace dk::core {
// Setup-only candidates, NOT enrolled trust. No transport accepts this list.
// Never persists or exports private keys or clipboard data.
class SyncSetup {
    std::vector<PairCandidate> drafts_;
public:
    static constexpr std::size_t limit=8;
    const std::vector<PairCandidate>& drafts() const noexcept { return drafts_; }
    bool add(PairCandidate candidate) {
        if(drafts_.size()>=limit||!validIdentity(candidate.device)||!validDeviceName(candidate.name))return false;
        for(const auto& d:drafts_)if(d.device.id==candidate.device.id||d.device.pin==candidate.device.pin)return false;
        drafts_.push_back(std::move(candidate));return true;
    }
    bool rename(std::size_t index,std::string name) {
        if(index>=drafts_.size()||!validDeviceName(name))return false;
        drafts_[index].name=std::move(name);return true;
    }
    bool remove(std::size_t index) {
        if(index>=drafts_.size())return false;
        drafts_.erase(drafts_.begin()+static_cast<std::ptrdiff_t>(index));return true;
    }
    void clear() noexcept { drafts_.clear(); }
};
}
