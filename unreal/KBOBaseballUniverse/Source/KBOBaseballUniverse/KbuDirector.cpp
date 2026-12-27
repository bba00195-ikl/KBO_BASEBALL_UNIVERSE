#include "KbuDirector.h"

#include "Animation/AnimSingleNodeInstance.h"
#include "Animation/BlendSpace.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/DirectionalLightComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Camera/CameraComponent.h"
#include "Components/SkyAtmosphereComponent.h"
#include "Components/SkyLightComponent.h"
#include "GameFramework/PlayerController.h"
#include "Components/StaticMeshComponent.h"
#include "Components/VolumetricCloudComponent.h"
#include "Components/WidgetComponent.h"
#include "Styling/CoreStyle.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/Text/STextBlock.h"
#include "Engine/GameInstance.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/StaticMesh.h"
#include "Kismet/GameplayStatics.h"
#include "KbuEffects.h"
#include "KbuSession.h"
#include "KbuSound.h"
#include "KbuStadium.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "UObject/ConstructorHelpers.h"
#include "UnrealClient.h"

DEFINE_LOG_CATEGORY_STATIC(LogKbuDirector, Log, All);

namespace
{
constexpr double PlayerHeight = 183.0;

struct BoxScoreLine
{
	int32 Inning;
	int32 Away;
	int32 Home;
	explicit BoxScoreLine(const FKbuBoard& B) : Inning(B.Inning), Away(B.Score[0]), Home(B.Score[1]) {}
};

FLinearColor TeamColor(const kbu::data::LoadedPack& Pack, kbu::TeamId Team)
{
	const auto* Kit = Pack.appearance.FindKit(Pack.GetTeam(Team).sourceId);
	const uint32 Rgb = Kit != nullptr ? Kit->primary : 0x1F3A5F;
	return FLinearColor(FColor((Rgb >> 16) & 0xFF, (Rgb >> 8) & 0xFF, Rgb & 0xFF));
}
} // namespace

AKbuDirector::AKbuDirector()
{
	PrimaryActorTick.bCanEverTick = true;
	Sound = CreateDefaultSubobject<UKbuSound>(TEXT("Sound"));
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));

	static ConstructorHelpers::FObjectFinder<UStaticMesh> CylinderMesh(TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
	static ConstructorHelpers::FObjectFinder<UStaticMesh> SphereMesh(TEXT("/Engine/BasicShapes/Sphere.Sphere"));
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> Basic(TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));
	static ConstructorHelpers::FObjectFinder<UStaticMesh> CubeMesh(TEXT("/Engine/BasicShapes/Cube.Cube"));
	Cube = CubeMesh.Object;
	Cylinder = CylinderMesh.Object;
	Sphere = SphereMesh.Object;
	Material = Basic.Object;

	Flood = CreateDefaultSubobject<UDirectionalLightComponent>(TEXT("Flood"));
	Flood->SetupAttachment(RootComponent);
	Flood->SetRelativeRotation(FRotator(-68.0, 60.0, 0.0));
	Flood->SetLightColor(FLinearColor(0.93f, 0.97f, 1.0f));
	Flood->SetSpecularScale(0.15f);
	Flood->SetIntensity(0.0f);
	Flood->ForwardShadingPriority = -1;
	Flood->SetAtmosphereSunLight(false); // 켜 두면 엔진이 가장 밝은 방향광을 해로 골라 밤하늘이 낮이 된다
	Sun = CreateDefaultSubobject<UDirectionalLightComponent>(TEXT("Sun"));
	Sun->SetupAttachment(RootComponent);
	Sun->SetLightColor(FLinearColor(1.0f, 0.975f, 0.94f));
	Sun->SetLightSourceAngle(0.6f);
	Sun->SetShadowAmount(0.82f);
	Sun->SetSpecularScale(0.7f);
	Sun->bAtmosphereSunLight = true;
	Sun->LightingChannels.bChannel1 = true; // 1번 채널은 구장 밖 (밤에는 조명탑 빛이 닿지 않는다)
	// 하늘빛만으로는 그늘이 너무 어두워 그림자 없는 약한 빛을 양쪽에서 더한다
	for (const double Yaw : {0.0, 180.0})
	{
		auto* Fill = CreateDefaultSubobject<UDirectionalLightComponent>(Yaw == 0.0 ? TEXT("FillFront") : TEXT("FillBack"));
		Fills.Add(Fill);
		Fill->SetupAttachment(RootComponent);
		Fill->SetRelativeRotation(FRotator(-25.0, Yaw, 0.0));
		Fill->SetIntensity(1.6f);
		Fill->SetCastShadows(false);
		Fill->SetSpecularScale(0.0f); // 잔디가 번들거리지 않게
		Fill->ForwardShadingPriority = -1;
		Fill->SetAtmosphereSunLight(false);
	}
	Air = CreateDefaultSubobject<USkyAtmosphereComponent>(TEXT("Atmosphere"));
	Air->SetupAttachment(RootComponent);
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> CloudLook(TEXT("/Engine/EngineSky/VolumetricClouds/m_SimpleVolumetricCloud_Inst.m_SimpleVolumetricCloud_Inst"));
	auto* Cloud = CreateDefaultSubobject<UVolumetricCloudComponent>(TEXT("Cloud"));
	Cloud->SetupAttachment(RootComponent);
	Cloud->SetMaterial(CloudLook.Object);
	Effects = CreateDefaultSubobject<UKbuEffects>(TEXT("Effects"));
	Effects->SetupAttachment(RootComponent);
	auto* Sky = CreateDefaultSubobject<USkyLightComponent>(TEXT("Sky"));
	Sky->SetupAttachment(RootComponent);
	Sky->bRealTimeCapture = true;
	Sky->SetIntensity(2.8f);
}

// 사람 모형의 기본 자세에서 왼손의 실제 손목 (메시 좌표 cm). 글러브 모형의 기준점도 여기다 (tools/human/glove.py)
static const FVector HumanWrist(40.75, 8.83, 94.98);

