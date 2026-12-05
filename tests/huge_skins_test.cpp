// <lang>
// <zh-CN>HIA HugeRTE 18 套皮肤加载测试：全部必须通过 ADR-0008 校验。
// 色值来源：mandolin/HIA-HugeRTE-Tauri src/ui/themes.ts。
// </zh-CN>
// <en>Load all 18 HIA HugeRTE skin packs and validate each.</en>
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

int main() {
    const char* packs[] = {
        "huge-light.json", "huge-dark.json",
        "huge-github-light.json", "huge-github-dark.json",
        "huge-solarized-light.json", "huge-solarized-dark.json",
        "huge-nord.json", "huge-dracula.json",
        "huge-one-dark.json", "huge-monokai.json",
        "huge-dimmed.json", "huge-one-light.json",
        "huge-gruvbox-light.json", "huge-latte.json",
        "huge-rose-dawn.json", "huge-quiet.json",
        "huge-tokyo-day.json", "huge-ayu-light.json",
    };

    std::size_t loaded = 0;
    for (const auto* pack : packs) {
        const auto path = std::wstring(L"theme-packs/") +
            std::wstring(pack, pack + std::strlen(pack));
        auto result = LoadThemePack(path);
        if (result.loaded) {
            ++loaded;
        } else {
            std::wprintf(L"FAIL %hs : %ls\n", pack, result.diagnostic.c_str());
            ++failures;
        }
    }
    std::printf("huge_skins_loaded=%zu/%zu\n", loaded, sizeof(packs) / sizeof(packs[0]));
    check(loaded == 18, "all 18 HugeRTE skins load");

    std::printf("\nfailures=%d\n", failures);
    return failures == 0 ? 0 : 1;
}
