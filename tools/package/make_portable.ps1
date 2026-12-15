# 휴대용 패키지 만들기 (6단계 M4)
# 릴리스 빌드 결과와 KBO 데이터 팩, VC++ 런타임 DLL 을 한 폴더에 모으고 zip 으로 묶는다.
# 받는 PC 에는 설치할 것이 없다 (Windows 10/11 64비트, DirectX 11, 맑은 고딕 기본 글꼴).
param(
    [string]$Out = "",
    [string]$BuildDir = ""
)
$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent (Split-Path -Parent $PSScriptRoot)
if ($BuildDir -eq "") { $BuildDir = Join-Path $root 'out\build\release' }
if ($Out -eq "") { $Out = Join-Path $root 'out\package' }

$name = 'KBO_BASEBALL_UNIVERSE'
$stage = Join-Path $Out $name
if (Test-Path $stage) { Remove-Item $stage -Recurse -Force }
New-Item -ItemType Directory -Force $stage | Out-Null

foreach ($exe in 'kbu_play.exe', 'kbu.exe') {
    $src = Join-Path $BuildDir $exe
    if (-not (Test-Path $src)) { throw "빌드 결과가 없습니다: $src (릴리스 빌드를 먼저 하세요)" }
    Copy-Item $src $stage
}

# VC++ 런타임 (앱 폴더 배포: 받는 PC 에 재배포 패키지를 설치하지 않아도 된다)
$redist = Get-ChildItem 'C:\Program Files (x86)\Microsoft Visual Studio\2022\*\VC\Redist\MSVC\*\x64\Microsoft.VC143.CRT' -Directory -ErrorAction SilentlyContinue |
    Sort-Object FullName -Descending | Select-Object -First 1
if ($null -eq $redist) { throw 'VC++ 재배포 DLL 폴더(Microsoft.VC143.CRT)를 찾을 수 없습니다' }
foreach ($dll in 'msvcp140.dll', 'vcruntime140.dll', 'vcruntime140_1.dll') {
    Copy-Item (Join-Path $redist.FullName $dll) $stage
}

# 데이터 팩 (실제 KBO) — 프로그램은 실행 폴더의 data/packs/kbo_2026 을 먼저 찾는다
$packDst = Join-Path $stage 'data\packs'
New-Item -ItemType Directory -Force $packDst | Out-Null
Copy-Item (Join-Path $root 'data\packs\kbo_2026') $packDst -Recurse
New-Item -ItemType Directory -Force (Join-Path $stage 'saves') | Out-Null

Copy-Item (Join-Path $PSScriptRoot 'README_PORTABLE.txt') (Join-Path $stage '읽어보기.txt')

$zip = Join-Path $Out "$name.zip"
if (Test-Path $zip) { Remove-Item $zip -Force }
Compress-Archive -Path $stage -DestinationPath $zip
$size = (Get-Item $zip).Length / 1MB
"패키지: $zip ($([math]::Round($size, 1)) MB)"
