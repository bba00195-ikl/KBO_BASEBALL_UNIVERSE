#include "KbuReplay.h"

#include <algorithm>

using namespace kbu::match;

namespace
{
constexpr double WindupSec = 1.4;
constexpr double ResultSec = 3.0;
constexpr double ResetSec = 2.5;       // 플레이 뒤 제자리로
constexpr double ReactSec = 0.35;      // 야수 반응 시간 (코어 연출 자료와 같은 값)
constexpr double JogCmPerSec = 550.0;  // 볼넷 진루
constexpr double ReturnCmPerSec = 750.0;
constexpr double BackAccel = 1100.0;   // 제자리로 돌아갈 때의 가속 (cm/s²)
constexpr double HandZ = 130.0;        // 야수가 든 공의 높이
constexpr double GloveSec = 0.25;       // 공이 글러브에서 손 높이로 가는 시간
constexpr double BoxCm = 80.0;
constexpr double SwingSec = 0.17; // 스윙 시작부터 맞을 때까지
constexpr double LeadCm[3] = {330.0, 430.0, 280.0}; // 루별 리드 (코어의 주루 시간은 3.5m 리드를 전제로 한다)
constexpr double SecondaryCm = 130.0;               // 투구와 함께 더 나가는 거리
const FVector CatcherMitt(0.0, -120.0, 70.0);

FVector2D Flat(const ScriptPoint& P) { return FVector2D(P.x, P.y); }
FVector2D Base(int32 B) { return Flat(BasePoint(B)); }
FVector2D Spot(int32 I) { return Flat(FielderSpot(static_cast<kbu::domain::Position>(I + 1))); }
FVector InHand(const FVector2D& P) { return FVector(P.X, P.Y, HandZ); }
int32 Idx(kbu::domain::Position P) { return static_cast<int32>(P) - 1; }
FVector ToVec(const Vec3& V) { return FVector(V.x, V.y, V.z); }
Vec3 ToCore(const FVector& V) { return {V.X, V.Y, V.Z}; }

// Sec 초 동안 가는 거리의 비율. 처음 Up 초에 속도를 붙이고 마지막 Down 초에 줄인다
double Ease(double T, double Sec, double Up, double Down)
{
	Up = FMath::Min(Up, Sec * 0.25);
	Down = FMath::Min(Down, Sec * 0.25);
	const double Top = 1.0 / FMath::Max(Sec - (Up + Down) * 0.5, 0.001);
	if (T <= 0.0 || T >= Sec)
	{
		return T <= 0.0 ? 0.0 : 1.0;
	}
	if (T < Up)
	{
		return Top * T * T * 0.5 / Up;
	}
	return T < Sec - Down ? Top * (T - Up * 0.5) : 1.0 - Top * FMath::Square(Sec - T) * 0.5 / Down;
}

FVector MoveTo(const FVector& A, const FVector& B, double T, double Sec)
{
	return Sec <= 0.0 || T >= Sec ? B : ToVec(ThrowAt(ToCore(A), ToCore(B), Sec, FMath::Max(T, 0.0)));
}

// 플레이 결과로 따라오는 이벤트 (장면을 새로 열지 않는다)
bool IsOutcome(EventType T)
{
	return T == EventType::Out || T == EventType::RunnerAdvance || T == EventType::Run || T == EventType::FieldingCredit ||
		T == EventType::PlateAppearanceEnd;
}
} // namespace

FKbuReplay::FKbuReplay(const kbu::data::LoadedPack& InPack) : Pack(InPack)
{
	for (int32 I = 0; I < 9; ++I)
	{
		Picture.Fielders[I].Pos = Spot(I);
	}
	Picture.Batter.Pos = FVector2D(-BoxCm, 0.0);
}

void FKbuReplay::Append(const std::vector<GameEvent>& NewEvents, const std::vector<PlayScript>& NewScripts, bool bNoMoreForNow)
{
	Events.insert(Events.end(), NewEvents.begin(), NewEvents.end());
	Scripts.insert(Scripts.end(), NewScripts.begin(), NewScripts.end());
	bFlushed = bNoMoreForNow;
}

bool FKbuReplay::ScriptAnchoredAt(uint32 Seq) const
{
	return !Scripts.empty() && Scripts.front().anchorSeq <= Seq;
}

void FKbuReplay::Advance(double DeltaSec)
{
	SincePlate += DeltaSec;
	if (!Scene)
	{
		SceneTime = 0.0;
		if (!BuildNext())
		{
			UpdateMotion(DeltaSec);
			UpdateView(DeltaSec);
			return;
		}
	}
	else
	{
		SceneTime += DeltaSec;
	}
	while (Scene && SceneTime >= Scene->Duration)
	{
		// 긴 프레임에도 다음 장면으로 시간이 이어진다
		const double Left = SceneTime - Scene->Duration;
		SincePlate = Scene->Kind == EScene::Pitch ? Left : SincePlate;
		EndScene();
		SceneTime = BuildNext() ? Left : 0.0;
	}
	SincePlate = Scene && Scene->Kind == EScene::Pitch ? SceneTime - Scene->Duration : SincePlate;
	UpdateMotion(DeltaSec);
	UpdateView(DeltaSec);
}

