#pragma once

#include "KbuMatch.h"
#include "KbuPinpoint.h"

// 직접 플레이 입력 (docs/20 §3.10, 6단계 18 §4 와 같은 조작 방식·키 배치).
// 키 이름이 아니라 자리(단추)로 받아 키보드·게임패드를 함께 쓴다. 화면과 분리돼 있어 자동 시험할 수 있다.

enum class EKbuButton : uint8
{
	Action, // 스페이스
	Slot1,  // W A S D Z X C: 구종 1~7. 커서 타격은 Slot2 파워, Slot3 일반, Slot4 컨택
	Slot2,
	Slot3,
	Slot4,
	Slot5,
	Slot6,
	Slot7,
	Modifier, // F: 전력 투구 / 번트
	Ai,       // R: AI 추천대로
	Type1,    // 1 2 3: 일반·컨택·파워 스윙
	Type2,
	Type3,
	Left, // 방향키: 존 타격의 칸, 목록 고르기
	Up,
	Right,
	Down,
	Confirm, // Enter
	Menu,    // Tab: 작전 창
	Pause,   // P
	Count,
};

enum class EKbuPitchKind : uint8
{
	Meter2,
	Meter3,
	Pinpoint,
	Classic,
};

enum class EKbuBatKind : uint8
{
	Timing,
	Cursor,
	Zone,
};

struct FKbuPlaySettings
{
	EKbuPitchKind Pitch = EKbuPitchKind::Meter2;
	EKbuBatKind Bat = EKbuBatKind::Timing;
	double Slow = 1.0;      // 타격 때 공을 몇 배 느리게 보여 줄지 (1, 1.5, 2)
	double LatencyMs = 0.0; // 화면 지연 보정: 원격 화면으로 할 때 그만큼 일찍 친 것으로 본다
	double Ease = 1.0;      // 난이도: 타이밍·커서·미터 오차에 곱한다 (1 = 올스타, 작을수록 너그럽다. 카드 모드 docs/31 §7.3)
};

// 사람이 직접 한 투구·스윙의 솜씨 (연습 화면)
struct FKbuSkill
{
	int32 Pitches = 0;
	double Quality = 0.0;  // 미터 정확도 합 (0~1)
	double LastQuality = 0.0;
	int32 Swings = 0;
	int32 OnTime = 0;      // 12ms 안
	double OffMs = 0.0;    // 어긋난 크기 합
	double SignedMs = 0.0; // 양수 = 늦은 편

	void Add(const FKbuSkill& O)
	{
		Pitches += O.Pitches;
		Quality += O.Quality;
		LastQuality = O.Pitches > 0 ? O.LastQuality : LastQuality;
		Swings += O.Swings;
		OnTime += O.OnTime;
		OffMs += O.OffMs;
		SignedMs += O.SignedMs;
	}
};

// 화면이 그릴 내용
struct FKbuPitchChip // 던질 수 있는 구종 하나
{
	FString Key;
	FString Code; // 구종 코드 (FF, SL ...): 테두리 색
	FString Name;
	double Kmh = 0.0;
	bool bOn = false;
	bool bAi = false; // 포수(AI)가 낸 사인
	bool operator==(const FKbuPitchChip& O) const { return Key == O.Key && Code == O.Code && Name == O.Name && Kmh == O.Kmh && bOn == O.bOn && bAi == O.bAi; }
};

struct FKbuPrompt
{
	FString Title;
	TArray<FKbuPitchChip> Types;
	TArray<FString> Lines; // [키] 설명. 켜져 있는 것은 [키*]
	TArray<FString> Options; // 고를 수 있는 목록 (위아래 + Enter)
	int32 Selected = 0;
	bool bZone = false; // 스트라이크존과 목표(투구)·커서(타격)를 그린다
	bool bPitching = false;
	double Fatigue = -1.0; // 던질 때 투수 피로 0~1 (음수 = 없음)
	FVector2D Target = FVector2D::ZeroVector; // 홈플레이트 위치 cm (가로, 높이)
	FVector2D AiTarget = FVector2D::ZeroVector;
	double ZoneHalfWidth = 0.0;
	double ZoneBottom = 0.0;
	double ZoneTop = 0.0;
	double Meter = -1.0; // 0~1 (음수 = 없음)
	double MeterPower = -1.0;
	double Sweet = 0.0; // 초록 칸 가운데와 반폭
	double SweetHalf = 0.0;
	bool bAccuracy = false; // 3단계 미터의 파란 칸
	int32 ZoneGuess = -1;   // 존 타격의 칸 0~2
};

