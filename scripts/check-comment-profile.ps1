# <lang>
# <zh-CN>双语 ROP 注释 profile 检查 gate。只读源码，输出真实通过/失败列表。
# 规则见 dev/adr/ADR-0007-documentation-system-adoption.md。
# </zh-CN>
# <en>Bilingual ROP comment profile gate. Read-only source checker.</en>
# </lang>
param([string]$Root = (Split-Path -Parent $PSScriptRoot))

$ErrorActionPreference = 'Stop'
$script:skipReported = $false
$srcDir = Join-Path $Root 'src'
$files = Get-ChildItem -LiteralPath $srcDir -Recurse -File |
    Where-Object { $_.Extension -in @('.cpp', '.h', '.hpp') } |
    Sort-Object FullName

$passed = @()
$failed = @()

foreach ($file in $files) {
    $lines = Get-Content -LiteralPath $file.FullName -TotalCount 25
    $reasons = @()

    $langOpen = ($lines | Select-String -SimpleMatch '<lang>' | Select-Object -First 1).LineNumber
    $langClose = ($lines | Select-String -SimpleMatch '</lang>' | Select-Object -First 1).LineNumber
    if (-not $langOpen -or -not $langClose) {
        $reasons += 'missing <lang> block'
    }

    $zhLine = ($lines | Select-String -SimpleMatch '<zh-CN>' | Select-Object -First 1).LineNumber
    $enLine = ($lines | Select-String -SimpleMatch '<en>' | Select-Object -First 1).LineNumber
    if (-not $zhLine) { $reasons += 'missing <zh-CN>' }
    if (-not $enLine) { $reasons += 'missing <en>' }
    if ($zhLine -and $enLine -and $enLine -lt $zhLine) {
        $reasons += '<en> before <zh-CN>'
    }

    # 中文段必须含可追溯标记：design/、ADR-、W-hid- 或契约关键词。
    # 同时检查 design/... 引用指向的文档真实存在（代码→文档链接可用性）。
    if ($zhLine -and $enLine) {
        $zhText = ($lines[($zhLine - 1)..($enLine - 2)] -join ' ')
        if ($zhText -notmatch 'design/|ADR-|W-hid-|契约|设计依据') {
            $reasons += 'no traceable design reference in zh-CN block'
        }

        # 代码仓位于 <WorkZone>/prjs/HIA-Dir-Win，设计文档与 ADR 在 WorkZone 根。
        # CI 只 checkout 公开代码仓，没有 WorkZone：此时跳过引用存在性检查并
        # 明确输出 SKIP，不伪装成"全部通过"。本地 L0/L2 仍完整检查。
        $workZone = Split-Path -Parent (Split-Path -Parent $Root)
        $hasWorkZone = Test-Path -LiteralPath (Join-Path $workZone 'design')
        if (-not $hasWorkZone) {
            if (-not $script:skipReported) {
                Write-Output 'SKIP reference-existence: WorkZone not available (CI checkout)'
                $script:skipReported = $true
            }
        } else {
            foreach ($match in [regex]::Matches($zhText, 'design/[\w\-./]+\.md')) {
                $target = Join-Path $workZone $match.Value
                if (-not (Test-Path -LiteralPath $target)) {
                    $reasons += "design reference not found: $($match.Value)"
                }
            }
            foreach ($match in [regex]::Matches($zhText, 'ADR-(\d{4})')) {
                $found = Get-ChildItem -LiteralPath (Join-Path $workZone 'dev\adr') -Filter "ADR-$($match.Groups[1].Value)-*.md" -ErrorAction SilentlyContinue
                if (-not $found) {
                    $reasons += "ADR reference not found: $($match.Value)"
                }
            }
        }
    }

    if ($reasons.Count -eq 0) {
        $passed += $file.FullName
    } else {
        $failed += [pscustomobject]@{ File = $file.FullName; Reasons = ($reasons -join '; ') }
    }
}

Write-Output "checked=$($files.Count) passed=$($passed.Count) failed=$($failed.Count)"
foreach ($item in $failed) {
    $relative = $item.File.Substring($Root.Length + 1)
    Write-Output "FAIL $relative : $($item.Reasons)"
}

if ($failed.Count -gt 0) { exit 1 }
Write-Output 'all comment profiles passed'
exit 0