// 다음 장면을 만들 만큼 이벤트가 모였을 때만 만든다
bool FKbuReplay::BuildNext()
{
	FScene Next;
	const bool bScript = !Scripts.empty() && (Events.empty() ? bFlushed : Scripts.front().anchorSeq < Events.front().seq);
	if (bScript || (!Events.empty() && IsOutcome(Events.front().type)))
	{
		bool bComplete = false;
		const std::size_t Count = CountOutcomes(bScript, bComplete);
		if (!bComplete)
		{
			return false;
		}
		if (bScript)
		{
			const PlayScript S = Scripts.front();
			Scripts.pop_front();
			TakeOutcomes(Next, Count);
			BuildPlay(Next, S);
		}
		else
		{
			TakeOutcomes(Next, Count);
			BuildAdvance(Next);
		}
	}
	else
	{
		if (Events.empty())
		{
			return false;
		}
		const GameEvent E = Events.front();
		// 투구는 바로 보여 준다. 나머지는 뒤에 연출 자료가 붙는지 알아야 하므로 다음 이벤트까지 기다린다
		if (E.type != EventType::PitchThrown && Events.size() < 2 && !bFlushed)
		{
			return false;
		}
		Events.pop_front();
		// 선수가 바뀌는 이벤트는 장면 시작부터 바뀐 선수를 보여 준다 (교체 스냅샷은 교체 뒤의 상태)
		const bool bNow = E.type == EventType::InningStart || E.type == EventType::Substitution || E.type == EventType::LineupSet ||
			E.type == EventType::GameStart;
		if (bNow)
		{
			Apply(E);
		}
		Check(E);
		const bool bPlayFollows = ScriptAnchoredAt(E.seq);
		if (!bNow)
		{
			Next.Events.push_back(E);
		}
		switch (E.type)
		{
		case EventType::PitchThrown:
		{
			const auto& D = std::get<PitchThrownData>(E.data);
			const auto& Pitcher = Pack.GetPlayer(D.pitcher);
			Next.Kind = EScene::Pitch;
			ShownPitch = E.seq;
			bSwingKnown = false;
			bBunt = false;
			PitchCalled.reset();
			SinceSwing = 1000.0;
			Next.Pitch = PitchPath::Make(D, Pack.pitchTypes[D.pitchType], Pitcher,
				kbu::domain::MakePlayerLook(Pitcher, Pack.appearance));
			Next.Duration = WindupSec + Next.Pitch->FlightSec();
			break;
		}
		case EventType::PitchResult:
		{
			const PitchCall Call = std::get<PitchResultData>(E.data).call;
			Next.Kind = EScene::Result;
			SetSwing(Call);
			Next.bBall = Call != PitchCall::Foul && Call != PitchCall::FoulBunt; // 파울 타구의 방향은 코어에 없다
			Next.Duration = Call == PitchCall::InPlay || bPlayFollows ? 0.0 : ResultSec;
			break;
		}
		case EventType::BattedBall:
			LastBall = std::get<BattedBallData>(E.data);
			break;
		case EventType::InningStart:
			Next.bCut = true;
			Next.Duration = 2.0;
			break;
		case EventType::InningEnd:
			Next.bBreak = true;
			Next.Duration = 2.0;
			break;
		case EventType::Substitution:
		case EventType::MoundVisit:
		case EventType::Balk:
		case EventType::PitchClockViolation:
		case EventType::Injury:
			Next.Duration = 1.5;
			break;
		default:
			break;
		}

	}
	Next.bStay = (Next.Kind == EScene::Result || Next.Kind == EScene::Advance) && LooseBallNext();
	Scene = std::move(Next);
	++Scenes;
	return true;
}

bool FKbuReplay::LooseBallNext() const
{
	if (Scripts.empty() || (Scripts.front().kind != PlayKind::WildPitch && Scripts.front().kind != PlayKind::PassedBall))
	{
		return false;
	}
	return std::none_of(Events.begin(), Events.end(), [this](const GameEvent& E) { return E.type == EventType::PitchThrown && E.seq <= Scripts.front().anchorSeq; });
}

// 앞쪽 결과 이벤트 중 한 플레이에 속하는 개수. bComplete = 어디서 끝나는지 확실한가
std::size_t FKbuReplay::CountOutcomes(bool bAfterScript, bool& bComplete) const
{
	const std::size_t Skip = bAfterScript ? 1 : 0; // 지금 쓰려는 연출 자료
	bComplete = true;
	for (std::size_t I = 0; I < Events.size(); ++I)
	{
		const GameEvent& E = Events[I];
		if (!IsOutcome(E.type))
		{
			return I;
		}
		// 도루 직후의 고의4구처럼 구분 이벤트 없이 이어지는 진루는 다른 장면이다
		if (bAfterScript && E.type == EventType::RunnerAdvance && std::get<RunnerAdvanceData>(E.data).cause == PlayKind::ForcedAdvance)
		{
			return I;
		}
		if (E.type == EventType::PlateAppearanceEnd || (Scripts.size() > Skip && Scripts[Skip].anchorSeq <= E.seq))
		{
			return I + 1;
		}
	}
	bComplete = bFlushed;
	return Events.size();
}

void FKbuReplay::TakeOutcomes(FScene& Out, std::size_t Count)
{
	const auto End = Events.begin() + static_cast<std::ptrdiff_t>(Count);
	Out.Events.assign(Events.begin(), End);
	Events.erase(Events.begin(), End);
}

