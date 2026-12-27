#include "KbuInput.h"

#include <algorithm>
#include <cmath>

using namespace kbu::match;

namespace
{
constexpr double Sweet = 0.85;        // 미터의 초록 칸
constexpr double PinRush = 0.8;       // 핀포인트 전력 투구: 이만큼 빨리 그린다
constexpr double PinMissCm = 0.8;     // 당긴 방향이 1도 벗어날 때 공이 옆으로 가는 거리
constexpr double TakeAfterSec = 0.25; // 공이 지나간 뒤 이만큼 지나면 지켜본 것
const TCHAR* SlotKeys[] = {TEXT("W"), TEXT("A"), TEXT("S"), TEXT("D"), TEXT("Z"), TEXT("X"), TEXT("C")};
// 주 구종부터 S D A W Z X C (패드: 아래 오른쪽 왼쪽 위 RB). 값은 SlotKeys 자리
const int32 ArsenalSlot[] = {2, 3, 1, 0, 4, 5, 6};
const TCHAR* Positions[] = {TEXT("투"), TEXT("포"), TEXT("1루"), TEXT("2루"), TEXT("3루"), TEXT("유"), TEXT("좌"), TEXT("중"), TEXT("우"), TEXT("지명")};
} // namespace

FKbuInput::FKbuInput(TSharedRef<FKbuMatch> InMatch, const FKbuPlaySettings& InSettings) : Settings(InSettings), Match(InMatch)
{
}

FString FKbuInput::Name(kbu::PlayerId Id) const
{
	return Id.IsValid() ? KbuToFString(Match->Pack().GetPlayer(Id).nameKo) : TEXT("-");
}

FString FKbuInput::Line(kbu::PlayerId Id) const
{
	using namespace kbu::domain;
	const Player& P = Match->Pack().GetPlayer(Id);
	if (P.CanPitch())
	{
		return FString::Printf(TEXT("%s  %s  구위 %d 제구 %d 체력 %d"), *Name(Id), P.throws == Hand::Left ? TEXT("좌투") : TEXT("우투"),
			P.Pit(PitAttr::Stf), P.Pit(PitAttr::Ctl), P.Pit(PitAttr::Sta));
	}
	return FString::Printf(TEXT("%s  %s  컨택 %d 파워 %d 주력 %d"), *Name(Id), Positions[PositionIndex(P.primaryPosition)],
		(P.Bat(BatAttr::ConL) + P.Bat(BatAttr::ConR)) / 2, (P.Bat(BatAttr::PowL) + P.Bat(BatAttr::PowR)) / 2, P.Bat(BatAttr::Spd));
}

bool FKbuInput::SwingOpen() const
{
	return Request && Request->kind == RequestKind::Swing && !bSwingDone && Match->Replay().PitchSeq() == Match->LastPitch();
}

double FKbuInput::TimeScale() const
{
	return Request && Request->kind == RequestKind::Swing ? 1.0 / FMath::Max(Settings.Slow, 1.0) : 1.0;
}

