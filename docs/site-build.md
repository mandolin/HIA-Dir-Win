# 站点构建与内容维护

| 字段 | 内容 |
| --- | --- |
| 工作项 | `W-hid-P11` |
| 技术 | Python 3.12 标准库，无 npm 依赖（ADR-0007） |
| 状态 | 本地可构建，**未上线**（`W-hid-P12` 承接线上复核） |

## 1. 构建

```powershell
cd C:\Project\HIA-Dir\prjs\HIA-Dir-Win
python scripts\build-site.py
python scripts\check-site-links.py
```

产出在 `site/dist/`：

```text
site/dist/index.html           → 重定向到 zh-CN/index.html
site/dist/zh-CN/*.html         → 中文页面（正文来自 docs/）
site/dist/en/*.html            → 英文页面（正文未翻译时有明确提示）
```

## 2. 单一来源

| 内容 | 来源 | 说明 |
| --- | --- | --- |
| 页面清单、标题、导航 | `site/manifest.json` | **路径单一来源**，改一处全站同步 |
| UI 文案 | `site/_translations/<lang>.json` | 只放界面词，不放正文 |
| 正文 | `docs/*.md` | 不复制到翻译目录 |
| 样式 | `scripts/build-site.py` 内联 | 无外部 CSS 文件 |

**禁止**：手写 HTML、在翻译目录放正文副本、在多个地方重复导航链接。

## 3. 新增页面

1. 在 `docs/` 写 Markdown 正文。
2. 在 `site/manifest.json` 的 `pages` 加一项：`id` / `source` / `title` / `output`。
3. 若新标题需要翻译，两个 `_translations/*.json` 都加 UI 词（标题本身写在 manifest 的 `title` 里）。
4. 跑构建与链接检查。

## 4. 语言规则（ADR-0006）

- 首批 `zh-CN` 与 `en`，默认 `zh-CN`。
- 英文页正文尚未完成时，页面顶部显示明确提示，**不假装翻译**，不混用中英截图与示例。
- 正文按语言分别维护：未来英文正文放在 `docs/en/`，并在 manifest 中按语言指定 `source`。
- 文件名与路径是用户数据，不翻译。

## 5. 链接检查

`scripts/check-site-links.py` 扫描所有生成页面的 `href`，排除外部链接与锚点，验证目标文件存在。当前结果：

```text
pages=12 links_checked=98 missing=0
all internal links resolve
```

这个检查防止 Portal 曾出现的 404 与门禁静默失效。

## 6. 已知限制

| 项 | 说明 |
| --- | --- |
| 未上线 | 仅本地产物，`W-hid-P12` 做线上复核 |
| 英文正文 | 全部待补，当前显示提示 |
| 多版本切换 | `W-hid-P13` 调研后定 |
| Markdown 子集 | 只支持标题/表格/列表/代码块/引用/行内格式，复杂 HTML 不支持 |
| 文档生成器 | 不存在（ADR-0007），这是站点构建器，不是代码文档生成器 |