void FKbuReplay::BuildPlay(FScene& Out, const PlayScript& S)
{
	Out.Kind = EScene::Play;
	Out.PlayEnd = S.durationSec;
	if (S.kind == PlayKind::InPlay && !S.bunt && LastBall)
	{
		Out.Ball = BallPath::Make(*LastBall, S, Pack.GetStadium(GameInfo.stadium));
		Out.PlayEnd = FMath::Max(Out.PlayEnd, Out.Ball->EndSec());
	}
	LastBall.reset();
	Out.Duration = Out.PlayEnd + ResetSec;

	for (const ScriptFielder& F : S.fielders)
	{
		const int32 I = Idx(F.pos);
		auto& Route = Out.Routes[I];
		Route.push_back({0.0, Picture.Fielders[I].Pos}); // 지금 서 있는 곳에서 출발한다 (순간 이동 없음)
		if (F.role != FielderRole::Idle)
		{
			Route.push_back({F.arriveSec, FVector2D(F.toX, F.toY)});
		}
	}
	// 공을 다시 받거나 직접 베이스를 밟는 야수의 다음 목적지
	auto Extend = [&Out](int32 I, double At, int32 ToBase)
	{
		auto& Route = Out.Routes[I];
		if (At > Route.back().T && FVector2D::Distance(Route.back().Pos, Base(ToBase)) > 1.0)
		{
			Route.push_back({At, Base(ToBase)});
		}
	};
	auto Tag = [&](int32 Holder, double Since, double Until) // 공을 든 야수가 송구 없이 잡은 아웃
	{
		for (const ScriptRunner& R : S.runners)
		{
			const bool bThrown = std::any_of(S.throws.begin(), S.throws.end(),
				[&R](const ScriptThrow& T) { return T.forOut && T.base == R.to; });
			if (R.out && !bThrown && R.outKind != OutKind::Fly && R.outKind != OutKind::InfieldFly && R.outKind != OutKind::Strikeout &&
				R.arriveSec > Since)
			{
				Extend(Holder, FMath::Min(R.arriveSec - 0.1, Until), R.to);
			}
		}
	};
	int32 Holder = S.hasFielder ? Idx(S.fieldedBy) : -1;
	double Since = S.fieldSec;
	for (const ScriptThrow& T : S.throws)
	{
		if (Holder >= 0)
		{
			Tag(Holder, Since, T.releaseSec);
		}
		Holder = Idx(T.to);
		Since = T.arriveSec;
		Extend(Holder, T.arriveSec, T.base);
	}
	if (Holder >= 0)
	{
		Tag(Holder, Since, S.durationSec);
	}
	for (const ScriptRunner& R : S.runners)
	{
		const bool bFly = R.out && (R.outKind == OutKind::Fly || R.outKind == OutKind::InfieldFly);
		Out.Runners.push_back({R.player, R.from, R.to, R.out, R.startSec, R.arriveSec, bFly ? 650.0 : 0.0, !bFly && !R.slide && (R.to == kHomePlate || (!S.homeRun && R.from == kBatter && R.to == 1))});
		Out.Runners.back().bSlide = R.slide;
		if (R.from > 0 && LeadWho[R.from - 1] == R.player)
		{
			Out.Runners.back().Lead = Leads[R.from - 1];
			Out.Runners.back().bTagUp = S.caught;
		}
	}
	AddActs(Out, S);
	// 마지막에 공을 가진 야수가 투수에게 돌려준다 (사람이 던질 수 있는 속도로)
	if (Holder > 0)
	{
		Out.ReturnSec = FMath::Max(0.8, FVector2D::Distance(Out.Routes[Holder].back().Pos, Spot(0)) / 3200.0);
		Out.Duration = Out.PlayEnd + FMath::Max(ResetSec, Out.ReturnSec + 0.3);
	}
	for (int32 I = 0; I < 9; ++I) // 모두 제자리로 돌아갈 때까지 기다린다
	{
		const double Back = FVector2D::Distance(Out.Routes[I].back().Pos, Spot(I)) / ReturnCmPerSec + 0.7;
		Out.Duration = FMath::Max(Out.Duration, Out.PlayEnd + Back);
	}
	Out.Script = S;
}

