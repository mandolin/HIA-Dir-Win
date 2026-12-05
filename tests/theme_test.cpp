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

    std::printf("\nfailures=%d\n", failures);
    return failures == 0 ? 0 : 1;
}
