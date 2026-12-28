// 화면 없이 도는 시험 (docs/20 7-3 완료 조건). 실행: unreal\build.ps1 -Test
#include "KbuFranchise.h"
#include "KbuInput.h"
#include "KbuPractice.h"
#include "KbuMatch.h"
#include "KbuOdds.h"
#include "KbuResolution.h"

#include "HAL/PlatformProcess.h"
#include "Misc/AutomationTest.h"
#include "Misc/FileHelper.h"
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
	// 기준값: 2026-12-24 구종 17가지·9개 구단 ChatGPT 구종·사이드·언더 싱커 반영 후 (kbu game --seed 42 --away 0 --home 2)
	return TestEqual(TEXT("해시"), HashText(Log.events), FString(TEXT("bce2a3ddcbea692c")));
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

// 지난 경기 다시 보기: 이벤트만으로 열어도 기록과 하이라이트가 같고, 하이라이트가 어긋남 없이 끝까지 재생된다
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FKbuPastTest, "KBU.Replay.PastGame", Flags)
bool FKbuPastTest::RunTest(const FString&)
{
	const auto Data = LoadForTest(*this);
	if (!Data) { return false; }
	int32 Moments = 0;
	for (uint32 G = 0; G < 12; ++G)
	{
		EventLog Log;
		FScriptLog Scripts;
		if (!PlayGame(*this, *Data, MakeSetup(*Data, 900 + G), Log, Scripts)) { return false; }
		FKbuMatch Past(Data.ToSharedRef());
		FString Error;
		TestTrue(TEXT("열기"), Past.Open(Log.events, 5, Error) && Past.Done());
		TestEqual(TEXT("이벤트 수"), static_cast<int32>(Past.Replay().ShownEvents().size()), static_cast<int32>(Log.events.size()));
		const auto& End = std::get<GameEndData>(Log.events.back().data);
		TestEqual(TEXT("원정 점수"), Past.Replay().Board().Score[0], End.scoreAway);
		TestEqual(TEXT("홈 점수"), Past.Replay().Board().Score[1], End.scoreHome);
		for (const FString& M : Past.Replay().Mismatches()) { AddError(FString::Printf(TEXT("경기 %u %s"), G, *M)); }
		for (const FKbuHighlight& H : Past.Highlights())
		{
			++Moments;
			const auto Clip = Past.MakeClip(H.PitchSeq);
			if (!TestTrue(*(TEXT("다시보기 ") + H.Label), Clip.IsValid())) { continue; }
			for (int32 I = 0; I < 100000 && !Clip->CaughtUp(); ++I) { Clip->Advance(1.0 / 30.0); }
			TestTrue(TEXT("끝까지"), Clip->CaughtUp() && Clip->Mismatches().IsEmpty());
		}
	}
	TestTrue(TEXT("하이라이트가 있다"), Moments > 20);
	AddInfo(FString::Printf(TEXT("[KBU] 지난 경기 12개, 하이라이트 %d개"), Moments));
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

// 슬라이딩·태그·다이빙·송구 동작이 나오는 시각과 자리
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FKbuActTest, "KBU.Replay.Acts", Flags)
bool FKbuActTest::RunTest(const FString&)
{
	const auto Data = LoadForTest(*this);
	if (!Data) { return false; }
	int32 Count[9] = {};
	int32 Backs = 0; // 견제에 몸을 날려 돌아간 주자
	double TagGap = 0.0;
	double SlideGap = 0.0;
	double DiveGap = 0.0;
	double ThrowGap = 0.0;
	constexpr double Dt = 1.0 / 60.0;
	for (uint32 G = 0; G < 40; ++G)
	{
		EventLog Log;
		FScriptLog Scripts;
		if (!PlayGame(*this, *Data, MakeSetup(*Data, 3000 + G), Log, Scripts)) { return false; }
		FKbuReplay Replay(Data->Pack);
		Replay.Append(Log.events, Scripts.Scripts, true);
		for (int32 Guard = 0; Guard < 2000000 && !(Guard > 0 && Replay.CaughtUp()); ++Guard)
		{
			Replay.Advance(Dt);
			const FKbuView& V = Replay.View();
			const FVector2D Ball(V.Ball.X, V.Ball.Y);
			for (int32 I = 0; I < 13; ++I)
			{
				const FKbuPawnView& P = I < 9 ? V.Fielders[I] : I == 9 ? V.Batter : V.Runners[I - 10];
				if (P.Act == EKbuAct::None || P.Act == EKbuAct::Lead || P.ActClock < 0.0 || P.ActClock >= Dt) { continue; } // 기준 시각의 프레임만
				if (P.Act == EKbuAct::Dive && I >= 9) { ++Backs; continue; }
				++Count[static_cast<int32>(P.Act)];
				switch (P.Act)
				{
				case EKbuAct::Tag:
				{
					double Near = 1e9;
					for (int32 K = 9; K < 13; ++K)
					{
						const FKbuPawnView& R = K == 9 ? V.Batter : V.Runners[K - 10];
						Near = R.bVisible ? FMath::Min(Near, FVector2D::Distance(R.Pos, P.Pos)) : Near;
					}
					TagGap = FMath::Max(TagGap, Near);
					break;
				}
				case EKbuAct::Slide:
				{
					double Near = 1e9;
					for (int32 B = 0; B < 4; ++B)
					{
						const auto Base = BasePoint(B);
						Near = FMath::Min(Near, FVector2D::Distance(P.Pos, FVector2D(Base.x, Base.y)));
					}
					SlideGap = FMath::Max(SlideGap, Near);
					break;
				}
				case EKbuAct::Dive: DiveGap = FMath::Max(DiveGap, FVector2D::Distance(P.Pos, Ball)); break;
				case EKbuAct::Throw:
				case EKbuAct::Turn: ThrowGap = FMath::Max(ThrowGap, FVector2D::Distance(P.Pos, Ball)); break;
				default: break;
				}
			}
		}
	}
	AddInfo(FString::Printf(TEXT("[KBU] 40경기 동작: 슬라이딩 %d (베이스와 %.0fcm), 다이빙 %d (공과 %.0fcm), 태그 %d (주자와 %.0fcm), 뻗어 받기 %d, 송구 %d, 병살 송구 %d (공과 %.0fcm), 점프 %d, 견제 귀루 %d"),
		Count[1], SlideGap, Count[2], DiveGap, Count[3], TagGap, Count[4], Count[5], Count[6], ThrowGap, Count[7], Backs));
	for (int32 I = 1; I < 8; ++I) { TestTrue(TEXT("모든 동작이 나온다"), Count[I] > 0); }
	TestTrue(TEXT("슬라이딩은 베이스에서"), SlideGap < 20.0);
	TestTrue(TEXT("다이빙은 공에서"), DiveGap < 70.0);
	TestTrue(TEXT("태그는 주자 옆에서"), TagGap < 130.0);
	TestTrue(TEXT("송구는 공에서"), ThrowGap < 80.0);
	return true;
}