void AKbuDirector::BeginPlay()
{
	Super::BeginPlay();
	// 마네킹은 엔진 템플릿에서 build.ps1 이 복사한다 (저장소에는 넣지 않는다)
	// 사람 모형은 마네킹 뼈대(SK_Mannequin)를 그대로 써서 같은 애니메이션이 돈다
	Body = LoadObject<USkeletalMesh>(nullptr, TEXT("/Game/Characters/KbuHuman/SKM_KbuHuman.SKM_KbuHuman"), nullptr, LOAD_NoWarn | LOAD_Quiet);
	bHuman = Body != nullptr;
	if (!Body)
	{
		Body = LoadObject<USkeletalMesh>(nullptr, TEXT("/Game/Characters/Mannequins/Meshes/SKM_Manny_Simple.SKM_Manny_Simple"), nullptr, LOAD_NoWarn | LOAD_Quiet);
	}
	Moves = LoadObject<UBlendSpace>(nullptr, TEXT("/Game/Characters/Mannequins/Anims/Unarmed/BS_Idle_Walk_Run.BS_Idle_Walk_Run"), nullptr, LOAD_NoWarn | LOAD_Quiet);

	auto Solid = [this](UStaticMesh* Mesh, USceneComponent* Parent, FName Socket, const FVector& Scale, const FLinearColor& Color)
	{
		auto* Out = NewObject<UStaticMeshComponent>(this);
		Out->SetStaticMesh(Mesh);
		Out->SetMobility(EComponentMobility::Movable);
		Out->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Out->SetupAttachment(Parent, Socket);
		Out->SetRelativeScale3D(Scale);
		auto* Dynamic = UMaterialInstanceDynamic::Create(Material, this);
		Dynamic->SetVectorParameterValue(TEXT("Color"), Color);
		Out->SetMaterial(0, Dynamic);
		Out->RegisterComponent();
		return Out;
	};
	for (int32 I = 0; I < 13; ++I)
	{
		if (!Body)
		{
			Pawns.Add(Solid(Cylinder, RootComponent, NAME_None, FVector(0.5, 0.5, PlayerHeight / 100.0), FLinearColor::White));
			continue;
		}
		auto* Pawn = NewObject<USkeletalMeshComponent>(this);
		Pawn->SetSkeletalMesh(Body);
		Pawn->SetMobility(EComponentMobility::Movable);
		Pawn->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Pawn->SetupAttachment(RootComponent);
		Pawn->RegisterComponent();
		if (Moves)
		{
			Pawn->SetAnimInstanceClass(UKbuAnim::StaticClass());
			if (auto* Anim = Cast<UKbuAnim>(Pawn->GetAnimInstance()))
			{
				Anim->SetAnimationAsset(Moves, true);
				Anim->SetPlaying(true);
				Anim->SetPosition(0.07f * I, false); // 모두 똑같이 움직이지 않게
			}
		}
		Pawns.Add(Pawn);
		// 뼈의 기본 자세를 기준으로, 선수 좌표(+Y 앞, +Z 위, +X 왼쪽)에 적은 자리에 장비를 붙인다
		const FReferenceSkeleton& Bones = Body->GetRefSkeleton();
		auto Rest = [&Bones](const TCHAR* Name)
		{
			FTransform At = FTransform::Identity;
			for (int32 Bone = Bones.FindBoneIndex(Name); Bone != INDEX_NONE; Bone = Bones.GetParentIndex(Bone))
			{
				At = At * Bones.GetRefBonePose()[Bone];
			}
			return At;
		};
		if (bHuman) // 사람 모형의 실제 손 자리 (tools/human/glove.py 가 몸 메시에서 잰 값, 메시 좌표 cm). 왼손을 좌우로 뒤집으면 오른손
		{
			if (auto* Anim = Cast<UKbuAnim>(Pawn->GetAnimInstance()))
			{
				const FVector Wrist = HumanWrist, Finger(0.396, 0.204, -0.895), Palm(-0.898, -0.115, -0.424);
				for (int32 Side = 0; Side < 2; ++Side) // 0 오른손, 1 왼손
				{
					const FVector Flip(Side == 1 ? 1.0 : -1.0, 1.0, 1.0);
					const FTransform Lower = Rest(Side == 1 ? TEXT("lowerarm_l") : TEXT("lowerarm_r"));
					const FTransform Hand = Rest(Side == 1 ? TEXT("hand_l") : TEXT("hand_r"));
					Anim->Grip.WristInLower[Side] = Lower.InverseTransformPosition(Wrist * Flip);
					Anim->Grip.WristInHand[Side] = Hand.InverseTransformPosition(Wrist * Flip);
					Anim->Grip.CenterInHand[Side] = Hand.InverseTransformPosition((Wrist + Finger * 8.0) * Flip);
					Anim->Grip.FingerInHand[Side] = Hand.InverseTransformVectorNoScale(Finger * Flip).GetSafeNormal();
					Anim->Grip.PalmInHand[Side] = Hand.InverseTransformVectorNoScale(Palm * Flip).GetSafeNormal();
				}
				Anim->Grip.bValid = true;
			}
		}
		auto Wear = [&](UStaticMesh* Mesh, const TCHAR* Bone, const FVector& Offset, const FVector& Size, const FLinearColor& Color, bool bTeam = false, const FRotator& Turn = FRotator::ZeroRotator)
		{
			const FTransform At = Rest(Bone);
			auto* Out = Solid(Mesh, Pawn, Bone, FVector::OneVector, Color);
			Out->SetRelativeTransform(FTransform(Turn, At.GetLocation() + Offset, Size).GetRelativeTransform(At));
			if (bTeam)
			{
				Dyed.Add(Out);
				DyedPawn.Add(I);
			}
			return Out;
		};
		const FLinearColor Black(0.012f, 0.012f, 0.014f);
		const bool bHelmet = I == 1 || I >= 9;
		// 사람 모형 머리: 정수리 180.5cm, 머리뼈 가운데가 head 뼈보다 3cm 앞, 폭 ±8.3cm·앞뒤 ±10.3cm, 귀는 ±9.8cm
		if (bHuman)
		{
			Wear(Sphere, TEXT("head"), bHelmet ? FVector(0, 2.9, 11.6) : FVector(0, 2.9, 12.4), bHelmet ? FVector(0.21, 0.25, 0.16) : FVector(0.20, 0.24, 0.14), FLinearColor::White, true);
		}
		else
		{
			Wear(Sphere, TEXT("head"), FVector(0, 1.5, 12), bHelmet ? FVector(0.27, 0.285, 0.25) : FVector(0.25, 0.25, 0.21), FLinearColor::White, true);
		}
		if (I != 1)
		{
			Wear(Cylinder, TEXT("head"), bHuman ? FVector(0, 15.5, 10.0) : FVector(0, 16, 9.5), bHuman ? FVector(0.17, 0.17, 0.012) : FVector(0.18, 0.18, 0.015), FLinearColor::White, true, FRotator(0.0, 0.0, -8.0)); // 챙
		}
		if (I >= 9) // 타자·주자 헬멧의 귀 덮개: 헬멧 껍질에 붙여 납작하게
		{
			for (const double Side : {1.0, -1.0})
			{
				Wear(Sphere, TEXT("head"), bHuman ? FVector(9.3 * Side, 4.0, 5.0) : FVector(11.0 * Side, 0, 3), bHuman ? FVector(0.035, 0.13, 0.13) : FVector(0.05, 0.13, 0.15), FLinearColor::White, true);
			}
		}
		if (I == 1) // 포수 장비: 마스크, 가슴 보호대, 정강이 보호대
		{
			const double Face = bHuman ? 3.5 : 0.0; // 사람 얼굴은 마네킹보다 앞으로 나와 있다
			Wear(Sphere, TEXT("head"), FVector(0, 11 + Face, 2), FVector(0.21, 0.10, 0.25), Black);
			for (const double Z : {-4.0, 1.0, 6.0})
			{
				Wear(Cube, TEXT("head"), FVector(0, 16.5 + Face, Z), FVector(0.16, 0.012, 0.012), FLinearColor(0.5f, 0.5f, 0.52f));
			}
			Wear(Sphere, TEXT("spine_04"), FVector(0, 9, -3), FVector(0.37, 0.14, 0.50), FLinearColor::White, true);
			for (const TCHAR* Leg : {TEXT("calf_r"), TEXT("calf_l")})
			{
				Wear(Sphere, Leg, FVector(0, 5, 1), FVector(0.14, 0.12, 0.16), FLinearColor::White, true);
				Wear(Cylinder, Leg, FVector(0, 4, -19), FVector(0.125, 0.11, 0.34), FLinearColor::White, true);
			}
		}
		if (bHuman) // 허리띠: 윗옷과 바지가 만나는 100cm 높이, 허리 둘레(±19.6cm·±14.3cm)보다 조금 크게
		{
			Wear(Cylinder, TEXT("pelvis"), FVector(0, 0.3, 4.1), FVector(0.404, 0.298, 0.045), Black);
		}
		else
		{
			Wear(Cylinder, TEXT("pelvis"), FVector(0, 1, 5), FVector(0.335, 0.235, 0.04), Black); // 허리띠
		}
		for (const TCHAR* Foot : {TEXT("foot_r"), TEXT("foot_l")})
		{
			if (bHuman) // 사람 모형은 신발까지 있다
			{
				break;
			}
			Wear(Sphere, Foot, FVector(0, 7, -5), FVector(0.12, 0.30, 0.11), Black);
		}
		if (I < 9)
		{
			// 포지션별 글러브: 투수, 포수 미트, 1루수 미트, 내야(2·3루·유격), 외야
			static const TCHAR* const Kind[9] = {TEXT("Pitcher"), TEXT("Catcher"), TEXT("First"), TEXT("Infield"), TEXT("Infield"), TEXT("Infield"), TEXT("Outfield"), TEXT("Outfield"), TEXT("Outfield")};
			UStaticMesh* Glove = bHuman ? LoadObject<UStaticMesh>(nullptr, *FString::Printf(TEXT("/Game/Characters/KbuGlove/SM_Glove%s.SM_Glove%s"), Kind[I], Kind[I]), nullptr, LOAD_NoWarn | LOAD_Quiet) : nullptr;
			if (Glove)
			{
				bGloveMesh = true;
				HandRest[0] = Rest(TEXT("hand_l"));
				HandRest[1] = Rest(TEXT("hand_r"));
				auto* Out = Solid(Glove, Pawn, TEXT("hand_l"), FVector::OneVector, FLinearColor::White);
				Out->SetMaterial(0, nullptr); // 글러브 모형의 가죽 그림 재질을 그대로 쓴다
				Out->SetRelativeTransform(FTransform(HumanWrist).GetRelativeTransform(HandRest[0]));
				Gloves.Add(Out);
				GloveLeftHand.Add(Glove);
				GloveRightHand.Add(LoadObject<UStaticMesh>(nullptr, *FString::Printf(TEXT("/Game/Characters/KbuGlove/SM_Glove%sL.SM_Glove%sL"), Kind[I], Kind[I]), nullptr, LOAD_NoWarn | LOAD_Quiet));
			}
			else
			{
				GloveLeftHand.Add(nullptr);
				GloveRightHand.Add(nullptr);
				Gloves.Add(Solid(Sphere, Pawn, TEXT("hand_l"), FVector(0.26, 0.11, 0.24), FLinearColor(0.20f, 0.085f, 0.03f)));
			}
		}
		// 등 한가운데, 뒤(-Y)를 보게. 한글은 TextRender 로 못 써서 위젯으로 그린다
		auto* Label = NewObject<UWidgetComponent>(this);
		Label->SetDrawSize(FVector2D(220.0, 250.0));
		Label->SetBlendMode(EWidgetBlendMode::Masked);
		Label->SetBackgroundColor(FLinearColor::Transparent);
		Label->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Label->SetWindowFocusable(false);
		Label->SetManuallyRedraw(true);
		Label->SetRedrawTime(0.2f);
		Label->SetCastShadow(false);
		Label->SetupAttachment(Pawn, TEXT("spine_04"));
		// 사람 모형의 등은 어깨뼈(높이 139cm)에서 13.4cm, 허리 쪽(118cm)에서 10.3cm 나와 있다. 그 기울기로 눕히고, 몸을 굽혀도 옷에 묻히지 않게 2cm 남짓 띄운다
		Label->SetRelativeTransform(FTransform(FRotator(bHuman ? -7.0 : 0.0, -90.0, 0.0), FVector(0.0, bHuman ? -13.7 : -17.0, bHuman ? 125.0 : 123.0), FVector(0.18)).GetRelativeTransform(Rest(TEXT("spine_04"))));
		Label->RegisterComponent();
		auto Name = SNew(STextBlock).Font(FCoreStyle::GetDefaultFontStyle("Bold", 40)).Justification(ETextJustify::Center);
		auto Number = SNew(STextBlock).Font(FCoreStyle::GetDefaultFontStyle("Bold", 96)).Justification(ETextJustify::Center);
		Label->SetSlateWidget(SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)[Name]
			+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(0, -16, 0, 0)[Number]);
		Labels.Add(Label);
		NameTexts.Add(Name);
		NumberTexts.Add(Number);
	}	for (int32 I = 0; I < 4 && Body && Moves; ++I)
	{
		auto* Judge = NewObject<USkeletalMeshComponent>(this);
		Judge->SetSkeletalMesh(Body);
		Judge->SetMobility(EComponentMobility::Movable);
		Judge->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Judge->SetupAttachment(RootComponent);
		Judge->RegisterComponent();
		Judge->SetAnimInstanceClass(UKbuAnim::StaticClass());
		if (auto* Anim = Cast<UKbuAnim>(Judge->GetAnimInstance()))
		{
			Anim->SetAnimationAsset(Moves, true);
			Anim->SetPlaying(true);
			Anim->SetPosition(0.31f * I, false);
		}
		const TArray<FName> Slots = Judge->GetMaterialSlotNames();
		for (int32 M = 0; M < Judge->GetNumMaterials(); ++M)
		{
			const FString Slot = Slots.IsValidIndex(M) ? Slots[M].ToString() : FString();
			if (bHuman && Slot != TEXT("M_Jersey") && Slot != TEXT("M_Pants") && Slot != TEXT("M_Socks"))
			{
				continue; // 피부·머리·눈·신발은 그대로
			}
			auto* Dynamic = Judge->CreateDynamicMaterialInstance(M, Judge->GetMaterial(M));
			if (!Dynamic)
			{
				continue;
			}
			const FLinearColor Ink = Slot == TEXT("M_Pants") ? FLinearColor(0.16f, 0.16f, 0.17f) : FLinearColor(0.012f, 0.014f, 0.02f); // 심판: 남색 윗옷, 회색 바지
			Dynamic->SetVectorParameterValue(TEXT("Paint Tint"), Ink);
			Dynamic->SetVectorParameterValue(TEXT("Color"), Ink);
		}
		const FLinearColor Navy(0.01f, 0.01f, 0.015f);
		if (bHuman) // 사람 머리에 맞춘 모자와 챙 (선수 모자와 같은 자리)
		{
			const FReferenceSkeleton& Bones = Body->GetRefSkeleton();
			FTransform Head = FTransform::Identity;
			for (int32 Bone = Bones.FindBoneIndex(TEXT("head")); Bone != INDEX_NONE; Bone = Bones.GetParentIndex(Bone))
			{
				Head = Head * Bones.GetRefBonePose()[Bone];
			}
			auto* Cap = Solid(Sphere, Judge, TEXT("head"), FVector::OneVector, Navy);
			Cap->SetRelativeTransform(FTransform(FRotator::ZeroRotator, Head.GetLocation() + FVector(0, 2.9, 12.4), FVector(0.20, 0.24, 0.14)).GetRelativeTransform(Head));
			auto* Brim = Solid(Cylinder, Judge, TEXT("head"), FVector::OneVector, Navy);
			Brim->SetRelativeTransform(FTransform(FRotator(0.0, 0.0, -8.0), Head.GetLocation() + FVector(0, 15.5, 10.0), FVector(0.17, 0.17, 0.012)).GetRelativeTransform(Head));
		}
		else
		{
			auto* Cap = Solid(Sphere, Judge, TEXT("head"), FVector(0.25, 0.25, 0.21), Navy);
			Cap->SetRelativeLocation(FVector(12.0, 1.0, 0.0));
		}
		Judge->SetVisibility(false, true);
		Umpires.Add(Judge);
	}
	Ball = Solid(Sphere, RootComponent, NAME_None, FVector(0.11), FLinearColor(0.95f, 0.95f, 0.95f)); // 실제 지름 7.3cm 의 1.5배
	if (Body)
	{
		Bat = Solid(Cylinder, Pawns[9], NAME_None, FVector(0.06, 0.06, 0.86), FLinearColor(0.45f, 0.26f, 0.10f));
	}

	TopSpeed = Moves ? Moves->GetBlendParameter(1).Max : 1.0;
	if (Moves) // 자세가 속도보다 늦게 따라오면 멈춘 뒤에도 발이 움직인다
	{
		Moves->InterpolationParam[0].InterpolationTime = 0.0f;
		Moves->InterpolationParam[1].InterpolationTime = 0.0f;
		Moves->TargetWeightInterpolationSpeedPerSec = 0.0f;
	}
	UE_LOG(LogKbuDirector, Display, TEXT("달리기 동작의 최고 속도 %.0fcm/s"), TopSpeed);
	Effects->Setup(Cube, Material);
	const TCHAR* Cmd = FCommandLine::Get();
	FString Times;
	FParse::Value(Cmd, TEXT("KbuShotDir="), ShotDir);
	if (FParse::Value(Cmd, TEXT("KbuShots="), Times, false))
	{
		TArray<FString> Parts;
		Times.ParseIntoArray(Parts, TEXT(","));
		for (const FString& P : Parts)
		{
			Shots.Add(FCString::Atof(*P));
		}
	}
	FParse::Value(Cmd, TEXT("KbuBot="), BotGames);
	FParse::Value(Cmd, TEXT("KbuFeet="), FeetLeft);
	auto* Session = GetGameInstance()->GetSubsystem<UKbuSession>();
	if (Shots.IsEmpty())
	{
		Session->ApplyQuality(); // 화면 확인(소프트웨어 렌더러) 때는 건드리지 않는다
	}
	uint64 Seed = FPlatformTime::Cycles64() % 1000000 + 1;
	uint32 Away = 0;
	uint32 Home = 1;
	int32 Number = 0;
	FParse::Value(Cmd, TEXT("KbuSeed="), Seed);
	FParse::Value(Cmd, TEXT("KbuNight="), Session->FriendlyTime);
	if (FParse::Value(Cmd, TEXT("KbuAway="), Away))
	{
		int32 Side = 2;
		FParse::Value(Cmd, TEXT("KbuHome="), Home);
		FParse::Value(Cmd, TEXT("KbuSide="), Side);
		if (Session->StartFriendly(kbu::TeamId(Away), kbu::TeamId(Home), Side, Seed))
		{
			Session->EndIntro(); // 명령줄로 연 경기는 바로 시작한다
			if (FParse::Value(Cmd, TEXT("KbuShotPlay="), Number))
			{
				const FKbuReplay& Replay = Session->Match()->Replay();
				bool bWas = false;
				for (int32 I = 0; I < 2000000 && Number > 0 && !Session->Match()->Done(); ++I)
				{
					if (Replay.CaughtUp())
					{
						FPlatformProcess::Sleep(0.001f); // 코어가 따라올 시간
					}
					Session->Match()->Tick(1.0 / 60.0);
					const bool bPlay = Replay.PlayRunning();
					Number -= bPlay && !bWas ? 1 : 0;
					bWas = bPlay;
				}
			}
			FString Moment;
			if (FParse::Value(Cmd, TEXT("KbuMoment="), Moment)) // homer, homer2(홈 팀), break
			{
				for (int32 I = 0; I < 2000000 && !Session->Match()->Done(); ++I)
				{
					const FKbuReplay& Replay = Session->Match()->Replay();
					if (Replay.CaughtUp())
					{
						FPlatformProcess::Sleep(0.001f);
					}
					Session->Match()->Tick(1.0 / 60.0);
					const auto* Play = Replay.Play();
					const double Pitch = Replay.PitchClock();
					if (Moment == TEXT("side") || Moment == TEXT("over") || Moment == TEXT("bunt") || Moment == TEXT("strike") || Moment == TEXT("k") || Moment == TEXT("out"))
					{
						const auto Arm = Replay.Board().Pitcher.IsValid() ? kbu::domain::MakePlayerLook(Session->Match()->Pack().GetPlayer(Replay.Board().Pitcher), Session->Match()->Pack().appearance).armAngleDeg : 0.0;
						const bool bStrike = Replay.Call() == kbu::match::PitchCall::CalledStrike || Replay.Call() == kbu::match::PitchCall::SwingingStrike;
						const bool bRelease = Pitch > -0.06 && Pitch < 0.0;
						const bool bOut = Play && std::any_of(Play->runners.begin(), Play->runners.end(), [&](const auto& R) { return R.out && R.to == 1 && !Play->caught && Replay.SceneClock() > R.arriveSec + 0.4; });
						if ((Moment == TEXT("side") && bRelease && Arm < 20.0) || (Moment == TEXT("over") && bRelease && Arm > 58.0) || (Moment == TEXT("bunt") && Replay.Bunting() && Pitch > 0.2 && Pitch < 0.4) ||
							(Moment == TEXT("strike") && bStrike && Replay.Board().Strikes < 2 && Replay.PlateClock() > 0.7) || (Moment == TEXT("k") && bStrike && Replay.Board().Strikes == 2 && Replay.PlateClock() > 0.9) || (Moment == TEXT("out") && bOut))
						{
							break;
						}
						continue;
					}
					if (Moment == TEXT("break") ? Replay.InningBreak() && Replay.Board().Inning > 1 : Play && Play->homeRun && Replay.SceneClock() > Replay.BallEndSec() - 1.0 && (Moment == TEXT("homer") || Replay.Board().BattingTeam() == 1))
					{
						break;
					}
				}
			}
			if (FParse::Value(Cmd, TEXT("KbuAct="), Number)) // 그 동작이 나오는 순간까지 건너뛴다
			{
				float At = 0.0f;
				FParse::Value(Cmd, TEXT("KbuActAt="), At);
				bool bFound = false;
				for (int32 I = 0; I < 2000000 && !bFound && !Session->Match()->Done(); ++I)
				{
					if (Session->Match()->Replay().CaughtUp())
					{
						FPlatformProcess::Sleep(0.001f);
					}
					Session->Match()->Tick(1.0 / 60.0);
					const FKbuView& V = Session->Match()->Replay().View();
					for (int32 K = 0; K < 13; ++K)
					{
						const FKbuPawnView& P = K < 9 ? V.Fielders[K] : K == 9 ? V.Batter : V.Runners[K - 10];
						bFound = bFound || (static_cast<int32>(P.Act) == Number && P.ActClock >= At);
					}
				}
			}
			FParse::Value(Cmd, TEXT("KbuSpeed="), Session->Speed);
			if (FParse::Param(Cmd, TEXT("KbuClip"))) // 직전 타석 다시보기
			{
				Session->PlayClip(Session->Match()->LastPlayPitch(), TEXT("직전 타석"));
			}
		}
		else
		{
			UE_LOG(LogKbuDirector, Error, TEXT("%s"), *Session->Message);
		}
	}
	else if (FString Name; (FParse::Value(Cmd, TEXT("KbuSave="), Name) && Session->OpenFranchise(Name)) || (FParse::Value(Cmd, TEXT("KbuClub="), Number) && Session->NewFranchise(kbu::TeamId(static_cast<uint32>(Number)), Seed)))
	{
		if (FParse::Value(Cmd, TEXT("KbuDays="), Weeks) && Weeks > 0)
		{
			Session->LiveMode = 2;
			Session->Franchise()->Live = EKbuLive::Auto;
		}
		else if (FParse::Param(Cmd, TEXT("KbuWatch")))
		{
			Session->Franchise()->Live = EKbuLive::Watch;
			Session->Advance(EKbuAdvance::NextGame);
		}
	}
	else if (FParse::Value(Cmd, TEXT("KbuScreen="), Number))
	{
		Session->Go(static_cast<EKbuScreen>(Number));
	}
}

