#pragma once
#include <cstdint>
#include <optional>
#include <vector>
namespace dk::sync {
class PayloadProtector {
public:
 virtual ~PayloadProtector() = default;
 virtual std::optional<std::vector<std::uint8_t>> protect(const std::vector<std::uint8_t>& plaintext) const = 0;
 virtual std::optional<std::vector<std::uint8_t>> unprotect(const std::vector<std::uint8_t>& ciphertext) const = 0;
};
}