// 슬라이딩·태그·다이빙·송구 동작의 시각을 코어 기록에서 뽑는다
void FKbuReplay::AddActs(FScene& Out, const PlayScript& S) const
{
	auto HolderAt = [&S](double T)
	{
		int32 Who = S.hasFielder && S.fieldSec <= T ? Idx(S.fieldedBy) : -1;
		for (const ScriptThrow& Throw : S.throws)
		{
			Who = Throw.arriveSec <= T + 0.02 ? Idx(Throw.to) : Who;
		}
		return Who;
	};
	for (const ScriptRunner& R : S.runners)
	{
		const FVector2D To = Base(R.to);
		const FVector2D Dir = (To - Base(R.to > R.from ? R.to - 1 : R.to + 1)).GetSafeNormal();
		if (R.slide)
		{
			Out.Acts.push_back({9 + R.from, EKbuAct::Slide, R.arriveSec, 0.45, 0.9, To + Dir * 500.0});
		}
		if (S.kind == PlayKind::Pickoff && R.to == R.from) // 손부터 돌아간다
		{
			Out.Acts.push_back({9 + R.from, EKbuAct::Dive, R.arriveSec, 0.35, 0.9, To + Dir * 500.0});
		}
		const int32 Holder = HolderAt(R.arriveSec);
		if (R.out && R.outKind == OutKind::Tag && Holder >= 0)
		{
			auto& Route = Out.Routes[Holder];
			for (std::size_t I = 1; I < Route.size(); ++I) // 주자와 겹치지 않게 베이스 너머에서 기다린다
			{
				Route[I].Pos += FVector2D::Distance(Route[I].Pos, To) < 1.0 ? Dir * 55.0 : FVector2D::ZeroVector;
			}
			Out.Acts.push_back({Holder, EKbuAct::Tag, R.arriveSec, 0.35, 0.5, To - Dir * (R.slide ? 40.0 : 20.0)});
		}
	}
	for (std::size_t I = 0; I < S.throws.size(); ++I)
	{
		const ScriptThrow& T = S.throws[I];
		const int32 From = Idx(T.from);
		const int32 To = Idx(T.to);
		const FVector2D Source = Along(Out.Routes[From], From, T.releaseSec);
		const FVector2D Target = Along(Out.Routes[To], To, T.arriveSec);
		const bool bTurn = I > 0 && S.throws[I - 1].forOut && T.forOut && S.throws[I - 1].to == T.from && T.releaseSec - S.throws[I - 1].arriveSec < 1.5;
		const double Ready = I > 0 ? S.throws[I - 1].arriveSec : S.hasFielder ? S.fieldSec + 0.15 : 0.0;
		Out.Acts.push_back({From, bTurn ? EKbuAct::Turn : EKbuAct::Throw, T.releaseSec, FMath::Clamp(T.releaseSec - Ready, 0.0, 0.4), 0.5, Target});
		const bool bAgain = I + 1 < S.throws.size() && S.throws[I + 1].from == T.to;
		const bool bTag = std::any_of(S.runners.begin(), S.runners.end(), [&T](const ScriptRunner& R) { return R.out && R.outKind == OutKind::Tag && R.to == T.base; });
		for (auto& W : Out.Routes[To]) // 베이스 한가운데는 주자의 자리다. 공이 오는 쪽 베이스 끝에 선다
		{
			W.Pos += !bTag && FVector2D::Distance(W.Pos, Base(T.base)) < 1.0 ? (T.base == kHomePlate ? FVector2D(60.0, 15.0) : (Source - Base(T.base)).GetSafeNormal() * 48.0) : FVector2D::ZeroVector;
		}
		if (T.forOut && !bAgain && !bTag)
		{
			Out.Acts.push_back({To, EKbuAct::Stretch, T.arriveSec, 0.5, 0.25, Source});
		}
	}
	if (S.kind == PlayKind::Pickoff && S.runners.empty() && LeadWho[0].IsValid() && Leads[0] > 200.0) // 살아 돌아간 견제
	{
		Out.Acts.push_back({10, EKbuAct::Dive, 0.95, 0.35, 0.9, Base(1) + (Base(1) - Base(2)).GetSafeNormal() * 500.0});
	}
	if (!S.hasFielder || !Out.Ball || S.homeRun)
	{
		return;
	}
	// 머리 위로 오는 공은 뛰어올라 잡는다. 담장 바로 앞에서는 조금 낮아도 뛴다
	{
		const ScriptFielder& J = S.fielders[Idx(S.fieldedBy)];
		const FVector2D Spot2(J.toX, J.toY);
		const double Height = Out.Ball->At(S.fieldSec).z;
		const double Wall = kbu::match::StatisticalModel::FenceDistanceCm(Pack.GetStadium(GameInfo.stadium), FMath::RadiansToDegrees(FMath::Atan2(J.toX, J.toY))) - Spot2.Size();
		if (S.caught && (Height > 195.0 || (Wall < 260.0 && Height > 100.0)))
		{
			Out.bJump = true;
			Out.Acts.push_back({Idx(J.pos), EKbuAct::Jump, S.fieldSec, 0.32, 0.45, Wall < 260.0 ? Spot2 * 1.1 : FVector2D::ZeroVector});
			return;
		}
	}
	// 다이빙: 전력으로 달려 겨우 닿는 낮은 공이고, 바로 던질 필요가 없을 때
	const ScriptFielder& F = S.fielders[Idx(S.fieldedBy)];
	const int32 Who = Idx(F.pos);
	const FVector2D Start = Out.Routes[Who].front().Pos;
	const FVector2D At(F.toX, F.toY);
	const double Run = FVector2D::Distance(Start, At);
	const double Speed = Run / FMath::Max(S.fieldSec - ReactSec, 0.1);
	const bool bFree = std::none_of(S.throws.begin(), S.throws.end(), [&S](const ScriptThrow& T) { return T.from == S.fieldedBy && T.releaseSec < S.fieldSec + 1.1; });
	const bool bPick = (S.anchorSeq * 2654435761u >> 16) % 100 < 20; // 조건이 맞아도 대부분은 달려가 잡는다 (경기당 3번 안팎)
	if (bPick && F.role == FielderRole::Field && !S.offWall && Run > 250.0 && Speed > 560.0 && F.arriveSec > S.fieldSec - 0.15 && bFree && Out.Ball->At(S.fieldSec).z < 110.0)
	{
		Out.bDive = true;
		Out.Acts.push_back({Who, EKbuAct::Dive, S.fieldSec, 0.35, 1.1, At + (At - Start).GetSafeNormal() * 500.0});
	}
}

// 볼넷·사구·고의4구·보크·삼진처럼 연출 자료가 없는 결과
void FKbuReplay::BuildAdvance(FScene& Out)
{
	Out.Kind = EScene::Advance;
	Out.Duration = 1.0;
	auto Add = [this, &Out](kbu::PlayerId Player, int32 From, int32 To)
	{
		const double Sec = 0.3 + FMath::Max(1, To - From) * FVector2D::Distance(Base(0), Base(1)) / JogCmPerSec;
		Out.Runners.push_back({Player, From, To, false, 0.3, Sec, 0.0});
		Out.Runners.back().Lead = From > 0 && LeadWho[From - 1] == Player ? Leads[From - 1] : 0.0;
		Out.Duration = FMath::Max(Out.Duration, Sec + 0.5);
	};
	for (const GameEvent& E : Out.Events)
	{
		if (E.type == EventType::RunnerAdvance)
		{
			const auto& D = std::get<RunnerAdvanceData>(E.data);
			if (D.from != kBatter || D.to == 1) // 승부치기 주자는 처음부터 2루에 있다
			{
				Add(D.runner, D.from, D.to);
			}
		}
		else if (E.type == EventType::Run)
		{
			const kbu::PlayerId Runner = std::get<RunData>(E.data).runner;
			for (int32 B = 0; B < 3; ++B)
			{
				if (State.Bases[B] == Runner)
				{
					Add(Runner, B + 1, kHomePlate);
				}
			}
		}
	}
}

