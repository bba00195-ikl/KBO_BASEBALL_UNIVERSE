# UE 빌드·시험·패키징 (docs/20 §5 7-2). 예: .\unreal\build.ps1 -Test    .\unreal\build.ps1 -Package
param([switch]$Test, [switch]$Package, [switch]$Game, [switch]$SkipCore, [string]$Filter = 'StartsWith:KBU',
      [string]$Engine = $env:KBU_UE_ROOT)
$ErrorActionPreference = 'Stop'
$repo = Split-Path $PSScriptRoot
$proj = Join-Path $PSScriptRoot 'KBOBaseballUniverse\KBOBaseballUniverse.uproject'
if (-not $Engine) {
    $Engine = @("$env:USERPROFILE\Epic Games\UE_5.9", 'C:\Program Files\Epic Games\UE_5.9') |
        Where-Object { Test-Path "$_\Engine\Build\BatchFiles\Build.bat" } | Select-Object -First 1
}
if (-not $Engine) { throw 'UE 5.9 을 찾을 수 없습니다. KBU_UE_ROOT 환경 변수에 설치 폴더를 지정하세요.' }

if (-not $SkipCore) { # 코어 라이브러리 (release)
    $env:Path = [Environment]::GetEnvironmentVariable('Path', 'Machine') + ';' + [Environment]::GetEnvironmentVariable('Path', 'User')
    $installer = "${env:ProgramFiles(x86)}\Microsoft Visual Studio\Installer"
    $env:Path = "$installer;$env:Path"
    $vs = & "$installer\vswhere.exe" -latest -products * -property installationPath
    Import-Module (Join-Path $vs 'Common7\Tools\Microsoft.VisualStudio.DevShell.dll')
    Enter-VsDevShell -VsInstallPath $vs -SkipAutomaticLocation -DevCmdArguments '-arch=x64 -host_arch=x64' | Out-Null
    Push-Location $repo
    cmake --preset release | Out-Null
    cmake --build --preset release --target kbu_core
    $code = $LASTEXITCODE
    Pop-Location
    if ($code -ne 0) { throw '코어 빌드 실패' }
}

# 선수 모형: 엔진 템플릿의 마네킹을 복사해 쓴다 (엔진 에셋이라 저장소에는 넣지 않는다)
$mannequin = Join-Path $PSScriptRoot 'KBOBaseballUniverse\Content\Characters\Mannequins'
$template = "$Engine\Templates\TemplateResources\High\Characters\Content\Mannequins"
if (-not (Test-Path $mannequin) -and (Test-Path $template)) {
    New-Item -ItemType Directory -Force $mannequin | Out-Null
    foreach ($part in 'Meshes', 'Materials', 'Textures', 'Rigs', 'Anims\Unarmed') {
        New-Item -ItemType Directory -Force (Split-Path "$mannequin\$part") | Out-Null
        Copy-Item "$template\$part" "$mannequin\$part" -Recurse
    }
}

# -NoUBA: 빌드 가속기가 빌드 중 모든 주소에 포트(1345)를 여는 것을 막는다
$target = if ($Game) { 'KBOBaseballUniverse' } else { 'KBOBaseballUniverseEditor' }
& "$Engine\Engine\Build\BatchFiles\Build.bat" $target Win64 Development "-Project=$proj" -WaitMutex -NoUBA
if ($LASTEXITCODE -ne 0) { throw 'UE 빌드 실패' }

if ($Test) { # 화면 없이 자동 시험 (GPU 불필요)
    $log = Join-Path $PSScriptRoot 'KBOBaseballUniverse\Saved\Logs\KbuTest.log'
    $arg = "`"$proj`" -nullrhi -nosound -unattended -nosplash -nop4 -abslog=`"$log`" " +
        "-ExecCmds=`"Automation RunTests $Filter;Quit`" -testexit=`"Automation Test Queue Empty`""
    $p = Start-Process "$Engine\Engine\Binaries\Win64\UnrealEditor-Cmd.exe" -ArgumentList $arg -PassThru -NoNewWindow -RedirectStandardOutput "$log.out"
    $null = $p.Handle
    if (-not $p.WaitForExit(1800000)) { $p.Kill(); throw '시험 시간 초과' }
    $lines = Get-Content $log -Encoding UTF8 | Select-String 'Test Completed|LogAutomationController: Error|\[KBU\]|LogKbu|Fatal|Assertion'
    $lines | ForEach-Object { $_.Line }
    $ok = @($lines | Where-Object { $_.Line -match 'Result=\{(Success|성공)' }).Count
    $bad = @($lines | Where-Object { $_.Line -match 'Test Completed' -and $_.Line -notmatch 'Result=\{(Success|성공)' }).Count
    "통과 $ok, 실패 $bad (종료 코드 $($p.ExitCode))"
    if ($ok -eq 0 -or $bad -gt 0) { exit 1 }
}

if ($Package) {
    & "$Engine\Engine\Build\BatchFiles\RunUAT.bat" BuildCookRun "-project=$proj" -noP4 -platform=Win64 `
        -clientconfig=Development -build -cook -stage -pak -archive "-archivedirectory=$PSScriptRoot\package" -utf8output -NoUBA
    if ($LASTEXITCODE -ne 0) { throw '패키징 실패' }
    # 선수 자료를 실행 파일 옆에 둔다 (FKbuCoreData::FindPackDirectory)
    $data = Join-Path $PSScriptRoot 'package\Windows\KBOBaseballUniverse\Binaries\Win64\KbuData'
    New-Item -ItemType Directory -Force $data | Out-Null
    Copy-Item (Join-Path $repo 'data\packs\kbo_2026') $data -Recurse -Force
}