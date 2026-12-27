#pragma once

#include "KbuCoreApi.h"

#include <array>
#include <deque>
#include <optional>
#include <vector>

// 경기 재생 (docs/20 §3.5). 코어가 낸 이벤트·연출 자료를 장면으로 이어 붙여, 시각마다 선수와 공의 위치를 준다.
// 화면(액터)과 분리돼 있어 GPU 없이 시험할 수 있다. 좌표는 코어 기준 cm — 화면에 놓을 때 KbuToUe 로 바꾼다.

struct FKbuBoard
{
	int32 Inning = 1;
	bool bTop = true;
	int32 Outs = 0;
	int32 Balls = 0;
	int32 Strikes = 0;
	int32 Score[2] = {0, 0}; // 원정, 홈
	std::array<kbu::PlayerId, 3> Bases{};
	kbu::PlayerId Batter;
	kbu::PlayerId Pitcher;

	int32 BattingTeam() const { return bTop ? 0 : 1; }
};

// 지금 하는 특별한 동작. 시각은 코어 기록(송구·포구·도착 시각)에서 나온다
enum class EKbuAct : uint8
{
	None,
	Slide,   // 슬라이딩. 기준 시각 = 베이스에 닿을 때
	Dive,    // 몸을 날려 잡기. 기준 시각 = 잡을 때
	Tag,     // 주자 태그
	Stretch, // 한 발을 베이스에 두고 뻗어 송구 받기
	Throw,   // 송구. 기준 시각 = 공이 손을 떠날 때
	Turn,    // 병살: 받자마자 뛰면서 송구
	Jump,    // 뛰어올라 잡기. 기준 시각 = 잡을 때
	Lead,    // 주자 리드: 투수를 보며 옆걸음
};

struct FKbuPawnView
{
	kbu::PlayerId Player;
	FVector2D Pos = FVector2D::ZeroVector;
	bool bVisible = false;
	EKbuAct Act = EKbuAct::None;
	double ActClock = 0.0;                     // 기준 시각으로부터 지난 시간(초), 그 전은 음수
	FVector2D Toward = FVector2D::ZeroVector; // 동작이 향하는 곳 (코어 좌표)
};

struct FKbuView
{
	FKbuPawnView Fielders[9]; // 수비 번호 - 1
	FKbuPawnView Batter;
	FKbuPawnView Runners[3]; // 출발 루 - 1
	FVector Ball = FVector::ZeroVector;
	bool bBall = false;
};

class KBUCORE_API FKbuReplay
{
public:
	// Pack 은 이 객체보다 오래 살아 있어야 한다
	explicit FKbuReplay(const kbu::data::LoadedPack& InPack);

	// bNoMoreForNow: 코어가 사람 입력을 기다리거나 끝나서, 지금 넘긴 것 뒤로는 당분간 이벤트가 없다
	void Append(const std::vector<kbu::match::GameEvent>& NewEvents, const std::vector<kbu::match::PlayScript>& NewScripts,
		bool bNoMoreForNow);
	void Advance(double DeltaSec);

