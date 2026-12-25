// 다이아몬드 클럽 컨퀘스트 (docs/35, core club_conquest.hpp): 남한 육각형 지도 147칸, 팬은 1씩.
// 왼쪽 판: 제목 · 단계 탭(공격 › 보충 › 이동) · 지도 · 내 숫자 넷과 단계 안내. 오른쪽: 팬 늘리는 법, 목표 보상.
// 칸 그림은 data/ui/conquest (ChatGPT 시안 에셋), 본거지 구단 마크는 로컬 전용 data/logos/conquest (없으면 팀 로고).
// KbuUi.cpp 끝에서 포함한다 (KbuClubEvent.inl 뒤)

namespace
{
// ConquestOrgs 순서: KIA LG 한화 키움 NC 삼성 롯데 두산 SSG KT
const uint32 CqTeamColor[kbu::cards::kConquestTeams] = {0xEA0029, 0xC30A4B, 0xFF6600, 0x820024, 0x315288, 0x074CA1, 0x041E42, 0x131230, 0xCE0E2D, 0x231F20};
const TCHAR* const CqMarkFile[kbu::cards::kConquestTeams] = {TEXT("kia"), TEXT("lg"), TEXT("hanwha"), TEXT("kiwoom"), TEXT("nc"), TEXT("samsung"), TEXT("lotte"), TEXT("doosan"), TEXT("ssg"), TEXT("kt")};

const FSlateBrush* CqArt(const TCHAR* Name)
{
	return Picture(FString::Printf(TEXT("conquest/%s.png"), Name));
}

const FSlateBrush* CqMark(int32 Team)
{
	return Picture(FString::Printf(TEXT("../logos/conquest/%s.png"), CqMarkFile[FMath::Clamp(Team, 0, kbu::cards::kConquestTeams - 1)]));
}

bool CqHas(const FSlateBrush* B)
{
	return B && B->DrawAs != ESlateBrushDrawType::NoDrawType;
}

FString CqOrg(int32 Team)
{
	return UTF8_TO_TCHAR(kbu::cards::ConquestOrgs()[static_cast<size_t>(FMath::Clamp(Team, 0, kbu::cards::kConquestTeams - 1))]);
}

// 목표 한 줄 이름
FString CqGoalName(const kbu::cards::ConquestGoal& G)
{
	return G.all ? FString(TEXT("모든 칸 정복")) : G.fans > 0 ? FString::Printf(TEXT("팬 %d"), G.fans)
		: G.homes >= kbu::cards::kConquestTeams - 1 ? FString(TEXT("본거지 9개 모두")) : FString::Printf(TEXT("본거지 %d개"), G.homes);
}
} // namespace

// 목표 보상을 받고 알림 글에 붙인다
static FString CqClaim(kbu::cards::Club& Mine)
{
	FString Note;
	for (const int G : kbu::cards::ClaimConquestGoals(Mine))
	{
		const kbu::cards::ConquestGoal& Goal = kbu::cards::ConquestGoals()[static_cast<size_t>(G)];
		Note += FString::Printf(TEXT(" · 목표 %s 달성: %s"), *CqGoalName(Goal), *ClubRewardLine(Goal.reward));
	}
	return Note;
}

