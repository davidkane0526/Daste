#pragma once
#include <cctype>
#include <charconv>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <variant>
#include <vector>

namespace dk::sync::apple {

struct JsonNull { bool operator==(const JsonNull&) const = default; };

struct JsonValue {
    using Array = std::vector<JsonValue>;
    using Object = std::vector<std::pair<std::string, JsonValue>>;
    using Variant = std::variant<JsonNull, bool, std::int64_t, double, std::string, Array, Object>;

    Variant value;

    JsonValue() : value(JsonNull{}) {}
    JsonValue(JsonNull v) : value(v) {}
    JsonValue(bool v) : value(v) {}
    JsonValue(int v) : value(static_cast<std::int64_t>(v)) {}
    JsonValue(std::int64_t v) : value(v) {}
    JsonValue(std::uint64_t v) : value(static_cast<std::int64_t>(v)) {}
    JsonValue(double v) : value(v) {}
    JsonValue(const char* v) : value(std::string(v)) {}
    JsonValue(std::string v) : value(std::move(v)) {}
    JsonValue(Array v) : value(std::move(v)) {}
    JsonValue(Object v) : value(std::move(v)) {}

    bool operator==(const JsonValue&) const = default;

    bool isNull() const noexcept { return std::holds_alternative<JsonNull>(value); }
    const bool* asBool() const noexcept { return std::get_if<bool>(&value); }
    std::optional<std::int64_t> asInt() const noexcept {
        if (const auto* i = std::get_if<std::int64_t>(&value)) return *i;
        if (const auto* d = std::get_if<double>(&value)) return static_cast<std::int64_t>(*d);
        return std::nullopt;
    }
    const std::string* asString() const noexcept { return std::get_if<std::string>(&value); }
    const Array* asArray() const noexcept { return std::get_if<Array>(&value); }
    const Object* asObject() const noexcept { return std::get_if<Object>(&value); }
    const JsonValue* find(std::string_view key) const noexcept {
        const auto* obj = asObject();
        if (!obj) return nullptr;
        for (const auto& [k, v] : *obj) {
            if (k == key) return &v;
        }
        return nullptr;
    }

    std::string dump() const {
        std::string out;
        dumpInto(out);
        return out;
    }

    static std::optional<JsonValue> parse(std::string_view text) {
        std::size_t pos = 0;
        auto val = parseValue(text, pos, 0);
        if (!val) return std::nullopt;
        skipWs(text, pos);
        if (pos != text.size()) return std::nullopt;
        return val;
    }

private:
    static void appendEscapedString(std::string& out, std::string_view s) {
        out.push_back('"');
        for (unsigned char c : s) {
            switch (c) {
            case '"': out += "\\\""; break;
            case '\\': out += "\\\\"; break;
            case '\b': out += "\\b"; break;
            case '\f': out += "\\f"; break;
            case '\n': out += "\\n"; break;
            case '\r': out += "\\r"; break;
            case '\t': out += "\\t"; break;
            default:
                if (c < 0x20) {
                    static constexpr char hex[] = "0123456789abcdef";
                    out += "\\u00";
                    out.push_back(hex[c >> 4]);
                    out.push_back(hex[c & 0xf]);
                } else {
                    out.push_back(static_cast<char>(c));
                }
                break;
            }
        }
        out.push_back('"');
    }

    void dumpInto(std::string& out) const {
        struct Visitor {
            std::string& out;
            void operator()(JsonNull) const { out += "null"; }
            void operator()(bool b) const { out += (b ? "true" : "false"); }
            void operator()(std::int64_t i) const { out += std::to_string(i); }
            void operator()(double d) const {
                char buf[64]{};
                auto [ptr, ec] = std::to_chars(buf, buf + sizeof(buf), d);
                if (ec == std::errc{}) out.append(buf, ptr);
                else out += "0";
            }
            void operator()(const std::string& s) const { appendEscapedString(out, s); }
            void operator()(const Array& arr) const {
                out.push_back('[');
                for (std::size_t i = 0; i < arr.size(); ++i) {
                    if (i > 0) out.push_back(',');
                    arr[i].dumpInto(out);
                }
                out.push_back(']');
            }
            void operator()(const Object& obj) const {
                out.push_back('{');
                for (std::size_t i = 0; i < obj.size(); ++i) {
                    if (i > 0) out.push_back(',');
                    appendEscapedString(out, obj[i].first);
                    out.push_back(':');
                    obj[i].second.dumpInto(out);
                }
                out.push_back('}');
            }
        };
        std::visit(Visitor{out}, value);
    }

