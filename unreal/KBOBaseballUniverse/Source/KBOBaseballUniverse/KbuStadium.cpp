#include "KbuStadium.h"

#include "Components/HierarchicalInstancedStaticMeshComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/SpotLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Components/WidgetComponent.h"
#include "Engine/GameInstance.h"
#include "KbuBoard.h"
#include "KbuParkBoards.h"
#include "KbuCoreApi.h"
#include "KbuSession.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Misc/PackageName.h"
#include "UObject/ConstructorHelpers.h"

namespace
{
enum class EExtra : uint8
{
	None,
	Pool,   // 3루 쪽 위층 수영장 (대전)
	Bridge, // 전광판 위 다리 모양 철골 (사직)
};
enum class EMow : uint8
{
	Across,
	Along,
	Checker,
};

// 구장별 겉모습. 담장 모양·높이는 데이터 팩에 있고, 여기서는 관중석·지붕·조명·전광판만 단순한 모형으로 구분한다.
// 치수는 공개 자료로 확인한 것(대전·대구·사직 전광판 위치 등) 말고는 어림값이다 (docs/20 §5.0)
struct FParkLook
{
	const char* Id;
	int32 LeftRows;  // 외야 관중석 줄
	int32 RightRows;
	int32 InRows;    // 내야 관중석 줄
	int32 DeckRow;   // 이 줄부터 위층
	double DeckLift; // 위층이 떠 있는 높이 (cm)
	int32 Lawn;      // 외야 잔디석: 1 왼쪽, 2 오른쪽
	bool bCanopy;    // 내야 위층 지붕
	bool bRoofLamps; // 내야 조명이 지붕 위에 있다 (없으면 조명탑)
	double LampDeg;  // 외야 조명탑 각도 (0 = 없음)
	double BoardDeg;
	double BoardM;   // 전광판 너비 (m)
	EMow Mow;
	EExtra Extra;
	FLinearColor Seat;
	FLinearColor Wall;
};
const FParkLook Looks[] = {
	{"kbo:stadium_jamsil", 12, 12, 19, 10, 380.0, 0, false, false, 30.0, 0.0, 34.0, EMow::Across, EExtra::None, FLinearColor(0.10f, 0.12f, 0.22f), FLinearColor(0.012f, 0.060f, 0.045f)},
	{"kbo:stadium_new_jamsil", 8, 8, 19, 10, 380.0, 0, true, true, 30.0, 0.0, 20.0, EMow::Across, EExtra::None, FLinearColor(0.45f, 0.10f, 0.12f), FLinearColor(0.020f, 0.052f, 0.146f)}, // 모형 에셋이 없을 때만 쓴다
	{"kbo:stadium_incheon", 5, 8, 18, 10, 360.0, 1, true, false, 34.0, 0.0, 48.0, EMow::Checker, EExtra::None, FLinearColor(0.20f, 0.05f, 0.05f), FLinearColor(0.012f, 0.050f, 0.030f)},
	{"kbo:stadium_gocheok", 7, 7, 21, 9, 420.0, 0, false, true, 0.0, 0.0, 30.0, EMow::Along, EExtra::None, FLinearColor(0.16f, 0.06f, 0.08f), FLinearColor(0.010f, 0.035f, 0.070f)},
	{"kbo:stadium_daejeon", 7, 3, 16, 8, 420.0, 1, true, true, 38.0, -30.0, 42.0, EMow::Checker, EExtra::Pool, FLinearColor(0.22f, 0.10f, 0.03f), FLinearColor(0.015f, 0.018f, 0.024f)},
	{"kbo:stadium_daegu", 8, 6, 16, 9, 380.0, 0, true, true, 36.0, 27.0, 36.0, EMow::Along, EExtra::None, FLinearColor(0.05f, 0.11f, 0.24f), FLinearColor(0.008f, 0.040f, 0.110f)},
	{"kbo:stadium_gwangju", 6, 6, 16, 9, 360.0, 3, true, true, 32.0, 0.0, 34.0, EMow::Across, EExtra::None, FLinearColor(0.24f, 0.04f, 0.04f), FLinearColor(0.014f, 0.060f, 0.030f)},
	{"kbo:stadium_sajik", 11, 11, 24, 99, 0.0, 0, false, false, 33.0, 0.0, 35.0, EMow::Along, EExtra::Bridge, FLinearColor(0.22f, 0.09f, 0.03f), FLinearColor(0.012f, 0.055f, 0.045f)},
	{"kbo:stadium_changwon", 6, 6, 15, 8, 440.0, 2, true, true, 35.0, 0.0, 33.0, EMow::Checker, EExtra::None, FLinearColor(0.05f, 0.12f, 0.17f), FLinearColor(0.010f, 0.030f, 0.060f)},
	{"kbo:stadium_suwon", 5, 5, 17, 11, 340.0, 0, true, false, 28.0, 0.0, 30.0, EMow::Across, EExtra::None, FLinearColor(0.12f, 0.12f, 0.13f), FLinearColor(0.020f, 0.020f, 0.022f)},
};
const FParkLook Minor{"", 0, 0, 5, 99, 0.0, 3, false, false, 30.0, 0.0, 14.0, EMow::Across, EExtra::None, FLinearColor(0.10f, 0.16f, 0.22f), FLinearColor(0.012f, 0.045f, 0.090f)}; // 퓨처스 구장

const FParkLook& LookOf(const kbu::domain::Stadium& S)
{
	for (const FParkLook& L : Looks)
	{
		if (S.sourceId == L.Id)
		{
			return L;
		}
	}
	return S.capacity < 5000 ? Minor : Looks[0];
}

#include "KbuJamsilSeats.inl"
#include "KbuNewJamsilSeats.inl"
#include "KbuLandersSeats.inl"
#include "KbuDaeguSeats.inl"
#include "KbuSajikSeats.inl"
#include "KbuChangwonSeats.inl"
#include "KbuGocheokSeats.inl"
#include "KbuSuwonSeats.inl"
#include "KbuDaejeonSeats.inl"
#include "KbuGwangjuSeats.inl"

namespace
{
FLinearColor Hex(const TCHAR* S) { return FLinearColor(FColor::FromHex(S)); }

// 타순 화면은 높이 900에 맞춰 짰다: 위젯 크기를 높이 900으로 바꾸고 그만큼 줄여 실제 크기는 그대로
void FitBoard(UWidgetComponent* Screen)
{
	const FVector2D Size = Screen->GetDrawSize();
	const double K = 900.0 / FMath::Max(Size.Y, 1.0);
	Screen->SetDrawSize(Size * K);
	Screen->SetRelativeScale3D(Screen->GetRelativeScale3D() / K);
}

// 구장별 전광판 타순 화면 (2024~2026 실제 사진을 따라). Kind = AKbuStadium::Kind, Size = 위젯 크기
FKbuBoardLook ParkBoard(int32 Kind, const FVector2D& Size)
{
	FKbuBoardLook L;
	L.Aspect = float(Size.X / FMath::Max(Size.Y, 1.0));
	switch (Kind)
	{
	case 1: // 잠실: 맨 위 이닝 점수, 원정 왼쪽·홈 오른쪽, 가운데 투수와 타자, 검정·진홍
	case 2: // New잠실도 같은 화면
		L.Art = TEXT("jamsil.jpg");
		L.Score = EKbuBoardScore::Top;
		L.bPitcher = true;
		L.Back = Hex(TEXT("0A0507"));
		L.Panel = Hex(TEXT("2A0A12"));
		L.PanelLine = Hex(TEXT("8A1832"));
		L.CardBack = Hex(TEXT("1E0610"));
		L.Label = Hex(TEXT("FF6E96"));
		L.Mark = Hex(TEXT("FF9A3C"));
		L.ArmMark = Hex(TEXT("FFB43C"));
		L.Sky = Hex(TEXT("F2F2F2"));
		break;
	case 8: // 대전 [2026-03-29 사진]: 왼쪽 넓은 타순(지금 타자 줄은 주황 띠), 가운데 주황 사선, 오른쪽 수비 배치도, 맨 아래 이닝 점수와 볼카운트
		L.Art = TEXT("daejeon.jpg");
		L.Score = EKbuBoardScore::Bottom;
		L.bBand = false;
		L.Side = 0.32f;
		L.Middle = 0.44f;
		L.SideRight = 0.24f;
		L.RowOn = Hex(TEXT("F0482A"));
		L.RightPane = EKbuBoardPane::Defense;
		L.Back = Hex(TEXT("080605"));
		L.Panel = Hex(TEXT("1A1410"));
		L.PanelLine = Hex(TEXT("FF6A00"));
		L.CardBack = Hex(TEXT("3A1600"));
		L.Head = Hex(TEXT("FF7A14"));
		L.Label = Hex(TEXT("FF8A28"));
		L.Field = Hex(TEXT("15120F"));
		L.ArmMark = Hex(TEXT("FF7A14"));
		L.Number = Hex(TEXT("FFFFFF")); // 주황 띠 위에서도 읽히게
		break;
	case 10: // 광주: 홈(KIA) 왼쪽, 가운데 위 이닝 점수·아래 투수, 빨강·검정
		L.Art = TEXT("gwangju.jpg");
		L.Side = 0.20f;
		L.Middle = 0.60f;
		L.RowOn = Hex(TEXT("D7142B"));
		L.bHomeLeft = true;
		L.Score = EKbuBoardScore::CenterTop;
		L.bPitcher = true;
		L.bBand = false;
		L.Back = Hex(TEXT("060404"));
		L.Panel = Hex(TEXT("1E0A0A"));
		L.PanelLine = Hex(TEXT("D01E24"));
		L.CardBack = Hex(TEXT("2A0606"));
		L.Label = Hex(TEXT("BFEFFF"));
		L.StatBox = Hex(TEXT("1E5FB4")) * FLinearColor(1, 1, 1, 0.88f); // 실제 광주: 기록 칸은 하늘색·파랑
		L.StatTab = Hex(TEXT("2FA8E8"));
		L.Number = Hex(TEXT("FFFFFF")); // 빨간 바탕이라 등번호는 흰색 (실제 광주도 흰 글자)
		break;
	default: // 사직: 남색 칸, 가운데 남색 바탕에 빨간 붓자국, 원정 왼쪽·롯데 오른쪽, 아래 투구 띠와 이닝 점수
		L.Art = TEXT("sajik.jpg");
		L.Side = 0.235f;
		L.Middle = 0.53f;
		break;
	}
	return L;
}
} // namespace

template <typename T>
T* Asset(const FString& Path) // 없으면 nullptr: 그때는 기본 도형으로 그린다
{
	return LoadObject<T>(nullptr, *(TEXT("/Game/Stadiums/") + Path + TEXT(".") + FPaths::GetBaseFilename(Path)), nullptr, LOAD_NoWarn | LOAD_Quiet);
}

// 모형의 담장은 만들 때의 펜스 거리로 굳어 있다. 팩이 달라졌으면 쓰지 않는다 (공이 담장을 뚫고 나가 보인다)
template <std::size_t N>
bool Fits(const kbu::domain::Stadium& S, const char* Id, const int16 (&Fence)[N])
{
	if (S.sourceId != Id || S.fence.size() != N)
	{
		return false;
	}
	for (std::size_t I = 0; I < N; ++I)
	{
		if (FMath::Abs(S.fence[I].distanceCm - Fence[I]) > 1)
		{
			return false;
		}
	}
	return true;
}
} // namespace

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