void SKbuUi::ClubCqTap(int32 Cell)
{
	kbu::cards::Club& Mine = *ClubRun().Mine;
	kbu::cards::Conquest& C = Mine.conquest;
	if (!C.active || Cell < 0 || Cell >= static_cast<int32>(C.owner.size()))
	{
		return;
	}
	const auto At = [](int32 I) { return static_cast<size_t>(I); };
	const bool bMine = C.owner[At(Cell)] == C.me;
	FString Msg;
	switch (C.phase)
	{
	case kbu::cards::ConquestPhase::Reinforce:
		if (!bMine)
		{
			Msg = TEXT("보충은 내 칸에만 놓을 수 있습니다");
		}
		else if (C.toPlace <= 0)
		{
			Msg = TEXT("놓을 팬이 없습니다 · Y로 이동 단계");
		}
		else
		{
			kbu::cards::ConquestPlace(C, Cell);
			Msg = FString::Printf(TEXT("팬 +1 · 남은 팬 %d"), C.toPlace) + CqClaim(Mine);
		}
		break;
	case kbu::cards::ConquestPhase::Attack:
	{
		if (bMine)
		{
			if (ClubCqFrom == Cell || C.fans[At(Cell)] < 2)
			{
				ClubCqFrom = -1;
				Msg = C.fans[At(Cell)] < 2 ? TEXT("팬이 2 이상인 칸에서만 공격합니다") : TEXT("");
			}
			else
			{
				ClubCqFrom = Cell;
			}
			break;
		}
		int32 From = ClubCqFrom;
		if (From < 0 || !kbu::cards::ConquestCanAttack(C, From, Cell)) // 옆의 내 칸 중 팬이 가장 많은 칸에서
		{
			From = -1;
			for (const int N : kbu::cards::ConquestNeighbors(Cell))
			{
				if (C.owner[At(N)] == C.me && C.fans[At(N)] >= 2 && (From < 0 || C.fans[At(N)] > C.fans[At(From)]))
				{
					From = N;
				}
			}
		}
		if (From < 0)
		{
			Msg = TEXT("옆에 팬 2 이상인 내 칸이 없습니다");
			break;
		}
		const int32 Send = kbu::cards::ConquestMaxSend(C, From);
		const int32 Def = C.fans[At(Cell)];
		const int32 HomeOf = kbu::cards::ConquestHomeOwner(Cell);
		switch (kbu::cards::ConquestAttack(C, From, Cell, Send))
		{
		case kbu::cards::AttackResult::Captured:
			ClubCqFrom = -1;
			Msg = FString::Printf(TEXT("칸을 차지했습니다 · 팬 %d 보내 %d 남음"), Send, C.fans[At(Cell)]) + CqClaim(Mine);
			break;
		case kbu::cards::AttackResult::TooFew:
			ClubCqFrom = From;
			Msg = FString::Printf(TEXT("팬이 모자랍니다 · 보낼 팬 %d, 지키는 팬 %d (더 많아야 차지)"), Send, Def);
			break;
		case kbu::cards::AttackResult::NeedGame:
			ClubCqFrom = -1;
			ClubKeep();
			ClubPickGame(4, CqOrg(HomeOf), 0);
			return;
		default:
			Msg = TEXT("공격할 수 없는 칸입니다");
			break;
		}
		break;
	}
	case kbu::cards::ConquestPhase::Move:
		if (!bMine)
		{
			Msg = TEXT("이동은 내 칸끼리만 됩니다");
		}
		else if (ClubCqFrom < 0 || ClubCqFrom == Cell)
		{
			ClubCqFrom = ClubCqFrom == Cell || C.fans[At(Cell)] < 2 ? -1 : Cell;
			if (C.fans[At(Cell)] < 2)
			{
				Msg = TEXT("팬이 2 이상인 칸에서만 옮깁니다 (1은 남김)");
			}
		}
		else if (kbu::cards::ConquestMove(C, ClubCqFrom, Cell))
		{
			Msg = FString::Printf(TEXT("팬 1 옮김 · 출발 칸 %d, 도착 칸 %d"), C.fans[At(ClubCqFrom)], C.fans[At(Cell)]);
			if (C.fans[At(ClubCqFrom)] < 2)
			{
				ClubCqFrom = -1;
			}
		}
		else
		{
			ClubCqFrom = C.fans[At(Cell)] >= 2 ? Cell : -1; // 옆 칸이 아니면 출발 칸을 바꾼다
		}
		break;
	}
	Session->Message = Msg;
	ClubKeep();
	Session->Touch();
}

