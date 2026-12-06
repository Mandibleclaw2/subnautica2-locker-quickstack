param(
    [string] $Zig = 'zig',
    [switch] $Test
)

$ErrorActionPreference = 'Stop'
$compiler = (Get-Command $Zig -CommandType Application).Path
$sources = @(
    (Join-Path $PSScriptRoot 'stack_runtime.c'),
    (Join-Path $PSScriptRoot 'stack_policy.c'),
    (Join-Path $PSScriptRoot 'stack_branches.S')
)
$flags = @('-std=c11', '-O2', '-Wall', '-Wextra', '-Werror')
$library = Join-Path $PSScriptRoot 'stacking.dll'
$working = Join-Path ([System.IO.Path]::GetTempPath()) ('LockerQuickstack-build-' + [guid]::NewGuid())
New-Item -ItemType Directory -Path $working | Out-Null
Push-Location -LiteralPath $working
try {
    & $compiler cc @flags -shared -s @sources -o 'stacking.dll'
    if ($LASTEXITCODE -ne 0) { throw 'Could not build stacking.dll.' }

    if ($Test) {
        $testApp = Join-Path $working 'stack-test.exe'
        $policy = Join-Path $PSScriptRoot 'stack_policy.c'
        $policyFixture = Join-Path $PSScriptRoot 'tests/stack_policy_test.c'
        $runtimeFixture = Join-Path $PSScriptRoot 'tests/stack_runtime_test.c'
        $branchHarness = Join-Path $PSScriptRoot 'tests/stack_branch_harness.S'
        $assembly = Join-Path $PSScriptRoot 'stack_branches.S'
        & $compiler cc @flags -s $policy $policyFixture -o $testApp
        if ($LASTEXITCODE -ne 0) { throw 'Could not build the stacking policy test.' }
        & $testApp
        if ($LASTEXITCODE -ne 0) { throw 'The stacking policy test failed.' }

        & $compiler cc @flags -s $policy $assembly $branchHarness $runtimeFixture -o $testApp
        if ($LASTEXITCODE -ne 0) { throw 'Could not build the stacking runtime test.' }
        & $testApp
        if ($LASTEXITCODE -ne 0) { throw 'The stacking runtime test failed.' }
    }

    Copy-Item -LiteralPath (Join-Path $working 'stacking.dll') -Destination $library -Force
} finally {
    Pop-Location
    Get-ChildItem -LiteralPath $working -File | ForEach-Object { Remove-Item -LiteralPath $_.FullName }
    Remove-Item -LiteralPath $working
}
