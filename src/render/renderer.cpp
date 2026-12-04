// <lang>
// <zh-CN>D2D 渲染器实现。只绘制可见行（虚拟化），不创建每行控件。
// 分隔条按分割树 ratio 递归计算，窄窗格按 view-modes.md 降级列。
// </zh-CN>
// <en>D2D renderer implementation. Only visible rows are drawn; no per-row
// controls are created. Narrow panes drop secondary columns.</en>
// </lang>
#include "renderer.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

namespace hid {
namespace {

D2D1_COLOR_F ToD2D(Color color) noexcept {
    const auto channel = [color](std::uint32_t shift) {
        return static_cast<float>((color >> shift) & 0xFF) / 255.0f;
    };
    return D2D1::ColorF(channel(16), channel(8), channel(0), channel(24));
}

D2D1_RECT_F Inset(D2D1_RECT_F r, float amount) noexcept {
    return {r.left + amount, r.top + amount, r.right - amount, r.bottom - amount};
}

float Width(const D2D1_RECT_F& r) noexcept { return r.right - r.left; }
float Height(const D2D1_RECT_F& r) noexcept { return r.bottom - r.top; }

} // namespace

Renderer::Renderer(HWND hwnd) : hwnd_(hwnd) {}

Renderer::~Renderer() {
    if (brush_) brush_->Release();
    if (text_format_) text_format_->Release();
    if (device_context_) device_context_->Release();
    if (target_) target_->Release();
    if (dwrite_) dwrite_->Release();
    if (factory_) factory_->Release();
}

bool Renderer::Initialize() {
    HRESULT hr = D2D1CreateFactory(D2D1_FACTORY_TYPE_SINGLE_THREADED,
                                   __uuidof(ID2D1Factory),
                                   reinterpret_cast<void**>(&factory_));
    if (FAILED(hr)) return false;

    hr = DWriteCreateFactory(DWRITE_FACTORY_TYPE_SHARED, __uuidof(IDWriteFactory),
                             reinterpret_cast<IUnknown**>(&dwrite_));
    if (FAILED(hr)) return false;

    hr = dwrite_->CreateTextFormat(
        L"Segoe UI", nullptr, DWRITE_FONT_WEIGHT_NORMAL,
        DWRITE_FONT_STYLE_NORMAL, DWRITE_FONT_STRETCH_NORMAL,
        12.0f, L"zh-CN", &text_format_);
    if (FAILED(hr)) return false;
    text_format_->SetWordWrapping(DWRITE_WORD_WRAPPING_NO_WRAP);

    return true;
}

void Renderer::Resize(std::uint32_t width, std::uint32_t height) {
    width_ = width;
    height_ = height;
    if (target_) {
        target_->Resize(D2D1::SizeU(width, height));
    }
}

void Renderer::Draw(const LayoutTree& layout,
                    const std::unordered_map<PaneId, PaneRenderData>& panes,
                    PaneId focused_pane,
                    ThemeId theme_id,
                    TreeMode tree_mode,
                    StatusBarMode status_mode) {
    if (!factory_) return;

    if (!target_) {
        RECT rect{};
        GetClientRect(hwnd_, &rect);
        const auto size = D2D1::SizeU(
            static_cast<std::uint32_t>(rect.right - rect.left),
            static_cast<std::uint32_t>(rect.bottom - rect.top));
        HRESULT hr = factory_->CreateHwndRenderTarget(
            D2D1::RenderTargetProperties(),
            D2D1::HwndRenderTargetProperties(hwnd_, size),
            &target_);
        if (FAILED(hr)) return;

        // DrawText 位于 ID2D1DeviceContext，需从 HwndRenderTarget 查询。
        hr = target_->QueryInterface(__uuidof(ID2D1DeviceContext),
                                     reinterpret_cast<void**>(&device_context_));
        if (FAILED(hr)) return;
    }

    const Theme& theme = BuiltinTheme(theme_id);
    if (!brush_) {
        target_->CreateSolidColorBrush(D2D1::ColorF(D2D1::ColorF::White), &brush_);
    }

    target_->BeginDraw();
    target_->Clear(ToD2D(TokenColor(theme, Token::SurfaceBase)));

    RECT rect{};
    GetClientRect(hwnd_, &rect);
    const D2D1_RECT_F bounds = {
        static_cast<float>(rect.left), static_cast<float>(rect.top),
        static_cast<float>(rect.right), static_cast<float>(rect.bottom)};

    DrawNode(layout.root(), bounds, panes, focused_pane, theme, tree_mode, status_mode);

    target_->EndDraw();
}

void Renderer::DrawNode(const LayoutNode* node,
                        D2D1_RECT_F bounds,
                        const std::unordered_map<PaneId, PaneRenderData>& panes,
                        PaneId focused_pane,
                        const Theme& theme,
                        TreeMode tree_mode,
                        StatusBarMode status_mode) {
    if (!node) return;

    if (node->is_pane()) {
        const auto it = panes.find(node->pane_id);
        if (it != panes.end()) {
            DrawPane(it->second, bounds, node->pane_id == focused_pane,
                     theme, tree_mode, status_mode);
        }
        return;
    }

    // 分割：按 ratio 切分，留 2px 分隔条。
    constexpr float kSplitter = 2.0f;
    if (node->direction == SplitDirection::Horizontal) {
        const float split_x = bounds.left + Width(bounds) * node->ratio;
        DrawNode(node->children[0].get(),
                 {bounds.left, bounds.top, split_x, bounds.bottom},
                 panes, focused_pane, theme, tree_mode, status_mode);
        DrawNode(node->children[1].get(),
                 {split_x + kSplitter, bounds.top, bounds.right, bounds.bottom},
                 panes, focused_pane, theme, tree_mode, status_mode);
    } else {
        const float split_y = bounds.top + Height(bounds) * node->ratio;
        DrawNode(node->children[0].get(),
                 {bounds.left, bounds.top, bounds.right, split_y},
                 panes, focused_pane, theme, tree_mode, status_mode);
        DrawNode(node->children[1].get(),
                 {bounds.left, split_y + kSplitter, bounds.right, bounds.bottom},
                 panes, focused_pane, theme, tree_mode, status_mode);
    }
}

void Renderer::DrawPane(const PaneRenderData& data,
                        D2D1_RECT_F bounds,
                        bool focused,
                        const Theme& theme,
                        TreeMode tree_mode,
                        StatusBarMode status_mode) {
    // 树三态的绘制将在 W-hid-P4 后续提交中接入；当前仅绘制列表。
    (void)tree_mode;
    const auto& metrics = theme.metrics;
    const Color border = focused ? TokenColor(theme, Token::FocusRing)
                                 : TokenColor(theme, Token::BorderSubtle);

    // 窗格背景与边框。
    brush_->SetColor(ToD2D(TokenColor(theme, Token::SurfaceBase)));
    target_->FillRectangle(bounds, brush_);
    brush_->SetColor(ToD2D(border));
    target_->DrawRectangle(bounds, brush_, focused ? metrics.focus_ring_width : 1.0f);

    const float header_h = metrics.header_height + metrics.tab_height;
    const float status_h = (status_mode == StatusBarMode::PerPane ||
                            status_mode == StatusBarMode::Both)
                               ? metrics.status_height : 0.0f;

    // 窗格头部。
    const D2D1_RECT_F header = {bounds.left, bounds.top, bounds.right,
                                bounds.top + header_h};
    brush_->SetColor(ToD2D(TokenColor(theme, Token::SurfaceRaised)));
    target_->FillRectangle(header, brush_);

    // 标签条（示意：显示活动标签名）。
    if (data.state && !data.state->tabs.empty()) {
        const auto& tab = data.state->tabs[data.state->active_tab];
        DrawText(tab.name,
                 {bounds.left + 6, bounds.top + 2, bounds.right - 6,
                  bounds.top + metrics.tab_height},
                 TokenColor(theme, Token::TextPrimary));
    }

    // 合并行：路径 + 视图 + 筛选（文本示意）。
    const D2D1_RECT_F unified = {bounds.left + 6, bounds.top + metrics.tab_height,
                                 bounds.right - 6, bounds.top + header_h};
    if (data.state) {
        DrawText(data.state->current_path(), unified,
                 TokenColor(theme, Token::TextSecondary));
    }

    // 文件列表：只绘制可见行（虚拟化）。
    const float list_top = bounds.top + header_h;
    const float list_bottom = bounds.bottom - status_h;
    if (data.snapshot) {
        const float row_h = metrics.row_height;
        const std::size_t first_row = data.state ? data.state->scroll_position : 0;
        // 用括号包裹 std::max/min，避开 Windows 头文件中同名的宏。
        const std::size_t visible_rows =
            static_cast<std::size_t>((std::max)(0.0f, (list_bottom - list_top) / row_h)) + 1;
        const std::size_t last_row = (std::min)(data.snapshot->records.size(),
                                                first_row + visible_rows);

        for (std::size_t i = first_row; i < last_row; ++i) {
            const auto& record = data.snapshot->records[i];
            const float y = list_top + static_cast<float>(i - first_row) * row_h;
            const D2D1_RECT_F row = {bounds.left + 4, y, bounds.right - 4, y + row_h};

            const bool selected = data.state &&
                data.state->selected_frns.find(record.frn) != data.state->selected_frns.end();
            if (selected) {
                const Color accent = TokenColor(theme, Token::AccentDefault);
                brush_->SetColor(ToD2D((accent & 0x00FFFFFF) | 0x33000000));
                target_->FillRectangle(row, brush_);
            }
            if (data.state && data.state->focused_frn == record.frn && focused) {
                brush_->SetColor(ToD2D(TokenColor(theme, Token::FocusRing)));
                target_->DrawRectangle(row, brush_, metrics.focus_ring_width);
            }

            // 图标未就绪：占位框。真实实现应由后台图标缓存填充，
            // 首版只画色块，不阻塞文字。
            const D2D1_RECT_F icon = {
                bounds.left + 6, y + 2,
                bounds.left + 6 + metrics.icon_size, y + 2 + metrics.icon_size};
            brush_->SetColor(ToD2D(record.is_directory
                                       ? TokenColor(theme, Token::AccentDefault)
                                       : TokenColor(theme, Token::BorderStrong)));
            target_->DrawRectangle(icon, brush_, 1.0f);

            const auto name = data.snapshot->name_of(record);
            DrawText(std::wstring(name),
                     {bounds.left + 10 + metrics.icon_size, y,
                      bounds.right - 8, y + row_h},
                     TokenColor(theme, Token::TextPrimary));
        }
    }

    // 窗格状态栏。
    if (status_h > 0.0f) {
        const D2D1_RECT_F status = {bounds.left, list_bottom, bounds.right, bounds.bottom};
        brush_->SetColor(ToD2D(TokenColor(theme, Token::SurfaceRaised)));
        target_->FillRectangle(status, brush_);
        if (data.snapshot) {
            const auto count = std::to_wstring(data.snapshot->records.size()) + L" items";
            DrawText(count, status, TokenColor(theme, Token::TextSecondary));
        }
    }
}

void Renderer::DrawText(const std::wstring& text, D2D1_RECT_F bounds, Color color) {
    if (!brush_ || !text_format_ || text.empty()) return;
    if (!device_context_) return;
    brush_->SetColor(ToD2D(color));
    device_context_->DrawText(text.data(), static_cast<UINT32>(text.size()),
                              text_format_, bounds, brush_,
                              D2D1_DRAW_TEXT_OPTIONS_NO_SNAP,
                              DWRITE_MEASURING_MODE_NATURAL);
}

} // namespace hid