// 선수끼리 몸이 겹치는 일이 드물다. 태그는 닿는 것이 맞으므로 뺀다
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FKbuOverlapTest, "KBU.Replay.Overlap", Flags)
bool FKbuOverlapTest::RunTest(const FString&)
{
	const auto Data = LoadForTest(*this);
	if (!Data) { return false; }
	constexpr double Dt = 1.0 / 30.0;
	constexpr int32 Games = 40;
	TMap<FString, int32> Where;
	int32 Total = 0;
	for (uint32 G = 0; G < Games; ++G)
	{
		EventLog Log;
		FScriptLog Scripts;
		if (!PlayGame(*this, *Data, MakeSetup(*Data, 5000 + G), Log, Scripts)) { return false; }
		FKbuReplay Replay(Data->Pack);
		Replay.Append(Log.events, Scripts.Scripts, true);
		double Close[13][13] = {};
		for (int32 Guard = 0; Guard < 2000000 && !(Guard > 0 && Replay.CaughtUp()); ++Guard)
		{
			Replay.Advance(Dt);
			const FKbuView& V = Replay.View();
			auto Get = [&V](int32 I) -> const FKbuPawnView& { return I < 9 ? V.Fielders[I] : I == 9 ? V.Batter : V.Runners[I - 10]; };
			for (int32 A = 0; A < 13; ++A)
			{
				for (int32 B = A + 1; B < 13; ++B)
				{
					const FKbuPawnView& P = Get(A);
					const FKbuPawnView& Q = Get(B);
					const bool bNear = P.bVisible && Q.bVisible && !Replay.SceneIsCut() && P.Act != EKbuAct::Tag && Q.Act != EKbuAct::Tag && FVector2D::Distance(P.Pos, Q.Pos) < 40.0;
					const double Was = Close[A][B];
					Close[A][B] = bNear ? Was + Dt : 0.0;
					if (Was < 0.2 && Close[A][B] >= 0.2) // 스쳐 지나가는 것은 괜찮다
					{
						++Total;
						const auto* S = Replay.Play();
						++Where.FindOrAdd(FString::Printf(TEXT("%d-%d %s"), A + 1, B + 1, S ? *FString::Printf(TEXT("플레이%d%s"), static_cast<int32>(S->kind), Replay.SceneClock() > Replay.PlayEndSec() ? TEXT(" 뒤") : TEXT("")) : TEXT("사이")));
					}
				}
			}
		}
	}
	Where.ValueSort([](int32 A, int32 B) { return A > B; });
	FString Text;
	int32 N = 0;
	for (const auto& W : Where)
	{
		if (++N > 12) { break; }
		Text += FString::Printf(TEXT(" [%s: %d]"), *W.Key, W.Value);
	}
	AddInfo(FString::Printf(TEXT("[KBU] %d경기 겹침 %d회 (경기당 %.1f)%s"), Games, Total, static_cast<double>(Total) / Games, *Text));
	TestTrue(TEXT("겹침은 경기당 1회 미만"), Total < Games);
	return true;
}

