// <lang>
// <zh-CN>D2D 渲染器实现。只绘制可见行（虚拟化），不创建每行控件。
// 分隔条按分割树 ratio 递归计算，窄窗格按 view-modes.md 降级列。设计依据：design/software/layout-model.md §2 与 view-modes.md。
// </zh-CN>
// <en>D2D renderer implementation. Only visible rows are drawn; no per-row
// controls are created. Narrow panes drop secondary columns.</en>
// </lang>
#include "renderer.h"

#include "hit_test.h"
#include "search.h"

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
                    StatusBarMode status_mode,
                    std::size_t hovered_splitter_index,
                    const std::unordered_map<PaneId, PaneThemeOverride>* overrides) {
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

    // ADR-0008 T1：主题加载时执行校验，失败回退默认并输出诊断。
    std::wstring theme_reason;
    const Theme& theme = LoadTheme(theme_id, theme_reason);
    if (!theme_reason.empty()) OutputDebugStringW(theme_reason.c_str());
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

    std::size_t splitter_index = 0;
    DrawNode(layout.root(), bounds, panes, focused_pane, theme, tree_mode,
             status_mode, splitter_index, hovered_splitter_index, overrides);

    target_->EndDraw();
}

void Renderer::DrawNode(const LayoutNode* node,
                        D2D1_RECT_F bounds,
                        const std::unordered_map<PaneId, PaneRenderData>& panes,
                        PaneId focused_pane,
                        const Theme& theme,
                        TreeMode tree_mode,
                        StatusBarMode status_mode,
                        std::size_t& splitter_index,
                        std::size_t hovered_splitter_index,
                        const std::unordered_map<PaneId, PaneThemeOverride>* overrides) {
    if (!node) return;

    if (node->is_pane()) {
        const auto it = panes.find(node->pane_id);
        if (it != panes.end()) {
            const PaneThemeOverride* pane_override = nullptr;
            if (overrides) {
                const auto oit = overrides->find(node->pane_id);
                if (oit != overrides->end()) pane_override = &oit->second;
            }
            DrawPane(it->second, bounds, node->pane_id == focused_pane,
                     theme, tree_mode, status_mode, pane_override);
        }
        return;
    }

    // 分割：按 ratio 切分，留 2px 分隔条。
    // 可见线默认 1px（border subtle），hover 时 3px + accent，零延迟反馈。
    constexpr float kSplitter = 2.0f;
    const std::size_t this_split = splitter_index++;
    const bool hovered = this_split == hovered_splitter_index;

    if (node->direction == SplitDirection::Horizontal) {
        const float split_x = bounds.left + Width(bounds) * node->ratio;
        DrawNode(node->children[0].get(),
                 {bounds.left, bounds.top, split_x, bounds.bottom},
                 panes, focused_pane, theme, tree_mode, status_mode,
                 splitter_index, hovered_splitter_index, overrides);
        DrawNode(node->children[1].get(),
                 {split_x + kSplitter, bounds.top, bounds.right, bounds.bottom},
                 panes, focused_pane, theme, tree_mode, status_mode,
                 splitter_index, hovered_splitter_index, overrides);

        // 可见线居中于 2px 空隙。hover 时向两侧各扩 1px。
        const float line_x = hovered ? split_x - 1.0f : split_x;
        const float line_w = hovered ? 4.0f : 2.0f;
        brush_->SetColor(ToD2D(ComponentColor(theme, hovered
            ? ComponentToken::SplitterHover : ComponentToken::SplitterLine)));
        target_->FillRectangle(
            {line_x, bounds.top, line_x + line_w, bounds.bottom}, brush_);
    } else {
        const float split_y = bounds.top + Height(bounds) * node->ratio;
        DrawNode(node->children[0].get(),
                 {bounds.left, bounds.top, bounds.right, split_y},
                 panes, focused_pane, theme, tree_mode, status_mode,
                 splitter_index, hovered_splitter_index, overrides);
        DrawNode(node->children[1].get(),
                 {bounds.left, split_y + kSplitter, bounds.right, bounds.bottom},
                 panes, focused_pane, theme, tree_mode, status_mode,
                 splitter_index, hovered_splitter_index, overrides);

        const float line_y = hovered ? split_y - 1.0f : split_y;
        const float line_h = hovered ? 4.0f : 2.0f;
        brush_->SetColor(ToD2D(ComponentColor(theme, hovered
            ? ComponentToken::SplitterHover : ComponentToken::SplitterLine)));
        target_->FillRectangle(
            {bounds.left, line_y, bounds.right, line_y + line_h}, brush_);
    }
}

