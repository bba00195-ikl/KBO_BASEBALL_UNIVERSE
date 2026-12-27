#include "KbuPlayerController.h"

#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Engine/GameInstance.h"
#include "Engine/GameViewportClient.h"
#include "Engine/LocalPlayer.h"
#include "EngineUtils.h"
#include "EnhancedInputComponent.h"
#include "EnhancedInputSubsystems.h"
#include "InputAction.h"
#include "InputMappingContext.h"
#include "KbuDirector.h"
#include "KbuSession.h"
#include "KbuStadium.h"
#include "KbuUi.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"

AKbuPlayerController::AKbuPlayerController()
{
	bShowMouseCursor = true;
	bAutoManageActiveCameraTarget = false;
}

void AKbuPlayerController::BeginPlay()
{
	Super::BeginPlay();
	Lens = GetWorld()->SpawnActor<ACameraActor>();
	Lens->GetCameraComponent()->bConstrainAspectRatio = false;
	// 낮 경기 밝기로 고정 (자동 노출은 잔디를 하얗게 날린다)
	FPostProcessSettings& Post = Lens->GetCameraComponent()->PostProcessSettings;
	Post.bOverride_AutoExposureMethod = true;
	Post.AutoExposureMethod = AEM_Manual;
	Post.bOverride_AutoExposureApplyPhysicalCameraExposure = true;
	Post.AutoExposureApplyPhysicalCameraExposure = false;
	Post.bOverride_AutoExposureBias = true;
	Post.AutoExposureBias = 0.3f;
	// 방송 카메라 느낌: 모서리 그늘, 옅은 빛 번짐과 어두운 가장자리
	Post.bOverride_AmbientOcclusionIntensity = Post.bOverride_AmbientOcclusionRadius = Post.bOverride_BloomIntensity = Post.bOverride_VignetteIntensity = Post.bOverride_Sharpen = true;
	Post.AmbientOcclusionIntensity = 0.7f;
	Post.AmbientOcclusionRadius = 120.0f;
	Post.BloomIntensity = 0.35f;
	Post.VignetteIntensity = 0.25f;
	Post.Sharpen = 0.4f;
	// 실제 구장 사진과 요즘 야구 게임 화면의 색을 재서 맞춘 값: 채도와 대비를 조금 낮춘다
	Post.bOverride_FilmSlope = Post.bOverride_FilmToe = Post.bOverride_ColorSaturation = true;
	Post.FilmSlope = 0.80f;
	Post.FilmToe = 0.42f;
	Post.ColorSaturation = FVector4(1.0, 1.0, 1.0, 1.0);
	SetViewTarget(Lens);
	SetInputMode(FInputModeGameAndUI().SetHideCursorDuringCapture(false));
	if (const ULocalPlayer* Local = GetLocalPlayer())
	{
		Local->GetSubsystem<UEnhancedInputLocalPlayerSubsystem>()->AddMappingContext(Mapping, 0);
		if (Local->ViewportClient)
		{
			Ui = SNew(SKbuUi).Session(GetGameInstance()->GetSubsystem<UKbuSession>());
			Local->ViewportClient->AddViewportWidgetContent(Ui.ToSharedRef());
		}
	}
}

void AKbuPlayerController::EndPlay(const EEndPlayReason::Type Reason)
{
	if (const ULocalPlayer* Local = GetLocalPlayer(); Local && Local->ViewportClient && Ui)
	{
		Local->ViewportClient->RemoveViewportWidgetContent(Ui.ToSharedRef());
	}
	Ui.Reset();
	Super::EndPlay(Reason);
}

void AKbuPlayerController::SetupInputComponent()
{
	Super::SetupInputComponent();
	auto* Input = Cast<UEnhancedInputComponent>(InputComponent);
	Mapping = NewObject<UInputMappingContext>(this);
	if (!Input)
	{
		return;
	}
	const TArray<TTuple<EKbuButton, FKey, FKey>> Keys = {
		{EKbuButton::Action, EKeys::SpaceBar, EKeys::Gamepad_FaceButton_Bottom},
		{EKbuButton::Slot1, EKeys::W, EKeys::Gamepad_FaceButton_Top},
		{EKbuButton::Slot2, EKeys::A, EKeys::Gamepad_FaceButton_Left},
		{EKbuButton::Slot3, EKeys::S, EKeys::Gamepad_FaceButton_Right},
		{EKbuButton::Slot4, EKeys::D, EKeys::Gamepad_RightShoulder},
		{EKbuButton::Slot5, EKeys::Z, EKeys::Gamepad_LeftShoulder},
		{EKbuButton::Slot6, EKeys::X, EKeys::Gamepad_RightTrigger},
		{EKbuButton::Slot7, EKeys::C, EKeys::Gamepad_LeftTrigger},
		{EKbuButton::Modifier, EKeys::F, EKeys::Gamepad_LeftThumbstick},
		{EKbuButton::Ai, EKeys::R, EKeys::Gamepad_RightThumbstick},
		{EKbuButton::Type1, EKeys::One, EKeys::Invalid},
		{EKbuButton::Type2, EKeys::Two, EKeys::Invalid},
		{EKbuButton::Type3, EKeys::Three, EKeys::Invalid},
		{EKbuButton::Left, EKeys::Left, EKeys::Gamepad_DPad_Left},
		{EKbuButton::Up, EKeys::Up, EKeys::Gamepad_DPad_Up},
		{EKbuButton::Right, EKeys::Right, EKeys::Gamepad_DPad_Right},
		{EKbuButton::Down, EKeys::Down, EKeys::Gamepad_DPad_Down},
		{EKbuButton::Confirm, EKeys::Enter, EKeys::Invalid},
		{EKbuButton::Menu, EKeys::Tab, EKeys::Gamepad_Special_Left},
		{EKbuButton::Pause, EKeys::P, EKeys::Gamepad_Special_Right},
	};
	for (const auto& [Button, Key, Pad] : Keys)
	{
		auto* Action = NewObject<UInputAction>(this);
		Actions.Add(Action);
		Mapping->MapKey(Action, Key);
		if (Pad.IsValid())
		{
			Mapping->MapKey(Action, Pad);
		}
		Input->BindAction(Action, ETriggerEvent::Started, this, &AKbuPlayerController::OnButton, Button);
	}
	Mapping->MapKey(Actions.Last(), EKeys::Escape); // 마지막은 경기 메뉴
	auto* View = NewObject<UInputAction>(this);
	Actions.Add(View);
	Mapping->MapKey(View, EKeys::V);
	Input->BindAction(View, ETriggerEvent::Started, this, &AKbuPlayerController::OnView);
}