// 잔디와 흙이 하늘빛을 되비쳐 뿌옇게 보이지 않게 반사를 끄고 색을 진하게 한다. 재질 에셋은 그대로 둔다. -KbuPaleField 이면 전의 색
static UMaterialInterface* Rich(UMaterialInterface* Look, UObject* Owner, bool bFloor = false)
{
	static const bool bPale = FParse::Param(FCommandLine::Get(), TEXT("KbuPaleField"));
	const FString Name = Look ? Look->GetName().ToLower() : FString();
	auto Has = [&Name](std::initializer_list<const TCHAR*> Words)
	{
		for (const TCHAR* Word : Words)
		{
			if (Name.Contains(Word))
			{
				return true;
			}
		}
		return false;
	};
	const bool bDirt = Has({TEXT("dirt"), TEXT("clay"), TEXT("mound")}) || (bFloor && Has({TEXT("drag"), TEXT("rake"), TEXT("dry"), TEXT("wet"), TEXT("wear"), TEXT("path")}));
	const bool bGrass = !bDirt && (Has({TEXT("grass"), TEXT("field_jamsil"), TEXT("infield"), TEXT("field_turf")}) || (bFloor && Has({TEXT("worn"), TEXT("live"), TEXT("turf")}) && !Name.EndsWith(TEXT("turfr"))));
	FLinearColor Color;
	if (bPale || (!bDirt && !bGrass && !bFloor) || !Look || !Look->GetVectorParameterValue(FHashedMaterialParameterInfo(TEXT("Color")), Color))
	{
		return Look;
	}
	if (bDirt) // 구장마다 밝기가 다르다. 너무 밝은 흙은 형광 주황이 되므로 위를 막는다
	{
		Color *= FMath::Min(1.0f, 0.13f / FMath::Max(Color.R, 0.01f));
		Color.G = FMath::Max(Color.G, Color.R * 0.48f);
		Color.B = FMath::Max(Color.B, Color.R * 0.30f);
	}
	auto* Deep = UMaterialInstanceDynamic::Create(Look, Owner);
	Deep->SetVectorParameterValue(TEXT("Color"), Color * (bDirt ? FLinearColor(1.40f, 0.92f, 0.66f) : bGrass ? FLinearColor(0.72f, 0.58f, 0.58f) : FLinearColor::White));
	Deep->SetScalarParameterValue(TEXT("Specular"), 0.0f);
	return Deep;
}

void AKbuStadium::Add(UStaticMesh* Mesh, const FVector& Location, const FVector& Scale, const FLinearColor& Color, double Yaw, UMaterialInterface* Look)
{
	TObjectPtr<UInstancedStaticMeshComponent>& Group = Groups.FindOrAdd(Mesh->GetName() + (Look ? Look->GetName() : Color.ToString()));
	if (!Group)
	{
		Group = NewObject<UInstancedStaticMeshComponent>(this);
		Group->SetStaticMesh(Mesh);
		Group->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Group->SetCastShadow(!Look && (Scale.X > 0.5 || Scale.Z > 5.0) && Location.Z < 2900.0); // 관중 2만 명의 그림자는 그리지 않는다
		Group->SetupAttachment(RootComponent);
		if (Look)
		{
			Group->SetMaterial(0, Rich(Look, this));
		}
		else
		{
			auto* Dynamic = UMaterialInstanceDynamic::Create(Material, this);
			Dynamic->SetVectorParameterValue(TEXT("Color"), Color);
			Group->SetMaterial(0, Dynamic);
		}
		Group->RegisterComponent();
	}
	Group->AddInstance(FTransform(FRotator(0.0, Yaw, 0.0), Location, Scale));
}

