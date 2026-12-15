// 화면 없이 도는 시험 (docs/20 7-3 완료 조건). 실행: unreal\build.ps1 -Test
#include "KbuFranchise.h"
#include "KbuInput.h"
#include "KbuMatch.h"

#include "HAL/PlatformProcess.h"
#include "Misc/AutomationTest.h"
#include "Misc/Paths.h"

#if WITH_DEV_AUTOMATION_TESTS

using namespace kbu::match;

namespace
{
constexpr EAutomationTestFlags Flags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter;

struct FScriptLog : IPlayScriptSink
{
	std::vector<PlayScript> Scripts;
	void OnPlayScript(const PlayScript& S) override { Scripts.push_back(S); }
};

TSharedPtr<FKbuCoreData> LoadForTest(FAutomationTestBase& Test)
{
	FString Error;
	auto Data = FKbuCoreData::Load(FKbuCoreData::FindPackDirectory(), Error);
	Test.TestTrue(*FString::Printf(TEXT("데이터 팩 %s"), *Error), Data.IsValid());
	return Data;
}

GameSetup MakeSetup(const FKbuCoreData& Data, uint32 G)
{
	const auto Teams = Data.Pack.TopTeams();
	const uint32 N = static_cast<uint32>(Teams.size());
	GameSetup S;
	S.away.team = Teams[G % N];
	S.home.team = Teams[(G + 1 + G / N % (N - 1)) % N];
	S.away.rotationSlot = static_cast<int>(G % 5);
	S.seed = 7300 + G;
	return S;
}

bool PlayGame(FAutomationTestBase& Test, const FKbuCoreData& Data, GameSetup Setup, EventLog& Log, FScriptLog& Scripts)
{
	Setup.script = &Scripts;
	const MatchEngine Engine(Data.Pack, *Data.Rules, *Data.Model, Data.Params);
	return Test.TestTrue(TEXT("경기 진행"), Engine.Play(Setup, &Log).Ok());
}

FString HashText(const std::vector<GameEvent>& Events)
{
	return FString::Printf(TEXT("%016llx"), static_cast<unsigned long long>(EventHash(Events)));
}
} // namespace

// UE 안에서 돌린 경기가 명령줄 도구(kbu game --seed 42)와 같다
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FKbuHashTest, "KBU.Core.SameHashAsCli", Flags)
bool FKbuHashTest::RunTest(const FString&)
{
	const auto Data = LoadForTest(*this);
	if (!Data) { return false; }
	GameSetup Setup;
	Setup.seed = 42;
	Setup.away.team = kbu::TeamId(0);
	Setup.home.team = kbu::TeamId(2);
	EventLog Log;
	FScriptLog Scripts;
	if (!PlayGame(*this, *Data, Setup, Log, Scripts)) { return false; }
	return TestEqual(TEXT("해시"), HashText(Log.events), FString(TEXT("d2b97ea8900d2c63")));
}

