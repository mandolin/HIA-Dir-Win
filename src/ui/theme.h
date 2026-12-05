// <lang>
// <zh-CN>主题 token 三层体系：primitive（色值）→ semantic（语义角色）→ component。
// 换肤只改 primitive；semantic 映射内置固定，第三方主题无法做出低对比度界面。
// 设计依据：design/software/layout-model.md §3。</zh-CN>
// <en>Three-layer theme tokens: primitive → semantic → component.
// Skinning changes primitives only; semantic mappings stay built-in.
// Design reference: design/software/layout-model.md §3.</en>
// </lang>
#pragma once

#include "layout_tree.h"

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

// 组件级语义别名（ADR-0008 §1）。业务代码优先引用这一层；
// 主题可直接覆盖 component 别名，但不能改 semantic 映射。
enum class ComponentToken : std::uint8_t {
    PaneHeaderBackground,
    PaneHeaderFocusedText,
    PaneBorder,
    TabActiveBackground,
    TabInactiveText,
    TreeIndentGuide,
    ScrollbarTrack,
    ScrollbarThumb,
    SplitterLine,
    SplitterHover,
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
    // 组件别名 → semantic Token 名。默认映射内置，主题可覆盖显式项。
    std::unordered_map<ComponentToken, Token> components;
    Metrics metrics;
};

// 获取内置主题。
const Theme& BuiltinTheme(ThemeId id);

// 取语义 token 的实际颜色。
Color TokenColor(const Theme& theme, Token token) noexcept;

// 取组件 token 的实际颜色：component → semantic → primitive。
Color ComponentColor(const Theme& theme, ComponentToken token) noexcept;

// 主题校验结果，供 UI 输出诊断（不静默兜底）。
struct ThemeValidation {
    bool valid = false;
    std::wstring reason;
};

// 加载时校验：引用完整性、对比度、semantic 命名禁颜色词、metric 正值。
ThemeValidation ValidateThemeDetailed(const Theme& theme);

// 兼容旧调用：只返回是否通过。
bool ValidateTheme(const Theme& theme);

// 获取主题时执行校验；失败回退默认主题，并通过 reason 输出诊断。
// 这是 ADR-0008 T1 的修复入口。
const Theme& LoadTheme(ThemeId id, std::wstring& reason);

// 受控作用域：单个窗格可覆盖 component token，但不能改 semantic。
// 这是"窗格/模块局部覆盖"的唯一合法入口（W-hid-P16）。
struct PaneThemeOverride {
    PaneId pane_id = 0;
    std::unordered_map<ComponentToken, Token> component_overrides;
};

// 取窗格实际使用的 component 颜色：先查局部覆盖，再回主题默认值。
Color PaneComponentColor(const Theme& theme,
                         const PaneThemeOverride* override,
                         ComponentToken token) noexcept;

} // namespace hid