void FKbuInput::Tick(double RealSec)
{
	InteractiveGame& Game = Match->Game();
	const auto Pending = Game.Pending();
	if (!Pending)
	{
		Request.reset();
	}
	else if (!Request || Request->seq != Pending->seq)
	{
		// 앞 장면을 다 보여 준 뒤에 묻는다. 타격은 투구가 화면에 나오는 순간부터
		const bool bShown = Pending->kind == RequestKind::Swing ? Match->Replay().PitchSeq() == Match->LastPitch() : Match->Replay().CaughtUp();
		Request.reset();
		if (bShown && Match->Received(Pending->seq))
		{
			Begin(*Pending);
			FollowOrder();
		}
	}

	if (Request && Request->kind == RequestKind::PaStart && !bPaused && !bMenu && !(Gate && Gate(*Request)))
	{
		Answered(Game.SubmitAi(Request->seq));
	}
	const bool bPin = Request && Request->kind == RequestKind::Pitch && Settings.Pitch == EKbuPitchKind::Pinpoint;
	if (!bPin && Pin.Phase() != EKbuPin::Result && Pin.Phase() != EKbuPin::Off) // AI 에게 맡겼거나 방식을 바꿨다
	{
		Pin.Close();
	}
	if (!bMenu)
	{
		if (bPin)
		{
			Pin.Lean((bBehindArm ? -1.0 : 1.0) * Cursor.X * 0.45); // 화면에서 노린 쪽으로 고리가 간다
		}
		if (Pin.Tick(RealSec, Stick))
		{
			SubmitPitch(Pin.Score().Quality);
		}
	}
	if (Request && Settings.Pitch != EKbuPitchKind::Pinpoint && Request->kind == RequestKind::Pitch && (Meter == EMeter::Power || Meter == EMeter::Accuracy))
	{
		MeterTime += RealSec;
		// 멈추지 않고 끝까지 가면 실투
		if (Meter == EMeter::Power && MeterPos() >= 1.0)
		{
			if (Settings.Pitch == EKbuPitchKind::Meter3)
			{
				Power = 1.0;
				Meter = EMeter::Accuracy;
				MeterTime = 0.0;
			}
			else
			{
				SubmitPitch(0.05);
			}
		}
		else if (Meter == EMeter::Accuracy && MeterPos() <= 0.0)
		{
			SubmitPitch(0.5 * FMath::Clamp(1.0 - FMath::Abs(Power - Sweet) / 0.35, 0.0, 1.0));
		}
	}
	if (SwingOpen() && Match->Replay().PlateClock() > TakeAfterSec)
	{
		SubmitSwing(SwingChoice::Take, 0.0);
	}

	// 화면 내용
	Shown = FKbuPrompt();
	if (bMenu)
	{
		Shown.Title = TEXT("작전");
		Shown.Lines.Add(TEXT("[Enter] 선택  [Tab] 닫기  다음 투구와 타석부터 적용됩니다"));
		static const TCHAR* Kinds[] = {TEXT("투수 교체"), TEXT("마운드 방문"), TEXT("대타"), TEXT("대주자"), TEXT("고의4구"), TEXT("번트"), TEXT("도루"), TEXT("견제")};
		for (const TacticOrder& O : Game.Orders())
		{
			Shown.Lines.Add(FString::Printf(TEXT("대기 중: %s %s"), Kinds[static_cast<int32>(O.kind)], O.player.IsValid() ? *Name(O.player) : TEXT("")));
		}
	}
	else if (Request)
	{
		switch (Request->kind)
		{
		case RequestKind::Pitch:
			ShowPitch();
			break;
		case RequestKind::Swing:
			ShowSwing();
			break;
		case RequestKind::Pitching:
		{
			const PitchingPrompt& P = Request->pitching;
			Shown.Title = FString::Printf(TEXT("투수 운용: %s"), *Name(P.current));
			Shown.Lines.Add(FString::Printf(TEXT("투구 수 %d, 피로 %.0f%%, 실점 %d"), P.pitches, P.fatigue * 100.0, P.runsAllowed));
			break;
		}
		case RequestKind::Sub:
			Shown.Title = Request->sub.kind == SubKindPrompt::PinchRunner ? FString::Printf(TEXT("대주자 (%d루)"), Request->sub.base)
																		 : FString::Printf(TEXT("대타 (%s 타석)"), *Name(Request->sub.current));
			break;
		case RequestKind::IntentionalWalk:
			Shown.Title = TEXT("AI 가 고의4구를 추천합니다");
			break;
		case RequestKind::Bunt:
			Shown.Title = TEXT("AI 가 번트 작전을 추천합니다");
			break;
		case RequestKind::Advance:
		{
			const AdvancePrompt& A = Request->advance;
			Shown.Title = FString::Printf(TEXT("주루: %s, %d루에서 %s"), *Name(A.runner), A.from,
				A.target >= kHomePlate ? TEXT("홈으로") : *FString::Printf(TEXT("%d루로"), A.target));
			Shown.Lines.Add(FString::Printf(TEXT("%s, 세이프 확률 약 %.0f%%"), A.kind == AdvanceKind::TagUp ? TEXT("태그업") : TEXT("한 베이스 더"), A.safeProb * 100.0));
			break;
		}
		case RequestKind::PaStart:
			Shown.Title = bPaused ? TEXT("일시정지 (P 로 계속, Tab 으로 작전)") : TEXT("");
			break;
		}
	}
	for (const FOption& O : Options)
	{
		Shown.Options.Add(O.Label);
	}
	Shown.Selected = Selected;
}