void FKbuReplay::EndScene()
{
	if (Scene->Kind == EScene::Play)
	{
		// 주자는 화면에서 실제로 움직인 대로 옮긴다. 이벤트와 맞는지는 다음 장면의 Check 가 본다
		for (const FRunner& R : Scene->Runners)
		{
			if (R.From >= 1 && State.Bases[R.From - 1] == R.Player)
			{
				State.Bases[R.From - 1] = {};
			}
		}
		for (const FRunner& R : Scene->Runners)
		{
			if (!R.bOut && R.To >= 1 && R.To <= 3)
			{
				State.Bases[R.To - 1] = R.Player;
			}
			if (R.From == 0)
			{
				State.Batter = {};
			}
		}
	}
	for (const GameEvent& E : Scene->Events)
	{
		Apply(E);
	}
	Scene.reset();
}

void FKbuReplay::Apply(const GameEvent& E)
{
	Log.push_back(E);
	Boxes.OnEvent(E);
	switch (E.type)
	{
	case EventType::GameStart:
		GameInfo = std::get<GameStartData>(E.data);
		break;
	case EventType::LineupSet:
	{
		const auto& D = std::get<LineupData>(E.data);
		for (int32 I = 0; I < 9; ++I)
		{
			if (D.positions[I] != kbu::domain::Position::DesignatedHitter)
			{
				Defense[D.team][Idx(D.positions[I])] = D.order[I];
			}
		}
		Defense[D.team][0] = D.pitcher;
		break;
	}
	case EventType::InningStart:
		State.Inning = E.snap.inning;
		State.bTop = E.snap.half == Half::Top;
		State.Batter = E.snap.batter;
		State.Pitcher = E.snap.pitcher;
		break;
	case EventType::InningEnd:
		State.Outs = State.Balls = State.Strikes = 0;
		State.Bases = {};
		State.Batter = {};
		break;
	case EventType::PitchResult:
		switch (std::get<PitchResultData>(E.data).call)
		{
		case PitchCall::Ball: ++State.Balls; break;
		case PitchCall::Foul: State.Strikes = FMath::Min(State.Strikes + 1, FMath::Max(2, State.Strikes)); break;
		case PitchCall::CalledStrike:
		case PitchCall::SwingingStrike:
		case PitchCall::FoulTip:
		case PitchCall::FoulBunt: ++State.Strikes; break;
		default: break;
		}
		break;
	case EventType::PitchClockViolation:
		++(std::get<ClockViolationData>(E.data).penalty == PitchCall::Ball ? State.Balls : State.Strikes);
		break;
	case EventType::RunnerAdvance:
		if (!Scene || Scene->Kind != EScene::Play)
		{
			const auto& D = std::get<RunnerAdvanceData>(E.data);
			if (D.from >= 1 && State.Bases[D.from - 1] == D.runner)
			{
				State.Bases[D.from - 1] = {};
			}
			State.Bases[D.to - 1] = D.runner;
		}
		break;
	case EventType::Run:
	{
		++State.Score[State.BattingTeam()];
		const kbu::PlayerId Runner = std::get<RunData>(E.data).runner;
		if (!Scene || Scene->Kind != EScene::Play)
		{
			for (auto& B : State.Bases)
			{
				B = B == Runner ? kbu::PlayerId{} : B;
			}
		}
		break;
	}
	case EventType::Out:
		++State.Outs;
		break;
	case EventType::PlateAppearanceEnd:
		State.Balls = State.Strikes = 0;
		State.Batter = {};
		break;
	case EventType::Substitution:
	{
		const auto& D = std::get<SubstitutionData>(E.data);
		if (D.kind == SubKind::PinchRunner)
		{
			for (auto& B : State.Bases)
			{
				B = B == D.out ? D.in : B;
			}
		}
		if (D.position != kbu::domain::Position::DesignatedHitter)
		{
			Defense[D.team][Idx(D.position)] = D.in;
		}
		State.Batter = State.Batter == D.out ? D.in : State.Batter;
		State.Pitcher = State.Pitcher == D.out && D.kind == SubKind::Pitcher ? D.in : State.Pitcher;
		break;
	}
	case EventType::GameEnd:
		bGameOver = true;
		break;
	default:
		break;
	}
}

