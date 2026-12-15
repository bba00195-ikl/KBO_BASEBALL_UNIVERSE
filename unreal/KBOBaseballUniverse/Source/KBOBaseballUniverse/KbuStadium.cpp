#include "KbuStadium.h"

#include "Components/InstancedStaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Components/WidgetComponent.h"
#include "Engine/GameInstance.h"
#include "KbuBoard.h"
#include "KbuCoreApi.h"
#include "KbuSession.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "UObject/ConstructorHelpers.h"

AKbuStadium::AKbuStadium()
{
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	static ConstructorHelpers::FObjectFinder<UStaticMesh> CubeMesh(TEXT("/Engine/BasicShapes/Cube.Cube"));
	static ConstructorHelpers::FObjectFinder<UStaticMesh> CylinderMesh(TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> Basic(TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));
	Cube = CubeMesh.Object;
	Cylinder = CylinderMesh.Object;
	Material = Basic.Object;
	Screen = CreateDefaultSubobject<UWidgetComponent>(TEXT("Screen"));
	Screen->SetupAttachment(RootComponent);
	Screen->SetDrawSize(FVector2D(1600.0, 586.0));
	Screen->SetRelativeRotation(FRotator(0.0, 180.0, 0.0)); // 홈 쪽을 본다
	Screen->SetRelativeScale3D(FVector(1.8));
	Screen->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Screen->SetBlendMode(EWidgetBlendMode::Opaque);
	Screen->SetRedrawTime(0.25f);
	Screen->SetWindowFocusable(false);
}

void AKbuStadium::Add(UStaticMesh* Mesh, const FVector& Location, const FVector& Scale, const FLinearColor& Color, double Yaw)
{
	TObjectPtr<UInstancedStaticMeshComponent>& Group = Groups.FindOrAdd(Mesh->GetName() + Color.ToString());
	if (!Group)
	{
		Group = NewObject<UInstancedStaticMeshComponent>(this);
		Group->SetStaticMesh(Mesh);
		Group->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Group->SetCastShadow((Scale.X > 0.5 || Scale.Z > 5.0) && Location.Z < 2900.0); // 관중 2만 명의 그림자는 그리지 않는다
		Group->SetupAttachment(RootComponent);
		auto* Dynamic = UMaterialInstanceDynamic::Create(Material, this);
		Dynamic->SetVectorParameterValue(TEXT("Color"), Color);
		Group->SetMaterial(0, Dynamic);
		Group->RegisterComponent();
	}
	Group->AddInstance(FTransform(FRotator(0.0, Yaw, 0.0), Location, Scale));
}

