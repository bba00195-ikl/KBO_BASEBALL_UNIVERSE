// 화면 없이 도는 시험 (docs/20 7-3 완료 조건). 실행: unreal\build.ps1 -Test
#include "KbuMatch.h"

#include "HAL/PlatformProcess.h"
#include "Misc/AutomationTest.h"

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
					BallJumpAt = FString::Printf(TEXT("경기 %u 장면 %d"), G, Replay.SceneIndex());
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

#endif