	const FKbuBoard& Board() const { return State; }
	const FKbuView& View() const { return Picture; }
	bool CaughtUp() const { return !Scene.has_value(); } // 받은 것을 모두 보여 줌
	bool GameOver() const { return bGameOver; }
	int32 SceneIndex() const { return Scenes; } // 장면이 바뀔 때마다 1씩 는다
	// 화면에서 공이 홈플레이트에 닿은 뒤 지난 시간(초, 닿기 전은 음수). 타격 타이밍의 기준이다 (docs/20 §3.10)
	double PlateClock() const { return SincePlate; }
	bool Bunting() const { return bBunt; } // 이번 공에 번트를 댄다
	double PitchClock() const { return SinceRelease; } // 투수가 공을 놓은 뒤 시간 (놓기 전은 음수)
	double SwingClock() const { return SinceSwing; }   // 타자가 스윙을 시작한 뒤 시간. 맞는 순간은 0.17초
	std::optional<kbu::match::PitchCall> Call() const { return PitchCalled; } // 마지막으로 보여 준 투구의 판정 (공이 닿기 전에 알 수도 있다)
	uint32 PitchSeq() const { return ShownPitch; } // 마지막으로 보여 준 투구 이벤트 번호
	// 화면용 손가락 자세에만 사용한다. 장면이 끝나기 전에는 ShownEvents에 이번 공이 없다.
	const kbu::match::PitchThrownData* DeliveryForPose() const
	{
		if (Scene && Scene->Kind == EScene::Pitch)
			for (const auto& E : Scene->Events)
				if (E.seq == ShownPitch) return std::get_if<kbu::match::PitchThrownData>(&E.data);
		return nullptr;
	}
	bool PitchInFlight() const { return Scene && Scene->Kind == EScene::Pitch && SceneTime >= Scene->Duration - Scene->Pitch->FlightSec(); }
	std::optional<FVector> PlateSpot() const; // 투구 장면이면 공이 홈플레이트에 닿을 자리 (코어 좌표, 화면용)
	bool PlayRunning() const { return Scene && Scene->Kind == EScene::Play; }
	bool SceneIsCut() const { return Scene && Scene->bCut; } // 이닝 교대: 선수 위치가 한 번에 바뀐다
	// 중계 화면용: 지금 장면
	double SceneClock() const { return SceneTime; }
	bool InningBreak() const { return Scene && (Scene->bCut || Scene->bBreak); } // 이닝이 끝나고 다음 이닝이 시작될 때까지
	bool ShowingResult() const { return Scene && Scene->Kind == EScene::Result; }
	const kbu::match::PlayScript* Play() const { return PlayRunning() ? &*Scene->Script : nullptr; }
	double PlayEndSec() const { return PlayRunning() ? Scene->PlayEnd : 0.0; }
	double BallEndSec() const { return PlayRunning() && Scene->Ball ? Scene->Ball->EndSec() : 0.0; }
	const kbu::match::GameStartData& Start() const { return GameInfo; }
	const kbu::match::BoxScore& Today() const { return Boxes.Box(); } // 화면에 나온 데까지의 오늘 기록
	const std::vector<kbu::match::GameEvent>& ShownEvents() const { return Log; } // 화면에 이미 나온 이벤트 (문자 중계·박스스코어용)

	// 화면 상태와 코어 스냅샷이 어긋난 기록 (docs/20 §3.9). 어긋나면 스냅샷으로 맞추고 계속한다
	const TArray<FString>& Mismatches() const { return Errors; }

private:
	enum class EScene : uint8
	{
		Hold,    // 공이 포수·투수에게 있는 사이
		Pitch,   // 투구 동작 + 공
		Result,  // 판정 뒤 공을 투수에게 돌려준다
		Play,    // 연출 자료가 있는 플레이
		Advance, // 볼넷 등 공 없이 진루
	};
	struct FWaypoint
	{
		double T = 0.0;
		FVector2D Pos = FVector2D::ZeroVector;
	};
	struct FRunner
	{
		kbu::PlayerId Player;
		int32 From = 0;
		int32 To = 0;
		bool bOut = false;
		double Start = 0.0;
		double Arrive = 0.0;
		double MaxSpeed = 0.0; // 0 = 제한 없음. 뜬공 아웃 타자는 1루에 닿기 전에 멈춘다
		bool bThrough = false; // 베이스를 밟고 지나쳤다가 돌아온다
		double Lead = 0.0;     // 출발할 때 베이스에서 떨어진 거리
		bool bTagUp = false;   // 베이스로 돌아갔다가 뛴다
		bool bSlide = false;
	};
	struct FAct
	{
		int32 Who = 0; // 수비 0~8, 타자 9, 주자 9 + 출발 루
		EKbuAct Kind = EKbuAct::None;
		double Key = 0.0;
		double Before = 0.0;
		double After = 0.0;
		FVector2D Toward = FVector2D::ZeroVector;
	};
	struct FScene
	{
		EScene Kind = EScene::Hold;
		double Duration = 0.0;
		double PlayEnd = 0.0; // Play: 이 뒤로는 제자리로 돌아간다
		double ReturnSec = 0.0; // Play: 공을 투수에게 돌려주는 시간
		std::vector<kbu::match::GameEvent> Events; // 장면이 끝날 때 점수판에 반영
		std::optional<kbu::match::PitchPath> Pitch;
		std::optional<kbu::match::BallPath> Ball;
		std::optional<kbu::match::PlayScript> Script;
		std::vector<FWaypoint> Routes[9];
		std::vector<FRunner> Runners;
		std::vector<FAct> Acts;
		bool bDive = false; // 타구를 몸을 날려 잡는다
		bool bJump = false; // 뛰어올라 잡는다
		bool bBall = true;
		bool bCut = false;
		bool bBreak = false;
		bool bStay = false; // 바로 뒤에 폭투·포일 장면이 온다: 공을 투수에게 돌려주지 않는다
	};

