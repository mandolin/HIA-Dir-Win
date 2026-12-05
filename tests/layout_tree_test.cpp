// <lang>
// <zh-CN>核心模块验证：布局引擎 + 窗格状态 + 批量枚举快照。</zh-CN>
// <en>Core module verification: layout engine + pane state + batch snapshot.</en>
// </lang>
#include "layout_tree.h"
#include "pane_state.h"
#include "snapshot.h"

#include <cstdio>
#include <string>

using namespace hid;

static int failures = 0;

static void check(bool condition, const char* name) {
    std::printf("%s %s\n", condition ? "PASS" : "FAIL", name);
    if (!condition) ++failures;
}

int main() {
    struct Case { LayoutPreset preset; std::size_t expected; const char* name; };
    const Case cases[] = {
        { LayoutPreset::Single, 1, "single" },
        { LayoutPreset::TwoHorizontal, 2, "two-horizontal" },
        { LayoutPreset::TwoVertical, 2, "two-vertical" },
        { LayoutPreset::Three, 3, "three" },
        { LayoutPreset::FourGrid, 4, "four-grid" },
        { LayoutPreset::FourUneven, 4, "four-uneven" },
        { LayoutPreset::EightGrid, 8, "eight-grid" },
        { LayoutPreset::SixteenGrid, 16, "sixteen-grid" },
    };

    for (const auto& c : cases) {
        const LayoutTree tree = LayoutTree::FromPreset(c.preset);
        check(tree.pane_count() == c.expected, c.name);
        const auto serialized = tree.serialize();
        const auto restored = LayoutTree::deserialize(serialized);
        check(restored.has_value(), "serialize round-trip parsed");
        if (restored) {
            check(restored->pane_count() == c.expected, "serialize round-trip count");
            check(restored->pane_ids() == tree.pane_ids(), "serialize round-trip ids");
        }
    }

    const LayoutTree four = LayoutTree::FromPreset(LayoutPreset::FourGrid);
    const auto ids = four.pane_ids();
    check(navigate_focus(four, ids[0], true) == ids[1], "focus forward");
    check(navigate_focus(four, ids[3], true) == ids[0], "focus wraps forward");
    check(navigate_focus(four, ids[0], false) == ids[3], "focus wraps backward");

    LayoutTree tree = LayoutTree::FromPreset(LayoutPreset::TwoHorizontal);
    check(tree.set_ratio_at(0, 0.05f), "ratio set accepted");
    check(tree.serialize().find(L"H:1000") != std::wstring::npos, "ratio clamped to 0.10");
    check(!LayoutTree::deserialize(L"garbage").has_value(), "invalid input rejected");

    // 工作区窗格状态对账：切换布局后保留旧 ID 状态、新增窗格初始化。
    Workspace workspace;
    workspace.layout = LayoutTree::FromPreset(LayoutPreset::TwoHorizontal);
    workspace.reconcile_panes();
    check(workspace.panes.size() == 2, "workspace reconciled to 2 panes");
    const auto first_id = workspace.panes[0].id;
    workspace.find_pane(first_id)->filter_text = L"keep-me";

    workspace.layout = LayoutTree::FromPreset(LayoutPreset::EightGrid);
    workspace.reconcile_panes();
    check(workspace.panes.size() == 8, "workspace reconciled to 8 panes");
    check(workspace.find_pane(first_id) != nullptr &&
          workspace.find_pane(first_id)->filter_text == L"keep-me", "pane state preserved");

    // 批量枚举：枚举当前工作目录（任何环境都存在），验证 FRN 非空。
    // 不硬编码本机路径，否则 CI checkout 后必然失败（W-hid-P20）。
    DirectorySnapshot snapshot;
    const bool ok = EnumerateDirectory(L".", snapshot);
    check(ok, "enumerate current directory");
    if (ok) {
        check(!snapshot.records.empty(), "snapshot has records");
        bool has_frn = false;
        for (const auto& record : snapshot.records) {
            if (record.frn != 0 && !snapshot.name_of(record).empty()) { has_frn = true; break; }
        }
        check(has_frn, "records carry FRN and name");
        std::printf("INFO records=%zu enumerate_ms=%llu\n",
                    snapshot.records.size(),
                    static_cast<unsigned long long>(snapshot.enumerate_ms));
    }

    std::printf("\nfailures=%d\n", failures);
    return failures == 0 ? 0 : 1;
}