void AKbuDirector::EndPlay(const EEndPlayReason::Type Reason)
{
	Current.Reset();
	Super::EndPlay(Reason);
}

void AKbuDirector::TakeShots(float DeltaSeconds)
{
	const auto Club = GetGameInstance()->GetSubsystem<UKbuSession>()->Franchise();
	Clock += Weeks > 0 || BotGames > 0 || (Club && Club->Advancing() && !Current) ? 0.0f : DeltaSeconds; // 시즌 진행이 끝난 뒤부터 잰다
	if (ShotsTaken < Shots.Num() && Clock >= Shots[ShotsTaken])
	{
		FScreenshotRequest::RequestScreenshot(ShotDir / FString::Printf(TEXT("shot_%02d.png"), ShotsTaken + 1), true, false);
		++ShotsTaken;
	}
	else if (!Shots.IsEmpty() && ShotsTaken == Shots.Num() && Clock > Shots.Last() + 1.0f)
	{
		FPlatformMisc::RequestExit(false);
	}
}

// 두 발 중 느린 쪽이 디딘 발이다. 디딘 발은 땅에서 멈춰 있어야 한다
void AKbuDirector::MeasureFeet(float DeltaSeconds)
{
	if (FeetLeft <= 0.0 || DeltaSeconds <= 0.0f)
	{
		return;
	}
	const FKbuView& View = Stage().View();
	for (int32 I = 0; I < 13; ++I)
	{
		auto* Mesh = Cast<USkeletalMeshComponent>(Pawns[I]);
		const FKbuPawnView& P = I < 9 ? View.Fielders[I] : I == 9 ? View.Batter : View.Runners[I - 10];
		FFeet& F = Feet[I];
		if (!Mesh || !P.bVisible || FMath::Abs(Motions[I].Pose.Tilt) > 1.0 || P.Act == EKbuAct::Jump)
		{
			F.bReady = false;
			continue;
		}
		Mesh->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones;
		const FVector Now[2] = {Mesh->GetBoneLocation(TEXT("ball_r")), Mesh->GetBoneLocation(TEXT("ball_l"))};
		double Slip = 1e9;
		for (int32 K = 0; K < 2; ++K)
		{
			if (Now[K].Z < 5.0 && F.Last[K].Z < 5.0) // 땅에 닿아 있는 발만
			{
				Slip = FMath::Min(Slip, FVector::Dist2D(Now[K], F.Last[K]) / DeltaSeconds);
			}
			F.Last[K] = Now[K];
		}
		if (F.bReady && Slip < 2000.0) // 이닝 교대처럼 한 번에 옮겨진 때는 뺀다
		{
			const double V = Motions[I].Speed;
			const int32 Bin = V < 20.0 ? 0 : V < 150.0 ? 1 : V < 350.0 ? 2 : V < 600.0 ? 3 : 4;
			SlipSum[Bin] += Slip * DeltaSeconds;
			SlipTime[Bin] += DeltaSeconds;
		}
		F.bReady = true;
	}
	FeetLeft -= DeltaSeconds;
	if (FeetLeft <= 0.0)
	{
		const TCHAR* Names[] = {TEXT("서 있음"), TEXT("~1.5m/s"), TEXT("~3.5m/s"), TEXT("~6m/s"), TEXT("6m/s~")};
		for (int32 B = 0; B < 5; ++B)
		{
			UE_LOG(LogKbuDirector, Display, TEXT("발 미끄러짐 %s: 평균 %.0fcm/s (%.0f초)"), Names[B], SlipSum[B] / FMath::Max(SlipTime[B], 0.001), SlipTime[B]);
		}
		FPlatformMisc::RequestExit(false);
	}
}