void FKbuReplay::Check(const GameEvent& E)
{
	if (E.type == EventType::GameStart || E.type == EventType::LineupSet || E.type == EventType::InningStart)
	{
		return; // 이 이벤트가 상태를 정한다
	}
	const EventSnapshot& S = E.snap;
	// 3아웃 뒤, 끝내기로 경기가 끝난 뒤의 주자는 코어가 옮기지 않는다 (끝내기 때 남은 주자는 코어 스냅샷에서 빠진다)
	const bool bBases = S.outs >= 3 || E.type == EventType::GameEnd || State.Bases == S.bases;
	if (State.Inning != S.inning || State.bTop != (S.half == Half::Top) || State.Outs != S.outs || State.Balls != S.balls ||
		State.Strikes != S.strikes || State.Score[0] != S.scoreAway || State.Score[1] != S.scoreHome || !bBases)
	{
		Errors.Add(FString::Printf(
			TEXT("이벤트 %u(%s): 화면 %d회 %d아웃 %d-%d 점수 %d:%d 주자 %d%d%d / 코어 %d회 %d아웃 %d-%d 점수 %d:%d 주자 %d%d%d"),
			E.seq, *KbuToFString(std::string(EventTypeName(E.type))), State.Inning, State.Outs, State.Balls, State.Strikes,
			State.Score[0], State.Score[1], State.Bases[0].IsValid(), State.Bases[1].IsValid(), State.Bases[2].IsValid(),
			S.inning, S.outs, S.balls, S.strikes, S.scoreAway, S.scoreHome, S.bases[0].IsValid(), S.bases[1].IsValid(),
			S.bases[2].IsValid()));
		State.Inning = S.inning;
		State.bTop = S.half == Half::Top;
		State.Outs = S.outs;
		State.Balls = S.balls;
		State.Strikes = S.strikes;
		State.Score[0] = S.scoreAway;
		State.Score[1] = S.scoreHome;
		State.Bases = S.bases;
	}
	State.Batter = S.batter;
	State.Pitcher = S.pitcher;
	Defense[1 - State.BattingTeam()][0] = S.pitcher;
}

FVector2D FKbuReplay::Along(const std::vector<FWaypoint>& Route, int32 Fielder, double T)
{
	for (std::size_t I = 1; I < Route.size(); ++I)
	{
		if (T < Route[I].T)
		{
			const double Begin = I == 1 ? FMath::Min(ReactSec, Route[1].T * 0.5) : Route[I - 1].T;
			return FMath::Lerp(Route[I - 1].Pos, Route[I].Pos, Ease(T - Begin, FMath::Max(Route[I].T - Begin, 0.01), 0.35, 0.3));
		}
	}
	return Route.empty() ? Spot(Fielder) : Route.back().Pos;
}

FVector2D FKbuReplay::RunnerPos(const FRunner& R, double T, double BoxX)
{
	const double Part = Ease(T - R.Start, FMath::Max(R.Arrive - R.Start, 0.01), 0.5, R.bThrough || R.bOut || R.bSlide ? 0.0 : 0.4);
	if (R.To <= R.From)
	{
		const FVector2D BatterBox(BoxX, 0.0);
		return R.From == 0 ? BatterBox : FMath::Lerp(Base(R.From) + (Base(R.From + 1) - Base(R.From)).GetSafeNormal() * R.Lead, Base(R.From), Part);
	}
	const FVector2D BatterBox(BoxX, 0.0);
	auto Point = [&BatterBox](int32 B) { return B == 0 ? BatterBox : Base(B); };
	double Total = 0.0;
	for (int32 B = R.From; B < R.To; ++B)
	{
		Total += FVector2D::Distance(Point(B), Point(B + 1));
	}
	const double Lead = R.bTagUp ? FMath::Max(0.0, R.Lead - 450.0 * FMath::Clamp(T, 0.0, R.Start)) : R.Lead;
	double Run = FMath::Lerp(Lead, Total, Part);
	if (R.MaxSpeed > 0.0)
	{
		Run = FMath::Min(Run, R.MaxSpeed * FMath::Clamp(T - R.Start, 0.0, R.Arrive - R.Start));
	}
	for (int32 B = R.From; B < R.To; ++B)
	{
		const double Leg = FVector2D::Distance(Point(B), Point(B + 1));
		if (Run <= Leg)
		{
			// 1루로는 파울 쪽 길로 달린다 (공을 받는 1루수와 부딪치지 않게)
			const double Lane = B == 0 ? 45.0 * FMath::SmoothStep(0.5, 0.9, Run / Leg) : 0.0;
			return FMath::Lerp(Point(B), Point(B + 1), Run / Leg) + FVector2D(0.7071, -0.7071) * Lane;
		}
		Run -= Leg;
	}
	if (R.bThrough && T > R.Arrive)
	{
		const FVector2D Dir = (Base(R.To) - Base(R.To - 1)).GetSafeNormal();
		if (R.To == kHomePlate) // 홈을 밟고 그대로 지나간다
		{
			return Base(R.To) + Dir * 420.0 * (1.0 - FMath::Square(1.0 - FMath::Min((T - R.Arrive) / 1.3, 1.0)));
		}
		const double K = FMath::Min((T - R.Arrive) / 2.2, 1.0);
		return Base(R.To) + Dir * 400.0 * FMath::Sin(UE_DOUBLE_PI * K) + (R.To == 1 ? FVector2D(0.7071, -0.7071) * 45.0 * (1.0 - K) : FVector2D::ZeroVector);
	}
	return Base(R.To);
}

std::optional<FVector> FKbuReplay::PlateSpot() const
{
	return Scene && Scene->Kind == EScene::Pitch && Scene->Pitch ? std::optional<FVector>(ToVec(Scene->Pitch->At(Scene->Pitch->FlightSec()))) : std::nullopt;
}

