#pragma once

#include "GameFramework/Actor.h"
#include "Templates/SharedPointer.h"

#include "KbuAnim.h"
#include "KbuReplay.h"

#include "KbuDirector.generated.h"

class AKbuStadium;
class FKbuMatch;
class UBlendSpace;
class UMaterialInterface;
class USkeletalMesh;
class USkeletalMeshComponent;
class UStaticMesh;
class UStaticMeshComponent;

// 재생 감독 (docs/20 §3.5 ADirector). UKbuSession 이 진행하는 경기의 재생 상태를 선수와 공으로 보여 준다.
// 명령줄(화면 확인용):
//   -KbuAway=0 -KbuHome=2 -KbuSide=2 -KbuSeed=42 -KbuSpeed=4   바로 친선 경기 (Side 0 원정, 1 홈, 2 관전)
//   -KbuScreen=1                                               EKbuScreen 번호의 화면
//   -KbuClub=3 -KbuDays=1                                      그 구단을 새로 맡고 일주일 진행 (우리 경기는 결과만)
//   -KbuClub=3 -KbuWatch                                       그 구단의 첫 경기를 바로 관전
//   -KbuSky=0|1|2                                              맑음·흐림·비
//   -KbuView=0|1|2                                             처음 카메라 시점: 자동·중계석·타자 뒤 (경기 중 V 로 바꾸는 것과 같다)
//   -KbuClip                                                   (친선) 직전 타석 다시보기부터, -KbuNight=0|1 낮/밤
//   -KbuShots=5,12 -KbuShotDir=폴더                            그 시각(초)에 화면을 저장하고 끝낸다
//   -KbuShotPlay=3                                             세 번째 타구·주루 장면까지 건너뛰고 거기서부터 시각을 잰다
//   -KbuAct=1 -KbuActAt=0                                     EKbuAct 번호의 동작이 나오는 순간(기준 시각 + 초)으로 가서 그 선수를 가까이 비춘다
//   -KbuMoment=homer|homer2|break                              홈런(홈 팀 홈런)·이닝 교대까지 건너뛴다
//   -KbuMoment=side|over|bunt|strike|k|out                     사이드암·오버핸드 투구, 번트, 심판의 스트라이크·삼진·1루 아웃 동작까지
//   -KbuBot=3                                                  세 경기를 AI 추천대로 조작하며 스스로 진행 (점검용)
//   -KbuFeet=600                                               그 시간(초) 동안 발 미끄러짐을 재고 끝낸다 (화면 없이도 된다)
//   -KbuSave=파일 -KbuMarket=n -KbuPick                        저장 파일 열기, 영입·계약 화면의 갈래, 첫 항목 고르기
//   -KbuHero=1|2                                             (시험) 한동희 타석에 실제 선수 모형 (-KbuKit=0 옛 옷, 2 직접 만든 유니폼, -KbuBat=2 두 번째 배트). 1 그 타석까지 건너뜀, 2 모든 타석, 3 건너뛰기만 (로컬 에셋이 있을 때만)
//   -KbuTab=2                                                  구단 화면의 탭 (홈 0, 로스터 1, 라인업 2 …)
// 한 구단의 홈 또는 원정 옷. 그림은 저장소에 없는 로컬 에셋이다
USTRUCT()
struct FKbuKit
{
	GENERATED_BODY()
	UPROPERTY()
	TObjectPtr<class UTexture2D> Shirt;
	UPROPERTY()
	TObjectPtr<class UTexture2D> Pants;
	UPROPERTY()
	TObjectPtr<class UTexture2D> Trousers; // 한 장으로 이어진 새 바지의 그림
	UPROPERTY()
	TObjectPtr<class UTexture2D> Number;
	UPROPERTY()
	TObjectPtr<class UMaterialInterface> Cap;
	UPROPERTY()
	TObjectPtr<class UStaticMesh> Helmet[2]; // 우타자, 좌타자
	UPROPERTY()
	TObjectPtr<class UMaterialInterface> Shell; // 구단 색 헬멧
	UPROPERTY()
	TObjectPtr<class UMaterialInterface> Decal; // 헬멧 앞 로고와 옆 글자
	UPROPERTY()
	TObjectPtr<class UMaterialInterface> Brim; // 챙 색이 다른 헬멧
	UPROPERTY()
	TObjectPtr<class UMaterialInterface> Under; // 구단 색 속옷 소매
	TArray<TSharedPtr<struct FSlateBrush>> Digits;
	FLinearColor NameInk = FLinearColor::White, DigitInk = FLinearColor::White;
	double NameGap = 7.0, NameRadius = 36.0; // cm
	FLinearColor FrontU = FLinearColor(0, 0, 0, 0), FrontV = FLinearColor(0, 0, 0, 0); // 옷 UV → 가슴 번호판(16x10cm)
	double FrontTall = 0.0; // 가슴 번호 높이 cm. 0이면 없음
};