void FKbuInput::Begin(const DecisionRequest& R)
{
	Request = R;
	LastState = R.state;
	Meter = EMeter::Idle;
	MeterTime = 0.0;
	bSwingDone = false;
	if (R.kind == RequestKind::Pitch)
	{
		Arsenal = static_cast<int32>(R.pitch.suggestion.arsenalIndex);
		bPicked = false;
		Pin.Close();
		Cursor = FVector2D(R.pitch.suggestion.targetX, R.pitch.suggestion.targetZ);
	}
	if (bMenu)
	{
		BuildMenu();
	}
	else
	{
		BuildOptions();
	}
}

bool FKbuInput::FollowOrder()
{
	if (!Request || (Request->kind != RequestKind::Pitching && Request->kind != RequestKind::Sub))
	{
		return false;
	}
	InteractiveGame& Game = Match->Game();
	const bool bArm = Request->kind == RequestKind::Pitching;
	const bool bRun = !bArm && Request->sub.kind == SubKindPrompt::PinchRunner;
	const OrderKind Want = bArm ? OrderKind::ChangePitcher : bRun ? OrderKind::PinchRun : OrderKind::PinchHit;
	const auto& Can = bArm ? Request->pitching.options : Request->sub.bench;
	const std::vector<TacticOrder> Orders = Game.Orders();
	const auto It = std::find_if(Orders.begin(), Orders.end(), [&](const TacticOrder& O) { return O.kind == Want && O.team == Request->team; });
	if (It == Orders.end() || std::find(Can.begin(), Can.end(), It->player) == Can.end())
	{
		return false;
	}
	Game.ClearOrders(Request->team);
	for (const TacticOrder& O : Orders)
	{
		if (O.team == Request->team && O.kind != Want)
		{
			Game.QueueOrder(O);
		}
	}
	const uint32 Seq = Request->seq;
	Answered(bArm ? Game.SubmitPitching(Seq, PitchingOrder{true, It->player, false}) : Game.SubmitSub(Seq, SubOrder{It->base, It->player}));
	return true;
}

void FKbuInput::Answered(bool bOk)
{
	if (Request && bOk)
	{
		++Counts[static_cast<int32>(Request->kind)];
	}
	Request.reset();
	Options.Reset();
	Selected = 0;
}

