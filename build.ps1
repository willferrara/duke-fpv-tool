param(
    [ValidateSet('gen', 'test', 'sim', 'all')]
    [string]$Target = 'all'
)

$ErrorActionPreference = 'Stop'
$Root = Split-Path -Parent $MyInvocation.MyCommand.Path
Set-Location $Root

$BuildDir = Join-Path $Root 'build'
$FramesDir = Join-Path $BuildDir 'frames'

$CoreSources = @(
    'firmware\src\profiles\i2c_devices.c',
    'firmware\src\profiles\msp_crsf_defs.c',
    'firmware\src\ui\gfx.c',
    'firmware\src\ui\menu.c',
    'firmware\src\apps\app_triage.c',
    'firmware\src\apps\app_msp.c',
    'firmware\src\apps\app_crsf.c',
    'firmware\src\apps\app_pwm.c',
    'firmware\src\apps\app_lipo.c',
    'firmware\src\apps\app_sniffer.c',
    'firmware\src\apps\app_settings.c',
    'sim\mock_drone.c'
)

function Import-VsDevEnv {
    $vswhere = "${env:ProgramFiles(x86)}\Microsoft Visual Studio\Installer\vswhere.exe"
    if (-not (Test-Path $vswhere)) {
        return $false
    }
    $vsPath = & $vswhere -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
    if (-not $vsPath) {
        $vsPath = & $vswhere -latest -products * -property installationPath
    }
    if (-not $vsPath) {
        return $false
    }
    $vcvars = Join-Path $vsPath 'VC\Auxiliary\Build\vcvars64.bat'
    if (-not (Test-Path $vcvars)) {
        return $false
    }
    $envLines = cmd.exe /c "`"$vcvars`" >nul && set"
    foreach ($line in $envLines) {
        if ($line -match '^([^=]+)=(.*)$') {
            [System.Environment]::SetEnvironmentVariable($matches[1], $matches[2], 'Process')
        }
    }
    return [bool](Get-Command cl -ErrorAction SilentlyContinue)
}

function Find-Compiler {
    foreach ($cc in @('gcc', 'clang', 'zig', 'cl')) {
        if (Get-Command $cc -ErrorAction SilentlyContinue) {
            return $cc
        }
    }
    if (Import-VsDevEnv) {
        return 'cl'
    }
    throw 'No C compiler found (checked gcc, clang, zig, cl, and Visual Studio vcvars64.bat).'
}

function Invoke-Gen {
    Write-Host '==> [gen] Running python tools/gen_hw.py'
    & python 'tools\gen_hw.py'
    if ($LASTEXITCODE -ne 0) {
        throw "gen_hw.py failed with exit code $LASTEXITCODE"
    }
}

function Invoke-Compile {
    param(
        [string]$Compiler,
        [string[]]$Sources,
        [string]$OutExe,
        [bool]$IsGui
    )
    if (-not (Test-Path $BuildDir)) {
        New-Item -ItemType Directory -Path $BuildDir -Force | Out-Null
    }
    if ($Compiler -eq 'cl') {
        $objDir = (Join-Path $BuildDir 'obj') + '\'
        if (-not (Test-Path $objDir)) {
            New-Item -ItemType Directory -Path $objDir -Force | Out-Null
        }
        $flags = @('/nologo', '/W4', '/WX', '/TC', '/D_CRT_SECURE_NO_WARNINGS', '/Ifirmware\src', '/Ifirmware\include', "/Fo$objDir", "/Fe$OutExe")
        $args = $flags + $Sources
        if ($IsGui) {
            $args += @('/link', '/SUBSYSTEM:WINDOWS', 'user32.lib', 'gdi32.lib')
        }
        & cl @args
        if ($LASTEXITCODE -ne 0) {
            throw "MSVC compile failed for $OutExe"
        }
    } else {
        $flags = @('-std=c99', '-Wall', '-Wextra', '-Werror', '-Ifirmware/src', '-Ifirmware/include', '-o', $OutExe)
        $args = $flags + $Sources + @('-lm')
        if ($IsGui) {
            $args += @('-lgdi32', '-luser32', '-mwindows')
        }
        if ($Compiler -eq 'zig') {
            $zigArgs = @('cc') + $args
            & zig @zigArgs
        } else {
            & $Compiler @args
        }
        if ($LASTEXITCODE -ne 0) {
            throw "$Compiler compile failed for $OutExe"
        }
    }
}

function Invoke-Test {
    $cc = Find-Compiler
    Write-Host "==> [test] Compiling headless_test.exe with $cc"
    if (-not (Test-Path $FramesDir)) {
        New-Item -ItemType Directory -Path $FramesDir -Force | Out-Null
    }
    $exe = Join-Path $BuildDir 'headless_test.exe'
    Invoke-Compile -Compiler $cc -Sources ($CoreSources + @('sim\headless_test.c')) -OutExe $exe -IsGui $false
    Write-Host "==> [test] Running $exe"
    & $exe
    if ($LASTEXITCODE -ne 0) {
        throw "headless_test.exe failed with exit code $LASTEXITCODE"
    }
}

function Invoke-Sim {
    $cc = Find-Compiler
    Write-Host "==> [sim] Compiling duke-fpv-sim.exe with $cc"
    $exe = Join-Path $BuildDir 'duke-fpv-sim.exe'
    Invoke-Compile -Compiler $cc -Sources ($CoreSources + @('sim\win32_sim.c')) -OutExe $exe -IsGui $true
    Write-Host "==> [sim] Built $exe"
}

switch ($Target) {
    'gen'  { Invoke-Gen }
    'test' { Invoke-Test }
    'sim'  { Invoke-Sim }
    'all'  { Invoke-Gen; Invoke-Test; Invoke-Sim }
}