	bool BuildNext();
	void BuildPlay(FScene& Out, const kbu::match::PlayScript& Script);
	void AddActs(FScene& Out, const kbu::match::PlayScript& Script) const;
	void BuildAdvance(FScene& Out);
	std::size_t CountOutcomes(bool bAfterScript, bool& bComplete) const;
	void TakeOutcomes(FScene& Out, std::size_t Count);
	bool ScriptAnchoredAt(uint32 Seq) const;
	bool LooseBallNext() const; // 다음 투구 전에 폭투·포일 장면이 있다
	void EndScene();
	void Apply(const kbu::match::GameEvent& E);
	void Check(const kbu::match::GameEvent& E);
	void UpdateView(double DeltaSec);
	void UpdateMotion(double DeltaSec);
	void UpdateLeads(double DeltaSec);
	void SetSwing(kbu::match::PitchCall Call);
	double BoxX() const; // 타석의 좌우 위치: 우타자는 3루 쪽
	FVector BallAt(double T) const;
	FVector2D RoutePos(int32 Fielder, double T) const { return Along(Scene->Routes[Fielder], Fielder, T); }
	static FVector2D Along(const std::vector<FWaypoint>& Route, int32 Fielder, double T);
	static FVector2D RunnerPos(const FRunner& R, double T, double BoxX);

	const kbu::data::LoadedPack& Pack;
	std::deque<kbu::match::GameEvent> Events;
	std::deque<kbu::match::PlayScript> Scripts;
	bool bFlushed = false;
	std::optional<kbu::match::BattedBallData> LastBall; // 다음 Play 장면의 타구
	std::optional<FScene> Scene;
	double SceneTime = 0.0;
	int32 Scenes = 0;
	double SincePlate = 1000.0;
	uint32 ShownPitch = 0;
	double SinceRelease = 1000.0;
	double SinceSwing = 1000.0;
	std::optional<kbu::match::PitchCall> PitchCalled;
	bool bSwingKnown = true; // 이번 공에 스윙했는지 안다
	bool bBunt = false;
	double Leads[3] = {};       // 주자가 베이스에서 떨어진 거리
	kbu::PlayerId LeadWho[3];

	FKbuBoard State;
	kbu::match::GameStartData GameInfo;
	std::array<std::array<kbu::PlayerId, 9>, 2> Defense{}; // 팀별 수비 위치
	bool bGameOver = false;
	std::vector<kbu::match::GameEvent> Log;
	kbu::match::BoxScoreBuilder Boxes;
	FKbuView Picture;
	double BackSpeed[9] = {}; // 제자리로 돌아가는 야수의 속도
	TArray<FString> Errors;
};