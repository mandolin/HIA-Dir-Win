// <lang>
// <zh-CN>命中测试实现：与 renderer.cpp 的 DrawNode/DrawPane 使用相同的
// 分割比例与行高计算，保证点击位置与绘制位置一致。设计依据：design/software/layout-model.md §2、W-hid-P4 交互实现。</zh-CN>
// <en>Hit-test implementation using the same geometry as the renderer.</en>
// </lang>
#include "hit_test.h"

#include <algorithm>

namespace hid {
namespace {

struct RectF { float left, top, right, bottom; };
float Width(const RectF& r) noexcept { return r.right - r.left; }
float Height(const RectF& r) noexcept { return r.bottom - r.top; }
bool Contains(const RectF& r, float x, float y) noexcept {
    return x >= r.left && x < r.right && y >= r.top && y < r.bottom;
}

// 统计子树中的 Split 节点数。走右/下分支前必须把左/上分支的数量
// 计入计数器，否则 split index 会与 LayoutTree::split_nodes() 的顺序错位。
std::size_t count_splits(const LayoutNode* node) noexcept {
    if (!node || node->is_pane()) return 0;
    return 1 + count_splits(node->children[0].get()) +
               count_splits(node->children[1].get());
}

HitResult HitNode(const LayoutNode* node, RectF bounds, float x, float y,
                  std::size_t row_count, float row_height,
                  float header_height, float tab_height, float list_bottom,
                  std::size_t& splitter_counter) {
    HitResult result;
    if (!node) return result;

    if (node->is_pane()) {
        result.pane_id = node->pane_id;
        if (!Contains(bounds, x, y)) {
            result.kind = HitKind::None;
            return result;
        }
        result.kind = HitKind::PaneBackground;

        const float list_top = bounds.top + header_height + tab_height;
        if (y < list_top) return result;

        // 状态栏区域不属于文件列表（T5：metric 覆盖后不能误判）。
        if (y >= list_bottom) return result;
        const float row = (y - list_top) / row_height;
        if (row >= 0.0f &&
            static_cast<std::size_t>(row) < (std::min)(row_count, VisibleRowCount(list_top, list_bottom, row_height))) {
            result.kind = HitKind::FileRow;
            result.row_index = static_cast<std::size_t>(row);
        }
        return result;
    }

    // 可见线只有 2px，但命中区向两侧各扩 4px（总 10px）。
    // 这是 VS Code sash 的做法：可见细线 + 更宽的透明命中区，
    // 否则用户很难精确点中 2px 的线。
    constexpr float kVisibleLine = 2.0f;
    constexpr float kHitPadding = 4.0f;
    const std::size_t this_split = splitter_counter++;
    if (node->direction == SplitDirection::Horizontal) {
        const float split_x = bounds.left + Width(bounds) * node->ratio;
        if (x >= split_x - kHitPadding &&
            x <= split_x + kVisibleLine + kHitPadding &&
            y >= bounds.top && y < bounds.bottom) {
            result.kind = HitKind::Splitter;
            result.splitter_index = this_split;
            result.splitter_left = bounds.left;
            result.splitter_top = bounds.top;
            result.splitter_width = Width(bounds);
            result.splitter_height = Height(bounds);
            result.splitter_direction = SplitDirection::Horizontal;
            return result;
        }
        if (x < split_x) {
            return HitNode(node->children[0].get(),
                           {bounds.left, bounds.top, split_x, bounds.bottom},
                           x, y, row_count, row_height, header_height, tab_height,
                           list_bottom, splitter_counter);
        }
        // 走右子树前，把左子树中的 Split 数量计入，保持与
        // LayoutTree::split_nodes() 的深度优先顺序一致。
        splitter_counter += count_splits(node->children[0].get());
        return HitNode(node->children[1].get(),
                       {split_x + kVisibleLine, bounds.top, bounds.right, bounds.bottom},
                       x, y, row_count, row_height, header_height, tab_height,
                       list_bottom, splitter_counter);
    }

    const float split_y = bounds.top + Height(bounds) * node->ratio;
    if (y >= split_y - kHitPadding &&
        y <= split_y + kVisibleLine + kHitPadding &&
        x >= bounds.left && x < bounds.right) {
        result.kind = HitKind::Splitter;
        result.splitter_index = this_split;
        result.splitter_left = bounds.left;
        result.splitter_top = bounds.top;
        result.splitter_width = Width(bounds);
        result.splitter_height = Height(bounds);
        result.splitter_direction = SplitDirection::Vertical;
        return result;
    }
    if (y < split_y) {
        return HitNode(node->children[0].get(),
                       {bounds.left, bounds.top, bounds.right, split_y},
                       x, y, row_count, row_height, header_height, tab_height,
                       list_bottom, splitter_counter);
    }
    splitter_counter += count_splits(node->children[0].get());
    return HitNode(node->children[1].get(),
                   {bounds.left, split_y + kVisibleLine, bounds.right, bounds.bottom},
                   x, y, row_count, row_height, header_height, tab_height,
                   list_bottom, splitter_counter);
}

} // namespace

float RowTopInPane(float pane_top, const Metrics& metrics,
                   bool pane_status_visible) noexcept {
    (void)pane_status_visible;  // 状态栏在底部，不影响列表顶部
    return pane_top + metrics.header_height + metrics.tab_height;
}

float ListBottomInPane(float pane_bottom, const Metrics& metrics,
                       bool pane_status_visible) noexcept {
    return pane_bottom - (pane_status_visible ? metrics.status_height : 0.0f);
}

std::size_t VisibleRowCount(float list_top, float list_bottom,
                            float row_height) noexcept {
    if (row_height <= 0.0f || list_bottom <= list_top) return 0;
    return static_cast<std::size_t>((list_bottom - list_top) / row_height) + 1;
}

HitResult HitTest(const LayoutTree& layout,
                  int x, int y,
                  std::uint32_t width, std::uint32_t height,
                  std::size_t row_count,
                  const Metrics& metrics,
                  bool pane_status_visible) {
    const float list_bottom = ListBottomInPane(
        static_cast<float>(height), metrics, pane_status_visible);
    std::size_t splitter_counter = 0;
    return HitNode(layout.root(),
                   {0.0f, 0.0f, static_cast<float>(width), static_cast<float>(height)},
                   static_cast<float>(x), static_cast<float>(y),
                   row_count, metrics.row_height,
                   metrics.header_height, metrics.tab_height,
                   list_bottom, splitter_counter);
}

} // namespace hid