UCLASS()
class AKbuDirector : public AActor
{
	GENERATED_BODY()

public:
	AKbuDirector();
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;
	virtual void Tick(float DeltaSeconds) override;

private:
	struct FMotion // 화면의 선수가 움직이는 모습
	{
		FVector2D Last = FVector2D::ZeroVector;
		double Speed = 0.0;
		double Yaw = 0.0;
		double Way = 0.0; // 보는 쪽에서 본 가는 방향 (도)
		bool bShown = false;
		double SinceThrow = 10.0;
		bool bHolding = false;
		FKbuPose Pose;
	};
	double BallScale = 0.11;
	UPROPERTY(Transient)
	TObjectPtr<UStaticMeshComponent> HeldBall; // 투수가 쥔 공. 손 뼈에 붙어 있다
	int32 HeldIn = -1;
public:
	FTransform HandSpot; // 화면 확인용: 던지는 손
	FVector GloveSpot = FVector::ZeroVector;
protected:
	void HoldBall(bool bHold, int32 Hand);
	// 한 프레임 전 손목을 기준으로 공을 놓지 않도록 뼈 갱신 직후에 한 번 보정한다.
	void FinishPitchRelease();
	bool bPendingRelease = false;
	FVector ReleasePath = FVector::ZeroVector;
	double ReleaseBlend = 0.0;
	bool bBallLeft = false;                 // 투구가 손을 떠났다
	FVector BallOff = FVector::ZeroVector; // 손끝과 공 길의 차이
	struct FFeet // 발 미끄러짐 측정
	{
		FVector Last[2] = {FVector::ZeroVector, FVector::ZeroVector};
		bool bReady = false;
	};
	FFeet Feet[13];
	double SlipSum[5] = {};  // 걷는 속도 구간별 (디딘 발의 속도 × 시간)
	double SlipTime[5] = {};
	double FeetLeft = 0.0;
	void MeasureFeet(float DeltaSeconds);
	void TakeShots(float DeltaSeconds);
public:
	int32 ShotIndex() const // 이번에 찍을 화면의 차례. 찍은 다음 프레임부터 넘어간다
	{
		int32 N = 0;
		for (const float At : Shots)
		{
			N += Clock > At + 0.4f ? 1 : 0;
		}
		return N;
	}
private:
	void StartMatch();
	void DressTeams(int32 Batting);
	void ShowPawns(float DeltaSeconds);
	FKbuPose Act(int32 I, FMotion& M, const FTransform& Frame, float DeltaSeconds) const; // 지금 할 자세

