// <lang>
// <zh-CN>命中测试单测：验证窗格定位、行索引与分隔条命中。
// </zh-CN>
// <en>Hit-test unit tests: pane location, row index and splitter detection.</en>
// </lang>
#include "hit_test.h"

#include <cstdio>

using namespace hid;

static int failures = 0;
static void check(bool condition, const char* name) {
    std::printf("%s %s\n", condition ? "PASS" : "FAIL", name);
    if (!condition) ++failures;
}

int main() {
    const LayoutTree four = LayoutTree::FromPreset(LayoutPreset::FourGrid);
    constexpr std::uint32_t w = 1200;
    constexpr std::uint32_t h = 800;
    constexpr float row_height = 20.0f;
    constexpr float header_height = 30.0f;
    constexpr float tab_height = 26.0f;
    constexpr std::size_t row_count = 100;

    // 左上窗格第一行（列表从 y=56 开始）。
    auto hit = HitTest(four, 100, 60, w, h, row_count,
                       row_height, header_height, tab_height);
    check(hit.kind == HitKind::FileRow, "top-left pane first row");
    check(hit.row_index == 0, "first row index is 0");

    // 右上窗格（x > 600）。
    hit = HitTest(four, 900, 60, w, h, row_count,
                  row_height, header_height, tab_height);
    check(hit.kind == HitKind::FileRow, "top-right pane row");

    // 左下窗格（y > 400）。
    hit = HitTest(four, 100, 500, w, h, row_count,
                  row_height, header_height, tab_height);
    check(hit.kind == HitKind::FileRow, "bottom-left pane row");

    // 4 窗格结构：根 V:5000，children[0]=上排 H，children[1]=下排 H。
    // split_nodes 顺序：0=根V，1=上排H，2=下排H。
    // 回归：拖下排分割条曾错误映射到 index 1（上排），必须区分。
    const auto splits = const_cast<LayoutTree&>(four).split_nodes();
    check(splits.size() == 3, "four-grid has 3 split nodes");

    // 上排两个窗格之间的垂直分隔条（x=600, y=200）→ index 1。
    hit = HitTest(four, 600, 200, w, h, row_count,
                  row_height, header_height, tab_height);
    check(hit.kind == HitKind::Splitter, "top-row vertical splitter hit");
    check(hit.splitter_index == 1, "top-row splitter maps to upper H split");
    check(hit.splitter_top < 200.0f, "top-row splitter bounds in upper half");

    // 下排两个窗格之间的垂直分隔条（x=600, y=600）→ index 2。
    hit = HitTest(four, 600, 600, w, h, row_count,
                  row_height, header_height, tab_height);
    check(hit.kind == HitKind::Splitter, "bottom-row vertical splitter hit");
    check(hit.splitter_index == 2, "bottom-row splitter maps to lower H split");
    check(hit.splitter_top >= 400.0f, "bottom-row splitter bounds in lower half");

    // 根的水平分隔条（y=400）→ index 0。
    hit = HitTest(four, 300, 400, w, h, row_count,
                  row_height, header_height, tab_height);
    check(hit.kind == HitKind::Splitter, "root horizontal splitter hit");
    check(hit.splitter_index == 0, "root splitter maps to index 0");

    // 命中区比可见线宽：分割线 x=592±3 都应命中 splitter。
    // 可见线只有 2px，命中区向两侧各扩 4px（总 10px）。
    const int mid_x = static_cast<int>(w / 2); // 4 格上排垂直分割线
    for (const int dx : {-3, -1, 0, 1, 3}) {
        hit = HitTest(four, mid_x + dx, 200, w, h, row_count,
                      row_height, header_height, tab_height);
        check(hit.kind == HitKind::Splitter, "splitter hit area widened");
    }
    // 距分割线 12px 应落回文件行，不能抢占窗格内容。
    hit = HitTest(four, mid_x + 12, 200, w, h, row_count,
                  row_height, header_height, tab_height);
    check(hit.kind == HitKind::FileRow, "splitter hit area does not steal rows");

    // 头部区域不算文件行。
    hit = HitTest(four, 100, 10, w, h, row_count,
                  row_height, header_height, tab_height);
    check(hit.kind == HitKind::PaneBackground, "header is pane background");

    std::printf("\nfailures=%d\n", failures);
    return failures == 0 ? 0 : 1;
}