FVector FKbuReplay::BallAt(double T) const
{
	const FVector Mound = InHand(Picture.Fielders[0].Pos);
	switch (Scene->Kind)
	{
	case EScene::Pitch:
	{
		const FVector Release = ToVec(Scene->Pitch->At(0.0));
		return T < WindupSec ? FMath::Lerp(Mound, Release, FMath::Square(T / WindupSec)) : ToVec(Scene->Pitch->At(T - WindupSec));
	}
	case EScene::Result:
		return T < 1.2 || Scene->bStay ? CatcherMitt : MoveTo(CatcherMitt, Mound, T - 1.2, 0.8);
	case EScene::Play:
	{
		const PlayScript& S = *Scene->Script;
		FVector At = Mound;
		double Held = 0.0; // 이때부터 야수가 들고 있다
		int32 Holder = 0;
		bool bInAir = S.caught; // 땅에 닿기 전에 글러브에 닿는다 (잡지 못한 직선타 포함)
		if (Scene->Ball)
		{
			Held = Scene->Ball->EndSec();
			bInAir = bInAir || Scene->Ball->At(Held).z > HandZ;
			Holder = S.hasFielder ? Idx(S.fieldedBy) : 0;
			if (T < Held || S.homeRun)
			{
				FVector P = ToVec(Scene->Ball->At(T));
				if (bInAir && !S.homeRun && !Scene->bDive && !Scene->bJump) // 잡는 높이와 손 높이의 차이만 마지막 순간에 잇는다
				{
					const double K = FMath::Clamp(1.0 - (Held - T) / GloveSec, 0.0, 1.0);
					P.Z += (HandZ - Scene->Ball->At(Held).z) * K;
				}
				return P;
			}
		}
		else if (!S.ballPath.empty())
		{
			const ScriptPoint& Last = S.ballPath.back();
			Held = S.hasFielder ? FMath::Max(S.fieldSec, Last.tSec) : Last.tSec;
			Holder = S.hasFielder ? Idx(S.fieldedBy) : Idx(kbu::domain::Position::Catcher);
			if (T < Held)
			{
				At = FVector(S.ballPath.front().x, S.ballPath.front().y, S.ballPath.front().z);
				for (std::size_t I = 1; I < S.ballPath.size(); ++I)
				{
					const ScriptPoint& A = S.ballPath[I - 1];
					const ScriptPoint& B = S.ballPath[I];
					if (T >= A.tSec)
					{
						const double K = FMath::Clamp((T - A.tSec) / FMath::Max(B.tSec - A.tSec, 0.01), 0.0, 1.0);
						At = FMath::Lerp(FVector(A.x, A.y, A.z), FVector(B.x, B.y, B.z), K);
					}
				}
				return At;
			}
		}
		for (const ScriptThrow& Throw : S.throws)
		{
			if (T < Throw.releaseSec)
			{
				break;
			}
			if (T < Throw.arriveSec)
			{
				return MoveTo(InHand(RoutePos(Idx(Throw.from), Throw.releaseSec)), InHand(RoutePos(Idx(Throw.to), Throw.arriveSec)),
					T - Throw.releaseSec, Throw.arriveSec - Throw.releaseSec);
			}
			Holder = Idx(Throw.to);
		}
		FVector Hand = InHand(RoutePos(Holder, T));
		const double Lift = Scene->bDive ? 1.0 : Scene->bJump ? 0.45 : GloveSec;
		if ((!bInAir || Scene->bDive || Scene->bJump) && S.hasFielder && Holder == Idx(S.fieldedBy) && T < Held + Lift) // 땅에서 주워 든다
		{
			Hand.Z = FMath::Lerp(Scene->bDive || Scene->bJump ? Scene->Ball->At(Held).z : 4.0, HandZ, (T - Held) / Lift);
		}
		return T < Scene->PlayEnd || Holder == 0 ? Hand : MoveTo(InHand(RoutePos(Holder, Scene->PlayEnd)), Mound, T - Scene->PlayEnd, Scene->ReturnSec);
	}
	default:
		return Scene->bStay ? CatcherMitt : Mound;
	}
}

double FKbuReplay::BoxX() const
{
	using kbu::domain::BatSide;
	using kbu::domain::Hand;
	if (!State.Batter.IsValid())
	{
		return -BoxCm;
	}
	const BatSide Side = Pack.GetPlayer(State.Batter).bats;
	const bool bLefty = State.Pitcher.IsValid() && Pack.GetPlayer(State.Pitcher).throws == Hand::Left;
	return Side == BatSide::Left || (Side == BatSide::Switch && !bLefty) ? BoxCm : -BoxCm;
}

void FKbuReplay::SetSwing(PitchCall Call)
{
	if (bSwingKnown)
	{
		return;
	}
	bSwingKnown = true;
	bBunt = Call == PitchCall::FoulBunt || (Call == PitchCall::InPlay && !Scripts.empty() && Scripts.front().bunt);
	PitchCalled = Call;
	if (Call == PitchCall::SwingingStrike || Call == PitchCall::Foul || Call == PitchCall::FoulTip || Call == PitchCall::InPlay)
	{
		// 사람의 타격 결과는 공이 닿은 뒤에야 온다. 그때는 맞기 직전부터 보여 준다
		SinceSwing = FMath::Min(SincePlate + SwingSec, SwingSec * 0.6);
	}
}

void FKbuReplay::UpdateMotion(double DeltaSec)
{
	SinceSwing += DeltaSec;
	SinceRelease = Scene && Scene->Kind == EScene::Pitch ? SceneTime - WindupSec : SinceRelease + DeltaSec;
	for (std::size_t I = 0; I < Events.size() && !bSwingKnown && Events[I].type != EventType::PitchThrown; ++I)
	{
		if (Events[I].type == EventType::PitchResult)
		{
			SetSwing(std::get<PitchResultData>(Events[I].data).call);
		}
	}
}

