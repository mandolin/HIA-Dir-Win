# <lang>
# <zh-CN>便携版打包：从构建产物生成独立 ZIP，附中文 README 与版本信息。
# 便携约定：不写注册表、不改文件关联，解压即用（HIA 生态约定）。
# 设计依据：C-hid-P4 W-hid-P23、HIA HugeRTE README、W-hid-P22 版本锚点。</zh-CN>
# <en>Build a portable ZIP from the release artifacts.</en>
# </lang>
param(
    [string]$Configuration = 'Release'
)

$ErrorActionPreference = 'Stop'
$repo = Split-Path -Parent $PSScriptRoot
$buildDir = Join-Path $repo 'build'
$outputDir = Join-Path $repo 'output'
$exe = Join-Path $buildDir 'hia-dir.exe'

if (-not (Test-Path -LiteralPath $exe)) {
    throw "release executable not found: $exe (run scripts/build.ps1 first)"
}

# 门禁 L1 使用 -TestOnly，不会重建应用 exe。若 exe 比源码旧，
# 打包出来的是过期产物——必须拒绝，不能静默放行（W-hid-P23 实测发现）。
$exeTime = (Get-Item -LiteralPath $exe).LastWriteTimeUtc
$newerSources = @(Get-ChildItem -LiteralPath (Join-Path $repo 'src') -Recurse -File |
                  Where-Object { $_.LastWriteTimeUtc -gt $exeTime })
if ($newerSources.Count -gt 0) {
    $names = ($newerSources | Select-Object -First 5 | ForEach-Object { $_.Name }) -join ', '
    throw "executable is older than $($newerSources.Count) source file(s): $names (run full scripts/build.ps1, not -TestOnly)"
}

$anchor = Get-Content -Raw -Encoding UTF8 (Join-Path $repo 'version.json') | ConvertFrom-Json
$version = $anchor.version
$zipName = "HIA-Dir-$version-windows-x64-portable.zip"
$stageDir = Join-Path $outputDir "stage-$version"

# 干净重建暂存目录，避免残留文件混入。
if (Test-Path -LiteralPath $stageDir) { Remove-Item -LiteralPath $stageDir -Recurse -Force }
New-Item -ItemType Directory -Force -Path $stageDir | Out-Null
New-Item -ItemType Directory -Force -Path $outputDir | Out-Null

Copy-Item -LiteralPath $exe -Destination (Join-Path $stageDir 'hia-dir.exe')
Copy-Item -LiteralPath (Join-Path $repo 'CHANGELOG.md') -Destination (Join-Path $stageDir 'CHANGELOG.md')
Copy-Item -LiteralPath (Join-Path $repo 'docs\usage.md') -Destination (Join-Path $stageDir '使用说明.md')
Copy-Item -LiteralPath (Join-Path $repo 'docs\commands.md') -Destination (Join-Path $stageDir '命令与快捷键.md') -ErrorAction SilentlyContinue
# 18 套 HugeRTE 主题包随便携版分发（C-hid-P6-S1 B0）。
Copy-Item -LiteralPath (Join-Path $repo 'theme-packs') -Destination (Join-Path $stageDir 'theme-packs') -Recurse -Force

$readme = @"
# HIA-Dir $version（便携版）

## 使用

1. 解压到任意目录。
2. 双击 `hia-dir.exe` 启动。需要 Windows 10/11 x64。
3. 快捷键与操作见 `使用说明.md`、`命令与快捷键.md`；版本记录见 `CHANGELOG.md`。
4. `theme-packs/` 内含 18 套 HugeRTE 内置主题，主题 UI 入口与持久化在打磨中。

## 便携边界

- 本程序不写注册表、不静默接管文件关联。
- 如需用「打开方式」关联目录，请在 Windows 中手动选择本程序。
- 配置与状态保存在程序目录下的 `data/`，卸载只需删除整个目录。

## 版本

版本 `$version`（$($anchor.stage)）。测试版候选，供打磨试用。
"@
[IO.File]::WriteAllText((Join-Path $stageDir 'README.md'), $readme,
                        (New-Object Text.UTF8Encoding($false)))

# ZIP entry 时间来自文件 LastWriteTime：固定为版本锚点日期，
# 让同一源码两次打包得到相同 SHA-256（可复现构建）。
$fixedTime = [datetime]::ParseExact($anchor.date, 'yyyy-MM-dd',
                                    [Globalization.CultureInfo]::InvariantCulture,
                                    [Globalization.DateTimeStyles]::AssumeUniversal)
foreach ($file in Get-ChildItem -LiteralPath $stageDir -File) {
    $file.LastWriteTimeUtc = $fixedTime
}

$zipPath = Join-Path $outputDir $zipName
if (Test-Path -LiteralPath $zipPath) { Remove-Item -LiteralPath $zipPath -Force }
Compress-Archive -Path (Join-Path $stageDir '*') -DestinationPath $zipPath -CompressionLevel Optimal

$hash = (Get-FileHash -LiteralPath $zipPath -Algorithm SHA256).Hash.ToLowerInvariant()
$size = (Get-Item -LiteralPath $zipPath).Length
Write-Output "version=$version"
Write-Output "zip=$zipPath"
Write-Output "bytes=$size"
Write-Output "sha256=$hash"
Write-Output "files=$(@(Get-ChildItem -LiteralPath $stageDir -File).Count)"