// 50경기를 30fps 로 끝까지 재생: 점수·아웃·볼카운트·주자가 코어와 100% 같고 선수·공이 순간 이동하지 않는다
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FKbuReplayTest, "KBU.Replay.FiftyGames", Flags)
bool FKbuReplayTest::RunTest(const FString&)
{
	const auto Data = LoadForTest(*this);
	if (!Data) { return false; }
	constexpr double Dt = 1.0 / 30.0;
	int64 Frames = 0;
	int32 Plays = 0;
	int32 WrongFielder = 0;
	double FastestFielder = 0.0;
	double FastestRunner = 0.0;
	double FastestBall = 0.0;
	double BallJump = 0.0;
	FString BallJumpAt;
	FString FielderAt;
	FString BallAt;
	int64 TooFast = 0;
	for (uint32 G = 0; G < 50; ++G)
	{
		EventLog Log;
		FScriptLog Scripts;
		if (!PlayGame(*this, *Data, MakeSetup(*Data, G), Log, Scripts)) { return false; }
		FKbuReplay Replay(Data->Pack);
		Replay.Append(Log.events, Scripts.Scripts, true);
		Plays += static_cast<int32>(Scripts.Scripts.size());
		Replay.Advance(0.0);
		FKbuView Prev = Replay.View();
		int32 PrevScene = Replay.SceneIndex();
		int32 Guard = 0;
		while (!Replay.CaughtUp() && ++Guard < 1000000)
		{
			Replay.Advance(Dt);
			++Frames;
			const FKbuView& V = Replay.View();
			const bool bCut = Replay.SceneIsCut();
			for (int32 I = 0; I < 9 && !bCut; ++I)
			{
				const double Speed = FVector2D::Distance(V.Fielders[I].Pos, Prev.Fielders[I].Pos) / Dt;
				TooFast += Speed > 1000.0 ? 1 : 0;
				if (Speed > FastestFielder)
				{
					FastestFielder = Speed;
					FielderAt = FString::Printf(TEXT("경기 %u 장면 %d 수비 %d"), G, Replay.SceneIndex(), I + 1);
				}
			}
			for (int32 I = 0; I < 3; ++I)
			{
				if (V.Runners[I].bVisible && Prev.Runners[I].bVisible && V.Runners[I].Player == Prev.Runners[I].Player && PrevScene == Replay.SceneIndex())
				{
					FastestRunner = FMath::Max(FastestRunner, FVector2D::Distance(V.Runners[I].Pos, Prev.Runners[I].Pos) / Dt);
				}
			}
			if (V.bBall && Prev.bBall && !bCut)
			{
				const double Move = FVector::Distance(V.Ball, Prev.Ball);
				if (PrevScene == Replay.SceneIndex())
				{
					if (Move / Dt > FastestBall)
					{
						FastestBall = Move / Dt;
						BallAt = FString::Printf(TEXT("경기 %u 장면 %d"), G, Replay.SceneIndex());
					}
				}
				else if (Move > BallJump)
				{
					BallJump = Move;
					BallJumpAt = FString::Printf(TEXT("경기 %u 장면 %d, %s → %s, 종류 %d%s, 이벤트"), G, Replay.SceneIndex(), *Prev.Ball.ToString(), *V.Ball.ToString(), PrevScene, Replay.PlayRunning() ? TEXT(" 플레이") : TEXT(""));
					const auto& Seen = Replay.ShownEvents();
					for (std::size_t K = Seen.size() > 6 ? Seen.size() - 6 : 0; K < Log.events.size() && K < Seen.size() + 5; ++K)
					{
						BallJumpAt += FString::Printf(TEXT(" %s%d"), K == Seen.size() ? TEXT("| ") : TEXT(""), static_cast<int32>(Log.events[K].type));
					}
				}
			}
			Prev = V;
			PrevScene = Replay.SceneIndex();
		}
		TestTrue(TEXT("끝까지 재생"), Replay.CaughtUp() && Replay.GameOver());
		for (const FString& M : Replay.Mismatches())
		{
			AddError(FString::Printf(TEXT("경기 %u %s"), G, *M));
		}
		const auto& End = std::get<GameEndData>(Log.events.back().data);
		TestEqual(TEXT("원정 점수"), Replay.Board().Score[0], End.scoreAway);
		TestEqual(TEXT("홈 점수"), Replay.Board().Score[1], End.scoreHome);

		// 수비 위치의 선수가 코어와 같다: 연출 자료까지만 넣고 재생해 비교
		FKbuReplay Who(Data->Pack);
		std::size_t E = 0;
		for (const PlayScript& S : Scripts.Scripts)
		{
			std::vector<GameEvent> Part;
			while (E < Log.events.size() && Log.events[E].seq <= S.anchorSeq) { Part.push_back(Log.events[E++]); }
			Who.Append(Part, {}, true);
			for (int32 K = 0; K < 400 && !(K > 0 && Who.CaughtUp()); ++K) { Who.Advance(1.0); }
			Who.Append({}, {S}, true);
			Who.Advance(0.0);
			for (int32 I = 0; I < 9; ++I)
			{
				WrongFielder += Who.View().Fielders[I].Player == S.fielders[I].player ? 0 : 1;
			}
		}
	}
	AddInfo(FString::Printf(TEXT("[KBU] %lld프레임, 플레이 %d, 최고 속도(m/s) 야수 %.1f (%s, 10m/s 초과 %lld프레임) 주자 %.1f 공 %.1f (%s), 장면 사이 공 이동 최대 %.0fcm (%s), 수비수 불일치 %d"),
		Frames, Plays, FastestFielder / 100, *FielderAt, TooFast, FastestRunner / 100, FastestBall / 100, *BallAt, BallJump, *BallJumpAt, WrongFielder));
	TestEqual(TEXT("수비수 불일치"), WrongFielder, 0);
	TestTrue(TEXT("야수 속도"), FastestFielder < 1200.0);
	TestTrue(TEXT("주자 속도"), FastestRunner < 1100.0);
	TestTrue(TEXT("공 속도"), FastestBall < 6000.0);
	return true;
}

