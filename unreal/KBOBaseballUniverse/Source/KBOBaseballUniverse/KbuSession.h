#pragma once

#include "Subsystems/GameInstanceSubsystem.h"

#include "KbuFranchise.h"
#include "KbuInput.h"
#include "KbuPractice.h"

#include "KbuSession.generated.h"

struct FKbuCoreData;

enum class EKbuScreen : uint8
{
	Title,
	NewFranchise,
	Friendly, // 친선 경기 설정
	Practice, // 연습 설정
	Franchise,
	Game,
	DiamondClub, // 다이아몬드 클럽 (docs/34)
};

enum class EKbuClutch : uint8 // 승부처를 어떻게 할지
{
	Play,
	Watch, // AI 가 치르고 3D 로 본다
	Skip,  // AI 가 치르고 빨리 넘긴다
};

// 게임 전체의 상태: 지금 화면, 구단, 진행 중인 경기, 조작 설정 (docs/20 §3.2 UniverseSubsystem + InputBridge).
// 화면(Slate)·카메라·선수 액터는 이것만 보고 그린다.
UCLASS(Config = GameUserSettings)
class UKbuSession : public UGameInstanceSubsystem
{
	GENERATED_BODY()

public:
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;
	void Tick(double RealSec);

	TSharedPtr<FKbuCoreData> Data() const;

	// 친선 경기. Side: 0 원정, 1 홈, 2 관전
	bool StartFriendly(kbu::TeamId Away, kbu::TeamId Home, int32 Side, uint64 Seed);
	// 다이아몬드 클럽 경기: 화면이 만든 경기를 연다. Setup 이 있으면 새로 시작(Side 0 원정, 1 홈, 2 관전), 없으면 이미 끝난 기록(자동 결과).
	// Leave 는 경기 화면을 닫을 때 그 경기와 함께 불리고, 화면은 다이아몬드 클럽으로 돌아간다
	bool StartClubMatch(TSharedRef<FKbuMatch> Next, int32 InSide, const kbu::match::GameSetup* Setup, TFunction<void(FKbuMatch&)> Leave);
	// 연습: 1회초(또는 한 타석)가 끝나면 새로 시작하고 기록은 이어서 쌓는다
	bool StartPractice(const FKbuPractice& Plan);
	bool Practicing() const { return Drill.IsSet(); }
	const FKbuPractice* Practice() const { return Drill.GetPtrOrNull(); }
	FKbuPracticeScore PracticeScore() const;
	FKbuSkill PracticeSkill() const;
	int32 PracticeRound() const { return DrillRound; } // 몇 번째로 되풀이하는 중인지
	void ResetPractice(); // 지금까지 기록을 지운다
	bool NewFranchise(kbu::TeamId Team, uint64 Seed);
	bool OpenFranchise(const FString& File);
	void CloseFranchise(); // 저장하고 첫 화면으로
	TArray<FString> SaveFiles() const;
	FString SavePath(const FString& File) const { return SaveDirectory() / File; }
	void Advance(EKbuAdvance Mode);
	bool OpenPast(kbu::GameId Id); // 올해 끝난 경기를 기록지·중계·다시보기로 연다
	bool bShowResult = false; // 이번 진행이 끝나면 방금 치른 우리 경기의 결과를 연다
	FString PastDay; // 보고 있는 지난 경기의 날짜
	kbu::GameId PastGame; // 그 경기
	bool ViewingPast() const { return Playing && Playing->Recorded(); }
	void LeaveMatch(); // 경기 화면을 닫는다. 구단 운영이면 시즌 진행이 이어진다
	void SkipPlateAppearance() { bSkip = !bHold; }
	void DelegateRest(); // 남은 경기를 AI 에게 맡기고 빨리 넘긴다

	void Go(EKbuScreen Next);
	void Touch() { ++Revision; } // 화면 내용이 바뀌었다
	uint32 GetRevision() const { return Revision; }
	EKbuScreen Screen() const { return Now; }
	TSharedPtr<FKbuMatch> Match() const { return Playing; }
	TSharedPtr<FKbuInput> Input() const { return bHold || bIntro || bClutch ? nullptr : Hands; }
	void Hold(bool bOn) { bHold = bOn; } // 안내 창을 보는 동안 경기를 멈춘다 (입력도 받지 않는다)
	TSharedPtr<FKbuFranchise> Franchise() const { return Club; }
	const FKbuReplay* Stage() const { return Clip ? Clip.Get() : Playing ? &Playing->Replay() : nullptr; } // 지금 3D 로 보여 줄 재생
	bool Replaying() const { return Clip.IsValid(); }
	void PlayClip(uint32 PitchSeq, const FString& Label);
	void StopClip();
	FString ClipLabel;
	bool Introducing() const { return bIntro && Playing; } // 경기 전 소개를 보여 주는 중 (경기는 첫 공 앞에서 멈춰 있다)
	void EndIntro();
	// 승부처만 플레이: 중요한 타석 앞에서 멈춰 묻고, 그 사이의 타석은 AI 가 치르며 빨리 넘어간다
	bool AtClutch() const { return bClutch && Playing; }
	bool Passing() const { return bPass && !bClutch && Playing && !Playing->Done() && !Clip; }
	const kbu::match::GameState& ClutchState() const { return Moment; }
	int32 ClutchCount() const { return Clutches; } // 몇 번째 승부처인지
	int32 ClutchBig() const { return Seen; }       // KbuClutchLevel
	void Answer(EKbuClutch How, const TOptional<kbu::match::TacticOrder>& Order = {});
	void WatchOn(bool bOn); // 넘기는 중에 3D 로 보기(true), 다시 빨리 넘기기(false)
	void Hurry() { PassWait = 10.0; }
	bool AiTurn() const { return bClutchOnly && Human() && !Drill && !bMine; } // 승부처가 아니라 AI 가 치르는 중
	bool bNight = false; // 지금 경기가 야간 경기
	int32 MySide() const { return Side; }
	bool Human() const { return Side < 2; }
	FString Message;
	float Speed = 1.0f;
	double Ease = 1.0; // 지금 경기의 입력 오차 배율 (카드 모드 난이도. 경기를 떠나면 1 로)

