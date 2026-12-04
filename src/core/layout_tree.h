// <lang>
// <zh-CN>窗格布局引擎：二叉分割树的定义与操作。
// 分割树是 HIA-Dir 多窗格能力的基础数据结构：每个节点要么是窗格（Pane），
// 要么是分割（Split，恰好两个子节点）。任意 N 格布局都可递归表达。
// 设计依据：design/software/layout-model.md §2。</zh-CN>
// <en>Pane layout engine: binary split tree definition and operations.
// Design reference: design/software/layout-model.md §2.</en>
// </lang>
#pragma once

#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <sstream>
#include <vector>

namespace hid {

// 分割方向：Horizontal 表示左右并列，Vertical 表示上下堆叠。
enum class SplitDirection { Horizontal, Vertical };

// 窗格标识。使用稳定的整数 ID，布局变化时尽量保留既有窗格状态。
using PaneId = std::uint32_t;
constexpr PaneId kInvalidPane = 0xFFFFFFFFu;

// 布局节点类型。
enum class NodeKind { Pane, Split };

// 布局节点。Split 节点的 children 始终恰好两个。
struct LayoutNode {
    NodeKind kind = NodeKind::Pane;
    SplitDirection direction = SplitDirection::Horizontal;
    // first child 占比 (0.0, 1.0)，用于非均匀分割与拖动分隔条。
    float ratio = 0.5f;
    PaneId pane_id = kInvalidPane;
    std::vector<std::unique_ptr<LayoutNode>> children;

    [[nodiscard]] bool is_pane() const noexcept { return kind == NodeKind::Pane; }
    [[nodiscard]] bool is_split() const noexcept { return kind == NodeKind::Split; }
};

// 布局结构版本，用于持久化后的迁移。
constexpr std::uint32_t kLayoutVersion = 1;

// 命名布局预设。
enum class LayoutPreset {
    Single,
    TwoHorizontal,
    TwoVertical,
    Three,
    FourGrid,
    FourUneven,
    EightGrid,
    SixteenGrid,
    Custom,
};

// 布局树容器：持有根节点与下一个可用 PaneId。
class LayoutTree {
public:
    LayoutTree() = default;

    // 从预设构造布局树。
    static LayoutTree FromPreset(LayoutPreset preset);

    // 根节点访问。
    [[nodiscard]] LayoutNode* root() noexcept { return root_.get(); }
    [[nodiscard]] const LayoutNode* root() const noexcept { return root_.get(); }

    // 统计窗格数量。
    [[nodiscard]] std::size_t pane_count() const noexcept;

    // 按深度优先（视觉顺序）收集所有 PaneId。
    [[nodiscard]] std::vector<PaneId> pane_ids() const;

    // 按 PaneId 查找节点。
    [[nodiscard]] LayoutNode* find_pane(PaneId id) noexcept;
    [[nodiscard]] const LayoutNode* find_pane(PaneId id) const noexcept;

    // 更新分隔条比例。返回是否找到目标 Split 节点。
    bool set_ratio(const LayoutNode* split_node, float ratio) noexcept;

    // 拖动分隔条：按比例调整指定 Split。ratio 会被夹到 [0.1, 0.9]。
    bool set_ratio_at(std::size_t split_index, float ratio) noexcept;

    // 收集所有 Split 节点（按深度优先顺序）。
    [[nodiscard]] std::vector<LayoutNode*> split_nodes() noexcept;

    // 序列化/反序列化（供命名工作区使用）。
    [[nodiscard]] std::wstring serialize() const;
    static std::optional<LayoutTree> deserialize(const std::wstring& text);

private:
    std::unique_ptr<LayoutNode> root_;
    PaneId next_pane_id_ = 0;

    void assign_missing_ids() noexcept;
};

// 焦点路由：按视觉顺序在窗格之间移动焦点。
// 返回目标 PaneId；若越界则返回原 PaneId。
PaneId navigate_focus(const LayoutTree& tree, PaneId current, bool forward);

} // namespace hid