// 사람 대신 단추를 누른다: 투구·타격·작전은 AI 추천(R), 경기가 끝나면 나가서 다음 경기로
void AKbuDirector::RunBot()
{
	auto* Session = GetGameInstance()->GetSubsystem<UKbuSession>();
	if (BotGames <= 0 || (Session->Franchise() && Session->Franchise()->Advancing() && !Session->Match()))
	{
		return;
	}
	const auto Match = Session->Match();
	if (!Match)
	{
		if (Session->Franchise())
		{
			Session->Franchise()->Live = EKbuLive::Play;
			Session->Advance(EKbuAdvance::NextGame);
		}
		else
		{
			UE_LOG(LogKbuDirector, Error, TEXT("점검할 경기가 없음: %s"), *Session->Message);
			FPlatformMisc::RequestExitWithStatus(false, 1);
			BotGames = 0;
		}
		return;
	}
	if (Session->Introducing())
	{
		Session->EndIntro();
	}
	if (Match->Done())
	{
		const BoxScoreLine Line(Match->Replay().Board());
		UE_LOG(LogKbuDirector, Display, TEXT("점검 경기 끝: %d회, %d:%d, 어긋남 %d, 투구 %d, 타격 %d"), Line.Inning, Line.Away, Line.Home, Match->Replay().Mismatches().Num(),
			Session->Input() ? Session->Input()->Submitted(kbu::match::RequestKind::Pitch) : 0, Session->Input() ? Session->Input()->Submitted(kbu::match::RequestKind::Swing) : 0);
		int32 Bad = 0;
		const auto Moments = Match->Highlights();
		for (const FKbuHighlight& H : Moments) // 하이라이트가 모두 끝까지 다시 재생되는지
		{
			const auto Clip = Match->MakeClip(H.PitchSeq);
			for (int32 I = 0; Clip && I < 100000 && !Clip->CaughtUp(); ++I)
			{
				Clip->Advance(0.1);
			}
			Bad += !Clip || !Clip->CaughtUp() || !Clip->Mismatches().IsEmpty() ? 1 : 0;
		}
		UE_LOG(LogKbuDirector, Display, TEXT("다시보기 점검: 하이라이트 %d개, 실패 %d"), Moments.Num(), Bad);
		if (--BotGames > 0 || Shots.IsEmpty())
		{
			Session->LeaveMatch();
		}
		if (BotGames == 0 && Shots.IsEmpty())
		{
			FPlatformMisc::RequestExit(false);
		}
		return;
	}
	if (const auto Hands = Session->Input(); Hands && !Hands->Prompt().Title.IsEmpty())
	{
		Hands->Press(Hands->Prompt().Options.IsEmpty() ? EKbuButton::Ai : EKbuButton::Confirm);
	}
	else
	{
		Session->Speed = 8.0f;
	}
}

void AKbuDirector::StartMatch()
{
	ShownTeam = -1;
	Reported = 0;
	for (FMotion& M : Motions)
	{
		M = FMotion();
	}
	const auto& Pack = Current->Pack();
	const auto Home = Current->Setup().home.team;
	const bool bNightGame = GetGameInstance()->GetSubsystem<UKbuSession>()->bNight;
	if (GetGameInstance()->GetSubsystem<UKbuSession>()->Practicing() && Stadium && BuiltHome == Home && bBuiltNight == bNightGame)
	{
		return; // 연습을 되풀이할 때는 구장과 하늘을 그대로 둔다
	}
	BuiltHome = Home;
	bBuiltNight = bNightGame;
	if (!Stadium)
	{
		Stadium = GetWorld()->SpawnActor<AKbuStadium>();
	}
	const kbu::domain::Stadium* Chosen = &Pack.GetStadium(Pack.GetTeam(Home).homeStadium);
	if (FString Want; FParse::Value(FCommandLine::Get(), TEXT("KbuPark="), Want)) // 화면 확인용: 홈 구단과 상관없이 구장을 고른다 (예: kbo:stadium_jamsil)
	{
		for (const auto& Each : Pack.stadiums)
		{
			Chosen = Each.sourceId == TCHAR_TO_UTF8(*Want) ? &Each : Chosen;
		}
	}
	const auto& Park = *Chosen;
	Stadium->Build(Park, TeamColor(Pack, Home), GetGameInstance()->GetSubsystem<UKbuSession>()->bNight);
	// 코어에는 경기 중 하늘 상태가 없다. 그 구장·그 달의 강수 확률에 맞춰 시드로 정하는 화면 장식이고 결과에는 영향이 없다
	const auto Setup = Current->Setup();
	const bool bDome = Park.roof == kbu::domain::Roof::Dome;
	const double Wet = Park.monthlyRainProb[FMath::Clamp(Setup.month, 1, 12) - 1];
	const double Pick = FRandomStream(static_cast<int32>(Setup.seed ^ (Setup.seed >> 32))).FRand();
	int32 Sky = bDome ? 0 : Pick < Wet * 0.4 ? 2 : Pick < Wet * 0.4 + 0.3 ? 1 : 0;
	FParse::Value(FCommandLine::Get(), TEXT("KbuSky="), Sky);
	SetLight(GetGameInstance()->GetSubsystem<UKbuSession>()->bNight || bDome, Sky);
}

