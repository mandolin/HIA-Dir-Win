// <lang>
// <zh-CN>D2D 渲染器：把分割树、窗格、文件列表画到 HWND 渲染目标。
// 只绘制可见内容（虚拟化），图标未就绪时画占位框。
// 设计依据：design/software/layout-model.md、view-modes.md。</zh-CN>
// <en>D2D renderer: draws the split tree, panes and visible file rows.
// Design reference: design/software/layout-model.md, view-modes.md.</en>
// </lang>
#pragma once

#include "layout_tree.h"
#include "pane_state.h"
#include "snapshot.h"
#include "theme.h"

#include <windows.h>
#include <d2d1.h>
#include <d2d1_3.h>
#include <dwrite.h>

#include <cstddef>
#include <unordered_map>

namespace hid {

// 渲染所需的窗格数据：状态 + 快照。
struct PaneRenderData {
    PaneState* state = nullptr;
    DirectorySnapshot* snapshot = nullptr;  // 操作完成后需就地刷新
};

// D2D 渲染器。生命周期与窗口绑定。
class Renderer {
public:
    explicit Renderer(HWND hwnd);
    ~Renderer();

    Renderer(const Renderer&) = delete;
    Renderer& operator=(const Renderer&) = delete;

    bool Initialize();
    void Resize(std::uint32_t width, std::uint32_t height);

    // 绘制一帧。
    void Draw(const LayoutTree& layout,
              const std::unordered_map<PaneId, PaneRenderData>& panes,
              PaneId focused_pane,
              ThemeId theme,
              TreeMode tree_mode,
              StatusBarMode status_mode,
              std::size_t hovered_splitter_index = static_cast<std::size_t>(-1),
              const std::unordered_map<PaneId, PaneThemeOverride>* overrides = nullptr);

private:
    HWND hwnd_ = nullptr;
    ID2D1Factory* factory_ = nullptr;
    ID2D1HwndRenderTarget* target_ = nullptr;
    ID2D1DeviceContext* device_context_ = nullptr; // DrawText 在此接口上
    IDWriteFactory* dwrite_ = nullptr;
    IDWriteTextFormat* text_format_ = nullptr;
    ID2D1SolidColorBrush* brush_ = nullptr;

    std::uint32_t width_ = 0;
    std::uint32_t height_ = 0;

    // 即时过滤缓存：filter_text 未变化时复用索引，避免每帧全量过滤
    // （100 万文件全量过滤实测 212 ms，每帧做会卡 UI）。
    struct FilterCache {
        std::wstring text;
        std::uint64_t snapshot_revision = 0;  // 按 revision 失效，不用堆地址
        std::vector<std::size_t> indices;
    };
    std::unordered_map<PaneId, FilterCache> filter_cache_;

    void DrawNode(const LayoutNode* node,
                  D2D1_RECT_F bounds,
                  const std::unordered_map<PaneId, PaneRenderData>& panes,
                  PaneId focused_pane,
                  const Theme& theme,
                  TreeMode tree_mode,
                  StatusBarMode status_mode,
                  std::size_t& splitter_index,
                  std::size_t hovered_splitter_index,
                  const std::unordered_map<PaneId, PaneThemeOverride>* overrides);

    void DrawPane(const PaneRenderData& data,
                  D2D1_RECT_F bounds,
                  bool focused,
                  const Theme& theme,
                  TreeMode tree_mode,
                  StatusBarMode status_mode,
                  const PaneThemeOverride* pane_override);

    void DrawText(const std::wstring& text, D2D1_RECT_F bounds, Color color);
};

} // namespace hid
