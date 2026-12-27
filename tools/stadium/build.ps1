# 잠실야구장 모형을 다시 만들어 언리얼로 가져온다 (docs/21). 예: .\tools\stadium\build.ps1    .\tools\stadium\build.ps1 -Materials ground
# New잠실: 잠실 임시 야구장(올림픽주경기장, docs/22): .\tools\stadium\build.ps1 -Park NewJamsil   (잠실야구장 에셋이 먼저 있어야 한다: 의자와 재질을 함께 쓴다)
# SSG랜더스필드(docs/24): .\tools\stadium\build.ps1 -Park Landers   (역시 잠실야구장 에셋이 먼저)
# 대구삼성라이온즈파크(docs/25): .\tools\stadium\build.ps1 -Park Daegu   (이것도 잠실야구장 에셋이 먼저 있어야 한다)
# 사직야구장(docs/23): .\tools\stadium\build.ps1 -Park Sajik   (역시 잠실야구장 에셋이 먼저)
# 고척스카이돔(docs/26): .\tools\stadium\build.ps1 -Park Gocheok   (역시 잠실야구장 에셋이 먼저)
# 창원NC파크(docs/27): .\tools\stadium\build.ps1 -Park Changwon   (잠실야구장과 사직야구장 에셋이 먼저: 나무와 차를 사직과 함께 쓴다)
# 수원KT위즈파크(docs/28): .\tools\stadium\build.ps1 -Park Suwon   (잠실야구장과 랜더스필드 에셋이 먼저: 나무를 함께 쓴다)
# 대전한화생명볼파크(docs/29): .\tools\stadium\build.ps1 -Park Daejeon   (수원과 같이 잠실야구장·랜더스필드 에셋이 먼저)
# 광주-기아 챔피언스필드(docs/31): .\tools\stadium\build.ps1 -Park Gwangju   (대전과 같음)
# 끝나면 unreal\build.ps1 로 게임을 다시 빌드한다 (의자 자리 KbuJamsilSeats.inl 이 바뀐다)
param([ValidateSet('Jamsil', 'NewJamsil', 'Daegu', 'Landers', 'Sajik', 'Gocheok', 'Changwon', 'Suwon', 'Daejeon', 'Gwangju')][string]$Park = 'Jamsil',
      [ValidateSet('keep', 'ground', 'all')][string]$Materials = 'keep', # 바탕 재질: 그대로 / 바탕 재질만 새로 / 에셋 전부 새로
      [string]$Blender = 'C:\Program Files\Blender Foundation\Blender 5.3\blender.exe',
      [string]$Engine = $env:KBU_UE_ROOT,
      [string]$Work = (Join-Path $env:TEMP $(if ($Park -eq 'Jamsil') { 'kbu_stadium' } else { "kbu_stadium_$($Park.ToLower())" })))
$ErrorActionPreference = 'Stop'
$repo = Split-Path (Split-Path $PSScriptRoot)
if (-not $Engine) { $Engine = "$env:USERPROFILE\Epic Games\UE_5.9" }
$ue = "$Engine\Engine\Binaries\Win64\UnrealEditor-Cmd.exe"
$proj = "$repo\unreal\KBOBaseballUniverse\KBOBaseballUniverse.uproject"
foreach ($f in $Blender, $ue) { if (-not (Test-Path $f)) { throw "찾을 수 없습니다: $f" } }
New-Item -ItemType Directory -Force $Work | Out-Null

function Invoke-Tool([string]$Exe, [string]$Arguments, [string]$What) {
    $p = Start-Process $Exe -ArgumentList $Arguments -PassThru -WindowStyle Hidden
    $null = $p.Handle
    $p.WaitForExit()
    if ($p.ExitCode -ne 0) { throw "$What 실패 (종료 코드 $($p.ExitCode))" }
    $What
}