void AKbuStadium::Build(const kbu::domain::Stadium& Stadium, const FLinearColor& HomeColor, bool bNight)
{
	for (const auto& [Key, Group] : Groups)
	{
		Group->DestroyComponent();
	}
	Groups.Reset();
	for (UStaticMeshComponent* Part : Model)
	{
		Part->DestroyComponent();
	}
	Model.Reset();
	for (UPointLightComponent* Light : BoardLights)
	{
		Light->DestroyComponent();
	}
	BoardLights.Reset();
	for (UWidgetComponent* Extra : ExtraScreens)
	{
		Extra->SetSlateWidget(nullptr);
		Extra->DestroyComponent();
	}
	ExtraScreens.Reset();
	if (Kind == 3 || Kind == 6 || Kind == 7)
	{
		Screen->SetSlateWidget(nullptr);
		Screen->SetTintColorAndOpacity(FLinearColor::White);
	}
	const bool bJamsil = Fits(Stadium, "kbo:stadium_jamsil", JamsilFence) && Asset<UStaticMesh>(TEXT("Jamsil/SM_Jamsil_Shell")) != nullptr;
	const bool bNewJamsil = Fits(Stadium, "kbo:stadium_new_jamsil", NewJamsilFence) && Asset<UStaticMesh>(TEXT("NewJamsil/SM_NewJamsil_Shell")) != nullptr;
	const bool bLanders = Fits(Stadium, "kbo:stadium_incheon", LandersFence) && Asset<UStaticMesh>(TEXT("Landers/SM_Landers_Shell")) != nullptr;
	const bool bDaegu = Fits(Stadium, "kbo:stadium_daegu", DaeguFence) && Asset<UStaticMesh>(TEXT("Daegu/SM_Daegu_Shell")) != nullptr;
	const bool bSajik = Fits(Stadium, "kbo:stadium_sajik", SajikFence) && Asset<UStaticMesh>(TEXT("Sajik/SM_Sajik_Shell")) != nullptr;
	const bool bGocheok = Fits(Stadium, "kbo:stadium_gocheok", GocheokFence) && Asset<UStaticMesh>(TEXT("Gocheok/SM_Gocheok_Shell")) != nullptr;
	const bool bSuwon = Fits(Stadium, "kbo:stadium_suwon", SuwonFence) && Asset<UStaticMesh>(TEXT("Suwon/SM_Suwon_Shell")) != nullptr && Asset<UStaticMesh>(TEXT("Landers/SM_Leafy")) != nullptr; // 나무는 랜더스필드 것을 쓴다
	const bool bDaejeon = Fits(Stadium, "kbo:stadium_daejeon", DaejeonFence) && Asset<UStaticMesh>(TEXT("Daejeon/SM_Daejeon_Shell")) != nullptr && Asset<UStaticMesh>(TEXT("Landers/SM_Leafy")) != nullptr;
	const bool bGwangju = Fits(Stadium, "kbo:stadium_gwangju", GwangjuFence) && Asset<UStaticMesh>(TEXT("Gwangju/SM_Gwangju_Shell")) != nullptr && Asset<UStaticMesh>(TEXT("Landers/SM_Leafy")) != nullptr;
	const bool bChangwon = Fits(Stadium, "kbo:stadium_changwon", ChangwonFence) && Asset<UStaticMesh>(TEXT("Changwon/SM_Changwon_Shell")) != nullptr;
	if ((Kind == 1 && !bJamsil) || (Kind == 2 && !bNewJamsil)) // 구장 액터를 다시 쓸 때 잠실 전용 화면을 떼어 낸다
	{
		Screen->SetSlateWidget(nullptr);
		Screen->SetTintColorAndOpacity(FLinearColor::White);
	}
	Kind = bJamsil ? 1 : bNewJamsil ? 2 : bLanders ? 3 : bDaegu ? 4 : bSajik ? 5 : bGocheok ? 6 : bSuwon ? 7 : bDaejeon ? 8 : bChangwon ? 9 : bGwangju ? 10 : 0;
	const bool bModel = Kind != 0;

	const FLinearColor Grass(0.035f, 0.150f, 0.030f);
	const FLinearColor Light(0.045f, 0.185f, 0.037f);
	const FLinearColor Dirt(0.240f, 0.115f, 0.055f);
	const FLinearColor Chalk(0.85f, 0.85f, 0.85f);
	const FLinearColor Concrete(0.16f, 0.17f, 0.18f);
	const FParkLook& Look = LookOf(Stadium);
	const FLinearColor Wall = Look.Wall;

	// 그라운드. 겹치는 면이 떨리지 않게 윗면 높이를 4mm씩 다르게 둔다
	UMaterialInterface* GrassLook = Asset<UMaterialInterface>(TEXT("Materials/MI_Field_Grass"));
	UMaterialInterface* LightLook = Asset<UMaterialInterface>(TEXT("Materials/MI_Field_GrassLight"));
	UMaterialInterface* DirtLook = Asset<UMaterialInterface>(TEXT("Materials/MI_Field_Dirt"));
	UMaterialInterface* ChalkLook = Asset<UMaterialInterface>(TEXT("Materials/MI_Field_Chalk"));
	if (bModel) // 줄무늬가 재질 안에 있다
	{
		GrassLook = LightLook = Asset<UMaterialInterface>(TEXT("Materials/MI_Field_Jamsil"));
	}
	UMaterialInterface* InLook = bModel ? Asset<UMaterialInterface>(TEXT("Materials/MI_Field_Infield")) : LightLook;
	if (bLanders) // 짙은 흙과 사계절 잔디
	{
		GrassLook = LightLook = Asset<UMaterialInterface>(TEXT("Materials/MI_lanfieldgrass"));
		InLook = Asset<UMaterialInterface>(TEXT("Materials/MI_lanfieldin"));
		DirtLook = Asset<UMaterialInterface>(TEXT("Materials/MI_lanfielddirt"));
	}
	if (bSajik) // 홈에서 중견수 쪽으로 곧게 깎은 잔디와 붉은 기가 도는 짙은 흙
	{
		GrassLook = LightLook = Asset<UMaterialInterface>(TEXT("Materials/MI_sajgrass"));
		InLook = Asset<UMaterialInterface>(TEXT("Materials/MI_sajinfield"));
		DirtLook = Asset<UMaterialInterface>(TEXT("Materials/MI_sajdirt"));
	}
	if (bChangwon) // 세로줄에 가로줄을 엷게 겹친 잔디와 밝은 모랫빛 흙
	{
		GrassLook = LightLook = Asset<UMaterialInterface>(TEXT("Materials/MI_cwgrass"));
		InLook = Asset<UMaterialInterface>(TEXT("Materials/MI_cwinfield"));
		DirtLook = Asset<UMaterialInterface>(TEXT("Materials/MI_cwdirt"));
	}
	if (bGwangju) // 천연잔디와 붉은 갈색 흙
	{
		GrassLook = LightLook = Asset<UMaterialInterface>(TEXT("Materials/MI_gjfieldgrass"));
		InLook = Asset<UMaterialInterface>(TEXT("Materials/MI_gjfieldin"));
		DirtLook = Asset<UMaterialInterface>(TEXT("Materials/MI_gjfielddirt"));
	}
	if (bDaegu) // 채도 낮은 천연잔디와 밝은 모랫빛 흙
	{
		GrassLook = LightLook = Asset<UMaterialInterface>(TEXT("Materials/MI_dgfieldgrass"));
		InLook = Asset<UMaterialInterface>(TEXT("Materials/MI_dgfieldin"));
		DirtLook = Asset<UMaterialInterface>(TEXT("Materials/MI_dgfielddirt"));
	}
	if (bDaejeon) // 천연잔디와 붉은 갈색 흙
	{
		GrassLook = LightLook = Asset<UMaterialInterface>(TEXT("Materials/MI_djfieldgrass"));
		InLook = Asset<UMaterialInterface>(TEXT("Materials/MI_djfieldin"));
		DirtLook = Asset<UMaterialInterface>(TEXT("Materials/MI_djfielddirt"));
	}
	if (bSuwon) // 천연잔디와 붉은 갈색 흙
	{
		GrassLook = LightLook = Asset<UMaterialInterface>(TEXT("Materials/MI_swfieldgrass"));
		InLook = Asset<UMaterialInterface>(TEXT("Materials/MI_swfieldin"));
		DirtLook = Asset<UMaterialInterface>(TEXT("Materials/MI_swfielddirt"));
	}
	if (bGocheok) // 인조잔디와 붉은 갈색 흙
	{
		GrassLook = LightLook = Asset<UMaterialInterface>(TEXT("Materials/MI_gcfieldgrass"));
		InLook = Asset<UMaterialInterface>(TEXT("Materials/MI_gcfieldin"));
		DirtLook = Asset<UMaterialInterface>(TEXT("Materials/MI_gcfielddirt"));
	}
	auto Slab = [&, this](UStaticMesh* Mesh, const FVector2D& At, double SizeX, double SizeY, double Level, const FLinearColor& C, double Yaw = 0.0, UMaterialInterface* Own = nullptr)
	{
		UMaterialInterface* Real = Own ? Own : C == Grass ? GrassLook : C == Light ? LightLook : C == Dirt ? DirtLook : C == Chalk ? ChalkLook : nullptr;
		Add(Mesh, FVector(At.X, At.Y, Level * 0.4 - 10.0), FVector(SizeX / 100.0, SizeY / 100.0, 0.2), C, Yaw, Real);
	};
	Add(Cube, FVector(5000.0, 0.0, -10020.0), FVector(20000.0, 20000.0, 200.0), FLinearColor(0.11f, 0.13f, 0.11f) * (bNight ? 0.06f : 1.0f)); // 지평선까지. 너무 납작하면 빛 계산이 깨져 두껍게 묻는다
	const bool bSquare = bDaegu || bChangwon;
	if (bSquare) // 안쪽만 덮는다: 파울 라인과 나란한 132m 네모
	{
		Slab(Cube, FVector2D(6520.0, 0.0), 13200, 13200, 0, Grass, 45.0);
	}
	for (int32 I = 0; I < 19 && !bSquare; ++I) // 깎은 결: 구장마다 가로줄·세로줄·바둑판
	{
		const double X = -3000.0 + I * 900.0;
		if (Look.Mow == EMow::Across || bGocheok)
		{
			Slab(Cube, FVector2D(X, 0), 900, bNewJamsil ? 13200 : bLanders || bSuwon || bDaejeon || bGwangju ? 13440 : bJamsil || bGocheok ? 14900 : 23000, 0, I % 2 == 0 ? Grass : Light);
		}
		else
		{
			for (int32 J = -13; J <= 13; ++J)
			{
				const bool bDark = (J + 14 + (Look.Mow == EMow::Checker ? I : 0)) % 2 == 0;
				if (Look.Mow == EMow::Checker || I == 9) // 세로줄은 한 장으로 길게
				{
					Slab(Cube, FVector2D(Look.Mow == EMow::Checker ? X : 5100.0, J * 900.0), Look.Mow == EMow::Checker ? 900 : 17100, 900, 0, bDark ? Grass : Light);
				}
			}
		}
	}
	constexpr double Root = UE_DOUBLE_INV_SQRT_2;
	Slab(Cylinder, FVector2D(1844, 0), 5800, 5800, 1, Dirt); // 내야 흙 (반지름 95피트)
	for (const double Side : {-1.0, 1.0})
	{
		// 파울 지역은 다시 잔디로 덮는다: 파울 라인 방향으로 길고, 라인에서 90cm 바깥부터 (랜더스필드는 흙 띠가 넓고, 그 바깥을 모형의 인조잔디가 덮는다)
		const FVector2D Along(Root, Side * Root);
		const FVector2D Out(-Root, Side * Root);
		Slab(Cube, Along * 2000.0 + Out * (bLanders || bSuwon || bDaejeon || bGwangju ? 1770.0 : 1590.0), 7000, 3000, 2, Grass, Side * 45.0);
	}
	if (bDaejeon) // 홈 둘레는 잔디: 흙은 홈 원과 베이스 둘레에만 [사진]
	{
		Slab(Cylinder, FVector2D::ZeroVector, 2600, 2600, 2, Grass);
	}
	const auto First = kbu::match::BasePoint(1);
	Slab(Cube, FVector2D(First.y, 0), 2440, 2440, 2, Light, 45.0, InLook);
	Slab(Cylinder, FVector2D::ZeroVector, 800, 800, 3, Dirt);
	Slab(Cylinder, FVector2D(1844, 0), 550, 550, 4, Dirt, 0.0, bLanders || bGocheok || bSuwon || bDaejeon || bGwangju || bDaegu ? Asset<UMaterialInterface>(bDaegu ? TEXT("Materials/MI_dgfieldmound") : bLanders ? TEXT("Materials/MI_lanfieldmound") : bSuwon ? TEXT("Materials/MI_swfieldmound") : bDaejeon ? TEXT("Materials/MI_djfieldmound") : bGwangju ? TEXT("Materials/MI_gjfieldmound") : TEXT("Materials/MI_gcfieldmound")) : nullptr);
	Slab(Cube, FVector2D(1844, 0), 15, 61, 8, Chalk); // 투수판
	for (int32 B = 1; B < 4; ++B)
	{
		const auto P = kbu::match::BasePoint(B);
		Slab(Cube, FVector2D(P.y, P.x), 46, 46, 9, Chalk, 45.0);
		if (bJamsil || bSquare || bGocheok)
		{
			if (B != 2) // 1루·3루: 파울 쪽 흙은 베이스에서 홈 쪽으로만 나 있고, 안쪽은 둥글다 (2026 개막전 사진)
			{
				const double Side = B == 1 ? 1.0 : -1.0;
				if (bChangwon) // 창원은 파울 쪽도 둥글다
				{
					Slab(Cylinder, FVector2D(P.y, P.x) + FVector2D(Root, Side * Root) * -60.0, 620, 620, 3, Dirt);
				}
				else if (!bGocheok) // 고척은 베이스 바깥에 각진 흙이 없다 (2017 전경 사진)
				{
					Slab(Cube, FVector2D(P.y, P.x) + FVector2D(Root, Side * Root) * -270.0 + FVector2D(-Root, Side * Root) * 125.0, 620, 250, 3, Dirt, Side * 45.0);
				}
				Slab(Cylinder, FVector2D(P.y, P.x) + FVector2D(Root, -Side * Root) * 230.0, 640, 640, 3, Dirt);
			}
			else if (bSquare || bGocheok) // 2루 앞 잔디 모서리도 둥글게 파였다 (2025 항공사진)
			{
				Slab(Cylinder, FVector2D(P.y, P.x), 620, 620, 3, Dirt);
			}
		}
		if (bSajik && B != 2) // 1루·3루 옆 파울 지역의 네모난 흙. 안쪽의 둥근 흙은 모형에 있다
		{
			const double Side = B == 1 ? 1.0 : -1.0;
			Slab(Cube, FVector2D(P.y, P.x) + FVector2D(-Root, Side * Root) * 130.0, 640, 460, 3, Dirt, Side * 45.0);
		}
	}
	if (bChangwon) // 밟힌 흙: 타석과 포수 자리, 베이스 둘레, 투수판 앞이 조금 짙고 거칠다 (33차 채점)
	{
		UMaterialInterface* Wear = Asset<UMaterialInterface>(TEXT("Materials/MI_cwdirtwear"));
		if (Wear)
		{
			for (const double Side : {-1.0, 1.0})
			{
				Slab(Cylinder, FVector2D(10.0, Side * 100.0), 190, 150, 4, Dirt, 0.0, Wear);
			}
			Slab(Cylinder, FVector2D(-150.0, 0.0), 170, 130, 4, Dirt, 0.0, Wear);
			for (int32 B = 1; B < 4; ++B)
			{
				const auto P = kbu::match::BasePoint(B);
				Slab(Cylinder, FVector2D(P.y, P.x), 260, 260, 4, Dirt, 0.0, Wear);
			}
			Slab(Cylinder, FVector2D(1780.0, 0.0), 200, 160, 6, Dirt, 0.0, Wear);
		}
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
	auto Poles = [&] // 파울 라인과 폴대
	{
		for (const auto* P : {&Stadium.fence.front(), &Stadium.fence.back()})
		{
			const FVector2D End(P->distanceCm * FMath::Cos(FMath::DegreesToRadians(double(P->angleDeg))), P->distanceCm * FMath::Sin(FMath::DegreesToRadians(double(P->angleDeg))));
			Slab(Cube, End * 0.5 + End.GetSafeNormal() * 60.0, End.Size() - 120.0, 12, 6, Chalk, P->angleDeg);
			if (!bSquare && !bGocheok && !bSuwon && !bDaejeon && !bGwangju) // 모형에 25m 폴대가 들어 있다
			{
				Add(Cylinder, FVector(End.X, End.Y, 900.0), FVector(0.2, 0.2, 18.0), FLinearColor(0.85f, 0.60f, 0.02f));
			}
		}
	};
	if (bModel)
	{
		Poles();
		BuildModel(HomeColor, bNight);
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

	const FLinearColor Lamp(0.9f, 0.9f, 0.85f);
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
		const int32 Rows = A.bOutfield ? (bBackdrop ? FMath::Max(Look.LeftRows, Look.RightRows) : Mid.Y < 0.0 ? Look.LeftRows : Look.RightRows) : Look.InRows;
		const bool bLawn = A.bOutfield && !bBackdrop && (Look.Lawn & (Mid.Y < 0.0 ? 1 : 2)) != 0;
		const double Rise = A.bOutfield ? (bLawn ? 48.0 : 75.0) : 92.0;
		const double Floor = FMath::Min(A.Height, 350.0) * 0.6 + 60.0;
		if (bLawn && Rows == 0) // 퓨처스 구장: 담장 뒤 잔디 언덕
		{
			const FVector2D Bank = Mid + Out * 700.0;
			Add(Cube, FVector(Bank.X, Bank.Y, 60.0), FVector(Length / 100.0 + 3.0, 13.0, 1.2), Grass, Yaw);
		}
		for (int32 R = 0; R < Rows; ++R)
		{
			const double Deep = 300.0 + R * 170.0;
			const double High = Floor + R * Rise + (!A.bOutfield && R >= Look.DeckRow ? Look.DeckLift : 0.0);
			const FVector2D RowA = A.At + Outs[I] * Deep;
			const FVector2D RowB = B.At + Outs[(I + 1) % Line.Num()] * Deep;
			const FVector2D At = (RowA + RowB) * 0.5;
			const double Wide = (RowB - RowA).Size() + 30.0;
			Add(Cube, FVector(At.X, At.Y, High * 0.5), FVector(Wide / 100.0, 1.7, High / 100.0), bBackdrop ? FLinearColor(0.01f, 0.03f, 0.02f) : bLawn ? (R % 2 == 0 ? Grass : Light) : Look.Seat, Yaw);
			for (double S = -Wide * 0.5 + 60.0; S < Wide * 0.5 - 40.0 && !bBackdrop; S += 62.0)
			{
				if (Random.FRand() < (bLawn ? 0.30f : Look.LeftRows == 0 ? 0.15f : 0.72f))
				{
					const FVector2D Seat = At + Dir * (S + Random.FRandRange(-8.0f, 8.0f)) + Out * Random.FRandRange(-50.0f, 50.0f);
					const float Pick = Random.FRand();
					const int32 C = Pick < 0.42f ? 0 : Pick < 0.55f ? 1 : 2 + static_cast<int32>(Random.FRandRange(0.0f, 2.99f));
					Add(Cube, FVector(Seat.X, Seat.Y, High + 36.0), FVector(0.30, 0.42, 0.72), Crowd[C], Yaw);
					Add(Cube, FVector(Seat.X, Seat.Y, High + 86.0), FVector(0.2, 0.2, 0.25), Crowd[5], Yaw);
				}
			}
		}
		const double Top = Floor + Rows * Rise + (A.bOutfield ? 0.0 : Look.DeckLift);
		const FVector2D RoofA = A.At + Outs[I] * (Rows * 170.0 - 350.0);
		const FVector2D RoofB = B.At + Outs[(I + 1) % Line.Num()] * (Rows * 170.0 - 350.0);
		const FVector2D RoofAt = (RoofA + RoofB) * 0.5;
		if (Look.bCanopy && !A.bOutfield)
		{
			Add(Cube, FVector(RoofAt.X, RoofAt.Y, Top + 620.0), FVector((RoofB - RoofA).Size() / 100.0 + 1.0, 13.0, 0.35), FLinearColor(0.55f, 0.57f, 0.60f), Yaw);
			const FVector2D Post = RoofAt + Out * 560.0;
			Add(Cube, FVector(Post.X, Post.Y, Top + 300.0), FVector(0.5, 0.5, 6.4), Concrete, Yaw);
		}
		if (Look.bRoofLamps && !A.bOutfield && Stadium.roof != kbu::domain::Roof::Dome && I % 2 == 0)
		{
			Add(Cube, FVector(RoofAt.X, RoofAt.Y, Top + (Look.bCanopy ? 800.0 : 700.0)), FVector(16.0, 0.6, 2.6), Lamp, Yaw);
		}
		if (Look.Extra == EExtra::Pool && !A.bOutfield && Mid.Y < 0.0 && I == Line.Num() - 4) // 3루 쪽 위층 수영장 15m x 5m
		{
			const FVector2D Pool = Mid + Out * 1150.0;
			Add(Cube, FVector(Pool.X, Pool.Y, Top - 500.0), FVector(17.0, 7.0, 4.0), FLinearColor(0.6f, 0.6f, 0.6f), Yaw);
			Add(Cube, FVector(Pool.X, Pool.Y, Top - 290.0), FVector(15.0, 5.0, 0.4), FLinearColor(0.02f, 0.35f, 0.55f), Yaw);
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
	Poles();
	// 조명탑
	for (const double Deg : {-128.0, -75.0, -Look.LampDeg, Look.LampDeg, 75.0, 128.0})
	{
		const bool bOut = FMath::Abs(Deg) < 60.0;
		if (Stadium.roof == kbu::domain::Roof::Dome || (Look.bRoofLamps && !bOut))
		{
			continue;
		}
		const double Tall = Look.LeftRows == 0 ? 2600.0 : 4300.0;
		const FVector2D At = Polar(Deg, bOut ? 15500.0 : FMath::Abs(Deg) < 100.0 ? 8200.0 : 5800.0);
		Add(Cylinder, FVector(At.X, At.Y, Tall * 0.49), FVector(1.2, 1.2, Tall * 0.0098), Concrete);
		Add(Cube, FVector(At.X, At.Y, Tall), FVector(0.6, 14.0, 8.0), Lamp, Deg);
	}
	// 전광판: 외야 관중석 뒤, 홈을 본다
	double Fence = F.back().distanceCm;
	for (std::size_t I = 0; I + 1 < F.size(); ++I)
	{
		if (Look.BoardDeg >= F[I].angleDeg && Look.BoardDeg <= F[I + 1].angleDeg)
		{
			Fence = FMath::Lerp(double(F[I].distanceCm), double(F[I + 1].distanceCm), (Look.BoardDeg - F[I].angleDeg) / (F[I + 1].angleDeg - F[I].angleDeg));
		}
	}
	const int32 Behind = FMath::Abs(Look.BoardDeg) < 6.0 ? FMath::Max(Look.LeftRows, Look.RightRows) : Look.BoardDeg < 0.0 ? Look.LeftRows : Look.RightRows;
	const double Wide = Look.BoardM * 100.0;
	const double High = Wide * 586.0 / 1600.0;
	const double Base = 420.0 + Behind * 75.0;
	const FVector2D Board = Polar(Look.BoardDeg, Fence + 600.0 + Behind * 175.0);
	const FVector2D Front = Polar(Look.BoardDeg, 1.0);
	const FVector2D Across(-Front.Y, Front.X);
	Add(Cube, FVector(Board.X, Board.Y, Base + High * 0.5), FVector(2.0, Look.BoardM + 1.4, High / 100.0 + 1.4), FLinearColor(0.01f, 0.01f, 0.015f), Look.BoardDeg);
	for (const double Side : {-0.35, 0.35})
	{
		const FVector2D Leg = Board + Across * Side * Wide;
		Add(Cube, FVector(Leg.X, Leg.Y, Base * 0.5), FVector(1.2, 1.2, Base / 100.0), Concrete, Look.BoardDeg);
	}
	if (Look.Extra == EExtra::Bridge) // 주탑 둘과 늘어진 줄
	{
		for (int32 I = 0; I <= 28; ++I)
		{
			const double K = I / 14.0 - 1.0;
			const double Off = FMath::Abs(K) < 0.6 ? FMath::Square(K / 0.6) : 1.0 - (FMath::Abs(K) - 0.6) / 0.4;
			const FVector2D At = Board + Across * K * Wide * 0.5;
			const double Z = Base + High + 100.0 + 480.0 * Off;
			Add(Cube, FVector(At.X, At.Y, Z), FVector(0.5, 1.6, 0.4), FLinearColor(0.7f, 0.72f, 0.75f), Look.BoardDeg);
			Add(Cube, FVector(At.X, At.Y, (Z + Base + High) * 0.5), FVector(0.2, 0.12, (Z - Base - High) / 100.0), FLinearColor(0.7f, 0.72f, 0.75f), Look.BoardDeg);
		}
	}
	const FVector2D Face = Board - Front * 105.0;
	Screen->SetRelativeLocationAndRotation(FVector(Face.X, Face.Y, Base + High * 0.5), FRotator(0.0, Look.BoardDeg + 180.0, 0.0));
	Screen->SetDrawSize(FVector2D(1600.0, 586.0));
	Screen->SetRelativeScale3D(FVector(Wide / 1600.0));
	if (!Screen->GetSlateWidget())
	{
		Screen->SetSlateWidget(MakeKbuBoard(GetGameInstance()->GetSubsystem<UKbuSession>()));
	}
}

// 낮 재질을 공유하는 면도 밤에는 칸마다 따로 조절한다.
static void LightJamsil(UStaticMeshComponent* Part)
{
	struct FSetting
	{
		const TCHAR* Prefix;
		const TCHAR* Color;
		float Glow;
	};
	static const FSetting Settings[] = {
		{TEXT("jnwinw"), TEXT("F4F5FF"), .45f}, {TEXT("jnwiny"), TEXT("FFE1AC"), .45f}, {TEXT("jnwinc"), TEXT("BAD8FF"), .45f},
		{TEXT("jnbeam"), TEXT("FAFCFF"), 36.f}, {TEXT("jntowerXlamp"), TEXT("141B20"), 0.f}, {TEXT("jntowerXwhite"), TEXT("9AA29C"), 0.f}, {TEXT("jntowerXconcrete"), TEXT("9AA29C"), 0.f}, {TEXT("jntower"), TEXT("444C50"), 0.f},
		{TEXT("jnbox"), nullptr, 1.6f}, {TEXT("jnplain"), nullptr, 1.6f},
		{TEXT("jnclock"), TEXT("FFFFFF"), 3.5f}, {TEXT("jnframe"), TEXT("10171B"), 0.f},
		{TEXT("jnouter"), TEXT("242D36"), 0.f}, {TEXT("jnroof"), TEXT("151D26"), 0.f},
		{TEXT("jnhall"), TEXT("624830"), .42f}, {TEXT("jngateXpaint"), nullptr, 1.5f},
		{TEXT("jngateXsign"), nullptr, .55f}, {TEXT("jngate"), TEXT("242D36"), 0.f},
		{TEXT("jfar_"), nullptr, .38f}, {TEXT("jgold_"), nullptr, .28f},
		{TEXT("jred_"), nullptr, 3.f}, {TEXT("jwhite_"), nullptr, 1.6f}, {TEXT("jblue_"), nullptr, 2.f},
		{TEXT("jstreet_"), nullptr, 2.f}, {TEXT("jpool_"), nullptr, .065f}, {TEXT("jrim_"), nullptr, .045f},
		{TEXT("jhead_"), nullptr, 4.f}, {TEXT("jtail_"), nullptr, 2.5f}
	};
	for (FName Slot : Part->GetMaterialSlotNames())
	{
		const FString Key = Slot.ToString();
		for (const auto& Entry : Settings)
		{
			if (!Key.StartsWith(Entry.Prefix))
			{
				continue;
			}
			if (auto* Mat = Part->CreateDynamicMaterialInstance(Part->GetMaterialIndex(Slot)))
			{
				if (Entry.Color)
				{
					Mat->SetVectorParameterValue(TEXT("Color"), Hex(Entry.Color));
					Mat->SetScalarParameterValue(TEXT("Specular"), .015f);
				}
				Mat->SetScalarParameterValue(TEXT("Glow"), Key.StartsWith(TEXT("jnwin")) && Key.Contains(TEXT("2X")) ? 1.35f : Entry.Glow);
			}
			break;
		}
	}
}

// 구장 밖의 밤 불빛 모형: 켜진 창, 가로등과 바닥의 빛, 차, 구장 둘레의 등 (tools/stadium/night.py)
static void LightCity(UStaticMeshComponent* Part)
{
	static const TPair<const TCHAR*, float> Glows[] = {
		{TEXT("nwin"), 2.2f}, {TEXT("nstreet"), 90.0f}, {TEXT("npoola"), 3.2f}, {TEXT("npoolb"), 1.7f}, {TEXT("npoolc"), 0.7f}, {TEXT("nhead"), 70.0f},
		{TEXT("ntail"), 40.0f}, {TEXT("ngate"), 9.0f}, {TEXT("nred"), 40.0f}};
	for (FName Slot : Part->GetMaterialSlotNames())
	{
		for (const auto& [Prefix, Glow] : Glows)
		{
			if (Slot.ToString().StartsWith(Prefix))
			{
				if (auto* Mat = Part->CreateDynamicMaterialInstance(Part->GetMaterialIndex(Slot)))
				{
					Mat->SetScalarParameterValue(TEXT("Glow"), Glow);
				}
				break;
			}
		}
	}
}

void AKbuStadium::BuildModel(const FLinearColor& HomeColor, bool bNight)
{
	UKbuSession* Session = GetGameInstance()->GetSubsystem<UKbuSession>();
	const EKbuJamsilHome Home = (Kind == 1 || Kind == 2) ? KbuJamsilHome(Session) : EKbuJamsilHome::Other;
	const bool bNewJamsil = Kind == 2;
	const bool bLanders = Kind == 3;
	auto Place = [this](UStaticMeshComponent* Part, UStaticMesh* Mesh, bool bShadow)
	{
		Part->SetStaticMesh(Mesh);
		Part->SetMobility(EComponentMobility::Movable);
		Part->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Part->SetCastShadow(bShadow);
		Part->SetupAttachment(RootComponent);
		Model.Add(Part);
	};
	const bool bDaegu = IsDaegu();
	const bool bGocheok = IsGocheok();
	const bool bSajik = IsSajik();
	const bool bChangwon = IsChangwon();
	const bool bSuwon = IsSuwon();
	const bool bDaejeon = IsDaejeon();
	const bool bGwangju = IsGwangju();
	for (const TCHAR* Name : {TEXT("Shell"), TEXT("Field"), TEXT("City"), TEXT("Night")})
	{
		const bool bNightMesh = FCString::Strcmp(Name, TEXT("Night")) == 0;
		if (bNightMesh && !(bNight && (Kind == 1 || Kind == 2 || Kind == 3 || Kind == 7 || bDaegu || bGwangju || bChangwon || bDaejeon))) // 구장 밖 밤 불빛 (tools/stadium/nightlights.py, night.py)
		{
			continue;
		}
		if (UStaticMesh* Mesh = Asset<UStaticMesh>(FString(bChangwon ? TEXT("Changwon/SM_Changwon_") : bGwangju ? TEXT("Gwangju/SM_Gwangju_") : bDaejeon ? TEXT("Daejeon/SM_Daejeon_") : bSuwon ? TEXT("Suwon/SM_Suwon_") : bSajik ? TEXT("Sajik/SM_Sajik_") : bLanders ? TEXT("Landers/SM_Landers_") : bDaegu ? TEXT("Daegu/SM_Daegu_") : bGocheok ? TEXT("Gocheok/SM_Gocheok_") : bNewJamsil ? TEXT("NewJamsil/SM_NewJamsil_") : TEXT("Jamsil/SM_Jamsil_")) + Name))
		{
			auto* Part = NewObject<UStaticMeshComponent>(this);
			Place(Part, Mesh, !bNightMesh && FCString::Strcmp(Name, TEXT("Field")) != 0);
			for (int32 Slot = 0; FCString::Strcmp(Name, TEXT("Field")) == 0 && Slot < Part->GetNumMaterials(); ++Slot)
			{
				Part->SetMaterial(Slot, Rich(Part->GetMaterial(Slot), this, true));
			}
			if (bNewJamsil && Home == EKbuJamsilHome::Bears)
			{
				const int32 Slot = Part->GetMaterialIndex(TEXT("parkads_FFFFFF"));
				if (Slot != INDEX_NONE && FPackageName::DoesPackageExist(TEXT("/Game/Stadiums/Materials/M_ParkAds_NewJamsil_Doosan")))
				{
					if (auto* Ads = Asset<UMaterialInterface>(TEXT("Materials/M_ParkAds_NewJamsil_Doosan")))
					{
						Part->SetMaterial(Slot, Ads);
					}
				}
			}
			if (Kind == 1 && Home == EKbuJamsilHome::Bears && FCString::Strcmp(Name, TEXT("Shell")) == 0)
			{
				const int32 Slot = Part->GetMaterialIndex(TEXT("jsads_FFFFFF"));
				if (Slot != INDEX_NONE && FPackageName::DoesPackageExist(TEXT("/Game/Stadiums/Materials/M_JamsilAdsDoosan")))
				{
					if (auto* Ads = Asset<UMaterialInterface>(TEXT("Materials/M_JamsilAdsDoosan")))
					{
						Part->SetMaterial(Slot, Ads);
					}
				}
			}
			if (Kind == 1 && FCString::Strcmp(Name, TEXT("Shell")) == 0)
			{
				const int32 Box = Part->GetMaterialIndex(TEXT("jnboxXjsads_FFFFFF"));
				const bool bBears = Home == EKbuJamsilHome::Bears;
				if (Box != INDEX_NONE && (bNight || bBears))
				{
					const TCHAR* Path = bNight ? (bBears ? TEXT("Materials/M_JamsilBoxDoosan") : TEXT("Materials/M_JamsilBox"))
						: TEXT("Materials/M_JamsilAdsDoosan");
					if (auto* Ads = Asset<UMaterialInterface>(Path))
					{
						Part->SetMaterial(Box, Ads);
					}
				}
			}
			const bool bRoof = bGocheok && FCString::Strcmp(Name, TEXT("City")) == 0; // 돔의 지붕과 벽: 지붕 밑의 조명을 방향광으로 대신하므로 그림자를 드리우지 않는다
			const bool bOutside = !bRoof && FCString::Strcmp(Name, TEXT("City")) == 0;
			if (bRoof)
			{
				Part->SetCastShadow(false);
			}
			Part->SetLightingChannels(!bOutside && !bNightMesh, bOutside || bNightMesh, false);
			if (Kind == 1 && bNight)
			{
				LightJamsil(Part);
			}
			else if (bNightMesh && (Kind == 2 || Kind == 3 || Kind == 7))
			{
				LightCity(Part);
			}
			if (bNight || bNewJamsil)
			{
				const int32 Slot = Part->GetMaterialIndex(TEXT("parkglow_FFFFFF"));
				if (Slot != INDEX_NONE)
				{
					Part->CreateDynamicMaterialInstance(Slot)->SetScalarParameterValue(TEXT("Glow"), bNight ? 1.6f : 0.5f);
				}
			}
			struct FGlow
			{
				const TCHAR* Slot;
				float Value;
			};
			for (const auto& G : {FGlow{TEXT("lamp_F4F3E6"), 12.0f}, FGlow{TEXT("dglamp_F6F4E8"), 12.0f}, FGlow{TEXT("window_66737F"), 0.25f}, FGlow{TEXT("langlass_5D6B75"), 0.25f}, FGlow{TEXT("lanplate_F7F6F2"), 0.08f}, FGlow{TEXT("swglass_5D6B75"), 0.25f}, FGlow{TEXT("swunder_E9E6DD"), 0.06f}, FGlow{TEXT("swneon_F5E6C8"), 3.0f},
				FGlow{TEXT("olyunder_53687E"), 0.06f}, FGlow{TEXT("lanunder_E6DFCB"), 0.06f}, FGlow{TEXT("dgunder_E1E3E3"), 0.06f}, FGlow{TEXT("gcmem_F0D3AB"), 0.10f}, FGlow{TEXT("gcslit_F6EFE0"), 0.12f}, FGlow{TEXT("gcgap_C9CCC2"), 0.05f}, FGlow{TEXT("gcseam_C9A983"), 0.05f}}) // 밤에 켜지는 조명과 창
			{
				if (Kind == 1 && FCString::Strcmp(G.Slot, TEXT("window_66737F")) == 0)
				{
					continue;
				}
				const int32 Index = Part->GetMaterialIndex(G.Slot);
				if ((bNight || (bGocheok && G.Value > 1.0f)) && Index != INDEX_NONE) // 돔의 조명은 낮에도 켠다
				{
					Part->CreateDynamicMaterialInstance(Index)->SetScalarParameterValue(TEXT("Glow"), G.Value);
				}
				else if ((bSajik || bChangwon) && Index != INDEX_NONE && G.Value > 1.0f) // 낮에도 켜 두는 조명탑
				{
					Part->CreateDynamicMaterialInstance(Index)->SetScalarParameterValue(TEXT("Glow"), 1.2f);
				}
			}
			if (bNight && bOutside && (bDaegu || bGwangju || bChangwon || bDaejeon)) // 도시 불빛에 희미하게 드러나는 건물과 길. 켜진 창과 가로등은 Night 모형에 있다
			{
				const TArray<FName> Slots = Part->GetMaterialSlotNames();
				for (int32 Index = 0; Index < Slots.Num(); ++Index)
				{
					const FString Key = Slots[Index].ToString();
					const bool bPark = Key.Contains(TEXT("hill")) || Key.Contains(TEXT("mount")) || Key.Contains(TEXT("mudeung")) || Key.Contains(TEXT("far")) || Key.Contains(TEXT("leaf")) || Key.Contains(TEXT("lawn")) || Key.Contains(TEXT("river"));
					float Now = 0.0f;
					UMaterialInterface* Look = Part->GetMaterial(Index);
					if (Look && Look->GetScalarParameterValue(FHashedMaterialParameterInfo(TEXT("Glow")), Now) && Now < 0.2f)
					{
						Part->CreateDynamicMaterialInstance(Index)->SetScalarParameterValue(TEXT("Glow"), bPark ? 0.006f : 0.028f);
					}
				}
			}
			if (bNight && !bOutside && (Kind == 2 || Kind == 3)) // 조명은 지붕 안쪽에 있어 지붕 위는 어둡다
			{
				for (const auto& [Prefix, Color] : {TPair<const TCHAR*, const TCHAR*>(TEXT("olyroof"), TEXT("14293F")), TPair<const TCHAR*, const TCHAR*>(TEXT("olygrid"), TEXT("3A464F")),
					TPair<const TCHAR*, const TCHAR*>(TEXT("lanroof"), TEXT("747876"))})
				{
					for (FName Slot : Part->GetMaterialSlotNames())
					{
						if (Slot.ToString().StartsWith(Prefix))
						{
							Part->CreateDynamicMaterialInstance(Part->GetMaterialIndex(Slot))->SetVectorParameterValue(TEXT("Color"), Hex(Color));
						}
					}
				}
			}
			if (bNight && bOutside && (Kind == 2 || Kind == 3 || Kind == 7)) // 구장 밖: 하늘빛만으로는 새까매지므로 가로등과 구장에서 새어 나온 빛만큼 제 색을 남긴다
			{
				for (FName Slot : Part->GetMaterialSlotNames())
				{
					const FString Key = Slot.ToString();
					if (Key.StartsWith(TEXT("park")) || Key.Contains(TEXT("lamp")) || Key.Contains(TEXT("glass")) || Key.Contains(TEXT("neon")) || Key.Contains(TEXT("plate")))
					{
						continue;
					}
					if (auto* Mat = Part->CreateDynamicMaterialInstance(Part->GetMaterialIndex(Slot)))
					{
						Mat->SetScalarParameterValue(TEXT("Glow"), Key.StartsWith(TEXT("window")) ? 0.25f : 0.05f);
						if (Key.StartsWith(TEXT("water"))) // 하늘 끝의 노을을 비춰 갈색이 되지 않게
						{
							Mat->SetVectorParameterValue(TEXT("Color"), Hex(TEXT("0B1826")));
							Mat->SetScalarParameterValue(TEXT("Specular"), 0.08f);
							Mat->SetScalarParameterValue(TEXT("Roughness"), 0.45f);
							Mat->SetScalarParameterValue(TEXT("Glow"), 0.12f);
						}
						else if (Key.StartsWith(TEXT("olydome")))
						{
							Mat->SetVectorParameterValue(TEXT("Color"), Hex(TEXT("1B3C58")));
						}
					}
				}
			}
			if (bSajik && bNight) // [2026년 야간경기 사진] 조명탑이 하얗게 번지고, 창과 간판과 가로등이 켜지고, 체육관과 주경기장 지붕은 구장 빛을 받아 은은하게 보인다
			{
				struct FLit
				{
					const TCHAR* Key;
					float Glow;
					FLinearColor Color; // 검정이면 낮의 색 그대로
				};
				static const FLit Lit[] = {
					{TEXT("lamp"), 150.0f, FLinearColor(0.93f, 0.97f, 1.0f)}, {TEXT("window"), 0.02f, FLinearColor::Black},
					{TEXT("sajwina"), 0.85f, FLinearColor(1.0f, 0.60f, 0.24f)}, {TEXT("sajwinb"), 0.80f, FLinearColor(0.82f, 0.92f, 1.0f)}, {TEXT("sajwinc"), 0.45f, FLinearColor(1.0f, 0.62f, 0.32f)},
					{TEXT("sajedge"), 1.6f, FLinearColor(1.0f, 0.36f, 0.05f)}, {TEXT("sajcrown"), 1.0f, FLinearColor(1.0f, 0.74f, 0.44f)}, {TEXT("sajsodium"), 90.0f, FLinearColor(1.0f, 0.42f, 0.08f)},
					{TEXT("sajneonr"), 2.0f, FLinearColor(1.0f, 0.02f, 0.02f)}, {TEXT("sajneonw"), 1.9f, FLinearColor(0.95f, 0.97f, 1.0f)}, {TEXT("sajneonb"), 2.8f, FLinearColor(0.08f, 0.28f, 1.0f)}, {TEXT("sajneong"), 1.9f, FLinearColor(0.10f, 0.95f, 0.45f)},
					{TEXT("sajhead"), 40.0f, FLinearColor(1.0f, 0.95f, 0.84f)}, {TEXT("sajtail"), 25.0f, FLinearColor(1.0f, 0.03f, 0.02f)},
					{TEXT("sajsign"), 1.3f, FLinearColor(1.0f, 0.012f, 0.02f)}, {TEXT("sajclock"), 1.8f, FLinearColor::Black}, {TEXT("sajbeacon"), 14.0f, FLinearColor(1.0f, 0.05f, 0.03f)}, {TEXT("sajads"), 0.45f, FLinearColor::Black}};
				static const FLit Dim[] = { // 구장 밖에만: 새어 나온 빛에 드러나는 벽과 지붕과 땅
					{TEXT("sajgym"), 0.17f, FLinearColor(0.50f, 0.56f, 0.66f)}, {TEXT("sajgymroof"), 0.16f, FLinearColor(0.20f, 0.30f, 0.46f)}, {TEXT("sajseam"), 0.09f, FLinearColor::Black}, {TEXT("sajpool"), 0.22f, FLinearColor::Black}, {TEXT("sajshell"), 0.17f, FLinearColor(0.62f, 0.72f, 0.92f)}, {TEXT("sajdeck"), 0.025f, FLinearColor::Black},
					{TEXT("sajapt"), 0.05f, FLinearColor(0.32f, 0.38f, 0.50f)}, {TEXT("sajaptb"), 0.05f, FLinearColor(0.30f, 0.37f, 0.50f)}, {TEXT("sajaptc"), 0.05f, FLinearColor(0.35f, 0.39f, 0.48f)}, {TEXT("sajcore"), 0.035f, FLinearColor::Black}, {TEXT("sajbrick"), 0.03f, FLinearColor::Black},
					{TEXT("sajrooftop"), 0.02f, FLinearColor::Black}, {TEXT("sajroofgray"), 0.025f, FLinearColor::Black}, {TEXT("sajasphalt"), 0.035f, FLinearColor::Black}, {TEXT("sajcity"), 0.02f, FLinearColor::Black}, {TEXT("paving"), 0.05f, FLinearColor::Black}, {TEXT("lawn"), 0.02f, FLinearColor::Black}, {TEXT("sajclay"), 0.006f, FLinearColor::Black}};
				const TArray<FName> Slots = Part->GetMaterialSlotNames();
				const auto Turn = [&](const FLit& L)
				{
					for (int32 Index = 0; Index < Slots.Num(); ++Index)
					{
						FString Key = Slots[Index].ToString(), Rest;
						if (!Key.Split(TEXT("_"), &Key, &Rest) || Key != L.Key)
						{
							continue;
						}
						auto* Look = Part->CreateDynamicMaterialInstance(Index);
						Look->SetScalarParameterValue(TEXT("Glow"), L.Glow);
						if (L.Color != FLinearColor::Black)
						{
							Look->SetVectorParameterValue(TEXT("Color"), L.Color);
						}
					}
				};
				for (const auto& L : Lit)
				{
					Turn(L);
				}
				if (bOutside)
				{
					for (const auto& L : Dim)
					{
						Turn(L);
					}
				}
			}
			Part->RegisterComponent();
		}
	}

	if (Kind == 1 && bNight)
	{
		for (double Y : {-1630.0, 1630.0})
		{
			auto* Spill = NewObject<UPointLightComponent>(this);
			Spill->SetupAttachment(RootComponent);
			Spill->SetRelativeLocation(FVector(13750.0, Y, 1460.0));
			Spill->SetIntensityUnits(ELightUnits::Candelas);
			Spill->SetIntensity(18.f);
			Spill->SetLightColor(FLinearColor(.76f, .86f, 1.f));
			Spill->SetAttenuationRadius(780.f);
			Spill->SetCastShadows(false);
			Spill->RegisterComponent();
			BoardLights.Add(Spill);
		}
	}
	if (bLanders && bNight) // 영구결번 26: 판 뒤의 조명이 벽으로 번진다
	{
		auto* Halo = NewObject<UPointLightComponent>(this);
		Halo->SetupAttachment(RootComponent);
		Halo->SetRelativeLocation(FVector(13870.0, 1800.0, 1530.0));
		Halo->SetIntensityUnits(ELightUnits::Candelas);
		Halo->SetIntensity(9.0f);
		Halo->SetLightColor(FLinearColor(0.90f, 0.95f, 1.0f));
		Halo->SetAttenuationRadius(380.0f);
		Halo->SetCastShadows(false);
		Halo->RegisterComponent();
	}
	for (const auto& L : GocheokLamps) // 돔의 긴 조명이 가까운 철골을 비춘다
	{
		if (!bGocheok)
		{
			break;
		}
		auto* Bank = NewObject<UPointLightComponent>(this);
		Bank->SetupAttachment(RootComponent);
		const FVector At(L[0], L[1], L[2]);
		Bank->SetRelativeLocation(At + (FVector(4500.0, 0.0, 2500.0) - At).GetSafeNormal() * 250.0);
		Bank->SetIntensityUnits(ELightUnits::Candelas);
		Bank->SetIntensity(1450.0f);
		Bank->SetLightColor(FLinearColor(0.93f, 0.96f, 1.0f));
		Bank->SetAttenuationRadius(4200.0f);
		Bank->SetSourceRadius(300.0f);
		Bank->SetCastShadows(false);
		Bank->RegisterComponent();
	}
	if (bGocheok) // 위층 처마 밑의 홈 뒤 관중석: 그라운드에서 되비친 빛 대신
	{
		auto* Back = NewObject<USpotLightComponent>(this);
		Back->SetupAttachment(RootComponent);
		Back->SetRelativeLocationAndRotation(FVector(6000.0, 0.0, 2800.0), (FVector(-3000.0, 0.0, 800.0) - FVector(6000.0, 0.0, 2800.0)).Rotation());
		Back->SetIntensityUnits(ELightUnits::Candelas);
		Back->SetIntensity(11000.0f);
		Back->SetInnerConeAngle(6.0f);
		Back->SetOuterConeAngle(38.0f);
		Back->SetAttenuationRadius(14000.0f);
		Back->SetSpecularScale(0.0f);
		Back->SetCastShadows(false);
		Back->RegisterComponent();
	}
	if (UStaticMesh* Old = bNewJamsil ? Asset<UStaticMesh>(TEXT("Jamsil/SM_Jamsil_Shell")) : nullptr) // 남쪽에 있는 지금의 잠실야구장
	{
		auto* Part = NewObject<UStaticMeshComponent>(this);
		Place(Part, Old, false);
		// EPSG:5186 홈 간격과 중견수 방위 차이 (196.10° - 180°)
		Part->SetRelativeLocationAndRotation(FVector(43886.0, 6801.0, 0.0), FRotator(0.0, 16.10, 0.0));
		Part->SetLightingChannels(false, true, false);
		Part->RegisterComponent();
	}
	// 의자와 관중. 같은 모양·색은 한 묶음이고 멀어지면 단순한 모형으로 바뀐다
	TMap<FString, TArray<FTransform>> Spots;
	const FLinearColor Shirts[] = {HomeColor, FColor(236, 236, 232), FColor(44, 46, 54), FColor(128, 134, 142), FColor(60, 84, 128), FColor(176, 60, 56), FColor(196, 176, 140)};
	FRandomStream Random(2026);
	static const bool bCrowd = FParse::Param(FCommandLine::Get(), TEXT("KbuCrowd")); // 지금은 빈 구장이 기본이다
	const double MiddleX = bNewJamsil ? 6600.0 : bLanders || bGocheok || bSuwon || bDaejeon || bGwangju ? 4500.0 : bSajik || bChangwon ? 4000.0 : 4360.0;
	FRandomStream Mix(2027);
	const auto AddRow = [&](const int16* R, int32 Paint, bool bMixed) // bMixed: Paint 는 붉은 의자의 비율(%)
	{
		const FVector A(R[0], R[1], R[2]);
		const FVector B(R[3], R[4], R[5]);
		const FVector In = (FVector(MiddleX, 0.0, A.Z) - A).GetSafeNormal2D();
		FVector Face = R[6] > 1 ? FVector(-(B - A).Y, (B - A).X, 0.0).GetSafeNormal() : In;
		Face *= FVector::DotProduct(Face, In) < 0.0 ? -1.0 : 1.0;
		const double Yaw = FMath::RadiansToDegrees(FMath::Atan2(Face.Y, Face.X));
		for (int32 I = 0; I < R[6]; ++I)
		{
			const FTransform At(FRotator(0.0, Yaw, 0.0), FMath::Lerp(A, B, R[6] > 1 ? double(I) / (R[6] - 1) : 0.0), bSajik ? FVector(1.35, 1.15, 1.15) : FVector(bLanders || bSuwon || bDaejeon || bGwangju || bChangwon ? 1.08 : bGocheok ? 1.03 : 1.0)); // 사직 의자는 등받이가 넓다
			const bool bTaken = bCrowd && Random.FRand() < 0.86f;
			Spots.FindOrAdd(FString::Printf(TEXT("SM_Chair%s %d"), bTaken || bLanders || bGocheok || bSuwon || bDaejeon || bGwangju ? TEXT("Down") : TEXT("Up"), !bMixed ? Paint : Paint > 100 ? 2 : Mix.FRand() * 100.0f < Paint ? 1 : 0)).Add(At);
			if (bTaken)
			{
				const float Pick = Random.FRand();
				const float Fans = A.Y > 0.0 ? 0.55f : 0.20f; // 1루가 홈 응원석
				const int32 Shirt = Pick < Fans ? 0 : 1 + FMath::Min(static_cast<int32>((Pick - Fans) / (1.0f - Fans) * 6.0f), 5);
				const FTransform Sit(FRotator(0.0, Yaw + Random.FRandRange(-14.0f, 14.0f), 0.0), At.GetLocation(), FVector(Random.FRandRange(0.92f, 1.06f)));
				Spots.FindOrAdd(FString::Printf(TEXT("SM_Fan%d %d"), Random.FRand() < 0.22f ? 1 : 0, Shirt)).Add(Sit);
			}
		}
	};
	const auto AddTree = [&](const int16* T, double Z = 0.0, const TCHAR* Name = TEXT("SM_Tree 0"))
	{
		Spots.FindOrAdd(Name).Add(FTransform(FRotator(0.0, Random.FRandRange(0.0f, 360.0f), 0.0), FVector(T[0] * 100.0, T[1] * 100.0, Z), FVector(T[2] / 100.0)));
	};
	if (bLanders || bSuwon || bDaejeon || bGwangju)
	{
		for (const auto& R : (bGwangju ? TArrayView<const int16[8]>(GwangjuRows) : bDaejeon ? TArrayView<const int16[8]>(DaejeonRows) : bSuwon ? TArrayView<const int16[8]>(SuwonRows) : TArrayView<const int16[8]>(LandersRows)))
		{
			AddRow(R, R[7], false);
		}
		for (const auto& T : (bGwangju ? TArrayView<const int16[5]>(GwangjuTrees) : bDaejeon ? TArrayView<const int16[5]>(DaejeonTrees) : bSuwon ? TArrayView<const int16[5]>(SuwonTrees) : TArrayView<const int16[5]>(LandersTrees)))
		{
			const int16 Flat[] = {T[0], T[1], T[3]};
			AddTree(Flat, T[2] * 10.0, *FString::Printf(TEXT("%s %d"), T[4] == 1 ? TEXT("SM_Pine") : T[4] == 2 ? TEXT("SM_Redpine") : T[4] == 3 ? TEXT("SM_Shrub") : T[4] == 4 ? TEXT("SM_Bloom") : (T[0] * 7 + T[1]) % 2 ? TEXT("SM_LeafyB") : TEXT("SM_Leafy"), FMath::Square(T[0]) + FMath::Square(T[1]) < 155 * 155 ? 1 : 0)); // 구장 안의 나무(1)는 밤에 조명을 받는다
		}
	}
	else if (bDaegu)
	{
		for (const auto& R : DaeguRows)
		{
			AddRow(R, R[7], false);
		}
		for (const auto& T : DaeguTrees)
		{
			const int16 Flat[] = {T[0], T[1], T[3]};
			const uint32 Pick = (T[0] * 73856093u ^ T[1] * 19349663u) >> 8; // 활엽수 두 가지와 소나무가 섞인 산
			const double X = T[0], Y = T[1]; // [dg_top10 채점] 소나무는 무리를 지어 모인다: 바닥의 갈색 무리와 같은 무늬
			const bool bPineZone = FMath::Sin(X / 83.0 + FMath::Cos(Y / 57.0) * 2.1) * FMath::Cos(Y / 71.0 - X / 140.0) > 0.35;
			AddTree(Flat, T[2] * 100.0, Pick % 10 < (bPineZone ? 8u : 1u) ? TEXT("SM_DaeguRedpine 0") : Pick % 2 ? TEXT("SM_DaeguLeafy 0") : TEXT("SM_DaeguLeafyB 0"));
		}
	}
	else if (bSajik)
	{
		for (const auto& R : SajikRows)
		{
			AddRow(R, R[7], false);
		}
		for (const auto& T : SajikTrees) // 산비탈에도 있어 땅 높이가 따로 있다
		{
			AddTree(T, T[3] * 100.0, *FString::Printf(TEXT("SM_SajTree%d 0"), T[4]));
		}
		if (bNight) // 가로등 불빛: 길바닥과 정문 광장. 그림자는 없다
		{
			for (const auto& L : SajikLamps)
			{
				auto* Bulb = NewObject<UPointLightComponent>(this);
				Bulb->SetupAttachment(RootComponent);
				Bulb->SetRelativeLocation(FVector(L[0] * 10.0, L[1] * 10.0, L[2] * 10.0 - 40.0));
				Bulb->SetIntensityUnits(ELightUnits::Candelas);
				Bulb->SetIntensity(L[3] == 1 ? 230.0f : 260.0f);
				Bulb->SetLightColor(L[3] == 1 ? FLinearColor(0.90f, 0.95f, 1.0f) : FLinearColor(1.0f, 0.58f, 0.24f));
				Bulb->SetAttenuationRadius(2400.0f);
				Bulb->SetCastShadows(false);
				Bulb->SetLightingChannels(false, true, false); // 구장 밖만
				Bulb->RegisterComponent();
			}
		}
		for (const auto& T : SajikCars)
		{
			Spots.FindOrAdd(FString::Printf(TEXT("SM_SajCar%d 0"), T[4])).Add(FTransform(FRotator(0.0, T[3], 0.0), FVector(T[0] * 10.0, T[1] * 10.0, T[2] * 10.0)));
		}
	}
	else if (bChangwon)
	{
		for (const auto& R : ChangwonRows)
		{
			AddRow(R, R[7], false);
		}
		for (const auto& T : ChangwonTrees) // 나무와 차는 사직의 모형을 함께 쓴다
		{
			AddTree(T, T[3] * 10.0, *FString::Printf(TEXT("SM_SajTree%d 0"), T[4]));
		}
		for (const auto& T : ChangwonCars)
		{
			Spots.FindOrAdd(FString::Printf(TEXT("SM_SajCar%d 0"), T[4])).Add(FTransform(FRotator(0.0, T[3], 0.0), FVector(T[0] * 10.0, T[1] * 10.0, T[2] * 10.0)));
		}
	}
	else if (bGocheok)
	{
		for (const auto& R : GocheokRows)
		{
			AddRow(R, R[7], false);
		}
	}
	else if (bNewJamsil)
	{
		for (const auto& R : NewJamsilRows)
		{
			AddRow(R, R[7], true);
		}
		for (const auto& T : NewJamsilTrees)
		{
			AddTree(T);
		}
	}
	else
	{
		for (const auto& R : JamsilRows)
		{
			AddRow(R, R[7], false);
		}
		for (const auto& T : JamsilTrees)
		{
			AddTree(T);
		}
	}
	const TCHAR* NewJamsilPaint[] = {TEXT("BDB3B0"), TEXT("A83243"), TEXT("24406E")}; // 바랜 흰 의자, 붉은 의자, 테이블석
	const TCHAR* LandersPaint[] = {TEXT("2B8F6E"), TEXT("646B71"), TEXT("E3B23C"), TEXT("1D5A45"), TEXT("5A656E")}; // 밝은 녹색, 회색, 노랑, 짙은 녹색, 짙은 청회색
	const TCHAR* SajikPaint[] = {TEXT("3D5658"), TEXT("BFB096"), TEXT("2F6B5A"), TEXT("2456A6"), TEXT("6FA593")}; // 녹색, 중앙 상단 (2026-08 사진의 바랜 모랫빛), 탁자석, 외야 단체석, 옅은 녹색
	const TCHAR* ChangwonPaint[] = {TEXT("1C2A47"), TEXT("262F40")}; // 남색, 포수 뒤 가죽 의자

	const TCHAR* SuwonPaint[] = {TEXT("9C2A37"), TEXT("B5626C"), TEXT("6E1E2A"), TEXT("1C1C20"), TEXT("922834")}; // 빨강, 분홍(바랜 빨강), 짙은 빨강, 검정(응원지정석), 위층 빨강
	const TCHAR* DaejeonPaint[] = {TEXT("27324C"), TEXT("2E3A55"), TEXT("1E2536"), TEXT("1A1F2B"), TEXT("2B3752")}; // 남색, 옅은 남색, 탁자석, 응원석, 위층 남색
	const TCHAR* GwangjuPaint[] = {TEXT("EA4A3A"), TEXT("ECD8D2"), TEXT("7A2430"), TEXT("1C1C20"), TEXT("E6463A")}; // 빨강, 바랜 빨강, 탁자석, 검정, 위층 빨강
	const TCHAR* GocheokPaint[] = {TEXT("5F8489"), TEXT("4A6C72"), TEXT("4A3030")}; // 청록, 짙은 청록, 클럽석의 짙은 갈색
	for (const auto& [Key, At] : Spots)
	{
		FString Name;
		FString Index;
		Key.Split(TEXT(" "), &Name, &Index);
		const bool bLandersTree = Name == TEXT("SM_Pine") || Name.StartsWith(TEXT("SM_Leafy")) || Name == TEXT("SM_Shrub") || Name == TEXT("SM_Bloom") || Name == TEXT("SM_Redpine");
		const bool bDaeguTree = Name.StartsWith(TEXT("SM_Daegu"));
		const bool bSajikOwn = Name.StartsWith(TEXT("SM_Saj")); // 나무와 차
		UStaticMesh* Mesh = Asset<UStaticMesh>((bSajikOwn ? TEXT("Sajik/") : bLandersTree ? TEXT("Landers/") : bDaeguTree ? TEXT("Daegu/") : TEXT("Jamsil/")) + Name);
		const bool bPlant = Name == TEXT("SM_Tree") || bLandersTree || bDaeguTree || bSajikOwn;
		if (!Mesh)
		{
			continue;
		}
		const int32 C = FCString::Atoi(*Index);
		auto* Part = NewObject<UHierarchicalInstancedStaticMeshComponent>(this);
		Place(Part, Mesh, true);
		Part->SetLightingChannels(!bPlant || C == 1, bPlant && C == 0, false);
		if (!bPlant)
		{
			if ((bSuwon || bDaejeon || bGwangju || bDaegu) && !Name.Contains(TEXT("Fan"))) // 플라스틱 의자의 은은한 반사와 의자마다 다른 바랜 정도
			{
				UMaterialInstanceDynamic* Seat = Part->CreateDynamicMaterialInstance(0);
				Seat->SetScalarParameterValue(TEXT("InstanceAmount"), 0.10f);
				Seat->SetScalarParameterValue(TEXT("Roughness"), bDaejeon || bGwangju ? 0.34f : 0.42f);
				Seat->SetScalarParameterValue(TEXT("Specular"), bDaejeon || bGwangju ? 0.7f : 0.6f);
			}
			if (bGocheok) // 의자마다 조금씩 바랜 정도가 다르다
			{
				Part->CreateDynamicMaterialInstance(0)->SetScalarParameterValue(TEXT("InstanceAmount"), 0.08f);
			}
			Part->CreateDynamicMaterialInstance(0)->SetVectorParameterValue(TEXT("Color"), Name.Contains(TEXT("Fan")) ? Shirts[C] : FLinearColor(FColor::FromHex(bChangwon ? ChangwonPaint[C] : bGwangju ? GwangjuPaint[C] : bDaejeon ? DaejeonPaint[C] : bSuwon ? SuwonPaint[C] : bSajik ? SajikPaint[C] : bLanders ? LandersPaint[C] : bDaegu ? DaeguPaint[C] : bGocheok ? GocheokPaint[C] : bNewJamsil ? NewJamsilPaint[C] : JamsilPaint[C])));
		}
		Part->RegisterComponent();
		Part->AddInstances(At, false);
	}

	if (bGwangju) // 가운데 큰 전광판 35m x 16m
	{
		Screen->SetDrawSize(FVector2D(2060.0, 942.0));
		Screen->SetRelativeLocationAndRotation(FVector(GwangjuBoard[0], GwangjuBoard[1], GwangjuBoard[2]) + FRotator(0.0, GwangjuBoard[3], 0.0).Vector() * 5.0, FRotator(0.0, GwangjuBoard[3], 0.0));
		Screen->SetRelativeScale3D(FVector(3500.0 / 2060.0));
		FitBoard(Screen);
		if (!Screen->GetSlateWidget())
		{
			Screen->SetSlateWidget(MakeKbuLineupBoard(GetGameInstance()->GetSubsystem<UKbuSession>(), ParkBoard(Kind, Screen->GetDrawSize())));
		}
		return;
	}
	if (bDaejeon) // 좌중간 큰 전광판 34.3m x 18.3m
	{
		Screen->SetDrawSize(FVector2D(2060.0, 1099.0));
		Screen->SetRelativeLocationAndRotation(FVector(DaejeonBoard[0], DaejeonBoard[1], DaejeonBoard[2]) + FRotator(0.0, DaejeonBoard[3], 0.0).Vector() * 5.0, FRotator(0.0, DaejeonBoard[3], 0.0));
		Screen->SetRelativeScale3D(FVector(3430.0 / 2060.0));
		FitBoard(Screen);
		if (!Screen->GetSlateWidget())
		{
			Screen->SetSlateWidget(MakeKbuLineupBoard(GetGameInstance()->GetSubsystem<UKbuSession>(), ParkBoard(Kind, Screen->GetDrawSize())));
		}
		return;
	}
	if (bSuwon || bLanders || bGocheok)
	{
		SetupKbuParkBoards(Kind, Session, Screen, ExtraScreens, bNight, FitBoard);
		return;
	}
	if (bDaegu) // 우중간의 36m x 20.4m, 홈을 본다
	{
		Screen->SetDrawSize(FVector2D(1846.0, 1046.0));
		Screen->SetRelativeLocationAndRotation(FVector(11938.0, 5999.0, 2660.0), FRotator(0.0, -135.0, 0.0));
		Screen->SetRelativeScale3D(FVector(3600.0 / 1846.0));
		FitBoard(Screen);
		if (!Screen->GetSlateWidget())
		{
			Screen->SetSlateWidget(MakeKbuDaeguBoard(GetGameInstance()->GetSubsystem<UKbuSession>()));
		}
		return;
	}
	if (bChangwon) // 33.1m x 18m
	{
		Screen->SetDrawSize(FVector2D(1846.0, 1046.0));
		Screen->SetRelativeLocationAndRotation(FVector(14594.0, 0.0, 2360.0), FRotator(0.0, 180.0, 0.0));
		Screen->SetRelativeScale3D(FVector(1.0, 3310.0 / 1846.0, 1800.0 / 1046.0));
		FitBoard(Screen);
		if (!Screen->GetSlateWidget())
		{
			Screen->SetSlateWidget(MakeKbuChangwonBoard(GetGameInstance()->GetSubsystem<UKbuSession>()));
		}
		return;
	}
	if (bSajik) // 35m x 16.4m
	{
		Screen->SetDrawSize(FVector2D(1846.0, 865.0));
		Screen->SetRelativeLocationAndRotation(FVector(13006.0, 0.0, 2030.0), FRotator(0.0, 180.0, 0.0));
		Screen->SetRelativeScale3D(FVector(3500.0 / 1846.0));
		FitBoard(Screen);
		if (!Screen->GetSlateWidget())
		{
			Screen->SetSlateWidget(MakeKbuSajikBoard(GetGameInstance()->GetSubsystem<UKbuSession>()));
		}
		return;
	}

	// 두 잠실이 같은 전광판을 쓴다. 검은 몸체 높이 12.2~26.1m. 화면 아래 끝 14m는 그 밑 제조사 이름(12.985m)보다 높다.
	Screen->SetDrawSize(FVector2D(1846.0, 586.0));
	Screen->SetRelativeLocationAndRotation(FVector(13965.0, 0.0, 1915.0), FRotator(0.0, 180.0, 0.0));
	Screen->SetRelativeScale3D(FVector(1030.0 / 586.0));
	const float Gain = Home != EKbuJamsilHome::Other && bNight ? 2.45f : bNight ? 1.05f : Kind == 2 ? 1.9f : 1.28f; // New잠실은 지붕 그늘 속이라 낮에 더 밝게
	Screen->SetTintColorAndOpacity(FLinearColor(Gain, Gain, Gain, 1.f));
	FitBoard(Screen);
	if (Kind == 1 || Kind == 2 || !Screen->GetSlateWidget())
	{
		Screen->SetSlateWidget(Home == EKbuJamsilHome::Other ? MakeKbuLineupBoard(Session, ParkBoard(Kind, Screen->GetDrawSize()))
			: MakeKbuJamsilBoard(Session, Home));
	}
}
