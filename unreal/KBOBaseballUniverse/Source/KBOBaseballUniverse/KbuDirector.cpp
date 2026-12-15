#include "KbuDirector.h"

#include "Components/DirectionalLightComponent.h"
#include "Components/SkyAtmosphereComponent.h"
#include "Components/SkyLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/GameInstance.h"
#include "Engine/StaticMesh.h"
#include "KbuCoreSubsystem.h"
#include "KbuMatch.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "UObject/ConstructorHelpers.h"
#include "UnrealClient.h"

DEFINE_LOG_CATEGORY_STATIC(LogKbuDirector, Log, All);

namespace
{
constexpr double PlayerHeight = 183.0;

FLinearColor TeamColor(const FKbuCoreData& Data, kbu::TeamId Team)
{
	const auto* Kit = Data.Pack.appearance.FindKit(Data.Pack.GetTeam(Team).sourceId);
	const uint32 Rgb = Kit != nullptr ? Kit->primary : 0x1F3A5F;
	return FLinearColor(FColor((Rgb >> 16) & 0xFF, (Rgb >> 8) & 0xFF, Rgb & 0xFF));
}
} // namespace

AKbuDirector::AKbuDirector()
{
	PrimaryActorTick.bCanEverTick = true;
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));

	static ConstructorHelpers::FObjectFinder<UStaticMesh> CubeMesh(TEXT("/Engine/BasicShapes/Cube.Cube"));
	static ConstructorHelpers::FObjectFinder<UStaticMesh> CylinderMesh(TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
	static ConstructorHelpers::FObjectFinder<UStaticMesh> SphereMesh(TEXT("/Engine/BasicShapes/Sphere.Sphere"));
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> Basic(TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));
	Cube = CubeMesh.Object;
	Cylinder = CylinderMesh.Object;
	Sphere = SphereMesh.Object;
	Material = Basic.Object;

	auto* Sun = CreateDefaultSubobject<UDirectionalLightComponent>(TEXT("Sun"));
	Sun->SetupAttachment(RootComponent);
	Sun->SetRelativeRotation(FRotator(-50.0, 35.0, 0.0));
	Sun->SetIntensity(8.0f);
	Sun->bAtmosphereSunLight = true;
	CreateDefaultSubobject<USkyAtmosphereComponent>(TEXT("Atmosphere"))->SetupAttachment(RootComponent);
	auto* Sky = CreateDefaultSubobject<USkyLightComponent>(TEXT("Sky"));
	Sky->SetupAttachment(RootComponent);
	Sky->bRealTimeCapture = true;
}

void AKbuDirector::BeginPlay()
{
	Super::BeginPlay();
	uint64 Seed = 1;
	uint32 Away = 0;
	uint32 Home = 1;
	FParse::Value(FCommandLine::Get(), TEXT("KbuSeed="), Seed);
	FParse::Value(FCommandLine::Get(), TEXT("KbuAway="), Away);
	FParse::Value(FCommandLine::Get(), TEXT("KbuHome="), Home);
	FParse::Value(FCommandLine::Get(), TEXT("KbuSpeed="), Speed);
	FString Times;
	FParse::Value(FCommandLine::Get(), TEXT("KbuShotDir="), ShotDir);
	if (FParse::Value(FCommandLine::Get(), TEXT("KbuShots="), Times, false))
	{
		TArray<FString> Parts;
		Times.ParseIntoArray(Parts, TEXT(","));
		for (const FString& P : Parts)
		{
			Shots.Add(FCString::Atof(*P));
		}
	}
	StartGame(Seed, Away, Home);
}