// UE 좌표로 바꾼 궤적이 코어 값과 맞는다: 투구 통과 ±1cm, 타구 처리 지점 ±30cm·시간 ±0.05초 (1,000타구 이상)
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FKbuTrajectoryTest, "KBU.Replay.Trajectory", Flags)
bool FKbuTrajectoryTest::RunTest(const FString&)
{
	const auto Data = LoadForTest(*this);
	if (!Data) { return false; }
	int32 Pitches = 0;
	int32 Balls = 0;
	double PitchError = 0.0;
	double BallError = 0.0;
	double TimeError = 0.0;
	for (uint32 G = 0; G < 30; ++G)
	{
		EventLog Log;
		FScriptLog Scripts;
		if (!PlayGame(*this, *Data, MakeSetup(*Data, 100 + G), Log, Scripts)) { return false; }
		for (const GameEvent& E : Log.events)
		{
			if (E.type != EventType::PitchThrown) { continue; }
			const auto& D = std::get<PitchThrownData>(E.data);
			const auto& P = Data->Pack.GetPlayer(D.pitcher);
			const auto Path = PitchPath::Make(D, Data->Pack.pitchTypes[D.pitchType], P, kbu::domain::MakePlayerLook(P, Data->Pack.appearance));
			// UE: +X 중견수, +Y 1루, Z 위
			PitchError = FMath::Max(PitchError, FVector::Distance(KbuToUe(Path.At(Path.FlightSec())), FVector(0.0, D.plateX, D.plateZ)));
			++Pitches;
		}
		const auto& Info = std::get<GameStartData>(Log.events.front().data);
		for (const PlayScript& S : Scripts.Scripts)
		{
			if (S.kind != PlayKind::InPlay || S.bunt || !S.hasFielder) { continue; }
			const auto Path = BallPath::Make(std::get<BattedBallData>(Log.events[S.anchorSeq].data), S, Data->Pack.GetStadium(Info.stadium));
			const ScriptFielder& F = S.fielders[static_cast<int32>(S.fieldedBy) - 1];
			const FVector At = KbuToUe(Path.At(Path.EndSec()));
			BallError = FMath::Max(BallError, FVector2D::Distance(FVector2D(At.X, At.Y), FVector2D(F.toY, F.toX)));
			TimeError = FMath::Max(TimeError, FMath::Abs(Path.EndSec() - S.fieldSec));
			++Balls;
		}
	}
	AddInfo(FString::Printf(TEXT("[KBU] 투구 %d개 최대 오차 %.4fcm, 타구 %d개 최대 오차 %.4fcm, 시간 %.4f초"), Pitches, PitchError, Balls, BallError, TimeError));
	TestTrue(TEXT("1,000타구 이상"), Balls >= 1000);
	TestTrue(TEXT("투구"), PitchError <= 1.0);
	TestTrue(TEXT("타구"), BallError <= 30.0);
	TestTrue(TEXT("시간"), TimeError <= 0.05);
	return true;
}