void AKbuPlayerController::OnButton(EKbuButton Button)
{
	if (Ui && Button == EKbuButton::Pause && (Ui->InMatchMenu() || Ui->CanOpenMenu()))
	{
		Ui->ShowMenu(!Ui->InMatchMenu());
		MenuFrame = GFrameCounter;
		return;
	}
	if (Ui && Ui->MenuOpen())
	{
		return; // 메뉴 조작은 MenuInput 이 한다
	}
	auto* Session = GetGameInstance()->GetSubsystem<UKbuSession>();
	if (Session->Replaying())
	{
		Session->StopClip();
	}
	else if (const auto Hands = Session->Input(); Hands && Session->Screen() == EKbuScreen::Game)
	{
		Hands->Press(Button);
	}
	else if (Session->Match() && Button == EKbuButton::Action)
	{
		Session->SkipPlateAppearance();
	}
}

void AKbuPlayerController::OnView()
{
	ViewMode = (ViewMode + 1) % 3;
}

void AKbuPlayerController::PlayerTick(float DeltaTime)
{
	Super::PlayerTick(DeltaTime);
	MenuInput(DeltaTime);
	UpdateCamera(DeltaTime);
	UpdateCursor(DeltaTime);
	if (const ULocalPlayer* Local = GetLocalPlayer(); Local && Local->ViewportClient)
	{
		// 메뉴가 화면을 다 덮는 동안은 3D 를 그리지 않는다
		const auto* Session = GetGameInstance()->GetSubsystem<UKbuSession>();
		Local->ViewportClient->bDisableWorldRendering = Session->Screen() != EKbuScreen::Game || Session->Introducing() || Session->AtClutch() || Session->Passing();
	}
}

// 메뉴 조작: 패드와 자판. 방향은 누르고 있으면 이어진다
void AKbuPlayerController::MenuInput(float DeltaTime)
{
	if (!Ui || !Ui->MenuOpen() || MenuFrame == GFrameCounter)
	{
		HeldWay = -1;
		return;
	}
	const bool bSwitch = GetGameInstance()->GetSubsystem<UKbuSession>()->PadLook == 3; // 스위치는 선택이 오른쪽 단추
	const TArray<TTuple<EKbuPad, FKey, bool>> Keys = {
		{EKbuPad::Ok, EKeys::Enter, false},
		{EKbuPad::Ok, EKeys::SpaceBar, false},
		{EKbuPad::Ok, bSwitch ? EKeys::Gamepad_FaceButton_Right : EKeys::Gamepad_FaceButton_Bottom, true},
		{EKbuPad::Back, EKeys::Escape, false},
		{EKbuPad::Back, EKeys::BackSpace, false},
		{EKbuPad::Back, bSwitch ? EKeys::Gamepad_FaceButton_Bottom : EKeys::Gamepad_FaceButton_Right, true},
		{EKbuPad::X, EKeys::X, false},
		{EKbuPad::X, EKeys::Gamepad_FaceButton_Left, true},
		{EKbuPad::Y, EKeys::Y, false},
		{EKbuPad::Y, EKeys::Gamepad_FaceButton_Top, true},
		{EKbuPad::Prev, EKeys::Q, false},
		{EKbuPad::Prev, EKeys::Gamepad_LeftShoulder, true},
		{EKbuPad::Next, EKeys::E, false},
		{EKbuPad::Next, EKeys::Gamepad_RightShoulder, true},
		{EKbuPad::Menu, EKeys::Tab, false},
		{EKbuPad::Menu, EKeys::Gamepad_Special_Right, true},
		{EKbuPad::RollUp, EKeys::PageUp, false},
		{EKbuPad::RollDown, EKeys::PageDown, false},
	};
	for (const auto& [Way, Key, bGamepad] : Keys)
	{
		if (WasInputKeyJustPressed(Key))
		{
			Ui->Pad(Way, bGamepad);
			return;
		}
	}
	float X = 0.0f;
	float Y = 0.0f;
	GetInputAnalogStickState(EControllerAnalogStick::CAS_LeftStick, X, Y);
	const bool bStick = FMath::Max(FMath::Abs(X), FMath::Abs(Y)) > 0.55f;
	const bool bTall = FMath::Abs(Y) >= FMath::Abs(X);
	const bool bPadWay[4] = {IsInputKeyDown(EKeys::Gamepad_DPad_Up) || (bStick && bTall && Y > 0.0f), IsInputKeyDown(EKeys::Gamepad_DPad_Down) || (bStick && bTall && Y < 0.0f),
		IsInputKeyDown(EKeys::Gamepad_DPad_Left) || (bStick && !bTall && X < 0.0f), IsInputKeyDown(EKeys::Gamepad_DPad_Right) || (bStick && !bTall && X > 0.0f)};
	const FKey Arrows[4] = {EKeys::Up, EKeys::Down, EKeys::Left, EKeys::Right};
	int32 Way = -1;
	for (int32 I = 0; I < 4; ++I)
	{
		Way = bPadWay[I] || IsInputKeyDown(Arrows[I]) ? I : Way;
	}
	if (Way != HeldWay)
	{
		HeldWay = Way;
		HeldFor = -0.38;
		if (Way >= 0)
		{
			Ui->Pad(static_cast<EKbuPad>(Way), bPadWay[Way]);
		}
	}
	else if (Way >= 0 && (HeldFor += DeltaTime) > 0.09)
	{
		HeldFor = 0.0;
		Ui->Pad(static_cast<EKbuPad>(Way), bPadWay[Way]);
	}
	float RollX = 0.0f;
	float RollY = 0.0f;
	GetInputAnalogStickState(EControllerAnalogStick::CAS_RightStick, RollX, RollY);
	if (FMath::Abs(RollY) > 0.3f)
	{
		Ui->Pad(RollY > 0.0f ? EKbuPad::RollUp : EKbuPad::RollDown, true);
	}
}