// 화면에 나오는 공으로 본 1만 타구: 홈런은 모두 담장 위를 넘고, 나머지는 하나도 넘지 않으며, 잡은 야수에게 공이 간다 (20 §5 7-6)
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FKbuTenThousandTest, "KBU.Replay.TenThousandBalls", Flags)
bool FKbuTenThousandTest::RunTest(const FString&)
{
	const auto Data = LoadForTest(*this);
	if (!Data) { return false; }
	int32 Balls = 0;
	int32 Homers = 0;
	int32 LowHomers = 0;
	int32 NoCross = 0;
	int32 Leaks = 0;
	int32 Mismatch = 0;
	double WorstPick = 0.0;
	double LowestOver = 1e9;
	FString Where;
	for (uint32 G = 0; G < 215; ++G)
	{
		EventLog Log;
		FScriptLog Scripts;
		if (!PlayGame(*this, *Data, MakeSetup(*Data, 1000 + G), Log, Scripts)) { return false; }
		FKbuReplay Replay(Data->Pack);
		Replay.Append(Log.events, Scripts.Scripts, true);
		const auto& Park = Data->Pack.GetStadium(std::get<GameStartData>(Log.events.front().data).stadium);
		// 홈에서 공까지의 방향에 있는 담장까지 남은 거리 (음수 = 넘어갔다)
		auto Inside = [&Park](const FVector& P) { return StatisticalModel::FenceDistanceCm(Park, FMath::RadiansToDegrees(FMath::Atan2(P.X, P.Y))) - FVector2D(P.X, P.Y).Size(); };
		int32 Play = -1;
		int32 Scene = -1;
		bool bCrossed = false;
		double Clock = 0.0;
		double Pick = 1e9;
		FVector Prev = FVector::ZeroVector;
		const PlayScript* S = nullptr;
		auto Finish = [&]
		{
			if (S == nullptr) { return; }
			if (S->homeRun) { NoCross += bCrossed ? 0 : 1; }
			else if (S->hasFielder) { WorstPick = FMath::Max(WorstPick, Pick); }
			S = nullptr;
		};
		constexpr double Dt = 1.0 / 60.0;
		for (int32 Guard = 0; Guard < 2000000 && !(Guard > 0 && Replay.CaughtUp()); ++Guard)
		{
			Replay.Advance(Dt);
			const FKbuView& V = Replay.View();
			if (Replay.SceneIndex() != Scene)
			{
				Finish();
				Scene = Replay.SceneIndex();
				if (Replay.PlayRunning())
				{
					const PlayScript& Next = Scripts.Scripts[++Play];
					if (Next.kind == PlayKind::InPlay && !Next.bunt)
					{
						S = &Next;
						++Balls;
						Homers += Next.homeRun ? 1 : 0;
						bCrossed = false;
						Clock = 0.0;
						Pick = 1e9;
						Prev = FVector(0.0, 0.0, 90.0);
					}
				}
			}
			if (S == nullptr) { continue; }
			Clock += Dt;
			if (V.bBall && !bCrossed && Inside(V.Ball) < -1.0 && V.Ball.Y > 0.0 && FMath::Abs(V.Ball.X) <= V.Ball.Y * 1.001)
			{
				bCrossed = true;
				if (!S->homeRun)
				{
					++Leaks;
					Where = FString::Printf(TEXT("경기 %u 플레이 %d"), G, Play);
				}
				else
				{
					const double A = Inside(Prev);
					const double B = Inside(V.Ball);
					const double Z = FMath::Lerp(Prev.Z, V.Ball.Z, FMath::Clamp(A / FMath::Max(A - B, 0.01), 0.0, 1.0));
					const double Over = Z - StatisticalModel::FenceHeightCm(Park, FMath::RadiansToDegrees(FMath::Atan2(V.Ball.X, V.Ball.Y)));
					LowestOver = FMath::Min(LowestOver, Over);
					LowHomers += Over < -5.0 ? 1 : 0; // 한 프레임 보간 오차
				}
			}
			if (S->hasFielder && !S->homeRun && FMath::Abs(Clock - S->fieldSec) < 0.05)
			{
				const auto& F = S->fielders[static_cast<int32>(S->fieldedBy) - 1];
				Pick = FMath::Min(Pick, FVector2D::Distance(FVector2D(V.Ball.X, V.Ball.Y), FVector2D(F.toX, F.toY)));
			}
			Prev = V.Ball;
		}
		Finish();
		Mismatch += Replay.Mismatches().Num();
	}
	AddInfo(FString::Printf(TEXT("[KBU] 화면의 타구 %d개, 홈런 %d개 (담장 위로 가장 낮은 것 %.0fcm, 낮게 넘음 %d, 안 넘음 %d), 홈런이 아닌데 넘음 %d %s, 처리 지점 최대 오차 %.0fcm, 어긋남 %d"),
		Balls, Homers, LowestOver, LowHomers, NoCross, Leaks, *Where, WorstPick, Mismatch));
	TestTrue(TEXT("1만 타구"), Balls >= 10000);
	TestEqual(TEXT("담장을 낮게 넘은 홈런"), LowHomers, 0);
	TestEqual(TEXT("담장을 안 넘은 홈런"), NoCross, 0);
	TestEqual(TEXT("홈런이 아닌데 담장을 넘은 공"), Leaks, 0);
	TestEqual(TEXT("어긋남"), Mismatch, 0);
	TestTrue(TEXT("처리 지점 30cm"), WorstPick <= 30.0 + 60.0); // 60cm: 화면 한 프레임 사이에 공이 가는 거리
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
		const double Until = FPlatformTime::Seconds() + 300.0; // 반복 횟수로 끊으면 컴퓨터가 바쁠 때 먼저 포기한다
		while (!Match.Done() && FPlatformTime::Seconds() < Until)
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
	// 한 번에 흘릴 시간. 사람 차례가 아니면 빨리 넘긴다.
	// 공이 날아가는 중인데 코어가 아직 타격 요청을 내놓지 않았으면 시간을 세운다: 컴퓨터가 바쁠 때 0.25초를 건너뛰면 칠 순간을 놓친다
	static double Step(FKbuInput& Input, FKbuMatch& Match, double Dt)
	{
		if (Input.Prompt().bZone)
		{
			return Dt;
		}
		const FKbuReplay& Replay = Match.Replay();
		if (Replay.PitchSeq() != 0 && Replay.PitchSeq() == Match.LastPitch() && Replay.PlateClock() < 0.0 && !Match.Game().Finished())
		{
			const auto Pending = Match.Game().Pending();
			if (!Pending || Pending->kind == RequestKind::Swing)
			{
				FPlatformProcess::Sleep(0.0002f);
				return 0.0;
			}
		}
		return 0.25;
	}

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
				Input.Press(FKbuInput::PitchButton(0));
			}
			else if (Input.Settings.Pitch == EKbuPitchKind::Pinpoint)
			{
				if (Input.Pinpoint().Phase() == EKbuPin::Off)
				{
					Input.Press(EKbuButton::Action); // 사인대로
				}
				Input.SetStick(Input.Pinpoint().Guide(1.0 / 60.0), true);
			}
			else if (P.Meter <= 0.0)
			{
				Input.Press(EKbuButton::Action); // 시작
			}
			else if (P.MeterPower >= 0.0 ? P.Meter <= 0.1 : P.Meter >= P.Sweet)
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
		const double Until = FPlatformTime::Seconds() + 300.0; // 반복 횟수로 끊으면 컴퓨터가 바쁠 때 먼저 포기한다
		while (!Match->Done() && FPlatformTime::Seconds() < Until)
		{
			const double Step = FKbuBot::Step(Input, *Match, Dt);
			Match->Tick(Step * Input.TimeScale());
			Input.Tick(Dt);
			Bot.Play(Input, *Match);
			if (Match->Replay().CaughtUp() && Input.Prompt().Title.IsEmpty())
			{
				FPlatformProcess::Sleep(0.0002f);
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

// 승부처의 크기와 승리 확률
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FKbuOddsTest, "KBU.Clutch.Odds", Flags)
bool FKbuOddsTest::RunTest(const FString&)
{
	auto At = [](int32 Inning, Half H, int32 Outs, int32 Away, int32 Home, int32 Bases)
	{
		GameState S;
		S.inning = Inning;
		S.half = H;
		S.outs = Outs;
		S.teams[kAway].runs = Away;
		S.teams[kHome].runs = Home;
		for (int32 B = 0; B < 3; ++B)
		{
			if (Bases & (1 << B))
			{
				S.bases[B].emplace();
			}
		}
		return S;
	};
	auto Win = [](const GameState& S, int32 Team) { return KbuWinOdds(S, Team, 9, 12).Win; };
	TestTrue(TEXT("한 이닝 평균 점수"), KbuRunsToCome(0, 0) > 0.35 && KbuRunsToCome(0, 0) < 0.75);
	TestTrue(TEXT("만루가 더 크다"), KbuRunsToCome(7, 0) > KbuRunsToCome(1, 0) && KbuRunsToCome(1, 0) > KbuRunsToCome(1, 2));
	const GameState Start = At(1, Half::Top, 0, 0, 0, 0);
	TestTrue(TEXT("시작은 반반"), FMath::Abs(Win(Start, kHome) - Win(Start, kAway)) < 0.12);
	for (const GameState& S : {Start, At(5, Half::Bottom, 1, 3, 4, 3), At(9, Half::Bottom, 2, 4, 4, 4), At(12, Half::Top, 0, 2, 2, 0)})
	{
		const FKbuOdds A = KbuWinOdds(S, kAway, 9, 12);
		const FKbuOdds H = KbuWinOdds(S, kHome, 9, 12);
		TestTrue(TEXT("합은 1"), FMath::Abs(A.Win + H.Win + A.Tie - 1.0) < 1e-6 && FMath::Abs(A.Tie - H.Tie) < 1e-9);
	}
	TestTrue(TEXT("앞설수록 높다"), Win(At(7, Half::Top, 0, 1, 3, 0), kHome) > Win(At(7, Half::Top, 0, 1, 2, 0), kHome));
	TestTrue(TEXT("9회말 5점 차"), Win(At(9, Half::Bottom, 2, 6, 1, 0), kAway) > 0.98);
	TestTrue(TEXT("끝내기 기회"), Win(At(9, Half::Bottom, 0, 4, 4, 7), kHome) > 0.85);
	TestEqual(TEXT("아님"), KbuClutchLevel(At(3, Half::Top, 0, 0, 0, 1)), 0);
	TestEqual(TEXT("접전"), KbuClutchLevel(At(8, Half::Top, 0, 2, 3, 0)), 1);
	TestEqual(TEXT("득점권"), KbuClutchLevel(At(3, Half::Top, 0, 0, 0, 2)), 2);
	TestEqual(TEXT("만루"), KbuClutchLevel(At(3, Half::Top, 0, 0, 0, 7)), 3);
	return true;
}

// 승부처에서 경기가 그 자리에 멈추고, 거기서 고른 투수·대타가 바로 그 타석에 나온다
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FKbuGateTest, "KBU.Clutch.HoldAndSwap", Flags)
bool FKbuGateTest::RunTest(const FString&)
{
	using namespace kbu::domain;
	const auto Data = LoadForTest(*this);
	if (!Data) { return false; }
	ControlConfig Control;
	Control.tactics[kHome] = true;
	Control.pace = true;
	const TSharedRef<FKbuMatch> Match = MakeShared<FKbuMatch>(Data.ToSharedRef());
	FString Error;
	const GameSetup Setup = MakeSetup(*Data, 411);
	if (!TestTrue(*Error, Match->Start(Setup, Control, Error))) { return false; }
	FKbuInput Input(Match, FKbuPlaySettings());
	uint32 Held = 0;
	int32 Wait = 0;
	std::size_t Before = 0;
	int32 Holds = 0;
	int32 Swaps[2] = {0, 0};
	int32 Moved = 0;
	kbu::PlayerId Want[2];
	int32 Right = 0;
	Input.Gate = [&](const DecisionRequest& R)
	{
		const GameState& S = R.state;
		if (KbuClutchLevel(S) == 0)
		{
			return false;
		}
		if (Held != R.seq)
		{
			Held = R.seq;
			Wait = 10;
			++Holds;
			Before = Match->Replay().ShownEvents().size();
		}
		if (Wait-- > 0)
		{
			Moved += Match->Replay().ShownEvents().size() != Before ? 1 : 0;
			return true;
		}
		const bool bArm = S.BattingTeam() != kHome;
		const int32 Mine = S.currentAppearance[kHome];
		if (Swaps[bArm ? 0 : 1] == 0 && !(bArm && S.appearances[Mine].battersFaced == 0))
		{
			for (const kbu::PlayerId Id : Data->Pack.GetTeam(Setup.home.team).roster)
			{
				const TeamState& T = S.teams[kHome];
				if (Data->Pack.GetPlayer(Id).role == (bArm ? RegisteredRole::Pitcher : RegisteredRole::Fielder) && !T.IsInGame(Id) && !T.IsRemoved(Id) && T.pitcher != Id)
				{
					TacticOrder O;
					O.kind = bArm ? OrderKind::ChangePitcher : OrderKind::PinchHit;
					O.team = kHome;
					O.player = Id;
					Match->Game().QueueOrder(O);
					Want[bArm ? 0 : 1] = Id;
					++Swaps[bArm ? 0 : 1];
					break;
				}
			}
		}
		return false;
	};
	const double Until = FPlatformTime::Seconds() + 300.0;
	std::size_t Seen = 0;
	bool bCheck[2] = {true, true};
	while (!Match->Done() && FPlatformTime::Seconds() < Until)
	{
		Match->Tick(0.25);
		Input.Tick(1.0 / 60.0);
		if (!Input.Prompt().Options.IsEmpty())
		{
			Input.Press(EKbuButton::Confirm);
		}
		const auto& Log = Match->Replay().ShownEvents();
		for (; Seen < Log.size(); ++Seen)
		{
			if (Log[Seen].type != EventType::Substitution)
			{
				continue;
			}
			const auto& D = std::get<SubstitutionData>(Log[Seen].data);
			for (int32 I = 0; I < 2; ++I)
			{
				if (bCheck[I] && Swaps[I] > 0 && D.team == kHome && D.in == Want[I])
				{
					bCheck[I] = false;
					++Right;
				}
			}
		}
		if (Match->Replay().CaughtUp())
		{
			FPlatformProcess::Sleep(0.0002f);
		}
	}
	TestTrue(TEXT("끝까지 진행"), Match->Done());
	TestEqual(TEXT("화면 불일치"), Match->Replay().Mismatches().Num(), 0);
	TestTrue(TEXT("승부처가 있었다"), Holds > 0);
	TestEqual(TEXT("멈춘 동안 진행된 일"), Moved, 0);
	TestTrue(TEXT("교체를 지시했다"), Swaps[0] + Swaps[1] > 0);
	TestEqual(TEXT("지시한 선수가 나왔다"), Right, Swaps[0] + Swaps[1]);
	AddInfo(FString::Printf(TEXT("[KBU] 승부처 %d번, 투수 교체 %d 대타 %d"), Holds, Swaps[0], Swaps[1]));
	return true;
}
// 연습 모드: 고른 선수가 바로 나오고, 1회초(타자 한 명이면 한 타석)만 치른다
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FKbuPracticeTest, "KBU.Input.Practice", Flags)
bool FKbuPracticeTest::RunTest(const FString&)
{
	const auto Data = LoadForTest(*this);
	if (!Data) { return false; }
	const auto Teams = Data->Pack.TopTeams();
	for (int32 Case = 0; Case < 3; ++Case)
	{
		FKbuPractice Plan;
		Plan.bBatting = Case > 0;
		Plan.Mine = Teams[Case];
		Plan.Rival = Teams[Case + 1];
		// 선발이 아닌 투수와 벤치 선수도 고를 수 있어야 한다
		const auto& Mine = Data->Pack.GetTeam(Plan.Mine).roster;
		const auto& Theirs = Data->Pack.GetTeam(Plan.Rival).roster;
		auto Pitches = [&](kbu::PlayerId Id) { return Data->Pack.GetPlayer(Id).CanPitch(); };
		const auto Arm = std::find_if(Mine.rbegin(), Mine.rend(), Pitches);
		const auto Bat = std::find_if(Mine.rbegin(), Mine.rend(), [&](kbu::PlayerId Id) { return Data->Pack.GetPlayer(Id).role != kbu::domain::RegisteredRole::Pitcher; });
		const auto Foe = std::find_if(Theirs.rbegin(), Theirs.rend(), Pitches);
		Plan.Who = Case == 0 ? *Arm : Case == 1 ? *Bat : kbu::PlayerId();
		Plan.Against = Case == 1 ? *Foe : kbu::PlayerId();
		for (uint64 Seed = 1; Seed <= 5; ++Seed)
		{
			const TSharedRef<FKbuMatch> Match = MakeShared<FKbuMatch>(Data.ToSharedRef());
			FString Error;
			if (!TestTrue(*Error, Match->Start(Plan.Setup(*Data, Seed), Plan.Control(), Error))) { return false; }
			FKbuInput Input(Match, FKbuPlaySettings());
			FKbuBot Bot;
			bool bFirst = true;
			const double Until = FPlatformTime::Seconds() + 120.0;
			while (!Plan.Over(*Match) && FPlatformTime::Seconds() < Until)
			{
				Match->Tick(FKbuBot::Step(Input, *Match, 1.0 / 60.0));
				Input.Tick(1.0 / 60.0);
				Bot.Play(Input, *Match);
				const FKbuBoard& B = Match->Replay().Board();
				if (bFirst && Input.Prompt().bZone)
				{
					bFirst = false;
					TestTrue(TEXT("고른 선수"), !Plan.Who.IsValid() || (Case == 0 ? B.Pitcher : B.Batter) == Plan.Who);
					TestTrue(TEXT("고른 상대 투수"), !Plan.Against.IsValid() || B.Pitcher == Plan.Against);
				}
				if (Match->Replay().CaughtUp() && Input.Prompt().Title.IsEmpty())
				{
					FPlatformProcess::Sleep(0.0002f);
				}
			}
			const FKbuPracticeScore S = Plan.Count(*Match);
			// 첫 공이 몸에 맞으면 칠 기회 없이 타석이 끝난다. 그때는 고른 타자가 그 타석에 나왔는지만 본다
			const bool bHitFirst = bFirst && S.Pitches == 1 && S.Walks == 1 && std::any_of(Match->Replay().ShownEvents().begin(), Match->Replay().ShownEvents().end(),
				[&Plan](const GameEvent& E) { return E.type == EventType::PlateAppearanceEnd && std::get<PlateAppearanceEndData>(E.data).batter == Plan.Who; });
			TestTrue(TEXT("묶음이 끝남"), Plan.Over(*Match) && (!bFirst || bHitFirst));
			TestTrue(TEXT("1회초"), Match->Replay().Board().Inning == 1);
			TestTrue(TEXT("타자 수"), Case == 1 ? S.Batters == 1 : S.Batters >= 3);
			TestTrue(TEXT("볼과 스트라이크"), S.Strikes >= S.Misses + S.Contacts && S.Pitches >= S.Strikes);
			TestTrue(TEXT("솜씨 집계"), Case == 0 ? Input.Skill().Pitches > 0 && Input.Skill().Quality / Input.Skill().Pitches > 0.7 : Input.Skill().Pitches == 0);
		}
	}
	return true;
}