	TSharedPtr<FKbuMatch> Current;
	UPROPERTY()
	TObjectPtr<AKbuStadium> Stadium;
	UPROPERTY()
	TObjectPtr<UStaticMesh> Cylinder;
	UPROPERTY()
	TObjectPtr<UStaticMesh> Sphere;
	UPROPERTY()
	TObjectPtr<UMaterialInterface> Material;
	UPROPERTY()
	TObjectPtr<USkeletalMesh> Body; // 사람 선수 모형(tools/human). 없으면 엔진 템플릿의 마네킹, 그것도 없으면 원기둥
	bool bHuman = false;            // Body 가 사람 모형이다: 재질이 부위별(피부·유니폼·양말…)이라 유니폼 부위만 물들인다
	UPROPERTY()
	TObjectPtr<UBlendSpace> Moves;
	UPROPERTY()
	TArray<TObjectPtr<USceneComponent>> Pawns; // 수비 9, 타자, 주자 3
	UPROPERTY()
	TArray<TObjectPtr<UStaticMeshComponent>> Dyed; // 구단 색으로 칠하는 모자·헬멧·포수 장비
	TArray<int32> DyedPawn;                         // 그 장비를 쓴 선수
	UPROPERTY()
	TArray<TObjectPtr<UStaticMeshComponent>> Gloves; // 수비 9명
	UPROPERTY()
	TArray<TObjectPtr<UStaticMesh>> GloveLeftHand;  // 자리별 왼손용 (우투)
	UPROPERTY()
	TArray<TObjectPtr<UStaticMesh>> GloveRightHand; // 자리별 오른손용 (좌투, 없으면 null: 왼손용을 뒤집어 쓴다)
	bool bGloveMesh = false; // 포지션별 글러브 모형(tools/human/glove.py)이 있다: 왼손 기본 자세 자리에 놓여 있어 뼈 기준으로 바꿔 붙인다
	FTransform HandRest[2];  // hand_l, hand_r 의 기본 자세 (메시 좌표)
	UPROPERTY()
	TObjectPtr<UStaticMeshComponent> Ball;
	UPROPERTY()
	TObjectPtr<UStaticMeshComponent> Bat;
	FMotion Motions[13];
	struct FSurfaceWear
	{
		int32 LastContact = INDEX_NONE;
		float Dirt = 0.0f;
		float Sweat = 0.0f;
	};
	TMap<uint32, FSurfaceWear> SurfaceWear; // 선수 교체나 수비 위치 이동에도 유지
	int32 LastWear[13] = {};
	double TopSpeed = 1.0; // 달리기 동작이 맞는 속도 (cm/s)
	int32 ShownTeam = -1;
	kbu::TeamId BuiltHome; // 지금 서 있는 구장
	bool bBuiltNight = false;
	int32 Reported = 0;
	TArray<float> Shots;
	FString ShotDir;
	float Clock = 0.0f;
	int32 ShotsTaken = 0;
	FString ShotCmds;
	FIntPoint FitWindow = FIntPoint::ZeroValue; // 화면 비율을 맞춘 창 크기
	void FitResolution();
	int32 OrbitHold = 0;
	int32 Weeks = 0;
	int32 BotGames = 0; // 남은 자동 점검 경기
	void RunBot();
	const FKbuReplay& Stage() const { return *Shown; }
	void SetLight(bool bNight, int32 Sky); // Sky: 0 맑음, 1 흐림, 2 비
	void ShowEffects(float DeltaSeconds);
	void SetNumber(int32 I, kbu::PlayerId Player);
	void ShowUmpires(bool bBehindPlate);
	bool Signal(int32 I, FKbuPose& P) const; // 심판 동작: 스트라이크·삼진·아웃·세이프·홈런
	const FKbuReplay* Shown = nullptr; // 경기 또는 다시보기. Tick 안에서만 쓴다
	const FKbuReplay* LastShown = nullptr;
	kbu::PlayerId Wearer[13];
	UPROPERTY()
	TArray<TObjectPtr<class UWidgetComponent>> Labels; // 등 이름·번호
	TArray<TSharedPtr<class STextBlock>> NameTexts;
	TArray<TSharedPtr<class STextBlock>> NumberTexts;
	UPROPERTY()
	TObjectPtr<UStaticMesh> Cube;
	UPROPERTY()
	TArray<TObjectPtr<USkeletalMeshComponent>> Umpires; // 주심, 1·2·3루심
	UPROPERTY()
	TObjectPtr<class UDirectionalLightComponent> Sun;
	UPROPERTY()
	TObjectPtr<class UDirectionalLightComponent> Flood; // 조명탑
	UPROPERTY()
	TObjectPtr<class UKbuSound> Sound;
	UPROPERTY()
	TObjectPtr<class UKbuEffects> Effects;
	UPROPERTY()
	TObjectPtr<class USkyAtmosphereComponent> Air;
	UPROPERTY()
	TArray<TObjectPtr<class UDirectionalLightComponent>> Fills;
	UPROPERTY()
	TObjectPtr<class UDirectionalLightComponent> PlayerSun; // 선수만 비추는 해. 그림자 없는 보조 빛에 납작해지지 않게 따로 둔다
	UPROPERTY()
	TObjectPtr<class UDirectionalLightComponent> PlayerFill; // 해 반대쪽에서 되비친 약한 빛
	UPROPERTY()
	TObjectPtr<UDirectionalLightComponent> PlayerBounce; // 바닥이 되비추는 빛
	void LightPlayers();
	FVector LastBall = FVector::ZeroVector;
	double LastFall = 0.0;
	double Rocket = 0.0; // 다음 축포까지
	// 실제 선수 모형 시험 (KbuHero). 저장소에 없는 로컬 에셋이라 없으면 마네킹 그대로다
	int32 HeroMode = 0;
	UPROPERTY()
	TArray<TObjectPtr<USkeletalMeshComponent>> Hero; // 몸, 머리
	UPROPERTY()
	TObjectPtr<UStaticMeshComponent> HeroHelmet;
	UPROPERTY()
	TObjectPtr<UStaticMeshComponent> HeroCap;
	UPROPERTY()
	TObjectPtr<USkeletalMeshComponent> Sample; // 화면 확인용
	UPROPERTY()
	TObjectPtr<UStaticMesh> Helmets[2]; // 우타자, 좌타자. 귀 덮개와 턱 보호대는 투수 쪽 얼굴을 가린다
	// 녹화한 타격 동작 시험 (-KbuSwing=1~4, -KbuHero 와 함께). 역시 로컬 에셋
	TSharedPtr<struct FKbuTake> Swing, Ready; // 스윙과 준비 자세
	double SwingContact = 0.0; // 동작 안에서 맞는 시각
	double ReadyTime = 0.0;
	std::optional<FVector> Aim; // 이번 공이 홈플레이트를 지나는 자리. 스윙을 여기에 맞춘다
	double LastAfter = 0.0;
	FVector FixHands = FVector::ZeroVector; // 두 손을 옮기는 만큼
	FQuat FixTilt = FQuat::Identity;        // 배트를 기울이는 만큼
	bool bClip = false;        // 지금 타석에 녹화한 동작을 쓴다
	bool bDropped = false;     // 치고 나서 배트를 놓았다
	FTransform Box;            // 맞는 순간 서 있던 자리. 마무리 동작을 마치고 달리는 자리를 따라잡는다
	FVector DropAt, DropDir, DropSpeed;
	double DropTime = 0.0;
	int32 HeroAt = INDEX_NONE; // 지금 그 선수인 자리 (Pawns). 타자는 9
	// 나머지 선수: 같은 유니폼을 입은 공통 모형. 마네킹은 숨어서 자세만 만든다. 역시 로컬 에셋
	UPROPERTY()
	TArray<TObjectPtr<USkeletalMeshComponent>> Crew;
	UPROPERTY()
	TArray<TObjectPtr<UStaticMeshComponent>> CrewHelmets; // 타자, 주자 3
	UPROPERTY()
	TObjectPtr<UStaticMesh> PlainHelmets[2];
	UPROPERTY()
	TObjectPtr<UStaticMesh> Mitts[10]; // 투수, 포수, 1루수, 내야, 외야 / 왼손용, 오른손용
	FTransform MittAt[4]; // 뒤의 둘은 새 뼈대
	UPROPERTY()
	FKbuKit Kits[2]; // 원정, 홈
	UPROPERTY()
	TObjectPtr<class UTextureRenderTarget2D> Backs[13]; // 등판의 이름·번호
	UPROPERTY()
	TObjectPtr<class UTextureRenderTarget2D> Fronts[13]; // 가슴 번호
	UPROPERTY()
	TObjectPtr<class UMaterialInterface> FrontCloth; // 가슴 번호까지 그리는 셔츠 재질
	UPROPERTY()
	TArray<TObjectPtr<UStaticMeshComponent>> CrewCaps;
	UPROPERTY()
	TObjectPtr<USkeletalMeshComponent> Chest; // 포수 가슴 보호대
	TMap<USceneComponent*, FTransform> Fits; // 장비가 뼈에 붙는 자리 (배율 1)
	FVector FitFor[13]; // 그 장비를 맞춘 몸 배율
	int32 Repaint[13] = {3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3};
	int32 HeroTeam = INDEX_NONE;
	bool bHeroBase = false;
	UPROPERTY()
	TObjectPtr<class UTextureRenderTarget2D> HeroBack;
	void ReadKits();
	void PaintBack(int32 I);
	void WearFront(class USkeletalMeshComponent* Who, const FKbuKit& Kit, class UTextureRenderTarget2D* Front); // 2026년 옷의 셔츠 재질과 가슴 번호
	UPROPERTY()
	TArray<TObjectPtr<USkeletalMeshComponent>> CrewUmpires;
	void MakeCrew();
	double PerfLeft = 0.0, PerfStart = 0.0, PerfLast = 0.0; // 속도 재기
	TArray<float> PerfFrames;
	void MeasurePerf();
	bool BatsLeft(kbu::PlayerId Player) const;
	void MakeClip(USkeletalMeshComponent* Lead);
	void PlaceBat(float DeltaSeconds);
	void MakeHero();
	void ShowHero(float DeltaSeconds);
};
