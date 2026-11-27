# Deep Zoom - packs the Windows download: DeepZoom-windows.zip with a DeepZoom
# folder holding deepzoom.exe, the example paths and the README.
# Copyright (c) 2026 Tiny Moosh Games Inc. All rights reserved.
#
#   pwsh tools/package.ps1 [-BuildDir build] [-Config Release] [-OutDir dist]

param(
    [string]$BuildDir = "build",
    [string]$Config = "Release",
    [string]$OutDir = "dist"
)

$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent $PSScriptRoot
Set-Location $root

$exe = Join-Path $BuildDir "bin/$Config/deepzoom.exe"
if (-not (Test-Path $exe)) { throw "Not built yet: $exe is missing. Build with: cmake --build $BuildDir --config $Config" }

$stage = Join-Path $OutDir 'DeepZoom'
$zip = Join-Path $OutDir 'DeepZoom-windows.zip'
if (Test-Path $stage) { Remove-Item -Recurse -Force $stage }
if (Test-Path $zip) { Remove-Item -Force $zip }
New-Item -ItemType Directory -Force (Join-Path $stage 'paths') | Out-Null

Copy-Item $exe $stage
Copy-Item README.md $stage
Copy-Item paths/*.dzpath (Join-Path $stage 'paths')

Compress-Archive -Path $stage -DestinationPath $zip -CompressionLevel Optimal

Write-Host "Packed $zip ($([math]::Round((Get-Item $zip).Length / 1MB, 2)) MB):"
Get-ChildItem -Recurse $stage -File | ForEach-Object {
    Write-Host ("  {0,-40} {1,10:N0} bytes" -f $_.FullName.Substring((Resolve-Path $OutDir).Path.Length + 1), $_.Length)
}
