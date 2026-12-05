// <lang>
// <zh-CN>主题包解析实现。极简 JSON（对象/字符串/bool/数字），
// 严格拒绝 semantic 字段；加载后统一走 ValidateThemeDetailed。
// 设计依据：dev/adr/ADR-0008 §3。</zh-CN>
// <en>Theme package parser with a minimal built-in JSON reader.</en>
// </lang>
#include "theme_pack.h"

#include <cctype>
#include <cstdlib>
#include <fstream>

namespace hid {
namespace {

// 极简 JSON 值：string / bool / number / object。不支持数组与嵌套对象，
// 因为 theme.json 只需扁平的 primitive/metric 映射。
struct JsonValue {
    enum class Kind { Null, String, Bool, Number, Object } kind = Kind::Null;
    std::string text;
    bool boolean = false;
    double number = 0.0;
    std::unordered_map<std::string, JsonValue> object;
};

class JsonReader {
public:
    explicit JsonReader(const std::string& text) : text_(text) {}

    bool Parse(JsonValue& out, std::string& error) {
        SkipWhitespace();
        if (!ParseValue(out)) {
            error = "invalid JSON at byte " + std::to_string(pos_);
            return false;
        }
        SkipWhitespace();
        return pos_ == text_.size();
    }

private:
    const std::string& text_;
    std::size_t pos_ = 0;

    void SkipWhitespace() {
        while (pos_ < text_.size() &&
               std::isspace(static_cast<unsigned char>(text_[pos_]))) ++pos_;
    }

    bool Consume(char c) {
        if (pos_ < text_.size() && text_[pos_] == c) { ++pos_; return true; }
        return false;
    }

    bool ParseValue(JsonValue& out) {
        SkipWhitespace();
        if (pos_ >= text_.size()) return false;
        const char c = text_[pos_];
        if (c == '{') return ParseObject(out);
        if (c == '"') {
            out.kind = JsonValue::Kind::String;
            return ParseString(out.text);
        }
        if (c == 't' || c == 'f') return ParseBool(out);
        if (c == '-' || std::isdigit(static_cast<unsigned char>(c))) return ParseNumber(out);
        if (text_.compare(pos_, 4, "null") == 0) { pos_ += 4; return true; }
        return false;
    }

    bool ParseString(std::string& out) {
        if (!Consume('"')) return false;
        out.clear();
        while (pos_ < text_.size()) {
            const char c = text_[pos_++];
            if (c == '"') return true;
            if (c == '\\') {
                if (pos_ >= text_.size()) return false;
                const char esc = text_[pos_++];
                switch (esc) {
                case 'n': out.push_back('\n'); break;
                case 't': out.push_back('\t'); break;
                case 'r': out.push_back('\r'); break;
                case '"': out.push_back('"'); break;
                case '\\': out.push_back('\\'); break;
                default: out.push_back(esc); break;
                }
            } else {
                out.push_back(c);
            }
        }
        return false;
    }

    bool ParseBool(JsonValue& out) {
        if (text_.compare(pos_, 4, "true") == 0) {
            pos_ += 4; out.kind = JsonValue::Kind::Bool; out.boolean = true; return true;
        }
        if (text_.compare(pos_, 5, "false") == 0) {
            pos_ += 5; out.kind = JsonValue::Kind::Bool; out.boolean = false; return true;
        }
        return false;
    }

    bool ParseNumber(JsonValue& out) {
        const std::size_t start = pos_;
        if (text_[pos_] == '-') ++pos_;
        while (pos_ < text_.size() &&
               (std::isdigit(static_cast<unsigned char>(text_[pos_])) ||
                text_[pos_] == '.' || text_[pos_] == 'e' || text_[pos_] == 'E')) ++pos_;
        if (pos_ == start) return false;
        out.kind = JsonValue::Kind::Number;
        out.number = std::strtod(text_.substr(start, pos_ - start).c_str(), nullptr);
        return true;
    }

