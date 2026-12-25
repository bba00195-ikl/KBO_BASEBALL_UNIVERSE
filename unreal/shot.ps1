# GPU 없이 화면 확인: 소프트웨어 렌더러(WARP)로 그려 캡처한다. 예: .\unreal\shot.ps1 -Shots 5,12 -Extra '-KbuSeed=42'
param([string]$Shots = '5', [string]$Extra = '', [string]$Out = (Join-Path $PSScriptRoot 'KBOBaseballUniverse\Saved\Shots'),
      [int]$Width = 1280, [int]$Height = 720, [int]$Fps = 20, [int]$Percent = 100, [int]$TimeoutSec = 560, [string]$Exe = '', [switch]$Lumen, [string]$Engine = $env:KBU_UE_ROOT, [string]$Log = '')
$ErrorActionPreference = 'Stop'
if (-not $Engine) { $Engine = "$env:USERPROFILE\Epic Games\UE_5.9" }
$proj = Join-Path $PSScriptRoot 'KBOBaseballUniverse\KBOBaseballUniverse.uproject'
$log = if ($Log) { $Log } else { Join-Path $PSScriptRoot 'KBOBaseballUniverse\Saved\Logs\KbuShot.log' } # 여러 개를 함께 돌릴 때는 -Log 로 기록 파일을 나눈다
New-Item -ItemType Directory -Force $Out | Out-Null
Remove-Item "$Out\shot_*.png" -ErrorAction SilentlyContinue
# TSR·가상 그림자는 WARP 에서 셰이더 오류로 멈추고, Lumen 은 느려서 끈다. 간접광까지 볼 때는 -Lumen
$cvars = 'r.AntiAliasingMethod=1,r.DynamicGlobalIlluminationMethod=0,r.ReflectionMethod=0,r.Shadow.Virtual.Enable=0,r.Nanite=0,r.PSOPrecaching=0' + $(if ($Percent -ne 100) { ",r.ScreenPercentage=$Percent" })
if ($Lumen) { $cvars = $cvars.Replace('AntiAliasingMethod=1', 'AntiAliasingMethod=2').Replace('IlluminationMethod=0', 'IlluminationMethod=1').Replace('ReflectionMethod=0', 'ReflectionMethod=1') } # 게임과 같은 간접광·반사
$arg = "-game -warp -RenderOffscreen -windowed -ResX=$Width -ResY=$Height -ForceRes -nosound -unattended -nosplash -benchmark -fps=$Fps " +
    "-dpcvars=`"$cvars`" -abslog=`"$log`" -KbuShots=$Shots -KbuShotDir=`"$Out`" $Extra"
if (-not $Exe) { $Exe = "$Engine\Engine\Binaries\Win64\UnrealEditor-Cmd.exe"; $arg = "`"$proj`" $arg" }
$p = Start-Process $Exe -ArgumentList $arg -PassThru -WindowStyle Hidden
$null = $p.Handle
if (-not $p.WaitForExit($TimeoutSec * 1000)) { $p.Kill(); Write-Warning '시간 초과' }
"종료 코드 $($p.ExitCode)"
Get-Content $log -Encoding UTF8 | Select-String 'LogKbu|Fatal error|Shader compil|Assertion|Ensure condition' | Select-Object -First 12 | ForEach-Object { $_.Line }
Get-ChildItem "$Out\shot_*.png" | ForEach-Object { $_.FullName }