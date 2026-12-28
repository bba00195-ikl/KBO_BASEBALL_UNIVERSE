#include "KbuDirector.h"
#if WITH_EDITOR
#include "AssetCompilingManager.h"
#endif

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
#include "Widgets/Images/SImage.h"
#include "Widgets/Layout/SConstraintCanvas.h"
#include "Slate/WidgetRenderer.h"
#include "Engine/Texture2D.h"
#include "Engine/TextureRenderTarget2D.h"
#include "Misc/App.h"
#include "Misc/Paths.h"
#include "Fonts/CompositeFont.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/GameViewportClient.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/StaticMesh.h"
#include "Kismet/GameplayStatics.h"
#include "KbuEffects.h"
#include "KbuHero.h"
#include "KbuResolution.h"
#include "KbuSession.h"
#include "KbuSound.h"
#include "KbuStadium.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Misc/CommandLine.h"
#include "Misc/PackageName.h"
#include "Misc/Parse.h"
#include "UObject/ConstructorHelpers.h"
#include "UnrealClient.h"

DEFINE_LOG_CATEGORY_STATIC(LogKbuDirector, Log, All);

namespace
{
// 받은 모델의 원래 유니폼을 입힌다. -KbuTeamKit 이면 구단 유니폼
bool UseSeam8()
{
	static const bool bOn = !FParse::Param(FCommandLine::Get(), TEXT("KbuBefore8")) && !FParse::Param(FCommandLine::Get(), TEXT("KbuLegacy7"));
	return bOn;
}

bool PitchFilm()
{
	static const bool bOn = FParse::Param(FCommandLine::Get(), TEXT("KbuFilm8"));
	return bOn;
}

bool OriginalKit()
{
	static const bool bTeam = FParse::Param(FCommandLine::Get(), TEXT("KbuTeamKit"));
	return !bTeam;
}

// 받은 몸의 체형을 그대로 쓰고 동작을 그 몸에 맞춘다. -KbuFitBody 이면 관절 간격을 마네킹에 맞춘 몸
bool OriginalBody()
{
	static const bool bFit = FParse::Param(FCommandLine::Get(), TEXT("KbuFitBody"));
	return !bFit;
}

bool NewCut();
// 헬멧을 구단 색으로 칠한다. 롯데 얼트는 글자도 흰색
void PaintHelmet(UStaticMeshComponent* Helmet, const FKbuKit& Kit)
{
	UMaterialInterface* Paint = Kit.Shell;
	if (OriginalKit() || !Helmet || !Helmet->GetStaticMesh())
	{
		return;
	}
	if (const int32 Shell = Helmet->GetMaterialIndex(TEXT("navy")); Shell != INDEX_NONE)
	{
		Helmet->SetMaterial(Shell, Paint ? Paint : Helmet->GetStaticMesh()->GetMaterial(Shell));
	}
	if (const int32 Logo = Helmet->GetMaterialIndex(TEXT("logo")); Logo != INDEX_NONE && Kit.Decal)
	{
		Helmet->SetMaterial(Logo, Kit.Decal);
	}
	if (const int32 Brim = Helmet->GetMaterialIndex(TEXT("brim")); Brim != INDEX_NONE)
	{
		Helmet->SetMaterial(Brim, Kit.Brim ? Kit.Brim.Get() : Paint);
	}
	const int32 Red = Helmet->GetMaterialIndex(TEXT("red")), White = Helmet->GetMaterialIndex(TEXT("white"));
	if (Red != INDEX_NONE && White != INDEX_NONE)
	{
		const bool bPale = Paint && Paint->GetName().Contains(TEXT("kit26_lt_t"));
		Helmet->SetMaterial(Red, Helmet->GetStaticMesh()->GetMaterial(bPale ? White : Red));
	}
}

// 천의 밝기. 흰 옷이 하얗게 날아가 명암이 눌리지 않게 낮춘다
FLinearColor ClothTone(const FLinearColor& Color)
{
	static const float Tone = []() { float Value = 0.85f; FParse::Value(FCommandLine::Get(), TEXT("KbuCloth="), Value); return Value; }();
	return NewCut() ? Color * Tone : Color;
}

// 종아리 통을 좁히고 허리띠 위 자락을 누른 몸. -KbuWideLeg 이면 전의 바지통
bool NewCut()
{
	static const bool bWide = FParse::Param(FCommandLine::Get(), TEXT("KbuWideLeg"));
	return !bWide;
}

// 허벅지와 종아리가 한 장으로 이어진 바지. 옛 바지에서는 허리띠만 남아 belt 칸에 있다. -KbuOldPants 이면 전의 바지
const TCHAR* BodyName(bool bHero)
{
	static const bool bOld = FParse::Param(FCommandLine::Get(), TEXT("KbuOldPants"));
	if (!NewCut()) return bHero ? TEXT("SKM_KBU_HdhShow") : TEXT("SKM_KBU_Show");
	if (bOld) return bHero ? TEXT("SKM_KBU_HdhShow4") : TEXT("SKM_KBU_Show4");
	if (bHero) return TEXT("SKM_KBU_HdhShow5");
	if (!UseSeam8() || FParse::Param(FCommandLine::Get(), TEXT("KbuBefore9"))) return TEXT("SKM_KBU_Show5");
	if (FParse::Param(FCommandLine::Get(), TEXT("KbuBefore10"))) return TEXT("SKM_KBU_Show9");
	if (FParse::Param(FCommandLine::Get(), TEXT("KbuBefore11"))) return TEXT("SKM_KBU_Show10");
	return FParse::Param(FCommandLine::Get(), TEXT("KbuBefore14")) || FParse::Param(FCommandLine::Get(), TEXT("KbuBefore13")) || FParse::Param(FCommandLine::Get(), TEXT("KbuBefore12")) ? TEXT("SKM_KBU_Show11") : FParse::Param(FCommandLine::Get(), TEXT("KbuBefore15")) ? TEXT("SKM_KBU_Show14") : TEXT("SKM_KBU_Show16");
}

// 구단 옷에 쓰는 같은 몸. 등판 이름·번호 좌표만 매끄럽게 다시 폈다 (-KbuOldBack 이면 전의 몸)
USkeletalMesh* TeamBody()
{
	if (OriginalKit() || FParse::Param(FCommandLine::Get(), TEXT("KbuOldBack")) || FCString::Strcmp(BodyName(false), TEXT("SKM_KBU_Show16")) != 0) return nullptr;
	return LoadObject<USkeletalMesh>(nullptr, TEXT("/Game/KBU/Players/_M0Test/Kit26/SKM_KBU_Show16.SKM_KBU_Show16"), nullptr, LOAD_NoWarn | LOAD_Quiet);
}

bool OnePiece(const USkeletalMeshComponent* Part)
{
	const USkeletalMesh* Mesh = Part ? Part->GetSkeletalMeshAsset() : nullptr;
	return Mesh && (Mesh->GetName().EndsWith(TEXT("Show5")) || Mesh->GetName() == TEXT("SKM_KBU_Show9") || Mesh->GetName() == TEXT("SKM_KBU_Show10") || Mesh->GetName() == TEXT("SKM_KBU_Show11") || Mesh->GetName() == TEXT("SKM_KBU_Show14") || Mesh->GetName() == TEXT("SKM_KBU_Show16"));
}

// 옷을 따로 재단하고 비틀림 뼈와 보정 모프를 넣은 몸 (docs/33 부록). 전의 몸이 더 낫다는 판단으로 기본은 꺼 두고 -KbuNewBody 일 때만 쓴다. 구단 유니폼 그림은 전의 몸에 맞춰 그렸다
USkeletalMesh* FullBody(const TCHAR* Name)
{
	static const bool bNew = FParse::Param(FCommandLine::Get(), TEXT("KbuNewBody"));
	return !bNew || !OriginalKit() || !OriginalBody() ? nullptr : LoadObject<USkeletalMesh>(nullptr, *FString::Printf(TEXT("/Game/KBU/Players/_M0Test/AAA/%s.%s"), Name, Name), nullptr, LOAD_NoWarn | LOAD_Quiet);
}

bool IsFull(const USkeletalMeshComponent* Part)
{
	const USkeletalMesh* Mesh = Part ? Part->GetSkeletalMeshAsset() : nullptr;
	return Mesh && Mesh->GetRefSkeleton().FindBoneIndex(TEXT("spine_05")) != INDEX_NONE && Mesh->GetPathName().Contains(TEXT("/AAA/"));
}

UMaterialInterface* FullLook(const TCHAR* Slot)
{
	return LoadObject<UMaterialInterface>(nullptr, *FString::Printf(TEXT("/Game/KBU/Players/_M0Test/AAA/M_KBU_aaa_%s.M_KBU_aaa_%s"), Slot, Slot), nullptr, LOAD_NoWarn | LOAD_Quiet);
}

// 투수와 선수 절반은 긴 속옷 소매를 입고, 나머지는 맨팔이다. 색은 유니폼 깃과 같은 남색
void WearSleeves(USkeletalMeshComponent* Part, bool bLong)
{
	const int32 At = Part ? Part->GetMaterialIndex(TEXT("under")) : INDEX_NONE;
	if (At == INDEX_NONE)
	{
		return;
	}
	auto* Cloth = bLong ? LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/KBU/Players/_M0Test/Common/M_KBU_under5.M_KBU_under5"), nullptr, LOAD_NoWarn | LOAD_Quiet) : nullptr;
	Part->SetMaterial(At, Cloth ? Cloth : Part->GetMaterial(Part->GetMaterialIndex(TEXT("arm"))));
}

void WearOriginal(USkeletalMeshComponent* Part, bool bArm)
{
	if (IsFull(Part))
	{
		for (const TCHAR* Slot : {TEXT("shirt"), TEXT("pants")})
		{
			if (auto* Cloth = Cast<UMaterialInstanceDynamic>(Part->GetMaterial(Part->GetMaterialIndex(Slot))))
			{
				Cloth->SetTextureParameterValue(TEXT("Cloth"), LoadObject<UTexture2D>(nullptr, *FString::Printf(TEXT("/Game/KBU/Players/_M0Test/AAA/T_KBU_aaa_%s_D.T_KBU_aaa_%s_D"), Slot, Slot)));
				Cloth->SetVectorParameterValue(TEXT("Tint"), ClothTone(FLinearColor::White));
			}
		}
		if (bArm)
		{
			Part->SetMaterial(Part->GetMaterialIndex(TEXT("arm")), FullLook(TEXT("arm")));
		}
		return;
	}
	for (const TCHAR* Slot : {TEXT("shirt"), TEXT("pants"), TEXT("belt"), TEXT("leg"), TEXT("arm")})
	{
		const int32 At = Part->GetMaterialIndex(Slot);
		const FString Name = FCString::Strcmp(Slot, TEXT("belt")) == 0 ? TEXT("pants") : FCString::Strcmp(Slot, TEXT("pants")) == 0 && OnePiece(Part) ? TEXT("pants5") : Slot;
		if (auto* Cloth = At == INDEX_NONE ? nullptr : Cast<UMaterialInstanceDynamic>(Part->GetMaterial(At))) // 등번호를 그리는 옷 재질에 깨끗하게 다시 그린 원본 그림을 넣는다
		{
			if (auto* Clean = LoadObject<UTexture2D>(nullptr, *FString::Printf(TEXT("/Game/KBU/Players/_M0Test/Common/T_KBU_show_%s.T_KBU_show_%s"), *Name, *Name), nullptr, LOAD_NoWarn | LOAD_Quiet))
			{
				Cloth->SetTextureParameterValue(TEXT("Cloth"), Clean);
				Cloth->SetVectorParameterValue(TEXT("Tint"), ClothTone(FLinearColor::White));
				continue;
			}
		}
		if (auto* Look = At == INDEX_NONE || (!bArm && FCString::Strcmp(Slot, TEXT("arm")) == 0) ? nullptr : LoadObject<UMaterialInterface>(nullptr, *FString::Printf(TEXT("/Game/KBU/Players/_M0Test/Raw/M_KBU_raw_%s%s.M_KBU_raw_%s%s"), Slot, NewCut() ? TEXT("4") : TEXT(""), Slot, NewCut() ? TEXT("4") : TEXT("")), nullptr, LOAD_NoWarn | LOAD_Quiet))
		{
			Part->SetMaterial(At, Look);
		}
	}
}

// 투구 시계. -KbuPoseAt= 이면 그 시각에 멈춘다 (화면 확인용)
double PitchNow(const FKbuReplay& Replay)
{
	// 같은 다섯 자세를 한 장씩 비교할 때만 사용한다.
	static const bool bReview = FParse::Param(FCommandLine::Get(), TEXT("KbuReview7"));
	if (bReview && GWorld)
	{
		constexpr double Times[] = {-0.9333, -0.30, -0.0333, 0.0, 0.3667, -1.32};
		return Times[FMath::Clamp(FMath::FloorToInt(GWorld->GetTimeSeconds()), 0, 5)];
	}
	static const float Still = [] { float T = 100.0f; FParse::Value(FCommandLine::Get(), TEXT("KbuPoseAt="), T); return T; }();
	if (Still >= 99.0f && Still < 100.0f) // 99: 표의 시각마다 0.12초씩 멈춘다. 3초부터
	{
		return FKbuPose::PitchKey(FMath::FloorToInt((GWorld->GetTimeSeconds() - 3.0) / 0.12));
	}
	return Still < 50.0f ? Still : Replay.PitchClock();
}
constexpr double PlayerHeight = 183.0;
const char* const HeroId = "kbo:p68525"; // 한동희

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
	PlayerSun = CreateDefaultSubobject<UDirectionalLightComponent>(TEXT("PlayerKey"));
	PlayerSun->SetupAttachment(RootComponent);
	PlayerSun->SetIntensity(0.0f);
	PlayerSun->SetLightSourceAngle(1.2f);
	PlayerSun->SetSpecularScale(0.5f);
	PlayerSun->ForwardShadingPriority = -1;
	PlayerSun->SetAtmosphereSunLight(false);
	PlayerSun->SetLightingChannels(false, false, true);
	PlayerFill = CreateDefaultSubobject<UDirectionalLightComponent>(TEXT("PlayerFill"));
	PlayerFill->SetupAttachment(RootComponent);
	PlayerFill->SetIntensity(0.0f);
	PlayerFill->SetCastShadows(false);
	PlayerFill->SetSpecularScale(0.0f);
	PlayerFill->ForwardShadingPriority = -1;
	PlayerFill->SetAtmosphereSunLight(false);
	PlayerFill->SetLightingChannels(false, false, true);
	PlayerBounce = CreateDefaultSubobject<UDirectionalLightComponent>(TEXT("PlayerBounce"));
	PlayerBounce->SetupAttachment(RootComponent);
	PlayerBounce->SetIntensity(0.0f);
	PlayerBounce->SetCastShadows(false);
	PlayerBounce->SetSpecularScale(0.0f);
	PlayerBounce->ForwardShadingPriority = -1;
	PlayerBounce->SetAtmosphereSunLight(false);
	PlayerBounce->SetLightingChannels(false, false, true);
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
	// 입힌 선수 모형(MakeCrew, 로컬 에셋)은 마네킹의 기본 자세에 맞춰 조정했으므로 그때는 마네킹을 쓴다
	int32 Dressed = 1;
	FParse::Value(FCommandLine::Get(), TEXT("KbuCrew="), Dressed);
	if (!Dressed || !FPackageName::DoesPackageExist(TEXT("/Game/KBU/Players/_M0Test/Common/SKM_KBU_Pro")))
	{
		Body = LoadObject<USkeletalMesh>(nullptr, TEXT("/Game/Characters/KbuHuman/SKM_KbuHuman.SKM_KbuHuman"), nullptr, LOAD_NoWarn | LOAD_Quiet);
	}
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
	if (auto* Mesh = LoadObject<UStaticMesh>(nullptr, TEXT("/Game/KBU/Players/_M0Test/Common/SM_KBU_ball.SM_KBU_ball"), nullptr, LOAD_NoWarn | LOAD_Quiet)) // 실밥이 있는 공 (로컬 에셋)
	{
		Ball->SetStaticMesh(Mesh);
		Ball->SetMaterial(0, Mesh->GetMaterial(0));
		BallScale = 1.5;
		Ball->SetRelativeScale3D(FVector(1.5));
	}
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
	MakeCrew();
	MakeHero();
	FParse::Value(FCommandLine::Get(), TEXT("KbuPerf="), PerfLeft);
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
	FitResolution();
	uint64 Seed = FPlatformTime::Cycles64() % 1000000 + 1;
	uint32 Away = 0;
	uint32 Home = 1;
	int32 Number = 0;
	FParse::Value(Cmd, TEXT("KbuSeed="), Seed);
	FParse::Value(Cmd, TEXT("KbuNight="), Session->FriendlyTime);
	FParse::Value(Cmd, TEXT("KbuPadLook="), Session->PadLook); // 화면 확인용: 1 Xbox, 2 PS, 3 스위치, 4 키보드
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
			if (HeroMode == 1 || HeroMode == 3) // 한동희가 타석에 서고 투수가 던지기 직전까지
			{
				for (int32 I = 0; I < 2000000 && !Session->Match()->Done(); ++I)
				{
					const FKbuReplay& Replay = Session->Match()->Replay();
					if (Replay.CaughtUp())
					{
						FPlatformProcess::Sleep(0.001f);
					}
					Session->Match()->Tick(1.0 / 60.0);
					const auto Who = Replay.View().Batter.Player;
					if (Who.IsValid() && Session->Match()->Pack().GetPlayer(Who).sourceId == HeroId && Replay.View().Batter.bVisible && Replay.PitchClock() < -0.5 && !Replay.PlayRunning())
					{
						break;
					}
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
					if (Moment == TEXT("bottom")) // 말 공격: 원정 투수가 던지기 직전
					{
						if (Replay.Board().BattingTeam() == 1 && Replay.View().Batter.bVisible && Pitch < -0.5 && !Replay.PlayRunning() && !Replay.InningBreak()) break;
						continue;
					}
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
			if (!Moment.IsEmpty()) UE_LOG(LogKbuDirector, Display, TEXT("장면 %s: %d회 공격 %d, 투구 %.2f"), *Moment, Session->Match()->Replay().Board().Inning, Session->Match()->Replay().Board().BattingTeam(), Session->Match()->Replay().PitchClock());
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
#if WITH_EDITOR
	// 정지 비교 촬영에서는 비동기로 불러온 재질과 등번호가 준비된 뒤 첫 화면을 찍는다.
	if (Clock == 0.0f && !Shots.IsEmpty() && (PitchFilm() || FParse::Param(FCommandLine::Get(), TEXT("KbuReview7")) || FParse::Param(FCommandLine::Get(), TEXT("KbuTeamKit"))))
	{
		FAssetCompilingManager::Get().FinishAllCompilation();
	}
#endif
	const auto Club = GetGameInstance()->GetSubsystem<UKbuSession>()->Franchise();
	Clock += Weeks > 0 || BotGames > 0 || (Club && Club->Advancing() && !Current) ? 0.0f : DeltaSeconds; // 시즌 진행이 끝난 뒤부터 잰다
	if (ShotsTaken < Shots.Num() && Clock >= Shots[ShotsTaken])
	{
		if (FParse::Param(FCommandLine::Get(), TEXT("KbuOrbit14")))
		{
			OrbitHold = 7;
			FScreenshotRequest::RequestScreenshot(ShotDir / FString::Printf(TEXT("view%d_%02d.png"), int32(GFrameCounter % 8), ShotsTaken + 1), false, false);
		}
		else FScreenshotRequest::RequestScreenshot(ShotDir / FString::Printf(TEXT("shot_%02d.png"), ShotsTaken + 1), !FParse::Param(FCommandLine::Get(), TEXT("KbuNoUi")), false);
		++ShotsTaken;
		// 화면 확인용: -KbuShotCmds="명령;명령|명령" 은 사진 사이사이에 콘솔 명령을 실행한다 (효과를 하나씩 꺼서 원인 찾기)
		if (FString Line; FParse::Value(FCommandLine::Get(), TEXT("KbuShotCmds="), Line, false))
		{
			TArray<FString> Steps;
			Line.ParseIntoArray(Steps, TEXT("|"), false);
			ShotCmds = Steps.IsValidIndex(ShotsTaken - 1) ? Steps[ShotsTaken - 1] : FString();
		}
	}
	else if (!ShotCmds.IsEmpty()) // 사진이 찍힌 다음 화면부터
	{
		TArray<FString> Each;
		ShotCmds.ParseIntoArray(Each, TEXT(";"));
		for (const FString& One : Each)
		{
			GEngine->Exec(GetWorld(), *One);
		}
		ShotCmds.Reset();
	}
	else if (!Shots.IsEmpty() && ShotsTaken == Shots.Num() && Clock > Shots.Last() + (PitchFilm() ? 0.1f : 1.0f))
	{
		FPlatformMisc::RequestExit(false);
	}
}

// -KbuPerf=<초>: 처음 10초를 뺀 실제 프레임 시간을 적고 끝낸다
void AKbuDirector::MeasurePerf()
{
	const double Now = FPlatformTime::Seconds();
	if (PerfLeft <= 0.0)
	{
		return;
	}
	PerfStart = PerfStart > 0.0 ? PerfStart : Now;
	if (Now - PerfStart > 10.0 && PerfLast > 0.0)
	{
		PerfFrames.Add(static_cast<float>((Now - PerfLast) * 1000.0));
	}
	PerfLast = Now;
	if (Now - PerfStart > 10.0 + PerfLeft && PerfFrames.Num() > 0)
	{
		PerfFrames.Sort();
		const double Mid = PerfFrames[PerfFrames.Num() / 2];
		UE_LOG(LogKbuDirector, Display, TEXT("프레임 %d장: 중간 %.1fms (%.0f장/초), 느린 5%% %.1fms"), PerfFrames.Num(), Mid, 1000.0 / Mid, PerfFrames[PerfFrames.Num() * 95 / 100]);
		PerfLeft = 0.0;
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
		Fill->SetLightingChannels(true, !bNight, bNight && !bHall);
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
	// 선수는 2번 채널만 받는다. 해와 조명탑은 그대로 비추고(그래야 땅에 그림자가 진다) 같은 방향의 빛을 모자란 만큼 더한다. 그늘을 지우는 앞뒤 보조 빛은 받지 않는다
	Sun->SetLightingChannels(true, true, true);
	Flood->SetLightingChannels(true, !bNight, true);
	float Gain = 1.8f;
	FParse::Value(FCommandLine::Get(), TEXT("KbuKey="), Gain);
	const bool bDay = !bNight && !bHall;
	const UDirectionalLightComponent* From = bDay ? Sun : Flood;
	PlayerSun->SetRelativeRotation(From->GetRelativeRotation());
	PlayerSun->SetLightColor(FLinearColor(0.90f, 0.96f, 1.0f)); // 해의 노란빛만 남아 흰 옷이 누렇게 보이지 않게
	PlayerSun->SetIntensity((bDay ? Sun->Intensity : Flood->Intensity) * FMath::Max(0.0f, Gain - 1.0f));
	PlayerSun->SetCastShadows(!bDay || Sky == 0);
	PlayerSun->ContactShadowLength = 0.02f; // 깃과 소매, 허리띠 밑의 작은 그늘
	PlayerSun->MarkRenderStateDirty();
	float Back = 0.8f; // 1.4 는 앞뒤가 똑같이 밝아 옷이 납작했다
	FParse::Value(FCommandLine::Get(), TEXT("KbuFill="), Back);
	// 야간의 높은 주광과 같은 방위로 반사광을 두면 등판 한쪽은 어느 빛도 받지 못한다.
	// 선수 전용 채널에서만 세 방향을 나눠 비춘다.
	PlayerFill->SetRelativeRotation(FRotator(bDay ? -48.0 : -31.0, From->GetRelativeRotation().Yaw + (bDay ? 140.0 : 124.0), 0.0));
	PlayerFill->SetIntensity(From->Intensity * Back);
	PlayerFill->SetLightColor(FLinearColor(0.80f, 0.90f, 1.0f)); // 그늘은 하늘빛을 받아 조금 푸르다
	static const float FloorShare = [] { float Value = 0.32f; FParse::Value(FCommandLine::Get(), TEXT("KbuBounce="), Value); return Value; }();
	PlayerBounce->SetRelativeRotation(FRotator(bDay ? 42.0 : 28.0, From->GetRelativeRotation().Yaw - (bDay ? 0.0 : 117.0), 0.0)); // 아래에서 위로: 해를 등진 아래쪽 면이 진흙처럼 까매지지 않게
	PlayerBounce->SetLightColor(FLinearColor(0.86f, 0.94f, 1.0f));
	PlayerBounce->SetIntensity(From->Intensity * FloorShare * (bDay ? 1.0f : 1.32f));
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

// 수비 자리마다 쓰는 글러브 (0 투수, 1 포수, 2 1루수, 3 내야, 4 외야)
static int32 MittKind(int32 I) { return I < 3 ? I : I < 6 ? 3 : 4; }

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
		if (P.bVisible && P.Player.IsValid() && Crew.IsValidIndex(I) && Crew[I] &&
			Crew[I]->GetSkeletalMeshAsset() && Crew[I]->GetSkeletalMeshAsset()->GetName() == TEXT("SKM_KBU_Show16"))
		{
			FSurfaceWear& State = SurfaceWear.FindOrAdd(P.Player.value);
			if (Shown == &Current->Replay())
			{
				// 흙 위 접촉은 한 장면에 한 번만 적립한다. 다시보기는 읽기 전용이다.
				if ((bSlide || bDive) && OnDirt(At) && State.LastContact != Replay.SceneIndex())
				{
					State.Dirt = FMath::Min(1.0f, State.Dirt + (bSlide ? 0.52f : 0.28f));
					State.LastContact = Replay.SceneIndex();
				}
				const float Run = FMath::Clamp(float(Motions[I].Speed / 750.0), 0.f, 1.f);
				const float Effort = I == 0 && FMath::Abs(Replay.PitchClock()) < 0.45 ? 0.025f : 0.0f;
				State.Sweat = FMath::Min(0.65f, State.Sweat + DeltaSeconds * (Run * 0.035f + Effort));
			}
			// 실제 값이 바뀔 때만 해당 재질 두 개를 갱신한다.
			const int32 Level = FMath::RoundToInt(State.Sweat * 40.0f);
			const int32 Code = FMath::RoundToInt(State.Dirt * 100.0f) * 100 + Level;
			if (LastWear[I] != Code)
			{
				auto Update = [&](const TCHAR* Slot, const TCHAR* Key, float Value)
				{
					const int32 Idx = Crew[I]->GetMaterialIndex(Slot);
					if (Idx == INDEX_NONE) return;
					auto* MID = Cast<UMaterialInstanceDynamic>(Crew[I]->GetMaterial(Idx));
					if (!MID && Value > 0.0f) MID = Crew[I]->CreateDynamicMaterialInstance(Idx);
					if (MID) MID->SetScalarParameterValue(Key, Value);
				};
				Update(TEXT("pants"), TEXT("DirtAmount"), State.Dirt);
				Update(TEXT("head"), TEXT("SweatAmount"), float(Level) / 40.0f);
				LastWear[I] = Code;
			}
		}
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
	LastWear[I] = INDEX_NONE;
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
	PaintBack(I);
	if (Gloves.IsValidIndex(I)) // 글러브는 던지지 않는 손에
	{
		const bool bLeft = P.throws == kbu::domain::Hand::Left;
		Gloves[I]->AttachToComponent(Crew.IsValidIndex(I) ? Crew[I].Get() : Pawns[I].Get(), FAttachmentTransformRules::SnapToTargetNotIncludingScale, bLeft ? TEXT("hand_r") : TEXT("hand_l"));
		Gloves[I]->SetRelativeLocation(FVector(bLeft ? -11.0 : 11.0, 0.0, 0.0)); // 손 뼈의 X 가 손가락 쪽 (오른손은 반대)
		if (Crew.IsValidIndex(I))
		{
			Gloves[I]->SetStaticMesh(Mitts[MittKind(I) * 2 + (bLeft ? 1 : 0)]);
			Gloves[I]->EmptyOverrideMaterials(); // 글러브마다 제 가죽 그림을 쓴다
			if (auto* Dark = I == 0 ? LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/KBU/Players/_M0Test/Common/M_KBU_g27_PitcherDark.M_KBU_g27_PitcherDark"), nullptr, LOAD_NoWarn | LOAD_Quiet) : nullptr) // 투수 글러브는 짙은 갈색
			{
				Gloves[I]->SetMaterial(0, Dark);
			}
			if (auto* Anim = Cast<UKbuHeroAnim>(Crew[I]->GetAnimInstance()))
			{
				Anim->Mitt = bLeft ? 0 : 1;
			}
			Fits.Add(Gloves[I], MittAt[(bLeft ? 1 : 0) + (IsFull(Crew[I]) ? 2 : 0)]);
			FitFor[I] = FVector::ZeroVector;
		}
		else if (bGloveMesh)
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
	const bool bBuild = Crew.IsValidIndex(I) && Crew[I] && Crew[I]->GetSkeletalMeshAsset() && Crew[I]->GetSkeletalMeshAsset()->GetName() == TEXT("SKM_KBU_Show16");
	if (bBuild)
	{
		const double Ratio = Wide / Tall - 1.0;
		Crew[I]->SetMorphTarget(TEXT("Build_Strong"), float(FMath::Clamp(Ratio / 0.14, 0.0, 1.0)));
		Crew[I]->SetMorphTarget(TEXT("Build_Lean"), float(FMath::Clamp(-Ratio / 0.08, 0.0, 1.0)));
	}
	const double Width = bBuild ? FMath::Lerp(Tall, Wide, 0.48) : Wide;
	Pawns[I]->SetRelativeScale3D(FVector(Width, Width, Tall));
}

// 등판에 이름과 번호를 그린다. 옷의 세 번째 UV 가 등 가운데 36cm 정사각형이다
void AKbuDirector::PaintBack(int32 I)
{
	if (!Crew.IsValidIndex(I) || ShownTeam < 0 || !FApp::CanEverRender())
	{
		return;
	}
	constexpr double Px = 512.0 / 36.0; // 1cm
	const FKbuKit& Kit = Kits[I < 9 ? 1 - ShownTeam : ShownTeam];
	const FLinearColor Navy(0.012f, 0.018f, 0.055f); // 받은 원본 옷에는 남색 글자
	auto Canvas = SNew(SConstraintCanvas);
	auto Put = [&Canvas](double X, double Y, double W, double H, const TSharedRef<SWidget>& What)
	{
		Canvas->AddSlot().Offset(FMargin(X, Y, W, H)).Alignment(FVector2D(0.5, 0.5))[What];
	};
	static const TSharedPtr<const FCompositeFont> Thick = []() -> TSharedPtr<const FCompositeFont> // 엔진 기본 글꼴에는 굵은 한글이 없다
	{
		const FString Path = FPlatformMisc::GetEnvironmentVariable(TEXT("WINDIR")) / TEXT("Fonts/malgunbd.ttf");
		return FPaths::FileExists(Path) ? MakeShared<FStandaloneCompositeFont>(NAME_None, Path, EFontHinting::None, EFontLoadingPolicy::LazyLoad) : TSharedPtr<const FCompositeFont>();
	}();
	const bool bSample = PitchFilm() && I == 0;
	const FString Name = bSample ? FString(TEXT("한결")) : NameTexts[I]->GetText().ToString();
	static const bool bLegacy = FParse::Param(FCommandLine::Get(), TEXT("KbuLegacy7"));
	const bool bUniform16 = OriginalKit() && Crew.IsValidIndex(I) && Crew[I] && Crew[I]->GetSkeletalMeshAsset() && Crew[I]->GetSkeletalMeshAsset()->GetName() == TEXT("SKM_KBU_Show16");
	const bool bKit26 = !OriginalKit() && Kit.Shirt && Kit.Shirt->GetName().Contains(TEXT("kit26")); // 2026년 구단 옷
	const bool bDoosan26 = bKit26 || (!OriginalKit() && Kit.Shirt && Kit.Shirt->GetName().Contains(TEXT("doosan26"))); // 이름 글자가 크고 넓게 벌어진다
	const double BaseGap = bUniform16 ? 5.4 : OriginalKit() ? 7.0 : Kit.NameGap;
	const double Gap = FMath::Min(bLegacy || bDoosan26 ? BaseGap : FMath::Min(BaseGap, OriginalKit() ? 6.55 : 5.9), 25.0 / FMath::Max(1, Name.Len() - 1));
	// 36cm 등판에서 긴 이름은 글자 폭까지 줄이고 등번호 위 여백을 확보한다.
	const int32 Size = bDoosan26 ? FMath::Min(68, FMath::FloorToInt(Gap * Px * 0.62)) : bLegacy ? (OriginalKit() ? 62 : 46) : FMath::Min(bUniform16 ? 74 : OriginalKit() ? 67 : 54, FMath::Max(1, FMath::FloorToInt(Gap * Px * 0.73)));
	for (int32 K = 0; K < Name.Len(); ++K) // 이름은 활 모양으로 휜다
	{
		const double Radius = UseSeam8() && !bDoosan26 ? FMath::Max(Kit.NameRadius, 54.0) : Kit.NameRadius;
		const double Turn = (K - (Name.Len() - 1) * 0.5) * Gap / Radius;
		auto Letter = SNew(STextBlock).Text(FText::FromString(Name.Mid(K, 1))).Font(Thick ? FSlateFontInfo(Thick, Size, NAME_None, OriginalKit() ? FFontOutlineSettings(2, Navy) : FFontOutlineSettings()) : FCoreStyle::GetDefaultFontStyle("Bold", bLegacy ? 46 : Size)).ColorAndOpacity(OriginalKit() ? Navy : Kit.NameInk).Justification(ETextJustify::Center);
		Letter->SetRenderTransformPivot(FVector2D(0.5, 0.5));
		Letter->SetRenderTransform(FSlateRenderTransform(FQuat2D(static_cast<float>(Turn))));
		Put(256.0 + FMath::Sin(Turn) * Radius * Px, ((bLegacy ? 10.4 : 9.8) + (1.0 - FMath::Cos(Turn)) * Radius) * Px, OriginalKit() ? 160.0 : bDoosan26 ? 140.0 : 90.0, OriginalKit() ? 136.0 : bDoosan26 ? 130.0 : bLegacy ? 78.0 : 94.0, Letter);
	}
	const FString Number = bSample ? FString(TEXT("58")) : NumberTexts[I]->GetText().ToString();
	const bool bTailored = UseSeam8() && OnePiece(Crew[I]);
	const double Tall = (bKit26 ? 20.5 : bDoosan26 ? 18.6 : bUniform16 ? 17.1 : bTailored ? 18.3 : 19.8) * Px;
	const double Wide = (bKit26 ? 11.4 : bDoosan26 ? 11.8 : bUniform16 ? 8.6 : bTailored ? 9.6 : 11.0) * Px;
	auto Span = [&Number, Wide, bKit26](int32 K) { return bKit26 && Number[K] == TEXT('1') ? Wide * 0.76 : Wide * 0.98; }; // 1은 폭이 좁다
	double Total = 0.0, Along = 0.0;
	for (int32 K = 0; K < Number.Len(); ++K) Total += Span(K);
	for (int32 K = 0; K < Number.Len() && Kit.Digits.IsValidIndex(Number[K] - TEXT('0')); ++K)
	{
		Along += Span(K);
		Put(256.0 + Along - Span(K) * 0.5 - Total * 0.5, (bKit26 ? 15.4 : bDoosan26 ? 16.4 : bTailored ? 15.4 : 14.6) * Px + Tall * 0.5, Wide, Tall, SNew(SImage).Image(Kit.Digits[Number[K] - TEXT('0')].Get()).ColorAndOpacity(OriginalKit() ? Navy : Kit.DigitInk));
	}
	Repaint[I] = Kit.Number && Kit.Number->GetResource() && !Kit.Number->IsDefaultTexture() ? FMath::Max(0, Repaint[I] - 1) : 3; // 번호 그림이 준비되면 다시 그린다
	if (!Backs[I])
	{
		Backs[I] = FWidgetRenderer::CreateTargetFor(FVector2D(512.0, 512.0), TF_Trilinear, true);
		Backs[I]->AddressX = Backs[I]->AddressY = TA_Clamp; // 등판 밖으로 되풀이되지 않게
		Backs[I]->UpdateResource();
	}
	FWidgetRenderer Renderer(true);
	Renderer.DrawWidget(Backs[I], Canvas, FVector2D(512.0, 512.0), 0.0f);
	if (bKit26 && Kit.FrontTall > 0.0) // 가슴 번호. 번호판 16x10cm, 1cm = 32점
	{
		auto Plate = SNew(SConstraintCanvas);
		const double High = Kit.FrontTall / 18.6 * 20.5 * 32.0, Broad = High * 11.4 / 20.5;
		double Sum = 0.0, Run = 0.0;
		for (int32 K = 0; K < Number.Len(); ++K) Sum += Span(K) / Wide * Broad;
		for (int32 K = 0; K < Number.Len() && Kit.Digits.IsValidIndex(Number[K] - TEXT('0')); ++K)
		{
			const double Step = Span(K) / Wide * Broad;
			Run += Step;
			Plate->AddSlot().Offset(FMargin(256.0 + Run - Step * 0.5 - Sum * 0.5, 160.0, Broad, High)).Alignment(FVector2D(0.5, 0.5))[SNew(SImage).Image(Kit.Digits[Number[K] - TEXT('0')].Get()).ColorAndOpacity(Kit.DigitInk)];
		}
		if (!Fronts[I])
		{
			Fronts[I] = FWidgetRenderer::CreateTargetFor(FVector2D(512.0, 320.0), TF_Trilinear, true);
			Fronts[I]->AddressX = Fronts[I]->AddressY = TA_Clamp;
			Fronts[I]->UpdateResource();
		}
		Renderer.DrawWidget(Fronts[I], Plate, FVector2D(512.0, 320.0), 0.0f);
	}
	if (bKit26)
	{
		WearFront(Crew[I], Kit, Fronts[I]);
	}
	if (auto* Cloth = Cast<UMaterialInstanceDynamic>(Crew[I]->GetMaterial(Crew[I]->GetMaterialIndex(TEXT("shirt")))))
	{
		Cloth->SetTextureParameterValue(TEXT("Back"), Backs[I]);
	}
}

// 2026년 옷은 가슴 번호까지 그리는 재질을 쓴다. 번호가 없는 옷이면 그 자리를 비운다
void AKbuDirector::WearFront(USkeletalMeshComponent* Who, const FKbuKit& Kit, UTextureRenderTarget2D* Front)
{
	if (!FrontCloth)
	{
		FrontCloth = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/KBU/Players/_M0Test/Kit26/M_KBU_kit26_shirt.M_KBU_kit26_shirt"), nullptr, LOAD_NoWarn | LOAD_Quiet);
	}
	const int32 At = Who ? Who->GetMaterialIndex(TEXT("shirt")) : INDEX_NONE;
	if (!FrontCloth || At == INDEX_NONE)
	{
		return;
	}
	auto* Cloth = Cast<UMaterialInstanceDynamic>(Who->GetMaterial(At));
	if (!Cloth || Cloth->Parent != FrontCloth)
	{
		if (!Cloth || !Cloth->Parent || Cloth->Parent->GetName() != TEXT("M_KBU_kit_shirt4"))
		{
			return; // 다른 몸의 재질은 그대로 둔다
		}
		Cloth = Who->CreateDynamicMaterialInstance(At, FrontCloth);
		Cloth->SetVectorParameterValue(TEXT("Tint"), ClothTone(FLinearColor::White));
	}
	Cloth->SetTextureParameterValue(TEXT("Cloth"), Kit.Shirt);
	const bool bNumber = Front && Kit.FrontTall > 0.0;
	UTexture* Empty = nullptr;
	FrontCloth->GetTextureParameterValue(FMaterialParameterInfo(TEXT("Front")), Empty);
	Cloth->SetTextureParameterValue(TEXT("Front"), bNumber ? static_cast<UTexture*>(Front) : Empty);
	Cloth->SetVectorParameterValue(TEXT("FrontU"), Kit.FrontU);
	Cloth->SetVectorParameterValue(TEXT("FrontV"), Kit.FrontV);
}

// 구단과 홈·원정에 맞는 옷을 고른다. 그림이 없는 구단은 무늬 없는 옷에 구단 색 이름·번호
void AKbuDirector::ReadKits()
{
	const kbu::TeamId Teams[2] = {Current->Setup().away.team, Current->Setup().home.team};
	const FString Dir = TEXT("/Game/KBU/Players/_M0Test/Common/");
	auto Get = [&Dir]<typename T>(const FString& Name, T*) { return LoadObject<T>(nullptr, *(Dir + Name + TEXT(".") + Name), nullptr, LOAD_NoWarn | LOAD_Quiet); };
	auto Image = [&Get](const FString& Name) { return Get(TEXT("T_KBU_") + Name, static_cast<UTexture2D*>(nullptr)); };
	for (int32 T = 0; T < 2; ++T)
	{
		FKbuKit& Kit = Kits[T];
		Kit = FKbuKit();
		const FString Id = KbuToFString(Current->Pack().GetTeam(Teams[T]).sourceId);
		const TCHAR* Side = T == 1 ? TEXT("home") : TEXT("away");
		for (const TCHAR* Key : {TEXT("lotte"), TEXT("doosan")})
		{
			if (!Id.Contains(Key))
			{
				continue;
			}
			Kit.Shirt = Image(FString::Printf(TEXT("%s_shirt_%s"), Key, Side));
			Kit.Pants = Image(FString::Printf(TEXT("%s_pants"), Key));
			Kit.Trousers = Image(FString::Printf(TEXT("%s_pants5"), Key));
			Kit.Number = Image(FString::Printf(TEXT("%s_digits_%s"), Key, Side));
			Kit.Cap = Get(FString::Printf(TEXT("M_KBU_cap_%s"), Key), static_cast<UMaterialInterface*>(nullptr));
			Kit.Helmet[0] = Get(FString::Printf(TEXT("SM_KBU_helmet_%s_R"), Key), static_cast<UStaticMesh*>(nullptr));
			Kit.Helmet[1] = Get(FString::Printf(TEXT("SM_KBU_helmet_%s_L"), Key), static_cast<UStaticMesh*>(nullptr));
			Kit.NameInk = T == 1 ? FLinearColor(FColor(19, 22, 48)) : FLinearColor(FColor(250, 250, 250));
			Kit.NameGap = Key[0] == TEXT('l') ? 7.0 : 8.6;
			Kit.NameRadius = Key[0] == TEXT('l') ? 42.0 : 32.0;
			// 두산 홈: 실제 2025~26 유니폼 사진대로 다시 그린 옷 (-KbuOldDoosan 이면 전의 옷)
			if (Key[0] == TEXT('d') && T == 1 && !FParse::Param(FCommandLine::Get(), TEXT("KbuOldDoosan")))
			{
				if (auto* Shirt = Image(TEXT("doosan26_shirt_home")))
				{
					Kit.Shirt = Shirt;
					Kit.Pants = Image(TEXT("doosan26_pants"));
					Kit.Trousers = Image(TEXT("doosan26_pants5"));
					Kit.Number = Image(TEXT("doosan26_digits_home"));
					Kit.NameGap = 12.3;
					if (auto* Cap = Get(TEXT("M_KBU_cap_doosan26"), static_cast<UMaterialInterface*>(nullptr))) Kit.Cap = Cap;
				}
			}
		}
		// 2026년 10개 구단 옷 (-KbuOldKits 이면 전의 옷). 두산 홈은 위의 옷을 그대로 쓴다
		struct FLook { const TCHAR* Team; const TCHAR* Key; FColor Home, Away, Alt; };
		static const FLook Looks[] = {
			{TEXT("lg"), TEXT("lg"), FColor(28, 28, 31), FColor(250, 250, 250), FColor(28, 28, 31)}, {TEXT("hanwha"), TEXT("hh"), FColor(28, 34, 52), FColor(28, 34, 52), FColor(246, 249, 252)},
			{TEXT("ssg"), TEXT("ssg"), FColor(26, 28, 32), FColor(250, 250, 250), FColor(24, 26, 36)}, {TEXT("kia"), TEXT("kia"), FColor(27, 27, 29), FColor(250, 250, 250), FColor(27, 27, 29)},
			{TEXT("samsung"), TEXT("ss"), FColor(28, 72, 158), FColor(250, 250, 250), FColor(248, 249, 252)}, {TEXT("nc"), TEXT("nc"), FColor(28, 60, 104), FColor(250, 250, 250), FColor(212, 170, 124)},
			{TEXT("kt"), TEXT("kt"), FColor(24, 24, 27), FColor(250, 250, 250), FColor(238, 236, 244)}, {TEXT("kiwoom"), TEXT("kw"), FColor(84, 22, 46), FColor(250, 250, 250), FColor(247, 234, 208)},
			{TEXT("lotte"), TEXT("lt"), FColor(31, 39, 65), FColor(250, 250, 250), FColor(27, 28, 33)}, {TEXT("doosan"), TEXT("ds"), FColor(19, 22, 48), FColor(250, 250, 250), FColor(240, 242, 247)}};
		// 가슴 번호 자리: 옷 UV 를 번호판 UV 로 옮기는 값과 높이 (tools 의 game26.py 가 잰 값)
		struct FChest { const TCHAR* Key; FLinearColor U, V; double Tall; };
		static const FChest Chests[] = {
			{TEXT("hh"), FLinearColor(3.51542f, 6.72318f, -5.61171f, 0.00000f), FLinearColor(-10.74664f, 4.94029f, -1.51512f, 0.00000f), 7.7},
			{TEXT("hh_a"), FLinearColor(3.96115f, 6.29352f, -5.31203f, 0.00000f), FLinearColor(-11.16218f, 5.13793f, -1.96534f, 0.00000f), 7.7},
			{TEXT("kia"), FLinearColor(3.75549f, 6.34716f, -5.41103f, 0.00000f), FLinearColor(-10.93082f, 5.05848f, -1.75830f, 0.00000f), 8.6},
			{TEXT("kia_a"), FLinearColor(3.75549f, 6.34716f, -5.41103f, 0.00000f), FLinearColor(-10.93082f, 5.05848f, -1.75830f, 0.00000f), 8.6},
			{TEXT("ds_a"), FLinearColor(3.94669f, -6.26619f, 0.51737f, 0.00000f), FLinearColor(11.32240f, 4.81896f, -11.64266f, 0.00000f), 8.1},
			{TEXT("kia_t"), FLinearColor(3.91906f, 6.23281f, -5.31879f, 0.00000f), FLinearColor(-11.07354f, 5.11213f, -1.89836f, 0.00000f), 8.4},
			{TEXT("ds_t"), FLinearColor(4.01153f, 6.23670f, -5.27294f, 0.00000f), FLinearColor(-11.21123f, 5.15104f, -2.00860f, 0.00000f), 7.4},
			{TEXT("lt_t"), FLinearColor(3.98672f, 6.26506f, -5.29255f, 0.00000f), FLinearColor(-11.18724f, 5.14492f, -1.98722f, 0.00000f), 7.4},
			{TEXT("hh_t"), FLinearColor(3.79700f, 6.39358f, -5.41829f, 0.00000f), FLinearColor(-10.98302f, 5.07522f, -1.80296f, 0.00000f), 8.2},
		};
		// -KbuAlt=home|away|both: 그 편이 얼트 유니폼을 입는다
		FString AltSide;
		FParse::Value(FCommandLine::Get(), TEXT("KbuAlt="), AltSide);
		const bool bAlt = AltSide == TEXT("both") || AltSide == Side;
		for (const FLook& Look : Looks)
		{
			if (Id != FString(TEXT("kbo:team_")) + Look.Team || FParse::Param(FCommandLine::Get(), TEXT("KbuOldKits")))
			{
				continue;
			}
			auto Load = [&Look]<typename T>(const TCHAR* Kind, const TCHAR* Tail, T*)
			{
				const FString Name = FString::Printf(TEXT("%s_KBU_kit26_%s%s"), Kind, Look.Key, Tail);
				return LoadObject<T>(nullptr, *FString::Printf(TEXT("/Game/KBU/Players/_M0Test/Kit26/%s.%s"), *Name, *Name), nullptr, LOAD_NoWarn | LOAD_Quiet);
			};
			const FString Tail = bAlt ? TEXT("_t") : T == 1 ? TEXT("") : TEXT("_a");
			auto Paint = [&Load, &Tail](const TCHAR* What) { return Load(TEXT("T"), *(Tail + TEXT("_") + What), static_cast<UTexture2D*>(nullptr)); };
			auto Coat = [&Load, &Tail](const TCHAR* What) // 얼트·원정 전용 재질이 없으면 구단 것
			{
				auto* Own = !Tail.IsEmpty() ? Load(TEXT("M"), *(Tail + TEXT("_") + What), static_cast<UMaterialInterface*>(nullptr)) : nullptr;
				return Own ? Own : Load(TEXT("M"), *(FString(TEXT("_")) + What), static_cast<UMaterialInterface*>(nullptr));
			};
			Kit.Shell = Coat(TEXT("helmet"));
			Kit.Under = Coat(TEXT("under"));
			Kit.Brim = Coat(TEXT("brim"));
			Kit.Decal = Coat(TEXT("decal"));
			if (Kit.Decal) // 앞 로고 판이 달린 헬멧
			{
				for (int32 Hand = 0; Hand < 2; ++Hand)
				{
					if (auto* Mesh = Get(Hand ? TEXT("SM_KBU_helmet_logo_L") : TEXT("SM_KBU_helmet_logo_R"), static_cast<UStaticMesh*>(nullptr))) Kit.Helmet[Hand] = Mesh;
				}
			}
			if (auto* Shirt = Paint(TEXT("shirt")))
			{
				Kit.Shirt = Shirt;
				Kit.Pants = Paint(TEXT("pants"));
				Kit.Trousers = Paint(TEXT("pants5"));
				Kit.Number = Paint(TEXT("digits"));
				Kit.NameInk = FLinearColor(bAlt ? Look.Alt : T == 1 ? Look.Home : Look.Away);
				Kit.DigitInk = FLinearColor::White;
				Kit.NameGap = 9.6;
				Kit.NameRadius = 40.0;
				for (const FChest& Spot : Chests)
				{
					if (Look.Key + Tail == Spot.Key)
					{
						Kit.FrontU = Spot.U;
						Kit.FrontV = Spot.V;
						Kit.FrontTall = Spot.Tall;
					}
				}
			}
			if (auto* Cap = Coat(TEXT("cap"))) Kit.Cap = Cap;
		}
		if (!Kit.Shirt || !Kit.Number)
		{
			Kit = FKbuKit();
			Kit.Number = Image(TEXT("block_digits"));
			Kit.NameInk = Kit.DigitInk = TeamColor(Current->Pack(), Teams[T]);
		}
		for (int32 N = 0; N < 10 && Kit.Number; ++N)
		{
			auto Brush = MakeShared<FSlateBrush>();
			Brush->SetResourceObject(Kit.Number);
			Brush->ImageSize = FVector2D(240.0, 432.0);
			Brush->DrawAs = ESlateBrushDrawType::Image;
			Brush->SetUVRegion(FBox2f(FVector2f(N * 0.1f, 0.0f), FVector2f((N + 1) * 0.1f, 1.0f)));
			Kit.Digits.Add(Brush);
		}
	}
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
	if (Crew.Num())
	{
		ReadKits();
	}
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
		if (Crew.IsValidIndex(I))
		{
			const FKbuKit& Kit = Kits[Team];
			for (const auto& [Slot, Look] : {MakeTuple(TEXT("shirt"), Kit.Shirt), MakeTuple(TEXT("pants"), OnePiece(Crew[I]) ? Kit.Trousers : Kit.Pants), MakeTuple(TEXT("belt"), Kit.Pants)})
			{
				const int32 At = Crew[I]->GetMaterialIndex(Slot);
				if (At == INDEX_NONE || (IsFull(Crew[I]) && FCString::Strcmp(Slot, TEXT("belt")) == 0))
				{
					continue;
				}
				if (auto* Cloth = Cast<UMaterialInstanceDynamic>(Crew[I]->GetMaterial(At)))
				{
					if (Look)
					{
						Cloth->SetTextureParameterValue(TEXT("Cloth"), Look);
					}
					else if (UTexture* Usual = nullptr; Cloth->Parent->GetTextureParameterValue(FMaterialParameterInfo(TEXT("Cloth")), Usual))
					{
						Cloth->SetTextureParameterValue(TEXT("Cloth"), Usual);
					}
					Cloth->SetVectorParameterValue(TEXT("Tint"), ClothTone(Look || Team == 1 ? FLinearColor::White : FLinearColor(0.36f, 0.37f, 0.40f))); // 그림이 없는 구단의 원정은 회색
				}
			}
			if (CrewCaps.IsValidIndex(I) && CrewCaps[I])
			{
				auto* Woven = IsFull(Crew[I]) ? FullLook(TEXT("cap")) : nullptr;
				CrewCaps[I]->SetMaterial(0, Woven ? Woven : Kit.Cap && !OriginalKit() ? Kit.Cap.Get() : CrewCaps[I]->GetStaticMesh()->GetMaterial(0));
			}
			if (OriginalKit())
			{
				WearOriginal(Crew[I], I < 9);
			}
			WearSleeves(Crew[I], I == 0 || I % 2 == 1);
			if (const int32 At = Crew[I]->GetMaterialIndex(TEXT("under")); Kit.Under && !OriginalKit() && At != INDEX_NONE && (I == 0 || I % 2 == 1))
			{
				Crew[I]->SetMaterial(At, Kit.Under);
			}
			PaintBack(I);
		}
		if (Labels.IsValidIndex(I))
		{
			const FSlateColor Ink = Team == 1 || Crew.Num() ? Colors[Team] : FLinearColor(0.85f, 0.85f, 0.85f);
			NameTexts[I]->SetColorAndOpacity(Ink);
			NumberTexts[I]->SetColorAndOpacity(Ink);
			Labels[I]->RequestRedraw();
		}
	}
	if (auto* Trim = Chest ? Cast<UMaterialInstanceDynamic>(Chest->GetMaterial(FMath::Max(0, Chest->GetMaterialIndex(TEXT("trim"))))) : nullptr)
	{
		Trim->SetVectorParameterValue(TEXT("Color"), Colors[1 - Batting]);
	}
	for (int32 K = 0; K < Dyed.Num(); ++K)
	{
		const int32 Team = DyedPawn[K] < 9 ? 1 - Batting : Batting;
		Cast<UMaterialInstanceDynamic>(Dyed[K]->GetMaterial(FMath::Max(0, Dyed[K]->GetMaterialIndex(TEXT("trim")))))->SetVectorParameterValue(TEXT("Color"), Colors[Team]);
	}
}

bool AKbuDirector::BatsLeft(kbu::PlayerId Player) const
{
	using kbu::domain::BatSide;
	const BatSide Side = Current->Pack().GetPlayer(Player).bats;
	const auto Pitcher = Stage().Board().Pitcher;
	const bool bVsLeft = Pitcher.IsValid() && Current->Pack().GetPlayer(Pitcher).throws == kbu::domain::Hand::Left;
	return Side == BatSide::Left || (Side == BatSide::Switch && !bVsLeft);
}

// 마네킹마다 유니폼을 입은 선수 모형(받은 에셋)을 씌우고 장비를 그 몸에 맞춰 단다. -KbuCrew=0 이면 마네킹 그대로
void AKbuDirector::MakeCrew()
{
	int32 On = 1;
	FParse::Value(FCommandLine::Get(), TEXT("KbuCrew="), On);
	const FString Dir = TEXT("/Game/KBU/Players/_M0Test/Common/");
	auto Get = [&Dir]<typename T>(const FString& Name, T*) { return LoadObject<T>(nullptr, *(Dir + Name + TEXT(".") + Name), nullptr, LOAD_NoWarn | LOAD_Quiet); };
	auto Solid = [&Get](const TCHAR* Name) { return Get(FString(TEXT("SM_KBU_")) + Name, static_cast<UStaticMesh*>(nullptr)); };
	auto* Mesh = On && Body && Moves ? Get(TEXT("SKM_KBU_Pro"), static_cast<USkeletalMesh*>(nullptr)) : nullptr;
	auto* Cap = Solid(TEXT("pro_cap"));
	PlainHelmets[0] = Solid(TEXT("helmet_plain_R"));
	PlainHelmets[1] = Solid(TEXT("helmet_plain_L"));
	bool bMitts = true;
	const TCHAR* Kinds[] = {TEXT("Pitcher"), TEXT("Catcher"), TEXT("First"), TEXT("Infield"), TEXT("Outfield")};
	for (int32 K = 0; K < 5; ++K)
	{
		for (int32 H = 0; H < 2; ++H)
		{
			Mitts[K * 2 + H] = Solid(*FString::Printf(TEXT("g27_%s_%s"), Kinds[K], H == 0 ? TEXT("L") : TEXT("R")));
			if (!Mitts[K * 2 + H]) // 받은 글러브가 없으면 전에 만든 것
			{
				Mitts[K * 2 + H] = Solid(H == 0 ? TEXT("pro_pitchmitt_L") : TEXT("pro_pitchmitt_R"));
			}
			bMitts &= Mitts[K * 2 + H] != nullptr;
		}
	}
	if (!Mesh || !Cap || !PlainHelmets[0] || !PlainHelmets[1] || !bMitts)
	{
		return;
	}
	auto* Made = Mesh; // 장비는 받은 몸 그대로에 맞춰 만들었다
	if (auto* Fit = OriginalBody() ? nullptr : Get(TEXT("SKM_KBU_Fit"), static_cast<USkeletalMesh*>(nullptr))) // 관절 간격을 마네킹에 맞춘 몸
	{
		Mesh = Fit;
	}
	else if (auto* Show = TeamBody() ? TeamBody() : Get(BodyName(false), static_cast<USkeletalMesh*>(nullptr))) // 뼈대는 그대로, 몸을 두껍게 하고 바지를 신발까지 늘린 몸
	{
		Mesh = Show;
	}
	auto* Full = FullBody(TEXT("SKM_KBU_AAA"));
	if (Full)
	{
		Mesh = Full;
	}
	auto Rest = [Made, Full](FName Name, bool bFull = false) // 새 몸은 뼈의 축이 달라 제 뼈대에서 잰다
	{
		const FReferenceSkeleton& Bones = (bFull && Full ? Full : Made)->GetRefSkeleton();
		FTransform At = FTransform::Identity;
		for (int32 Bone = Bones.FindBoneIndex(Name); Bone != INDEX_NONE; Bone = Bones.GetParentIndex(Bone))
		{
			At = At * Bones.GetRefBonePose()[Bone];
		}
		return At;
	};
	auto Wear = [this, &Rest](USkeletalMeshComponent* Part, UStaticMesh* What, const TCHAR* Bone, int32 Pawn = INDEX_NONE, const FTransform& At = FTransform::Identity)
	{
		auto* Out = NewObject<UStaticMeshComponent>(this);
		Out->SetStaticMesh(What);
		Out->SetMobility(EComponentMobility::Movable);
		Out->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Out->SetupAttachment(Part, Part->DoesSocketExist(Bone) ? FName(Bone) : FName(FString(Bone) + TEXT("1")));
		Out->SetRelativeTransform(At.GetRelativeTransform(Rest(Bone, IsFull(Part))));
		Fits.Add(Out, Out->GetRelativeTransform());
		Out->RegisterComponent();
		if (Pawn != INDEX_NONE) // 구단 색으로 칠한다
		{
			Out->CreateDynamicMaterialInstance(FMath::Max(0, Out->GetMaterialIndex(TEXT("trim"))), Material); // 색 띠가 따로 있으면 그것만
			Dyed.Add(Out);
			DyedPawn.Add(Pawn);
		}
		return Out;
	};
	int32 Raw = 0;
	FParse::Value(FCommandLine::Get(), TEXT("KbuRaw="), Raw);
	auto* RawBody = Raw == 3 ? LoadObject<USkeletalMesh>(nullptr, TEXT("/Game/KBU/Players/_M0Test/Raw/SKM_KBU_RawTall.SKM_KBU_RawTall")) : nullptr; // 화면 확인용: 받은 모델 원본으로 경기
	auto Clothe = [this, Mesh, Made, RawBody](USkeletalMeshComponent* Pawn)
	{
		auto* Part = NewObject<USkeletalMeshComponent>(this);
		Part->SetSkeletalMesh(RawBody && Pawns.Contains(Pawn) ? RawBody : Pawn == Pawns[1] && OriginalBody() ? Made : Mesh); // 포수 정강이 보호대는 짧은 바지에 맞춰 만들었다
		Part->SetBoundsScale(Pawn == Pawns[0] ? 14.0f : 2.5f); // 투수는 던지며 제자리에서 2m 가까이 나간다. 좁으면 가까운 화면에서 사라진다
		Part->SetMobility(EComponentMobility::Movable);
		Part->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Part->SetupAttachment(Pawn);
		Part->RegisterComponent();
		Part->SetAnimInstanceClass(UKbuHeroAnim::StaticClass());
		if (auto* Anim = Cast<UKbuHeroAnim>(Part->GetAnimInstance()))
		{
			Anim->Source = Pawn;
		}
		Part->AddTickPrerequisiteComponent(Pawn);
		Pawn->AddTickPrerequisiteActor(this);
		Pawn->SetHiddenInGame(true);
		Pawn->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones;
		for (const TCHAR* Slot : {TEXT("shirt"), TEXT("pants"), TEXT("belt")})
		{
			if (const int32 At = Part->GetMaterialIndex(Slot); At != INDEX_NONE)
			{
				Part->CreateDynamicMaterialInstance(At, Part->GetMaterial(At));
			}
		}
		return Part;
	};
	for (int32 H = 0; H < 2; ++H)
	{
		MittAt[H] = FTransform::Identity.GetRelativeTransform(Rest(H == 0 ? TEXT("hand_l") : TEXT("hand_r")));
		MittAt[H + 2] = FTransform::Identity.GetRelativeTransform(Rest(H == 0 ? TEXT("hand_l") : TEXT("hand_r"), true));
	}
	// 헬멧은 다른 머리(꼭대기 187.7)에 맞춰 만들었다. 이 머리의 꼭대기 183.0, 앞뒤 가운데에 맞춘다
	const FTransform HelmetAt(FRotator::ZeroRotator, FVector(0.0, -3.1, 183.4 - 187.7 * 0.96), FVector(0.96));
	for (int32 I = 0; I < Pawns.Num(); ++I)
	{
		auto* Pawn = CastChecked<USkeletalMeshComponent>(Pawns[I]);
		const TArray<TObjectPtr<USceneComponent>> Gear = Pawn->GetAttachChildren();
		auto* Part = Clothe(Pawn);
		if (UseSeam8() && OnePiece(Part))
		{
			// 근접 투수와 타자는 화면 크기가 바뀌어도 보정 모프가 있는 원본 단계로 유지한다.
			if (I == 0 || I == 9) Part->SetForcedLOD(1);
			const int32 Slot = Part->GetMaterialIndex(TEXT("shirt"));
			if (OriginalKit() && Slot != INDEX_NONE)
			{
				if (auto* Cloth = Get(Part->GetSkeletalMeshAsset()->GetName() == TEXT("SKM_KBU_Show16") ? TEXT("M_KBU_Weave16B") : TEXT("M_KBU_Seam8"), static_cast<UMaterialInterface*>(nullptr)))
				{
					Part->CreateDynamicMaterialInstance(Slot, Cloth);
					if (Part->GetSkeletalMeshAsset()->GetName() == TEXT("SKM_KBU_Show16"))
					{
						const int32 Pants = Part->GetMaterialIndex(TEXT("pants"));
						if (auto* Fabric = Get(TEXT("M_KBU_Twill16B"), static_cast<UMaterialInterface*>(nullptr)); Fabric && Pants != INDEX_NONE)
							Part->CreateDynamicMaterialInstance(Pants, Fabric);
					}
				}
			}
		}
		// 일반 선수 얼굴 재질. 파일이 없으면 기존 재질을 쓴다. 포수와 별도 얼굴을 쓰는 선수는 원래 재질을 유지한다.
		if (OnePiece(Part) && (!FParse::Param(FCommandLine::Get(), TEXT("KbuLegacy7")) || FParse::Param(FCommandLine::Get(), TEXT("KbuSkin6"))))
		{
			const int32 Head = Part->GetMaterialIndex(TEXT("head"));
			if (Head != INDEX_NONE)
			{
				if (auto* Skin = Get(Part->GetSkeletalMeshAsset()->GetName() == TEXT("SKM_KBU_Show16") ? TEXT("M_KBU_Skin15") : TEXT("M_KBU_skin6_head"), static_cast<UMaterialInterface*>(nullptr)))
				{
					Part->SetMaterial(Head, Skin);
				}
			}
		}
		if (I == 0 && FParse::Param(FCommandLine::Get(), TEXT("KbuMeasurePitch")))
		{
			Part->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones;
		}
		if (I == 0 && UseSeam8())
		{
			Part->RegisterOnBoneTransformsFinalizedDelegate(
				FOnBoneTransformsFinalizedMultiCast::FDelegate::CreateUObject(this, &AKbuDirector::FinishPitchRelease));
		}
		Crew.Add(Part);
		for (int32 K = 0; RawBody && I < 9 && K < Part->GetNumMaterials(); ++K) // 받은 모델은 배팅장갑을 끼고 있다. 수비할 때는 벗긴다
		{
			if (Part->GetMaterialSlotNames()[K].ToString().Contains(TEXT("0_005")) || Part->GetMaterialSlotNames()[K].ToString().Contains(TEXT("0.005")))
			{
				for (int32 L = 0; L < Part->GetNumLODs(); ++L)
				{
					Part->ShowMaterialSection(K, K, false, L);
				}
			}
		}
		for (USceneComponent* Old : Gear)
		{
			if (!Old || Old == Bat || Gloves.Contains(Old) || Labels.Contains(Old))
			{
				continue;
			}
			if (const int32 K = Dyed.IndexOfByKey(Old); K != INDEX_NONE) // 구와 원기둥으로 만든 장비는 치운다
			{
				Dyed.RemoveAt(K);
				DyedPawn.RemoveAt(K);
			}
			Old->DestroyComponent();
		}
		if (Labels.IsValidIndex(I))
		{
			Labels[I]->SetHiddenInGame(true); // 이름과 번호는 옷에 그린다
		}
		if (Gloves.IsValidIndex(I))
		{
			Gloves[I]->SetStaticMesh(Mitts[MittKind(I) * 2]);
			Gloves[I]->EmptyOverrideMaterials();
			Gloves[I]->AttachToComponent(Part, FAttachmentTransformRules::KeepRelativeTransform, TEXT("hand_l"));
			Fits.Add(Gloves[I], MittAt[IsFull(Part) ? 2 : 0]);
		}
		if (I >= 9)
		{
			if (auto* Gloved = Get(FString(NewCut() ? TEXT("M_KBU_pro_armglove4") : TEXT("M_KBU_pro_armglove")), static_cast<UMaterialInterface*>(nullptr))) // 타격 장갑
			{
				Part->SetMaterial(Part->GetMaterialIndex(TEXT("arm")), Gloved);
			}
			CrewHelmets.Add(Wear(Part, PlainHelmets[0], TEXT("head"), I, HelmetAt));
		}
		else if (I != 1)
		{
			CrewCaps.SetNum(I + 1);
			CrewCaps[I] = Wear(Part, Cap, TEXT("head"));
		}
		else // 포수
		{
			if (auto* Bib = Get(FString(!OriginalBody() ? TEXT("SKM_KBU_fit_chest") : TEXT("SKM_KBU_pro_chest")), static_cast<USkeletalMesh*>(nullptr))) // 가슴 보호대는 옷처럼 휜다
			{
				Chest = NewObject<USkeletalMeshComponent>(this);
				Chest->SetSkeletalMesh(Bib);
				Chest->SetBoundsScale(2.5f);
				Chest->SetMobility(EComponentMobility::Movable);
				Chest->SetCollisionEnabled(ECollisionEnabled::NoCollision);
				Chest->SetupAttachment(Part);
				Chest->RegisterComponent();
				Chest->SetLeaderPoseComponent(Part);
				if (auto* Pad = Get(TEXT("M_KBU_Pad15"), static_cast<UMaterialInterface*>(nullptr)))
				{
					Chest->CreateDynamicMaterialInstance(FMath::Max(0, Chest->GetMaterialIndex(TEXT("trim"))), Pad);
				}
			}
			for (const auto& Piece : {MakeTuple(TEXT("pro_cmask"), TEXT("head"), true), MakeTuple(TEXT("pro_leg_L"), TEXT("calf_l"), true), MakeTuple(TEXT("pro_leg_R"), TEXT("calf_r"), true)})
			{
				if (auto* What = Solid(Piece.Get<0>()))
				{
					FTransform At = FTransform::Identity;
					if (!OriginalBody() && FCString::Strncmp(Piece.Get<1>(), TEXT("calf"), 4) == 0) // 짧아진 종아리만큼 무릎을 기준으로 줄인다
					{
						constexpr double Short = 0.85;
						At = FTransform(FQuat::Identity, FVector(0.0, 0.0, Rest(Piece.Get<1>()).GetLocation().Z * (1.0 - Short)), FVector(1.0, 1.0, Short));
					}
					Wear(Part, What, Piece.Get<1>(), Piece.Get<2>() ? I : INDEX_NONE, At);
				}
			}
		}
	}
	for (USkeletalMeshComponent* Judge : Umpires)
	{
		const TArray<TObjectPtr<USceneComponent>> Gear = Judge->GetAttachChildren();
		for (USceneComponent* Old : Gear)
		{
			Old->DestroyComponent();
		}
		auto* Part = Clothe(Judge);
		for (const auto& Cloth : {MakeTuple(TEXT("shirt"), FLinearColor(0.02f, 0.022f, 0.03f)), MakeTuple(TEXT("pants"), FLinearColor(0.09f, 0.09f, 0.10f)), MakeTuple(TEXT("belt"), FLinearColor(0.09f, 0.09f, 0.10f))})
		{
			const int32 At = Part->GetMaterialIndex(Cloth.Get<0>());
			if (auto* Dynamic = At == INDEX_NONE ? nullptr : Cast<UMaterialInstanceDynamic>(Part->GetMaterial(At)))
			{
				Dynamic->SetVectorParameterValue(TEXT("Tint"), ClothTone(Cloth.Get<1>()));
			}
		}
		Wear(Part, Cap, TEXT("head"));
		CrewUmpires.Add(Part);
	}
	UE_LOG(LogKbuDirector, Display, TEXT("선수 모형 %d명, 심판 %d명"), Crew.Num(), CrewUmpires.Num());
}

void AKbuDirector::MakeHero()
{
	FParse::Value(FCommandLine::Get(), TEXT("KbuHero="), HeroMode);
	auto* Lead = HeroMode != 3 && Body && Moves ? Cast<USkeletalMeshComponent>(Pawns[9]) : nullptr;
	if (!Lead)
	{
		return;
	}
	const FString Dir = TEXT("/Game/KBU/Players/_M0Test/Common/");
	auto Get = [&Dir]<typename T>(const TCHAR* Name, T*) { return LoadObject<T>(nullptr, *(Dir + Name + TEXT(".") + Name), nullptr, LOAD_NoWarn | LOAD_Quiet); };
	int32 Kit = 1;
	FParse::Value(FCommandLine::Get(), TEXT("KbuKit="), Kit);
	const bool bPro = Kit == 1 && Get(TEXT("SKM_KBU_HdhPro"), static_cast<USkeletalMesh*>(nullptr)); // 받은 옷과 신발. 머리까지 한 모형이다
	const bool bKit = Kit != 0 && Get(TEXT("SKM_KBU_Kit"), static_cast<USkeletalMesh*>(nullptr)); // 유니폼을 입은 몸. 재질은 모형에 들어 있다
	const TCHAR* Names[2][2] = {{bKit ? TEXT("SKM_KBU_Kit") : TEXT("SKM_KBU_Body"), TEXT("A_KBU_hdh")}, {TEXT("SKM_KBU_Head"), TEXT("A_KBU_hdh_head")}};
	const TCHAR* Looks[2][3] = {{bKit ? nullptr : TEXT("M_KBU_game_body"), nullptr, nullptr}, {bKit ? TEXT("M_KBU_hdh_photo") : TEXT("M_KBU_game_head"), TEXT("M_KBU_hdh_eye"), TEXT("M_KBU_hdh_eye")}};
	USkeletalMesh* HeroMade = nullptr;
	for (int32 K = 0; K < (bPro ? 1 : 2); ++K)
	{
		auto* Base = bPro ? Get(TEXT("SKM_KBU_HdhBase"), static_cast<USkeletalMesh*>(nullptr)) : nullptr; // 받은 몸 그대로에 머리만
		if (FString(FCommandLine::Get()).Contains(TEXT("KbuRaw=3"))) // 화면 확인용: 받은 모델 원본
		{
			Base = LoadObject<USkeletalMesh>(nullptr, TEXT("/Game/KBU/Players/_M0Test/Raw/SKM_KBU_RawTall.SKM_KBU_RawTall"));
		}
		auto* Made = Base;
		if (auto* Fit = bPro && Base && !OriginalBody() && !FString(FCommandLine::Get()).Contains(TEXT("KbuRaw=3")) ? Get(TEXT("SKM_KBU_HdhFit"), static_cast<USkeletalMesh*>(nullptr)) : nullptr)
		{
			Base = Fit;
		}
		else if (auto* Show = bPro && Base && Made == Base && OriginalBody() && !FString(FCommandLine::Get()).Contains(TEXT("KbuRaw=3")) ? Get(BodyName(true), static_cast<USkeletalMesh*>(nullptr)) : nullptr)
		{
			Base = Show;
		}
		HeroMade = Made;
		if (auto* Full = bPro && Base && !FString(FCommandLine::Get()).Contains(TEXT("KbuRaw=3")) ? FullBody(TEXT("SKM_KBU_HdhAAA")) : nullptr)
		{
			Base = HeroMade = Full;
		}
		bHeroBase = Base != nullptr;
		auto* Mesh = Base ? Base : Get(bPro ? TEXT("SKM_KBU_HdhPro") : Names[K][0], static_cast<USkeletalMesh*>(nullptr));
		auto* Shape = bPro ? nullptr : Get(Names[K][1], static_cast<UAnimSequence*>(nullptr));
		if (!Mesh || (!Shape && !bPro))
		{
			UE_LOG(LogKbuDirector, Warning, TEXT("선수 모형 에셋이 없습니다: %s"), Names[K][0]);
			for (auto& Part : Hero)
			{
				Part->DestroyComponent();
			}
			Hero.Reset();
			return;
		}
		auto* Part = NewObject<USkeletalMeshComponent>(this);
		Part->SetSkeletalMesh(Mesh);
		Part->SetBoundsScale(2.5f);
		Part->SetMobility(EComponentMobility::Movable);
		Part->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Part->SetupAttachment(Lead);
		Part->RegisterComponent();
		Part->SetHiddenInGame(true);
		for (int32 M = 0; M < 3 && Looks[K][M] && !bPro; ++M)
		{
			Part->SetMaterial(M, Get(Looks[K][M], static_cast<UMaterialInterface*>(nullptr)));
		}
		Part->SetAnimInstanceClass(UKbuHeroAnim::StaticClass());
		if (auto* Anim = Cast<UKbuHeroAnim>(Part->GetAnimInstance()))
		{
			Anim->Source = K == 0 ? Lead : Hero[0].Get(); // 머리는 몸을 따라가야 목이 벌어지지 않는다
			if (Shape)
			{
				Anim->SetAnimationAsset(Shape, true);
				Anim->SetPlaying(true);
			}
			Part->AddTickPrerequisiteComponent(Anim->Source);
		}
		if (const int32 Shirt = bPro ? Part->GetMaterialIndex(TEXT("shirt")) : INDEX_NONE; Shirt != INDEX_NONE)
		{
			Part->CreateDynamicMaterialInstance(Shirt, Part->GetMaterial(Shirt));
		}
		Hero.Add(Part);
	}
	Helmets[0] = Get(TEXT("SM_KBU_helmet_lotte_R"), static_cast<UStaticMesh*>(nullptr));
	Helmets[1] = Get(TEXT("SM_KBU_helmet_lotte_L"), static_cast<UStaticMesh*>(nullptr));
	if (auto* Helmet = Helmets[0].Get()) // 머리의 쉬는 자세에 맞춰 만든 헬멧
	{
		const FReferenceSkeleton& Bones = (HeroMade ? HeroMade : Hero.Last()->GetSkeletalMeshAsset())->GetRefSkeleton(); // 헬멧과 모자는 받은 몸에 맞춰 만들었다
		FTransform At = FTransform::Identity;
		for (int32 Bone = Bones.FindBoneIndex(TEXT("head")); Bone != INDEX_NONE; Bone = Bones.GetParentIndex(Bone))
		{
			At = At * Bones.GetRefBonePose()[Bone];
		}
		auto* Part = NewObject<UStaticMeshComponent>(this);
		Part->SetStaticMesh(Helmet);
		Part->SetMobility(EComponentMobility::Movable);
		Part->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Part->SetupAttachment(Hero.Last(), TEXT("head"));
		const FTransform Fit = bPro ? FTransform(FRotator::ZeroRotator, FVector(0.0, -2.6, 1.34), FVector(0.975)) : FTransform::Identity; // 새 몸에 얹은 머리의 자리
		Part->SetRelativeTransform(Fit.GetRelativeTransform(At));
		Part->RegisterComponent();
		Part->SetHiddenInGame(true);
		HeroHelmet = Part;
		if (auto* Cap = bPro ? Get(TEXT("SM_KBU_hdh_cap"), static_cast<UStaticMesh*>(nullptr)) : nullptr) // 수비할 때
		{
			auto* Worn = NewObject<UStaticMeshComponent>(this);
			Worn->SetStaticMesh(Cap);
			Worn->SetMobility(EComponentMobility::Movable);
			Worn->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			Worn->SetupAttachment(Hero.Last(), TEXT("head"));
			Worn->SetRelativeTransform(FTransform(FRotator::ZeroRotator, FVector(0.0, 0.8, -13.62), FVector(1.078)).GetRelativeTransform(At));
			Worn->RegisterComponent();
			Worn->SetHiddenInGame(true);
			HeroCap = Worn;
		}
	}
	Lead->AddTickPrerequisiteActor(this); // 자세를 정한 뒤에 움직여야 배트보다 한 프레임 늦지 않는다
	Lead->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones; // 숨어서 자세만 만든다
	Hero[0]->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones;
	UE_LOG(LogKbuDirector, Display, TEXT("선수 모형 시험을 켰습니다"));
	MakeClip(Lead);
}

void AKbuDirector::MakeClip(USkeletalMeshComponent* Lead)
{
	int32 BatKind = 1;
	FParse::Value(FCommandLine::Get(), TEXT("KbuBat="), BatKind);
	if (auto* Mesh = LoadObject<UStaticMesh>(nullptr, BatKind == 2 ? TEXT("/Game/KBU/Players/_M0Test/Common/SM_KBU_bat2.SM_KBU_bat2") : TEXT("/Game/KBU/Players/_M0Test/Common/SM_KBU_bat.SM_KBU_bat"), nullptr, LOAD_NoWarn | LOAD_Quiet); Mesh && Bat)
	{
		Bat->SetStaticMesh(Mesh); // 원점이 손잡이 끝, +Z 가 배트 머리
		Bat->SetMaterial(0, Mesh->GetMaterial(0));
		Bat->SetRelativeScale3D(FVector::OneVector);
	}
	int32 Take = 0;
	FParse::Value(FCommandLine::Get(), TEXT("KbuSwing="), Take);
	if (Take <= 0)
	{
		return;
	}
	auto* Player = NewObject<USkeletalMeshComponent>(this);
	Player->SetSkeletalMesh(Lead->GetSkeletalMeshAsset());
	Player->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Player->SetupAttachment(Lead);
	Player->RegisterComponent();
	Player->SetVisibility(false);
	Player->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones;
	Player->SetAnimationMode(EAnimationMode::AnimationSingleNode);
	auto Load = [Player](const FString& Name)
	{
		TSharedPtr<FKbuTake> Out;
		if (auto* Motion = LoadObject<UAnimSequence>(nullptr, *(TEXT("/Game/KBU/Players/_MotionCast/") + Name + TEXT(".") + Name), nullptr, LOAD_NoWarn | LOAD_Quiet))
		{
			Player->SetAnimation(Motion);
			Out = MakeShared<FKbuTake>();
			Out->Load(*Player);
		}
		else
		{
			UE_LOG(LogKbuDirector, Warning, TEXT("타격 동작 에셋이 없습니다: %s"), *Name);
		}
		return Out;
	};
	Swing = Load(FString::Printf(TEXT("A_Strike_on_right_Take%d"), Take));
	Ready = Load(TEXT("A_Hitter_Idle_Take2"));
	if (Swing && Ready)
	{
		const int32 Contacts[] = {0, 65, 101, 40, 46};
		const int32 Hit = Contacts[FMath::Clamp(Take, 0, 4)];
		SwingContact = Hit / FKbuTake::Rate;
		// 두 발을 이은 줄이 투수 쪽(+X)을 보게 돌린다
		auto Facing = [Player](const FKbuTake& T, int32 Frame)
		{
			const FVector Feet = T.At(*Player, Frame, TEXT("foot_l")) - T.At(*Player, Frame, TEXT("foot_r"));
			return FTransform(FRotator(0.0, -FMath::RadiansToDegrees(FMath::Atan2(Feet.Y, Feet.X)), 0.0));
		};
		auto Middle = [Player](const FKbuTake& T, int32 Frame) { return (T.At(*Player, Frame, TEXT("foot_l")) + T.At(*Player, Frame, TEXT("foot_r"))) * 0.5; };
		Swing->Move(Facing(*Swing, Hit));
		// 맞는 순간 배트 머리가 원래 자세와 같은 자리에 오게 옮긴다. 발끝이 타석 안쪽 선을 넘지 않게 덜 옮긴다
		const FKbuPose Old = FKbuPose::Batting(FKbuPose::ContactSec, false, kbu::domain::PlayerLook());
		const FVector Off = Old.Hand[1] + Old.BatDir * 60.0 - (Swing->Knob[Hit] + Swing->Dir[Hit] * 68.0);
		const double Ankle = FMath::Max(Swing->At(*Player, Hit, TEXT("foot_r")).Y, Swing->At(*Player, Hit, TEXT("foot_l")).Y);
		Swing->Move(FTransform(FVector(Off.X, FMath::Min(Off.Y, 26.0 - Ankle), 0.0)));
		// 준비 자세는 스윙 첫 자세와 같은 자리에 선다
		Ready->Move(Facing(*Ready, 0) * Facing(*Swing, 0).Inverse());
		const FVector Shift = Middle(*Swing, 0) - Middle(*Ready, 0);
		Ready->Move(FTransform(FVector(Shift.X, Shift.Y, 0.0)));
		UE_LOG(LogKbuDirector, Display, TEXT("타격 동작 %d번, 배트 높이 차이 %.1f, 맞을 때 배트 %s"), Take, Off.Z, *Swing->Dir[Hit].ToCompactString());
	}
	else
	{
		Swing.Reset();
	}
	Player->DestroyComponent();
}

// 녹화한 동작의 자세와 배트의 자리를 정한다
void AKbuDirector::PlaceBat(float DeltaSeconds)
{
	const FKbuPawnView& Me = Stage().View().Batter;
	const FKbuPose& Pose = Motions[9].Pose;
	const bool bInBox = Me.bVisible && Me.Pos.Size() < 250.0;
	const bool bHero = !Hero.IsEmpty() && HeroAt == 9;
	bool bHeld = bInBox && Motions[9].Speed < 120.0;
	FVector Knob = Pose.Hand[1] - Pose.BatDir * 5.0, Dir = Pose.BatDir;
	FTransform Late = FTransform::Identity; // 달리는 자리에서 본 모형의 자리
	if (Swing)
	{
		const double Since = Stage().SwingClock();
		const double After = Since - FKbuPose::ContactSec; // 맞은 뒤 시간
		const FTransform Pawn = Pawns[9]->GetRelativeTransform();
		bClip = bHero && Me.bVisible && (After < 0.0 || After > 5.0 ? bInBox && Me.Pos.X <= 0.0 && !Stage().Bunting() : bClip); // 치고 나면 끝까지
		auto* Anim = bHero ? Cast<UKbuHeroAnim>(Hero[0]->GetAnimInstance()) : nullptr;
		double Weight = 0.0;
		if (bClip && Anim)
		{
			constexpr double Leave = 0.5; // 마무리하고 배트를 놓는 시각
			if (After < 0.0 || After > 5.0)
			{
				Box = Pawn;
				bDropped = false;
			}
			const double Behind = FVector::Dist2D(Box.GetLocation(), Pawn.GetLocation());
			const bool bRun = After < 5.0 && Behind > 15.0;
			// 스윙 앞뒤는 준비 자세
			ReadyTime = FMath::Fmod(ReadyTime + DeltaSeconds, Ready->Length());
			const double End = Swing->Length() - SwingContact;
			const double Mix = After > 5.0 ? 0.0 : FMath::SmoothStep(-1.1, -0.75, After) * (bRun || bDropped ? 1.0 : 1.0 - FMath::SmoothStep(End - 0.6, End, After));
			TArray<FTransform> Other;
			FVector OtherKnob, OtherDir;
			Ready->Sample(ReadyTime, Anim->Played, Knob, Dir);
			Swing->Sample(SwingContact + After, Other, OtherKnob, OtherDir);
			for (int32 I = 0; I < Other.Num(); ++I)
			{
				Anim->Played[I].BlendWith(Other[I], Mix);
			}
			Knob = FMath::Lerp(Knob, OtherKnob, Mix);
			Dir = FMath::Lerp(Dir, OtherDir, Mix).GetSafeNormal();
			// 맞는 순간 배트가 공에 닿게: 절반은 배트를 기울이고 절반은 손을 옮긴다. 헛스윙은 공 위로 지나간다
			if (const auto Spot = Stage().PlateSpot())
			{
				Aim = KbuToUe(Spot->X, Spot->Y, Spot->Z);
			}
			if (Aim && After < 0.0)
			{
				const int32 Hit = FMath::RoundToInt(SwingContact * FKbuTake::Rate);
				const bool bMiss = Stage().Call() == kbu::match::PitchCall::SwingingStrike;
				const FVector Goal = Box.InverseTransformPosition(*Aim) + FVector(0.0, 0.0, bMiss ? 14.0 : 0.0);
				const FVector Grip = Swing->Knob[Hit] + Swing->Dir[Hit] * 14.8;
				const FVector Away = Goal - Grip;
				const FVector Lean = (Away.GetSafeNormal() + Swing->Dir[Hit]).GetSafeNormal();
				const FQuat Turn = FQuat::FindBetweenNormals(Swing->Dir[Hit], Lean);
				FixTilt = FQuat(Turn.GetRotationAxis(), FMath::Min(Turn.GetAngle(), FMath::DegreesToRadians(18.0)));
				const FVector Now = FixTilt.RotateVector(Swing->Dir[Hit]);
				FixHands = (Away - Now * FMath::Clamp(Away | Now, 40.0, 66.0)).GetClampedToMaxSize(24.0); // 배트 끝에서 5~31cm 사이에 맞힌다
				if (After > -DeltaSeconds * 1.5 && LastAfter < After) // 맞기 직전 프레임: 어긋남 기록
				{
					auto Gap = [&Goal](const FVector& From, const FVector& Along) { return FVector::Dist(Goal, From + Along * FMath::Clamp((Goal - From) | Along, 0.0, 71.0)); };
					UE_LOG(LogKbuDirector, Display, TEXT("배트와 공: 고치기 전 %.1f, 고친 뒤 %.1f cm, 공 높이 %.0f, 안팎 %.0f, 손 %s, 기울임 %.0f도, 헛스윙 %d"), Gap(Grip, Swing->Dir[Hit]), Gap(Grip + FixHands, Now), Goal.Z, Aim->Y, *FixHands.ToCompactString(), FMath::RadiansToDegrees(FixTilt.GetAngle()), bMiss ? 1 : 0);
				}
			}
			if (After < 5.0)
			{
				const double Fix = FMath::SmoothStep(-0.3, -0.04, After) * (1.0 - FMath::SmoothStep(0.04, 0.4, After));
				const FQuat Tilt = FQuat::Slerp(FQuat::Identity, FixTilt, Fix);
				const FVector Grip = Knob + Dir * 14.8 + FixHands * Fix;
				Dir = Tilt.RotateVector(Dir);
				Knob = Grip - Dir * 14.8;
				const FReferenceSkeleton& Bones = Cast<USkeletalMeshComponent>(Pawns[9])->GetSkeletalMeshAsset()->GetRefSkeleton();
				const FVector Sink(0.0, 0.0, FMath::Min(FixHands.Z, 0.0) * 0.5 * Fix); // 낮은 공은 무릎도 굽힌다
				Anim->Played[Bones.FindBoneIndex(TEXT("pelvis"))].AddToTranslation(Sink);
				Anim->Played[Bones.FindBoneIndex(TEXT("lowerarm_r"))].AddToTranslation(FixHands * Fix * 0.5);
				Anim->Played[Bones.FindBoneIndex(TEXT("lowerarm_l"))].AddToTranslation(FixHands * Fix * 0.5);
			}
			LastAfter = After;
			bHeld = true;
			Weight = 1.0;
			if (bRun || bDropped)
			{
				Weight = 1.0 - FMath::SmoothStep(Leave - 0.05, Leave + 0.3, After);
				FTransform Between = Box;
				Between.BlendWith(Pawn, FMath::SmoothStep(Leave - 0.05, Leave + 1.2, After));
				Between.SetRotation(FQuat::Slerp(Box.GetRotation(), Pawn.GetRotation(), FMath::SmoothStep(Leave - 0.05, Leave + 0.4, After)));
				Late = Between.GetRelativeTransform(Pawn);
				const FTransform Stand = Late * Pawn;
				const FVector Now = Stand.TransformPosition(Knob + Dir * 43.0); // 배트 가운데 (경기장 좌표)
				if (After < Leave)
				{
					DropSpeed = After > 0.05 && DeltaSeconds > 0.0f ? ((Now - DropAt) / DeltaSeconds).GetClampedToMaxSize(250.0) : FVector::ZeroVector;
					DropAt = Now;
					DropDir = Stand.TransformVectorNoScale(Dir);
					DropTime = 0.0;
				}
				else // 놓은 배트는 떨어져 땅에 눕는다
				{
					bDropped = true;
					bHeld = false;
					DropTime += DeltaSeconds;
					const double Fall = (DropSpeed.Z + FMath::Sqrt(FMath::Square(DropSpeed.Z) + 2.0 * 980.0 * FMath::Max(DropAt.Z - 3.3, 0.0))) / 980.0;
					const double T = FMath::Min(DropTime, Fall);
					const FVector Flat = FVector(DropDir.X, DropDir.Y, 0.0).GetSafeNormal(UE_SMALL_NUMBER, FVector::ForwardVector);
					const FVector Lie = FMath::Lerp(DropDir, Flat, FMath::SmoothStep(0.0, 1.0, T / FMath::Max(Fall, 0.01))).GetSafeNormal();
					const FVector Mid = DropAt + DropSpeed * T - FVector(0, 0, 490.0 * T * T);
					Dir = Pawn.InverseTransformVectorNoScale(Lie);
					Knob = Pawn.InverseTransformPosition(FVector(Mid.X, Mid.Y, FMath::Max(Mid.Z, 3.3 + 40.0 * FMath::Abs(Lie.Z)))) - Dir * 43.0;
				}
			}
		}
		if (Anim)
		{
			Anim->Weight = Weight;
		}
	}
	if (bHero)
	{
		for (USkeletalMeshComponent* Part : Hero)
		{
			Part->SetRelativeTransform(Late);
		}
	}
	if (auto* Holder = bHero ? Hero[0].Get() : Crew.IsValidIndex(9) ? Crew[9].Get() : nullptr)
	{
		if (auto* Anim = Cast<UKbuHeroAnim>(Holder->GetAnimInstance()))
		{
			Anim->bLeft = Me.Player.IsValid() && BatsLeft(Me.Player);
			Anim->Hold = bHeld ? 1.0 : FMath::FInterpConstantTo(Anim->Hold, 0.0, DeltaSeconds, 8.0f);
			if (bHeld)
			{
				Anim->Knob = Knob;
				Anim->BatDir = Dir;
			}
		}
	}
	if (bHeld)
	{
		Knob = Late.TransformPosition(Knob);
		Dir = Late.TransformVectorNoScale(Dir);
	}
	const bool bOwn = Bat->GetRelativeScale3D().Equals(FVector::OneVector); // 배트 모형, 아니면 원기둥 (원점이 가운데)
	Bat->SetVisibility(bHeld || (bClip && bDropped));
	Bat->SetRelativeLocationAndRotation(bOwn ? Knob : Knob + Dir * 43.0, FRotationMatrix::MakeFromZ(Dir).Rotator());
}

// 그 선수가 선 자리(타자·주자·수비)에는 공통 모형이나 마네킹 대신 실제 선수 모형을 보여 준다. 배트·글러브·모자는 그대로 쓴다
void AKbuDirector::ShowHero(float DeltaSeconds)
{
	const FKbuView& View = Stage().View();
	auto Seat = [&View](int32 I) -> const FKbuPawnView& { return I < 9 ? View.Fielders[I] : I == 9 ? View.Batter : View.Runners[I - 10]; };
	int32 At = HeroMode == 2 && !Hero.IsEmpty() ? 9 : INDEX_NONE;
	for (int32 K = 0; K < Pawns.Num() && !Hero.IsEmpty() && At == INDEX_NONE; ++K)
	{
		const int32 I = (K + 9) % Pawns.Num(); // 타자부터
		const FKbuPawnView& P = Seat(I);
		if (P.bVisible && P.Player.IsValid() && Current->Pack().GetPlayer(P.Player).sourceId == HeroId && (Crew.Num() || I == 9))
		{
			At = I;
		}
	}
	if (At != HeroAt)
	{
		HeroAt = At;
		UE_LOG(LogKbuDirector, Display, TEXT("실제 선수 모형의 자리: %d"), At);
		if (At != INDEX_NONE)
		{
			for (USkeletalMeshComponent* Part : Hero)
			{
				Part->AttachToComponent(Pawns[At], FAttachmentTransformRules::KeepRelativeTransform);
				Part->SetRelativeTransform(FTransform::Identity);
			}
			auto* Lead = CastChecked<USkeletalMeshComponent>(Pawns[At]);
			Lead->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones;
			Hero[0]->AddTickPrerequisiteComponent(Lead);
			if (auto* Anim = Cast<UKbuHeroAnim>(Hero[0]->GetAnimInstance()))
			{
				Anim->Source = Lead;
				Anim->Weight = 0.0;
				Anim->Hold = 0.0;
			}
		}
	}
	if (At != INDEX_NONE)
	{
		Pawns[At]->SetRelativeScale3D(FVector::OneVector); // 체형은 모형에 들어 있다
	}
	for (USkeletalMeshComponent* Part : Hero)
	{
		Part->SetHiddenInGame(At == INDEX_NONE);
		Part->SetVisibility(At != INDEX_NONE && Pawns[At]->GetVisibleFlag(), true);
	}
	if (const int32 Team = At == INDEX_NONE ? HeroTeam : At < 9 ? 1 - ShownTeam : ShownTeam; HeroCap && At != INDEX_NONE && Backs[At] && (Team != HeroTeam || Backs[At] != HeroBack))
	{
		HeroTeam = Team;
		HeroBack = Backs[At];
		if (auto* Cloth = Cast<UMaterialInstanceDynamic>(Hero[0]->GetMaterial(Hero[0]->GetMaterialIndex(TEXT("shirt")))))
		{
			Cloth->SetTextureParameterValue(TEXT("Cloth"), LoadObject<UTexture2D>(nullptr, *FString::Printf(TEXT("/Game/KBU/Players/_M0Test/Common/T_KBU_%s_shirt_%s.T_KBU_%s_shirt_%s"), bHeroBase ? TEXT("lotte") : TEXT("hdh"), Team == 1 ? TEXT("home") : TEXT("away"), bHeroBase ? TEXT("lotte") : TEXT("hdh"), Team == 1 ? TEXT("home") : TEXT("away"))));
			if (!OriginalKit() && Kits[Team].Shirt && Kits[Team].Shirt->GetName().Contains(TEXT("kit26_lt"))) // 새 롯데 옷
			{
				Cloth->SetTextureParameterValue(TEXT("Cloth"), Kits[Team].Shirt);
				WearFront(Hero[0], Kits[Team], Fronts[At]);
				if (Kits[Team].Cap) HeroCap->SetMaterial(0, Kits[Team].Cap);
				if (auto* Now = Cast<UMaterialInstanceDynamic>(Hero[0]->GetMaterial(Hero[0]->GetMaterialIndex(TEXT("shirt"))))) Cloth = Now;
				for (const auto& [Slot, Look] : {MakeTuple(TEXT("pants"), OnePiece(Hero[0]) ? Kits[Team].Trousers : Kits[Team].Pants), MakeTuple(TEXT("belt"), Kits[Team].Pants)})
				{
					const int32 Part = Hero[0]->GetMaterialIndex(Slot);
					if (auto* Lower = Part == INDEX_NONE ? nullptr : Cast<UMaterialInstanceDynamic>(Hero[0]->GetMaterial(Part)); Lower && Look)
					{
						Lower->SetTextureParameterValue(TEXT("Cloth"), Look);
					}
				}
			}
			Cloth->SetTextureParameterValue(TEXT("Back"), HeroBack);
			if (bHeroBase && OriginalKit())
			{
				const FString Dir = TEXT("/Game/KBU/Players/_M0Test/Common/");
				WearOriginal(Hero[0], false);
				HeroCap->SetMaterial(0, LoadObject<UMaterialInterface>(nullptr, *(Dir + TEXT("M_KBU_pro_cap.M_KBU_pro_cap"))));
			}
		}
	}
	if (HeroCap)
	{
		HeroCap->SetHiddenInGame(At < 0 || At >= 9);
		if (const int32 Arm = Hero[0]->GetMaterialIndex(TEXT("arm")); Arm != INDEX_NONE && Crew.Num() > 9 && At != INDEX_NONE)
		{
			// 타석에서만 타격 장갑. 새 재단이면 승인받은 얼굴과 색이 맞는 전의 팔 재질을 쓴다
			UMaterialInterface* Skin = !NewCut() ? nullptr : At >= 9 ? LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/KBU/Players/_M0Test/Common/M_KBU_pro_armglove.M_KBU_pro_armglove"), nullptr, LOAD_NoWarn | LOAD_Quiet) : LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/KBU/Players/_M0Test/Raw/M_KBU_raw_arm.M_KBU_raw_arm"), nullptr, LOAD_NoWarn | LOAD_Quiet);
			Hero[0]->SetMaterial(Arm, Skin ? Skin : Crew[At >= 9 ? 9 : 0]->GetMaterial(Crew[0]->GetMaterialIndex(TEXT("arm"))));
			WearSleeves(Hero[0], false);
		}
	}
	if (HeroHelmet)
	{
		HeroHelmet->SetHiddenInGame(At < 9);
		if (At >= 9 && Seat(At).Player.IsValid() && Helmets[1])
		{
			HeroHelmet->SetStaticMesh(Helmets[BatsLeft(Seat(At).Player) ? 1 : 0]);
			PaintHelmet(HeroHelmet, Kits[FMath::Max(ShownTeam, 0)]);
		}
	}
	for (int32 I = 0; I < Crew.Num(); ++I)
	{
		const bool bMe = I == At;
		Crew[I]->SetHiddenInGame(bMe);
		static const bool bMeasurePitch = FParse::Param(FCommandLine::Get(), TEXT("KbuMeasurePitch"));
		Crew[I]->VisibilityBasedAnimTickOption = (bMe || (I == 0 && bMeasurePitch)) ? EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones : EVisibilityBasedAnimTickOption::AlwaysTickPose; // 장비는 숨은 몸을 따라간다
		// 장비의 원점은 발밑이고 몸은 가로·세로 배율이 달라서, 그대로 두면 장비가 뼈에서 밀린다. 고른 배율로 되돌린다
		if (Repaint[I] > 0)
		{
			PaintBack(I);
		}
		if (const FVector S = Pawns[I]->GetRelativeScale3D(); !S.Equals(FitFor[I]))
		{
			FitFor[I] = S;
			const FVector Fix = FVector(FMath::Pow(S.X * S.Y * S.Z, 1.0 / 3.0)) / S;
			for (USceneComponent* Child : Crew[I]->GetAttachChildren())
			{
				if (const FTransform* Base = Fits.Find(Child))
				{
					Child->SetRelativeTransform(FTransform(Base->GetRotation(), Base->GetTranslation() * Fix, Base->GetScale3D() * Fix));
				}
			}
		}
		if (CrewHelmets.IsValidIndex(I - 9))
		{
			CrewHelmets[I - 9]->SetHiddenInGame(bMe);
			if (Seat(I).Player.IsValid())
			{
				CrewHelmets[I - 9]->SetStaticMesh(Kits[FMath::Max(ShownTeam, 0)].Helmet[BatsLeft(Seat(I).Player) ? 1 : 0] ? Kits[ShownTeam].Helmet[BatsLeft(Seat(I).Player) ? 1 : 0] : PlainHelmets[BatsLeft(Seat(I).Player) ? 1 : 0]);
				PaintHelmet(CrewHelmets[I - 9], Kits[FMath::Max(ShownTeam, 0)]);
			}
		}
	}
	if (Crew.IsEmpty() && !Hero.IsEmpty()) // 마네킹 타자와 그 장비를 숨긴다
	{
		const bool bMe = At == 9;
		Pawns[9]->SetHiddenInGame(bMe);
		for (USceneComponent* Part : Pawns[9]->GetAttachChildren())
		{
			if (Part && Part != Bat && !Hero.Contains(Part))
			{
				Part->SetHiddenInGame(bMe);
			}
		}
	}
	// 화면 확인용: 3루수 자리에 T자 자세로 세운다 (1 받은 모델 원본, 2 게임에 쓰는 한동희 몸, 4 게임에 쓰는 선수 몸). 3은 모든 선수가 원본
	static const int32 Raw = [] { int32 N = 0; FParse::Value(FCommandLine::Get(), TEXT("KbuRaw="), N); return N; }();
	static const float Turn = [] { float N = 0.0f; FParse::Value(FCommandLine::Get(), TEXT("KbuTurn="), N); return N; }();
	if (Raw == 3)
	{
		for (UStaticMeshComponent* Worn : {HeroCap.Get(), HeroHelmet.Get()})
		{
			if (Worn)
			{
				Worn->SetHiddenInGame(true);
			}
		}
		for (int32 I = 0; I < Pawns.Num(); ++I)
		{
			Pawns[I]->SetRelativeScale3D(FVector::OneVector);
			if (CrewCaps.IsValidIndex(I) && CrewCaps[I]) // 모자는 원본에 붙어 있다
			{
				CrewCaps[I]->SetHiddenInGame(true);
			}
		}
		for (UStaticMeshComponent* Helmet : CrewHelmets)
		{
			Helmet->SetHiddenInGame(true);
		}
	}
	else if (Raw > 0)
	{
		if (!Sample)
		{
			Sample = NewObject<USkeletalMeshComponent>(this);
			Sample->SetSkeletalMesh(LoadObject<USkeletalMesh>(nullptr, Raw == 1 ? TEXT("/Game/KBU/Players/_M0Test/Raw/SKM_KBU_Raw.SKM_KBU_Raw") : TEXT("/Game/KBU/Players/_M0Test/Common/SKM_KBU_HdhBase.SKM_KBU_HdhBase")));
			if (Raw == 4 && !Crew.IsEmpty()) // 경기에 쓰는 선수 몸
			{
				Sample->SetSkeletalMesh(Crew[0]->GetSkeletalMeshAsset());
				for (int32 K = 0; K < Crew[0]->GetNumMaterials(); ++K)
				{
					Sample->SetMaterial(K, Crew[0]->GetMaterial(K));
				}
			}
			else if (Raw == 2 && !Hero.IsEmpty())
			{
				Sample->SetSkeletalMesh(Hero[0]->GetSkeletalMeshAsset());
			}
			Sample->SetMobility(EComponentMobility::Movable);
			Sample->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			Sample->SetupAttachment(RootComponent);
			Sample->RegisterComponent();
			UStaticMeshComponent* Model = Raw == 2 ? HeroCap.Get() : Raw == 4 && !CrewCaps.IsEmpty() ? CrewCaps[0].Get() : nullptr;
			if (Model)
			{
				auto* Cap = NewObject<UStaticMeshComponent>(this);
				Cap->SetStaticMesh(Model->GetStaticMesh());
				Cap->SetMaterial(0, Model->GetMaterial(0));
				Cap->SetMobility(EComponentMobility::Movable);
				Cap->SetCollisionEnabled(ECollisionEnabled::NoCollision);
				Cap->SetupAttachment(Sample, Model->GetAttachSocketName());
				Cap->SetRelativeTransform(Model->GetRelativeTransform());
				Cap->RegisterComponent();
			}
		}
		for (int32 K = 0; Raw == 2 && !Hero.IsEmpty() && K < Hero[0]->GetNumMaterials(); ++K)
		{
			Sample->SetMaterial(K, Hero[0]->GetMaterial(K));
		}
		const FVector Spot = KbuToUe(View.Fielders[4].Pos.X, View.Fielders[4].Pos.Y, 0.0);
		Sample->SetWorldLocationAndRotation(Spot, FRotator(0.0, (-Spot).Rotation().Yaw - 90.0 + Turn, 0.0));
		Pawns[4]->SetHiddenInGame(true, true);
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
				if (Want.Form >= 1.0 && !bJump) // 투구: 이미 이어진 동작이라 늦추지 않는다. 서 있다가 들어갈 때만 섞는다
				{
					const double In = FMath::Min(1.0, M.Pose.Form + DeltaSeconds * 4.0);
					M.Pose = Want;
					M.Pose.Form = M.Pose.HandWeight[0] = M.Pose.HandWeight[1] = In;
				}
				else
				{
					M.Pose = bJump ? Want : FKbuPose::Mix(M.Pose, Want, 1.0 - FMath::Exp(-DeltaSeconds * (bQuick ? 45.0 : 9.0)));
				}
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
	if (static const bool bCheck = FParse::Param(FCommandLine::Get(), TEXT("KbuGrip")); bCheck && Body) // 배트를 쥔 손의 어긋남 (지난 프레임)
	{
		static FKbuPose Before;
		auto Off = [](USceneComponent* C, int32 H) { auto* Mesh = Cast<USkeletalMeshComponent>(C); return FVector::Dist(Mesh->GetComponentTransform().InverseTransformPosition(Mesh->GetBoneLocation(H == 0 ? TEXT("hand_r") : TEXT("hand_l"))), Before.Hand[H]); };
		UE_LOG(LogKbuDirector, Display, TEXT("스윙 %.2f 마네킹 %.1f %.1f 모형 %.1f %.1f"), Stage().SwingClock(), Off(Pawns[9], 0), Off(Pawns[9], 1), Hero.Num() ? Off(Hero[0], 0) : -1.0, Hero.Num() ? Off(Hero[0], 1) : -1.0);
		Before = Motions[9].Pose;
	}
	ShowHero(DeltaSeconds);
	ShowUmpires(bBehindPlate);
	if (Bat)
	{
		PlaceBat(DeltaSeconds);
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
			At = Frame.TransformPosition(Pose.Grip(Hand));
		}
	}
	const auto Thrower = View.Fielders[0].Player;
	const int32 Arm = Thrower.IsValid() && Current->Pack().GetPlayer(Thrower).throws == kbu::domain::Hand::Left ? 1 : 0;
	const double Since = PitchNow(Stage());
	bPendingRelease = false;
	if (Body && Motions[0].Pose.Form > 0.0 && Since >= 0.0 && Since < 0.2) // 손끝은 코어가 정한 놓는 점보다 앞에 있다: 손에서 떠나 원래 길로 부드럽게 들어간다
	{
		const FVector Way = (Pawns[0]->GetComponentTransform().TransformVectorNoScale(FVector(0, 1, 0))).GetSafeNormal();
		const FVector Hand = HeldBall && Crew.Num() ? HeldBall->GetComponentLocation() : Pawns[0]->GetComponentTransform().TransformPosition(Motions[0].Pose.Grip(Arm));
		if (!bBallLeft)
		{
			bBallLeft = true;
			if (UseSeam8() && HeldBall && Crew.Num() && HeldBall->GetAttachParent() == Crew[0])
			{
				bPendingRelease = true;
				ReleasePath = At;
				ReleaseBlend = FMath::Square(1.0 - Since / 0.2);
			}
			BallOff = Hand - At;
			BallOff -= Way * FMath::Min(0.0, BallOff | Way);
		}
		At += BallOff * FMath::Square(1.0 - Since / 0.2);
	}
	else if (Since < 0.0)
	{
		bBallLeft = false;
	}
	// 첫 투구를 기다리며 서 있을 때(시각이 아직 음수가 아니다)도 곁에 있는 공을 손에 쥔다
	const bool bWaiting = Since > 2.35 && !Stage().PlayRunning() && Pawns.Num() && FVector::Dist(At, Pawns[0]->GetRelativeLocation() + FVector(0.0, 0.0, 100.0)) < 120.0;
	const bool bInHand = Crew.Num() && ((Since < 0.0 && Motions[0].Pose.Form > 0.0) || bWaiting) && View.Fielders[0].bVisible;
	HoldBall(bInHand, Arm);
	if (Crew.Num())
	{
		GloveSpot = Crew[0]->GetBoneLocation(Arm == 0 ? TEXT("middle_01_l") : TEXT("middle_01_r"));
		HandSpot = FTransform(Crew[0]->GetComponentQuat(), Crew[0]->GetBoneLocation(Arm == 0 ? TEXT("middle_01_r") : TEXT("middle_01_l")));
	}
	Ball->SetVisibility(View.bBall && !bInHand);
	Ball->SetRelativeScale3D(FVector(BallScale * FMath::GetMappedRangeValueClamped(FVector2D(0.0, 0.12), FVector2D(0.67, 1.0), Stage().PitchClock()))); // 손에 쥔 공은 실제 크기, 날아가면 잘 보이게 키운다
	if (static const bool bBehind = FParse::Param(FCommandLine::Get(), TEXT("KbuBehind")); bBehind && Crew.Num()) // 투구 비교용: 보이는 몸의 관절 자리 (지난 프레임)
	{
		static double Before = 0.0;
		FString Line;
		for (const TCHAR* Name : {TEXT("upperarm_l"), TEXT("upperarm_r"), TEXT("lowerarm_l"), TEXT("lowerarm_r"), TEXT("hand_l"), TEXT("hand_r"), TEXT("calf_l"), TEXT("calf_r"), TEXT("foot_l"), TEXT("foot_r"), TEXT("thigh_l"), TEXT("thigh_r"), TEXT("neck_01"), TEXT("head")})
		{
			const FVector V = Pawns[0]->GetComponentTransform().InverseTransformPosition(Crew[0]->GetBoneLocation(Name));
			Line += FString::Printf(TEXT("%.1f %.1f %.1f|"), V.X, V.Y, V.Z);
		}
		UE_LOG(LogKbuDirector, Display, TEXT("투구자세 %.4f|%s"), Before, *Line);
		Before = PitchNow(Stage());
	}
	if (const FVector Went = At - Ball->GetRelativeLocation(); DeltaSeconds > 0.0f && Went.Size() / DeltaSeconds > 300.0) // 날아가는 동안 돈다
	{
		Ball->AddLocalRotation(FRotator(-900.0f * DeltaSeconds, 0.0f, 0.0f));
	}
	Ball->SetRelativeLocation(At);
}

void AKbuDirector::FinishPitchRelease()
{
	if (!bPendingRelease || !HeldBall || !Ball || !Crew.Num() || !Pawns.Num()) return;
	bPendingRelease = false;
	// 자식 컴포넌트는 아직 이전 위치일 수 있어서 현재 손 뼈와 공의 부착 오프셋을 직접 합성한다.
	const FTransform Wrist = Crew[0]->GetSocketTransform(HeldBall->GetAttachSocketName(), RTS_World);
	const FVector Grip = Wrist.TransformPosition(HeldBall->GetRelativeLocation());
	const FVector Local = RootComponent->GetComponentTransform().InverseTransformPosition(Grip);
	const FVector Forward = RootComponent->GetComponentTransform().InverseTransformVectorNoScale(
		Pawns[0]->GetComponentTransform().TransformVectorNoScale(FVector(0, 1, 0))).GetSafeNormal();
	BallOff = Local - ReleasePath;
	BallOff -= Forward * FMath::Min(0.0, BallOff | Forward);
	Ball->SetRelativeLocation(ReleasePath + BallOff * ReleaseBlend);
	if (PitchFilm())
	{
		UE_LOG(LogKbuDirector, Display, TEXT("투구 표시 손끝 %s 공 %s"), *Local.ToString(), *Ball->GetRelativeLocation().ToString());
	}
}

void AKbuDirector::HoldBall(bool bHold, int32 Hand)
{
	if (bHold && !HeldBall)
	{
		HeldBall = NewObject<UStaticMeshComponent>(this);
		HeldBall->SetStaticMesh(Ball->GetStaticMesh());
		HeldBall->SetMaterial(0, Ball->GetMaterial(0));
		HeldBall->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		HeldBall->SetupAttachment(Crew[0]);
		HeldBall->RegisterComponent();
	}
	if (!HeldBall)
	{
		return;
	}
	HeldBall->SetVisibility(bHold);
	if (bHold && HeldIn != Hand)
	{
		HeldIn = Hand;
		const FKbuPalm Rest(Crew[0]->GetSkeletalMeshAsset()->GetRefSkeleton(), Hand == 1);
		HeldBall->AttachToComponent(Crew[0], FAttachmentTransformRules::KeepRelativeTransform, Hand == 0 ? TEXT("hand_r") : TEXT("hand_l"));
		HeldBall->SetRelativeLocation(Rest.Wrist.InverseTransformPosition(Rest.Wrist.GetLocation() + Rest.Ball));
		HeldBall->SetRelativeScale3D(FVector(BallScale / 1.5 / Rest.Wrist.GetScale3D().X));
	}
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
	const bool bBusy = Replay.PlayRunning() && (Me.Act != EKbuAct::None || M.Speed > 60.0);
	if (I == 0 && (PitchNow(Replay) < (bBusy ? 1.0 : 2.35) || (!Replay.PlayRunning() && M.Speed < 60.0)))
	{
		const auto Look = Id.IsValid() ? kbu::domain::MakePlayerLook(Pack.GetPlayer(Id), Pack.appearance) : kbu::domain::PlayerLook();
		static const float Arm = [] { float N = -999.0f; FParse::Value(FCommandLine::Get(), TEXT("KbuArm="), N); return N; }(); // 화면 확인용: 팔 각도
		FKbuPose Throw = FKbuPose::Pitching(PitchNow(Replay), bLeft, FVector((bLeft ? 1.0 : -1.0) * Look.releaseSideCm, 130.0, Look.releaseHeightCm), Arm > -900.0f ? Arm : Look.armAngleDeg);
		if (const auto* Pitch = Replay.DeliveryForPose(); Pitch && Throw.Held >= 0)
		{
			const FString Kind = KbuToFString(Pack.pitchTypes[Pitch->pitchType].nameKo);
			Throw.FingerSpread = Kind.Contains(TEXT("포크")) || Kind.Contains(TEXT("스플리터")) ? 10.0 : Kind.Contains(TEXT("커브")) ? -2.0 : 1.5;
		}
		return bBusy ? FKbuPose::Mix(Throw, FKbuPose::Running(M.Speed), FMath::SmoothStep(0.45, 1.0, Replay.PitchClock())) : Throw; // 타구를 쫓아가면 마무리를 줄인다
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
		P.Hand[1 - Glove] = Crew.Num() ? FVector(-GloveX * 20.0, 14, 44) : FVector(-GloveX * 20.0, -6, 50); // 맨손은 다치지 않게 몸 뒤로
		P.Fingers[Glove] = FVector(GloveX * 0.4, 0, 1);
		P.Palm[Glove] = FVector(0, 1, 0.1); // 미트 주머니가 투수 쪽, 손가락은 위로
		P.PalmWeight[Glove] = 1.0;
		// 입힌 선수 모형은 손 뼈 방향을 따로 정한다
		P.HandAim[Glove] = FVector(-GloveX * 0.2, 0.2, 0.95).GetSafeNormal(); // 미트는 투수를 본다
		P.HandFace[Glove] = FVector(0, 1, 0);
		P.HandAim[1 - Glove] = FVector(0, 0.45, -0.9).GetSafeNormal();
		P.HandFace[1 - Glove] = FVector(GloveX, 0, 0);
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
		for (int32 H = 0; H < 2; ++H) // 두 손바닥을 앞쪽 위로 연다
		{
			P.HandAim[H] = FVector(0, 0.85, -0.5).GetSafeNormal();
			P.HandFace[H] = FVector(H == 0 ? 0.45 : -0.45, 0.45, 0.75).GetSafeNormal();
		}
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

void AKbuDirector::LightPlayers()
{
	static const float SkyShare = []() { float Value = 0.18f; FParse::Value(FCommandLine::Get(), TEXT("KbuShare="), Value); return Value; }();
	static const bool bOff = FParse::Param(FCommandLine::Get(), TEXT("KbuNoKey")); // 화면 확인용: 전의 조명
	if (bOff)
	{
		return;
	}
	// 한동희는 얼굴을 승인받을 때의 조명과 재질 값을 그대로 쓴다
	auto Mine = [this](const USceneComponent* Part) { return Hero.ContainsByPredicate([Part](const TObjectPtr<USkeletalMeshComponent>& H) { return H.Get() == Part; }); };
	for (USkeletalMeshComponent* Part : Hero)
	{
		for (int32 M = 0; M < Part->GetNumMaterials(); ++M)
		{
			UMaterialInterface* Look = Part->GetMaterial(M);
			float Share = 1.0f;
			FLinearColor Tint = FLinearColor::White;
			if (!Look || !Look->GetScalarParameterValue(FHashedMaterialParameterInfo(TEXT("SkyShare")), Share))
			{
				continue;
			}
			Look->GetVectorParameterValue(FHashedMaterialParameterInfo(TEXT("Tint")), Tint);
			if (Share < 1.0f || Tint.R < 0.99f)
			{
				auto* Own = Cast<UMaterialInstanceDynamic>(Look);
				Own = Own ? Own : Part->CreateDynamicMaterialInstance(M, Look);
				Own->SetScalarParameterValue(TEXT("SkyShare"), 1.0f);
				Own->SetVectorParameterValue(TEXT("Tint"), FLinearColor::White);
				Own->SetVectorParameterValue(TEXT("SkinTone"), FLinearColor::White);
			}
		}
	}
	ForEachComponent<UMeshComponent>(false, [&Mine](UMeshComponent* Part)
	{
		// 이름표는 화면 표시용 동적 재질을 자체 생성한다. 선수 조명용 인스턴스를 중첩하지 않는다.
		if (Part->IsA<UWidgetComponent>()) return;
		if (!Part->LightingChannels.bChannel2 && !Mine(Part) && !Mine(Part->GetAttachParent()) && (Part->IsA<USkeletalMeshComponent>() || Cast<USkeletalMeshComponent>(Part->GetAttachParent())))
		{
			Part->SetLightingChannels(false, false, true);
			const auto* Skinned = Cast<USkeletalMeshComponent>(Part);
			const bool bNewCloth = Skinned && Skinned->GetSkeletalMeshAsset() && Skinned->GetSkeletalMeshAsset()->GetName() == TEXT("SKM_KBU_Show16");
			Part->SetScalarParameterValueOnMaterials(TEXT("SkyShare"), bNewCloth ? FMath::Clamp(SkyShare * 1.30f, 0.f, 1.f) : SkyShare);
		}
	});
}

// 창 크기가 바뀔 때마다 화면 비율을 다시 맞춘다 (KbuResolution.h)
void AKbuDirector::FitResolution()
{
	FVector2D Size = FVector2D::ZeroVector;
	if (GEngine && GEngine->GameViewport)
	{
		GEngine->GameViewport->GetViewportSize(Size);
	}
	const FIntPoint Window(Size.X, Size.Y);
	if (Window == FitWindow)
	{
		return;
	}
	FitWindow = Window;
	if (Shots.IsEmpty())
	{
		GetGameInstance()->GetSubsystem<UKbuSession>()->ApplyQuality();
	}
	else if (IConsoleVariable* Percent = IConsoleManager::Get().FindConsoleVariable(TEXT("r.ScreenPercentage"))) // 화면 확인(소프트웨어 렌더러) 때는 비율만 맞춘다
	{
		const float Fit = KbuFitPercent(Window, Percent->GetFloat() > 0.0f ? Percent->GetFloat() : 100.0f);
		Percent->Set(Fit, ECVF_SetByConsole);
		UE_LOG(LogKbuDirector, Display, TEXT("화면 비율 %.3f%% (창 %dx%d)"), Fit, Window.X, Window.Y);
	}
}

void AKbuDirector::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	FitResolution();
	// 촬영 전용. 같은 투구 시각에 여덟 방향을 담고 난 뒤에만 세션을 진행한다.
	if (OrbitHold > 0)
	{
		--OrbitHold;
		FScreenshotRequest::RequestScreenshot(ShotDir / FString::Printf(TEXT("view%d_%02d.png"), int32(GFrameCounter % 8), ShotsTaken), false, false);
		return;
	}
	LightPlayers();
	TakeShots(DeltaSeconds);
	auto* Session = GetGameInstance()->GetSubsystem<UKbuSession>();
	if (Weeks > 0 && Session->Franchise() && !Session->Franchise()->Advancing())
	{
		--Weeks;
		Session->Advance(EKbuAdvance::Week);
	}
	RunBot();
	// 촬영용으로 경기 시작 전 원단과 등판을 준비한다. 경기 중에는 원래 시간 간격을 쓴다.
	Session->Tick(PitchFilm() && Clock < 0.61f && Current ? 0.0f : DeltaSeconds);
	if (Current != Session->Match())
	{
		Current = Session->Match();
		SurfaceWear.Reset();
		for (int32& Code : LastWear) Code = INDEX_NONE;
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
	MeasurePerf();
	MeasureFeet(DeltaSeconds);
}
