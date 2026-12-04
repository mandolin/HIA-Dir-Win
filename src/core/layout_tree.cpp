// <lang>
// <zh-CN>窗格布局引擎实现。预设布局由递归二分构造，任意 N 格共用同一结构。
// 设计依据：design/software/layout-model.md §2。</zh-CN>
// <en>Pane layout engine implementation.
// Design reference: design/software/layout-model.md §2.</en>
// </lang>
#include "layout_tree.h"

#include <algorithm>
#include <cmath>
#include <functional>
#include <iterator>

namespace hid {
namespace {

constexpr float kMinRatio = 0.10f;
constexpr float kMaxRatio = 0.90f;

float clamp_ratio(float value) noexcept {
    if (std::isnan(value)) return 0.5f;
    return std::clamp(value, kMinRatio, kMaxRatio);
}

std::unique_ptr<LayoutNode> make_pane_node(PaneId& next_id) {
    auto node = std::make_unique<LayoutNode>();
    node->kind = NodeKind::Pane;
    node->pane_id = next_id++;
    return node;
}

std::unique_ptr<LayoutNode> make_split_node(
    SplitDirection dir, float ratio,
    std::unique_ptr<LayoutNode> first,
    std::unique_ptr<LayoutNode> second) {
    auto node = std::make_unique<LayoutNode>();
    node->kind = NodeKind::Split;
    node->direction = dir;
    node->ratio = clamp_ratio(ratio);
    node->children.push_back(std::move(first));
    node->children.push_back(std::move(second));
    return node;
}

// 构造 count 列等宽横向并列：左倾二叉树。
std::unique_ptr<LayoutNode> make_columns(PaneId& next_id, std::size_t count) {
    if (count == 0) return nullptr;
    if (count == 1) return make_pane_node(next_id);
    const std::size_t left_count = count / 2;
    return make_split_node(
        SplitDirection::Horizontal,
        static_cast<float>(left_count) / static_cast<float>(count),
        make_columns(next_id, left_count),
        make_columns(next_id, count - left_count));
}

// 构造 rows 行 × cols 列网格。
std::unique_ptr<LayoutNode> make_grid(PaneId& next_id, std::size_t rows, std::size_t cols) {
    if (rows == 0 || cols == 0) return nullptr;
    if (rows == 1) return make_columns(next_id, cols);
    const std::size_t top_rows = rows / 2;
    return make_split_node(
        SplitDirection::Vertical,
        static_cast<float>(top_rows) / static_cast<float>(rows),
        make_grid(next_id, top_rows, cols),
        make_grid(next_id, rows - top_rows, cols));
}

// 深度优先遍历辅助。
template <typename Fn>
void walk_const(const LayoutNode* node, Fn&& fn) {
    if (!node) return;
    fn(node);
    if (node->is_split()) {
        for (const auto& child : node->children) walk_const(child.get(), fn);
    }
}

template <typename Fn>
void walk_mut(LayoutNode* node, Fn&& fn) {
    if (!node) return;
    fn(node);
    if (node->is_split()) {
        for (const auto& child : node->children) walk_mut(child.get(), fn);
    }
}

} // namespace

LayoutTree LayoutTree::FromPreset(LayoutPreset preset) {
    LayoutTree tree;
    PaneId& id = tree.next_pane_id_;

    switch (preset) {
    case LayoutPreset::Single:
        tree.root_ = make_pane_node(id);
        break;

    case LayoutPreset::TwoHorizontal:
        tree.root_ = make_split_node(SplitDirection::Horizontal, 0.5f,
                                     make_pane_node(id), make_pane_node(id));
        break;

    case LayoutPreset::TwoVertical:
        tree.root_ = make_split_node(SplitDirection::Vertical, 0.5f,
                                     make_pane_node(id), make_pane_node(id));
        break;

    case LayoutPreset::Three: {
        auto right = make_split_node(SplitDirection::Vertical, 0.5f,
                                     make_pane_node(id), make_pane_node(id));
        tree.root_ = make_split_node(SplitDirection::Horizontal, 0.34f,
                                     make_pane_node(id), std::move(right));
        break;
    }

    case LayoutPreset::FourGrid:
        tree.root_ = make_grid(id, 2, 2);
        break;

    case LayoutPreset::FourUneven: {
        auto bottom = make_split_node(SplitDirection::Vertical, 0.5f,
                                      make_pane_node(id), make_pane_node(id));
        auto right = make_split_node(SplitDirection::Vertical, 0.34f,
                                     make_pane_node(id), std::move(bottom));
        tree.root_ = make_split_node(SplitDirection::Horizontal, 0.26f,
                                     make_pane_node(id), std::move(right));
        break;
    }

    case LayoutPreset::EightGrid:
        tree.root_ = make_grid(id, 2, 4);
        break;

    case LayoutPreset::SixteenGrid:
        tree.root_ = make_grid(id, 4, 4);
        break;

    case LayoutPreset::Custom:
    default:
        tree.root_ = make_pane_node(id);
        break;
    }

    return tree;
}

std::size_t LayoutTree::pane_count() const noexcept {
    std::size_t count = 0;
    walk_const(root_.get(), [&](const LayoutNode* n) {
        if (n->is_pane()) ++count;
    });
    return count;
}

std::vector<PaneId> LayoutTree::pane_ids() const {
    std::vector<PaneId> ids;
    walk_const(root_.get(), [&](const LayoutNode* n) {
        if (n->is_pane()) ids.push_back(n->pane_id);
    });
    return ids;
}

LayoutNode* LayoutTree::find_pane(PaneId id) noexcept {
    LayoutNode* result = nullptr;
    walk_mut(root_.get(), [&](LayoutNode* n) {
        if (!result && n->is_pane() && n->pane_id == id) result = n;
    });
    return result;
}

const LayoutNode* LayoutTree::find_pane(PaneId id) const noexcept {
    return const_cast<LayoutTree*>(this)->find_pane(id);
}

std::vector<LayoutNode*> LayoutTree::split_nodes() noexcept {
    std::vector<LayoutNode*> nodes;
    walk_mut(root_.get(), [&](LayoutNode* n) {
        if (n->is_split()) nodes.push_back(n);
    });
    return nodes;
}

bool LayoutTree::set_ratio(const LayoutNode* split_node, float ratio) noexcept {
    if (!split_node || !split_node->is_split()) return false;
    for (auto* node : split_nodes()) {
        if (node == split_node) {
            node->ratio = clamp_ratio(ratio);
            return true;
        }
    }
    return false;
}

bool LayoutTree::set_ratio_at(std::size_t split_index, float ratio) noexcept {
    const auto nodes = split_nodes();
    if (split_index >= nodes.size()) return false;
    nodes[split_index]->ratio = clamp_ratio(ratio);
    return true;
}

std::wstring LayoutTree::serialize() const {
    std::wstring out = L"v" + std::to_wstring(kLayoutVersion) + L";";

    walk_const(root_.get(), [&](const LayoutNode* n) {
        if (n->is_pane()) {
            out += L"P" + std::to_wstring(n->pane_id) + L";";
            return;
        }
        out += n->direction == SplitDirection::Horizontal ? L"H:" : L"V:";
        out += std::to_wstring(static_cast<int>(n->ratio * 10000.0f)) + L";";
    });
    return out;
}

std::optional<LayoutTree> LayoutTree::deserialize(const std::wstring& text) {
    // 格式：v1;H:5000;P0;P1;V:5000;P2;P3;
    // 前缀顺序：Split 后紧跟两个子树（递归）。
    std::vector<std::wstring> tokens;
    std::wstring current;
    for (wchar_t ch : text) {
        if (ch == L';') {
            if (!current.empty()) tokens.push_back(current);
            current.clear();
        } else {
            current += ch;
        }
    }
    if (tokens.empty() || tokens[0].empty() || tokens[0][0] != L'v') return std::nullopt;

    try {
        const auto version = static_cast<std::uint32_t>(std::stoul(tokens[0].substr(1)));
        if (version != kLayoutVersion) return std::nullopt;

        std::size_t index = 1;
        PaneId max_id = 0;

        std::function<std::unique_ptr<LayoutNode>()> parse = [&]() -> std::unique_ptr<LayoutNode> {
            if (index >= tokens.size()) return nullptr;
            const std::wstring token = tokens[index++];

            if (!token.empty() && token[0] == L'P') {
                const PaneId id = static_cast<PaneId>(std::stoul(token.substr(1)));
                max_id = std::max(max_id, id);
                auto node = std::make_unique<LayoutNode>();
                node->kind = NodeKind::Pane;
                node->pane_id = id;
                return node;
            }

            if (!token.empty() && (token[0] == L'H' || token[0] == L'V')) {
                const auto colon = token.find(L':');
                if (colon == std::wstring::npos) return nullptr;
                const auto dir = token[0] == L'H' ? SplitDirection::Horizontal
                                                  : SplitDirection::Vertical;
                const float ratio = static_cast<float>(std::stoi(token.substr(colon + 1))) / 10000.0f;
                auto first = parse();
                auto second = parse();
                if (!first || !second) return nullptr;
                return make_split_node(dir, ratio, std::move(first), std::move(second));
            }

            return nullptr;
        };

        LayoutTree tree;
        tree.root_ = parse();
        if (!tree.root_) return std::nullopt;
        if (index != tokens.size()) return std::nullopt; // 有多余 token，格式非法
        tree.next_pane_id_ = max_id + 1;
        return tree;
    } catch (...) {
        return std::nullopt;
    }
}

void LayoutTree::assign_missing_ids() noexcept {
    for (const PaneId id : pane_ids()) {
        if (id != kInvalidPane) next_pane_id_ = std::max(next_pane_id_, id + 1);
    }
}

PaneId navigate_focus(const LayoutTree& tree, PaneId current, bool forward) {
    const auto ids = tree.pane_ids();
    if (ids.empty()) return kInvalidPane;
    const auto it = std::find(ids.begin(), ids.end(), current);
    if (it == ids.end()) return ids.front();
    if (forward) {
        const auto pos = static_cast<std::size_t>(it - ids.begin());
        return pos + 1 < ids.size() ? ids[pos + 1] : ids.front();
    }
    return it == ids.begin() ? ids.back() : *std::prev(it);
}

} // namespace hid