// 핀포인트: 모든 구종의 모양이 꼭대기에서 끝나고, 잘 그리면 PERFECT, 빠르기·놓는 때·방향이 틀리면 그만큼 깎인다
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FKbuPinpointTest, "KBU.Input.Pinpoint", Flags)
bool FKbuPinpointTest::RunTest(const FString&)
{
	const auto Data = LoadForTest(*this);
	if (!Data) { return false; }
	constexpr double Dt = 1.0 / 60.0;
	// Speed: 손의 빠르기, Late: 늦게 놓는 시간, Turn: 당기는 자리를 옆으로 옮긴 거리
	bool Clean = false; // 지나온 길이 모두 초록
	auto Throw = [Dt, &Clean](const FString& Code, bool bLefty, double Speed, double Late, double Turn)
	{
		FKbuPinpoint Pin;
		Pin.Open(Code, bLefty, 1.0);
		Pin.Lean(8.0);
		FKbuPinpoint Lead = Pin; // 알맞게 그리는 손. 이것을 Speed 배로 돌린다
		TArray<FVector2D> Hand;
		while (Lead.Phase() != EKbuPin::Result && Lead.Phase() != EKbuPin::Off && Hand.Num() < 1000)
		{
			if (Lead.Phase() == EKbuPin::Hold) { break; }
			const FVector2D At = Lead.Guide(Dt * Speed);
			Hand.Add(At);
			Lead.Tick(Dt * Speed, At);
		}
		for (const FVector2D& At : Hand) { Pin.Tick(Dt, At); }
		Clean = !Pin.Trail().ContainsByPredicate([](const FKbuPinpoint::FDot& D) { return D.Grade != 0; });
		double Held = 0.0;
		for (int32 I = 0; I < 300 && Pin.Phase() != EKbuPin::Result; ++I)
		{
			FVector2D At = Pin.Phase() == EKbuPin::Hold ? Pin.Guide(Dt - Late * 2.0) : FVector2D(0.0, 1.0);
			if (At.Y < 0.0) { At.X += Turn; }
			Held += Dt;
			Pin.Tick(Dt, At);
		}
		return Pin.Score();
	};
	for (const auto& Def : Data->Pack.pitchTypes)
	{
		const FString Code = KbuToFString(Def.key);
		FKbuPinpoint Right, Left;
		Right.Open(Code, false, 1.0);
		Left.Open(Code, true, 1.0);
		TestTrue(*(Code + TEXT(" 꼭대기에서 끝")), (Right.Shape().Last() - FVector2f(0, 1)).Size() < 0.001f);
		TestTrue(*(Code + TEXT(" 왼손은 좌우 반대")), Right.Shape().Num() == Left.Shape().Num());
		for (int32 I = 0; I < FMath::Min(Right.Shape().Num(), Left.Shape().Num()); ++I)
		{
			if (!TestTrue(TEXT("좌우 반대"), (Right.Shape()[I] * FVector2f(-1, 1) - Left.Shape()[I]).Size() < 0.001f)) { break; }
		}
		for (const bool bLefty : {false, true})
		{
			const FKbuPinScore Good = Throw(Code, bLefty, 1.0, 0.0, 0.0);
			TestTrue(*FString::Printf(TEXT("%s PERFECT (정확도 %.2f, %.3f초, %.1f도)"), *Code, Good.Accuracy, Good.LateSec, Good.AngleDeg), Clean && Good.bPerfect && Good.Quality > 0.93);
		}
		const FKbuPinScore Fast = Throw(Code, false, 2.5, 0.0, 0.0);
		const FKbuPinScore Slow = Throw(Code, false, 0.5, 0.0, 0.0);
		TestTrue(*FString::Printf(TEXT("%s 너무 빠름 %.2f %d"), *Code, Fast.Accuracy, Fast.Pace), Fast.Pace == -1 && Fast.Accuracy < 0.75);
		TestTrue(*FString::Printf(TEXT("%s 너무 느림 %.2f %d"), *Code, Slow.Accuracy, Slow.Pace), Slow.Pace == 1 && Slow.Accuracy < 0.6);
	}
	const FKbuPinScore Late = Throw(TEXT("SL"), false, 1.0, 0.15, 0.0);
	TestTrue(*FString::Printf(TEXT("늦음 %.3f"), Late.LateSec), Late.LateSec > 0.1 && Late.LateSec < 0.2 && !Late.bPerfect);
	const FKbuPinScore Aside = Throw(TEXT("SL"), false, 1.0, 0.0, 0.7);
	TestTrue(*FString::Printf(TEXT("오른쪽 %.1f"), Aside.AngleDeg), Aside.AngleDeg > 10.0 && Aside.Quality < Late.Quality + 0.3);
	// 모서리를 둥글게 돌아도 끝까지 그려진다: 슬라이더의 왼쪽 끝을 잘라 먹는다
	FKbuPinpoint Cut;
	Cut.Open(TEXT("SL"), false, 1.0);
	for (int32 I = 0; I < 400 && Cut.Phase() != EKbuPin::Hold && Cut.Phase() != EKbuPin::Off; ++I)
	{
		const double Deg = FMath::DegreesToRadians(250.0 - 250.0 * FMath::Clamp((I - 10) / 40.0, 0.0, 1.0));
		Cut.Tick(Dt, I < 6 ? FVector2D(-0.1 * I, -0.03 * I) : FVector2D(FMath::Sin(Deg), FMath::Cos(Deg)) * FMath::Min(1.0, 0.55 + 0.05 * (I - 5)));
	}
	TestTrue(*FString::Printf(TEXT("둥근 모서리 %d %.2f"), static_cast<int32>(Cut.Phase()), Cut.IdealSec()), Cut.Phase() == EKbuPin::Hold);
	// 모양과 다르게 그리면 크게 깎인다: 슬라이더 판에 포심을 그린다
	FKbuPinpoint Wrong;
	Wrong.Open(TEXT("SL"), false, 1.0);
	for (int32 I = 0; I < 400 && Wrong.Phase() != EKbuPin::Result; ++I) { Wrong.Tick(Dt, I < 20 ? FVector2D(0.0, -FMath::Min(1.0, I * 0.1)) : FVector2D(0.0, FMath::Min(1.0, (I - 30) * 0.1))); }
	TestTrue(*FString::Printf(TEXT("엉뚱한 모양 %.2f"), Wrong.Score().Quality), Wrong.Score().Accuracy < 0.3);
	return true;
}