void AKbuDirector::SetLight(bool bNight, int32 Sky)
{
	// 밤에는 해를 지평선 아래로 내려 하늘을 어둡게 하고 조명탑 빛으로 바꾼다. 흐리면 해를 약하게, 하늘은 뿌옇게
	Sun->SetRelativeRotation(bNight ? FRotator(7.0, 110.0, 0.0) : Stadium && Stadium->ModelKind() == 3 ? FRotator(-28.0, -78.0, 0.0) : Stadium && Stadium->IsDaejeon() ? FRotator(-38.0, 55.0, 0.0) : Stadium && Stadium->IsGwangju() ? FRotator(-40.0, 20.0, 0.0) : Stadium && Stadium->IsSuwon() ? FRotator(-50.0, 35.0, 0.0) : FRotator(-54.0, 125.0, 0.0)); // 낮 경기: 남서쪽 해
	const bool bClear = Stadium && (Stadium->ModelKind() == 3 || Stadium->IsSuwon() || Stadium->IsDaejeon() || Stadium->IsGwangju()) && Sky == 0; // 기준 사진처럼 맑은 오후 (수원은 목표 그림: 3루 쪽 뒤의 해가 지붕 그림자를 홈 뒤에 드리운다)
	const bool bHall = Stadium && Stadium->IsGocheok(); // 돔: 지붕 밑 조명과 천막을 지나온 빛
	if (auto* Cloud = FindComponentByClass<UVolumetricCloudComponent>())
	{
		Cloud->SetVisibility(!bClear || (Stadium && Stadium->IsDaejeon() && Sky == 0 && !bNight)); // 대전 목표 그림: 맑은 하늘에 옅은 구름
	}
	Air->SetSkyLuminanceFactor(bClear ? FLinearColor(2.15f, 1.95f, 2.45f) : FLinearColor::White);
	Sun->SetIntensity(bClear ? 10.5f : Sky == 0 ? 5.0f : Sky == 1 ? 4.5f : 3.2f);
	Sun->SetShadowAmount(bClear ? 0.90f : 0.82f);
	Sun->SetCastShadows(!bNight && Sky == 0);
	Sun->ContactShadowLength = bClear ? 0.03f : 0.0f; // 의자 다리, 계단 모서리처럼 작은 것의 그림자
	const bool bJamsilNight = bNight && Stadium && Stadium->ModelKind() == 1;
	if (bJamsilNight)
	{
		// 도시만 약한 달빛을 받는다. 밤하늘은 별도 모형에 그린다.
		Sun->bAtmosphereSunLight = false;
		Sun->SetLightingChannels(false, true, false);
		Sun->SetRelativeRotation(FRotator(-38.0, 110.0, 0.0));
		Sun->SetLightColor(FLinearColor(.56f, .72f, 1.f));
		Sun->SetIntensity(.065f);
	}
	else if (!Sun->bAtmosphereSunLight)
	{
		Sun->bAtmosphereSunLight = true;
		Sun->SetLightingChannels(true, true, false);
		Sun->SetLightColor(FLinearColor(1.f, .975f, .94f));
	}
	Sun->MarkRenderStateDirty();
	Flood->SetIntensity(bHall ? 7.0f : bNight ? 6.5f : Sky == 2 ? 1.5f : 0.0f);
	Flood->SetCastShadows(bNight);
	Flood->ContactShadowLength = bHall ? 0.03f : 0.0f; // 의자 사이와 난간 밑의 작은 그림자
	Flood->MarkRenderStateDirty();
	Flood->SetLightingChannels(true, !bNight, false);
	Air->SetMieScatteringScale(bClear && (Stadium->IsSuwon() || Stadium->IsDaejeon() || Stadium->IsGwangju()) ? 0.0015f : Sky == 0 || bNight ? 0.003996f : Sky == 1 ? 0.05f : 0.09f); // 수원 목표 그림은 뿌연 기운 없이 짙푸른 하늘
	Air->SetRayleighScatteringScale(Sky == 0 || bNight ? 0.0331f : 0.012f);
	for (auto& Fill : Fills)
	{
		Fill->SetIntensity(bHall ? 0.75f : Sky != 0 ? 1.9f : bNight ? 1.4f : bClear && Stadium->IsDaejeon() ? 0.85f : bClear && Stadium->IsSuwon() ? 1.05f : bClear && Stadium->IsGwangju() ? 1.3f : bClear ? 0.55f : 1.0f); // 맑은 낮은 그늘을 살려 입체감을 낸다
		Fill->SetLightingChannels(true, !bNight, false);
	}
	if (Fills.Num() == 2) // 대구 3루 끝의 벽은 정확히 옆을 봐서 앞뒤 보조 빛이 닿지 않고 흙에서 되비친 빛만 받아 나무판처럼 갈색이 된다. 해 반대쪽으로 돌려 비춘다
	{
		const bool bTurn = Stadium && Stadium->IsDaegu() && !bNight;
		Fills[1]->SetRelativeRotation(FRotator(-25.0, bTurn ? 218.0 : 180.0, 0.0));
		if (bHall) // 그라운드에서 되비친 빛이 지붕과 철골, 처마 밑을 아래에서 비춘다
		{
			Fills[1]->SetRelativeRotation(FRotator(62.0, 20.0, 0.0));
			Fills[1]->SetIntensity(1.15f);
		}
		if (bTurn && Sky == 0)
		{
			Fills[1]->SetIntensity(1.4f);
		}
	}
	const bool bSajikDay = Stadium && (Stadium->IsSajik() || Stadium->IsChangwon()) && !bNight;
	if (bSajikDay) // 사직과 창원: 실제 사진의 밝기에 맞춘다. 홈 뒤쪽 하늘에서 비쳐 외야와 시내가 밝게 보인다
	{
		Sun->SetRelativeRotation(FRotator(-42.0, 35.0, 0.0));
		Sun->SetIntensity(Sun->Intensity * 1.5f);
		for (auto& Fill : Fills)
		{
			Fill->SetIntensity(Fill->Intensity * 1.6f);
		}
	}
	const bool bSajikNight = Stadium && Stadium->IsSajik() && bNight;
	if (bSajikNight) // [2026년 야간경기 사진] 새까맣지 않은 짙은 남색 하늘
	{
		Flood->SetIntensity(8.2f); // 사진의 환한 잔디
		Sun->SetIntensity(900.0f);
		Air->SetSkyLuminanceFactor(FLinearColor(0.12f, 0.55f, 2.6f)); // 노을의 붉은 기를 뺀다
		if (auto* Cloud = FindComponentByClass<UVolumetricCloudComponent>())
		{
			Cloud->SetVisibility(false);
		}
	}
	const int32 ParkKind = Stadium ? Stadium->ModelKind() : 0;
	const bool bCoolNight = bNight && (ParkKind == 2 || ParkKind == 3 || ParkKind == 7); // New잠실, 랜더스필드, 수원: 노을의 갈색이 바깥 땅과 강을 물들이지 않게 짙은 남색 하늘로
	if (bCoolNight)
	{
		Sun->SetIntensity(900.0f);
		Sun->SetLightingChannels(false, false, false); // 하늘만 물들이고 땅은 비추지 않는다
		Air->SetSkyLuminanceFactor(FLinearColor(0.12f, 0.55f, 2.6f));
		if (auto* Cloud = FindComponentByClass<UVolumetricCloudComponent>())
		{
			Cloud->SetVisibility(false);
		}
	}
	else if (!bJamsilNight)
	{
		Sun->SetLightingChannels(true, true, false);
	}
	Effects->SetRain(Sky == 2);
	const APlayerController* Viewer = GetWorld()->GetFirstPlayerController();
	if (auto* Camera = Viewer && Viewer->GetViewTarget() ? Viewer->GetViewTarget()->FindComponentByClass<UCameraComponent>() : nullptr) // 맑은 늦은 오후: 그늘과 양지의 차이를 살린다
	{
		Camera->PostProcessSettings.FilmSlope = bClear || bHall ? 0.88f : 0.80f;
		Camera->PostProcessSettings.bOverride_AmbientOcclusionIntensity = bClear || bHall; // 좌석 밑과 난간 아래의 그늘
		Camera->PostProcessSettings.AmbientOcclusionIntensity = 0.95f;
		Camera->PostProcessSettings.bOverride_AmbientOcclusionRadius = bClear || bHall;
		Camera->PostProcessSettings.AmbientOcclusionRadius = 120.0f;
		Camera->PostProcessSettings.BloomIntensity = bHall || bSajikNight || bCoolNight ? 0.8f : bJamsilNight ? 0.55f : 0.35f; // 지붕의 긴 조명과 밤의 조명탑이 번진다
		Camera->PostProcessSettings.FilmToe = bClear ? 0.45f : 0.42f;
		Camera->PostProcessSettings.ColorSaturation = bClear ? FVector4(1.04, 1.04, 1.04, 1.0) : FVector4(1.0, 1.0, 1.0, 1.0);
	}
	if (auto* Ambient = FindComponentByClass<USkyLightComponent>()) // 지붕이 덮인 큰 구장: 그라운드와 관중석에서 되비친 빛으로 지붕 밑과 처마 밑이 검게 뭉치지 않게 한다
	{
		const bool bDaegu = Stadium && Stadium->IsDaegu();
		const float Bounce = !Stadium || Stadium->ModelKind() < 2 || Stadium->IsSajik() ? 0.0f : bHall ? 0.34f : Stadium->IsChangwon() && !bNight ? 0.14f : bNight ? 0.05f : Sky != 0 ? 0.12f : bDaegu ? 0.45f : bClear ? 0.28f : 0.20f;
		Ambient->SetIntensity(bSajikDay ? 5.0f : 2.8f);
		Ambient->SetLightColor(bClear ? FLinearColor(1.0f, 0.94f, 0.86f) : FLinearColor::White); // 좌석과 흙에서 되비친 따뜻한 빛이 섞여 그늘이 파랗게 치우치지 않는다
		Ambient->SetLowerHemisphereColor(FLinearColor(Bounce, Bounce * 1.04f, Bounce * 0.86f));
		if (bCoolNight)
		{
			Ambient->SetLightColor(FLinearColor(0.62f, 0.80f, 1.0f));
		}
		if (bJamsilNight) // 밤하늘에서 잡힌 갈색 빛이 도시를 붉게 물들인다. 차갑고 약하게 바꾼다
		{
			Ambient->SetIntensity(1.0f);
			Ambient->SetLightColor(FLinearColor(0.50f, 0.76f, 1.0f));
		}
	}
}

