# Deep Zoom - proves the download works on its own: unzips it into an empty
# folder and runs the packed exe from a second, empty working folder.
# Needs no GPU (CI runners have none), so the GPU part of --check is skipped.
# Copyright (c) 2026 Tiny Moosh Games Inc. All rights reserved.
#
#   pwsh tools/verify_package.ps1 -Zip dist/DeepZoom-windows.zip

param([Parameter(Mandatory)][string]$Zip)

$ErrorActionPreference = 'Stop'
$PSNativeCommandUseErrorActionPreference = $false  # we check exit codes ourselves

$Zip = (Resolve-Path $Zip).Path
$tempBase = if ($env:RUNNER_TEMP) { $env:RUNNER_TEMP } else { [IO.Path]::GetTempPath() }
$root = Join-Path $tempBase ("deepzoom-verify-" + [guid]::NewGuid().ToString('N').Substring(0, 8))
$unzipped = Join-Path $root 'unzipped'
$work = Join-Path $root 'empty-working-folder'
New-Item -ItemType Directory -Force $unzipped, $work | Out-Null

$failures = 0
function Report([bool]$ok, [string]$what) {
    if ($ok) { Write-Host "  [ ok ] $what" } else { Write-Host "  [FAIL] $what"; $script:failures++ }
}
function Run([string[]]$arguments) {
    $out = & $script:exe @arguments 2>&1 | Out-String
    return [pscustomobject]@{ Code = $LASTEXITCODE; Out = $out }
}

try {
    Write-Host "Unzipping $Zip into $unzipped"
    Expand-Archive -Path $Zip -DestinationPath $unzipped
    $exe = Join-Path $unzipped 'DeepZoom/deepzoom.exe'
    foreach ($f in 'DeepZoom/deepzoom.exe', 'DeepZoom/README.md', 'DeepZoom/paths/seahorse_40s.dzpath',
                   'DeepZoom/paths/julia_spiral_20s.dzpath', 'DeepZoom/paths/minibrot_1e32_36s.dzpath') {
        Report (Test-Path (Join-Path $unzipped $f)) "zip contains $f"
    }

    # Run from an unrelated, empty folder: nothing may depend on the working directory.
    Push-Location $work
    try {
        $r = Run @('--version')
        Write-Host $r.Out.TrimEnd()
        Report ($r.Code -eq 0 -and $r.Out -match 'Tiny Moosh Games Inc\.') '--version runs and shows the copyright'

        $r = Run @('--help')
        Report ($r.Code -eq 0 -and $r.Out -match '--video' -and $r.Out -match '--render') '--help lists --render and --video'

        $r = Run @('--check', '--no-gpu')
        Write-Host $r.Out.TrimEnd()
        Report ($r.Code -eq 0 -and $r.Out -match 'CHECK PASSED') '--check --no-gpu passes'
        $packed = @(Get-ChildItem (Join-Path $unzipped 'DeepZoom/paths') -Filter *.dzpath).Count
        Report ($packed -gt 0 -and $r.Out -match "example zoom paths load: $packed ok") "the $packed packed example paths are found next to the exe and load"

        # --video with ffmpeg missing must stop with a clear message (no GPU needed).
        $savedPath = $env:PATH
        try {
            $env:PATH = ''
            $r = Run @('--render', (Join-Path $unzipped 'DeepZoom/paths/julia_spiral_20s.dzpath'), '--video', 'x.mp4')
        } finally {
            $env:PATH = $savedPath
        }
        Report ($r.Code -ne 0 -and $r.Out -match 'ffmpeg was not found on PATH') '--video without ffmpeg gives a clear error'

        $left = @(Get-ChildItem -Force $work)
        Report ($left.Count -eq 0) 'nothing was written to the working folder'
    } finally {
        Pop-Location
    }

    # The exe must not need the VC++ Redistributable (static runtime).
    $vswhere = Join-Path ${env:ProgramFiles(x86)} 'Microsoft Visual Studio/Installer/vswhere.exe'
    $dumpbin = if (Test-Path $vswhere) {
        & $vswhere -latest -products * -find 'VC/Tools/MSVC/**/bin/Hostx64/x64/dumpbin.exe' | Select-Object -First 1
    }
    if ($dumpbin) {
        $deps = (& $dumpbin /nologo /dependents $exe | Out-String)
        $dlls = [regex]::Matches($deps, '(?im)^\s+(\S+\.dll)\s*$') | ForEach-Object { $_.Groups[1].Value }
        Write-Host "  DLLs imported: $($dlls -join ', ')"
        $runtime = $dlls | Where-Object { $_ -match '^(msvcp|vcruntime|api-ms-win-crt|ucrtbase)' }
        Report ($dlls.Count -gt 0 -and -not $runtime) 'no Visual C++ runtime DLLs needed'
    } elseif ($env:GITHUB_ACTIONS) {
        Report $false 'dumpbin not found, cannot check DLL imports'
    } else {
        Write-Host '  (dumpbin not found: DLL import check skipped)'
    }
} finally {
    Remove-Item -Recurse -Force $root -ErrorAction SilentlyContinue
}

if ($failures -gt 0) { throw "Package check failed: $failures problem(s)." }
Write-Host 'Package check passed.'