void Renderer::DrawPane(const PaneRenderData& data,
                        D2D1_RECT_F bounds,
                        bool focused,
                        const Theme& theme,
                        TreeMode tree_mode,
                        StatusBarMode status_mode,
                        const PaneThemeOverride* pane_override) {
    // 树三态的绘制将在 W-hid-P4 后续提交中接入；当前仅绘制列表。
    (void)tree_mode;
    const auto& metrics = theme.metrics;
    const Color border = focused ? TokenColor(theme, Token::FocusRing)
                                 : PaneComponentColor(theme, pane_override,
                                                      ComponentToken::PaneBorder);

    // 窗格背景与边框。
    brush_->SetColor(ToD2D(TokenColor(theme, Token::SurfaceBase)));
    target_->FillRectangle(bounds, brush_);
    brush_->SetColor(ToD2D(border));
    target_->DrawRectangle(bounds, brush_, focused ? metrics.focus_ring_width : 1.0f);

    const bool pane_status_visible = status_mode == StatusBarMode::PerPane ||
                                     status_mode == StatusBarMode::Both;
    const float header_h = metrics.header_height + metrics.tab_height;
    const float status_h = pane_status_visible ? metrics.status_height : 0.0f;

    // 窗格头部。
    const D2D1_RECT_F header = {bounds.left, bounds.top, bounds.right,
                                bounds.top + header_h};
    brush_->SetColor(ToD2D(ComponentColor(theme, ComponentToken::PaneHeaderBackground)));
    target_->FillRectangle(header, brush_);

    // 标签条（示意：显示活动标签名）。
    if (data.state && !data.state->tabs.empty()) {
        const auto& tab = data.state->tabs[data.state->active_tab];
        DrawText(tab.name,
                 {bounds.left + 6, bounds.top + 2, bounds.right - 6,
                  bounds.top + metrics.tab_height},
                 ComponentColor(theme, ComponentToken::PaneHeaderFocusedText));
    }

    // 合并行：导航按钮 + 路径框 + 视图切换 + 筛选框 + 溢出按钮。
    // 窄窗格按设计降级：视图切换折叠为图标、筛选框收进溢出菜单。
    const float row_y = bounds.top + metrics.tab_height;
    const float row_h = metrics.header_height;
    const float pane_w = Width(bounds);
    const bool compact = pane_w < 420.0f;
    const bool tiny = pane_w < 240.0f;
    float x = bounds.left + 6;

    // 导航按钮（← → ↑，tiny 时只留 ↑）。
    const wchar_t* nav_arrows[] = {L"←", L"→", L"↑"};
    const int nav_count = tiny ? 1 : 3;
    for (int i = 0; i < nav_count; ++i) {
        const D2D1_RECT_F btn = {x, row_y + 4, x + 18, row_y + row_h - 4};
        DrawText(nav_arrows[i], btn, TokenColor(theme, Token::TextSecondary));
        x += 20;
    }

    // 路径框：绘制边框 + 中段省略文本。路径框与筛选框按 1:1 分配剩余空间。
    const float available = bounds.right - 6 - x - (tiny ? 20 : 70);
    const float path_w = (std::max)(60.0f, available * 0.5f);
    const D2D1_RECT_F path_box = {x, row_y + 4, x + path_w, row_y + row_h - 4};
    brush_->SetColor(ToD2D(TokenColor(theme, Token::BorderSubtle)));
    target_->DrawRectangle(path_box, brush_, 1.0f);
    if (data.state) {
        // 中段省略：保留尾部（当前目录），因为尾部信息更重要。
        const auto path = data.state->current_path();
        std::wstring shown = path;
        const std::size_t max_chars = static_cast<std::size_t>((std::max)(4.0f, path_w / 6.5f));
        if (shown.size() > max_chars) {
            shown = L"…" + path.substr(path.size() - max_chars + 1);
        }
        DrawText(shown, {path_box.left + 4, path_box.top, path_box.right - 2, path_box.bottom},
                 TokenColor(theme, Token::TextPrimary));
    }
    x += path_w + 4;

    // 视图切换：非 tiny 时绘制（compact 只显示当前项）。
    if (!tiny) {
        const wchar_t* views[] = {L"详情", L"图标", L"列"};
        const wchar_t* current = data.state
            ? views[static_cast<int>(data.state->view_mode)] : views[0];
        const int shown_views = compact ? 1 : 3;
        const float view_start = x;
        for (int i = 0; i < shown_views; ++i) {
            const wchar_t* label = compact ? current : views[i];
            const float vw = compact ? 30.0f : 28.0f;
            const D2D1_RECT_F box = {x, row_y + 4, x + vw, row_y + row_h - 4};
            const bool active = !compact && data.state &&
                                static_cast<int>(data.state->view_mode) == i;
            if (active) {
                brush_->SetColor(ToD2D(ComponentColor(theme, ComponentToken::TabActiveBackground)));
                target_->FillRectangle(box, brush_);
            }
            DrawText(label, box, active ? TokenColor(theme, Token::TextOnAccent)
                                        : ComponentColor(theme, ComponentToken::TabInactiveText));
            x += vw;
            if (compact) break;
        }
        (void)view_start;
        x += 4;
    }

    // 筛选框：非 tiny 时绘制。
    if (!tiny) {
        const float filter_w = (std::max)(60.0f, available * 0.5f - 4);
        const D2D1_RECT_F filter_box = {x, row_y + 4, x + filter_w, row_y + row_h - 4};
        brush_->SetColor(ToD2D(TokenColor(theme, Token::BorderSubtle)));
        target_->DrawRectangle(filter_box, brush_, 1.0f);
        const std::wstring filter_hint = data.state && !data.state->filter_text.empty()
            ? data.state->filter_text : L"⌕";
        DrawText(filter_hint,
                 {filter_box.left + 4, filter_box.top, filter_box.right - 2, filter_box.bottom},
                 TokenColor(theme, Token::TextDisabled));
        x += filter_w + 4;
    }

    // 溢出按钮（⋮）：compact 或 tiny 时可见，收起被折叠的控件。
    if (compact) {
        const D2D1_RECT_F more = {bounds.right - 22, row_y + 4,
                                  bounds.right - 4, row_y + row_h - 4};
        DrawText(L"⋮", more, TokenColor(theme, Token::TextSecondary));
    }

    // PerPane 模式：窗格内独立树。窗格宽度不足 400px 时默认折叠，
    // 但 force_per_pane_tree 由用户选择优先。
    const float list_top = RowTopInPane(bounds.top, metrics, pane_status_visible);
    const float list_bottom = ListBottomInPane(bounds.bottom, metrics, pane_status_visible);

    // PerPane 模式：在窗格内画独立树区域。窗格宽度 <400px 时默认折叠，
    // 但用户设置 force_per_pane_tree 优先（高分辨率大屏需求）。
    float tree_width = 0.0f;
    if (tree_mode == TreeMode::PerPane && data.state && data.state->tree_open) {
        const bool narrow = Width(bounds) < 400.0f && !data.state->force_tree;
        if (!narrow) {
            tree_width = (std::max)(88.0f,
                            (std::min)(150.0f, Width(bounds) - 120.0f - 16.0f));
            const D2D1_RECT_F tree_area = {
                bounds.left + 2, list_top,
                bounds.left + 2 + tree_width, list_bottom};
            brush_->SetColor(ToD2D(TokenColor(theme, Token::SurfaceRaised)));
            target_->FillRectangle(tree_area, brush_);

            // 示意树节点：此电脑 → 本地磁盘 → 当前目录。
            const wchar_t* nodes[] = {L"▾ 此电脑", L"  ▾ 本地磁盘 (C:)", L"    ▸ Users", L"    ▸ Windows"};
            for (std::size_t i = 0; i < 4; ++i) {
                const float y = list_top + 4.0f + static_cast<float>(i) * 18.0f;
                if (y + 18.0f > list_bottom) break;
                DrawText(nodes[i],
                         {tree_area.left + 4, y, tree_area.right - 2, y + 18},
                         TokenColor(theme, Token::TextSecondary));
            }
            brush_->SetColor(ToD2D(TokenColor(theme, Token::BorderSubtle)));
            target_->DrawRectangle(tree_area, brush_, 1.0f);
        }
    }

    // 文件列表：只绘制可见行（虚拟化），树占据的宽度不计入列表。
    const float list_left = bounds.left + 4 + tree_width;
    if (data.snapshot) {
        // 即时过滤：仅在 filter_text 或快照变化时重算索引，其余帧复用。
        // 100 万文件全量过滤实测 212 ms，不能每帧做。
        const std::wstring filter_text = data.state ? data.state->filter_text : L"";
        const bool filtering = !filter_text.empty();
        const PaneId cache_key = data.state ? data.state->id : 0;
        auto& cache = filter_cache_[cache_key];
        // 按 revision 而非堆地址判断失效：布局切换时快照被释放并用相同
        // 地址重新分配，裸指针比较会误判为未变化，用旧索引访问新快照越界崩溃。
        if (filtering &&
            (cache.text != filter_text ||
             cache.snapshot_revision != data.snapshot->revision)) {
            SearchQuery filter_query;
            filter_query.text = filter_text;
            filter_query.mode = MatchMode::Substring;
            cache.indices = FilterSnapshot(*data.snapshot, filter_query);
            cache.text = filter_text;
            cache.snapshot_revision = data.snapshot->revision;
        }
        const std::size_t row_total = filtering
            ? cache.indices.size() : data.snapshot->records.size();

        const float list_row_h = metrics.row_height;
        const std::size_t first_row = data.state ? data.state->scroll_position : 0;
        // 用括号包裹 std::max/min，避开 Windows 头文件中同名的宏。
        const std::size_t visible_rows =
            static_cast<std::size_t>((std::max)(0.0f, (list_bottom - list_top) / list_row_h)) + 1;
        const std::size_t last_row = (std::min)(row_total, first_row + visible_rows);

        for (std::size_t i = first_row; i < last_row; ++i) {
            const std::size_t record_index = filtering ? cache.indices[i] : i;
            const auto& record = data.snapshot->records[record_index];
            const float y = list_top + static_cast<float>(i - first_row) * list_row_h;
            const D2D1_RECT_F row = {list_left, y, bounds.right - 4, y + list_row_h};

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
                list_left + 4, y + 2,
                list_left + 4 + metrics.icon_size, y + 2 + metrics.icon_size};
            brush_->SetColor(ToD2D(record.is_directory
                                       ? TokenColor(theme, Token::AccentDefault)
                                       : TokenColor(theme, Token::BorderStrong)));
            target_->DrawRectangle(icon, brush_, 1.0f);

            const auto name = data.snapshot->name_of(record);
            DrawText(std::wstring(name),
                     {list_left + 8 + metrics.icon_size, y,
                      bounds.right - 8, y + list_row_h},
                     TokenColor(theme, Token::TextPrimary));
        }

        // 异步枚举期间列表为空：给出明确反馈，避免用户以为卡死。
        if (row_total == 0 && !data.snapshot->enumerated) {
            DrawText(L"正在枚举…",
                     {list_left + 8, list_top + 8, bounds.right - 8, list_top + 28},
                     TokenColor(theme, Token::TextSecondary));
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