void SKbuUi::ClubCqNext()
{
	kbu::cards::Club& Mine = *ClubRun().Mine;
	kbu::cards::Conquest& C = Mine.conquest;
	if (!C.active)
	{
		return;
	}
	const kbu::cards::ConquestPhase Was = C.phase;
	kbu::cards::ConquestNextPhase(C);
	ClubCqFrom = -1;
	FString Msg = Was == kbu::cards::ConquestPhase::Attack ? FString::Printf(TEXT("보충: 내 칸에 팬 %d을 1씩 놓으세요"), C.toPlace)
		: Was == kbu::cards::ConquestPhase::Reinforce ? FString(TEXT("이동: 내 칸끼리 팬을 옮기세요"))
		: FString::Printf(TEXT("AI 구단 차례를 마쳤습니다 · 턴 %d 공격"), C.turn);
	Session->Message = Msg + CqClaim(Mine);
	ClubKeep();
	Session->Touch();
}

TSharedRef<SWidget> SKbuUi::ClubConquest()
{
	FClubRun& R = ClubRun();
	kbu::cards::Club& Mine = *R.Mine;
	if (!Mine.conquest.active) // 처음 들어오면 새 지도
	{
		const int32 Maps = Mine.conquest.maps;
		Mine.conquest = kbu::cards::StartConquest(Mine.startTeam, kbu::random::DeriveSeed(Mine.seed, static_cast<uint64>(5000 + Maps)), Maps + 1);
		ClubCqFrom = -1;
		ClubKeep();
	}
	const kbu::cards::Conquest& C = Mine.conquest;
	const auto Data = Session->Data();
	const FLinearColor Dim = Hex(0x5B6878);
	const auto At = [](int32 I) { return static_cast<size_t>(I); };
	const int32 Cells = static_cast<int32>(C.owner.size());
	if (ClubCqFrom >= Cells || (ClubCqFrom >= 0 && C.owner[At(ClubCqFrom)] != C.me))
	{
		ClubCqFrom = -1;
	}

	// 지도 크기: 세로 MapH, 가로는 지도 비율대로
	const float MapH = 790.0f;
	const float MapW = MapH * kbu::cards::ConquestMapAspect();
	const float Hr = MapH * kbu::cards::ConquestMapHex(); // 육각형 반지름
	const float Tw = FMath::Sqrt(3.0f) * Hr;             // 칸 가로
	const float TileH = Tw * 215.0f / 178.0f;            // 그림 세로 (아래 그림자 포함)
	auto Pos = [&](int32 I) { const auto& K = kbu::cards::ConquestCells()[At(I)]; return FVector2D(K.x * MapW, K.y * MapH); };

	// 공격·이동으로 닿을 수 있는 칸 (노란 테두리)
	TSet<int32> Reach;
	for (int32 I = 0; I < Cells; ++I)
	{
		if (C.phase == kbu::cards::ConquestPhase::Attack)
		{
			if (ClubCqFrom >= 0 ? kbu::cards::ConquestCanAttack(C, ClubCqFrom, I)
				: (C.owner[At(I)] != C.me && std::any_of(kbu::cards::ConquestNeighbors(I).begin(), kbu::cards::ConquestNeighbors(I).end(), [&](int N) { return kbu::cards::ConquestCanAttack(C, N, I); })))
			{
				Reach.Add(I);
			}
		}
		else if (C.phase == kbu::cards::ConquestPhase::Move && ClubCqFrom >= 0 && C.owner[At(I)] == C.me && I != ClubCqFrom)
		{
			const auto& N = kbu::cards::ConquestNeighbors(ClubCqFrom);
			if (std::find(N.begin(), N.end(), I) != N.end())
			{
				Reach.Add(I);
			}
		}
	}

	TSharedRef<SConstraintCanvas> Map = SNew(SConstraintCanvas);
	auto Put = [&Map](TSharedRef<SWidget> W, float X, float Y, float Wd, float Ht)
	{
		Map->AddSlot().Anchors(FAnchors(0, 0)).Alignment(FVector2D(0, 0)).Offset(FMargin(X, Y, Wd, Ht))[W];
	};
	// 위에서 아래로 그려 아래 칸 그림자가 위 칸을 덮지 않게 (칸 목록이 이미 북→남)
	for (int32 I = 0; I < Cells; ++I)
	{
		const FVector2D P = Pos(I);
		const int32 O = C.owner[At(I)];
		const int32 HomeOf = kbu::cards::ConquestHomeOwner(I);
		const bool bHome = HomeOf >= 0;
		const TCHAR* TileArt = bHome ? TEXT("hex_home") : O < 0 ? TEXT("hex_empty") : O == C.me ? TEXT("hex_mine") : TEXT("hex_tint");
		const FLinearColor Tint = !bHome && O >= 0 && O != C.me ? FMath::Lerp(Hex(CqTeamColor[O]), FLinearColor::White, 0.45f) : FLinearColor::White; // AI 땅은 옅게, 내 땅(남색)이 눈에 띄게
		Put(SNew(SImage).Image(CqArt(TileArt)).ColorAndOpacity(Tint), P.X - Tw / 2, P.Y - Hr, Tw, TileH);
	}
	for (int32 I = 0; I < Cells; ++I)
	{
		const FVector2D P = Pos(I);
		const int32 O = C.owner[At(I)];
		const int32 HomeOf = kbu::cards::ConquestHomeOwner(I);
		if (HomeOf >= 0) // 본거지: 원래 구단 마크 (빼앗으면 내 구단 색 테두리), 팬 배지
		{
			const FSlateBrush* Mark = CqMark(HomeOf);
			const float M = Hr * 1.15f;
			Put(CqHas(Mark) ? StaticCastSharedRef<SWidget>(SNew(SScaleBox).Stretch(EStretch::ScaleToFit)[SNew(SImage).Image(Mark)]) : Badge(ClubMarkOf(Data, CqOrg(HomeOf)), M * 0.8f), P.X - M / 2, P.Y - M / 2, M, M);
			if (O != HomeOf) // 주인이 바뀐 본거지
			{
				Put(SNew(SImage).Image(CqArt(TEXT("badge_star"))), P.X - Hr * 0.95f, P.Y - Hr * 0.95f, Hr * 0.8f, Hr * 0.78f);
			}
			const float Bw = Hr * 1.0f;
			Put(SNew(SOverlay)
				+ SOverlay::Slot()[SNew(SImage).Image(CqArt(TEXT("badge_fan")))]
				+ SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Center).Padding(0, 0, 0, 2)[Text(FString::FromInt(C.fans[At(I)]), FMath::RoundToInt(Hr * 0.5f), KbuInk, true)],
				P.X + Hr * 0.66f - Bw / 2, P.Y + Hr * 0.6f - Bw * 0.53f, Bw, Bw * 1.065f);
		}
		else
		{
			Put(SNew(SBox).HAlign(HAlign_Center).VAlign(VAlign_Center)[Text(FString::FromInt(C.fans[At(I)]), FMath::RoundToInt(Hr * 0.62f), O == C.me ? FLinearColor::White : O < 0 ? Hex(0x58627A) : KbuInk, true)], P.X - Tw / 2, P.Y - Hr, Tw, Hr * 2);
		}
		if (Reach.Contains(I))
		{
			Put(SNew(SImage).Image(CqArt(TEXT("hex_attack"))), P.X - Tw / 2, P.Y - Hr, Tw, Tw * 206.0f / 178.0f);
		}
		if (I == ClubCqFrom)
		{
			const float Sw = Tw * 204.0f / 178.0f;
			const float Sh = Sw * 230.0f / 204.0f;
			Put(SNew(SImage).Image(CqArt(TEXT("hex_select"))), P.X - Sw / 2, P.Y - Sh / 2 - Hr * 0.06f, Sw, Sh);
		}
	}
	// 누르는 자리 (맨 위). 커서가 올라간 칸은 빛나는 테두리
	const int32 StartCell = ClubCqFrom >= 0 ? ClubCqFrom : kbu::cards::ConquestHome(C.me);
	for (int32 I = 0; I < Cells; ++I)
	{
		const FVector2D P = Pos(I);
		const TSharedRef<SBorder> Hit = SNew(SBorder).BorderImage(White()).BorderBackgroundColor(FLinearColor::Transparent).Padding(0);
		const TWeakPtr<SWidget> Self = Hit;
		const float Sw = Tw * 204.0f / 178.0f;
		const float Sh = Sw * 230.0f / 204.0f;
		Put(SNew(SImage).Image(CqArt(TEXT("hex_select"))).ColorAndOpacity(FLinearColor(1, 1, 1, 0.75f)).Visibility(TAttribute<EVisibility>::CreateLambda([Self] { return Hot(Self) ? EVisibility::HitTestInvisible : EVisibility::Hidden; })),
			P.X - Sw / 2, P.Y - Sh / 2 - Hr * 0.06f, Sw, Sh);
		const TFunction<void()> Run = [this, I] { ClubCqTap(I); };
		Hit->SetCursor(EMouseCursor::Hand);
		Hit->SetOnMouseButtonDown(FPointerEventHandler::CreateLambda([Run](const FGeometry&, const FPointerEvent&) { Run(); return FReply::Handled(); }));
		Pickable(Hit, Run, FString::Printf(TEXT("cq_%d"), I), I == StartCell);
		Put(Hit, P.X - Tw / 2 + 2, P.Y - Hr * 0.8f, Tw - 4, Hr * 1.6f);
	}

	// 더쇼 지도 화면처럼: 큰 지도, 왼쪽 아래 단계 상자, 오른쪽 아래 게임 정보. 규칙·목표는 X 로 여는 창에만
	const int32 MyCells = kbu::cards::ConquestCellsOf(C, C.me);
	const int32 MyFans = kbu::cards::ConquestFansOf(C, C.me);
	const int32 Homes = kbu::cards::ConquestHomesTaken(C);
	const bool bAll = kbu::cards::ConquestAllHomes(C);
	const TCHAR* PhaseKo[3] = {TEXT("공격"), TEXT("보충"), TEXT("이동")};
	const int32 Now = static_cast<int32>(C.phase);
	FString Legend;
	FString Desc;
	switch (C.phase)
	{
	case kbu::cards::ConquestPhase::Attack:
		Legend = TEXT("공격할 수 있는 칸");
		Desc = TEXT("공격 단계에서 땅을 넓히세요. 다 했으면 단계를 넘기세요.");
		break;
	case kbu::cards::ConquestPhase::Reinforce:
		Legend = FString::Printf(TEXT("놓을 팬 %d"), C.toPlace);
		Desc = TEXT("내 칸을 눌러 팬을 1씩 놓으세요.");
		break;
	default:
		Legend = TEXT("옮길 수 있는 칸");
		Desc = TEXT("내 칸끼리 팬을 옮기세요. 다 했으면 턴을 마치세요.");
		break;
	}
	auto Key = [this](EKbuPad K, const FString& S) -> TSharedRef<SWidget>
	{
		return SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0, 0, 8, 0)[Cap(K)]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[Text(S, 17, KbuInk, true)];
	};
	const TSharedRef<SWidget> PhaseBox = SNew(SBox).WidthOverride(430)[SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight()[Text(PhaseKo[Now], 34, KbuInk, true)]
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 6, 0, 0)[SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0, 0, 10, 0)[SNew(SBox).WidthOverride(24).HeightOverride(28)[SNew(SImage).Image(CqArt(C.phase == kbu::cards::ConquestPhase::Reinforce ? TEXT("hex_mine") : TEXT("hex_attack")))]]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[Text(Legend, 19, Hex(0x8A6100), true)]]
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 8, 0, 0)[Wrap(Desc, 17, Dim)]
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 12, 0, 0)[SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().Padding(0, 0, 22, 0)[Key(EKbuPad::Y, C.phase == kbu::cards::ConquestPhase::Move ? TEXT("턴 마치기") : TEXT("단계 넘기기"))]
			+ SHorizontalBox::Slot().AutoWidth()[Key(EKbuPad::X, bClubCqGoals ? TEXT("목표 닫기") : TEXT("목표 보기"))]]];
	TSharedRef<SVerticalBox> Details = SNew(SVerticalBox) + SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Right).Padding(0, 0, 0, 6)[Text(TEXT("게임 정보"), 24, KbuInk, true)];
	auto Info = [&Details](const FString& Value, const FString& Label)
	{
		Details->AddSlot().AutoHeight().HAlign(HAlign_Right)[Text(Value, 28, KbuInk, true)];
		Details->AddSlot().AutoHeight().HAlign(HAlign_Right).Padding(0, 0, 0, 6)[Text(Label, 16, Hex(0x5B6878), true)];
	};
	Info(FString::FromInt(C.turn), TEXT("턴"));
	Info(FString::FromInt(MyCells), TEXT("내 칸"));
	Info(FString::FromInt(MyFans), TEXT("내 팬"));
	Info(FString::Printf(TEXT("%d / 9"), Homes), TEXT("본거지"));

	TSharedRef<SOverlay> Board = SNew(SOverlay)
		+ SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Center)[SNew(SBox).WidthOverride(MapW).HeightOverride(MapH)[Map]]
		+ SOverlay::Slot().HAlign(HAlign_Left).VAlign(VAlign_Bottom).Padding(34, 0, 0, 28)[PhaseBox]
		+ SOverlay::Slot().HAlign(HAlign_Right).VAlign(VAlign_Bottom).Padding(0, 0, 34, 28)[Details];
	if (bAll)
	{
		Board->AddSlot().HAlign(HAlign_Right).VAlign(VAlign_Top).Padding(0, 28, 34, 0)[SNew(SBox).WidthOverride(320)[ClubDeed(TEXT("새 지도 시작"), [this] { kbu::cards::Club& M = *ClubRun().Mine; M.conquest.active = false; ClubCqFrom = -1; ClubKeep(); bAnew = true; Session->Touch(); }, TEXT("cq_new"), false, false, TEXT("본거지 9곳 정복"), 56.0f)]];
	}
	if (bClubCqGoals) // 목표·규칙 창
	{
		auto Head = [](const FString& S) -> TSharedRef<SWidget>
		{
			return SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0, 0, 12, 0)[SNew(SBox).WidthOverride(6).HeightOverride(28)[SNew(SImage).Image(White()).ColorAndOpacity(Hex(KbuYellow))]]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[Text(S, 26, KbuInk, true)];
		};
		TSharedRef<SVerticalBox> Goals = SNew(SVerticalBox);
		const auto& GoalList = kbu::cards::ConquestGoals();
		for (size_t I = 0; I < GoalList.size(); ++I)
		{
			const bool bGot = kbu::cards::ConquestGoalGot(Mine, static_cast<int>(I));
			Goals->AddSlot().AutoHeight().Padding(0, 0, 0, 6)[SNew(SBorder).BorderImage(White()).BorderBackgroundColor(bGot ? Hex(KbuYellow, 0.30f) : Hex(0xECEFF3)).Padding(FMargin(14, 0))[SNew(SBox).HeightOverride(42)[SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[SNew(SBox).WidthOverride(190)[Text(CqGoalName(GoalList[I]), 18, KbuInk, true)]]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0, 0, 10, 0)[GoalList[I].reward.pack.empty() ? SNullWidget::NullWidget : ClubPackArt(KbuToFString(GoalList[I].reward.pack), 32)]
				+ SHorizontalBox::Slot().FillWidth(1.0f).VAlign(VAlign_Center)[Cut(ClubStepLine(GoalList[I].reward), 17, KbuInk, true)]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[Text(bGot ? TEXT("받음") : TEXT(""), 15, Hex(0x8A6100), true)]]]];
		}
		TSharedRef<SVerticalBox> Rules = SNew(SVerticalBox);
		const TPair<const TCHAR*, FString> RuleRows[] = {
			{TEXT("공격"), TEXT("보낸 팬이 지키는 팬보다 많으면 차지 · 본거지는 3이닝 경기")},
			{TEXT("보충"), TEXT("턴마다 내 칸 수만큼 팬을 1씩 놓기")},
			{TEXT("이동"), TEXT("옆의 내 칸으로 팬 옮기기 (1은 남김)")},
		};
		for (const auto& [K, V] : RuleRows)
		{
			Rules->AddSlot().AutoHeight().Padding(0, 0, 0, 8)[SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth()[SNew(SBox).WidthOverride(60)[Text(K, 18, KbuInk, true)]]
				+ SHorizontalBox::Slot().FillWidth(1.0f)[Wrap(V, 17, KbuInk)]];
		}
		Board->AddSlot().HAlign(HAlign_Center).VAlign(VAlign_Center)[SNew(SBox).WidthOverride(720)[ClubPanel(SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight()[Head(TEXT("목표 보상"))]
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 14, 0, 16)[Goals]
			+ SVerticalBox::Slot().AutoHeight()[Head(TEXT("규칙"))]
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 14, 0, 0)[Rules], FMargin(30, 24), true)]];
	}

	Pane = 0.0f;
	ClubFoot = FString();
	return Full(SNew(SBorder).BorderImage(White()).BorderBackgroundColor(Hex(KbuYellow)).Padding(5)[SNew(SBorder).BorderImage(White()).BorderBackgroundColor(Hex(0xF3F5F8)).Padding(0)[Board]],
		{{EKbuPad::Y, TEXT("단계 넘기기")}, {EKbuPad::X, TEXT("목표 보기")}});
}

