// <lang>
// <zh-CN>主题 token 三层体系：primitive（色值）→ semantic（语义角色）→ component。
// 换肤只改 primitive；semantic 映射内置固定，第三方主题无法做出低对比度界面。
// 设计依据：design/software/layout-model.md §3。</zh-CN>
// <en>Three-layer theme tokens: primitive → semantic → component.
// Skinning changes primitives only; semantic mappings stay built-in.
// Design reference: design/software/layout-model.md §3.</en>
// </lang>
#pragma once

#include <cstdint>
#include <unordered_map>
#include <string>

namespace hid {

using Color = std::uint32_t; // 0xAARRGGBB

enum class ThemeId : std::uint8_t { Light = 0, Dark = 1, Brand = 2 };

// 语义角色。业务代码只允许引用这些角色，不引用具体色值。
enum class Token : std::uint8_t {
    SurfaceBase,
    SurfaceRaised,
    SurfaceOverlay,
    SurfaceInset,
    BorderSubtle,
    BorderStrong,
    TextPrimary,
    TextSecondary,
    TextDisabled,
    TextOnAccent,
    AccentDefault,
    AccentHover,
    AccentPressed,
    StatusError,
    StatusWarning,
    StatusSuccess,
    FocusRing,
};

// 度量值，可被主题覆盖。
struct Metrics {
    float row_height = 20.0f;
    float icon_size = 16.0f;
    float header_height = 30.0f;
    float tab_height = 26.0f;
    float toolbar_height = 28.0f;
    float status_height = 24.0f;
    float focus_ring_width = 2.0f;
};

// 主题定义：primitive 色值 + semantic 映射。
struct Theme {
    ThemeId id = ThemeId::Light;
    std::unordered_map<std::string, Color> primitives;
    std::unordered_map<Token, std::string> semantic;
    Metrics metrics;
};

// 获取内置主题。
const Theme& BuiltinTheme(ThemeId id);

// 取语义 token 的实际颜色。
Color TokenColor(const Theme& theme, Token token) noexcept;

// 加载/校验主题包。返回 false 表示对比度校验失败或格式非法。
bool ValidateTheme(const Theme& theme);

} // namespace hid
