// <lang>
// <zh-CN>主题包加载测试：验证 ADR-0008 §3 可信来源规则。
// semantic 写入拒绝、非法颜色拒绝、合法主题包通过、缺 primitive 回退。
// 设计依据：dev/adr/ADR-0008、W-hid-P16。</zh-CN>
// <en>Theme pack tests: verify ADR-0008 trusted-source rules.</en>
// </lang>
#include "theme_pack.h"

#include <cstdio>
#include <cstring>

using namespace hid;

static int failures = 0;
static void check(bool condition, const char* name) {
    std::printf("%s %s\n", condition ? "PASS" : "FAIL", name);
    if (!condition) ++failures;
}

// 从内置浅色主题导出一份合法 primitive 集合（用于构造测试包）。
static std::string MakeValidPrimitiveBlock() {
    return R"("primitive":{
        "slate.50":"#f8fafc","slate.100":"#f1f5f9","slate.200":"#e2e8f0",
        "slate.300":"#cbd5e1","slate.400":"#94a3b8","slate.500":"#64748b",
        "slate.600":"#475569","slate.700":"#334155","slate.800":"#1e293b",
        "slate.900":"#0f172a","blue.400":"#60a5fa","blue.500":"#3b82f6",
        "blue.600":"#2563eb","red.500":"#ef4444","amber.500":"#f59e0b",
        "green.500":"#22c55e"
    })";
}

int main() {
    // 合法主题包：只有 primitive/metric，通过校验。
    const std::string valid = "{\"id\":\"test-light\",\"dark\":false," +
        MakeValidPrimitiveBlock() + ",\"metric\":{\"rowHeight\":22}}";
    auto result = ParseThemePack(valid);
    check(result.loaded, "valid theme pack loads");
    check(result.theme.metrics.row_height == 22.0f, "metric override applied");
    check(result.diagnostic.empty(), "no diagnostic on success");

    // semantic 字段出现即拒绝（可信来源规则）。
    const std::string with_semantic = "{\"id\":\"bad\",\"semantic\":{\"a\":\"b\"}," +
        MakeValidPrimitiveBlock() + "}";
    result = ParseThemePack(with_semantic);
    check(!result.loaded, "semantic override rejected");
    check(result.diagnostic.find(L"semantic") != std::wstring::npos,
          "diagnostic names semantic violation");

    // 非法颜色格式拒绝。
    const std::string bad_color = "{\"id\":\"bad\"," +
        std::string(R"("primitive":{"slate.50":"not-a-color"})") + "}";
    result = ParseThemePack(bad_color);
    check(!result.loaded, "invalid color rejected");

    // 未知 metric 键拒绝。
    const std::string bad_metric = "{\"id\":\"bad\"," + MakeValidPrimitiveBlock() +
        ",\"metric\":{\"unknownKey\":12}}";
    result = ParseThemePack(bad_metric);
    check(!result.loaded, "unknown metric rejected");

    // 缺 primitive 导致 semantic 引用失败，校验拒绝。
    const std::string empty_primitive = R"({"id":"bad","primitive":{}})";
    result = ParseThemePack(empty_primitive);
    check(!result.loaded, "missing primitives rejected");
    check(result.diagnostic.find(L"validation") != std::wstring::npos,
          "diagnostic reports validation failure");

    // JSON 语法错误拒绝。
    result = ParseThemePack("{not json");
    check(!result.loaded, "malformed JSON rejected");

    // 内置主题数量（当前 3 套）。
    check(BuiltinThemePackCount() == 3, "builtin theme pack count");

    // 扩展皮肤候选：3 套主题包必须能通过校验（合计 6 套皮肤）。
    // 测试从源码内嵌 JSON 验证，避免依赖运行目录。
    const char* packs[] = {
        "hid-high-contrast-light.json",
        "hid-warm-dark.json",
        "hid-cyan-high-contrast.json",
    };
    for (const auto* pack : packs) {
        const auto path = std::wstring(L"theme-packs/") + std::wstring(pack, pack + std::strlen(pack));
        auto loaded = LoadThemePack(path);
        check(loaded.loaded, "extended skin pack loads");
        if (!loaded.loaded) {
            std::wprintf(L"  diagnostic: %ls\n", loaded.diagnostic.c_str());
        }
    }

    std::printf("\nfailures=%d\n", failures);
    return failures == 0 ? 0 : 1;
}