// 화면 확인용: -KbuClubConquest=1 [-KbuCqTurns=n 자동으로 n턴 진행 (보통 칸만 공격, 앞줄에 보충), 끝나면 공격할 칸 하나 고름]
void SKbuUi::ClubConquestTest()
{
	static bool bDone = false;
	if (bDone)
	{
		return;
	}
	bDone = true;
	int32 On = 0;
	if (!FParse::Value(FCommandLine::Get(), TEXT("KbuClubConquest="), On) || On == 0)
	{
		return;
	}
	ClubPage = 14;
	int32 Goals = 0;
	FParse::Value(FCommandLine::Get(), TEXT("KbuCqGoals="), Goals);
	bClubCqGoals = Goals != 0;
	int32 Turns = 0;
	FParse::Value(FCommandLine::Get(), TEXT("KbuCqTurns="), Turns);
	if (Turns <= 0)
	{
		return;
	}
	kbu::cards::Club& Mine = *ClubRun().Mine;
	Mine.conquest = kbu::cards::StartConquest(Mine.startTeam, kbu::random::DeriveSeed(Mine.seed, static_cast<uint64>(5000 + Mine.conquest.maps)), Mine.conquest.maps + 1);
	kbu::cards::Conquest& C = Mine.conquest;
	const auto At = [](int32 I) { return static_cast<size_t>(I); };
	for (int32 T = 0; T < Turns; ++T)
	{
		for (int32 I = 0; I < static_cast<int32>(C.owner.size()); ++I) // 공격: 보통 칸 중 이길 수 있는 곳
		{
			for (const int N : kbu::cards::ConquestNeighbors(I))
			{
				if (kbu::cards::ConquestCanAttack(C, I, N) && kbu::cards::ConquestHomeOwner(N) < 0 && kbu::cards::ConquestMaxSend(C, I) > C.fans[At(N)])
				{
					kbu::cards::ConquestAttack(C, I, N, kbu::cards::ConquestMaxSend(C, I));
				}
			}
		}
		kbu::cards::ConquestNextPhase(C);
		TArray<int32> Front;
		for (int32 I = 0; I < static_cast<int32>(C.owner.size()); ++I)
		{
			if (C.owner[At(I)] == C.me && std::any_of(kbu::cards::ConquestNeighbors(I).begin(), kbu::cards::ConquestNeighbors(I).end(), [&](int N) { return C.owner[At(N)] != C.me; }))
			{
				Front.Add(I);
			}
		}
		for (int32 K = 0; C.toPlace > 0 && Front.Num() > 0; ++K)
		{
			kbu::cards::ConquestPlace(C, Front[K % Front.Num()]);
		}
		kbu::cards::ConquestNextPhase(C);
		kbu::cards::ConquestNextPhase(C);
	}
	kbu::cards::ClaimConquestGoals(Mine);
	for (int32 I = 0; I < static_cast<int32>(C.owner.size()) && ClubCqFrom < 0; ++I)
	{
		for (const int N : kbu::cards::ConquestNeighbors(I))
		{
			if (kbu::cards::ConquestCanAttack(C, I, N) && C.fans[At(I)] >= 3)
			{
				ClubCqFrom = I;
				break;
			}
		}
	}
	ClubKeep();
}
