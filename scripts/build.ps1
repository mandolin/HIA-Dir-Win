# <lang>
# <zh-CN>HIA-Dir-Win 构建脚本：用 MSVC 直接编译，不引入 cmake 依赖。
# 编译核心库单测与应用可执行文件。需在 PowerShell 7 下运行。
# 设计依据：ADR-0001 技术栈选型、W-hid-P4 构建入口。</zh-CN>
# <en>Build script using MSVC directly, without a cmake dependency.</en>
# </lang>
param(
    [switch]$TestOnly,
    [switch]$Clean
)

$ErrorActionPreference = 'Stop'

# 双语 ROP 注释 gate：先于编译运行，失败即中止（ADR-0007）。
# 版本生成物必须从单一锚点同步（W-hid-P22）。
# 命令帮助页从注册表生成（W-hid-P25）。
python (Join-Path $PSScriptRoot 'generate-commands-doc.py')
if ($LASTEXITCODE -ne 0) { throw 'command doc generation failed' }

Write-Output '=== version generation ==='
python (Join-Path $PSScriptRoot 'generate-version.py')
if ($LASTEXITCODE -ne 0) { throw 'version generation failed' }

Write-Output '=== bilingual comment profile gate ==='
& (Join-Path $PSScriptRoot 'check-comment-profile.ps1') -Root (Split-Path -Parent $PSScriptRoot)
if ($LASTEXITCODE -ne 0) { throw 'comment profile gate failed' }

$repo = Split-Path -Parent $PSScriptRoot
$out = Join-Path $repo 'build'
$src = Join-Path $repo 'src'
$tests = Join-Path $repo 'tests'

# 动态定位 MSVC 与 Windows SDK：本机与 GitHub Runner 的版本不同，
# 硬编码版本号会让 CI 找不到 cl（W-hid-P20 实测失败）。
$vswhere = "${env:ProgramFiles(x86)}\Microsoft Visual Studio\Installer\vswhere.exe"
$vsInstall = $null
if (Test-Path -LiteralPath $vswhere) {
    $vsInstall = & $vswhere -latest -products * `
        -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 `
        -property installationPath
}
if (-not $vsInstall) {
    # 本机仅有 BuildTools 时 vswhere 仍可返回该路径；失败则给出明确诊断。
    throw 'MSVC toolchain not found (vswhere returned no installation)'
}
$msvcRoot = Join-Path $vsInstall 'VC\Tools\MSVC'
$versions = @(Get-ChildItem -LiteralPath $msvcRoot -Directory |
              Sort-Object Name -Descending)
if ($versions.Count -eq 0) { throw "no MSVC toolset under $msvcRoot" }
$vctools = $versions[0].FullName

$sdkRoot = 'C:\Program Files (x86)\Windows Kits\10'
$sdkInclude = Join-Path $sdkRoot 'Include'
if (-not (Test-Path -LiteralPath $sdkInclude)) { throw "Windows SDK not found at $sdkRoot" }
$sdkVersions = @(Get-ChildItem -LiteralPath $sdkInclude -Directory |
                 Where-Object { $_.Name -match '^10\.0\.' } |
                 Sort-Object Name -Descending)
if ($sdkVersions.Count -eq 0) { throw "no Windows SDK 10.x under $sdkInclude" }
$sdkVer = $sdkVersions[0].Name

Write-Output "toolchain: msvc=$($versions[0].Name) sdk=$sdkVer"
$env:INCLUDE = "$vctools\include;$sdkRoot\Include\$sdkVer\ucrt;$sdkRoot\Include\$sdkVer\um;$sdkRoot\Include\$sdkVer\shared"
$env:LIB = "$vctools\lib\x64;$sdkRoot\Lib\$sdkVer\ucrt\x64;$sdkRoot\Lib\$sdkVer\um\x64"
$env:PATH = "$vctools\bin\Hostx64\x64;$env:PATH"

if ($Clean -and (Test-Path $out)) { Remove-Item -LiteralPath $out -Recurse -Force }
New-Item -ItemType Directory -Force -Path $out | Out-Null

