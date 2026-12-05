// <lang>
// <zh-CN>主题 token 实现。内置三套主题（浅色/深色/品牌青），
// 语义映射固定，primitive 色值不同。加载时做对比度校验。设计依据：design/software/layout-model.md §3。
// </zh-CN>
// <en>Theme token implementation with three built-in themes.
// Design reference: design/software/layout-model.md §3.</en>
// </lang>
#include "theme.h"

#include <algorithm>
#include <cmath>

namespace hid {
namespace {

Color Rgb(std::uint8_t r, std::uint8_t g, std::uint8_t b) noexcept {
    return 0xFF000000u | (static_cast<Color>(r) << 16) |
           (static_cast<Color>(g) << 8) | static_cast<Color>(b);
}

float Luminance(Color color) noexcept {
    const auto channel = [](std::uint32_t value) {
        const float c = static_cast<float>(value) / 255.0f;
        return c <= 0.03928f ? c / 12.92f : std::pow((c + 0.055f) / 1.055f, 2.4f);
    };
    const float r = channel((color >> 16) & 0xFF);
    const float g = channel((color >> 8) & 0xFF);
    const float b = channel(color & 0xFF);
    return 0.2126f * r + 0.7152f * g + 0.0722f * b;
}

float ContrastRatio(Color a, Color b) noexcept {
    const float l1 = Luminance(a);
    const float l2 = Luminance(b);
    const float hi = std::max(l1, l2);
    const float lo = std::min(l1, l2);
    return (hi + 0.05f) / (lo + 0.05f);
}

// 默认 component → semantic 映射（ADR-0008 §1）。
// 内置主题共用同一份；主题包可覆盖显式列出的 component 别名。
void FillDefaultComponents(Theme& theme) {
    theme.components = {
        {ComponentToken::PaneHeaderBackground, Token::SurfaceRaised},
        {ComponentToken::PaneHeaderFocusedText, Token::TextPrimary},
        {ComponentToken::PaneBorder, Token::BorderSubtle},
        {ComponentToken::TabActiveBackground, Token::SurfaceBase},
        {ComponentToken::TabInactiveText, Token::TextSecondary},
        {ComponentToken::TreeIndentGuide, Token::BorderSubtle},
        {ComponentToken::ScrollbarTrack, Token::SurfaceBase},
        {ComponentToken::ScrollbarThumb, Token::BorderStrong},
        {ComponentToken::SplitterLine, Token::BorderStrong},
        {ComponentToken::SplitterHover, Token::AccentDefault},
    };
}

Theme MakeLight() {
    Theme theme;
    theme.id = ThemeId::Light;
    theme.primitives = {
        {"slate.50", Rgb(248, 250, 252)}, {"slate.100", Rgb(241, 245, 249)},
        {"slate.200", Rgb(226, 232, 240)}, {"slate.300", Rgb(203, 213, 225)},
        {"slate.400", Rgb(148, 163, 184)}, {"slate.500", Rgb(100, 116, 139)},
        {"slate.600", Rgb(71, 85, 105)},   {"slate.700", Rgb(51, 65, 85)},
        {"slate.800", Rgb(30, 41, 59)},    {"slate.900", Rgb(15, 23, 42)},
        {"blue.400", Rgb(96, 165, 250)},   {"blue.500", Rgb(59, 130, 246)},
        {"blue.600", Rgb(37, 99, 235)},    {"red.500", Rgb(239, 68, 68)},
        {"amber.500", Rgb(245, 158, 11)},  {"green.500", Rgb(34, 197, 94)},
    };
    theme.semantic = {
        {Token::SurfaceBase, "slate.50"}, {Token::SurfaceRaised, "slate.100"},
        {Token::SurfaceOverlay, "slate.200"}, {Token::SurfaceInset, "slate.200"},
        {Token::BorderSubtle, "slate.200"}, {Token::BorderStrong, "slate.400"},
        {Token::TextPrimary, "slate.900"}, {Token::TextSecondary, "slate.600"},
        {Token::TextDisabled, "slate.400"}, {Token::TextOnAccent, "slate.50"},
        {Token::AccentDefault, "blue.500"}, {Token::AccentHover, "blue.400"},
        {Token::AccentPressed, "blue.600"}, {Token::StatusError, "red.500"},
        {Token::StatusWarning, "amber.500"}, {Token::StatusSuccess, "green.500"},
        {Token::FocusRing, "blue.500"},
    };
    FillDefaultComponents(theme);
    return theme;
}

Theme MakeDark(bool brand) {
    Theme theme;
    theme.id = brand ? ThemeId::Brand : ThemeId::Dark;
    theme.primitives = MakeLight().primitives;
    if (brand) {
        theme.primitives["slate.900"] = Rgb(10, 20, 24);
        theme.primitives["slate.800"] = Rgb(17, 28, 34);
        theme.primitives["blue.400"] = Rgb(45, 212, 191);
        theme.primitives["blue.500"] = Rgb(20, 184, 166);
        theme.primitives["blue.600"] = Rgb(13, 148, 136);
    }
    theme.semantic = {
        {Token::SurfaceBase, "slate.900"}, {Token::SurfaceRaised, "slate.800"},
        {Token::SurfaceOverlay, "slate.700"}, {Token::SurfaceInset, "slate.900"},
        {Token::BorderSubtle, "slate.700"}, {Token::BorderStrong, "slate.500"},
        {Token::TextPrimary, "slate.50"}, {Token::TextSecondary, "slate.300"},
        {Token::TextDisabled, "slate.500"}, {Token::TextOnAccent, "slate.900"},
        {Token::AccentDefault, "blue.500"}, {Token::AccentHover, "blue.400"},
        {Token::AccentPressed, "blue.600"}, {Token::StatusError, "red.500"},
        {Token::StatusWarning, "amber.500"}, {Token::StatusSuccess, "green.500"},
        {Token::FocusRing, "blue.500"},
    };
    FillDefaultComponents(theme);
    return theme;
}

} // namespace

const Theme& BuiltinTheme(ThemeId id) {
    static const Theme light = MakeLight();
    static const Theme dark = MakeDark(false);
    static const Theme brand = MakeDark(true);
    switch (id) {
    case ThemeId::Dark: return dark;
    case ThemeId::Brand: return brand;
    case ThemeId::Light:
    default: return light;
    }
}

Color TokenColor(const Theme& theme, Token token) noexcept {
    const auto it = theme.semantic.find(token);
    if (it == theme.semantic.end()) return 0xFFFF00FFu; // 明显错误色，便于发现缺失 token
    const auto prim = theme.primitives.find(it->second);
    if (prim == theme.primitives.end()) return 0xFFFF00FFu;
    return prim->second;
}

Color ComponentColor(const Theme& theme, ComponentToken token) noexcept {
    const auto it = theme.components.find(token);
    if (it == theme.components.end()) return 0xFFFF00FFu;
    return TokenColor(theme, it->second);
}

ThemeValidation ValidateThemeDetailed(const Theme& theme) {
    ThemeValidation result;
    result.valid = false;

    // 1. 每个 semantic 键必须解析到存在的 primitive。
    for (const auto& [token, primitive] : theme.semantic) {
        if (theme.primitives.find(primitive) == theme.primitives.end()) {
            result.reason = L"semantic token resolves to missing primitive";
            return result;
        }
    }

    // 2. 每个 component 别名必须解析到存在的 semantic token。
    for (const auto& [component, token] : theme.components) {
        (void)component;
        if (theme.semantic.find(token) == theme.semantic.end()) {
            result.reason = L"component token resolves to missing semantic token";
            return result;
        }
    }

    // 3. 正文对比度 ≥ 4.5:1（WCAG AA）。
    const Color text = TokenColor(theme, Token::TextPrimary);
    const Color surface = TokenColor(theme, Token::SurfaceBase);
    if (ContrastRatio(text, surface) < 4.5f) {
        result.reason = L"text/surface contrast below 4.5:1";
        return result;
    }

    // 4. 焦点环对比度 ≥ 3:1。
    if (ContrastRatio(TokenColor(theme, Token::FocusRing), surface) < 3.0f) {
        result.reason = L"focus ring contrast below 3:1";
        return result;
    }

    // 5. Metric 必须为正值。
    if (theme.metrics.row_height <= 0.0f || theme.metrics.icon_size <= 0.0f ||
        theme.metrics.header_height <= 0.0f || theme.metrics.tab_height <= 0.0f ||
        theme.metrics.status_height <= 0.0f) {
        result.reason = L"metric value must be positive";
        return result;
    }

    result.valid = true;
    return result;
}

bool ValidateTheme(const Theme& theme) {
    return ValidateThemeDetailed(theme).valid;
}

const Theme& LoadTheme(ThemeId id, std::wstring& reason) {
    const Theme& candidate = BuiltinTheme(id);
    const auto validation = ValidateThemeDetailed(candidate);
    if (validation.valid) {
        reason.clear();
        return candidate;
    }
    // 校验失败：回退默认主题并输出诊断，不静默兜底。
    reason = L"theme validation failed: " + validation.reason;
    return BuiltinTheme(ThemeId::Light);
}

Color PaneComponentColor(const Theme& theme,
                         const PaneThemeOverride* override,
                         ComponentToken token) noexcept {
    if (override) {
        const auto it = override->component_overrides.find(token);
        if (it != override->component_overrides.end()) {
            return TokenColor(theme, it->second);
        }
    }
    return ComponentColor(theme, token);
}

} // namespace hid