$head = '-b --factory-startup --python-exit-code 1 --python'
if ($Park -ne 'Jamsil' -and -not (Test-Path "$repo\unreal\KBOBaseballUniverse\Content\Stadiums\Jamsil\SM_ChairUp.uasset")) { throw '잠실야구장 에셋이 없습니다. -Park Jamsil 을 먼저 실행하세요' }
if ($Park -eq 'Jamsil' -and -not (Test-Path "$Work\T_Macro_D.png")) { Invoke-Tool $Blender "$head `"$PSScriptRoot\textures.py`" -- `"$Work`"" '표면 무늬' }
Invoke-Tool $Blender "$head `"$PSScriptRoot\$($Park.ToLower()).py`" -- `"$repo`" `"$Work`"" '모형'

$env:KBU_STADIUM_SRC = $Work
$env:KBU_STADIUM_PARK = $Park
$common = "`"$proj`" -EnablePlugins=PythonScriptPlugin,EditorScriptingUtilities -unattended -nosplash"
$script = "$PSScriptRoot\import_ue.py".Replace('\', '/')
try {
    $need = if ($Park -eq 'Daegu') { 'M_DaeguLeaf' } elseif ($Park -eq 'Landers') { 'M_KbuLeaf' } elseif ($Park -eq 'Sajik' -and (Test-Path "$PSScriptRoot\sajik_ads.png")) { 'M_SajAds' } elseif ($Park -eq 'Sajik') { 'M_SajLeaf' } elseif ($Park -eq 'Changwon') { 'M_KbuNet' } elseif ($Park -eq 'Daejeon' -or $Park -eq 'Gwangju') { 'M_KbuWater' } else { 'M_KbuSurface' }   # 대구는 벽화와 잎 재질까지, 랜더스필드와 사직은 잎 재질까지, 창원은 보호망, 대전은 물 재질까지
    if ($Park -eq 'Jamsil' -and (Test-Path "$PSScriptRoot\jamsil_ads.json") -and (Test-Path "$PSScriptRoot\jamsil_ads.png")) { $need = 'M_JamsilBoxDoosan' }   # 이 컴퓨터에만 있는 광고 그림의 재질
    if ($Park -eq 'Jamsil' -and -not (Test-Path "$repo\unreal\KBOBaseballUniverse\Content\Stadiums\Materials\M_JamsilSky.uasset")) { $need = 'M_JamsilSky' }   # 깃발과 밤하늘 재질
    if ($Park -notin 'Jamsil', 'Sajik') {
        $base = "$PSScriptRoot\$($Park.ToLower())_ads"
        $extra = @()
        if ((Test-Path "$base.json") -and (Test-Path "$base.png")) {
            $extra += "M_ParkAds_$Park"
            if ($Park -eq 'NewJamsil' -and (Test-Path "${base}_doosan.png")) { $extra += 'M_ParkAds_NewJamsil_Doosan' }
        }
        if (Test-Path "$Work\ParkFlags_$Park.png") { $extra += "M_ParkFlags_$Park" }
        foreach ($name in $extra) {
            if (-not (Test-Path "$repo\unreal\KBOBaseballUniverse\Content\Stadiums\Materials\$name.uasset")) { $need = $name }
        }
    }
    if ($Materials -ne 'keep' -or -not (Test-Path "$repo\unreal\KBOBaseballUniverse\Content\Stadiums\Materials\$need.uasset")) {
        # 바탕 재질은 화면 장치가 있어야 만들 수 있다. GPU 가 없어도 되게 소프트웨어 렌더러로 한다
        $env:KBU_STADIUM_ALL = if ($Materials -eq 'all') { '1' } elseif ($Materials -eq 'ground') { 'ground' } else { '' }
        $env:KBU_STADIUM_STEP = 'materials'
        Invoke-Tool $ue "$common -run=pythonscript -script=`"$script`" -AllowCommandletRendering -warp -abslog=`"$Work\materials.log`"" '바탕 재질'
    }
    $env:KBU_STADIUM_ALL = ''
    $env:KBU_STADIUM_STEP = ''
    Invoke-Tool $ue "$common -ExecutePythonScript=`"$script`" -nullrhi -abslog=`"$Work\import.log`"" '가져오기'
    if (-not (Select-String -Path "$Work\import.log" -Pattern 'KBU import done' -Quiet)) { throw "가져오기가 끝까지 가지 못했습니다: $Work\import.log" }
} finally {
    $env:KBU_STADIUM_SRC = $env:KBU_STADIUM_PARK = $env:KBU_STADIUM_ALL = $env:KBU_STADIUM_STEP = $null
}