// 흙 튀김(슬라이딩·다이빙·땅볼)과 홈 팀 홈런 축포
void AKbuDirector::ShowEffects(float DeltaSeconds)
{
	const FKbuReplay& Replay = Stage();
	const FKbuView& View = Replay.View();
	auto OnDirt = [](const FVector& P) // 내야 흙 안이고 안쪽 잔디 밖
	{
		const FVector2D At(P.X, P.Y);
		return FVector2D::Distance(At, FVector2D(1844.0, 0.0)) < 2900.0 && P.X > FMath::Abs(P.Y) - 90.0 && FMath::Abs(P.X - 1940.0) + FMath::Abs(P.Y) > 1725.0;
	};
	for (int32 I = 0; I < 13; ++I)
	{
		const FKbuPawnView& P = I < 9 ? View.Fielders[I] : I == 9 ? View.Batter : View.Runners[I - 10];
		const bool bSlide = P.Act == EKbuAct::Slide && P.ActClock > -0.25 && P.ActClock < 0.12;
		const bool bDive = P.Act == EKbuAct::Dive && P.ActClock > -0.02 && P.ActClock < 0.12;
		const FVector At = KbuToUe(P.Pos.X, P.Pos.Y, 8.0);
		if (P.bVisible && (bSlide || (bDive && OnDirt(At))))
		{
			const FVector Ahead = (KbuToUe(P.Toward.X, P.Toward.Y, 8.0) - At).GetSafeNormal();
			Effects->Burst(UKbuEffects::Dust, At - Ahead * (bSlide ? 70.0 : 120.0), Ahead * 160.0 + FVector(0, 0, 130), 150.0, 6, 0.9);
		}
	}
	const FVector Ball3 = KbuToUe(View.Ball.X, View.Ball.Y, View.Ball.Z);
	const double Fall = Ball3.Z - LastBall.Z;
	if (Replay.PlayRunning() && View.bBall && LastFall < -2.0 && Fall > 0.5 && LastBall.Z < 40.0 && OnDirt(LastBall)) // 바운드
	{
		Effects->Burst(UKbuEffects::Dust, FVector(LastBall.X, LastBall.Y, 4.0), FVector(0, 0, 150), 110.0, 14, 0.7);
	}
	LastFall = Fall;
	LastBall = Ball3;
	if (const auto* S = Replay.Play(); S != nullptr && S->homeRun && Replay.Board().BattingTeam() == 1 && Replay.SceneClock() > Replay.BallEndSec() && Replay.SceneClock() < Replay.BallEndSec() + 6.0)
	{
		Rocket -= DeltaSeconds;
		if (Rocket <= 0.0)
		{
			Rocket = 0.45;
			const FVector At(15500.0, FMath::FRandRange(-5000.0, 5000.0), FMath::FRandRange(4200.0, 6000.0));
			Effects->Burst(FMath::RandBool() ? UKbuEffects::Gold : UKbuEffects::White, At, FVector(0, 0, 150), 1500.0, 70, 1.7);
		}
	}
	Effects->Advance(DeltaSeconds, UGameplayStatics::GetPlayerCameraManager(this, 0)->GetCameraLocation());
}
void AKbuDirector::SetNumber(int32 I, kbu::PlayerId Player)
{
	if (!Labels.IsValidIndex(I) || Wearer[I] == Player)
	{
		return;
	}
	Wearer[I] = Player;
	if (!Player.IsValid())
	{
		return;
	}
	const auto& P = Current->Pack().GetPlayer(Player);
	int32 Number = Player.value < Current->Pack().careers.size() ? Current->Pack().careers[Player.value].uniformNumber : 0; // 팩의 실제 번호
	if (const auto Club = GetGameInstance()->GetSubsystem<UKbuSession>()->Franchise(); Club && Player.value < Club->World().State().people.size())
	{
		Number = Club->World().GetPerson(Player).uniform;
	}
	NumberTexts[I]->SetText(FText::FromString(KbuUniform(Number)));
	NameTexts[I]->SetText(FText::FromString(KbuToFString(P.nameKo)));
	Labels[I]->RequestRedraw();
	if (Gloves.IsValidIndex(I)) // 글러브는 던지지 않는 손에
	{
		const bool bLeft = P.throws == kbu::domain::Hand::Left;
		Gloves[I]->AttachToComponent(Pawns[I], FAttachmentTransformRules::SnapToTargetNotIncludingScale, bLeft ? TEXT("hand_r") : TEXT("hand_l"));
		if (bGloveMesh)
		{
			// 글러브 모형은 기준점이 손목이고 방향은 기본 자세의 손과 같다. 좌투는 오른손용 모형(투수·1루·외야), 없으면 왼손용을 좌우(X)로 뒤집어
			UStaticMesh* Right = GloveRightHand.IsValidIndex(I) ? GloveRightHand[I].Get() : nullptr;
			Gloves[I]->SetStaticMesh(bLeft && Right ? Right : GloveLeftHand[I].Get());
			Gloves[I]->SetMaterial(0, nullptr);
			const FTransform Place(FQuat::Identity, HumanWrist * FVector(bLeft ? -1.0 : 1.0, 1.0, 1.0), FVector(bLeft && !Right ? -1.0 : 1.0, 1.0, 1.0));
			FTransform On = Place.GetRelativeTransform(HandRest[bLeft ? 1 : 0]);
			auto* Skinned = Cast<USkeletalMeshComponent>(Pawns[I]);
			if (auto* Anim = Skinned ? Cast<UKbuAnim>(Skinned->GetAnimInstance()) : nullptr; Anim && Anim->Grip.bValid)
			{
				// 글러브 속 손은 손목을 기준으로 줄어 있다: 글러브는 그만큼 되키워 제 크기·제자리로
				const int32 Side = bLeft ? 0 : 1;
				Anim->Grip.GloveHand = Side;
				const FVector Wrist = Anim->Grip.WristInHand[Side];
				On.SetLocation(Wrist + (On.GetLocation() - Wrist) / FKbuGrip::GloveHandSize);
				On.SetScale3D(On.GetScale3D() / FKbuGrip::GloveHandSize);
			}
			Gloves[I]->SetRelativeTransform(On);
			// 글러브 낀 손의 손가락은 접어 숨긴다 (글러브 밖으로 삐져나오지 않게)
			if (auto* Skin = Cast<USkeletalMeshComponent>(Pawns[I]))
			{
				for (const TCHAR* Finger : {TEXT("thumb_02"), TEXT("index_01"), TEXT("middle_01"), TEXT("ring_01"), TEXT("pinky_01")})
				{
					Skin->UnHideBoneByName(FName(FString::Printf(TEXT("%s_%s"), Finger, bLeft ? TEXT("l") : TEXT("r"))));
					Skin->HideBoneByName(FName(FString::Printf(TEXT("%s_%s"), Finger, bLeft ? TEXT("r") : TEXT("l"))), PBO_None);
				}
			}
		}
		else
		{
			Gloves[I]->SetRelativeLocation(FVector(bLeft ? -11.0 : 11.0, 0.0, 0.0)); // 손 뼈의 X 가 손가락 쪽 (오른손은 반대)
		}
	}
	// 실제 키·몸무게로 체격을 맞춘다
	const double Tall = FMath::Clamp(P.heightCm / PlayerHeight, 0.88, 1.12);
	const double Normal = 88.0 * Tall * Tall * Tall;
	const double Wide = Tall * FMath::Clamp(FMath::Sqrt(P.weightKg / Normal), 0.92, 1.14);
	Pawns[I]->SetRelativeScale3D(FVector(Wide, Wide, Tall));
}

bool AKbuDirector::Signal(int32 I, FKbuPose& P) const
{
	using kbu::match::PitchCall;
	const FKbuReplay& Replay = Stage();
	auto Arms = [&P](const FVector& Right, const FVector& Left, double LeftWeight, double Twist, double Lean)
	{
		P = FKbuPose();
		P.Hand[0] = Right;
		P.Hand[1] = Left;
		P.HandWeight[0] = 1.0;
		P.HandWeight[1] = LeftWeight;
		P.Twist = Twist;
		P.Lean = Lean;
		P.Foot[0] = FVector(-10, 0, 0);
		P.Foot[1] = FVector(10, 0, 0);
		return true;
	};
	const FVector Rest(25, 20, 90);
	if (const auto* S = Replay.Play())
	{
		const double T = Replay.SceneClock();
		if (S->homeRun)
		{
			const double Since = T - Replay.BallEndSec();
			const double Turn = Since * 9.0;
			return I == 2 && Since > 0.2 && Since < 2.4 ? Arms(FVector(-22.0 + 14.0 * FMath::Cos(Turn), 14.0 + 14.0 * FMath::Sin(Turn), 208), Rest, 0.0, 0.0, 0.0) : false;
		}
		for (const auto& R : S->runners)
		{
			const double Since = T - R.arriveSec;
			if (R.to % 4 != I || Since < 0.25 || Since > 1.6)
			{
				continue;
			}
			if (R.out && R.outKind != kbu::match::OutKind::Fly && R.outKind != kbu::match::OutKind::InfieldFly)
			{
				return Arms(FVector(-30, 26, Since < 0.5 ? 150.0 : 184.0), Rest, 0.0, 8.0, 4.0);
			}
			const bool bClose = std::any_of(S->throws.begin(), S->throws.end(), [&R](const auto& Throw) { return Throw.base == R.to && FMath::Abs(Throw.arriveSec - R.arriveSec) < 0.8; });
			if (!R.out && bClose)
			{
				return Arms(FVector(-76, 18, 132), FVector(76, 18, 132), 1.0, 0.0, 12.0);
			}
		}
		return false;
	}
	const double Since = Replay.PlateClock();
	const auto Call = Replay.Call();
	if (I != 0 || !Call || Since < 0.3 || Since > 1.6 || (*Call != PitchCall::CalledStrike && *Call != PitchCall::SwingingStrike))
	{
		return false;
	}
	if (Replay.Board().Strikes == 2) // 삼진: 주먹을 앞으로 뻗었다가 크게 당긴다
	{
		return Since < 0.65 ? Arms(FVector(-16, 68, 132), FVector(20, 50, 120), 1.0, -20.0, 10.0) : Arms(FVector(-52, -8, 128), FVector(26, 52, 128), 1.0, 42.0, 6.0);
	}
	return Arms(FVector(-40, 30, 168), Rest, 0.0, 12.0, 0.0);
}

void AKbuDirector::ShowUmpires(bool bBehindPlate)
{
	const FVector Spots[] = {FVector(-225.0, 22.0, 0.0), FVector(2450.0, 2560.0, 0.0), FVector(4750.0, 420.0, 0.0), FVector(2450.0, -2560.0, 0.0)};
	const FVector Looks[] = {FVector(1.0, 0.0, 0.0), FVector(-0.6, -1.0, 0.0), FVector(-1.0, -0.08, 0.0), FVector(-0.6, 1.0, 0.0)};
	for (int32 I = 0; I < Umpires.Num(); ++I)
	{
		Umpires[I]->SetVisibility(!(I == 0 && bBehindPlate), true);
		Umpires[I]->SetRelativeLocationAndRotation(Spots[I], FRotator(0.0, Looks[I].Rotation().Yaw - 90.0, 0.0));
		if (auto* Anim = Cast<UKbuAnim>(Umpires[I]->GetAnimInstance()))
		{
			FKbuPose P;
			const bool bSet = Stage().PitchClock() > -1.0 && Stage().PitchClock() < 0.7 && !Stage().PlayRunning();
			if (bSet) // 투구를 지켜보는 자세
			{
				P.Pelvis = FVector(0, -12, I == 0 ? -26 : -14);
				P.Lean = I == 0 ? 30.0 : 22.0;
				P.Foot[0] = FVector(-14, 0, 0);
				P.Foot[1] = FVector(14, 0, 0);
				P.HandWeight[0] = P.HandWeight[1] = 1.0;
				P.Hand[0] = FVector(-20, 30, 62);
				P.Hand[1] = FVector(20, 30, 62);
			}
			const bool bCall = Signal(I, P);
			Anim->Pose = FKbuPose::Mix(Anim->Pose, P, bCall ? 0.35 : 0.2);
		}
	}
}

