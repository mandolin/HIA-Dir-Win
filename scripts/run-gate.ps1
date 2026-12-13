# <lang>
# <zh-CN>分层门禁入口：L0 静态检查、L1 提交阻断、L2 发布硬门禁。
# 每层必须通过才能进入下一层；失败即输出真实诊断并非零退出。
# 设计依据：C-hid-P4 共同目标 §2–§3、ADR-0007、ADR-0008。</zh-CN>
# <en>Layered gate runner: L0 static, L1 commit-blocking, L2 release gate.</en>
# </lang>
param(
    [Parameter(Mandatory = $true)]
    [ValidateSet('L0', 'L1', 'L2')]
    [string]$Level
)

$ErrorActionPreference = 'Stop'
$repo = Split-Path -Parent $PSScriptRoot
$workZone = Split-Path -Parent (Split-Path -Parent $repo)
$scriptDir = Join-Path $repo 'scripts'
$failures = [System.Collections.Generic.List[string]]::new()

function Invoke-Check([string]$Name, [scriptblock]$Body) {
    Write-Output "--- $Name ---"
    try {
        & $Body
        if ($LASTEXITCODE -ne 0) {
            $failures.Add("$Name (exit $LASTEXITCODE)")
            Write-Output "FAIL $Name"
        } else {
            Write-Output "OK $Name"
        }
    } catch {
        $failures.Add("$Name ($($_.Exception.Message))")
        Write-Output "FAIL $Name : $($_.Exception.Message)"
    }
}

Write-Output "gate=$Level repo=$repo"

# ---------- L0：静态检查，无编译 ----------
if ($Level -in @('L0', 'L1', 'L2')) {
    Invoke-Check 'L0/comment-profile' {
        & (Join-Path $scriptDir 'check-comment-profile.ps1') -Root $repo
    }

    Invoke-Check 'L0/accessibility-brand' {
        Push-Location $repo
        try { python (Join-Path $scriptDir 'check-accessibility.py') }
        finally { Pop-Location }
    }

    Invoke-Check 'L0/command-registry' {
        Push-Location $repo
        try { python (Join-Path $scriptDir 'check-commands.py') }
        finally { Pop-Location }
    }

    Invoke-Check 'L0/version-consistency' {
        Push-Location $repo
        try { python (Join-Path $scriptDir 'check-version.py') }
        finally { Pop-Location }
    }

    Invoke-Check 'L0/site-links' {
        Push-Location $repo
        try {
            # 先生成产物，避免 0 页 0 链接的假通过。
            python (Join-Path $scriptDir 'build-site.py')
            if ($LASTEXITCODE -ne 0) { return }
            python (Join-Path $scriptDir 'check-site-links.py')
        }
        finally { Pop-Location }
    }
}

# ---------- L1：编译与单元测试 ----------
if ($Level -in @('L1', 'L2')) {
    Invoke-Check 'L1/build-and-tests' {
        Push-Location $repo
        try { & (Join-Path $scriptDir 'build.ps1') -TestOnly }
        finally { Pop-Location }
    }
}

# ---------- L2：发布硬门禁 ----------
if ($Level -eq 'L2') {
    Invoke-Check 'L2/negative-proofs' {
        Push-Location $repo
        try { python (Join-Path $scriptDir 'negative-gate-tests.py') }
        finally { Pop-Location }
    }

    Invoke-Check 'L2/release-gate' {
        Push-Location $repo
        try { python (Join-Path $scriptDir 'check-release.py') }
        finally { Pop-Location }
    }

    Invoke-Check 'L2/isolated-smoke' {
        Push-Location $repo
        try { python (Join-Path $scriptDir 'smoke-release.py') }
        finally { Pop-Location }
    }

    Invoke-Check 'L2/perf-evidence' {
        # 性能门禁档（10 万/100 万）尚未实测，不伪造通过。
        # 这里只检查是否已有结构化证据文件。
        $evidence = Join-Path $workZone 'dev\evidence\performance'
        $files = @(Get-ChildItem -LiteralPath $evidence -Filter 'run-*.json' -ErrorAction SilentlyContinue)
        if ($files.Count -eq 0) { throw 'no performance evidence found' }
        Write-Output "performance_evidence_files=$($files.Count)"
        Write-Output "NOTE gate-level (100k/1M) benchmarks not measured; see W-hid-P19 closeout"
    }
}

Write-Output "gate=$Level checks_failed=$($failures.Count)"
if ($failures.Count -gt 0) {
    foreach ($f in $failures) { Write-Output "FAILED: $f" }
    exit 1
}
Write-Output "gate=$Level PASS"
exit 0
