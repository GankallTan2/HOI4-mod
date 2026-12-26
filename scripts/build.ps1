#requires -Version 5.1
# Builds dist\version.dll and build\hoi4_mt_tests.exe, then runs unit tests.
# Works without CMake/reg.exe: directly invokes cl.exe/link.exe from the MSVC toolchain.

$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent $PSScriptRoot

$vswhere = Join-Path ${env:ProgramFiles(x86)} 'Microsoft Visual Studio\Installer\vswhere.exe'
$vs = $null
if (Test-Path $vswhere) {
  $vs = & $vswhere -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath 2>$null
}
if (-not $vs) {
  $candidates = @(
    'C:\Program Files\Microsoft Visual Studio\18\Community',
    'C:\Program Files\Microsoft Visual Studio\2022\Community',
    'C:\Program Files\Microsoft Visual Studio\2022\Professional',
    'C:\Program Files\Microsoft Visual Studio\2022\Enterprise'
  ) | Where-Object { Test-Path (Join-Path $_ 'VC\Tools\MSVC') }
  $vs = $candidates | Select-Object -First 1
}
if (-not $vs) { throw 'Visual Studio with MSVC x64 toolchain not found.' }

$msvc = Get-ChildItem (Join-Path $vs 'VC\Tools\MSVC') -Directory |
  Sort-Object Name -Descending | Select-Object -First 1
$sdk = 'C:\Program Files (x86)\Windows Kits\10'
$sdkVer = Get-ChildItem (Join-Path $sdk 'Include') -Directory |
  Sort-Object Name -Descending | Select-Object -First 1

$env:INCLUDE = "$($msvc.FullName)\include;$sdk\Include\$($sdkVer.Name)\ucrt;$sdk\Include\$($sdkVer.Name)\um;$sdk\Include\$($sdkVer.Name)\shared"
$env:LIB = "$($msvc.FullName)\lib\x64;$sdk\Lib\$($sdkVer.Name)\ucrt\x64;$sdk\Lib\$($sdkVer.Name)\um\x64"
$env:PATH = "$($msvc.FullName)\bin\Hostx64\x64;$sdk\bin\$($sdkVer.Name)\x64;$env:PATH"

$work = Join-Path $env:TEMP 'hoi4-mt-buildsrc'
if (Test-Path $work) { Remove-Item -Recurse -Force $work }
New-Item -ItemType Directory -Force $work | Out-Null
Copy-Item -Recurse (Join-Path $root 'src'), (Join-Path $root 'tests'), (Join-Path $root 'config') $work
New-Item -ItemType Directory -Force (Join-Path $work 'out\dll'), (Join-Path $work 'out\test') | Out-Null
Push-Location $work
try {
  $flags = @('/nologo', '/std:c++20', '/O2', '/W4', '/permissive-', '/utf-8', '/EHsc',
             '/DUNICODE', '/D_UNICODE', '/DNOMINMAX', '/DWIN32_LEAN_AND_MEAN', '/Isrc')

  Write-Host '[1/3] building dist\version.dll ...'
  & cl @flags /LD '/Fo:out\dll\' '/Fe:out\dll\version.dll' `
    src\dllmain.cpp src\proxy.cpp src\telemetry.cpp src\sampler.cpp src\log.cpp src\config.cpp `
    src\fingerprint.cpp src\thread_pool.cpp src\detour.cpp `
    /link psapi.lib '/OUT:out\dll\version.dll' '/IMPLIB:out\dll\version.lib' | Out-Null
  if ($LASTEXITCODE -ne 0) { throw 'DLL build failed' }

  Write-Host '[2/3] building tests ...'
  & cl @flags /Od /MT '/Fo:out\test\' '/Fe:out\test\hoi4_mt_tests.exe' `
    tests\test_main.cpp src\config.cpp src\fingerprint.cpp src\log.cpp `
    src\thread_pool.cpp src\detour.cpp src\sampler.cpp /link psapi.lib | Out-Null
  if ($LASTEXITCODE -ne 0) { throw 'test build failed' }

  New-Item -ItemType Directory -Force (Join-Path $root 'dist'), (Join-Path $root 'build') | Out-Null
  Copy-Item (Join-Path $work 'out\dll\version.dll') (Join-Path $root 'dist\version.dll') -Force
  Copy-Item (Join-Path $root 'config\hoi4_mt.ini') (Join-Path $root 'dist\hoi4_mt.ini') -Force
  Copy-Item (Join-Path $work 'out\test\hoi4_mt_tests.exe') (Join-Path $root 'build\hoi4_mt_tests.exe') -Force

  Write-Host '[3/3] running unit tests ...'
  & (Join-Path $root 'build\hoi4_mt_tests.exe')
  if ($LASTEXITCODE -ne 0) { throw 'unit tests failed' }
  Write-Host 'BUILD OK'
} finally {
  Pop-Location
}