// 고르기만 하면 되는 요청의 목록
void FKbuInput::BuildOptions()
{
	Options.Reset();
	Selected = 0;
	if (!Request)
	{
		return;
	}
	const uint32 Seq = Request->seq;
	InteractiveGame& Game = Match->Game();
	auto Add = [this](const FString& Label, TFunction<bool()> Run)
	{
		Options.Add({Label, [this, Run = MoveTemp(Run)] { Answered(Run()); }});
	};
	switch (Request->kind)
	{
	case RequestKind::Pitching:
	{
		const PitchingPrompt& P = Request->pitching;
		Add(P.aiChange || P.mustChange ? FString::Printf(TEXT("AI 추천대로 (%s 등판)"), *Name(P.aiReliever)) : FString(TEXT("AI 추천대로 (마운드 방문)")),
			[&Game, Seq] { return Game.SubmitAi(Seq); });
		if (!P.mustChange)
		{
			Add(TEXT("그대로 간다"), [&Game, Seq] { return Game.SubmitPitching(Seq, PitchingOrder{}); });
			if (P.moundVisitAllowed)
			{
				Add(TEXT("마운드 방문"), [&Game, Seq] { return Game.SubmitPitching(Seq, PitchingOrder{false, kbu::PlayerId{}, true}); });
			}
		}
		for (const kbu::PlayerId Id : P.options)
		{
			Add(Line(Id), [&Game, Seq, Id] { return Game.SubmitPitching(Seq, PitchingOrder{true, Id, false}); });
		}
		break;
	}
	case RequestKind::Sub:
	{
		const SubPrompt& P = Request->sub;
		Add(FString::Printf(TEXT("AI 추천대로 (%s)"), *Name(P.aiChoice)), [&Game, Seq] { return Game.SubmitAi(Seq); });
		Add(TEXT("교체 안 함"), [&Game, Seq] { return Game.SubmitSub(Seq, SubOrder{}); });
		for (const kbu::PlayerId Id : P.bench)
		{
			Add(Line(Id), [&Game, Seq, Id, B = P.base] { return Game.SubmitSub(Seq, SubOrder{B, Id}); });
		}
		break;
	}
	case RequestKind::IntentionalWalk:
	case RequestKind::Bunt:
	case RequestKind::Advance:
	{
		const bool bRun = Request->kind == RequestKind::Advance;
		const bool bAi = bRun ? Request->advance.aiAttempt : Request->aiFlag;
		Add(bRun ? TEXT("간다") : TEXT("한다"), [&Game, Seq] { return Game.SubmitFlag(Seq, true); });
		Add(bRun ? TEXT("멈춘다") : TEXT("안 한다"), [&Game, Seq] { return Game.SubmitFlag(Seq, false); });
		Selected = bAi ? 0 : 1;
		break;
	}
	default:
		break;
	}
}

// 작전 창: 미리 내리는 지시와 상시 지시 (18 §3 M2)
void FKbuInput::BuildMenu()
{
	Options.Reset();
	Selected = 0;
	if (!LastState)
	{
		Options.Add({TEXT("닫기"), [this] { Press(EKbuButton::Menu); }});
		return;
	}
	InteractiveGame& Game = Match->Game();
	const GameState& S = *LastState;
	const ControlConfig Control = Game.Control();
	auto Order = [this, &Game](const FString& Label, const TacticOrder& O)
	{
		Options.Add({Label, [this, &Game, O] { Game.QueueOrder(O); }});
	};
	auto Toggle = [this, &Game](const FString& Label, TFunction<void(ControlConfig&)> Change)
	{
		Options.Add({Label, [this, &Game, Change = MoveTemp(Change)]
			{
				ControlConfig C = Game.Control();
				Change(C);
				Game.SetControl(C);
				const int32 Keep = Selected;
				BuildMenu();
				Selected = Keep;
			}});
	};
	const int32 Def = S.FieldingTeam();
	const int32 Off = S.BattingTeam();
	if (Control.tactics[Def])
	{
		const TeamState& T = S.teams[Def];
		static const TCHAR* Alignments[] = {TEXT("정상 수비"), TEXT("내야 전진"), TEXT("병살 대형"), TEXT("장타 방지")};
		Toggle(FString::Printf(TEXT("수비 대형: %s (누르면 바뀜)"), Alignments[static_cast<int32>(Control.alignment[Def])]), [Def](ControlConfig& C)
			{ C.alignment[Def] = static_cast<DefenseAlignment>((static_cast<int32>(C.alignment[Def]) + 1) % 4); });
		Toggle(Control.pickoffAi[Def] ? TEXT("AI 견제: 허용") : TEXT("AI 견제: 금지"), [Def](ControlConfig& C) { C.pickoffAi[Def] = !C.pickoffAi[Def]; });
		Order(TEXT("고의4구"), {OrderKind::IntentionalWalk, Def, {}, 0});
		Order(TEXT("견제"), {OrderKind::Pickoff, Def, {}, 0});
		Order(TEXT("마운드 방문"), {OrderKind::MoundVisit, Def, {}, 0});
		for (const kbu::PlayerId Id : Match->Pack().GetTeam(T.team).roster)
		{
			if (!T.IsInGame(Id) && !T.IsRemoved(Id) && Match->Pack().GetPlayer(Id).CanPitch())
			{
				Order(TEXT("투수 교체: ") + Line(Id), {OrderKind::ChangePitcher, Def, Id, 0});
			}
		}
	}
	if (Control.tactics[Off])
	{
		const TeamState& T = S.teams[Off];
		Toggle(Control.stealAi[Off] ? TEXT("AI 도루: 허용") : TEXT("AI 도루: 금지"), [Off](ControlConfig& C) { C.stealAi[Off] = !C.stealAi[Off]; });
		Order(TEXT("도루"), {OrderKind::Steal, Off, {}, 0});
		Order(TEXT("번트"), {OrderKind::Bunt, Off, {}, 0});
		for (const kbu::PlayerId Id : Match->Pack().GetTeam(T.team).roster)
		{
			if (T.IsInGame(Id) || T.IsRemoved(Id) || Match->Pack().GetPlayer(Id).role == kbu::domain::RegisteredRole::Pitcher)
			{
				continue;
			}
			Order(TEXT("대타: ") + Line(Id), {OrderKind::PinchHit, Off, Id, 0});
			for (int32 B = 1; B <= 3; ++B)
			{
				if (S.bases[B - 1])
				{
					Order(FString::Printf(TEXT("%d루 대주자: %s"), B, *Line(Id)), {OrderKind::PinchRun, Off, Id, B});
				}
			}
		}
	}
	Options.Add({TEXT("내린 지시 모두 취소"), [&Game]
		{
			Game.ClearOrders(kAway);
			Game.ClearOrders(kHome);
		}});
	Options.Add({TEXT("남은 경기 AI 에게 맡기기"), [this, &Game]
		{
			Game.DelegateAll();
			Press(EKbuButton::Menu);
		}});
}