void AKbuStadium::Build(const kbu::domain::Stadium& Stadium, const FLinearColor& HomeColor)
{
	for (const auto& [Key, Group] : Groups)
	{
		Group->DestroyComponent();
	}
	Groups.Reset();

	const FLinearColor Grass(0.035f, 0.150f, 0.030f);
	const FLinearColor Light(0.045f, 0.185f, 0.037f);
	const FLinearColor Dirt(0.240f, 0.115f, 0.055f);
	const FLinearColor Chalk(0.85f, 0.85f, 0.85f);
	const FLinearColor Concrete(0.16f, 0.17f, 0.18f);
	const FLinearColor Wall(0.012f, 0.045f, 0.090f);

	// 그라운드. 겹치는 면이 떨리지 않게 윗면 높이를 1cm씩 다르게 둔다
	auto Slab = [this](UStaticMesh* Mesh, const FVector2D& At, double SizeX, double SizeY, double Top, const FLinearColor& C, double Yaw = 0.0)
	{ Add(Mesh, FVector(At.X, At.Y, Top - 10.0), FVector(SizeX / 100.0, SizeY / 100.0, 0.2), C, Yaw); };
	Slab(Cube, FVector2D(5000, 0), 60000, 60000, -20, Concrete);
	for (int32 I = 0; I < 19; ++I) // 깎은 결
	{
		Slab(Cube, FVector2D(-3000.0 + I * 900.0, 0), 900, 23000, 0, I % 2 == 0 ? Grass : Light);
	}
	constexpr double Root = UE_DOUBLE_INV_SQRT_2;
	Slab(Cylinder, FVector2D(1844, 0), 5800, 5800, 1, Dirt); // 내야 흙 (반지름 95피트)
	for (const double Side : {-1.0, 1.0})
	{
		// 파울 지역은 다시 잔디로 덮는다: 파울 라인 방향으로 길고, 라인에서 90cm 바깥부터
		const FVector2D Along(Root, Side * Root);
		const FVector2D Out(-Root, Side * Root);
		Slab(Cube, Along * 2000.0 + Out * 1590.0, 7000, 3000, 2, Grass, Side * 45.0);
	}
	const auto First = kbu::match::BasePoint(1);
	Slab(Cube, FVector2D(First.y, 0), 2440, 2440, 2, Light, 45.0);
	Slab(Cylinder, FVector2D::ZeroVector, 800, 800, 3, Dirt);
	Slab(Cylinder, FVector2D(1844, 0), 550, 550, 4, Dirt);
	Slab(Cube, FVector2D(1844, 0), 15, 61, 8, Chalk); // 투수판
	for (int32 B = 1; B < 4; ++B)
	{
		const auto P = kbu::match::BasePoint(B);
		Slab(Cube, FVector2D(P.y, P.x), 46, 46, 9, Chalk, 45.0);
	}
	Slab(Cube, FVector2D(0, 0), 43, 43, 5, Chalk);
	for (const double Side : {-1.0, 1.0}) // 타석
	{
		const double Y = Side * 97.0;
		Slab(Cube, FVector2D(-91, Y), 8, 122, 5, Chalk);
		Slab(Cube, FVector2D(91, Y), 8, 122, 5, Chalk);
		Slab(Cube, FVector2D(0, Y - 61), 182, 8, 5, Chalk);
		Slab(Cube, FVector2D(0, Y + 61), 182, 8, 5, Chalk);
	}

	if (Stadium.fence.size() < 2)
	{
		return;
	}
	// 담장 선: 왼쪽 폴 → 외야 → 오른쪽 폴 → 파울 지역 → 홈 뒤 → 왼쪽 폴
	struct FPoint
	{
		FVector2D At;
		double Height;
		bool bOutfield;
	};
	TArray<FPoint> Line;
	auto Polar = [](double Deg, double R) { return FVector2D(R * FMath::Cos(FMath::DegreesToRadians(Deg)), R * FMath::Sin(FMath::DegreesToRadians(Deg))); };
	const auto& F = Stadium.fence;
	for (std::size_t I = 0; I + 1 < F.size(); ++I)
	{
		const int32 Steps = FMath::Max(1, FMath::CeilToInt((F[I + 1].angleDeg - F[I].angleDeg) / 4.0)); // 각진 곳을 잘게 나눈다
		for (int32 K = 0; K < Steps; ++K)
		{
			const double A = static_cast<double>(K) / Steps;
			Line.Add({Polar(FMath::Lerp(double(F[I].angleDeg), double(F[I + 1].angleDeg), A), FMath::Lerp(double(F[I].distanceCm), double(F[I + 1].distanceCm), A)), FMath::Max(double(F[I].heightCm), double(F[I + 1].heightCm)), true});
		}
	}
	Line.Add({Polar(F.back().angleDeg, F.back().distanceCm), 120.0, false});
	for (const double Deg : {50.0, 58.0, 72.0, 95.0, 120.0, 145.0, 165.0, 180.0, 195.0, 215.0, 240.0, 265.0, 288.0, 302.0, 310.0})
	{
		// 파울 라인에서 18m 떨어진 선과, 홈 뒤 18m 원
		const double Off = FMath::Min(FMath::Abs(FMath::FindDeltaAngleDegrees(Deg, 45.0)), FMath::Abs(FMath::FindDeltaAngleDegrees(Deg, -45.0)));
		const double Pole = Deg < 180.0 ? F.back().distanceCm : F.front().distanceCm;
		const double R = Off < 90.0 ? FMath::Min(Pole * 0.98, 1800.0 / FMath::Sin(FMath::DegreesToRadians(Off))) : 1800.0;
		Line.Add({Polar(Deg, R), Off < 90.0 ? 120.0 : 250.0, false});
	}

	// 꼭짓점마다 바깥 방향을 정해 관중석 줄이 이어지게 한다
	TArray<FVector2D> Outs;
	for (int32 I = 0; I < Line.Num(); ++I)
	{
		const FVector2D A = (Line[I].At - Line[(I + Line.Num() - 1) % Line.Num()].At).GetSafeNormal();
		const FVector2D B = (Line[(I + 1) % Line.Num()].At - Line[I].At).GetSafeNormal();
		const FVector2D N = FVector2D(A.Y + B.Y, -A.X - B.X).GetSafeNormal();
		Outs.Add(N / FMath::Max(FVector2D::DotProduct(N, FVector2D(B.Y, -B.X)), 0.6));
	}

	FRandomStream Random(Stadium.fence.size() * 977 + static_cast<int32>(F[0].distanceCm));
	const FLinearColor Crowd[] = {HomeColor, HomeColor * 0.6f, FLinearColor(0.7f, 0.7f, 0.72f), FLinearColor(0.10f, 0.10f, 0.12f), FLinearColor(0.35f, 0.08f, 0.07f), FLinearColor(0.42f, 0.26f, 0.17f)};
	for (int32 I = 0; I < Line.Num(); ++I)
	{
		const FPoint& A = Line[I];
		const FPoint& B = Line[(I + 1) % Line.Num()];
		const FVector2D Dir = (B.At - A.At).GetSafeNormal();
		const double Length = (B.At - A.At).Size();
		const double Yaw = FMath::RadiansToDegrees(FMath::Atan2(Dir.Y, Dir.X));
		const FVector2D Mid = (A.At + B.At) * 0.5;
		const FVector2D Out(Dir.Y, -Dir.X); // 그라운드 바깥쪽
		Add(Cube, FVector(Mid.X, Mid.Y, A.Height * 0.5), FVector(Length / 100.0 + 0.1, 0.25, A.Height / 100.0), Wall, Yaw);
		if (A.bOutfield)
		{
			Add(Cube, FVector(Mid.X, Mid.Y, A.Height + 5.0), FVector(Length / 100.0 + 0.1, 0.3, 0.1), FLinearColor(0.75f, 0.55f, 0.02f), Yaw);
		}
		// 관중석: 85cm 깊이 계단을 두 줄씩 묶는다. 외야는 낮고 내야는 높다. 중견수 뒤는 타자 시야라 비운다
		const bool bBackdrop = A.bOutfield && FMath::Abs(Mid.Y) < 1300.0;
		const int32 Rows = A.bOutfield ? 9 : 17;
		for (int32 R = 0; R < Rows; ++R)
		{
			const double Deep = 300.0 + R * 170.0;
			const double High = A.Height * 0.6 + 60.0 + R * (A.bOutfield ? 75.0 : 92.0) + (!A.bOutfield && R >= 9 ? 330.0 : 0.0); // 내야 2층
			const FVector2D RowA = A.At + Outs[I] * Deep;
			const FVector2D RowB = B.At + Outs[(I + 1) % Line.Num()] * Deep;
			const FVector2D At = (RowA + RowB) * 0.5;
			const double Wide = (RowB - RowA).Size() + 30.0;
			Add(Cube, FVector(At.X, At.Y, High * 0.5), FVector(Wide / 100.0, 1.7, High / 100.0), bBackdrop ? FLinearColor(0.01f, 0.03f, 0.02f) : Concrete, Yaw);
			for (double S = -Wide * 0.5 + 60.0; S < Wide * 0.5 - 40.0 && !bBackdrop; S += 62.0)
			{
				if (Random.FRand() < 0.72f)
				{
					const FVector2D Seat = At + Dir * (S + Random.FRandRange(-8.0f, 8.0f)) + Out * Random.FRandRange(-50.0f, 50.0f);
					const float Pick = Random.FRand();
					const int32 C = Pick < 0.42f ? 0 : Pick < 0.55f ? 1 : 2 + static_cast<int32>(Random.FRandRange(0.0f, 2.99f));
					Add(Cube, FVector(Seat.X, Seat.Y, High + 36.0), FVector(0.30, 0.42, 0.72), Crowd[C], Yaw);
					Add(Cube, FVector(Seat.X, Seat.Y, High + 86.0), FVector(0.2, 0.2, 0.25), Crowd[5], Yaw);
				}
			}
		}
	}
	if (Stadium.roof == kbu::domain::Roof::Dome)
	{
		const FLinearColor Shell(0.30f, 0.31f, 0.33f);
		for (int32 I = 0; I < 48; ++I)
		{
			const double Deg = I * 7.5;
			const FVector2D At = FVector2D(5200.0, 0.0) + Polar(Deg, 13000.0);
			Add(Cube, FVector(At.X, At.Y, 3000.0), FVector(0.5, 17.5, 60.0), Shell, Deg);
		}
		Add(Cylinder, FVector(5200.0, 0.0, 6050.0), FVector(262.0, 262.0, 1.0), Shell);
		for (int32 I = -4; I <= 4; ++I) // 천장 조명
		{
			Add(Cube, FVector(5200.0 + I * 1900.0, 0.0, 5960.0), FVector(1.5, 150.0, 0.4), FLinearColor(0.95f, 0.95f, 0.9f));
		}
	}
	// 파울 라인·폴대·조명탑
	for (const auto* P : {&F.front(), &F.back()})
	{
		const FVector2D End = Polar(P->angleDeg, P->distanceCm);
		Slab(Cube, End * 0.5 + End.GetSafeNormal() * 60.0, End.Size() - 120.0, 8, 6, Chalk, P->angleDeg);
		Add(Cylinder, FVector(End.X, End.Y, 900.0), FVector(0.2, 0.2, 18.0), FLinearColor(0.85f, 0.60f, 0.02f));
	}
	for (const double Deg : {-128.0, -75.0, -30.0, 30.0, 75.0, 128.0})
	{
		const FVector2D At = Polar(Deg, FMath::Abs(Deg) < 60.0 ? 15500.0 : FMath::Abs(Deg) < 100.0 ? 8200.0 : 5800.0);
		Add(Cylinder, FVector(At.X, At.Y, 2100.0), FVector(1.2, 1.2, 42.0), Concrete);
		Add(Cube, FVector(At.X, At.Y, 4300.0), FVector(0.6, 14.0, 8.0), FLinearColor(0.9f, 0.9f, 0.85f), Deg);
	}
	// 전광판
	Add(Cube, FVector(F[F.size() / 2].distanceCm + 2100.0, 0.0, 1500.0), FVector(2.0, 30.0, 11.0), FLinearColor(0.01f, 0.01f, 0.015f));
	Screen->SetRelativeLocation(FVector(F[F.size() / 2].distanceCm + 1995.0, 0.0, 1500.0));
	if (!Screen->GetSlateWidget())
	{
		Screen->SetSlateWidget(MakeKbuBoard(GetGameInstance()->GetSubsystem<UKbuSession>()));
	}
}