// 사람의 손짓(누른 시각·마우스·단추)이 6단계 2D 화면(tools/play/play_app.cpp)과 같은 입력값이 된다.
// 경기마다 입력 기록을 Saved/Tests/stage6_input_N.txt 로 남긴다 → kbu play --replay 로 6단계 프로그램에서 같은 경기인지 본다.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FKbuStage6InputTest, "KBU.Input.SameAsStage6", Flags)
bool FKbuStage6InputTest::RunTest(const FString&)
{
	const auto Data = LoadForTest(*this);
	if (!Data) { return false; }
	int32 Checked[2] = {};
	double Worst = 0.0;
	for (uint32 G = 0; G < 12; ++G)
	{
		FRandomStream Rand(900 + G);
		FKbuPlaySettings Settings;
		Settings.Pitch = static_cast<EKbuPitchKind>(G % 4);
		Settings.Bat = static_cast<EKbuBatKind>(G % 3);
		Settings.Slow = G % 2 == 1 ? 1.5 : 1.0;
		ControlConfig Control;
		Control.pitching = Control.batting = Control.tactics = Control.running = {true, true};
		Control.pace = true;
		const GameSetup Setup = MakeSetup(*Data, 400 + G);
		const TSharedRef<FKbuMatch> Match = MakeShared<FKbuMatch>(Data.ToSharedRef());
		FString Error;
		EventLog Log;
		if (!TestTrue(*Error, Match->Start(Setup, Control, Error, &Log))) { return false; }
		FKbuInput Input(Match, Settings);
		constexpr double Dt = 1.0 / 60.0;

		// 이번 요청에 대한 계획과 2D 화면식 계산
		uint32 Seq = 0;
		int32 Phase = 0;      // 미터: 0 시작 전, 1 파워, 2 정확도
		double Clock = 0.0;   // 단계 시작 뒤 흐른 시간
		double StopAt[2] = {};
		double Power = 0.0;
		bool bFull = false;
		int32 SwingType = 0;
		int32 Guess = 1;
		FVector2D Mouse(0.0, 75.0);
		double PressMs = 0.0;
		int32 Plan = 0; // 타격: 0 스윙, 1 지켜보기, 2 번트
		TMap<uint32, HumanPitch> WantPitch;
		TMap<uint32, HumanSwing> WantSwing;
		const double Until = FPlatformTime::Seconds() + 300.0; // 반복 횟수로 끊으면 컴퓨터가 바쁠 때 먼저 포기한다
		while (!Match->Done() && FPlatformTime::Seconds() < Until)
		{
			const double Step = FKbuBot::Step(Input, *Match, Dt);
			Match->Tick(Step * Input.TimeScale());
			Input.Tick(Dt);
			const FKbuPrompt P = Input.Prompt();
			const auto Ask = Match->Game().Pending();
			if (!P.Options.IsEmpty())
			{
				for (int32 I = Rand.RandRange(0, 2); I > 0; --I) { Input.Press(EKbuButton::Down); }
				Input.Press(EKbuButton::Confirm);
			}
			else if (Ask && P.bZone)
			{
				const bool bPitch = Ask->kind == RequestKind::Pitch;
				if (Ask->seq != Seq)
				{
					Seq = Ask->seq;
					Phase = 0;
					StopAt[0] = Rand.FRandRange(0.3, 1.1);
					StopAt[1] = Rand.FRandRange(0.1, 0.9);
					PressMs = Rand.FRandRange(-90.0, 90.0);
					Plan = Rand.FRand() < 0.3 ? 1 : Rand.FRand() < 0.2 ? 2 : 0;
					Mouse = FVector2D(Rand.FRandRange(-45.0, 45.0), Rand.FRandRange(30.0, 120.0));
					Input.SetCursor(Mouse);
					if (bPitch && Rand.FRand() < 0.15) { bFull = !bFull; Input.Press(EKbuButton::Modifier); }
					if (!bPitch)
					{
						SwingType = Rand.RandRange(0, 2);
						Input.Press(static_cast<EKbuButton>(static_cast<int32>(EKbuButton::Type1) + SwingType));
						Guess = Rand.RandRange(0, 2);
						Input.Press(Guess == 0 ? EKbuButton::Left : Guess == 1 ? EKbuButton::Up : EKbuButton::Right);
					}
				}
				if (bPitch)
				{
					// 2D 화면의 계산: PitchControls
					const bool bPin = Settings.Pitch == EKbuPitchKind::Pinpoint;
					const double Period = bFull ? 0.8 : 1.05;
					HumanPitch Want;
					Want.decision = Ask->pitch.suggestion;
					Want.decision.targetX = Mouse.X;
					Want.decision.targetZ = Mouse.Y;
					Want.input.fullEffort = bFull;
					double Quality = -1.0;
					if (Settings.Pitch == EKbuPitchKind::Classic)
					{
						const int32 Slot = Rand.RandRange(0, FMath::Min(7, static_cast<int32>(Ask->pitch.arsenal.size())) - 1);
						Want.decision.arsenalIndex = static_cast<decltype(Want.decision.arsenalIndex)>(Slot);
						Quality = Data->Params.inputMeterRefQuality;
						Input.Press(FKbuInput::PitchButton(Slot));
					}
					else if (bPin) // 2D 화면과 다른 방식(더쇼식 따라 그리기): 놓는 때만 흔들고, 낸 값이 그대로 기록되는지 본다
					{
						if (Input.Pinpoint().Phase() == EKbuPin::Off)
						{
							Input.Press(EKbuButton::Action);
						}
						const int32 Before = Input.Submitted(RequestKind::Pitch);
						Input.SetStick(Input.Pinpoint().Guide(Input.Pinpoint().Phase() == EKbuPin::Hold ? StopAt[1] * 0.5 : Dt), true);
						Input.Tick(0.0);
						if (Input.Submitted(RequestKind::Pitch) > Before) { Quality = Input.Skill().LastQuality; }
					}
					else if (Phase == 0)
					{
						Input.Press(EKbuButton::Action);
						Phase = 1;
						Clock = 0.0;
					}
					else
					{
						Clock += Dt;
						const double T = Clock / Period;
						const double Pos = Phase == 1 ? FMath::Min(1.0, T) : FMath::Max(0.0, Power - T);
						const bool bEnd = Phase == 1 ? T >= 1.0 : Pos <= 0.0; // 끝까지 간 것은 화면이 스스로 처리
						const bool bSpace = !bEnd && Clock >= StopAt[Phase - 1] * Period;
						if (bSpace || bEnd)
						{
							if (bSpace) { Input.Press(EKbuButton::Action); }
							if (Settings.Pitch == EKbuPitchKind::Meter2)
							{
								Quality = bSpace ? 1.0 - FMath::Abs(Pos - 0.85) / 0.35 : 0.05;
							}
							else if (Phase == 1)
							{
								Power = bSpace ? Pos : 1.0;
								Phase = 2;
								Clock = 0.0;
							}
							else
							{
								const double Acc = bSpace ? 1.0 - FMath::Abs(Pos - 0.08) / 0.2 : 0.0;
								Quality = 0.5 * FMath::Clamp(1.0 - FMath::Abs(Power - 0.85) / 0.35, 0.0, 1.0) + 0.5 * FMath::Clamp(Acc, 0.0, 1.0);
							}
						}
					}
					if (Quality > -1.0)
					{
						Want.input.meterQuality = FMath::Clamp(Quality, 0.0, 1.0);
						WantPitch.Add(Seq, Want);
					}
				}
				else if (Match->Replay().PitchSeq() == Match->LastPitch())
				{
					// 2D 화면의 계산: SwingControls
					const double Ms = Match->Replay().PlateClock() * 1000.0;
					const SwingPrompt& S = Ask->swing;
					HumanSwing Want;
					Want.input.type = static_cast<kbu::match::SwingType>(SwingType);
					const int32 Before = Input.Submitted(RequestKind::Swing);
					if (Plan == 2 && S.buntAllowed && Ms >= PressMs)
					{
						Want.choice = SwingChoice::Bunt;
						Want.input.buntDir = Mouse.X < -12.0 ? -1 : Mouse.X > 12.0 ? 1 : 0;
						Input.Press(EKbuButton::Modifier);
					}
					else if (Plan != 1 && Ms >= PressMs && Ms <= 250.0)
					{
						Want.choice = SwingChoice::Swing;
						Want.input.timingMs = Ms;
						if (Settings.Bat == EKbuBatKind::Cursor)
						{
							static const int32 HitKey[] = {2, 0, 1}; // A 파워, S 일반, D 컨택
							const int32 K = Rand.RandRange(0, 2);
							Want.input.type = static_cast<kbu::match::SwingType>(HitKey[K]);
							Want.input.hasCursor = true;
							Want.input.cursorDxCm = FMath::Clamp(Mouse.X - S.pitch.plateX, -80.0, 80.0);
							Want.input.cursorDzCm = FMath::Clamp(Mouse.Y - S.pitch.plateZ, -80.0, 80.0);
							Input.Press(static_cast<EKbuButton>(static_cast<int32>(EKbuButton::Slot2) + K));
						}
						else
						{
							if (Settings.Bat == EKbuBatKind::Zone)
							{
								Want.input.hasCursor = true;
								Want.input.cursorDxCm = FMath::Clamp((Guess - 1) * S.zone.halfWidthCm * 2.0 / 3.0 - S.pitch.plateX, -80.0, 80.0);
							}
							Input.Press(EKbuButton::Action);
						}
					}
					if (Input.Submitted(RequestKind::Swing) > Before) { WantSwing.Add(Seq, Want); }
				}
			}
			if (Match->Replay().CaughtUp() && P.Title.IsEmpty())
			{
				FPlatformProcess::Sleep(0.0002f);
			}
		}
		if (!TestTrue(TEXT("끝까지 진행"), Match->Done())) { return false; }
		TestEqual(TEXT("화면 불일치"), Match->Replay().Mismatches().Num(), 0);
		Match->Game().Wait();

		FString Out = FString::Printf(TEXT("KBUINPUT 1 %llu %u %u %d %d %s\n"), static_cast<unsigned long long>(Setup.seed), static_cast<uint32>(Setup.away.team.value),
			static_cast<uint32>(Setup.home.team.value), Setup.away.rotationSlot, Setup.home.rotationSlot, *HashText(Log.events));
		int32 Differ = 0;
		auto Near = [&Worst](double A, double B)
		{
			Worst = FMath::Max(Worst, FMath::Abs(A - B));
			return FMath::Abs(A - B) < 1e-6;
		};
		for (const InputRecord& R : Match->Game().Inputs())
		{
			const auto& D = R.pitch.decision;
			const auto& S = R.swing.input;
			Out += FString::Printf(TEXT("%u %d %d %d %.17g %.17g %.17g %d %d %d %.17g %d %.17g %.17g %d %d %u %d %d %u %d\n"), R.seq, static_cast<int32>(R.kind),
				static_cast<int32>(D.arsenalIndex), static_cast<int32>(D.intent), D.targetX, D.targetZ, R.pitch.input.meterQuality, R.pitch.input.fullEffort ? 1 : 0,
				static_cast<int32>(R.swing.choice), static_cast<int32>(S.type), S.timingMs, S.hasCursor ? 1 : 0, S.cursorDxCm, S.cursorDzCm, S.buntDir,
				R.pitching.change ? 1 : 0, static_cast<uint32>(R.pitching.reliever.value), R.pitching.moundVisit ? 1 : 0, R.sub.base, static_cast<uint32>(R.sub.player.value), R.flag ? 1 : 0);
			if (const HumanPitch* W = R.kind == RequestKind::Pitch ? WantPitch.Find(R.seq) : nullptr)
			{
				++Checked[0];
				const bool bSame = W->decision.arsenalIndex == D.arsenalIndex && W->input.fullEffort == R.pitch.input.fullEffort && Near(W->decision.targetX, D.targetX) &&
					Near(W->decision.targetZ, D.targetZ) && Near(W->input.meterQuality, R.pitch.input.meterQuality);
				if (!bSame && Differ++ < 3)
				{
					AddError(FString::Printf(TEXT("경기 %u 투구 %u: 품질 %.4f / 6단계 %.4f, 구종 %d / %d, 전력 %d / %d"), G, R.seq, R.pitch.input.meterQuality, W->input.meterQuality,
						static_cast<int32>(D.arsenalIndex), static_cast<int32>(W->decision.arsenalIndex), R.pitch.input.fullEffort, W->input.fullEffort));
				}
			}
			else if (const HumanSwing* V = R.kind == RequestKind::Swing ? WantSwing.Find(R.seq) : nullptr)
			{
				++Checked[1];
				const bool bSame = V->choice == R.swing.choice && V->input.type == S.type && V->input.hasCursor == S.hasCursor && V->input.buntDir == S.buntDir &&
					Near(V->input.timingMs, S.timingMs) && Near(V->input.cursorDxCm, S.cursorDxCm) && Near(V->input.cursorDzCm, S.cursorDzCm);
				if (!bSame && Differ++ < 3)
				{
					AddError(FString::Printf(TEXT("경기 %u 타격 %u: 타이밍 %.3f / 6단계 %.3f, 종류 %d / %d, 커서 %.2f %.2f / %.2f %.2f"), G, R.seq, S.timingMs, V->input.timingMs,
						static_cast<int32>(S.type), static_cast<int32>(V->input.type), S.cursorDxCm, S.cursorDzCm, V->input.cursorDxCm, V->input.cursorDzCm));
				}
			}
		}
		TestEqual(TEXT("6단계와 다른 입력"), Differ, 0);
		FFileHelper::SaveStringToFile(Out, *FPaths::Combine(FPaths::ProjectSavedDir(), TEXT("Tests"), FString::Printf(TEXT("stage6_input_%02u.txt"), G)), FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);
	}
	AddInfo(FString::Printf(TEXT("[KBU] 6단계와 비교한 투구 %d개, 타격 %d개, 최대 차이 %.2g"), Checked[0], Checked[1], Worst));
	TestTrue(TEXT("비교한 투구"), Checked[0] > 1500);
	TestTrue(TEXT("비교한 타격"), Checked[1] > 1000);
	return true;
}

