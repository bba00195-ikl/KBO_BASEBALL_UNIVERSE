# 잠실야구장 모형을 다시 만들어 언리얼로 가져온다 (docs/21). 예: .\tools\stadium\build.ps1    .\tools\stadium\build.ps1 -Materials ground
# 끝나면 unreal\build.ps1 로 게임을 다시 빌드한다 (의자 자리 KbuJamsilSeats.inl 이 바뀐다)
param([ValidateSet('keep', 'ground', 'all')][string]$Materials = 'keep', # 바탕 재질: 그대로 / 바탕 재질만 새로 / 에셋 전부 새로
      [string]$Blender = 'C:\Program Files\Blender Foundation\Blender 5.3\blender.exe',
      [string]$Engine = $env:KBU_UE_ROOT,
      [string]$Work = (Join-Path $env:TEMP 'kbu_stadium'))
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
if (-not (Test-Path "$Work\T_Macro_D.png")) { Invoke-Tool $Blender "$head `"$PSScriptRoot\textures.py`" -- `"$Work`"" '표면 무늬' }
Invoke-Tool $Blender "$head `"$PSScriptRoot\jamsil.py`" -- `"$repo`" `"$Work`"" '모형'

$env:KBU_STADIUM_SRC = $Work
$common = "`"$proj`" -EnablePlugins=PythonScriptPlugin,EditorScriptingUtilities -unattended -nosplash"
$script = "$PSScriptRoot\import_ue.py".Replace('\', '/')
try {
    if ($Materials -ne 'keep' -or -not (Test-Path "$repo\unreal\KBOBaseballUniverse\Content\Stadiums\Materials\M_KbuSurface.uasset")) {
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
    $env:KBU_STADIUM_SRC = $env:KBU_STADIUM_ALL = $env:KBU_STADIUM_STEP = $null
}
