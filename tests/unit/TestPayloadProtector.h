#pragma once
#include "PayloadProtector.h"
namespace dk::sync::test {
class TestPayloadProtector final : public PayloadProtector {
public:
 std::optional<std::vector<std::uint8_t>> protect(const std::vector<std::uint8_t>& in) const override {
  if(in.empty())return {};
  std::vector<std::uint8_t> out;out.reserve(in.size()+1);out.push_back(0xd5);
  for(auto b:in)out.push_back(static_cast<std::uint8_t>(b^0xa5));return out;
 }
 std::optional<std::vector<std::uint8_t>> unprotect(const std::vector<std::uint8_t>& in) const override {
  if(in.size()<2||in[0]!=0xd5)return {};
  std::vector<std::uint8_t> out;out.reserve(in.size()-1);
  for(std::size_t i=1;i<in.size();++i)out.push_back(static_cast<std::uint8_t>(in[i]^0xa5));return out;
 }
};
}