// 저장 파일 관리(되돌리기·지우기)와 선수 연도별 기록
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FKbuSavesTest, "KBU.Franchise.SavesAndCareer", Flags)
bool FKbuSavesTest::RunTest(const FString&)
{
	const auto Data = LoadForTest(*this);
	if (!Data) { return false; }
	const FString File = FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir() / TEXT("Tests/saves.kbu"));
	FString Said;
	FKbuFranchise::Remove(File, Said); // 지난 시험이 남긴 것
	FString Error;
	auto Club = FKbuFranchise::Create(Data.ToSharedRef(), Data->Pack.TopTeams()[7], 2026, File, Error);
	if (!TestTrue(*Error, Club.IsValid())) { return false; }
	Club->Live = EKbuLive::Auto;
	TestTrue(TEXT("저장"), Club->Save(Said));
	const FString First = FKbuFranchise::Peek(File).Date;
	auto Go = [&](EKbuAdvance Mode)
	{
		Club->Advance(Mode);
		const double Until = FPlatformTime::Seconds() + 300.0;
		while (Club->Advancing() && FPlatformTime::Seconds() < Until)
		{
			FPlatformProcess::Sleep(0.005f);
		}
		TestFalse(TEXT("진행 끝"), Club->Advancing());
	};
	Go(EKbuAdvance::Week); // 자동 저장 → 앞의 저장은 전 저장 1 이 된다
	const FString Later = FKbuFranchise::Peek(File).Date;
	TestNotEqual(TEXT("날짜가 지남"), First, Later);
	TestEqual(TEXT("전 저장의 날짜"), FKbuFranchise::Peek(File, 1).Date, First);
	TestEqual(TEXT("구단 이름"), FKbuFranchise::Peek(File).Team, KbuToFString(Data->Pack.GetTeam(Club->Team()).nameKo));

	Go(EKbuAdvance::RegularEnd);
	int32 Seen = 0;
	for (const auto& R : Club->Report().players)
	{
		if (R.bat.pa < 100 && R.pit.outs < 100)
		{
			continue;
		}
		const auto Lines = Club->Career(R.player);
		const auto It = std::find_if(Lines.begin(), Lines.end(), [](const FKbuYearLine& L) { return L.League == 0; });
		if (TestTrue(TEXT("올해 1군 줄"), It != Lines.end()))
		{
			TestEqual(TEXT("타석"), It->Bat.pa, R.bat.pa);
			TestEqual(TEXT("아웃"), It->Pit.outs, R.pit.outs);
		}
		++Seen;
	}
	TestTrue(TEXT("뛴 선수"), Seen > 100);
	const int32 Year = Club->World().State().year;
	Go(EKbuAdvance::NextSeason);
	for (int32 I = 0; I < 5 && Club->World().State().year == Year; ++I)
	{
		Go(EKbuAdvance::NextSeason);
	}
	TestEqual(TEXT("다음 해"), Club->World().State().year, Year + 1);
	int32 Kept = 0;
	int32 Graded = 0;
	for (std::size_t I = 0; I < Club->World().State().people.size(); ++I)
	{
		const auto Lines = Club->Career(kbu::PlayerId(static_cast<uint32>(I)));
		int32 Last = 0;
		for (const auto& L : Lines)
		{
			Kept += L.Year == Year ? 1 : 0;
			TestTrue(TEXT("해·리그가 겹치지 않음"), L.Year * 10 + L.League > Last);
			Last = L.Year * 10 + L.League;
		}
		Graded += static_cast<int32>(Club->World().State().people[I].ovrHistory.size());
	}
	TestTrue(TEXT("지난해 기록이 남음"), Kept > 500);
	TestTrue(TEXT("지난해 오버롤이 남음"), Graded > 600);

	// 되돌리기: 자리를 바꾸므로 두 번 하면 원래대로
	const FString Now = FKbuFranchise::Peek(File).Date;
	const FString Old = FKbuFranchise::Peek(File, 1).Date;
	Club.Reset();
	TestTrue(TEXT("되돌림"), FKbuFranchise::SwapBackup(File, 1, Said));
	TestEqual(TEXT("되돌린 날짜"), FKbuFranchise::Peek(File).Date, Old);
	TestEqual(TEXT("지금 저장은 전 저장 자리로"), FKbuFranchise::Peek(File, 1).Date, Now);
	TestTrue(TEXT("되돌린 저장을 엶"), FKbuFranchise::Open(Data.ToSharedRef(), File, Error).IsValid());
	TestTrue(TEXT("다시 되돌림"), FKbuFranchise::SwapBackup(File, 1, Said));
	TestEqual(TEXT("원래 날짜"), FKbuFranchise::Peek(File).Date, Now);
	TestFalse(TEXT("없는 저장"), FKbuFranchise::SwapBackup(File, 9, Said));
	TestTrue(TEXT("지움"), FKbuFranchise::Remove(File, Said));
	TestFalse(TEXT("전 저장까지 지워짐"), FKbuFranchise::Peek(File).bGood || FKbuFranchise::Peek(File, 1).bGood || FKbuFranchise::Peek(File, 2).bGood);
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
	TArray<FString> Said; // 경기 결과 화면에서 미리 보여 준 소식
	auto Play = [this, &Shown, &Said](FKbuFranchise& F, int32 Games)
	{
		for (int32 I = 0; I < Games; ++I)
		{
			TestTrue(TEXT("진행 시작"), F.Advance(EKbuAdvance::NextGame));
			TSharedPtr<FKbuMatch> Match;
			// 반복 횟수로 끊으면 컴퓨터가 바쁠 때 코어보다 먼저 포기한다. 실제 시간으로 기다린다
			const double Until = FPlatformTime::Seconds() + 180.0;
			while (F.Advancing() && FPlatformTime::Seconds() < Until)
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
					for (const auto& N : F.GameNews(kbu::GameId(), *Match))
					{
						Said.Add(KbuToFString(N.title));
					}
					Match.Reset();
					F.FinishLiveMatch();
				}
				else if (Match->Replay().CaughtUp())
				{
					FPlatformProcess::Sleep(0.0002f); // 코어가 다음 공을 계산할 시간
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
	for (const FString& Title : Said)
	{
		const auto& Items = Screen->Desk().Items();
		TestTrue(TEXT("미리 보여 준 소식: ") + Title, std::any_of(Items.begin(), Items.end(), [&Title](const auto& N) { return KbuToFString(N.title) == Title; }));
	}
	Play(*Plain, 5);
	TestTrue(TEXT("우리 경기가 화면에 나옴"), Shown >= 3);
	const auto Again = FKbuFranchise::Open(Data.ToSharedRef(), Screen->SaveFile(), Error); // 자동 저장에서 이어서
	if (!TestTrue(*Error, Again.IsValid())) { return false; }
	TestEqual(TEXT("구단"), Again->Team().value, Team.value);
	// 통산 순위는 실제 기록에서 시작하고, 이어서 하던 쪽과 불러온 쪽의 소식이 같다
	const auto Homers = Again->Desk().CareerTop(Again->World(), kbu::universe::RecordStat::HomeRuns, 10);
	TestTrue(TEXT("통산 홈런 1위"), Homers.size() == 10 && Homers.front().value >= 538 && Homers.front().player.IsValid());
	TestEqual(TEXT("소식 수"), static_cast<int32>(Again->Desk().Items().size()), static_cast<int32>(Screen->Desk().Items().size()));
	for (std::size_t I = 0; I < Again->Desk().Items().size() && I < Screen->Desk().Items().size(); ++I)
	{
		TestEqual(TEXT("소식"), KbuToFString(Again->Desk().Items()[I].title), KbuToFString(Screen->Desk().Items()[I].title));
	}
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

// 그리는 크기가 8의 배수여야 화면 가장자리에 색 네모가 생기지 않는다
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FKbuResolutionTest, "KBU.Resolution", Flags)
bool FKbuResolutionTest::RunTest(const FString&)
{
	for (const FIntPoint Window : {FIntPoint(1280, 720), FIntPoint(1366, 768), FIntPoint(1600, 900), FIntPoint(1680, 1050), FIntPoint(1920, 1080), FIntPoint(1920, 1200), FIntPoint(2560, 1080), FIntPoint(2560, 1440), FIntPoint(3440, 1440), FIntPoint(3840, 2160), FIntPoint(1917, 1017)})
	{
		for (const float Percent : {50.0f, 60.0f, 75.0f, 100.0f})
		{
			const float Fit = KbuFitPercent(Window, Percent);
			TestTrue(*FString::Printf(TEXT("%dx%d %.0f%% -> %.3f%%"), Window.X, Window.Y, Percent, Fit), KbuFitsBuffer(Window, Fit));
			TestTrue(TEXT("비율이 크게 달라지지 않는다"), FMath::Abs(Fit - Percent) <= Percent * 0.15f);
		}
	}
	TestEqual(TEXT("이미 맞으면 그대로"), KbuFitPercent(FIntPoint(1920, 1080), 100.0f), 100.0f);
	return true;
}

#endif