void AKbuDirector::DressTeams(int32 Batting)
{
	ShownTeam = Batting;
	const auto Setup = Current->Setup();
	const FLinearColor Colors[2] = {TeamColor(Current->Pack(), Setup.away.team), TeamColor(Current->Pack(), Setup.home.team)};
	for (int32 I = 0; I < Pawns.Num(); ++I)
	{
		const int32 Team = I < 9 ? 1 - Batting : Batting;
		// 홈은 흰 유니폼, 원정은 구단 색 유니폼. 모자는 둘 다 구단 색
		const FLinearColor Shirt = Team == 1 ? FLinearColor(0.80f, 0.80f, 0.78f) : Colors[0] * 0.8f + FLinearColor(0.02f, 0.02f, 0.02f);
		auto* Mesh = Cast<UMeshComponent>(Pawns[I]);
		const TArray<FName> Slots = Mesh->GetMaterialSlotNames();
		for (int32 M = 0; M < Mesh->GetNumMaterials(); ++M)
		{
			FLinearColor Paint = Shirt;
			if (bHuman) // 유니폼·바지·양말만. 원정 바지는 회색, 양말은 구단 색을 어둡게
			{
				const FString Slot = Slots.IsValidIndex(M) ? Slots[M].ToString() : FString();
				if (Slot == TEXT("M_Pants"))
				{
					Paint = Team == 1 ? FLinearColor(0.80f, 0.80f, 0.78f) : FLinearColor(0.42f, 0.42f, 0.43f);
				}
				else if (Slot == TEXT("M_Socks"))
				{
					Paint = Colors[Team] * 0.55f;
				}
				else if (Slot != TEXT("M_Jersey"))
				{
					continue;
				}
			}
			auto* Dynamic = Cast<UMaterialInstanceDynamic>(Mesh->GetMaterial(M));
			if (!Dynamic)
			{
				Dynamic = Mesh->CreateDynamicMaterialInstance(M, Body ? Mesh->GetMaterial(M) : Material.Get());
				if (!Dynamic)
				{
					continue;
				}
				if (I == 0)
				{
					TArray<FMaterialParameterInfo> Infos;
					TArray<FGuid> Ids;
					Dynamic->GetAllVectorParameterInfo(Infos, Ids);
					for (const auto& P : Infos)
					{
						UE_LOG(LogKbuDirector, Verbose, TEXT("재질 %d 색 이름: %s"), M, *P.Name.ToString());
					}
				}
			}
			Dynamic->SetVectorParameterValue(TEXT("Color"), Paint);
			Dynamic->SetVectorParameterValue(TEXT("Paint Tint"), Paint);
		}
		if (Labels.IsValidIndex(I))
		{
			const FSlateColor Ink = Team == 1 ? Colors[1] : FLinearColor(0.85f, 0.85f, 0.85f);
			NameTexts[I]->SetColorAndOpacity(Ink);
			NumberTexts[I]->SetColorAndOpacity(Ink);
			Labels[I]->RequestRedraw();
		}
	}
	for (int32 K = 0; K < Dyed.Num(); ++K)
	{
		const int32 Team = DyedPawn[K] < 9 ? 1 - Batting : Batting;
		Cast<UMaterialInstanceDynamic>(Dyed[K]->GetMaterial(0))->SetVectorParameterValue(TEXT("Color"), Colors[Team]);
	}
}

void AKbuDirector::ShowPawns(float DeltaSeconds)
{
	const FKbuView& View = Stage().View();
	const FVector Eye = UGameplayStatics::GetPlayerCameraManager(this, 0)->GetCameraLocation();
	const bool bBehindPlate = Eye.X < 0.0 && Eye.Size() < 700.0 && !Stage().PlayRunning(); // 포수 뒤 화면에서는 포수가 공을 가린다
	for (int32 I = 0; I < Pawns.Num(); ++I)
	{
		const FKbuPawnView& P = I < 9 ? View.Fielders[I] : I == 9 ? View.Batter : View.Runners[I - 10];
		FMotion& M = Motions[I];
		SetNumber(I, P.Player);
		const bool bShow = P.bVisible && !(I == 1 && bBehindPlate);
		Pawns[I]->SetVisibility(bShow, true);
		const FVector At = KbuToUe(P.Pos.X, P.Pos.Y, Body ? 0.0 : PlayerHeight * 0.5);
		Pawns[I]->SetRelativeLocation(At);
		const FVector2D Now(At.X, At.Y);
		const FVector2D Step = Now - M.Last;
		const double Moved = Step.Size();
		const bool bJump = !M.bShown || Moved > 300.0; // 처음 나타남, 이닝 교대
		const double Speed = bJump || DeltaSeconds <= 0.0f ? 0.0 : Moved / DeltaSeconds;
		M.Speed = bJump ? 0.0 : FMath::FInterpTo(M.Speed, Speed, DeltaSeconds, 18.0);
		// 달릴 때는 가는 쪽, 서 있을 때는 공 쪽 (투수·야수는 홈, 타자는 투수)
		FVector2D Face = M.Speed > 60.0 && Moved > 0.1 ? Now - M.Last : FVector2D(View.Ball.Y, View.Ball.X) - Now;
		if (I == 9 && M.Speed <= 60.0)
		{
			Face = FVector2D(0.0, Now.Y > 0.0 ? -1.0 : 1.0); // 타석에서는 홈플레이트를 보고 선다
		}
		else if (M.Speed <= 60.0 && (!Stage().PlayRunning() || Face.Size() < 150.0))
		{
			Face = I == 1 ? FVector2D(1.0, 0.0) : I < 9 ? -Now : FVector2D(-Now.Y, Now.X);
		}
		if (P.Act != EKbuAct::None)
		{
			Face = FVector2D(P.Toward.Y, P.Toward.X) - Now;
		}
		const double Yaw = FMath::RadiansToDegrees(FMath::Atan2(Face.Y, Face.X));
		M.Yaw = bJump ? Yaw : M.Yaw + FMath::FindDeltaAngleDegrees(M.Yaw, Yaw) * FMath::Min(1.0, DeltaSeconds * (P.Act != EKbuAct::None ? 16.0 : 9.0));
		M.Last = Now;
		M.bShown = P.bVisible;
		if (auto* Mesh = Cast<USkeletalMeshComponent>(Pawns[I]))
		{
			Mesh->SetRelativeRotation(FRotator(0.0, M.Yaw - 90.0, 0.0)); // 마네킹은 +Y 를 본다
			if (auto* Anim = Cast<UKbuAnim>(Mesh->GetAnimInstance()))
			{
				const double Upright = 1.0 - FMath::Min(FMath::Abs(M.Pose.Tilt) / 60.0, 1.0); // 누웠을 때는 다리를 놀리지 않는다
				// X 방향(0 = 앞, 도), Y 속도. 투수를 보며 옆걸음하는 주자는 가는 쪽과 보는 쪽이 다르다
				if (Moved > 0.1 && !bJump)
				{
					M.Way = P.Act == EKbuAct::Lead ? FMath::FindDeltaAngleDegrees(M.Yaw, FMath::RadiansToDegrees(FMath::Atan2(Step.Y, Step.X))) : 0.0;
				}
				Anim->SetBlendSpacePosition(FVector(M.Way, M.Speed * Upright, 0.0));
				Anim->SetPlayRate(FMath::Clamp(M.Speed / FMath::Max(TopSpeed, 1.0), 1.0, 1.5)); // 달리기 동작보다 빠르면 발도 빨리
				const bool bHad = M.bHolding;
				const FKbuPose Want = Act(I, M, Mesh->GetComponentTransform(), DeltaSeconds);
				if (I < 9 && M.bHolding && !bHad && !bJump && Stage().PlayRunning())
				{
					Sound->Mitt(GetGameInstance()->GetSubsystem<UKbuSession>()->Volume * 0.5f);
				}
				const bool bQuick = I == 0 || I == 9 || M.SinceThrow < 0.3 || P.Act != EKbuAct::None;
				M.Pose = bJump ? Want : FKbuPose::Mix(M.Pose, Want, 1.0 - FMath::Exp(-DeltaSeconds * (bQuick ? 45.0 : 9.0)));
				Anim->Pose = M.Pose;
				if (FMath::Abs(M.Pose.Tilt) > 0.5) // 다이빙은 글러브가, 슬라이딩은 발이 기록된 자리에 오게
				{
					const double Rad = FMath::DegreesToRadians(M.Pose.Tilt);
					const FQuat Turn(FVector::UpVector, FMath::DegreesToRadians(M.Yaw - 90.0));
					const FVector Shift = Turn.RotateVector(FVector(0.0, -205.0 * FMath::Max(0.0, FMath::Sin(Rad)), 13.0 * FMath::Abs(FMath::Sin(Rad))));
					Mesh->SetRelativeLocationAndRotation(At + Shift, Turn * FQuat(FVector(1, 0, 0), -Rad));
				}
			}
		}
	}
	ShowUmpires(bBehindPlate);
	if (Bat)
	{
		const FKbuPose& Pose = Motions[9].Pose;
		Bat->SetVisibility(View.Batter.bVisible && Motions[9].Speed < 120.0 && View.Batter.Pos.Size() < 250.0);
		Bat->SetRelativeLocationAndRotation(Pose.Hand[1] + Pose.BatDir * 38.0, FRotationMatrix::MakeFromZ(Pose.BatDir).Rotator());
	}
	Ball->SetVisibility(View.bBall);
	FVector At = KbuToUe(View.Ball.X, View.Ball.Y, View.Ball.Z);
	for (int32 I = 0; I < 9 && Body; ++I) // 선수가 든 공은 손에 붙인다
	{
		const FKbuPose& Pose = Motions[I].Pose;
		const FTransform Frame = Pawns[I]->GetComponentTransform();
		const bool bWindup = I == 0 && Stage().PitchClock() < 0.0;
		const bool bGrab = View.Fielders[I].Act == EKbuAct::Dive && View.Fielders[I].ActClock > 0.0; // 넘어진 채 잡은 공
		if (bWindup || bGrab || (Motions[I].bHolding && View.Fielders[I].bVisible))
		{
			const bool bLeft = View.Fielders[I].Player.IsValid() && Current->Pack().GetPlayer(View.Fielders[I].Player).throws == kbu::domain::Hand::Left;
			const bool bThrow = bWindup || ((View.Fielders[I].Act == EKbuAct::Throw || View.Fielders[I].Act == EKbuAct::Turn) && View.Fielders[I].ActClock > -0.3);
			const int32 Hand = bThrow == bLeft ? 1 : 0; // 던질 때는 던지는 손, 들고 있을 때는 글러브
			At = Frame.TransformPosition(Pose.Hand[Hand] + FVector(0, 6, 0));
		}
	}
	Ball->SetRelativeLocation(At);
}