void FKbuInput::Choose(int32 Option)
{
	if (Options.IsValidIndex(Option))
	{
		Selected = Option;
		const TFunction<void()> Run = Options[Option].Run; // 실행 중 목록이 바뀔 수 있다
		Run();
	}
}

void FKbuInput::Press(EKbuButton Button)
{
	if (Button == EKbuButton::Pause)
	{
		bPaused = !bPaused;
		return;
	}
	if (Button == EKbuButton::Menu)
	{
		bMenu = !bMenu;
		bMenu ? BuildMenu() : BuildOptions();
		return;
	}
	if (!Options.IsEmpty())
	{
		if (Button == EKbuButton::Up || Button == EKbuButton::Down)
		{
			Selected = (Selected + (Button == EKbuButton::Up ? Options.Num() - 1 : 1)) % Options.Num();
		}
		else if (Button == EKbuButton::Confirm || Button == EKbuButton::Action)
		{
			Choose(Selected);
		}
		else if (Button == EKbuButton::Ai && !bMenu && Request)
		{
			Answered(Match->Game().SubmitAi(Request->seq));
		}
		return;
	}
	if (!Request || bMenu)
	{
		return;
	}
	if (Request->kind == RequestKind::Pitch)
	{
		PressPitch(Button);
	}
	else if (Request->kind == RequestKind::Swing)
	{
		PressSwing(Button);
	}
}

// ---------------------------------------------------------------- 투구

double FKbuInput::MeterPeriod() const
{
	return bFullEffort ? 0.8 : 1.05;
}

double FKbuInput::MeterPos() const
{
	const double T = MeterTime / MeterPeriod();
	return Meter == EMeter::Accuracy ? FMath::Max(0.0, Power - T) : FMath::Min(1.0, T);
}

// 고른 구종의 둥근 판을 띄운다
void FKbuInput::OpenPin()
{
	const PitchPrompt& P = Request->pitch;
	Pin.Open(KbuToFString(Match->Pack().pitchTypes[P.arsenal[Arsenal].typeIndex].key), Match->Pack().GetPlayer(P.pitcher).throws == kbu::domain::Hand::Left, bFullEffort ? PinRush : 1.0);
}