	// 조작 설정 (GameUserSettings.ini 에 저장)
	UPROPERTY(Config)
	int32 PitchKind = 0;
	UPROPERTY(Config)
	int32 BatKind = 0;
	UPROPERTY(Config)
	int32 SlowIndex = 0; // 1배, 1.5배, 2배 느리게
	UPROPERTY(Config)
	int32 LatencyMs = 0;
	UPROPERTY(Config)
	int32 LiveMode = 0; // 직접, 관전, 결과만
	UPROPERTY(Config)
	int32 FriendlyTime = 1; // 친선 경기: 0 낮, 1 밤
	UPROPERTY(Config)
	int32 Quality = 2; // 0 낮음, 1 보통, 2 높음 (엔진 확장성 단계 0·2·3)
	void ApplyQuality() const;
	UPROPERTY(Config)
	int32 Volume = 2; // 0 끔, 1 작게, 2 보통
	UPROPERTY(Config)
	int32 PadLook = 0; // 단추 안내 모양: 0 자동, 1 Xbox, 2 PlayStation, 3 Switch, 4 키보드
	UPROPERTY(Config)
	bool bPitch = true;
	UPROPERTY(Config)
	bool bBat = true;
	UPROPERTY(Config)
	bool bTactics = true;
	UPROPERTY(Config)
	bool bRunning = true;
	UPROPERTY(Config)
	bool bClutchOnly = false;
	UPROPERTY(Config)
	bool bClutchWatch = false; // 승부처 사이의 타석도 3D 로 본다
	UPROPERTY(Config)
	bool bShowIntro = true; // 경기 전 소개를 보여 준다
	UPROPERTY(Config)
	TArray<FString> Watched; // 관심 선수: 저장 파일 이름|선수
	UPROPERTY(Config)
	bool bSeenHelp = false; // 첫 경기에서 조작 안내를 한 번 보여 줬다
	void SettingsChanged(); // 저장하고 진행 중인 경기에도 적용

private:
	void Enter(TSharedRef<FKbuMatch> Next, int32 InSide);
	static bool NightOn(const kbu::calendar::Date& Day);
	kbu::match::ControlConfig Control() const; // [0] 칸만
	FKbuPlaySettings PlaySettings() const;
	static FString SaveDirectory();

	EKbuScreen Now = EKbuScreen::Title;
	uint32 Revision = 1;
	TSharedPtr<FKbuFranchise> Club;
	TSharedPtr<FKbuMatch> Playing;
	TSharedPtr<FKbuInput> Hands;
	TSharedPtr<FKbuReplay> Clip; // 다시보기 (Playing 의 팩을 참조한다)
	int32 Side = 2;
	bool bLive = false; // 지금 경기가 구단 운영 경기
	TFunction<void(FKbuMatch&)> ClubLeave; // 다이아몬드 클럽 경기를 닫을 때
	bool bSkip = false;
	bool bHold = false;
	bool bIntro = false;
	bool AtPlate(const kbu::match::DecisionRequest& R); // 타석 시작. 여기서 멈추면 true
	void GiveControl(); // 지금 타석을 내가 치르는지에 맞춰 코어에 알린다
	kbu::match::GameState Moment;
	EKbuClutch Choice = EKbuClutch::Watch;
	bool bClutch = false;
	bool bPass = false;
	bool bMine = true;    // 이 타석을 내가 치른다 (승부처만 플레이가 아니면 늘 참)
	bool bLook = false;   // 넘기지 않고 3D 로 보기로 했다 (다음 승부처까지)
	uint32 PlateSeq = 0;
	int32 SeenHalf = -1;
	int32 Seen = 0;       // 이 이닝에서 이미 물어본 크기
	int32 Clutches = 0;
	double PassWait = 0.0;
	bool bWasAdvancing = false;
	kbu::GameId LastGame; // 진행을 시작하기 전 우리 구단의 마지막 경기
	bool NextDrill(FString& OutError);
	TOptional<FKbuPractice> Drill;
	FKbuPracticeScore DrillScore; // 끝난 묶음까지의 합
	FKbuSkill DrillSkill;
	double DrillWait = 0.0;
	int32 DrillRound = 0;
};
