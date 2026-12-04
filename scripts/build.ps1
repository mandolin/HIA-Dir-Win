# <lang>
# <zh-CN>HIA-Dir-Win 构建脚本：用 MSVC 直接编译，不引入 cmake 依赖。
# 编译核心库单测与应用可执行文件。需在 PowerShell 7 下运行。</zh-CN>
# <en>Build script using MSVC directly, without a cmake dependency.</en>
# </lang>
param(
    [switch]$TestOnly,
    [switch]$Clean
)

$ErrorActionPreference = 'Stop'

$repo = Split-Path -Parent $PSScriptRoot
$out = Join-Path $repo 'build'
$src = Join-Path $repo 'src'
$tests = Join-Path $repo 'tests'

$vctools = 'C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\VC\Tools\MSVC\14.44.35207'
$sdkRoot = 'C:\Program Files (x86)\Windows Kits\10'
$sdkVer = '10.0.26100.0'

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
              "/I$src\core", "/I$src\ui", "/Fo$objDir", "/Fe:$exe") + $sources + @('/link') + $extraLibs
    # cl 的标准输出必须显式丢弃，否则会被 PowerShell 当作函数返回值，
    # 污染 $exe 变量。
    & cl @args | Out-Null
    if ($LASTEXITCODE -ne 0) { throw "build failed: $exeName" }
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

$perfExe = Invoke-Cl @(
    (Join-Path $src 'core\snapshot.cpp'),
    (Join-Path $tests 'enum_perf.cpp')
) 'enum_perf.exe' @()
Write-Output "perf_tool=$perfExe"

if ($TestOnly) {
    Write-Output 'test-only done'
    exit 0
}

Write-Output '=== application ==='
$appExe = Invoke-Cl @(
    (Join-Path $src 'main.cpp')
) 'hia-dir.exe' @('user32.lib', 'gdi32.lib', 'd2d1.lib', 'dwrite.lib', 'dxguid.lib', 'shell32.lib', 'ole32.lib')
Write-Output "built=$appExe"