void FKbuInput::PressPitch(EKbuButton Button)
{
	const bool bPin = Settings.Pitch == EKbuPitchKind::Pinpoint;
	if (Meter == EMeter::Done || (bPin && Pin.Busy()))
	{
		return;
	}
	if (Meter == EMeter::Idle)
	{
		const int32 Key = static_cast<int32>(Button) - static_cast<int32>(EKbuButton::Slot1);
		if (Key >= 0 && Key < 7)
		{
			int32 Slot = 0;
			while (ArsenalSlot[Slot] != Key)
			{
				++Slot;
			}
			if (Slot < static_cast<int32>(Request->pitch.arsenal.size()))
			{
				Arsenal = Slot;
				bPicked = true;
				if (Settings.Pitch == EKbuPitchKind::Classic) // 입력 실력 요소 없음 (능력치대로)
				{
					SubmitPitch(Match->Data().Params.inputMeterRefQuality);
				}
				else if (bPin)
				{
					OpenPin();
				}
			}
		}
		else if (Button == EKbuButton::Modifier)
		{
			bFullEffort = !bFullEffort;
			if (bPin && bPicked)
			{
				OpenPin();
			}
		}
		else if (Button == EKbuButton::Ai)
		{
			if (!bPin || !bPicked) // 핀포인트로 그리다 스틱이 눌려도 AI 에게 넘기지 않는다
			{
				Answered(Match->Game().SubmitAi(Request->seq));
			}
		}
		else if (bPin && Button == EKbuButton::Action) // 포수 사인대로
		{
			bPicked = true;
			OpenPin();
		}
		else if (Button == EKbuButton::Action && Settings.Pitch != EKbuPitchKind::Classic)
		{
			Meter = EMeter::Power;
			MeterTime = 0.0;
		}
		return;
	}
	if (Button != EKbuButton::Action)
	{
		return;
	}
	const double Pos = MeterPos();
	const double PowerQuality = 1.0 - FMath::Abs((Meter == EMeter::Power ? Pos : Power) - Sweet) / 0.35;
	if (Settings.Pitch == EKbuPitchKind::Meter2)
	{
		SubmitPitch(PowerQuality);
	}
	else if (Meter == EMeter::Power)
	{
		Power = Pos;
		Meter = EMeter::Accuracy;
		MeterTime = 0.0;
	}
	else
	{
		SubmitPitch(0.5 * FMath::Clamp(PowerQuality, 0.0, 1.0) + 0.5 * FMath::Clamp(1.0 - FMath::Abs(Pos - 0.08) / 0.2, 0.0, 1.0));
	}
}

void FKbuInput::SubmitPitch(double Quality)
{
	HumanPitch H;
	H.decision = Request->pitch.suggestion;
	H.decision.arsenalIndex = static_cast<decltype(H.decision.arsenalIndex)>(Arsenal);
	H.decision.targetX = Cursor.X;
	H.decision.targetZ = Cursor.Y;
	if (Settings.Pitch == EKbuPitchKind::Pinpoint) // 비스듬히 당기면 공도 그쪽으로 간다
	{
		const double Deg = Pin.Score().AngleDeg;
		H.decision.targetX += (bBehindArm ? -1.0 : 1.0) * FMath::Sign(Deg) * FMath::Clamp(FMath::Abs(Deg) - 6.0, 0.0, 25.0) * PinMissCm * Settings.Ease;
	}
	H.input.meterQuality = FMath::Clamp(1.0 - (1.0 - FMath::Clamp(Quality, 0.0, 1.0)) * Settings.Ease, 0.0, 1.0); // 난이도: 미터 오차 배율
	H.input.fullEffort = bFullEffort;
	Meter = EMeter::Done;
	++Done.Pitches;
	Done.Quality += H.input.meterQuality;
	Done.LastQuality = H.input.meterQuality;
	Answered(Match->Game().SubmitPitch(Request->seq, H));
}

bool FKbuInput::WantsPick() const
{
	return Request && Request->kind == RequestKind::Pitch && Meter == EMeter::Idle && (!bPicked || Settings.Pitch == EKbuPitchKind::Pinpoint);
}

EKbuButton FKbuInput::PitchButton(int32 ArsenalIndex)
{
	return static_cast<EKbuButton>(static_cast<int32>(EKbuButton::Slot1) + ArsenalSlot[FMath::Clamp(ArsenalIndex, 0, 6)]);
}

