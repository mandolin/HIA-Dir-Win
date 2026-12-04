// <lang>
// <zh-CN>命中测试实现：与 renderer.cpp 的 DrawNode/DrawPane 使用相同的
// 分割比例与行高计算，保证点击位置与绘制位置一致。</zh-CN>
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

HitResult HitNode(const LayoutNode* node, RectF bounds, float x, float y,
                  std::size_t row_count, float row_height,
                  float header_height, float tab_height,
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

        const float row = (y - list_top) / row_height;
        if (row >= 0.0f && static_cast<std::size_t>(row) < row_count) {
            result.kind = HitKind::FileRow;
            result.row_index = static_cast<std::size_t>(row);
        }
        return result;
    }

    constexpr float kSplitter = 2.0f;
    const std::size_t this_split = splitter_counter++;
    if (node->direction == SplitDirection::Horizontal) {
        const float split_x = bounds.left + Width(bounds) * node->ratio;
        if (x >= split_x && x <= split_x + kSplitter && y >= bounds.top && y < bounds.bottom) {
            result.kind = HitKind::Splitter;
            result.splitter_index = this_split;
            return result;
        }
        if (x < split_x) {
            return HitNode(node->children[0].get(),
                           {bounds.left, bounds.top, split_x, bounds.bottom},
                           x, y, row_count, row_height, header_height, tab_height,
                           splitter_counter);
        }
        return HitNode(node->children[1].get(),
                       {split_x + kSplitter, bounds.top, bounds.right, bounds.bottom},
                       x, y, row_count, row_height, header_height, tab_height,
                       splitter_counter);
    }

    const float split_y = bounds.top + Height(bounds) * node->ratio;
    if (y >= split_y && y <= split_y + kSplitter && x >= bounds.left && x < bounds.right) {
        result.kind = HitKind::Splitter;
        result.splitter_index = this_split;
        return result;
    }
    if (y < split_y) {
        return HitNode(node->children[0].get(),
                       {bounds.left, bounds.top, bounds.right, split_y},
                       x, y, row_count, row_height, header_height, tab_height,
                       splitter_counter);
    }
    return HitNode(node->children[1].get(),
                   {bounds.left, split_y + kSplitter, bounds.right, bounds.bottom},
                   x, y, row_count, row_height, header_height, tab_height,
                   splitter_counter);
}

} // namespace

HitResult HitTest(const LayoutTree& layout,
                  int x, int y,
                  std::uint32_t width, std::uint32_t height,
                  std::size_t row_count,
                  float row_height,
                  float header_height,
                  float tab_height) {
    std::size_t splitter_counter = 0;
    return HitNode(layout.root(),
                   {0.0f, 0.0f, static_cast<float>(width), static_cast<float>(height)},
                   static_cast<float>(x), static_cast<float>(y),
                   row_count, row_height, header_height, tab_height,
                   splitter_counter);
}

} // namespace hid
