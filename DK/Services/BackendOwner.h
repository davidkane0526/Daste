#pragma once
#include "ApplicationBackend.h"
#include <stdexcept>
namespace dk {
// Explicit selection at host composition, immutable for its lifetime.
// Workers must be drained before host destruction. No mutable singleton
// rebinding, no two simultaneously active clipboard providers.
class BackendOwner{
 std::unique_ptr<IApplicationBackend> provider_;
public:
 explicit BackendOwner(std::unique_ptr<IApplicationBackend> provider):provider_(std::move(provider)){
  if(!provider_)throw std::invalid_argument("Missing application backend");
 }
 BackendOwner(const BackendOwner&)=delete;
 BackendOwner& operator=(const BackendOwner&)=delete;
 IApplicationBackend& backend()const noexcept{return *provider_;}
};
}