    bool ParseObject(JsonValue& out) {
        if (!Consume('{')) return false;
        out.kind = JsonValue::Kind::Object;
        SkipWhitespace();
        if (Consume('}')) return true;

        for (;;) {
            SkipWhitespace();
            std::string key;
            if (!ParseString(key)) return false;
            SkipWhitespace();
            if (!Consume(':')) return false;
            JsonValue value;
            if (!ParseValue(value)) return false;
            out.object[key] = std::move(value);
            SkipWhitespace();
            if (Consume('}')) return true;
            if (!Consume(',')) return false;
        }
    }
};

// 解析 #rrggbb 为 0xAARRGGBB。非法格式返回 false。
bool ParseHexColor(const std::string& text, Color& out) {
    if (text.size() != 7 || text[0] != '#') return false;
    unsigned value = 0;
    for (std::size_t i = 1; i < 7; ++i) {
        const char c = text[i];
        unsigned digit = 0;
        if (c >= '0' && c <= '9') digit = static_cast<unsigned>(c - '0');
        else if (c >= 'a' && c <= 'f') digit = static_cast<unsigned>(c - 'a' + 10);
        else if (c >= 'A' && c <= 'F') digit = static_cast<unsigned>(c - 'A' + 10);
        else return false;
        value = value * 16 + digit;
    }
    out = 0xFF000000u | value;
    return true;
}

std::wstring ToWide(const std::string& text) {
    return std::wstring(text.begin(), text.end());
}

} // namespace

ThemePackResult ParseThemePack(const std::string& json_text) {
    ThemePackResult result;

    JsonValue root;
    std::string error;
    JsonReader reader(json_text);
    if (!reader.Parse(root, error)) {
        result.diagnostic = L"theme.json parse failed: " + ToWide(error);
        return result;
    }
    if (root.kind != JsonValue::Kind::Object) {
        result.diagnostic = L"theme.json root must be an object";
        return result;
    }

    // 可信来源规则：semantic 字段出现即拒绝。
    if (root.object.count("semantic") != 0) {
        result.diagnostic = L"theme.json must not contain 'semantic' (ADR-0008)";
        return result;
    }

    // dark 标记决定使用哪套内置 semantic 映射（深浅两套都内置且固定）。
    // 主题包只覆盖 primitive/metric，不能自带 semantic（ADR-0008 §3）。
    auto it = root.object.find("dark");
    const bool is_dark = it != root.object.end() &&
        it->second.kind == JsonValue::Kind::Bool && it->second.boolean;

    const Theme& baseline = BuiltinTheme(is_dark ? ThemeId::Dark : ThemeId::Light);
    Theme theme = baseline;
    theme.primitives.clear();  // 主题包必须自带完整 primitive 集合
    theme.semantic = baseline.semantic;
    theme.components = baseline.components;
    theme.id = is_dark ? ThemeId::Dark : ThemeId::Light;

    // primitive 覆盖
    it = root.object.find("primitive");
    if (it != root.object.end() && it->second.kind == JsonValue::Kind::Object) {
        for (const auto& [key, value] : it->second.object) {
            if (value.kind != JsonValue::Kind::String) {
                result.diagnostic = L"primitive value must be a string: " + ToWide(key);
                return result;
            }
            Color color = 0;
            if (!ParseHexColor(value.text, color)) {
                result.diagnostic = L"primitive color must be #rrggbb: " + ToWide(key);
                return result;
            }
            theme.primitives[key] = color;
        }
    }

    // metric 覆盖（只允许显式列出的项）
    it = root.object.find("metric");
    if (it != root.object.end() && it->second.kind == JsonValue::Kind::Object) {
        for (const auto& [key, value] : it->second.object) {
            if (value.kind != JsonValue::Kind::Number) {
                result.diagnostic = L"metric value must be a number: " + ToWide(key);
                return result;
            }
            const float number = static_cast<float>(value.number);
            if (key == "rowHeight") theme.metrics.row_height = number;
            else if (key == "iconSize") theme.metrics.icon_size = number;
            else if (key == "headerHeight") theme.metrics.header_height = number;
            else if (key == "tabHeight") theme.metrics.tab_height = number;
            else if (key == "statusHeight") theme.metrics.status_height = number;
            else {
                result.diagnostic = L"unknown metric key: " + ToWide(key);
                return result;
            }
        }
    }

    // 统一校验（引用完整性 + 对比度 + metric）
    const auto validation = ValidateThemeDetailed(theme);
    if (!validation.valid) {
        result.diagnostic = L"theme validation failed: " + validation.reason;
        return result;
    }

    result.loaded = true;
    result.theme = std::move(theme);
    return result;
}

ThemePackResult LoadThemePack(const std::wstring& path) {
    std::ifstream file(path, std::ios::binary);
    if (!file) {
        ThemePackResult result;
        result.diagnostic = L"cannot open theme pack: " + path;
        return result;
    }
    const std::string text((std::istreambuf_iterator<char>(file)),
                           std::istreambuf_iterator<char>());
    return ParseThemePack(text);
}

std::size_t BuiltinThemePackCount() noexcept {
    return 3;  // 浅色 / 深色 / 品牌青；扩展皮肤由主题包文件提供
}

} // namespace hid
