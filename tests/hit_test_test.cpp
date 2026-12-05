// <lang>
// <zh-CN>命中测试与列表几何单测：验证窗格定位、行索引、分隔条命中，
// 以及 metric 覆盖后渲染/命中/状态栏三处一致性（ADR-0008 T5）。
// </zh-CN>
// <en>Hit-test and list geometry tests, including ADR-0008 T5 consistency.</en>
// </lang>
#include "hit_test.h"

#include <cstdio>

using namespace hid;

static int failures = 0;
static void check(bool condition, const char* name) {
    std::printf("%s %s\n", condition ? "PASS" : "FAIL", name);
    if (!condition) ++failures;
}

static HitResult TestHit(const LayoutTree& tree, int x, int y,
                         std::uint32_t w, std::uint32_t h,
                         std::size_t rows, const Metrics& metrics,
                         bool status_visible = false) {
    return HitTest(tree, x, y, w, h, rows, metrics, status_visible);
}

int main() {
    const LayoutTree four = LayoutTree::FromPreset(LayoutPreset::FourGrid);
    Metrics metrics;
    constexpr std::uint32_t w = 1200;
    constexpr std::uint32_t h = 800;
    constexpr std::size_t row_count = 100;

    auto hit = TestHit(four, 100, 60, w, h, row_count, metrics);
    check(hit.kind == HitKind::FileRow, "top-left pane first row");
    check(hit.row_index == 0, "first row index is 0");

    hit = TestHit(four, 900, 60, w, h, row_count, metrics);
    check(hit.kind == HitKind::FileRow, "top-right pane row");

    hit = TestHit(four, 100, 500, w, h, row_count, metrics);
    check(hit.kind == HitKind::FileRow, "bottom-left pane row");

    const auto splits = const_cast<LayoutTree&>(four).split_nodes();
    check(splits.size() == 3, "four-grid has 3 split nodes");
    const int mid_x = static_cast<int>(w / 2);

    hit = TestHit(four, mid_x, 200, w, h, row_count, metrics);
    check(hit.kind == HitKind::Splitter, "top-row vertical splitter hit");
    check(hit.splitter_index == 1, "top-row splitter maps to upper H split");

    hit = TestHit(four, mid_x, 600, w, h, row_count, metrics);
    check(hit.kind == HitKind::Splitter, "bottom-row vertical splitter hit");
    check(hit.splitter_index == 2, "bottom-row splitter maps to lower H split");

    hit = TestHit(four, 300, 400, w, h, row_count, metrics);
    check(hit.kind == HitKind::Splitter, "root horizontal splitter hit");
    check(hit.splitter_index == 0, "root splitter maps to index 0");

    for (const int dx : {-3, -1, 0, 1, 3}) {
        hit = TestHit(four, mid_x + dx, 200, w, h, row_count, metrics);
        check(hit.kind == HitKind::Splitter, "splitter hit area widened");
    }
    hit = TestHit(four, mid_x + 12, 200, w, h, row_count, metrics);
    check(hit.kind == HitKind::FileRow, "splitter hit area does not steal rows");

    // T5：metric 覆盖后三处一致性。
    Metrics overridden = metrics;
    overridden.row_height = 28.0f;
    overridden.header_height = 36.0f;
    overridden.tab_height = 30.0f;
    overridden.status_height = 26.0f;

    const float list_top = RowTopInPane(0.0f, overridden, true);
    const float list_bottom = ListBottomInPane(static_cast<float>(h), overridden, true);
    check(list_top == 66.0f, "list top follows overridden header+tab");
    check(list_bottom == static_cast<float>(h) - 26.0f, "list bottom reserves status bar");

    const std::size_t visible = VisibleRowCount(list_top, list_bottom,
                                                overridden.row_height);
    check(visible == 26, "visible row count uses overridden row height");

    hit = TestHit(four, 100, static_cast<int>(list_top) + 2, w, h, row_count,
                  overridden, true);
    check(hit.kind == HitKind::FileRow && hit.row_index == 0,
          "row hit uses overridden metric");

    const int beyond = static_cast<int>(list_top) +
                       static_cast<int>(visible * overridden.row_height) + 2;
    hit = TestHit(four, 100, beyond, w, h, row_count, overridden, true);
    check(hit.kind != HitKind::FileRow, "rows beyond visible count not hit");

    hit = TestHit(four, 100, static_cast<int>(list_bottom) + 5, w, h, row_count,
                  overridden, true);
    check(hit.kind != HitKind::FileRow, "status bar area not hit as file row");

    std::printf("\nfailures=%d\n", failures);
    return failures == 0 ? 0 : 1;
}
