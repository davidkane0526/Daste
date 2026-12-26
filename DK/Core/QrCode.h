#pragma once
#include <algorithm>
#include <array>
#include <cstdint>
#include <cstdlib>
#include <optional>
#include <span>
#include <string_view>
#include <vector>

// A small QR encoder (ISO/IEC 18004): byte mode, error correction level M,
// versions 1 to 10, which is up to 213 bytes. Written for the wireless
// debugging pairing code; not a general barcode library.
namespace dk::core {
class QrCode {
public:
    static std::optional<QrCode> encode(std::string_view text) {
        for (int version = 1; version <= 10; ++version) {
            const std::size_t capacity = static_cast<std::size_t>(dataCodewords(version)) * 8;
            const std::size_t lengthBits = version < 10 ? 8 : 16;
            if (4 + lengthBits + text.size() * 8 > capacity) continue;
            QrCode code(version);
            code.drawData(code.codewords(text, lengthBits, capacity / 8));
            code.chooseMask();
            return code;
        }
        return {};
    }

    int size() const noexcept { return size_; }
    bool dark(int x, int y) const noexcept {
        return x >= 0 && y >= 0 && x < size_ && y < size_ && modules_[at(x, y)] != 0;
    }

private:
    explicit QrCode(int version)
        : version_(version), size_(17 + 4 * version), modules_(static_cast<std::size_t>(size_) * size_),
          fixed_(modules_.size()) {
        for (int i = 0; i < size_; ++i) {
            set(6, i, i % 2 == 0);
            set(i, 6, i % 2 == 0);
        }
        finder(3, 3);
        finder(size_ - 4, 3);
        finder(3, size_ - 4);
        if (version >= 2) {
            const int last = size_ - 7, middle = version < 7 ? last : (last + 6 + 1) / 2 + ((last + 6) / 2) % 2;
            const std::array<int, 3> centers{6, middle, last};
            for (int x : centers) for (int y : centers) {
                if ((x == 6 && y == 6) || (x == 6 && y == last) || (x == last && y == 6)) continue;
                for (int dy = -2; dy <= 2; ++dy) for (int dx = -2; dx <= 2; ++dx)
                    set(x + dx, y + dy, (std::max)(std::abs(dx), std::abs(dy)) != 1);
            }
        }
        format(0);
        if (version >= 7) {
            int rest = version;
            for (int i = 0; i < 12; ++i) rest = (rest << 1) ^ ((rest >> 11) * 0x1F25);
            const int bits = version << 12 | rest;
            for (int i = 0; i < 18; ++i) {
                const int a = size_ - 11 + i % 3, b = i / 3;
                set(a, b, (bits >> i & 1) != 0);
                set(b, a, (bits >> i & 1) != 0);
            }
        }
    }

    static int eccPerBlock(int version) {
        constexpr std::array<int, 10> table{10, 16, 26, 18, 24, 16, 18, 22, 22, 26};
        return table[static_cast<std::size_t>(version - 1)];
    }
    static int blockCount(int version) {
        constexpr std::array<int, 10> table{1, 1, 1, 2, 2, 4, 4, 4, 5, 5};
        return table[static_cast<std::size_t>(version - 1)];
    }
    static int totalCodewords(int version) {
        constexpr std::array<int, 10> table{26, 44, 70, 100, 134, 172, 196, 242, 292, 346};
        return table[static_cast<std::size_t>(version - 1)];
    }
    static int dataCodewords(int version) { return totalCodewords(version) - eccPerBlock(version) * blockCount(version); }

    std::size_t at(int x, int y) const noexcept { return static_cast<std::size_t>(y) * size_ + x; }
    void set(int x, int y, bool on) {
        modules_[at(x, y)] = on;
        fixed_[at(x, y)] = 1;
    }
    void finder(int cx, int cy) {
        for (int dy = -4; dy <= 4; ++dy) for (int dx = -4; dx <= 4; ++dx) {
            const int x = cx + dx, y = cy + dy, ring = (std::max)(std::abs(dx), std::abs(dy));
            if (x >= 0 && y >= 0 && x < size_ && y < size_) set(x, y, ring != 2 && ring != 4);
        }
    }
    void format(int mask) {
        // Level M is 00, so the data is the mask alone.
        int rest = mask;
        for (int i = 0; i < 10; ++i) rest = (rest << 1) ^ ((rest >> 9) * 0x537);
        const int bits = (mask << 10 | rest) ^ 0x5412;
        const auto bit = [&](int i) { return (bits >> i & 1) != 0; };
        for (int i = 0; i <= 5; ++i) set(8, i, bit(i));
        set(8, 7, bit(6));
        set(8, 8, bit(7));
        set(7, 8, bit(8));
        for (int i = 9; i < 15; ++i) set(14 - i, 8, bit(i));
        for (int i = 0; i < 8; ++i) set(size_ - 1 - i, 8, bit(i));
        for (int i = 8; i < 15; ++i) set(8, size_ - 15 + i, bit(i));
        set(8, size_ - 8, true);
    }

    static std::uint8_t multiply(std::uint8_t a, std::uint8_t b) {
        int out = 0;
        for (int i = 7; i >= 0; --i) out = (out << 1) ^ ((out >> 7) * 0x11D) ^ ((b >> i & 1) * a);
        return static_cast<std::uint8_t>(out);
    }

