# 主题包与作用域规则

| 字段 | 内容 |
| --- | --- |
| 工作项 | `W-hid-P16` |
| 规则来源 | ADR-0008（Accepted）、ADR-0007（无生成器） |
| 实现 | `src/ui/theme_pack.*`、`src/ui/theme.h` |

## 1. 主题包格式

`theme.json` 只允许以下顶层字段：

```json
{
  "id": "hid-high-contrast-light",
  "name": "高对比浅色",
  "dark": false,
  "primitive": { "slate.50": "#f8fafc", "...": "..." },
  "metric": { "rowHeight": 22, "iconSize": 18 }
}
```

| 字段 | 类型 | 规则 |
| --- | --- | --- |
| `id` | string | 稳定标识，建议 `hid-<name>` |
| `name` | string | 显示名（本阶段不本地化） |
| `dark` | bool | 决定使用哪套**内置** semantic 映射 |
| `primitive` | object | 必须提供完整色板，值为 `#rrggbb` |
| `metric` | object | 只允许 `rowHeight`/`iconSize`/`headerHeight`/`tabHeight`/`statusHeight` |
| `semantic` | — | **出现即拒绝加载**（ADR-0008 可信来源规则） |

## 2. 加载与校验

```cpp
auto result = hid::LoadThemePack(L"theme-packs/hid-warm-dark.json");
if (!result.loaded) {
    // result.diagnostic 含明确原因，不静默兜底
}
```

校验顺序：

1. JSON 语法（极简内置解析器，无第三方依赖）
2. `semantic` 字段是否存在 → 拒绝
3. primitive 颜色格式 `#rrggbb`
4. metric 键是否为白名单、值是否为正数
5. `ValidateThemeDetailed()`：引用完整性、对比度、metric 正值

失败时返回 `diagnostic` 并回退默认主题。

## 3. 六套皮肤清单

| # | 主题 | 来源 | dark | 校验 | metric 特点 |
| --- | --- | --- | --- | --- | --- |
| 1 | 浅色 | 内置 | 否 | 通过 | 默认 |
| 2 | 深色 | 内置 | 是 | 通过 | 默认 |
| 3 | 品牌青 | 内置 | 是 | 通过 | 默认 |
| 4 | 高对比浅色 | `hid-high-contrast-light.json` | 否 | 通过 | 行高 22、图标 18 |
| 5 | 暖灰深色 | `hid-warm-dark.json` | 是 | 通过 | 默认 |
| 6 | 青蓝高对比 | `hid-cyan-high-contrast.json` | 是 | 通过 | 行高 21、图标 17 |

内置 3 套用 `Ctrl+D` 循环；主题包 3 套通过 `LoadThemePack()` 加载（UI 切换入口留后续周期）。

**生成方式**：`python scripts/generate-skins.py` 从内置色板派生主题包。

## 4. 作用域规则

窗格/模块局部覆盖用 `PaneThemeOverride`，**只能覆盖 component token**，且必须经过 semantic 解析：

```cpp
hid::PaneThemeOverride override;
override.pane_id = 1;
override.component_overrides[hid::ComponentToken::PaneBorder] =
    hid::Token::AccentDefault;
```

| 规则 | 说明 |
| --- | --- |
| 粒度 | 单个窗格（`PaneId`） |
| 可写 | `ComponentToken` → `Token` 的映射 |
| 不可写 | primitive 色值、semantic 映射 |
| 解析链 | component → semantic → primitive |
| 未覆盖项 | 回退主题默认值，不影响其他窗格 |
| 原生控件 | 不直接改原生控件主题；只走自绘 token |

渲染器调用 `PaneComponentColor(theme, override, token)` 取色。当前接线点：窗格边框。

## 5. 可信边界

| 项 | 状态 |
| --- | --- |
| 在线主题下载/上传 | **不开放**（ADR-0008 明确） |
| 主题包来源 | 仅本地文件，随仓或用户放置 |
| 许可证登记 | 主题包文件头建议加来源说明；本阶段不强制校验 |
| semantic 覆盖 | 结构性禁止（解析器拒绝 + Token 枚举不可注入） |

## 6. 验证

```powershell
cd C:\Project\HIA-Dir\prjs\HIA-Dir-Win
.\scripts\build.ps1 -TestOnly
.\build\theme_pack_test.exe   # 主题包可信来源规则 + 6 套皮肤加载
.\build\theme_test.exe        # 组件层 + 作用域规则
```

当前结果：主题包测试 14/14 通过，主题测试全部通过。