class KBUCORE_API FKbuInput
{
public:
	FKbuInput(TSharedRef<FKbuMatch> InMatch, const FKbuPlaySettings& InSettings);

	void Tick(double RealSec); // 경기 Tick 뒤에 부른다
	void Press(EKbuButton Button);
	void SetCursor(const FVector2D& PlateCm) { Cursor = Pin.Busy() ? Cursor : PlateCm; }
	void SetStick(const FVector2D& Unit, bool bFromMound) { Stick = Unit; bBehindArm = bFromMound; } // 핀포인트: 그리는 손의 자리(반지름 1). 투수 뒤에서 보면 좌우가 반대다
	const FKbuPinpoint& Pinpoint() const { return Pin; }
	bool WantsPick() const; // 던지기 전 구종을 아직 안 골랐다 (패드 아래 버튼은 이때 1번 구종, 고른 뒤엔 시작). 핀포인트는 그리기 전까지 늘 고를 수 있다
	static EKbuButton PitchButton(int32 ArsenalIndex); // 주 구종부터 S D A W Z X C
	void Choose(int32 Option); // 목록에서 바로 고르기 (마우스)

	double TimeScale() const; // 타격 때 느린 공
	const FKbuPrompt& Prompt() const { return Shown; }
	FKbuPlaySettings Settings;
	// 타석이 시작될 때 부른다. true 를 돌려주는 동안 경기가 그 자리에서 기다린다 (승부처 장면)
	TFunction<bool(const kbu::match::DecisionRequest&)> Gate;
	const kbu::match::GameState* State() const { return LastState ? &*LastState : nullptr; } // 마지막으로 물어본 때의 경기 상태
	bool InMenu() const { return bMenu; } // 작전 창이 열려 있다
	bool Paused() const { return bPaused; }
	double LastTimingMs() const { return LastTiming; } // 직전 스윙. 스윙한 적이 없으면 NaN
	const FKbuSkill& Skill() const { return Done; }
	int32 Submitted(kbu::match::RequestKind Kind) const { return Counts[static_cast<int32>(Kind)]; }

private:
	struct FOption
	{
		FString Label;
		TFunction<void()> Run;
	};
	enum class EMeter : uint8
	{
		Idle,
		Power,
		Accuracy,
		Done,
	};

	void Begin(const kbu::match::DecisionRequest& R);
	bool FollowOrder(); // 미리 내린 교체 지시가 있으면 묻지 않고 그대로 한다
	void BuildMenu();
	void BuildOptions();
	void ShowPitch();
	void ShowSwing();
	void PressPitch(EKbuButton Button);
	void PressSwing(EKbuButton Button);
	void SubmitPitch(double Quality);
	void OpenPin();
	void SubmitSwing(kbu::match::SwingChoice Choice, double TimingMs);
	void Answered(bool bOk);
	bool SwingOpen() const; // 이 요청의 공이 화면에 나왔다
	double MeterPos() const;
	double MeterPeriod() const;
	int32 BuntDir() const;
	FString Name(kbu::PlayerId Id) const;
	FString Line(kbu::PlayerId Id) const;

	TSharedRef<FKbuMatch> Match;
	std::optional<kbu::match::DecisionRequest> Request; // 화면이 따라잡아 지금 물어보고 있는 것
	std::optional<kbu::match::GameState> LastState;     // 작전 창용
	TArray<FOption> Options;
	int32 Selected = 0;
	bool bMenu = false;
	bool bPaused = false;
	FKbuPrompt Shown;
	int32 Counts[8] = {};
	FKbuSkill Done;

	FVector2D Cursor = FVector2D(0.0, 75.0);
	int32 Arsenal = 0;
	bool bPicked = false; // 이번 공의 구종을 직접 골랐다
	bool bFullEffort = false;
	EMeter Meter = EMeter::Idle;
	double MeterTime = 0.0;
	double Power = 0.0;
	FKbuPinpoint Pin;
	FVector2D Stick = FVector2D::ZeroVector;
	bool bBehindArm = true;
	int32 SwingType = 0;
	int32 ZoneGuess = 1;
	bool bSwingDone = false;
	double LastTiming = std::numeric_limits<double>::quiet_NaN();
};