void FKbuInput::ShowPitch()
{
	const PitchPrompt& P = Request->pitch;
	Shown.Title = FString::Printf(TEXT("%s 상대,  피로 %.0f%%"), *Name(P.batter), P.fatigue * 100.0);
	for (int32 I = 0; I < FMath::Min(7, static_cast<int32>(P.arsenal.size())); ++I)
	{
		const auto& Def = Match->Pack().pitchTypes[P.arsenal[I].typeIndex];
		Shown.Types.Add({SlotKeys[ArsenalSlot[I]], KbuToFString(Def.key), KbuToFString(Def.nameKo), P.fastballKmh * Def.veloRatio, I == Arsenal, I == static_cast<int32>(P.suggestion.arsenalIndex)});
	}
	static const TCHAR* Help[] = {TEXT("[스페이스] 시작, 초록 칸에서 멈춤"), TEXT("[스페이스] 시작, 초록 칸, 파란 칸"), TEXT("[스페이스] 사인대로, 또는 구종 고르기"), TEXT("구종 키를 누르면 바로 던집니다")};
	const bool bDraw = Settings.Pitch == EKbuPitchKind::Pinpoint && bPicked;
	if (bDraw)
	{
		Shown.Lines.Add(FString(TEXT("[그리기] 모양대로 그린 뒤 아래로 당기기")) + (bFullEffort ? TEXT("  [F*] 전력") : TEXT("  [F] 전력")));
	}
	else
	{
		Shown.Lines.Add(FString(Help[static_cast<int32>(Settings.Pitch)]) + (bFullEffort ? TEXT("  [F*] 전력 투구") : TEXT("  [F] 전력 투구")) + TEXT("  [R] AI 추천"));
	}
	Shown.bZone = true;
	Shown.bPitching = true;
	Shown.Fatigue = P.fatigue;
	Shown.Target = Cursor;
	Shown.AiTarget = FVector2D(P.suggestion.targetX, P.suggestion.targetZ);
	Shown.ZoneHalfWidth = P.zone.halfWidthCm;
	Shown.ZoneBottom = P.zone.bottomCm;
	Shown.ZoneTop = P.zone.topCm;
	if (Settings.Pitch != EKbuPitchKind::Classic && Settings.Pitch != EKbuPitchKind::Pinpoint)
	{
		Shown.Meter = Meter == EMeter::Idle ? 0.0 : MeterPos();
		Shown.MeterPower = Meter == EMeter::Accuracy ? Power : -1.0;
		Shown.Sweet = Sweet;
		Shown.SweetHalf = 0.35 * (Settings.Pitch == EKbuPitchKind::Meter2 ? 0.25 : 0.2);
		Shown.bAccuracy = Settings.Pitch == EKbuPitchKind::Meter3;
	}
}

// ---------------------------------------------------------------- 타격

int32 FKbuInput::BuntDir() const
{
	return Cursor.X < -12.0 ? -1 : Cursor.X > 12.0 ? 1 : 0;
}

void FKbuInput::PressSwing(EKbuButton Button)
{
	const bool bCursor = Settings.Bat == EKbuBatKind::Cursor;
	if (Button >= EKbuButton::Type1 && Button <= EKbuButton::Type3)
	{
		SwingType = static_cast<int32>(Button) - static_cast<int32>(EKbuButton::Type1);
		return;
	}
	if (Button >= EKbuButton::Left && Button <= EKbuButton::Down)
	{
		ZoneGuess = Button == EKbuButton::Left ? 0 : Button == EKbuButton::Right ? 2 : 1;
		return;
	}
	if (!SwingOpen())
	{
		return;
	}
	if (Button == EKbuButton::Ai)
	{
		bSwingDone = true;
		Answered(Match->Game().SubmitAi(Request->seq));
		return;
	}
	if (Button == EKbuButton::Modifier && Request->swing.buntAllowed)
	{
		SubmitSwing(SwingChoice::Bunt, 0.0);
		return;
	}
	if (bCursor && (Button == EKbuButton::Slot2 || Button == EKbuButton::Slot3 || Button == EKbuButton::Slot4))
	{
		SwingType = Button == EKbuButton::Slot2 ? 2 : Button == EKbuButton::Slot3 ? 0 : 1;
	}
	else if (Button != EKbuButton::Action)
	{
		return;
	}
	SubmitSwing(SwingChoice::Swing, Match->Replay().PlateClock() * 1000.0 - Settings.LatencyMs / FMath::Max(Settings.Slow, 1.0));
}