void AKbuDirector::TakeShots(float DeltaSeconds)
{
	Clock += DeltaSeconds;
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

void AKbuDirector::EndPlay(const EEndPlayReason::Type Reason)
{
	Current.Reset(); // 코어 스레드를 먼저 끝낸다
	Super::EndPlay(Reason);
}

bool AKbuDirector::StartGame(uint64 Seed, uint32 Away, uint32 Home)
{
	Current.Reset();
	const auto* Core = GetGameInstance() ? GetGameInstance()->GetSubsystem<UKbuCoreSubsystem>() : nullptr;
	const TSharedPtr<FKbuCoreData> Data = Core ? Core->Data() : nullptr;
	if (!Data || Away >= Data->Pack.teams.size() || Home >= Data->Pack.teams.size() || Away == Home)
	{
		UE_LOG(LogKbuDirector, Error, TEXT("경기를 시작할 수 없습니다 (데이터 팩 또는 팀 번호 %u, %u)"), Away, Home);
		return false;
	}
	kbu::match::GameSetup Setup;
	Setup.seed = Seed;
	Setup.away.team = kbu::TeamId(Away);
	Setup.home.team = kbu::TeamId(Home);
	TSharedPtr<FKbuMatch> Next = MakeShared<FKbuMatch>(Data.ToSharedRef());
	FString Error;
	if (!Next->Start(Setup, kbu::match::ControlConfig(), Error))
	{
		UE_LOG(LogKbuDirector, Error, TEXT("경기 시작 실패: %s"), *Error);
		return false;
	}
	Current = MoveTemp(Next);
	ShownTeam = -1;
	Reported = 0;
	UE_LOG(LogKbuDirector, Display, TEXT("경기 시작: %s vs %s, 시드 %llu"), *KbuToFString(Data->Pack.GetTeam(Setup.away.team).nameKo),
		*KbuToFString(Data->Pack.GetTeam(Setup.home.team).nameKo), Seed);

	BuildField();
	if (Pawns.IsEmpty())
	{
		for (int32 I = 0; I < 13; ++I)
		{
			Pawns.Add(AddMesh(Cylinder, FVector::ZeroVector, FVector(0.5, 0.5, PlayerHeight / 100.0), FLinearColor::White));
		}
		Ball = AddMesh(Sphere, FVector::ZeroVector, FVector(0.22), FLinearColor::White); // 잘 보이게 실제(지름 7.3cm)의 3배
	}
	return true;
}

UStaticMeshComponent* AKbuDirector::AddMesh(UStaticMesh* Mesh, const FVector& Location, const FVector& Scale, const FLinearColor& Color,
	const FRotator& Rotation)
{
	auto* Out = NewObject<UStaticMeshComponent>(this);
	Out->SetStaticMesh(Mesh);
	Out->SetMobility(EComponentMobility::Movable);
	Out->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Out->SetupAttachment(RootComponent);
	Out->SetRelativeLocationAndRotation(Location, Rotation);
	Out->SetRelativeScale3D(Scale);
	SetColor(Out, Color);
	Out->RegisterComponent();
	return Out;
}

void AKbuDirector::SetColor(UStaticMeshComponent* Mesh, const FLinearColor& Color)
{
	auto* Dynamic = Cast<UMaterialInstanceDynamic>(Mesh->GetMaterial(0));
	if (Dynamic == nullptr)
	{
		Dynamic = UMaterialInstanceDynamic::Create(Material, this);
		Mesh->SetMaterial(0, Dynamic);
	}
	Dynamic->SetVectorParameterValue(TEXT("Color"), Color);
}

// 임시 구장: 잔디·내야 흙·베이스·파울 라인과 실제 펜스 거리·높이 (docs/20 7-2)
void AKbuDirector::BuildField()
{
	for (UStaticMeshComponent* Old : Field)
	{
		Old->DestroyComponent();
	}
	Field.Reset();
	const FKbuCoreData& Data = Current->Data();
	const auto& Stadium = Data.Pack.GetStadium(Data.Pack.GetTeam(Current->Game().CurrentSetup().home.team).homeStadium);
	const FLinearColor Grass(0.05f, 0.22f, 0.04f);
	const FLinearColor Dirt(0.30f, 0.14f, 0.06f);

	Field.Add(AddMesh(Cube, FVector(5500, 0, -10), FVector(170, 220, 0.2), Grass));
	const auto First = kbu::match::BasePoint(1);
	const FVector Center = KbuToUe(0.0, First.y, 0.0);
	Field.Add(AddMesh(Cube, Center + FVector(0, 0, -9), FVector(32, 32, 0.2), Dirt, FRotator(0, 45, 0)));
	Field.Add(AddMesh(Cube, Center + FVector(0, 0, -8), FVector(23, 23, 0.2), Grass, FRotator(0, 45, 0)));
	Field.Add(AddMesh(Cylinder, KbuToUe(0, 1840, 1), FVector(5.5, 5.5, 0.1), Dirt));
	for (int32 B = 0; B < 4; ++B)
	{
		const auto P = kbu::match::BasePoint(B);
		Field.Add(AddMesh(Cube, KbuToUe(P.x, P.y, 4), FVector(0.46, 0.46, 0.08), FLinearColor::White, FRotator(0, 45, 0)));
	}
	for (std::size_t I = 0; I + 1 < Stadium.fence.size(); ++I)
	{
		auto At = [](const kbu::domain::FencePoint& F)
		{
			const double A = FMath::DegreesToRadians(F.angleDeg);
			return KbuToUe(F.distanceCm * FMath::Sin(A), F.distanceCm * FMath::Cos(A), 0.0);
		};
		const auto& F0 = Stadium.fence[I];
		const auto& F1 = Stadium.fence[I + 1];
		const FVector A = At(F0);
		const FVector B = At(F1);
		const double Height = FMath::Max(F0.heightCm, F1.heightCm);
		Field.Add(AddMesh(Cube, (A + B) * 0.5 + FVector(0, 0, Height * 0.5), FVector((B - A).Size() / 100.0, 0.2, Height / 100.0),
			FLinearColor(0.02f, 0.08f, 0.20f), (B - A).Rotation()));
	}
	if (!Stadium.fence.empty())
	{
		for (const auto* F : {&Stadium.fence.front(), &Stadium.fence.back()})
		{
			const double Yaw = F->angleDeg; // UE: +X 중견수, +Y 1루 → 각도 부호가 같다
			Field.Add(AddMesh(Cube, FRotator(0, Yaw, 0).Vector() * (F->distanceCm * 0.5) + FVector(0, 0, 1.5),
				FVector(F->distanceCm / 100.0, 0.1, 0.03), FLinearColor::White, FRotator(0, Yaw, 0)));
		}
	}
}

void AKbuDirector::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	TakeShots(DeltaSeconds);
	if (!Current)
	{
		return;
	}
	Current->Tick(DeltaSeconds * FMath::Clamp(Speed, 0.0f, 100.0f));
	const FKbuReplay& Replay = Current->Replay();
	for (; Reported < Replay.Mismatches().Num(); ++Reported)
	{
		UE_LOG(LogKbuDirector, Warning, TEXT("화면과 코어가 어긋나 다시 맞춤: %s"), *Replay.Mismatches()[Reported]);
	}

	const int32 Batting = Replay.Board().BattingTeam();
	if (Batting != ShownTeam)
	{
		ShownTeam = Batting;
		const auto Setup = Current->Game().CurrentSetup();
		const FLinearColor Colors[2] = {TeamColor(Current->Data(), Setup.away.team), TeamColor(Current->Data(), Setup.home.team)};
		for (int32 I = 0; I < Pawns.Num(); ++I)
		{
			SetColor(Pawns[I], Colors[I < 9 ? 1 - Batting : Batting]);
		}
	}
	const FKbuView& View = Replay.View();
	for (int32 I = 0; I < Pawns.Num(); ++I)
	{
		const FKbuPawnView& P = I < 9 ? View.Fielders[I] : I == 9 ? View.Batter : View.Runners[I - 10];
		Pawns[I]->SetVisibility(P.bVisible);
		Pawns[I]->SetRelativeLocation(KbuToUe(P.Pos.X, P.Pos.Y, PlayerHeight * 0.5));
	}
	Ball->SetVisibility(View.bBall);
	Ball->SetRelativeLocation(KbuToUe(View.Ball.X, View.Ball.Y, View.Ball.Z));
}