// 실제 게임처럼 코어 스레드와 함께 돌린다: 사람 차례마다 멈췄다가 AI 추천으로 답해도 같은 경기, 화면도 일치
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FKbuMatchTest, "KBU.Match.StopsForHuman", Flags)
bool FKbuMatchTest::RunTest(const FString&)
{
	const auto Data = LoadForTest(*this);
	if (!Data) { return false; }
	for (uint32 G = 0; G < 5; ++G)
	{
		const GameSetup Setup = MakeSetup(*Data, 200 + G);
		EventLog Plain;
		FScriptLog Scripts;
		if (!PlayGame(*this, *Data, Setup, Plain, Scripts)) { return false; }
		ControlConfig Control;
		Control.batting[kHome] = true;
		Control.pitching[kHome] = true;
		EventLog Log;
		FKbuMatch Match(Data.ToSharedRef());
		FString Error;
		if (!TestTrue(*Error, Match.Start(Setup, Control, Error, &Log))) { return false; }
		int32 Answers = 0;
		int32 Idle = 0;
		while (!Match.Done() && Idle < 20000)
		{
			Match.Tick(1.0 / 30.0);
			const auto Ask = Match.Game().Pending();
			if (Ask && Match.Replay().CaughtUp()) // 앞 장면을 다 보여 준 뒤에 답한다
			{
				Answers += Match.Game().SubmitAi(Ask->seq) ? 1 : 0;
			}
			if (Match.Replay().CaughtUp())
			{
				FPlatformProcess::Sleep(0.0005f);
				++Idle;
			}
		}
		TestTrue(TEXT("끝까지 진행"), Match.Done());
		TestEqual(TEXT("화면 불일치"), Match.Replay().Mismatches().Num(), 0);
		TestTrue(TEXT("사람 차례"), Answers > 100);
		Match.Game().Wait();
		TestEqual(TEXT("해시"), HashText(Log.events), HashText(Plain.events));
	}
	return true;
}

// 사람처럼 단추를 누르는 시험용 선수: 미터는 초록 칸에서, 스윙은 공이 닿는 프레임에
struct FKbuBot
{
	double PressAtMs = 0.0;
	int32 Swings = 0;
	double WorstMs = 0.0;

	void Play(FKbuInput& Input, FKbuMatch& Match)
	{
		const FKbuPrompt P = Input.Prompt();
		if (!P.Options.IsEmpty())
		{
			Input.Press(EKbuButton::Confirm);
		}
		else if (P.bZone && P.bPitching)
		{
			if (Input.Settings.Pitch == EKbuPitchKind::Classic)
			{
				Input.Press(EKbuButton::Slot1);
			}
			else if (P.Ring < 0.0 && P.Meter <= 0.0)
			{
				Input.Press(EKbuButton::Action); // 시작
			}
			else if (P.Ring >= 0.0 ? P.Ring < 6.0 : P.MeterPower >= 0.0 ? P.Meter <= 0.1 : P.Meter >= P.Sweet)
			{
				Input.Press(EKbuButton::Action);
			}
		}
		else if (P.bZone && Match.Replay().PitchSeq() == Match.LastPitch() && Match.Replay().PlateClock() * 1000.0 >= PressAtMs)
		{
			const int32 Before = Input.Submitted(RequestKind::Swing);
			Input.Press(Input.Settings.Bat == EKbuBatKind::Cursor ? EKbuButton::Slot3 : EKbuButton::Action);
			if (Input.Submitted(RequestKind::Swing) > Before)
			{
				++Swings;
				WorstMs = FMath::Max(WorstMs, FMath::Abs(Input.LastTimingMs() - PressAtMs));
			}
		}
	}
};