// 마우스가 가리키는 홈플레이트 평면의 위치를 조준점으로 쓴다
void AKbuPlayerController::UpdateCursor(float DeltaTime)
{
	const auto Hands = GetGameInstance()->GetSubsystem<UKbuSession>()->Input();
	if (!Hands)
	{
		return;
	}
	float PadX = 0.0f;
	float PadY = 0.0f;
	GetInputAnalogStickState(EControllerAnalogStick::CAS_LeftStick, PadX, PadY);
	FVector2D Mouse;
	if (FMath::Abs(PadX) + FMath::Abs(PadY) > 0.2f)
	{
		const double Side = Lens && Lens->GetActorForwardVector().X < 0.0 ? -1.0 : 1.0; // 투수 뒤에서는 좌우가 반대
		PadCursor.X = FMath::Clamp(PadCursor.X + PadX * Side * 90.0 * DeltaTime, -70.0, 70.0);
		PadCursor.Y = FMath::Clamp(PadCursor.Y + PadY * 90.0 * DeltaTime, 0.0, 180.0);
		Hands->SetCursor(PadCursor);
	}
	else if (GetMousePosition(Mouse.X, Mouse.Y) && FVector2D::Distance(Mouse, LastMouse) > 0.5)
	{
		LastMouse = Mouse;
		FVector From;
		FVector Dir;
		if (DeprojectScreenPositionToWorld(Mouse.X, Mouse.Y, From, Dir) && FMath::Abs(Dir.X) > 0.01)
		{
			const FVector At = From - Dir * (From.X / Dir.X); // UE X = 0 이 홈플레이트
			PadCursor = FVector2D(FMath::Clamp(At.Y, -90.0, 90.0), FMath::Clamp(At.Z, 0.0, 190.0));
			Hands->SetCursor(PadCursor);
		}
	}
}

