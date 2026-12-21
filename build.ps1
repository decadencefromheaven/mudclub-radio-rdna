$ErrorActionPreference = 'Stop'
$root = $PSScriptRoot
$vswhere = Join-Path ${env:ProgramFiles(x86)} 'Microsoft Visual Studio\Installer\vswhere.exe'
$install = & $vswhere -latest -products '*' -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
if (!$install) { throw 'MSVC x64 build tools were not found.' }
$vcvars = Join-Path $install 'VC\Auxiliary\Build\vcvars64.bat'
$commands = @(
    'cl /nologo /std:c++17 /O2 /MT /W4 /EHsc /LD mudclub.cpp /link /OUT:mudclub-rdna.dll',
    'cl /nologo /std:c++17 /O2 /MT /W4 /EHsc check_station.cpp /link /OUT:check_station.exe',
    'cl /nologo /std:c++17 /O2 /MT /W4 /EHsc check_mapping.cpp /link /OUT:check_mapping.exe'
)
Push-Location $root
try {
    & $env:ComSpec /d /c ('call "' + $vcvars + '" && ' + ($commands -join ' && '))
    if ($LASTEXITCODE -ne 0) { throw "Build failed with exit code $LASTEXITCODE" }
    & "$root\check_station.exe"
    if ($LASTEXITCODE -ne 0) { throw "Station test failed with exit code $LASTEXITCODE" }
} finally {
    Pop-Location
}