// 조작 방식 7가지(투구 4, 타격 3)를 모두 3D 재생 시간에 맞춰 입력한다: 타이밍 기준이 화면의 공 도착 프레임이다
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FKbuInputTest, "KBU.Input.AllControls", Flags)
bool FKbuInputTest::RunTest(const FString&)
{
	const auto Data = LoadForTest(*this);
	if (!Data) { return false; }
	for (uint32 G = 0; G < 4; ++G)
	{
		FKbuPlaySettings Settings;
		Settings.Pitch = static_cast<EKbuPitchKind>(G);
		Settings.Bat = static_cast<EKbuBatKind>(G % 3);
		Settings.Slow = G == 1 ? 2.0 : 1.0;
		Settings.LatencyMs = G == 3 ? 60.0 : 0.0;
		ControlConfig Control;
		Control.pitching = Control.batting = Control.tactics = Control.running = {true, true};
		Control.pace = true;
		const TSharedRef<FKbuMatch> Match = MakeShared<FKbuMatch>(Data.ToSharedRef());
		FString Error;
		if (!TestTrue(*Error, Match->Start(MakeSetup(*Data, 300 + G), Control, Error))) { return false; }
		FKbuInput Input(Match, Settings);
		FKbuBot Bot;
		constexpr double Dt = 1.0 / 60.0;
		int32 Idle = 0;
		while (!Match->Done() && Idle < 40000)
		{
			const bool bHurry = !Input.Prompt().bZone; // 사람 차례가 아니면 빨리 넘긴다
			const double Step = bHurry ? 0.25 : Dt;
			Match->Tick(Step * Input.TimeScale());
			Input.Tick(Dt);
			Bot.Play(Input, *Match);
			if (Match->Replay().CaughtUp() && Input.Prompt().Title.IsEmpty())
			{
				FPlatformProcess::Sleep(0.0002f);
				++Idle;
			}
		}
		TestTrue(TEXT("끝까지 진행"), Match->Done());
		TestEqual(TEXT("화면 불일치"), Match->Replay().Mismatches().Num(), 0);
		double Meter = 0.0;
		int32 Pitches = 0;
		int32 Cursors = 0;
		for (const InputRecord& R : Match->Game().Inputs())
		{
			Meter += R.kind == RequestKind::Pitch ? R.pitch.input.meterQuality : 0.0;
			Pitches += R.kind == RequestKind::Pitch ? 1 : 0;
			Cursors += R.kind == RequestKind::Swing && R.swing.input.hasCursor ? 1 : 0;
		}
		AddInfo(FString::Printf(TEXT("[KBU] 투구 방식 %d 타격 방식 %d: 투구 %d개 평균 품질 %.2f, 스윙 %d번 타이밍 오차 최대 %.1fms"), G, G % 3,
			Pitches, Meter / FMath::Max(Pitches, 1), Bot.Swings, Bot.WorstMs));
		TestTrue(TEXT("투구 입력"), Pitches > 100 && Meter / FMath::Max(Pitches, 1) > 0.7);
		TestTrue(TEXT("스윙 입력"), Bot.Swings > 50);
		// 누른 프레임과 기준 시각의 차이는 한 프레임 + 지연 보정을 넘지 않는다
		TestTrue(TEXT("타이밍"), Bot.WorstMs <= Dt * 1000.0 + Settings.LatencyMs + 1.0);
		TestEqual(TEXT("커서"), Cursors > 0, Settings.Bat != EKbuBatKind::Timing);
	}
	return true;
}