// 투수가 공을 던질 때까지 리드하고, 공이 포수에게 가면 돌아온다
void FKbuReplay::UpdateLeads(double DeltaSec)
{
	for (int32 B = 0; B < 3; ++B)
	{
		if (LeadWho[B] != State.Bases[B])
		{
			LeadWho[B] = State.Bases[B];
			Leads[B] = 0.0;
		}
		if (!LeadWho[B].IsValid())
		{
			continue;
		}
		const bool bMoves = std::any_of(Scene->Runners.begin(), Scene->Runners.end(), [B](const FRunner& R) { return R.From == B + 1; });
		double Target = 0.0;
		double Speed = 260.0;
		switch (Scene->Kind)
		{
		case EScene::Pitch: Target = LeadCm[B] + (SceneTime > WindupSec - 0.3 ? SecondaryCm : 0.0); break;
		case EScene::Hold: Target = Scene->bCut || Scene->bBreak ? 0.0 : LeadCm[B]; break;
		case EScene::Result: Target = SceneTime < 1.6 && Scene->Duration > 1.6 ? 60.0 : LeadCm[B]; break;
		case EScene::Play: Speed = Scene->Script->kind == PlayKind::Pickoff && B == 0 ? (SceneTime > 0.25 ? 550.0 : 0.0) : 320.0; break;
		default: break;
		}
		Leads[B] = bMoves ? 0.0 : FMath::FInterpConstantTo(Leads[B], Target, DeltaSec, Speed); // 뛰는 주자의 리드는 장면이 갖고 있다
	}
}

void FKbuReplay::UpdateView(double DeltaSec)
{
	if (!Scene)
	{
		Picture.bBall = Picture.bBall && !bGameOver;
		if (SincePlate < 0.5) // 타자의 결정을 기다리는 동안 공은 포수 미트로 들어간다
		{
			Picture.Ball = FMath::Lerp(Picture.Ball, CatcherMitt, FMath::Clamp(DeltaSec / FMath::Max(0.05 - SincePlate, 0.001), 0.0, 1.0));
		}
		return;
	}
	const bool bPlay = Scene->Kind == EScene::Play;
	// 코어가 앞서 있으면 다음 플레이의 수비 시작 위치(수비 대형 포함)로 미리 움직인다
	const PlayScript* Ahead = nullptr;
	if (!bPlay && !Scripts.empty() && (Events.empty() || Scripts.front().anchorSeq <= Events.front().seq + 2))
	{
		Ahead = &Scripts.front();
	}
	const auto& Team = Defense[1 - State.BattingTeam()];
	for (int32 I = 0; I < 9; ++I)
	{
		FKbuPawnView& F = Picture.Fielders[I];
		F.Player = Team[I];
		F.bVisible = F.Player.IsValid();
		F.Act = EKbuAct::None;
		if (Scene->bCut)
		{
			F.Pos = Spot(I);
		}
		else if (bPlay && SceneTime < Scene->PlayEnd)
		{
			F.Pos = RoutePos(I, SceneTime);
		}
		else
		{
			const FVector2D Target = Ahead ? FVector2D(Ahead->fielders[I].startX, Ahead->fielders[I].startY) : Spot(I);
			const FVector2D To = Target - F.Pos;
			const double Far = To.Size();
			BackSpeed[I] = FMath::Min3(BackSpeed[I] + BackAccel * DeltaSec, ReturnCmPerSec, FMath::Sqrt(2.0 * BackAccel * Far) + 10.0); // 속도를 붙였다가 멈춘다
			const double Step = BackSpeed[I] * DeltaSec;
			F.Pos = Far <= Step ? Target : F.Pos + To.GetSafeNormal() * Step;
			BackSpeed[I] = Far <= Step ? 0.0 : BackSpeed[I];
		}
	}
	Picture.Batter = {State.Batter, FVector2D(BoxX(), 0.0), State.Batter.IsValid()};
	UpdateLeads(DeltaSec);
	for (int32 B = 0; B < 3; ++B)
	{
		const FVector2D Way = (Base(B + 2) - Base(B + 1)).GetSafeNormal();
		Picture.Runners[B] = {State.Bases[B], Base(B + 1) + Way * Leads[B], State.Bases[B].IsValid()};
		if (Leads[B] > 1.0)
		{
			Picture.Runners[B].Act = EKbuAct::Lead;
			Picture.Runners[B].Toward = Spot(0);
		}
	}
	for (const FRunner& R : Scene->Runners)
	{
		FKbuPawnView& P = R.From == 0 ? Picture.Batter : Picture.Runners[R.From - 1];
		const bool bGone = SceneTime > R.Arrive + 1.0 && (R.bOut || R.To == kHomePlate);
		P = {R.Player, RunnerPos(R, SceneTime, BoxX()), !bGone};
	}
	double Nearest[13];
	std::fill(std::begin(Nearest), std::end(Nearest), 1e9);
	for (const FAct& A : Scene->Acts)
	{
		const double Clock = SceneTime - A.Key;
		if (Clock >= -A.Before && Clock <= A.After && FMath::Abs(Clock) < Nearest[A.Who])
		{
			Nearest[A.Who] = FMath::Abs(Clock);
			FKbuPawnView& P = A.Who < 9 ? Picture.Fielders[A.Who] : A.Who == 9 ? Picture.Batter : Picture.Runners[A.Who - 10];
			P.Act = A.Kind;
			P.ActClock = Clock;
			P.Toward = A.Toward;
		}
	}
	Picture.bBall = Scene->bBall && !(bPlay && Scene->Script->homeRun && SceneTime >= Scene->PlayEnd); // 홈런 공은 돌아오지 않는다
	Picture.Ball = BallAt(SceneTime);
}