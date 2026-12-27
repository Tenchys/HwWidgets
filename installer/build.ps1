[CmdletBinding()]
param([switch]$PortableOnly)

$ErrorActionPreference = 'Stop'
$root = Split-Path $PSScriptRoot
$vswhere = Join-Path ${env:ProgramFiles(x86)} 'Microsoft Visual Studio\Installer\vswhere.exe'
if (-not (Test-Path -LiteralPath $vswhere)) { throw 'Visual Studio Build Tools is required.' }
$vs = & $vswhere -latest -products '*' -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
if (-not $vs) { throw 'MSVC x64 Build Tools are required.' }
$vcvars = Join-Path $vs 'VC\Auxiliary\Build\vcvars64.bat'
$cmake = Join-Path $vs 'Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin\cmake.exe'
$ctest = Join-Path (Split-Path $cmake) 'ctest.exe'
$ninja = Join-Path $vs 'Common7\IDE\CommonExtensions\Microsoft\CMake\Ninja\ninja.exe'
foreach ($tool in $vcvars, $cmake, $ctest, $ninja) {
    if (-not (Test-Path -LiteralPath $tool)) { throw "Tool not found: $tool" }
}

$build = Join-Path $root 'build\native-release'
$output = Join-Path $root 'artifacts'
$version = '2.0.2'
$files = Join-Path $output "portable-$version"
$licenses = Join-Path $files 'licenses'
$installerOutput = Join-Path $output 'installer'

Push-Location $root
try {
    $command = 'call "{0}" && "{1}" -S . -B build/native-release -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_TRY_COMPILE_CONFIGURATION=Release -DCMAKE_MAKE_PROGRAM="{2}" && "{1}" --build build/native-release --parallel 4' -f $vcvars, $cmake, $ninja
    & cmd.exe /d /s /c $command
    if ($LASTEXITCODE -ne 0) { throw 'C++ build failed.' }
    & $ctest --test-dir $build --output-on-failure
    if ($LASTEXITCODE -ne 0) { throw 'Tests failed.' }
} finally { Pop-Location }

New-Item -ItemType Directory -Path $files, $licenses, (Join-Path $files 'modules'), $installerOutput -Force | Out-Null
Copy-Item -LiteralPath (Join-Path $build 'HwWidgets.exe'), (Join-Path $build 'HwWidgetsProbe.exe'), (Join-Path $build 'install-pawnio.ps1') -Destination $files -Force
foreach ($name in 'AMDFamily17.bin', 'IntelMSR.bin', 'COPYING') {
    Copy-Item -LiteralPath (Join-Path $build "modules\$name") -Destination (Join-Path $files 'modules') -Force
}
$pawnioSource = Join-Path $files 'modules\PawnIO-Modules-source'
New-Item -ItemType Directory -Path $pawnioSource -Force | Out-Null
Copy-Item -Path (Join-Path $root 'third_party\pawnio-modules\source\*') -Destination $pawnioSource -Recurse -Force
Copy-Item -LiteralPath (Join-Path $root 'third_party\nlohmann\LICENSE.MIT') -Destination (Join-Path $licenses 'nlohmann-LICENSE.txt') -Force
Copy-Item -LiteralPath (Join-Path $root 'third_party\igcl\LICENSE') -Destination (Join-Path $licenses 'intel-IGCL-LICENSE.txt') -Force
Copy-Item -LiteralPath (Join-Path $root 'third_party\pawnio-modules\COPYING') -Destination (Join-Path $licenses 'PawnIO-Modules-COPYING.txt') -Force
Copy-Item -LiteralPath (Join-Path $root 'third_party\NOTICES.txt') -Destination (Join-Path $licenses 'NOTICES.txt') -Force
$adlxLicense = Join-Path $root 'dependencies\adlx\ADLX SDK License Agreement.pdf'
if (Test-Path -LiteralPath $adlxLicense) { Copy-Item -LiteralPath $adlxLicense -Destination $licenses -Force }

$zip = Join-Path $output "HwWidgets-Cplus-$version-portable.zip"
Compress-Archive -Path (Join-Path $files '*') -DestinationPath $zip -Force

if (-not $PortableOnly) {
    $compiler = @(
        "$env:LOCALAPPDATA\Programs\Inno Setup 6\ISCC.exe"
        (Join-Path $env:USERPROFILE 'AppData\Local\Programs\Inno Setup 6\ISCC.exe')
        "${env:ProgramFiles(x86)}\Inno Setup 6\ISCC.exe"
        "$env:ProgramFiles\Inno Setup 6\ISCC.exe"
    ) | Where-Object { Test-Path -LiteralPath $_ } | Select-Object -First 1
    if (-not $compiler) { throw 'Inno Setup 6 not found.' }
    & $compiler /Qp "/DAppFiles=$files" "/DOutputFolder=$installerOutput" (Join-Path $PSScriptRoot 'HwWidgets.iss')
    if ($LASTEXITCODE -ne 0) { throw 'Installer compilation failed.' }
}

Get-Item -LiteralPath $zip | Select-Object Name, Length
Get-ChildItem -LiteralPath $installerOutput -Filter '*.exe' | Select-Object Name, Length
