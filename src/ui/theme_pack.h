// <lang>
// <zh-CN>主题包加载：解析 theme.json，只接受 primitive/metric/id/name/dark，
// semantic 字段出现即拒绝（ADR-0008 可信来源规则）。
// 用项目自带极简 JSON 解析，不引入第三方依赖（ADR-0007 零 npm）。
// 设计依据：dev/adr/ADR-0008 §3、design/software/layout-model.md §3.3。</zh-CN>
// <en>Theme package loader: parse theme.json with a minimal built-in JSON
// reader. Semantic overrides are rejected. Reference: ADR-0008 §3.</en>
// </lang>
#pragma once

#include "theme.h"

#include <string>

namespace hid {

struct ThemePackResult {
    bool loaded = false;
    Theme theme;
    std::wstring diagnostic;  // 失败原因，UI 可展示
};

// 从文件内容解析主题包。调用方负责读文件（便于测试）。
// semantic 字段出现即拒绝；未知 primitive 警告但不致命。
ThemePackResult ParseThemePack(const std::string& json_text);

// 从路径加载主题包。
ThemePackResult LoadThemePack(const std::wstring& path);

// 内置主题数量（含 3 套基础 + 扩展皮肤），供清单展示。
std::size_t BuiltinThemePackCount() noexcept;

} // namespace hid
