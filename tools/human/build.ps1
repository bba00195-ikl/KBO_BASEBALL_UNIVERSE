# 사람 선수 모형을 만든다: 마네킹 내보내기 → 블렌더(human.py) → 언리얼 가져오기(import_ue.py)
# 사람 몸은 Blender Studio 'Human Base Meshes' v1.4.1 (CC0, download.blender.org/demo/asset-bundles/human-base-meshes/)
# 예: .\tools\human\build.ps1 -Bundle C:\work\human_base_meshes_bundle.blend
param([Parameter(Mandatory)][string]$Bundle, [string]$Work = (Join-Path $env:TEMP 'kbu_human'),
      [string]$Blender = 'C:\Program Files\Blender Foundation\Blender 5.3\blender.exe', [string]$Engine = $env:KBU_UE_ROOT)
$ErrorActionPreference = 'Stop'
if (-not $Engine) { $Engine = "$env:USERPROFILE\Epic Games\UE_5.9" }
$repo = (Resolve-Path "$PSScriptRoot\..\..").Path
$proj = "$repo\unreal\KBOBaseballUniverse\KBOBaseballUniverse.uproject"
$ue = "$Engine\Engine\Binaries\Win64\UnrealEditor-Cmd.exe"
New-Item -ItemType Directory -Force $Work | Out-Null
$common = "`"$proj`" -EnablePlugins=PythonScriptPlugin,EditorScriptingUtilities -unattended -nosplash"

function Invoke-Tool([string]$Exe, [string]$ArgLine, [string]$What) {
    $p = Start-Process $Exe -ArgumentList $ArgLine -PassThru -Wait -WindowStyle Hidden
    if ($p.ExitCode -ne 0) { throw "$What 실패 (종료 코드 $($p.ExitCode))" }
    $What
}

# 1. 마네킹(엔진 템플릿, unreal/build.ps1 이 복사해 둔 것)을 fbx 로
$fbx = "$Work\manny.fbx".Replace('\', '/')
$exp = "$Work\export_manny.py"
@"
import unreal
t = unreal.AssetExportTask()
t.object = unreal.load_asset('/Game/Characters/Mannequins/Meshes/SKM_Manny_Simple')
t.filename, t.automated, t.replace_identical, t.prompt = '$fbx', True, True, False
o = unreal.FbxExportOption(); o.export_morph_targets = False; o.level_of_detail = False; o.collision = False
t.options = o
if not unreal.Exporter.run_asset_export_task(t): raise RuntimeError('마네킹 내보내기 실패')
"@ | Set-Content -Encoding utf8 $exp
Invoke-Tool $ue "$common -nullrhi -run=pythonscript -script=`"$exp`" -abslog=`"$Work\export.log`"" '마네킹 내보내기'

# 2. 블렌더: 사람 몸을 마네킹 뼈대에 맞춘다
Invoke-Tool $Blender "-b --factory-startup --python-exit-code 1 --python `"$PSScriptRoot\human.py`" -- `"$fbx`" `"$Bundle`" `"$Work`"" '사람 몸 맞추기'

# 3. 언리얼로 가져오기 (재질을 만들어야 해서 소프트웨어 렌더러로)
$env:KBU_HUMAN_FBX = "$Work\SKM_KbuHuman.fbx"
try {
    Invoke-Tool $ue "$common -run=pythonscript -script=`"$($PSScriptRoot.Replace('\', '/'))/import_ue.py`" -AllowCommandletRendering -warp -abslog=`"$Work\import.log`"" '가져오기'
    if (-not (Select-String -Path "$Work\import.log" -Pattern 'KBU import done' -Quiet)) { throw "가져오기가 끝까지 가지 못했습니다: $Work\import.log" }
} finally { $env:KBU_HUMAN_FBX = $null }
