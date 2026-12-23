# KBO Prime 빌드·테스트 스크립트
# 사용법: .\build.ps1 [-Preset debug|release|relwithdebinfo] [-NoTest]
param(
    [ValidateSet('debug', 'release', 'relwithdebinfo')]
    [string]$Preset = 'debug',
    [switch]$NoTest
)
$ErrorActionPreference = 'Stop'

# MSVC 개발 환경(cl, link)을 현재 PowerShell에 불러온다.
if (-not (Get-Command cl -ErrorAction SilentlyContinue)) {
    $vswhere = "${env:ProgramFiles(x86)}\Microsoft Visual Studio\Installer\vswhere.exe"
    if (-not (Test-Path $vswhere)) { throw 'Visual Studio Build Tools가 설치되어 있지 않습니다.' }
    $env:Path = (Split-Path $vswhere) + ';' + $env:Path
    $vsPath = & $vswhere -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
    if (-not $vsPath) { throw 'C++ 빌드 도구(VC Tools)를 찾을 수 없습니다.' }
    Import-Module (Join-Path $vsPath 'Common7\Tools\Microsoft.VisualStudio.DevShell.dll')
    Enter-VsDevShell -VsInstallPath $vsPath -SkipAutomaticLocation -DevCmdArguments '-arch=x64 -host_arch=x64' | Out-Null
}

# cl 이 한국어로 "참고: 포함 파일:" 을 찍으면 ninja 가 헤더 의존성을 못 읽어 헤더를 바꿔도 다시 컴파일하지 않는다. 영어로 찍게 한다
$env:VSLANG = '1033'

Push-Location $PSScriptRoot
try {
    cmake --preset $Preset
    if ($LASTEXITCODE -ne 0) { throw "cmake configure 실패 ($LASTEXITCODE)" }
    cmake --build --preset $Preset
    if ($LASTEXITCODE -ne 0) { throw "빌드 실패 ($LASTEXITCODE)" }
    if (-not $NoTest -and $Preset -ne 'relwithdebinfo') {
        ctest --preset $Preset
        if ($LASTEXITCODE -ne 0) { throw "테스트 실패 ($LASTEXITCODE)" }
    }
}
finally {
    Pop-Location
}
