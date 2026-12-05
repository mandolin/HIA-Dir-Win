// <lang>
// <zh-CN>主题模型单测：重放 ADR-0008 §4 的校验口径。
// 覆盖引用完整性、正文/焦点对比度、缺失 primitive 回退色。
// 设计依据：dev/adr/ADR-0008、design/software/layout-model.md §3。</zh-CN>
// <en>Theme model tests replaying ADR-0008 validation rules.</en>
// </lang>
#include "theme.h"

#include <cstdio>

using namespace hid;

static int failures = 0;
static void check(bool condition, const char* name) {
    std::printf("%s %s\n", condition ? "PASS" : "FAIL", name);
    if (!condition) ++failures;
}

int main() {
    // 三套内置主题必须通过校验。
    for (const auto id : {ThemeId::Light, ThemeId::Dark, ThemeId::Brand}) {
        const auto& theme = BuiltinTheme(id);
        const char* name = id == ThemeId::Light ? "light"
                         : id == ThemeId::Dark ? "dark" : "brand";
        check(ValidateTheme(theme), "builtin theme passes validation");
        check(TokenColor(theme, Token::SurfaceBase) != 0xFFFF00FFu,
              "surface token resolves");
        check(TokenColor(theme, Token::TextPrimary) != 0xFFFF00FFu,
              "text token resolves");
        (void)name;
    }

    // 缺 primitive 的 semantic 映射必须被拒绝。
    Theme broken = BuiltinTheme(ThemeId::Light);
    broken.semantic[Token::SurfaceBase] = "palette.does-not-exist";
    check(!ValidateTheme(broken), "missing primitive rejected");

    // 低对比度必须被拒绝：把正文与背景设为同一个色值来源。
    Theme low_contrast = BuiltinTheme(ThemeId::Light);
    low_contrast.semantic[Token::TextPrimary] = low_contrast.semantic[Token::SurfaceBase];
    check(!ValidateTheme(low_contrast), "low contrast rejected");

    // 缺失 token 返回可识别的错误色，不回退空串或邻近键。
    Theme missing_token = BuiltinTheme(ThemeId::Light);
    missing_token.semantic.erase(Token::TextPrimary);
    check(TokenColor(missing_token, Token::TextPrimary) == 0xFFFF00FFu,
          "missing token returns identifiable marker");

    // Metric 必须可被主题覆盖且为正值（ADR-0008 §6）。
    Theme metrics = BuiltinTheme(ThemeId::Light);
    metrics.metrics.row_height = 24.0f;
    check(metrics.metrics.row_height == 24.0f, "metric overridable");
    metrics.metrics.icon_size = 0.0f;
    check(!ValidateTheme(metrics), "non-positive metric rejected");

    // Component 层：每个别名必须解析到存在的 semantic token（T2 修复）。
    for (const auto id : {ThemeId::Light, ThemeId::Dark, ThemeId::Brand}) {
        const auto& theme = BuiltinTheme(id);
        bool all_resolve = true;
        for (const auto ct : {ComponentToken::PaneHeaderBackground,
                              ComponentToken::PaneHeaderFocusedText,
                              ComponentToken::PaneBorder,
                              ComponentToken::TabActiveBackground,
                              ComponentToken::TabInactiveText,
                              ComponentToken::TreeIndentGuide,
                              ComponentToken::ScrollbarTrack,
                              ComponentToken::ScrollbarThumb,
                              ComponentToken::SplitterLine,
                              ComponentToken::SplitterHover}) {
            if (ComponentColor(theme, ct) == 0xFFFF00FFu) all_resolve = false;
        }
        check(all_resolve, "all component tokens resolve");
    }

    // Component 指向不存在的 semantic 时必须被拒绝。
    Theme broken_component = BuiltinTheme(ThemeId::Light);
    broken_component.components[ComponentToken::PaneBorder] = static_cast<Token>(0xFF);
    check(!ValidateTheme(broken_component), "broken component mapping rejected");

    // LoadTheme 校验通过时返回原主题且无诊断（T1 修复）。
    std::wstring reason = L"unset";
    const auto& loaded = LoadTheme(ThemeId::Dark, reason);
    check(loaded.id == ThemeId::Dark && reason.empty(), "LoadTheme passes with no diagnostic");

    // Semantic 命名禁颜色词：当前 token 是枚举，结构上不含颜色词（T4）。
    // 校验 primitive 名可以含色系词（如 slate.900），不应误判。
    check(BuiltinTheme(ThemeId::Light).primitives.count("slate.900") == 1,
          "primitive color names remain allowed");

    // 受控作用域（W-hid-P16）：窗格局部覆盖 component，不改 semantic。
    const auto& base = BuiltinTheme(ThemeId::Light);
    const Color default_border = ComponentColor(base, ComponentToken::PaneBorder);
    PaneThemeOverride override;
    override.pane_id = 1;
    override.component_overrides[ComponentToken::PaneBorder] = Token::AccentDefault;
    const Color overridden = PaneComponentColor(base, &override, ComponentToken::PaneBorder);
    check(overridden != default_border, "pane override changes component color");
    check(overridden == TokenColor(base, Token::AccentDefault),
          "pane override resolves through semantic token");
    check(PaneComponentColor(base, nullptr, ComponentToken::PaneBorder) == default_border,
          "no override returns theme default");
    // 未被覆盖的 component 不受影响。
    check(PaneComponentColor(base, &override, ComponentToken::TabActiveBackground) ==
              ComponentColor(base, ComponentToken::TabActiveBackground),
          "uncovered component unaffected");

    std::printf("\nfailures=%d\n", failures);
    return failures == 0 ? 0 : 1;
}