function Invoke-Cl($sources, $exeName, $extraLibs) {
    $exe = Join-Path $out $exeName
    # 多源文件时 /Fo 必须是目录（以反斜杠结尾），不能是单个目标文件。
    $objDir = $out.TrimEnd('\') + '\'
    $args = @('/nologo', '/utf-8', '/std:c++20', '/EHsc', '/W4', '/O2',
              "/I$src\core", "/I$src\ui", "/I$src\render", "/Fo$objDir", "/Fe:$exe") + $sources + @('/link') + $extraLibs
    # cl 的输出重定向到日志文件：既不污染 PowerShell 函数返回值，
    # 也保留编译诊断供排查。
    $log = Join-Path $out ($exeName + '.log')
    & cl @args > $log 2>&1
    $code = $LASTEXITCODE
    if ($code -ne 0) {
        Get-Content -LiteralPath $log | Select-Object -First 20 | Out-String | Write-Output
        throw "build failed: $exeName (exit $code)"
    }
    return $exe
}

Write-Output '=== layout engine test ==='
$testExe = Invoke-Cl @(
    (Join-Path $src 'core\layout_tree.cpp'),
    (Join-Path $src 'core\pane_state.cpp'),
    (Join-Path $src 'core\snapshot.cpp'),
    (Join-Path $tests 'layout_tree_test.cpp')
) 'layout_tree_test.exe' @()
& $testExe
if ($LASTEXITCODE -ne 0) { throw 'layout engine tests failed' }

Write-Output '=== file operation contract tests ==='
$fileExe = Invoke-Cl @(
    (Join-Path $src 'core\file_operations.cpp'),
    (Join-Path $tests 'file_operations_test.cpp')
) 'file_operations_test.exe' @('shell32.lib', 'ole32.lib')
& $fileExe
if ($LASTEXITCODE -ne 0) { throw 'file operation contract tests failed' }

Write-Output '=== operation queue tests ==='
$queueExe = Invoke-Cl @(
    (Join-Path $src 'core\file_operations.cpp'),
    (Join-Path $src 'core\operation_queue.cpp'),
    (Join-Path $tests 'operation_queue_test.cpp')
) 'operation_queue_test.exe' @('shell32.lib', 'ole32.lib')
& $queueExe
if ($LASTEXITCODE -ne 0) { throw 'operation queue tests failed' }

Write-Output '=== hit test ==='
$hitExe = Invoke-Cl @(
    (Join-Path $src 'core\layout_tree.cpp'),
    (Join-Path $src 'ui\hit_test.cpp'),
    (Join-Path $tests 'hit_test_test.cpp')
) 'hit_test_test.exe' @()
& $hitExe
if ($LASTEXITCODE -ne 0) { throw 'hit test failed' }

Write-Output '=== theme validation tests ==='
$themeExe = Invoke-Cl @(
    (Join-Path $src 'ui\theme.cpp'),
    (Join-Path $tests 'theme_test.cpp')
) 'theme_test.exe' @()
& $themeExe
if ($LASTEXITCODE -ne 0) { throw 'theme validation tests failed' }

Write-Output '=== theme pack tests ==='
$packExe = Invoke-Cl @(
    (Join-Path $src 'ui\theme.cpp'),
    (Join-Path $src 'ui\theme_pack.cpp'),
    (Join-Path $tests 'theme_pack_test.cpp')
) 'theme_pack_test.exe' @()
# 主题包测试用相对路径读取 theme-packs/*.json，必须切到仓库根运行。
Push-Location $repo
& $packExe
$packCode = $LASTEXITCODE
Pop-Location
if ($packCode -ne 0) { throw 'theme pack tests failed' }

Write-Output '=== B4 UI message benchmark tool ==='
$uiPerfExe = Invoke-Cl @(
    (Join-Path $tests 'ui_msg_perf.cpp')
) 'ui_msg_perf.exe' @()
Write-Output "built=$uiPerfExe"

Write-Output '=== HugeRTE skin tests ==='
$hugeExe = Invoke-Cl @(
    (Join-Path $src 'ui\theme.cpp'),
    (Join-Path $src 'ui\theme_pack.cpp'),
    (Join-Path $tests 'huge_skins_test.cpp')
) 'huge_skins_test.exe' @()
Push-Location $repo
& $hugeExe
$hugeCode = $LASTEXITCODE
Pop-Location
if ($hugeCode -ne 0) { throw 'HugeRTE skin tests failed' }

Write-Output '=== search and compare tests ==='
$searchExe = Invoke-Cl @(
    (Join-Path $src 'core\snapshot.cpp'),
    (Join-Path $src 'core\search.cpp'),
    (Join-Path $src 'core\compare.cpp'),
    (Join-Path $tests 'search_compare_test.cpp')
) 'search_compare_test.exe' @()
& $searchExe
if ($LASTEXITCODE -ne 0) { throw 'search and compare tests failed' }

Write-Output '=== plugin host first-proof tests ==='
$pluginExe = Invoke-Cl @(
    (Join-Path $src 'core\plugin_host.cpp'),
    (Join-Path $tests 'plugin_host_test.cpp')
) 'plugin_host_test.exe' @()
& $pluginExe
if ($LASTEXITCODE -ne 0) { throw 'plugin host tests failed' }

Write-Output '=== watcher lifecycle regression ==='
$watcherExe = Invoke-Cl @(
    (Join-Path $src 'core\directory_watcher.cpp'),
    (Join-Path $tests 'watcher_lifecycle_test.cpp')
) 'watcher_lifecycle_test.exe' @()
& $watcherExe
if ($LASTEXITCODE -ne 0) { throw 'watcher lifecycle tests failed' }

$perfExe = Invoke-Cl @(
    (Join-Path $src 'core\snapshot.cpp'),
    (Join-Path $tests 'enum_perf.cpp')
) 'enum_perf.exe' @()
Write-Output "perf_tool=$perfExe"

$copyPerfExe = Invoke-Cl @(
    (Join-Path $src 'core\file_operations.cpp'),
    (Join-Path $tests 'copy_perf.cpp')
) 'copy_perf.exe' @('shell32.lib', 'ole32.lib')
Write-Output "copy_perf_tool=$copyPerfExe"

$searchPerfExe = Invoke-Cl @(
    (Join-Path $src 'core\snapshot.cpp'),
    (Join-Path $src 'core\search.cpp'),
    (Join-Path $src 'core\compare.cpp'),
    (Join-Path $tests 'search_perf.cpp')
) 'search_perf.exe' @()
Write-Output "search_perf_tool=$searchPerfExe"

if ($TestOnly) {
    Write-Output 'test-only done'
    exit 0
}

Write-Output '=== application ==='
# Windows 版本资源：先由 rc.exe 编译为 .res，再随应用链接。
$rcExe = Join-Path $sdkRoot "Bin\$sdkVer\x64\rc.exe"
if (-not (Test-Path -LiteralPath $rcExe)) { throw "rc.exe not found: $rcExe" }
$resFile = Join-Path $out 'version.res'
$rcSrc = Join-Path $src 'generated\version.rc'
& $rcExe /nologo /fo $resFile $rcSrc
if ($LASTEXITCODE -ne 0) { throw 'version resource compilation failed' }

$appExe = Invoke-Cl @(
    (Join-Path $src 'main.cpp'),
    (Join-Path $src 'core\layout_tree.cpp'),
    (Join-Path $src 'core\pane_state.cpp'),
    (Join-Path $src 'core\snapshot.cpp'),
    (Join-Path $src 'core\async_enumerator.cpp'),
    (Join-Path $src 'core\directory_watcher.cpp'),
    (Join-Path $src 'core\file_operations.cpp'),
    (Join-Path $src 'core\operation_queue.cpp'),
    (Join-Path $src 'core\search.cpp'),
    (Join-Path $src 'core\compare.cpp'),
    (Join-Path $src 'ui\theme.cpp'),
    (Join-Path $src 'ui\hit_test.cpp'),
    (Join-Path $src 'render\renderer.cpp')
) 'hia-dir.exe' @('user32.lib', 'gdi32.lib', 'd2d1.lib', 'dwrite.lib', 'dxguid.lib', 'shell32.lib', 'ole32.lib', $resFile)
Write-Output "built=$appExe"