void FKbuInput::SubmitSwing(SwingChoice Choice, double TimingMs)
{
	const SwingPrompt& P = Request->swing;
	HumanSwing H;
	H.choice = Choice;
	H.input.type = static_cast<kbu::match::SwingType>(SwingType);
	H.input.timingMs = TimingMs * Settings.Ease; // 난이도: 타이밍 오차 배율 (솜씨 기록은 실제 오차)
	if (Choice == SwingChoice::Bunt)
	{
		H.input.buntDir = BuntDir();
	}
	if (Choice == SwingChoice::Swing)
	{
		LastTiming = TimingMs;
		++Done.Swings;
		Done.OnTime += FMath::Abs(TimingMs) < 12.0 ? 1 : 0;
		Done.OffMs += FMath::Abs(TimingMs);
		Done.SignedMs += TimingMs;
		if (Settings.Bat != EKbuBatKind::Timing)
		{
			const bool bZone = Settings.Bat == EKbuBatKind::Zone;
			const double X = bZone ? (ZoneGuess - 1) * P.zone.halfWidthCm * 2.0 / 3.0 : Cursor.X; // 존 타격은 높이를 보지 않는다
			H.input.hasCursor = true;
			H.input.cursorDxCm = FMath::Clamp((X - P.pitch.plateX) * Settings.Ease, -80.0, 80.0);
			H.input.cursorDzCm = bZone ? 0.0 : FMath::Clamp((Cursor.Y - P.pitch.plateZ) * Settings.Ease, -80.0, 80.0);
		}
	}
	bSwingDone = true;
	Answered(Match->Game().SubmitSwing(Request->seq, H));
}

void FKbuInput::ShowSwing()
{
	const SwingPrompt& P = Request->swing;
	Shown.Title = FString::Printf(TEXT("%s 상대"), *Name(P.pitcher));
	if (Settings.Bat == EKbuBatKind::Cursor)
	{
		Shown.Lines.Add(TEXT("마우스로 공을 따라가며  [A] 파워  [S] 일반  [D] 컨택"));
	}
	else
	{
		Shown.Lines.Add(FString::Printf(TEXT("[스페이스] 스윙  [1%s] 일반  [2%s] 컨택  [3%s] 파워%s"), SwingType == 0 ? TEXT("*") : TEXT(""), SwingType == 1 ? TEXT("*") : TEXT(""), SwingType == 2 ? TEXT("*") : TEXT(""),
			Settings.Bat == EKbuBatKind::Zone ? TEXT("  [방향키] 노리는 칸") : TEXT("")));
	}
	if (P.buntAllowed)
	{
		static const TCHAR* Dirs[] = {TEXT("3루 쪽"), TEXT("투수 앞"), TEXT("1루 쪽")};
		Shown.Lines.Add(FString::Printf(TEXT("[F] 번트 (%s, 마우스 위치로 방향)"), Dirs[BuntDir() + 1]));
	}
	if (!std::isnan(LastTiming))
	{
		Shown.Lines.Add(FString::Printf(TEXT("직전 스윙 %+.0fms (%s)"), LastTiming,
			FMath::Abs(LastTiming) < 12.0 ? TEXT("정타") : LastTiming < 0.0 ? TEXT("빠름") : TEXT("늦음")));
	}
	Shown.bZone = true;
	Shown.Target = Cursor;
	Shown.ZoneHalfWidth = P.zone.halfWidthCm;
	Shown.ZoneBottom = P.zone.bottomCm;
	Shown.ZoneTop = P.zone.topCm;
	Shown.ZoneGuess = Settings.Bat == EKbuBatKind::Zone ? ZoneGuess : -1;
}