    std::vector<std::uint8_t> codewords(std::string_view text, std::size_t lengthBits, std::size_t capacity) const {
        std::vector<std::uint8_t> data;
        std::uint32_t held = 0;
        int count = 0;
        const auto put = [&](std::uint32_t value, int bits) {
            for (int i = bits - 1; i >= 0; --i) {
                held = held << 1 | (value >> i & 1);
                if (++count == 8) { data.push_back(static_cast<std::uint8_t>(held)); held = 0; count = 0; }
            }
        };
        put(4, 4);
        put(static_cast<std::uint32_t>(text.size()), static_cast<int>(lengthBits));
        for (unsigned char c : text) put(c, 8);
        put(0, 4);  // length plus terminator always end on a byte boundary here
        for (bool even = true; data.size() < capacity; even = !even) data.push_back(even ? 0xEC : 0x11);
        data.resize(capacity);

        const int blocks = blockCount(version_), ecc = eccPerBlock(version_);
        const int shortSize = static_cast<int>(capacity) / blocks, longBlocks = static_cast<int>(capacity) % blocks;
        std::vector<std::uint8_t> divisor(static_cast<std::size_t>(ecc));
        divisor.back() = 1;
        for (std::uint8_t root = 1, i = 0; i < ecc; ++i, root = multiply(root, 2)) {
            for (std::size_t j = 0; j < divisor.size(); ++j) {
                divisor[j] = multiply(divisor[j], root);
                if (j + 1 < divisor.size()) divisor[j] ^= divisor[j + 1];
            }
        }
        std::vector<std::vector<std::uint8_t>> parts, checks;
        std::size_t next = 0;
        for (int b = 0; b < blocks; ++b) {
            const std::size_t length = static_cast<std::size_t>(shortSize + (b >= blocks - longBlocks ? 1 : 0));
            parts.emplace_back(data.begin() + next, data.begin() + next + length);
            next += length;
            std::vector<std::uint8_t> rest(static_cast<std::size_t>(ecc));
            for (std::uint8_t value : parts.back()) {
                const std::uint8_t factor = value ^ rest.front();
                rest.erase(rest.begin());
                rest.push_back(0);
                for (std::size_t j = 0; j < rest.size(); ++j) rest[j] ^= multiply(divisor[j], factor);
            }
            checks.push_back(std::move(rest));
        }
        std::vector<std::uint8_t> out;
        for (int i = 0; i <= shortSize; ++i)
            for (const auto& part : parts) if (i < static_cast<int>(part.size())) out.push_back(part[static_cast<std::size_t>(i)]);
        for (int i = 0; i < ecc; ++i) for (const auto& check : checks) out.push_back(check[static_cast<std::size_t>(i)]);
        return out;
    }

    void drawData(const std::vector<std::uint8_t>& bytes) {
        std::size_t i = 0;
        for (int right = size_ - 1; right >= 1; right -= 2) {
            if (right == 6) right = 5;
            for (int step = 0; step < size_; ++step) for (int j = 0; j < 2; ++j) {
                const int x = right - j;
                const bool up = ((right + 1) & 2) == 0;
                const int y = up ? size_ - 1 - step : step;
                if (fixed_[at(x, y)] || i >= bytes.size() * 8) continue;
                modules_[at(x, y)] = bytes[i / 8] >> (7 - i % 8) & 1;
                ++i;
            }
        }
    }
    void applyMask(int mask) {
        for (int y = 0; y < size_; ++y) for (int x = 0; x < size_; ++x) {
            if (fixed_[at(x, y)]) continue;
            bool flip = false;
            switch (mask) {
            case 0: flip = (x + y) % 2 == 0; break;
            case 1: flip = y % 2 == 0; break;
            case 2: flip = x % 3 == 0; break;
            case 3: flip = (x + y) % 3 == 0; break;
            case 4: flip = (x / 3 + y / 2) % 2 == 0; break;
            case 5: flip = x * y % 2 + x * y % 3 == 0; break;
            case 6: flip = (x * y % 2 + x * y % 3) % 2 == 0; break;
            default: flip = ((x + y) % 2 + x * y % 3) % 2 == 0; break;
            }
            if (flip) modules_[at(x, y)] ^= 1;
        }
    }
    int penalty() const {
        int score = 0, total = 0;
        for (int line = 0; line < 2 * size_; ++line) {
            const auto module = [&](int i) { return line < size_ ? dark(i, line) : dark(line - size_, i); };
            int run = 0;
            for (int i = 0; i < size_; ++i) {
                run = i && module(i) == module(i - 1) ? run + 1 : 1;
                if (run == 5) score += 3;
                else if (run > 5) ++score;
                if (i + 7 <= size_ && module(i) && !module(i + 1) && module(i + 2) && module(i + 3) && module(i + 4) &&
                    !module(i + 5) && module(i + 6)) {
                    const auto light = [&](int from) {
                        for (int k = from; k < from + 4; ++k) if (k >= 0 && k < size_ && module(k)) return false;
                        return true;
                    };
                    if (light(i - 4)) score += 40;
                    if (light(i + 7)) score += 40;
                }
            }
        }
        for (int y = 0; y < size_; ++y) for (int x = 0; x < size_; ++x) {
            total += dark(x, y);
            if (x + 1 < size_ && y + 1 < size_ && dark(x, y) == dark(x + 1, y) && dark(x, y) == dark(x, y + 1) &&
                dark(x, y) == dark(x + 1, y + 1)) score += 3;
        }
        return score + std::abs(total * 20 - size_ * size_ * 10) / (size_ * size_) * 10;
    }
    void chooseMask() {
        int best = 0, lowest = -1;
        for (int mask = 0; mask < 8; ++mask) {
            applyMask(mask);
            format(mask);
            const int score = penalty();
            if (lowest < 0 || score < lowest) { lowest = score; best = mask; }
            applyMask(mask);
        }
        applyMask(best);
        format(best);
    }

    int version_, size_;
    std::vector<std::uint8_t> modules_, fixed_;
};
} // namespace dk::core