    static void skipWs(std::string_view s, std::size_t& pos) noexcept {
        while (pos < s.size() && (s[pos] == ' ' || s[pos] == '\t' || s[pos] == '\r' || s[pos] == '\n')) {
            ++pos;
        }
    }

    static void appendUtf8(std::string& out, std::uint32_t cp) {
        if (cp <= 0x7f) {
            out.push_back(static_cast<char>(cp));
        } else if (cp <= 0x7ff) {
            out.push_back(static_cast<char>(0xc0 | (cp >> 6)));
            out.push_back(static_cast<char>(0x80 | (cp & 0x3f)));
        } else if (cp <= 0xffff) {
            out.push_back(static_cast<char>(0xe0 | (cp >> 12)));
            out.push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3f)));
            out.push_back(static_cast<char>(0x80 | (cp & 0x3f)));
        } else {
            out.push_back(static_cast<char>(0xf0 | (cp >> 18)));
            out.push_back(static_cast<char>(0x80 | ((cp >> 12) & 0x3f)));
            out.push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3f)));
            out.push_back(static_cast<char>(0x80 | (cp & 0x3f)));
        }
    }

    static std::optional<std::string> parseString(std::string_view s, std::size_t& pos) {
        if (pos >= s.size() || s[pos] != '"') return std::nullopt;
        ++pos;
        std::string out;
        auto hexVal = [](char c) -> int {
            if (c >= '0' && c <= '9') return c - '0';
            if (c >= 'a' && c <= 'f') return c - 'a' + 10;
            if (c >= 'A' && c <= 'F') return c - 'A' + 10;
            return -1;
        };
        auto readHex4 = [&](std::uint32_t& code) -> bool {
            if (s.size() - pos < 4) return false;
            code = 0;
            for (int i = 0; i < 4; ++i) {
                const int d = hexVal(s[pos++]);
                if (d < 0) return false;
                code = (code << 4) | static_cast<std::uint32_t>(d);
            }
            return true;
        };
        while (pos < s.size()) {
            const char c = s[pos++];
            if (c == '"') return out;
            if (static_cast<unsigned char>(c) < 0x20) return std::nullopt;
            if (c != '\\') {
                out.push_back(c);
                continue;
            }
            if (pos >= s.size()) return std::nullopt;
            const char esc = s[pos++];
            switch (esc) {
            case '"': out.push_back('"'); break;
            case '\\': out.push_back('\\'); break;
            case '/': out.push_back('/'); break;
            case 'b': out.push_back('\b'); break;
            case 'f': out.push_back('\f'); break;
            case 'n': out.push_back('\n'); break;
            case 'r': out.push_back('\r'); break;
            case 't': out.push_back('\t'); break;
            case 'u': {
                std::uint32_t cp = 0;
                if (!readHex4(cp)) return std::nullopt;
                if (cp >= 0xd800 && cp <= 0xdbff) {
                    if (s.size() - pos < 2 || s[pos] != '\\' || s[pos + 1] != 'u') return std::nullopt;
                    pos += 2;
                    std::uint32_t low = 0;
                    if (!readHex4(low) || low < 0xdc00 || low > 0xdfff) return std::nullopt;
                    cp = 0x10000 + (((cp - 0xd800) << 10) | (low - 0xdc00));
                }
                appendUtf8(out, cp);
                break;
            }
            default: return std::nullopt;
            }
        }
        return std::nullopt;
    }

    static std::optional<JsonValue> parseValue(std::string_view s, std::size_t& pos, int depth) {
        if (depth > 32) return std::nullopt;
        skipWs(s, pos);
        if (pos >= s.size()) return std::nullopt;
        const char c = s[pos];
        if (c == 'n' && s.substr(pos).starts_with("null")) {
            pos += 4;
            return JsonValue(JsonNull{});
        }
        if (c == 't' && s.substr(pos).starts_with("true")) {
            pos += 4;
            return JsonValue(true);
        }
        if (c == 'f' && s.substr(pos).starts_with("false")) {
            pos += 5;
            return JsonValue(false);
        }
        if (c == '"') {
            auto str = parseString(s, pos);
            if (!str) return std::nullopt;
            return JsonValue(std::move(*str));
        }
        if (c == '[') {
            ++pos;
            skipWs(s, pos);
            Array arr;
            if (pos < s.size() && s[pos] == ']') {
                ++pos;
                return JsonValue(std::move(arr));
            }
            while (true) {
                auto item = parseValue(s, pos, depth + 1);
                if (!item) return std::nullopt;
                arr.push_back(std::move(*item));
                skipWs(s, pos);
                if (pos >= s.size()) return std::nullopt;
                if (s[pos] == ']') { ++pos; return JsonValue(std::move(arr)); }
                if (s[pos] != ',') return std::nullopt;
                ++pos;
            }
        }
        if (c == '{') {
            ++pos;
            skipWs(s, pos);
            Object obj;
            if (pos < s.size() && s[pos] == '}') {
                ++pos;
                return JsonValue(std::move(obj));
            }
            while (true) {
                skipWs(s, pos);
                auto key = parseString(s, pos);
                if (!key) return std::nullopt;
                skipWs(s, pos);
                if (pos >= s.size() || s[pos] != ':') return std::nullopt;
                ++pos;
                auto val = parseValue(s, pos, depth + 1);
                if (!val) return std::nullopt;
                obj.emplace_back(std::move(*key), std::move(*val));
                skipWs(s, pos);
                if (pos >= s.size()) return std::nullopt;
                if (s[pos] == '}') { ++pos; return JsonValue(std::move(obj)); }
                if (s[pos] != ',') return std::nullopt;
                ++pos;
            }
        }
        if (c == '-' || (c >= '0' && c <= '9')) {
            const std::size_t start = pos;
            if (s[pos] == '-') ++pos;
            bool isFloat = false;
            while (pos < s.size() && s[pos] >= '0' && s[pos] <= '9') ++pos;
            if (pos < s.size() && s[pos] == '.') {
                isFloat = true;
                ++pos;
                if (pos >= s.size() || s[pos] < '0' || s[pos] > '9') return std::nullopt;
                while (pos < s.size() && s[pos] >= '0' && s[pos] <= '9') ++pos;
            }
            if (pos < s.size() && (s[pos] == 'e' || s[pos] == 'E')) {
                isFloat = true;
                ++pos;
                if (pos < s.size() && (s[pos] == '+' || s[pos] == '-')) ++pos;
                if (pos >= s.size() || s[pos] < '0' || s[pos] > '9') return std::nullopt;
                while (pos < s.size() && s[pos] >= '0' && s[pos] <= '9') ++pos;
            }
            const auto token = s.substr(start, pos - start);
            if (!isFloat) {
                std::int64_t i = 0;
                const auto [ptr, ec] = std::from_chars(token.data(), token.data() + token.size(), i);
                if (ec == std::errc{} && ptr == token.data() + token.size()) {
                    return JsonValue(i);
                }
            }
            double d = 0;
            const auto [ptr, ec] = std::from_chars(token.data(), token.data() + token.size(), d);
            if (ec == std::errc{} && ptr == token.data() + token.size()) {
                return JsonValue(d);
            }
            return std::nullopt;
        }
        return std::nullopt;
    }
};

} // namespace dk::sync::apple