FKbuPose AKbuDirector::Act(int32 I, FMotion& M, const FTransform& Frame, float DeltaSeconds) const
{
	const FKbuReplay& Replay = Stage();
	const FKbuView& View = Replay.View();
	const auto& Pack = Current->Pack();
	FKbuPose P;
	M.SinceThrow += DeltaSeconds;
	const FKbuPawnView& Me = I < 9 ? View.Fielders[I] : I == 9 ? View.Batter : View.Runners[I - 10];
	if (Me.Act == EKbuAct::Slide)
	{
		return FKbuPose::Sliding(Me.ActClock);
	}
	if (I >= 9)
	{
		if (Me.Act == EKbuAct::Dive) // 견제에 손부터 돌아간다
		{
			return FKbuPose::Diving(Me.ActClock, false);
		}
		if (Me.Act == EKbuAct::Lead)
		{
			return FKbuPose::Leading();
		}
		if (I == 9 && M.Speed < 120.0 && Me.Pos.Size() < 250.0) // 1루에 멈춘 타자주자는 타격 자세를 하지 않는다
		{
			const bool bThird = View.Batter.Pos.X > 0.0;
			const auto Look = Me.Player.IsValid() ? kbu::domain::MakePlayerLook(Pack.GetPlayer(Me.Player), Pack.appearance) : kbu::domain::PlayerLook();
			const FKbuPose Stand = FKbuPose::Batting(Replay.SwingClock() > 1.6 || Replay.Bunting() ? -1.0 : Replay.SwingClock(), bThird, Look);
			if (Replay.Bunting())
			{
				const double In = FMath::SmoothStep(-0.75, -0.35, Replay.PitchClock());
				return FKbuPose::Mix(Stand, FKbuPose::Bunting(bThird), In * (1.0 - FMath::SmoothStep(0.35, 0.8, Replay.PlateClock())));
			}
			return Stand;
		}
		return FKbuPose::Running(M.Speed);
	}
	const auto Id = View.Fielders[I].Player;
	const bool bLeft = Id.IsValid() && Pack.GetPlayer(Id).throws == kbu::domain::Hand::Left;
	const int32 Glove = bLeft ? 0 : 1;
	const double GloveX = bLeft ? -1.0 : 1.0;
	const FVector Near = Frame.InverseTransformPosition(KbuToUe(View.Ball.X, View.Ball.Y, View.Ball.Z));
	const bool bHold = View.bBall && Near.Size2D() < 25.0 && Near.Z > 100.0;
	if (M.bHolding && !bHold && View.bBall)
	{
		M.SinceThrow = 0.0;
	}
	M.bHolding = bHold;
	if (I == 0 && Replay.PitchClock() < 1.5)
	{
		const auto Look = Id.IsValid() ? kbu::domain::MakePlayerLook(Pack.GetPlayer(Id), Pack.appearance) : kbu::domain::PlayerLook();
		return FKbuPose::Pitching(Replay.PitchClock(), bLeft, FVector((bLeft ? 1.0 : -1.0) * Look.releaseSideCm, 130.0, Look.releaseHeightCm), Look.armAngleDeg);
	}
	switch (Me.Act)
	{
	case EKbuAct::Dive: return FKbuPose::Diving(Me.ActClock, bLeft);
	case EKbuAct::Jump: return FKbuPose::Jumping(Me.ActClock, bLeft, Near);
	case EKbuAct::Tag: return FKbuPose::Tagging(Me.ActClock, bLeft, Frame.InverseTransformPosition(KbuToUe(Me.Toward.X, Me.Toward.Y, 30.0)));
	case EKbuAct::Stretch: return FKbuPose::Stretching(Me.ActClock, bLeft, Near);
	case EKbuAct::Throw:
	case EKbuAct::Turn: return FKbuPose::Throwing(Me.ActClock, bLeft, Me.Act == EKbuAct::Turn);
	default: break;
	}
	if (M.SinceThrow < 0.6)
	{
		return FKbuPose::Throwing(M.SinceThrow, bLeft);
	}
	P = FKbuPose::Running(M.Speed);
	P.Palm[Glove] = FVector(-GloveX, 0.0, 0.0); // 서 있을 땐 글러브 주머니가 허벅지 쪽 (더쇼 26)
	P.PalmWeight[Glove] = 0.8;
	const double Still = bHuman ? 1.0 - FMath::Clamp(M.Speed / 60.0, 0.0, 1.0) : 0.0;
	for (int32 Side = 0; Side < 2; ++Side) // 서 있을 땐 손이 허벅지에 묻히지 않게 바깥 앞으로. 뛰면 팔 동작 그대로
	{
		const double X = Side == 1 ? 1.0 : -1.0;
		P.Hand[Side] = Side == Glove ? FVector(X * 37.0, 14.0, 86.0) : FVector(X * 32.0, 10.0, 86.0);
		P.HandWeight[Side] = Still;
		if (Side != Glove)
		{
			P.Palm[Side] = FVector(-X, 0.0, 0.0);
			P.PalmWeight[Side] = 0.8 * Still;
		}
	}
	const bool bReady = !Replay.PlayRunning() && M.Speed < 60.0 && Replay.PitchClock() < 0.6;
	if (I == 1 && !Replay.PlayRunning() && M.Speed < 60.0) // 포수: 쪼그려 앉아 공을 받는다
	{
		P.Pelvis = FVector(0, -14, -52);
		P.Lean = 22.0;
		P.Foot[0] = FVector(-16, 0, 0);
		P.Foot[1] = FVector(16, 0, 0);
		P.HandWeight[0] = P.HandWeight[1] = 1.0;
		P.Hand[Glove] = bHuman ? FVector(GloveX * 24.0, 34, 84) : FVector(GloveX * 8.0, 52, 62);
		P.Hand[1 - Glove] = FVector(-GloveX * 20.0, -6, 50); // 맨손은 다치지 않게 몸 뒤로
		P.Fingers[Glove] = FVector(GloveX * 0.4, 0, 1);
		P.Palm[Glove] = FVector(0, 1, 0.1); // 미트 주머니가 투수 쪽, 손가락은 위로
		P.PalmWeight[Glove] = 1.0;
		if (Replay.PitchClock() > 0.0 && View.bBall && Near.Y < 500.0)
		{
			P.Hand[Glove] = FVector(FMath::Clamp(Near.X, -55.0, 55.0), bHuman ? 40.0 : 52.0, FMath::Clamp(Near.Z, 15.0, 150.0));
			P.Fingers[Glove] = FVector(GloveX * 0.4, 0, Near.Z < 45.0 ? -1 : 1); // 바닥에 가까운 공은 미트를 아래로 대고 막는다
		}
		return P;
	}
	if (bReady) // 수비 준비 자세
	{
		P.Pelvis = FVector(0, -8, -16);
		P.Lean = 26.0;
		P.Foot[0] = FVector(-12, 0, 0);
		P.Foot[1] = FVector(12, 0, 0);
		P.HandWeight[0] = P.HandWeight[1] = 1.0;
		P.Hand[0] = FVector(-18, 46, 72);
		P.Hand[1] = FVector(18, 46, 72);
		P.Fingers[0] = P.Fingers[1] = FVector(0, 0.5, -1);
		P.Palm[1 - Glove] = FVector(GloveX * 0.6, 0.8, 0.3);
		P.PalmWeight[1 - Glove] = 1.0;
		P.Palm[Glove] = FVector(0, 1, 0.5); // 글러브를 열어 타자 쪽으로
		P.PalmWeight[Glove] = 1.0;
		return P;
	}
	if (bHold)
	{
		P.HandWeight[0] = P.HandWeight[1] = 1.0;
		P.Hand[Glove] = FVector(GloveX * 5.0, 30, 122);
		P.Hand[1 - Glove] = FVector(-GloveX * 5.0, 27, 122);
		P.Fingers[0] = P.Fingers[1] = FVector(0, 0.5, 1);
		P.Palm[1 - Glove] = FVector(GloveX, 0.3, 0.0);
		P.PalmWeight[1 - Glove] = 1.0;
		P.Palm[Glove] = FVector(-GloveX, 0.3, 0.0); // 공 쥔 손 쪽으로
		P.PalmWeight[Glove] = 1.0;
	}
	else if (Replay.PlayRunning() && View.bBall && Near.Size() < 320.0) // 공으로 글러브를 뻗는다
	{
		const FVector Reach(FMath::Clamp(Near.X, -60.0, 60.0), FMath::Clamp(Near.Y, 25.0, 65.0), FMath::Clamp(Near.Z, 5.0, 215.0));
		P.Hand[Glove] = Reach;
		P.HandWeight[Glove] = 1.0;
		P.HandWeight[1 - Glove] = 0.0;
		P.Fingers[Glove] = FVector(0, 0.2, Reach.Z > 95.0 ? 1.0 : -1.0); // 낮은 공은 손가락을 아래로, 높은 공은 위로
		P.Palm[Glove] = FVector(0, 1, Reach.Z > 160.0 ? 0.3 : 0.0); // 주머니를 공 오는 쪽으로
		P.PalmWeight[Glove] = 1.0;
		const double Low = FMath::Clamp((95.0 - Reach.Z) / 90.0, 0.0, 1.0);
		P.Pelvis = FVector(0, -18, -42) * Low;
		P.Lean = 48.0 * Low;
	}
	return P;
}

void AKbuDirector::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	TakeShots(DeltaSeconds);
	auto* Session = GetGameInstance()->GetSubsystem<UKbuSession>();
	if (Weeks > 0 && Session->Franchise() && !Session->Franchise()->Advancing())
	{
		--Weeks;
		Session->Advance(EKbuAdvance::Week);
	}
	RunBot();
	Session->Tick(DeltaSeconds);
	if (Current != Session->Match())
	{
		Current = Session->Match();
		if (Current)
		{
			StartMatch();
		}
		for (USceneComponent* P : Pawns)
		{
			P->SetVisibility(false, true);
		}
		for (USceneComponent* P : Umpires)
		{
			P->SetVisibility(false, true);
		}
		for (kbu::PlayerId& P : Wearer)
		{
			P = {};
		}
		Ball->SetVisibility(false);
	}
	Shown = Session->Stage();
	Sound->Follow(Shown, Session->Volume * 0.5f, DeltaSeconds);
	if (!Current || !Shown)
	{
		return;
	}
	if (Shown != LastShown) // 경기와 다시보기를 오갈 때
	{
		LastShown = Shown;
		ShownTeam = -1;
		for (FMotion& M : Motions)
		{
			M = FMotion();
		}
	}
	const FKbuReplay& Replay = Current->Replay();
	for (; Reported < Replay.Mismatches().Num(); ++Reported)
	{
		UE_LOG(LogKbuDirector, Warning, TEXT("화면과 코어가 어긋나 다시 맞춤: %s"), *Replay.Mismatches()[Reported]);
	}
	if (const int32 Batting = Stage().Board().BattingTeam(); Batting != ShownTeam)
	{
		DressTeams(Batting);
	}
	ShowPawns(DeltaSeconds);
	ShowEffects(DeltaSeconds);
	MeasureFeet(DeltaSeconds);
}