void AKbuPlayerController::UpdateCamera(float DeltaTime)
{
	const auto* Session = GetGameInstance()->GetSubsystem<UKbuSession>();
	const FKbuReplay* Stage = Session->Stage();
	FVector From(-2600.0, 0.0, 1500.0);
	FVector To(2500.0, 0.0, 0.0);
	double Fov = 70.0;
	int32 Shot = 0;
	if (Stage)
	{
		const FKbuReplay& Replay = *Stage;
		const FKbuView& View = Replay.View();
		const bool bBatting = Session->Human() && !Session->Replaying() && Replay.Board().BattingTeam() == Session->MySide();
		const auto* Play = Replay.Play();
		const double Clock = Replay.SceneClock();
		const bool bAuto = ViewMode == 0 && !Session->Replaying();
		const bool bTrot = bAuto && Play != nullptr && Play->homeRun && Clock > Replay.BallEndSec() + 0.6; // 홈런: 타구가 떨어지면 타자를 비춘다
		BreakClock = Replay.InningBreak() ? BreakClock + DeltaTime : 0.0;
		const int32 Pick = Replay.PitchSeq() % 4;
		if (bTrot)
		{
			const FVector At = KbuToUe(View.Batter.Pos.X, View.Batter.Pos.Y, 0.0);
			if (Replay.PlayEndSec() - Clock < 2.2 || !View.Batter.bVisible) // 홈으로 들어온다
			{
				Shot = 8;
				From = FVector(900.0, 560.0, 190.0);
				To = FVector(0.0, -60.0, 110.0);
				Fov = 42.0;
			}
			else // 베이스를 도는 타자를 안쪽에서 따라간다
			{
				Shot = 7;
				const FVector In = (FVector(1940.0, 0.0, 0.0) - At).GetSafeNormal2D();
				From = At + In * 620.0 + FVector(0.0, 0.0, 165.0);
				To = At + FVector(0.0, 0.0, 115.0);
				Fov = 34.0;
			}
		}
		else if (bAuto && Replay.InningBreak()) // 이닝 교대: 외야 하늘에서 구장을 돈다
		{
			Shot = 6;
			const double Turn = FMath::DegreesToRadians(24.0 - BreakClock * 3.0);
			From = FVector(1500.0 + 10500.0 * FMath::Cos(Turn), 10500.0 * FMath::Sin(Turn), 3600.0);
			To = FVector(1500.0, 0.0, 0.0);
			Fov = 58.0;
		}
		else if (bAuto && !Session->Human() && Replay.ShowingResult() && Clock > 0.9 && Clock < 2.6 && Pick < 2 && (Pick == 0 || View.Batter.bVisible)) // 투구 사이 클로즈업
		{
			Shot = 9 + Pick;
			const FVector Man = Pick == 0 ? KbuToUe(View.Fielders[0].Pos.X, View.Fielders[0].Pos.Y, 140.0) : KbuToUe(View.Batter.Pos.X, View.Batter.Pos.Y, 135.0);
			const double Side = Man.Y > 0.0 ? -1.0 : 1.0;
			From = Pick == 0 ? Man + FVector(-520.0, 130.0, 20.0) : Man + FVector(330.0, Side * 390.0, 10.0);
			To = Man;
			Fov = Pick == 0 ? 27.0 : 28.0;
		}
		else if (Session->Replaying() && Replay.PlayRunning())
		{
			Shot = 5; // 다시보기: 1루 쪽 낮은 자리에서 공을 따라간다
			From = FVector(500.0, 2300.0, 330.0);
			To = View.bBall ? KbuToUe(View.Ball.X, View.Ball.Y, FMath::Min(View.Ball.Z, 2500.0) * 0.7 + 60.0) : FVector(1800.0, 0.0, 100.0);
			Fov = FMath::Clamp(60.0 - (To - From).Size() / 250.0, 20.0, 52.0);
		}
		else if (ViewMode == 1 || (ViewMode == 0 && (Replay.PlayRunning() || Replay.SceneIsCut())))
		{
			// 중계석: 공을 따라간다
			Shot = 1;
			To = View.bBall ? KbuToUe(View.Ball.X, View.Ball.Y, FMath::Min(View.Ball.Z, 2500.0) * 0.6) : FVector(2500.0, 0.0, 0.0);
			To = FMath::Lerp(FVector(2200.0, 0.0, 0.0), To, 0.75);
			Fov = FMath::Clamp(62.0 - (To - From).Size() / 260.0, 24.0, 55.0);
		}
		else if (ViewMode == 2 || bBatting)
		{
			Shot = 2; // 포수 뒤: 타격
			From = FVector(-540.0, 0.0, 172.0);
			To = FVector(900.0, 0.0, 50.0);
			Fov = 50.0;
		}
		else if (Session->Human() && !Session->Replaying())
		{
			Shot = 3; // 투수 뒤: 투구
			From = FVector(2420.0, -120.0, 245.0);
			To = FVector(0.0, 5.0, 85.0);
			Fov = 36.0;
		}
		else
		{
			Shot = 4; // 외야에서 당겨 보는 중계 화면
			From = FVector(11500.0, -900.0, 1150.0);
			To = FVector(850.0, 0.0, 95.0);
			Fov = 7.5;
		}
	}
	static const TArray<int32> Tours = [] // 화면 확인용: 구장 전체 (1~14 자리). 여러 개면 -KbuShots 의 차례대로 (예: -KbuTour=1,4,9)
	{
		TArray<int32> Out;
		FString Text;
		if (FParse::Value(FCommandLine::Get(), TEXT("KbuTour="), Text, false))
		{
			TArray<FString> Parts;
			Text.ParseIntoArray(Parts, TEXT(","));
			for (const FString& Part : Parts)
			{
				Out.Add(FCString::Atoi(*Part));
			}
		}
		else if (FParse::Param(FCommandLine::Get(), TEXT("KbuTour")))
		{
			Out.Add(1);
		}
		return Out;
	}();
	const TActorIterator<AKbuDirector> Director(GetWorld());
	const int32 Tour = Tours.IsEmpty() ? 0 : Tours[Director ? FMath::Min(Director->ShotIndex(), Tours.Num() - 1) : 0];
	if (Stage && Tour > 0)
	{
		const struct
		{
			FVector From;
			FVector To;
			double Fov;
		} Seats[10][14] = {{
			{FVector(-7500.0, 0.0, 5200.0), FVector(6000.0, 0.0, 300.0), 78.0},
			{FVector(27500.0, 0.0, 17500.0), FVector(5200.0, 0.0, 0.0), 50.0},   // 외야 위 항공
			{FVector(-3900.0, 900.0, 2080.0), FVector(9000.0, -600.0, 500.0), 88.0}, // 홈 뒤 3층
			{FVector(11500.0, 5600.0, 1120.0), FVector(800.0, -600.0, 900.0), 84.0}, // 우익수 뒤
			{FVector(3350.0, 6330.0, 900.0), FVector(700.0, 5300.0, 560.0), 70.0},   // 주황색 의자 사이
			{FVector(-8500.0, -14500.0, 3200.0), FVector(2500.0, -3500.0, 900.0), 62.0},  // 바깥
			{FVector(-1500.0, -200.0, 170.0), FVector(9000.0, 300.0, 900.0), 80.0},  // 홈 뒤 그라운드
			{FVector(2300.0, 300.0, 750.0), FVector(1150.0, 4300.0, 420.0), 78.0},   // 1루 더그아웃·불펜·응원단상
			{FVector(1500.0, 250.0, 420.0), FVector(-2600.0, -60.0, 640.0), 72.0},   // 포수 뒤 관중석
			{FVector(-2450.0, 0.0, 1300.0), FVector(-700.0, 0.0, 0.0), 70.0},        // 홈 뒤 잔디의 로고
		}, { // New잠실(올림픽주경기장 임시 구장). 1·2·4 는 공사 사진과 비슷한 자리 (북쪽 하늘, 남쪽 멀리, 바로 위)
			{FVector(-18000.0, 6500.0, 18500.0), FVector(14500.0, -4500.0, 0.0), 70.0},
			{FVector(86000.0, 9000.0, 21000.0), FVector(5000.0, -1000.0, 0.0), 62.0},
			{FVector(-3400.0, 800.0, 1500.0), FVector(11000.0, 0.0, 500.0), 88.0},
			{FVector(10800.0, 10000.0, 2700.0), FVector(2500.0, -4500.0, 800.0), 88.0}, // 1루쪽 3층에서 본 안쪽
			{FVector(0.0, 3000.0, 600.0), FVector(3000.0, 5600.0, 200.0), 88.0},      // 1루 이벤트석·불펜
			{FVector(-19000.0, 6000.0, 4500.0), FVector(4000.0, 0.0, 1000.0), 64.0},
			{FVector(-150.0, 650.0, 330.0), FVector(-1900.0, -250.0, 110.0), 80.0},         // 포수 뒤 프리미엄석과 KBO 마크
			{FVector(800.0, 800.0, 800.0), FVector(3000.0, 6000.0, 400.0), 82.0},    // 1루 응원단상
			{FVector(2200.0, 200.0, 450.0), FVector(-2000.0, 0.0, 500.0), 88.0},     // 더그아웃과 포수 뒤
			{FVector(-2450.0, 0.0, 1300.0), FVector(-700.0, 0.0, 0.0), 70.0},        // 홈 뒤 잔디의 마크
		}, { // SSG랜더스필드. 1 은 2024-05-04 전경 사진을 찍은 자리
			{FVector(-4795.0, -660.0, 2262.0), FVector(5205.0, -190.0, 1662.0), 73.9},
			{FVector(-17000.0, 9000.0, 17000.0), FVector(6000.0, 0.0, 0.0), 58.0},   // 항공
			{FVector(-5950.0, -60.0, 3080.0), FVector(7000.0, 0.0, 1300.0), 96.0},    // 홈 뒤 4층 위쪽: 지붕 밑면
			{FVector(12300.0, 6900.0, 1320.0), FVector(800.0, -1500.0, 1100.0), 84.0}, // 바비큐존에서 본 내야
			{FVector(3200.0, -600.0, 450.0), FVector(8600.0, -7000.0, 700.0), 76.0},   // 좌익 관중석과 그린존
			{FVector(4000.0, 19000.0, 900.0), FVector(-1000.0, 6000.0, 2000.0), 70.0}, // 1루 쪽 바깥
			{FVector(-1500.0, -200.0, 170.0), FVector(9000.0, 300.0, 1300.0), 84.0}, // 홈 뒤 그라운드
			{FVector(1400.0, -700.0, 520.0), FVector(2300.0, 4500.0, 560.0), 88.0},   // 1루 더그아웃과 응원단상
			{FVector(3200.0, 0.0, 600.0), FVector(-2600.0, 0.0, 1150.0), 92.0},      // 마운드 뒤에서 본 홈 뒤 관중석과 지붕
			{FVector(3000.0, 600.0, 400.0), FVector(13900.0, 0.0, 2100.0), 64.0},    // 빅보드
		}, { // 대구삼성라이온즈파크. 1·2·4·6 은 실제 사진과 비슷한 자리
			{FVector(-5600.0, -700.0, 2760.0), FVector(6000.0, 300.0, 100.0), 84.0},   // 홈 뒤 5층
			{FVector(28500.0, 4000.0, 13500.0), FVector(2800.0, 200.0, 400.0), 55.0},  // 외야 위 항공
			{FVector(4000.0, 3000.0, 300.0), FVector(2800.0, -6000.0, 1100.0), 66.0},  // 3루 관중석: 우승 기록과 영구결번
			{FVector(6200.0, -6800.0, 1500.0), FVector(11600.0, 6600.0, 2250.0), 46.0}, // 전광판
			{FVector(8800.0, 5400.0, 1250.0), FVector(8320.0, 8750.0, 1350.0), 34.0},  // 이승엽 벽화
			{FVector(-3000.0, -20000.0, 4200.0), FVector(1000.0, -6000.0, 1400.0), 62.0}, // 바깥
			{FVector(-1500.0, -200.0, 170.0), FVector(9000.0, 300.0, 1200.0), 82.0},  // 홈 뒤 그라운드
			{FVector(2300.0, 300.0, 750.0), FVector(1250.0, 4300.0, 500.0), 82.0},    // 1루 더그아웃·응원단상
			{FVector(2600.0, 0.0, 420.0), FVector(-2000.0, 0.0, 750.0), 78.0},        // 포수 뒤
			{FVector(4500.0, 2000.0, 400.0), FVector(9600.0, -4400.0, 1400.0), 52.0}, // 좌익수 쪽 루프탑
			{FVector(2800.0, -6650.0, 1560.0), FVector(3360.0, -7760.0, 1710.0), 46.0}, // 영구결번판
			{FVector(6000.0, 0.0, 60000.0), FVector(6100.0, 0.0, 0.0), 72.0},          // 바로 위: 위성 사진과 같은 범위
			{FVector(6800.0, -6400.0, 2300.0), FVector(300.0, 2600.0, 700.0), 68.0},    // 3루 위층: 실제 사진 r5 와 같은 쪽, 지붕 철골이 보이게 낮춤
		}, { // 사직야구장. 1 은 홈 뒤에서 찍은 사진, 2 는 외야 위 항공 사진과 같은 자리
			{FVector(-6390.0, 0.0, 3340.0), FVector(10000.0, 0.0, 1640.0), 81.0},
			{FVector(33000.0, -5500.0, 17800.0), FVector(2800.0, 400.0, 0.0), 62.0},
			{FVector(-11300.0, 300.0, 170.0), FVector(-6000.0, 0.0, 1050.0), 84.0},  // 정문 광장
			{FVector(2000.0, -800.0, 800.0), FVector(1400.0, 5500.0, 500.0), 74.0},   // 1루 더그아웃·불펜·응원단상
			{FVector(10750.0, 5050.0, 1150.0), FVector(1500.0, -1200.0, 500.0), 84.0},   // 우익수 뒤 외야석
			{FVector(-30000.0, -26000.0, 21000.0), FVector(16000.0, 6000.0, 0.0), 62.0}, // 주택가 위에서 본 구장·체육관·주경기장
			{FVector(-1300.0, -200.0, 180.0), FVector(9000.0, 400.0, 900.0), 80.0},   // 홈 뒤 그라운드
			{FVector(-19000.0, -6000.0, 4000.0), FVector(3000.0, 0.0, 800.0), 62.0}, // 바깥 전체
			{FVector(2200.0, 200.0, 450.0), FVector(-2600.0, 0.0, 900.0), 84.0},     // 포수 뒤와 중앙 상단
		}, { // 고척스카이돔. 1·3·4 는 2015·2017·2019년 사진을 찍은 자리, 2 는 목표 그림의 자리
			{FVector(-2850.0, -2520.0, 1175.0), FVector(6183.0, 1556.0, 1140.0), 47.5},
			{FVector(-3950.0, 0.0, 1780.0), FVector(7000.0, 0.0, 900.0), 84.0},
			{FVector(-2513.0, 2477.0, 950.0), FVector(6571.0, -1601.0, 21.0), 66.6},
			{FVector(-1870.0, 0.0, 265.0), FVector(8021.0, 0.0, 1740.0), 61.4},
			{FVector(14290.0, 3420.0, 1900.0), FVector(-1000.0, -300.0, 1300.0), 82.0},  // 외야 위층에서 본 홈
			{FVector(1500.0, -2500.0, 300.0), FVector(7500.0, 2000.0, 5000.0), 96.0},    // 지붕
			{FVector(-1500.0, -200.0, 170.0), FVector(9000.0, 300.0, 1300.0), 84.0},     // 홈 뒤 그라운드
			{FVector(1400.0, -700.0, 520.0), FVector(2300.0, 4500.0, 560.0), 88.0},      // 1루 더그아웃과 응원단상
			{FVector(3200.0, 0.0, 600.0), FVector(-2600.0, 0.0, 1500.0), 92.0},          // 홈 뒤 관중석
			{FVector(-2200.0, 0.0, 1150.0), FVector(-700.0, 0.0, 0.0), 70.0},            // 홈 뒤의 마크
			}, { // 수원KT위즈파크. 1 은 목표 그림의 자리 (홈 뒤 위층 가운데)
			{FVector(-4600.0, 0.0, 2400.0), FVector(10000.0, 0.0, 2200.0), 102.0},
			{FVector(-17000.0, 9000.0, 17000.0), FVector(6000.0, 0.0, 0.0), 58.0},       // 항공
			{FVector(-6200.0, 200.0, 2800.0), FVector(6000.0, 0.0, 800.0), 90.0},        // 홈 뒤 위층 끝: 지붕 밑면
			{FVector(11800.0, 6000.0, 1400.0), FVector(0.0, -2000.0, 1000.0), 84.0},     // 우익 응원석에서 본 내야
			{FVector(2000.0, 0.0, 600.0), FVector(10500.0, 1500.0, 1600.0), 62.0},       // 우중간 전광판과 화성 장식
			{FVector(24000.0, -12000.0, 9000.0), FVector(2000.0, 0.0, 1000.0), 62.0},    // 바깥
			{FVector(-1500.0, -200.0, 170.0), FVector(9000.0, 300.0, 900.0), 80.0},      // 홈 뒤 그라운드
			{FVector(500.0, -800.0, 800.0), FVector(2500.0, 6000.0, 300.0), 76.0},       // 1루 응원단상
			{FVector(500.0, 800.0, 800.0), FVector(4000.0, -6000.0, 300.0), 76.0},       // 3루 응원단상
			{FVector(1500.0, 250.0, 420.0), FVector(-2600.0, -60.0, 640.0), 72.0},       // 포수 뒤 관중석
			{FVector(-2450.0, 0.0, 1300.0), FVector(-700.0, 0.0, 0.0), 70.0},            // 홈 뒤 잔디의 kt wiz
			}, { // 대전한화생명볼파크. 1 은 목표 그림의 자리 (홈 뒤 위층 가운데)
			{FVector(-4400.0, 0.0, 2600.0), FVector(10000.0, 0.0, 400.0), 95.0},
			{FVector(-17000.0, 9000.0, 17000.0), FVector(6000.0, 0.0, 0.0), 58.0},       // 항공
			{FVector(2000.0, 0.0, 600.0), FVector(10500.0, 6000.0, 600.0), 70.0},        // 우익 몬스터월
			{FVector(2000.0, 0.0, 600.0), FVector(12000.0, -5000.0, 2000.0), 66.0},      // 좌중간 큰 전광판
			{FVector(500.0, -800.0, 800.0), FVector(2500.0, 6000.0, 300.0), 76.0},       // 1루 응원단상
			{FVector(24000.0, -12000.0, 9000.0), FVector(2000.0, 0.0, 1000.0), 62.0},    // 바깥
			{FVector(-1500.0, -200.0, 170.0), FVector(9000.0, 300.0, 900.0), 80.0},      // 홈 뒤 그라운드
			{FVector(11800.0, -6000.0, 1400.0), FVector(0.0, 2000.0, 1000.0), 84.0},     // 좌익석에서 본 내야
			{FVector(1500.0, 250.0, 420.0), FVector(-2600.0, -60.0, 640.0), 72.0},       // 포수 뒤 관중석
			{FVector(-6200.0, 4000.0, 3200.0), FVector(4000.0, 6000.0, 3000.0), 80.0},   // 1루 위층 차양
			{FVector(-2450.0, 0.0, 1300.0), FVector(-700.0, 0.0, 0.0), 70.0},            // 홈 뒤 잔디
			{FVector(-11700.0, -1100.0, 200.0), FVector(-8200.0, 400.0, 1100.0), 68.0},     // 정문과 타자 조형물
			{FVector(3550.0, -8800.0, 2520.0), FVector(9200.0, -9400.0, 800.0), 102.0},  // 3루 4층 끝 인피니티 풀
			{FVector(27500.0, 3500.0, 17500.0), FVector(-1000.0, -1500.0, 0.0), 68.0},       // 외야 너머 항공 (돔과 큰 길)
			}, { // 창원NC파크. 1 은 2025년 홈 뒤 전경 사진, 2 는 건축 사진과 비슷한 항공, 4 는 2019년 노을 사진과 같은 자리
			{FVector(-4760.0, 0.0, 1890.0), FVector(10000.0, 0.0, 830.0), 68.4},
			{FVector(-24500.0, -8800.0, 18000.0), FVector(6500.0, 2500.0, 0.0), 62.0},
			{FVector(9800.0, 6200.0, 1080.0), FVector(-1000.0, -600.0, 800.0), 84.0},   // 우익수 뒤에서 본 안쪽
			{FVector(-1400.0, 5000.0, 1900.0), FVector(2980.0, -3990.0, 1800.0), 73.1}, // 2019년 노을 사진의 자리 (가운데를 4:3으로 자르면 같은 화각)
			{FVector(2200.0, -1000.0, 800.0), FVector(700.0, 5000.0, 800.0), 80.0},     // 1루 더그아웃과 관중석
			{FVector(-11500.0, 2500.0, 850.0), FVector(-3500.0, 1500.0, 1550.0), 80.0}, // 홈 게이트 앞
			{FVector(-1200.0, -200.0, 180.0), FVector(9000.0, 400.0, 1000.0), 80.0},    // 홈 뒤 그라운드
			{FVector(5600.0, -7900.0, 1150.0), FVector(11500.0, -2500.0, 700.0), 80.0}, // 좌익 불펜과 잔디석
			{FVector(2300.0, 250.0, 26000.0), FVector(2400.0, 250.0, 0.0), 72.0},       // 바로 위: 위 사진처럼 홈 뒤 건물까지 다 들어오게
			{FVector(2600.0, 0.0, 450.0), FVector(-2600.0, 0.0, 1300.0), 86.0},         // 포수 뒤와 위층
			{FVector(-4400.0, 600.0, 810.0), FVector(0.0, 0.0, 50.0), 80.0},            // 홈 뒤 출입구에서 안쪽: 통로(바깥 땅 높이)에서 관중석을 따라 그라운드로 내려간다
			{FVector(12800.0, 5800.0, 800.0), FVector(9500.0, 4100.0, 0.0), 84.0},            // 외야 바깥 광장(바깥 땅 높이)에서 본 굴착 높이 차
			{FVector(-5300.0, 4350.0, 2755.0), FVector(-2760.0, 6030.0, 2685.0), 80.0}, // 1루 관중석 뒤 4층 옥상의 카트장
			}, { // 광주-기아 챔피언스필드. 1 은 홈 뒤 위층 가운데
			{FVector(-4900.0, 0.0, 2300.0), FVector(10000.0, 0.0, 300.0), 95.0},
			{FVector(-21000.0, -13000.0, 21000.0), FVector(4000.0, 0.0, 0.0), 58.0},      // 항공
			{FVector(3600.0, -400.0, 170.0), FVector(14000.0, 0.0, 1250.0), 40.0},       // 가운데 전광판: 실제 사진처럼 외야 잔디에서
			{FVector(1500.0, 4000.0, 800.0), FVector(10000.0, -8000.0, 600.0), 76.0},    // 좌익 외야석
			{FVector(-10500.0, 0.0, 700.0), FVector(-7000.0, 0.0, 1500.0), 74.0},        // 정문
			{FVector(-500.0, 6200.0, 3000.0), FVector(-6000.0, 0.0, 4000.0), 80.0},      // 지붕 밑
			{FVector(-1500.0, -200.0, 170.0), FVector(9000.0, 300.0, 900.0), 80.0},      // 홈 뒤 그라운드
			{FVector(1500.0, 250.0, 420.0), FVector(-2600.0, -60.0, 640.0), 72.0},       // 포수 뒤 관중석
			{FVector(-6000.0, -4000.0, 3000.0), FVector(700000.0, 900000.0, 60000.0), 40.0}, // 우익 너머 무등산
			{FVector(-2450.0, 0.0, 1300.0), FVector(-700.0, 0.0, 0.0), 70.0},            // 홈 뒤 잔디
			{FVector(2000.0, -6200.0, 2500.0), FVector(3000.0, 6000.0, 300.0), 95.0},    // 3루 위층 끝에서 1루 쪽: 실제 파노라마 사진과 같은 시점
			{FVector(6000.0, 0.0, 60000.0), FVector(6100.0, 0.0, 0.0), 72.0},            // 바로 위: 위성 사진과 같은 구도 (위가 중견수 쪽)
		}};
		const TActorIterator<AKbuStadium> Park(GetWorld());
		const int32 Kind = Park ? Park->ModelKind() : 0;
		const auto& Seat = Seats[FMath::Max(Kind, 1) - 1][FMath::Clamp(Tour, 1, Kind == 8 ? 14 : Kind == 9 ? 13 : Kind == 10 ? 12 : Kind == 4 ? 13 : Kind == 7 ? 11 : Kind == 5 ? 9 : 10) - 1];
		Shot = 101;
		From = Seat.From;
		To = Seat.To;
		Fov = Seat.Fov;
		static const float Zoom = [] { float Z = 1.0f; FParse::Value(FCommandLine::Get(), TEXT("KbuZoom="), Z); return FMath::Max(Z, 1.0f); }(); // 화면 확인용: 같은 자리에서 당겨 보기
		if (Zoom > 1.0f)
		{
			To = FVector(14000.0, 0.0, 1500.0); // 전광판과 깃발
			Fov /= Zoom;
		}
	}
	static const int32 Who = [] { int32 N = 0; FParse::Value(FCommandLine::Get(), TEXT("KbuWho="), N); return N; }(); // 화면 확인용: 선수 하나 (1~9 수비, 10 타자, 음수면 앞에서)
	if (Stage && Who != 0)
	{
		const int32 I = FMath::Abs(Who) - 1;
		const FVector2D P = I < 9 ? Stage->View().Fielders[I].Pos : Stage->View().Batter.Pos;
		Shot = 102;
		To = KbuToUe(P.X, P.Y, 95.0);
		const FVector Home = I == 1 || I == 9 ? FVector(1, 0, 0) : (-To).GetSafeNormal2D();
		From = To + Home * (Who > 0 ? -300.0 : 300.0) + FVector(-Home.Y, Home.X, 0.0) * 130.0 + FVector(0, 0, 45);
		Fov = 50.0;
		if (Who == -1) // 투수는 앞으로 크게 내디디므로 멀리서 본다
		{
			From = To + Home * 1000.0 + FVector(-Home.Y, Home.X, 0.0) * 260.0 + FVector(0, 0, 60);
			Fov = 24.0;
		}
		if (static const bool bBehind = FParse::Param(FCommandLine::Get(), TEXT("KbuBehind")); bBehind) // 투구 비교용: 투수 뒤 멀리서 당겨 본다 (기준 영상과 같은 자리)
		{
			To = KbuToUe(P.X, P.Y, 98.0) + FVector(-Home.Y, Home.X, 0.0) * 0.0;
			// 기준 화면의 투수판과 홈 중심이 거의 일직선에 놓인다.
			static const bool bCenter = FParse::Param(FCommandLine::Get(), TEXT("KbuFilm8"));
			const FVector Back = (-Home).RotateAngleAxis(bCenter ? -0.55 : -7.0, FVector(0, 0, 1));
			From = To + Back * 3800.0 + FVector(0, 0, bCenter ? 383.0 : 320.0);
			Fov = bCenter ? 5.70 : 5.4;
		}
		if (static const int32 Look = [] { int32 N = 0; FParse::Value(FCommandLine::Get(), TEXT("KbuSideView="), N); return N; }(); Look > 0) // 전후 비교용: 같은 거리에서 1 3루 쪽 옆, 2 1루 쪽 옆, 3 정면
		{
			To = KbuToUe(P.X, P.Y, 98.0) + Home * (Look == 3 ? 40.0 : 70.0);
			From = To + (Look == 3 ? Home : FVector(-Home.Y, Home.X, 0.0) * (Look == 1 ? 1.0 : -1.0)) * 1500.0 + FVector(0, 0, 40);
			Fov = 17.0;
		}
		if (static const int32 Side = [] { int32 N = 0; FParse::Value(FCommandLine::Get(), TEXT("KbuHand="), N); return N; }(); Side > 0) // 던지는 손만 크게. 1 뒤 2 3루 쪽 3 앞 4 1루 쪽, 9 는 0.1초마다 돌아가며
		{
			const int32 Hand = Side < 9 ? Side : 1 + FMath::FloorToInt(GetWorld()->GetTimeSeconds() * 2.0) % 4;
			const bool bGlove = Side == 9 && FMath::FloorToInt(GetWorld()->GetTimeSeconds() * 0.5) % 2 == 1;
			for (TActorIterator<AKbuDirector> It(GetWorld()); It; ++It)
			{
				To = bGlove ? It->GloveSpot : It->HandSpot.GetLocation();
				From = To + It->HandSpot.GetRotation().RotateVector(Hand == 1 ? FVector(0, -1, 0.25) : Hand == 2 ? FVector(-1, 0, 0.25) : Hand == 3 ? FVector(0, 1, 0.25) : FVector(1, 0, 0.25)) * (bGlove ? 150.0 : 90.0);
				Fov = 20.0;
			}
		}
		// 준비 자세에서 얼굴 재질을 같은 거리로 비교한다.
		if ((Who == -1 && FParse::Param(FCommandLine::Get(), TEXT("KbuFaceView"))) ||
			(Who == 1 && FParse::Param(FCommandLine::Get(), TEXT("KbuReview7")) && GetWorld()->GetTimeSeconds() >= 5.0f))
		{
			Shot = 103;
			To = KbuToUe(P.X, P.Y, 162.0);
			From = To + Home * 260.0 + FVector(-Home.Y, Home.X, 0.0) * 70.0;
			Fov = 18.0;
		}
		if (static const bool bHead = FParse::Param(FCommandLine::Get(), TEXT("KbuHeadView")); bHead) // 모자·헬멧 로고 확인: 0.25초마다 투수 정면·옆, 타자 정면·옆
		{
			const int32 Turn = FMath::FloorToInt(GetWorld()->GetTimeSeconds() * 4.0) % 4;
			const bool bBat = Turn >= 2;
			const FVector2D Spot = bBat ? Stage->View().Batter.Pos : Stage->View().Fielders[0].Pos;
			To = KbuToUe(Spot.X, Spot.Y, bBat ? 158.0 : 172.0);
			const FVector Face = bBat ? FVector(1, 0, 0) : (-To).GetSafeNormal2D();
			Shot = 104 + Turn;
			From = To + Face.RotateAngleAxis(Turn % 2 ? 62.0 : 0.0, FVector(0, 0, 1)) * 260.0 + FVector(0, 0, 22);
			Fov = bBat ? 24.0 : 23.0;
			static float Tilt = 0.0f; // -KbuHeadTurn=35: 상품 사진처럼 비스듬히, 왼쪽과 오른쪽을 번갈아 가까이
			if (static const bool bTilt = FParse::Value(FCommandLine::Get(), TEXT("KbuHeadTurn="), Tilt); bTilt)
			{
				double Best = 200.0; // 가장 가까운 모자·헬멧을 찾아 그 앞에서 본다 (모델의 앞은 +Y)
				TArray<UStaticMeshComponent*> Parts;
				for (TActorIterator<AActor> It(GetWorld()); It; ++It)
				{
					TArray<UStaticMeshComponent*> Own;
					It->GetComponents(Own);
					Parts.Append(Own);
				}
				const FVector Near = To;
				for (const UStaticMeshComponent* Part : Parts)
				{
					const FString Name = Part->GetStaticMesh() ? Part->GetStaticMesh()->GetName() : FString();
					const double Gap = FVector::Dist2D(Part->Bounds.Origin, Near);
					if (Part->IsVisible() && !Part->bHiddenInGame && Gap < Best && (bBat ? Name.Contains(TEXT("helmet")) : Name.EndsWith(TEXT("_cap"))))
					{
						Best = Gap;
						To = Part->Bounds.Origin - FVector(0, 0, bBat ? -5 : -1);
						const FVector Front = Part->GetComponentTransform().TransformVectorNoScale(FVector(0, 1, 0)).GetSafeNormal2D();
						From = To + Front.RotateAngleAxis(Turn % 2 ? Tilt : -Tilt, FVector(0, 0, 1)) * 250.0 + FVector(0, 0, 50);
					}
				}
				Fov = 9.5;
			}
		}
		if (static const bool bRaw = FString(FCommandLine::Get()).Contains(TEXT("KbuRaw=")) && !FString(FCommandLine::Get()).Contains(TEXT("KbuRaw=3")); bRaw) // T자 자세 확인: 멀리서 똑바로
		{
			From = To + Home * 650.0;
			Fov = 32.0;
		}
	}
	static const int32 Focus = [] { int32 N = 0; FParse::Value(FCommandLine::Get(), TEXT("KbuAct="), N); return N; }(); // 화면 확인용
	for (int32 I = 0; Stage && Focus > 0 && I < 13; ++I)
	{
		const FKbuView& V = Stage->View();
		const FKbuPawnView& P = I < 9 ? V.Fielders[I] : I == 9 ? V.Batter : V.Runners[I - 10];
		if (static_cast<int32>(P.Act) == Focus)
		{
			const FVector At = KbuToUe(P.Pos.X, P.Pos.Y, 70.0);
			const FVector Ahead = (KbuToUe(P.Toward.X, P.Toward.Y, 70.0) - At).GetSafeNormal();
			Shot = 100;
			To = At;
			From = At + FVector(Ahead.Y, -Ahead.X, 0.0) * 430.0 + Ahead * 250.0 + FVector(0.0, 0.0, 90.0);
			Fov = 55.0;
		}
	}
	auto* View = Lens->GetCameraComponent();
	static const bool bOrbit = FParse::Param(FCommandLine::Get(), TEXT("KbuOrbit14"));
	static const int32 Angle15 = [] { int32 N = -1; FParse::Value(FCommandLine::Get(), TEXT("KbuAngle15="), N); return N; }();
	if ((bOrbit || Angle15 >= 0) && Stage && Who == 1)
	{
		const FVector2D Mark = Stage->View().Fielders[0].Pos;
		const FVector Base = KbuToUe(Mark.X, Mark.Y, 97.0);
		const FVector TowardPlate = (-Base).GetSafeNormal2D();
		To = Base + TowardPlate * 62.0;
		From = To + (-TowardPlate).RotateAngleAxis(Angle15 >= 0 ? double(Angle15) : 45.0 * double(GFrameCounter % 8), FVector::UpVector) * 1450.0 + FVector(0,0,124.0);
		Fov = 19.4;
	}
	const FRotator Aim = (To - From).Rotation();
	static const bool bHandView = FString(FCommandLine::Get()).Contains(TEXT("KbuHand="));
	const bool bCut = Shot != LastShot || bHandView || bOrbit || Angle15 >= 0;
	LastShot = Shot;
	Lens->SetActorLocationAndRotation(From, bCut || Shot == 6 || Shot == 7 ? Aim : FMath::RInterpTo(Lens->GetActorRotation(), Aim, DeltaTime, 5.0f));
	View->SetFieldOfView(bCut ? Fov : FMath::FInterpTo(View->FieldOfView, Fov, DeltaTime, 4.0f));
}