// 시즌 진행: 우리 경기를 화면으로 보며 AI 대로 진행해도 화면 없이 진행한 것과 같다. 저장·불러오기·이어서 진행도 같다
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FKbuFranchiseTest, "KBU.Franchise.LiveSeason", Flags)
bool FKbuFranchiseTest::RunTest(const FString&)
{
	const auto Data = LoadForTest(*this);
	if (!Data) { return false; }
	const kbu::TeamId Team = Data->Pack.TopTeams()[7];
	const FString Dir = FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir() / TEXT("Tests"));
	int32 Shown = 0;
	auto Play = [this, &Shown](FKbuFranchise& F, int32 Games)
	{
		for (int32 I = 0; I < Games; ++I)
		{
			TestTrue(TEXT("진행 시작"), F.Advance(EKbuAdvance::NextGame));
			TSharedPtr<FKbuMatch> Match;
			for (int32 Guard = 0; F.Advancing() && Guard < 600000; ++Guard)
			{
				if (!Match)
				{
					Match = F.TakeLiveMatch();
					if (!Match)
					{
						FPlatformProcess::Sleep(0.0005f);
						continue;
					}
				}
				Match->Tick(0.5);
				if (const auto Ask = Match->Game().Pending(); Ask && Match->Replay().CaughtUp())
				{
					Match->Game().SubmitAi(Ask->seq);
				}
				if (Match->Done())
				{
					TestEqual(TEXT("화면 불일치"), Match->Replay().Mismatches().Num(), 0);
					++Shown;
					Match.Reset();
					F.FinishLiveMatch();
				}
			}
			TestFalse(TEXT("진행 끝"), F.Advancing());
		}
	};
	FString Error;
	const auto Screen = FKbuFranchise::Create(Data.ToSharedRef(), Team, 2026, Dir / TEXT("live.kbu"), Error);
	const auto Plain = FKbuFranchise::Create(Data.ToSharedRef(), Team, 2026, Dir / TEXT("plain.kbu"), Error);
	if (!TestTrue(*Error, Screen.IsValid() && Plain.IsValid())) { return false; }
	Plain->Live = EKbuLive::Auto;
	Play(*Screen, 3);
	Play(*Plain, 5);
	TestTrue(TEXT("우리 경기가 화면에 나옴"), Shown >= 3);
	const auto Again = FKbuFranchise::Open(Data.ToSharedRef(), Screen->SaveFile(), Error); // 자동 저장에서 이어서
	if (!TestTrue(*Error, Again.IsValid())) { return false; }
	TestEqual(TEXT("구단"), Again->Team().value, Team.value);
	Again->Live = EKbuLive::Watch;
	Play(*Again, 2);
	const auto& A = Again->World().State();
	const auto& B = Plain->World().State();
	TestEqual(TEXT("날짜"), KbuToFString(A.date.ToString()), KbuToFString(B.date.ToString()));
	TestEqual(TEXT("경기 수"), static_cast<int32>(A.games.size()), static_cast<int32>(B.games.size()));
	TestTrue(TEXT("세계 해시"), A.hash == B.hash); // 모든 경기의 이벤트가 같다
	auto ByGame = [](const auto& Games)
	{
		std::map<uint32, uint64> Out;
		for (const auto& G : Games)
		{
			Out[G.id.value] = G.eventHash;
		}
		return Out;
	};
	const auto X = ByGame(A.games);
	const auto Y = ByGame(B.games);
	int32 Differ = 0;
	for (const auto& [Id, Hash] : X)
	{
		const auto It = Y.find(Id);
		Differ += It == Y.end() || It->second != Hash ? 1 : 0;
	}
	TestEqual(TEXT("해시가 다른 경기"), Differ, 0);	AddInfo(FString::Printf(TEXT("[KBU] %s 까지 %d경기 (화면으로 %d경기)"), *KbuToFString(A.date.ToString()), static_cast<int32>(A.games.size()), Shown));

	// 경기 화면 도중에 닫아도 멈추지 않는다
	TestTrue(TEXT("진행 시작"), Again->Advance(EKbuAdvance::Week));
	FPlatformProcess::Sleep(0.5f);
	return true;
}

#endif
