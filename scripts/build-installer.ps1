# <lang>
# <zh-CN>安装版构建：从单一版本锚点生成 ISS，调用工作区内的 Inno Setup
# 编译器生成安装程序。安装程序不接管文件关联，升级保留用户数据。
# 设计依据：W-hid-P23、C-hid-P4 共同目标 §5。</zh-CN>
# <en>Build the installer using the workspace-local Inno Setup compiler.</en>
# </lang>
param()

$ErrorActionPreference = 'Stop'
$repo = Split-Path -Parent $PSScriptRoot
$workZone = Split-Path -Parent (Split-Path -Parent $repo)
$iscc = Join-Path $workZone 'tools\InnoSetup6\ISCC.exe'
$exe = Join-Path $repo 'build\hia-dir.exe'
$output = Join-Path $repo 'output'

if (-not (Test-Path -LiteralPath $iscc)) {
    throw "Inno Setup compiler not found: $iscc"
}
if (-not (Test-Path -LiteralPath $exe)) {
    throw "application not found: $exe (run scripts/build.ps1 first)"
}

# 与便携版共用过期产物防护。
$exeTime = (Get-Item -LiteralPath $exe).LastWriteTimeUtc
$newer = @(Get-ChildItem -LiteralPath (Join-Path $repo 'src') -Recurse -File |
           Where-Object { $_.LastWriteTimeUtc -gt $exeTime })
if ($newer.Count -gt 0) {
    throw "application is older than $($newer.Count) source file(s); run full build.ps1"
}

python (Join-Path $PSScriptRoot 'generate-installer-script.py')
if ($LASTEXITCODE -ne 0) { throw 'installer script generation failed' }

New-Item -ItemType Directory -Force -Path $output | Out-Null
$iss = Join-Path $PSScriptRoot 'hia-dir.iss'
& $iscc "/O$output" $iss
if ($LASTEXITCODE -ne 0) { throw "ISCC failed with exit $LASTEXITCODE" }

$anchor = Get-Content -Raw -Encoding UTF8 (Join-Path $repo 'version.json') | ConvertFrom-Json
$setup = Join-Path $output "HIA-Dir-$($anchor.version)-windows-x64-setup.exe"
if (-not (Test-Path -LiteralPath $setup)) { throw "installer not produced: $setup" }
$hash = (Get-FileHash -LiteralPath $setup -Algorithm SHA256).Hash.ToLowerInvariant()
Write-Output "setup=$setup"
Write-Output "bytes=$((Get-Item -LiteralPath $setup).Length)"
Write-Output "sha256=$hash"
