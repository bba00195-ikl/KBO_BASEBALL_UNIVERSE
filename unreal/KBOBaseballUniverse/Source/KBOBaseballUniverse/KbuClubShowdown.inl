// 다이아몬드 클럽 쇼다운 (docs/31 §7, core club_showdown.hpp): 더쇼 26 쇼다운처럼
// 소개 → 드래프트(후보 5장 중 하나) → 관문(아웃 n개 안에 m점) → 이기면 보상 셋 중 하나 → … → 보스.
// 판 상태에 따라 한 화면이 넷으로 바뀐다. KbuUi.cpp 끝에서 포함한다 (KbuClubEvent.inl 뒤)

namespace
{
const TCHAR* ClubSpotKo(const std::string& Pos)
{
	static const TPair<const char*, const TCHAR*> Names[] = {{"C", TEXT("포수")}, {"1B", TEXT("1루수")}, {"2B", TEXT("2루수")}, {"3B", TEXT("3루수")}, {"SS", TEXT("유격수")},
		{"LF", TEXT("좌익수")}, {"CF", TEXT("중견수")}, {"RF", TEXT("우익수")}, {"DH", TEXT("지명타자")}};
	for (const auto& N : Names)
	{
		if (Pos == N.Key)
		{
			return N.Value;
		}
	}
	return TEXT("");
}
} // namespace

void SKbuUi::ClubShowdownGo(int32 How)
{
	FClubRun& R = ClubRun();
	kbu::cards::Club& Mine = *R.Mine;
	const kbu::cards::ShowdownDef* D = kbu::cards::FindShowdown(Mine.showdown.id);
	if (!D || !Mine.showdown.active || Mine.showdown.picks > 0 || Mine.showdown.choosing)
	{
		return;
	}
	const int32 Stage = FMath::Clamp(Mine.showdown.stage, 0, static_cast<int32>(D->stages.size()) - 1);
	ClubKind = 5;
	ClubStage = Stage;
	ClubPath.Reset();
	ClubOpp = kbu::cards::ShowdownOpponent(*R.Cat, *D, Stage);
	const kbu::cards::Card* Boss = R.Cat->Find(D->stages[static_cast<size_t>(Stage)].boss);
	ClubOppTeam = Boss ? KbuToFString(Boss->orgTeamId) : FString(TEXT("kbo:team_doosan"));
	ClubPlay(How);
}

TSharedRef<SWidget> SKbuUi::ClubShowdown()
{
	FClubRun& R = ClubRun();
	kbu::cards::Club& Mine = *R.Mine;
	const FLinearColor Dim = Hex(0x5B6878);
	const kbu::cards::ShowdownDef& D = kbu::cards::Showdowns().front();
	const kbu::cards::ShowdownRun& Run = Mine.showdown;
	const int32 N = static_cast<int32>(D.stages.size());

	// 고를 수 있는 칸 (노란 테두리)
	auto Cell = [](TSharedRef<SWidget> Inside, TFunction<void()> Go, const FString& Key, bool bStart, FMargin Pad = FMargin(18, 14), TWeakPtr<SWidget>* Out = nullptr) -> TSharedRef<SWidget>
	{
		const TSharedRef<SBorder> Body = SNew(SBorder).BorderImage(White()).BorderBackgroundColor(Hex(0xF7F8FA, 0.96f)).Padding(Pad)[Inside];
		const TWeakPtr<SWidget> Self = Body;
		if (Out)
		{
			*Out = Self;
		}
		Body->SetCursor(EMouseCursor::Hand);
		Body->SetOnMouseButtonDown(FPointerEventHandler::CreateLambda([Go](const FGeometry&, const FPointerEvent&) { Go(); return FReply::Handled(); }));
		Pickable(Body, Go, Key, bStart);
		return SNew(SBorder).BorderImage(White()).Padding(4).BorderBackgroundColor(TAttribute<FSlateColor>::CreateLambda([Self] { return FSlateColor(Hot(Self) ? Hex(KbuYellow) : FLinearColor::Transparent); }))[Body];
	};
	auto Card = [this](const std::string& Id, float Tall) -> TSharedRef<SWidget>
	{
		const int32 I = ClubIndexOf(Id);
		return I != INDEX_NONE ? ClubCard(I, Tall) : StaticCastSharedRef<SWidget>(SNew(SBox).WidthOverride(Tall * kClubCardShape).HeightOverride(Tall));
	};
	auto Ovr = [&R](const std::string& Id) { const kbu::cards::Card* C = R.Cat->Find(Id); return C ? C->ovr : 0; };
	auto Goal = [&D, &Mine](int32 S) -> FString
	{
		const kbu::cards::ShowdownStage& St = D.stages[static_cast<size_t>(S)];
		return FString::Printf(TEXT("%d아웃 안에 %d점"), St.outs, St.runs);
	};

	// 내 타선 9자리 띠 (드래프트한 자리는 노란 윗줄)
	auto Strip = [&Run, Ovr, Dim]() -> TSharedRef<SWidget>
	{
		TSharedRef<SHorizontalBox> Row = SNew(SHorizontalBox);
		for (int32 K = 0; K < 9; ++K)
		{
			const std::string& Id = Run.spot[static_cast<size_t>(K)];
			const bool bMine = Run.drafted[static_cast<size_t>(K)];
			Row->AddSlot().FillWidth(1.0f).Padding(0, 0, K < 8 ? 9 : 0, 0)[SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight()[SNew(SBox).HeightOverride(3)[SNew(SImage).Image(White()).ColorAndOpacity(bMine ? Hex(KbuYellow) : Hex(0xC9D0D8))]]
				+ SVerticalBox::Slot().AutoHeight()[SNew(SBorder).BorderImage(White()).BorderBackgroundColor(FLinearColor::White).Padding(FMargin(13, 11, 13, 12))[SNew(SVerticalBox)
					+ SVerticalBox::Slot().AutoHeight()[Text(FString::Printf(TEXT("%s%s"), ClubSpotKo(kbu::cards::kFieldSpots[static_cast<size_t>(K)]), bMine ? TEXT("") : TEXT(" · 기본")), 13, Dim, false)]
					+ SVerticalBox::Slot().AutoHeight().Padding(0, 5, 0, 0)[SNew(SHorizontalBox)
						+ SHorizontalBox::Slot().FillWidth(1.0f)[Cut(ClubCardName(Id), 17, KbuInk, false)]
						+ SHorizontalBox::Slot().AutoWidth().Padding(6, 0, 0, 0)[Text(FString::FromInt(Ovr(Id)), 17, KbuInk, true)]]]]];
		}
		return Row;
	};

	Pane = 0.0f;

	// 카드 타격 능력치 하나 (cards.json batting 키, 없으면 0)
	auto Bat = [](const kbu::cards::Card* C, const char* Key) -> int32
	{
		if (C)
		{
			for (const auto& [K, V] : C->batting)
			{
				if (K == Key)
				{
					return V;
				}
			}
		}
		return 0;
	};
	// 노란 마름모 (로고·팩과 같은 표시)
	auto Diamond = [](float Size) -> TSharedRef<SWidget>
	{
		return SNew(SBox).WidthOverride(Size).HeightOverride(Size)[SNew(SImage).Image(White()).ColorAndOpacity(Hex(KbuYellow))
			.RenderTransform(FSlateRenderTransform(FQuat2D(PI * 0.25f))).RenderTransformPivot(FVector2D(0.5f, 0.5f))];
	};

	// 강조색이 섞인 문단. Parts 는 [글, 강조 여부] 차례. 낱말마다 끊어 폭에 맞춰 줄을 바꾼다. "\n" 은 새 줄
	const FLinearColor Accent = Hex(0xC98A00);
	auto Rich = [Accent](const TArray<TPair<FString, bool>>& Parts, int32 Size) -> TSharedRef<SWidget>
	{
		TSharedRef<SWrapBox> Box = SNew(SWrapBox).UseAllottedSize(true).InnerSlotPadding(FVector2D(0, 8));
		// 글자를 하나씩 보며 띄어쓰기 뒤에서 끊는다 (띄어쓰기는 앞 낱말에 붙인다, 색이 바뀌어도 이어진다)
		FString Word;
		bool bWordAccent = false;
		auto Flush = [&Box, &Word, &bWordAccent, Size, Accent]
		{
			if (!Word.IsEmpty())
			{
				Box->AddSlot()[SNew(STextBlock).Text(FText::FromString(Word)).Font(Font(Size, false)).ColorAndOpacity(bWordAccent ? Accent : KbuInk)];
				Word.Reset();
			}
		};
		for (const TPair<FString, bool>& P : Parts)
		{
			for (const TCHAR Ch : P.Key)
			{
				if (Ch == TEXT('\n'))
				{
					Flush();
					Box->AddSlot().ForceNewLine(true)[SNew(SBox).HeightOverride(0)];
					continue;
				}
				if (!Word.IsEmpty() && bWordAccent != P.Value && Ch != TEXT(' '))
				{
					Flush();
				}
				if (Word.IsEmpty())
				{
					bWordAccent = P.Value;
				}
				Word.AppendChar(Ch);
				if (Ch == TEXT(' '))
				{
					Flush();
				}
			}
		}
		Flush();
		return Box;
	};

	// 관문 칸 (더쇼 쇼다운처럼 얼굴 가린 선수 그림, 상대는 경기에서 공개).
	// State 0 잠김(회색·자물쇠), 1 지금(노란 테두리 + 아래 띠 Bar), 2 성공, 3 실패
	auto GateTile = [&D](int32 S, float Size, int32 State, const FString& Bar) -> TSharedRef<SWidget>
	{
		const kbu::cards::ShowdownStage& St = D.stages[static_cast<size_t>(S)];
		const FString Art = FString(St.final ? TEXT("club/sd_boss") : TEXT("club/sd_gate")) + (State == 0 ? TEXT("_lock.png") : State == 1 ? TEXT("_now.png") : TEXT(".png"));
		const FString Label = State == 2 ? FString(TEXT("성공")) : State == 3 ? FString(TEXT("실패")) : KbuToFString(St.nameKo);
		const TSharedRef<SWidget> Face = SNew(SOverlay)
			+ SOverlay::Slot()[SNew(SBox).WidthOverride(Size).HeightOverride(Size)[SNew(SImage).Image(Picture(Art)).ColorAndOpacity(State == 2 || State == 3 ? FLinearColor(1, 1, 1, 0.55f) : FLinearColor::White)]]
			+ SOverlay::Slot().VAlign(VAlign_Bottom)[SNew(SBox).HeightOverride(38)[SNew(SBorder).BorderImage(White()).BorderBackgroundColor(Hex(0x0B0E13, 0.78f)).HAlign(HAlign_Center).VAlign(VAlign_Center)
				[Text(Label, 16, State == 0 ? Hex(0xC9CFD6) : FLinearColor::White, false)]]];
		if (State != 1)
		{
			return SNew(SBox).Padding(3)[Face];
		}
		return SNew(SBorder).BorderImage(White()).BorderBackgroundColor(Hex(KbuYellow)).Padding(FMargin(3, 3, 3, 0))[SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight()[Face]
			+ SVerticalBox::Slot().AutoHeight()[SNew(SBox).HeightOverride(34).HAlign(HAlign_Center).VAlign(VAlign_Center)[SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0, 0, 10, 0)[SNew(SBorder).BorderImage(White()).BorderBackgroundColor(Hex(0x141B27)).Padding(FMargin(7, 1))[Text(TEXT("Enter"), 11, FLinearColor::White, false)]]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[Text(Bar, 15, KbuInk, false)]]]];
	};
	// 관문 다섯 칸을 › 로 잇는다. Now 번째가 지금 (Now < 0 이면 모두 잠김)
	auto GateRow = [&D, &Run, N, GateTile](int32 Now, const FString& Bar, TSharedPtr<SWidget>* NowTile, bool bOpen) -> TSharedRef<SWidget>
	{
		TSharedRef<SHorizontalBox> Row = SNew(SHorizontalBox);
		for (int32 S = 0; S < N; ++S)
		{
			if (S > 0)
			{
				Row->AddSlot().FillWidth(1.0f).VAlign(VAlign_Top).HAlign(HAlign_Center).Padding(0, 92, 0, 0)[Text(TEXT("›"), 46, Hex(0x2A3342), false)];
			}
			const int32 State = S == Now ? 1 : S < Now ? (((Run.won >> S) & 1) ? 2 : 3) : (bOpen ? 4 : 0);
			const TSharedRef<SWidget> T = GateTile(S, 262, State, Bar);
			if (State == 1 && NowTile)
			{
				*NowTile = T;
			}
			Row->AddSlot().AutoWidth().VAlign(VAlign_Top)[T];
		}
		return Row;
	};
	auto Upgrade2 = [&Diamond](const FString& A, const FString& B) -> TSharedRef<SWidget>
	{
		auto One = [&Diamond](const FString& Name) -> TSharedRef<SWidget>
		{
			return SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0, 0, 14, 0)[SNew(SBox).WidthOverride(24).HeightOverride(24)[SNew(SImage).Image(Picture(TEXT("club/sd_gem.png")))]]
				+ SHorizontalBox::Slot().FillWidth(1.0f).VAlign(VAlign_Center)[Text(Name, 17, KbuInk, false)];
		};
		return SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight()[One(A)]
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 18, 0, 0)[One(B)];
	};

	// 더쇼처럼 테두리만 있는 큰 단추. 커서·선택이 오면 노란 바탕
	auto Outline = [](const FString& Name, TFunction<void()> Go, const FString& Key, bool bStart, float Tall) -> TSharedRef<SWidget>
	{
		const TSharedRef<STextBlock> Label = SNew(STextBlock).Text(FText::FromString(Name)).Font(Font(17, false));
		const TSharedRef<SBorder> Body = SNew(SBorder).BorderImage(White()).Padding(0).HAlign(HAlign_Center).VAlign(VAlign_Center)[Label];
		const TWeakPtr<SWidget> Self = Body;
		Body->SetBorderBackgroundColor(TAttribute<FSlateColor>::CreateLambda([Self] { return FSlateColor(Hot(Self) ? Hex(KbuYellow) : FLinearColor::White); }));
		Label->SetColorAndOpacity(KbuInk);
		Body->SetCursor(EMouseCursor::Hand);
		Body->SetOnMouseButtonDown(FPointerEventHandler::CreateLambda([Go](const FGeometry&, const FPointerEvent&) { Go(); return FReply::Handled(); }));
		Pickable(Body, Go, Key, bStart);
		return SNew(SBox).HeightOverride(Tall)[SNew(SBorder).BorderImage(White()).BorderBackgroundColor(Hex(0x2A3342)).Padding(1)[Body]];
	};
	// 위 큰 판 (더쇼처럼 왼쪽 보상 | 가운데 제목·설명 | 오른쪽 강화). Reward 는 왼쪽 칸 안쪽
	auto BigPanel = [&Dim](TSharedRef<SWidget> Reward, TSharedRef<SWidget> Middle, TSharedRef<SWidget> Side) -> TSharedRef<SWidget>
	{
		return SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight()[SNew(SBox).HeightOverride(2)[SNew(SImage).Image(White()).ColorAndOpacity(Hex(KbuYellow))]]
			+ SVerticalBox::Slot().AutoHeight()[SNew(SBox).HeightOverride(284)[SNew(SBorder).BorderImage(White()).BorderBackgroundColor(Hex(0xD5DBE2)).Padding(FMargin(0, 0, 1, 1))[SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth()[SNew(SBox).WidthOverride(300)[SNew(SBorder).BorderImage(White()).BorderBackgroundColor(Hex(0x141F33)).Padding(FMargin(22, 20))[SNew(SVerticalBox)
					+ SVerticalBox::Slot().AutoHeight()[Text(TEXT("보상"), 15, FLinearColor::White, false)]
					+ SVerticalBox::Slot().FillHeight(1.0f).HAlign(HAlign_Center).VAlign(VAlign_Center)[Reward]]]]
				+ SHorizontalBox::Slot().FillWidth(1.0f)[SNew(SBorder).BorderImage(White()).BorderBackgroundColor(FLinearColor::White).Padding(FMargin(40, 36, 40, 20))[Middle]]
				+ SHorizontalBox::Slot().AutoWidth()[SNew(SBox).WidthOverride(554)[SNew(SBorder).BorderImage(White()).BorderBackgroundColor(Hex(0xE8ECF1)).Padding(0)[Side]]]]]];
	};
	auto Pill = [](TSharedRef<SWidget> Inside, float Wide) -> TSharedRef<SWidget>
	{
		return SNew(SBorder).BorderImage(White()).BorderBackgroundColor(Hex(KbuYellow)).Padding(1)[SNew(SBox).WidthOverride(Wide).HeightOverride(30)[SNew(SBorder).BorderImage(White()).BorderBackgroundColor(Hex(0x141F33)).HAlign(HAlign_Center).VAlign(VAlign_Center)[Inside]]];
	};
	auto PillText = [Pill](const FString& Say, float Wide) -> TSharedRef<SWidget>
	{
		return Pill(Text(Say, 15, FLinearColor::White, false), Wide);
	};
	auto CoinPill = [Pill](int64 Coins) -> TSharedRef<SWidget>
	{
		return Pill(SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0, 0, 10, 0)[SNew(SBox).WidthOverride(18).HeightOverride(18)[SNew(SImage).Image(Picture(TEXT("club/icon_coin.png")))]]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[Text(FString::Printf(TEXT("%lld"), static_cast<long long>(Coins)), 15, FLinearColor::White, false)], 154);
	};

	// ---- 1. 판 없음: 소개 (더쇼 26 WELCOME TO SHOWDOWN 그대로)
	if (!Run.active)
	{
		bClubSdQuit = false;
		bClubSdLine = false;
		const std::string& BossId = D.stages.back().boss;
		const kbu::cards::Card* BossCard = R.Cat->Find(BossId);
		const FString BossTeam = BossCard ? ClubTeamName(KbuToFString(BossCard->orgTeamId)) : FString();
		const TSharedRef<SWidget> Reward = SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)[Card(BossId, 180)]
			+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(0, 12, 0, 0)[PillText(FString::Printf(TEXT("%s ×%d"), *ClubPackKo(KbuToFString(D.clear.pack)), D.clear.packCount), 154)];
		const TSharedRef<SWidget> Middle = SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight()[Text(TEXT("참가비: 없음"), 22, KbuInk, true)]
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 22, 0, 0)[Rich({{TEXT("라이브 시리즈"), true}, {TEXT(" 에픽 투수들과 맞붙어 승리하세요.\n"), false},
				{BossTeam + TEXT("의 투수 "), false}, {ClubCardName(BossId), true}, {TEXT("이 최종 보스로 등장합니다.\n투수들을 물리치고 라이브 "), false},
				{ClubCardName(BossId), true}, {FString::Printf(TEXT(" 카드와 %s %d개를 받으세요!"), *ClubPackKo(KbuToFString(D.clear.pack)), D.clear.packCount), false}}, 16)];
		const TSharedRef<SWidget> RightSide = SNew(SBox).Padding(FMargin(36, 36, 36, 20))[SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight()[Text(TEXT("선수단 강화"), 19, KbuInk, true)]
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 26, 0, 0)[Upgrade2(TEXT("라이브 시리즈 타자 추가 드래프트"), TEXT("타선 특전"))]];
		TSharedPtr<SWidget> NowTile;
		const TSharedRef<SWidget> Gates = GateRow(0, TEXT("드래프트 시작"), &NowTile, true);
		ClubFoot = TEXT("쇼다운");
		return Full(SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(0, 20, 0, 34)[Text(TEXT("쇼다운에 오신 것을 환영합니다"), 34, KbuInk, true)]
			+ SVerticalBox::Slot().AutoHeight().Padding(96, 0)[BigPanel(Reward, Middle, RightSide)]
			+ SVerticalBox::Slot().AutoHeight().Padding(92, 42, 92, 0)[Gates]
			+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(0, 46, 0, 0)[SNew(SBox).WidthOverride(540)[Outline(TEXT("드래프트 시작"), [this]
				{
					FClubRun& Rr = ClubRun();
					kbu::cards::StartShowdown(*Rr.Cat, *Rr.Mine, kbu::cards::Showdowns().front());
					ClubKeep();
					bAnew = true;
					Session->Touch();
				}, TEXT("club_sd_start"), true, 50.0f)]]);
	}

	// ---- 2. 드래프트 (더쇼 26 SHOWDOWN DRAFT 처럼): 위 타선 능력치·차례, 왼쪽 고른 후보 능력치와 후보 카드 한 줄, 오른쪽 타순
	if (Run.picks > 0)
	{
		const auto Data = Session->Data();
		const std::vector<kbu::cards::ShowdownChoice> Choices = kbu::cards::ShowdownChoices(*R.Cat, Mine);
		const kbu::cards::Lineup L = kbu::cards::ShowdownLineup(*R.Cat, Mine);
		auto Hand = [](const kbu::cards::Card* C) -> FString
		{
			return !C ? FString() : FString::Printf(TEXT("%s%s"), C->throws == "L" ? TEXT("좌투") : TEXT("우투"), C->bats == "L" ? TEXT("좌타") : C->bats == "S" ? TEXT("양타") : TEXT("우타"));
		};

		// 위: 타선 9명 평균 능력치 (공격만 하는 모드라 투구는 빼고 수비를 넣는다)
		double Sum[5] = {};
		for (int32 I = 0; I < 9; ++I)
		{
			const kbu::cards::Card* C = R.Cat->Find(L.order[static_cast<size_t>(I)]);
			Sum[0] += C ? C->ovr : 0;
			Sum[1] += (Bat(C, "CON_L") + Bat(C, "CON_R")) / 2.0;
			Sum[2] += (Bat(C, "POW_L") + Bat(C, "POW_R")) / 2.0;
			Sum[3] += Bat(C, "SPD");
			Sum[4] += (Bat(C, "FLD_RANGE") + Bat(C, "FLD_HANDS") + Bat(C, "FLD_REACT") + Bat(C, "ARM_STR") + Bat(C, "ARM_ACC")) / 5.0;
		}
		int32 Done = 0;
		for (int32 K = 0; K < 9; ++K)
		{
			Done += Run.drafted[static_cast<size_t>(K)] ? 1 : 0;
		}
		static const TCHAR* AttrNames[] = {TEXT("종합"), TEXT("컨택"), TEXT("파워"), TEXT("스피드"), TEXT("수비")};
		const FLinearColor Line = Hex(0xD5DBE2);
		TSharedRef<SHorizontalBox> Attr = SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[Text(TEXT("타선 능력치"), 21, KbuInk, true)]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(34, 0, 22, 0)[SNew(SBox).WidthOverride(1).HeightOverride(46)[SNew(SImage).Image(White()).ColorAndOpacity(Line)]];
		for (int32 K = 0; K < 5; ++K)
		{
			Attr->AddSlot().AutoWidth().VAlign(VAlign_Center)[SNew(SBox).WidthOverride(105)[SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)[Text(FString::FromInt(FMath::RoundToInt(Sum[K] / 9.0)), 25, KbuInk, true)]
				+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)[Text(AttrNames[K], 14, Dim, false)]
				+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(0, 3, 0, 0)[SNew(SBox).WidthOverride(40).HeightOverride(3)[SNew(SImage).Image(White()).ColorAndOpacity(K == 0 ? Hex(KbuYellow) : FLinearColor::Transparent)]]]];
		}
		Attr->AddSlot().FillWidth(1.0f);
		Attr->AddSlot().AutoWidth().VAlign(VAlign_Center)[Text(FString::Printf(TEXT("드래프트 %d / %d"), Done + 1, Done + Run.picks), 27, KbuInk, true)];
		const TSharedRef<SWidget> TopBar = SNew(SBorder).BorderImage(White()).BorderBackgroundColor(Line).Padding(FMargin(0, 0, 0, 1))[SNew(SBox).HeightOverride(84)[SNew(SBorder).BorderImage(White()).BorderBackgroundColor(FLinearColor::White).Padding(FMargin(36, 0)).VAlign(VAlign_Center)[Attr]]];

		// 왼쪽 위: 후보 한 장의 자세한 능력치 (아래 카드에 커서·선택이 가면 바뀐다)
		auto Stat = [](const FString& Name, int32 V) -> TSharedRef<SWidget>
		{
			const float F = FMath::Clamp(V / 100.0f, 0.02f, 1.0f);
			const FLinearColor Col = V >= 80 ? Hex(0x2E9E5B) : V >= 60 ? Hex(KbuYellow) : V >= 40 ? Hex(0xE08A2E) : Hex(0xC94B4B);
			return SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight()[SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().FillWidth(1.0f)[Text(Name, 17, KbuInk, false)]
					+ SHorizontalBox::Slot().AutoWidth()[Text(FString::FromInt(V), 17, KbuInk, false)]]
				+ SVerticalBox::Slot().AutoHeight().Padding(0, 9, 0, 0)[SNew(SBox).HeightOverride(4)[SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().FillWidth(F)[SNew(SImage).Image(White()).ColorAndOpacity(Col)]
					+ SHorizontalBox::Slot().FillWidth(1.0f - F)[SNew(SImage).Image(White()).ColorAndOpacity(Hex(0xE1E6EC))]]];
		};
		auto Detail = [&](const kbu::cards::ShowdownChoice& Ch) -> TSharedRef<SWidget>
		{
			const kbu::cards::Card* C = Ch.card;
			TArray<FString> Other;
			for (const auto& [Pos, Skill] : C->positions)
			{
				if (Pos != C->primaryPosition && Pos != "P" && *ClubSpotKo(Pos))
				{
					Other.Add(ClubSpotKo(Pos));
				}
			}
			auto Col = [&Stat, &Bat, C](const TCHAR* A, const char* KA, const TCHAR* B, const char* KB, const TCHAR* Cc, const char* KC, const TCHAR* Dd, const char* KD) -> TSharedRef<SWidget>
			{
				return SNew(SVerticalBox)
					+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 13)[Stat(A, Bat(C, KA))]
					+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 13)[Stat(B, Bat(C, KB))]
					+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 13)[Stat(Cc, Bat(C, KC))]
					+ SVerticalBox::Slot().AutoHeight()[Stat(Dd, Bat(C, KD))];
			};
			auto Fact = [&Dim](const FString& V, const TCHAR* Label) -> TSharedRef<SWidget>
			{
				return SNew(SVerticalBox)
					+ SVerticalBox::Slot().AutoHeight()[Text(V, 17, KbuInk, false)]
					+ SVerticalBox::Slot().AutoHeight().Padding(0, 4, 0, 0)[Text(Label, 13, Dim, false)];
			};
			return SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight()[SNew(SBox).HeightOverride(262)[SNew(SBorder).BorderImage(White()).BorderBackgroundColor(FLinearColor::White).Padding(FMargin(48, 30, 48, 30))[SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Top).Padding(0, 0, 40, 0)[SNew(SBox).WidthOverride(82).HeightOverride(92)[SNew(SBorder).BorderImage(White()).BorderBackgroundColor(Hex(0x141F33)).HAlign(HAlign_Center).VAlign(VAlign_Center)[SNew(SVerticalBox)
						+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)[Text(FString::FromInt(C->ovr), 32, FLinearColor::White, true)]
						+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)[Text(TEXT("OVR"), 13, Hex(0xD5DCE3), false)]]]]
					+ SHorizontalBox::Slot().FillWidth(1.0f).Padding(0, 0, 38, 0)[Col(TEXT("좌투 상대 컨택"), "CON_L", TEXT("좌투 상대 파워"), "POW_L", TEXT("선구안"), "EYE", TEXT("스피드"), "SPD")]
					+ SHorizontalBox::Slot().FillWidth(1.0f)[Col(TEXT("우투 상대 컨택"), "CON_R", TEXT("우투 상대 파워"), "POW_R", TEXT("참을성"), "DIS", TEXT("도루"), "STL")]]]]
				+ SVerticalBox::Slot().AutoHeight()[SNew(SBox).HeightOverride(1)[SNew(SImage).Image(White()).ColorAndOpacity(Line)]]
				+ SVerticalBox::Slot().AutoHeight()[SNew(SBox).HeightOverride(88)[SNew(SBorder).BorderImage(White()).BorderBackgroundColor(Hex(0xEEF1F5)).Padding(FMargin(36, 0)).VAlign(VAlign_Center)[SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[SNew(SBorder).BorderImage(White()).BorderBackgroundColor(Hex(0x141F33)).Padding(FMargin(16, 8))[Text(ClubSpotKo(kbu::cards::kFieldSpots[static_cast<size_t>(Ch.spot)]), 15, FLinearColor::White, false)]]
					+ SHorizontalBox::Slot().FillWidth(1.0f).VAlign(VAlign_Center).Padding(18, 0, 0, 0)[SNew(SVerticalBox)
						+ SVerticalBox::Slot().AutoHeight()[Cut(ClubCardName(C->id), 25, KbuInk, true)]
						+ SVerticalBox::Slot().AutoHeight().Padding(0, 2, 0, 0)[Cut(ClubTeamName(KbuToFString(C->orgTeamId)), 14, Dim, false)]]
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(30, 0, 0, 0)[Fact(C->bats == "L" ? TEXT("좌타") : C->bats == "S" ? TEXT("양타") : TEXT("우타"), TEXT("타격"))]
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(52, 0, 0, 0)[Fact(C->throws == "L" ? TEXT("좌투") : TEXT("우투"), TEXT("투구"))]
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(52, 0, 0, 0)[SNew(SBox).MinDesiredWidth(150)[Fact(Other.Num() ? FString::Join(Other, TEXT(", ")) : FString(TEXT("없음")), TEXT("다른 자리"))]]]]];
		};

		// 왼쪽 아래: 후보 카드 한 줄 (얇은 테두리, 고른 칸은 노란 테두리)
		TSharedRef<SHorizontalBox> Row = SNew(SHorizontalBox);
		const TSharedRef<TArray<TWeakPtr<SWidget>>> Hots = MakeShared<TArray<TWeakPtr<SWidget>>>();
		const TSharedRef<int32> Shown = MakeShared<int32>(0);
		TSharedRef<SWidgetSwitcher> Pages = SNew(SWidgetSwitcher).WidgetIndex_Lambda([Shown, Hots]
		{
			for (int32 I = 0; I < Hots->Num(); ++I)
			{
				if (Hot((*Hots)[I]))
				{
					*Shown = I;
				}
			}
			return *Shown;
		});
		for (int32 I = 0; I < static_cast<int32>(Choices.size()); ++I)
		{
			const kbu::cards::ShowdownChoice& C = Choices[static_cast<size_t>(I)];
			Pages->AddSlot()[Detail(C)];
			const TFunction<void()> Go = [this, I]
			{
				FClubRun& Rr = ClubRun();
				if (kbu::cards::ShowdownDraft(*Rr.Cat, *Rr.Mine, I))
				{
					ClubKeep();
				}
				bAnew = true;
				Session->Touch();
			};
			const TSharedRef<STextBlock> Spot = SNew(STextBlock).Text(FText::FromString(ClubSpotKo(kbu::cards::kFieldSpots[static_cast<size_t>(C.spot)]))).Font(Font(15, false)).ColorAndOpacity(KbuInk);
			const TSharedRef<SBorder> Face = SNew(SBorder).BorderImage(White()).BorderBackgroundColor(FLinearColor::White).Padding(FMargin(0, 8, 0, 6))[SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(0, 0, 0, 8)[Spot]
				+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)[Card(C.card->id, 250)]];
			const TWeakPtr<SWidget> Self = Face;
			Spot->SetFont(TAttribute<FSlateFontInfo>::CreateLambda([Self] { return Font(15, Hot(Self)); }));
			Face->SetCursor(EMouseCursor::Hand);
			Face->SetOnMouseButtonDown(FPointerEventHandler::CreateLambda([Go](const FGeometry&, const FPointerEvent&) { Go(); return FReply::Handled(); }));
			Pickable(Face, Go, FString::Printf(TEXT("club_sd_pick_%d"), I), I == 0);
			Hots->Add(Self);
			const TSharedRef<SBorder> Frame = SNew(SBorder).BorderImage(White()).Padding(TAttribute<FMargin>::CreateLambda([Self] { return Hot(Self) ? FMargin(2) : FMargin(1); }))[Face];
			Frame->SetBorderBackgroundColor(TAttribute<FSlateColor>::CreateLambda([Self, Line] { return FSlateColor(Hot(Self) ? Hex(KbuYellow) : Line); }));
			Row->AddSlot().FillWidth(1.0f).Padding(0, 0, I + 1 < static_cast<int32>(Choices.size()) ? 15 : 0, 0)[Frame];
		}
		// 오른쪽: 타순 (드래프트한 선수는 연한 노란 바탕)
		TSharedRef<SVerticalBox> Bats9 = SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight()[SNew(SBox).HeightOverride(46)[SNew(SBorder).BorderImage(White()).BorderBackgroundColor(Hex(0xE8ECF1)).Padding(FMargin(26, 0)).VAlign(VAlign_Center)[SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth()[SNew(SBox).WidthOverride(48)]
				+ SHorizontalBox::Slot().FillWidth(1.0f)[Text(TEXT("선수"), 15, Dim, false)]
				+ SHorizontalBox::Slot().AutoWidth()[SNew(SBox).WidthOverride(116)[Text(TEXT("자리"), 15, Dim, false)]]
				+ SHorizontalBox::Slot().AutoWidth()[SNew(SBox).WidthOverride(130)[Text(TEXT("투타"), 15, Dim, false)]]
				+ SHorizontalBox::Slot().AutoWidth()[SNew(SBox).WidthOverride(64)[Text(TEXT("OVR"), 15, Dim, false)]]
				+ SHorizontalBox::Slot().AutoWidth()[SNew(SBox).WidthOverride(44).HAlign(HAlign_Center)[Text(TEXT("구단"), 15, Dim, false)]]]]];
		for (int32 I = 0; I < 9; ++I)
		{
			const std::string& Id = L.order[static_cast<size_t>(I)];
			const kbu::cards::Card* C = R.Cat->Find(Id);
			bool bMine = false;
			for (int32 K = 0; K < 9; ++K)
			{
				bMine |= Run.spot[static_cast<size_t>(K)] == Id && Run.drafted[static_cast<size_t>(K)];
			}
			Bats9->AddSlot().AutoHeight()[SNew(SBox).HeightOverride(1)[SNew(SImage).Image(White()).ColorAndOpacity(Hex(0xE3E7EC))]];
			Bats9->AddSlot().AutoHeight()[SNew(SBox).HeightOverride(58)[SNew(SBorder).BorderImage(White()).BorderBackgroundColor(bMine ? Hex(0xFDF3D3) : FLinearColor::White).Padding(FMargin(26, 0)).VAlign(VAlign_Center)[SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[SNew(SBox).WidthOverride(48)[Text(FString::Printf(TEXT("%d."), I + 1), 15, Dim, false)]]
				+ SHorizontalBox::Slot().FillWidth(1.0f).VAlign(VAlign_Center)[Cut(ClubCardName(Id), 18, KbuInk, false)]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[SNew(SBox).WidthOverride(116)[Text(ClubSpotKo(L.spot[static_cast<size_t>(I)]), 17, KbuInk, false)]]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[SNew(SBox).WidthOverride(130)[Text(Hand(C), 17, KbuInk, false)]]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[SNew(SBox).WidthOverride(64)[Text(FString::FromInt(Ovr(Id)), 17, KbuInk, false)]]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[SNew(SBox).WidthOverride(44).HAlign(HAlign_Center)[C ? Badge(ClubMarkOf(Data, KbuToFString(C->orgTeamId)), 26) : SNullWidget::NullWidget]]]]];
		}
		ClubFoot = TEXT("쇼다운 드래프트");
		return Full(SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight().Padding(10, 0, 10, 0)[TopBar]
			+ SVerticalBox::Slot().AutoHeight().Padding(10, 20, 10, 0)[SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().FillWidth(1.0f)[SNew(SVerticalBox)
					+ SVerticalBox::Slot().AutoHeight()[Pages]
					+ SVerticalBox::Slot().AutoHeight().Padding(0, 16, 0, 0)[Row]]
				+ SHorizontalBox::Slot().AutoWidth().Padding(28, 0, 0, 0)[SNew(SBox).WidthOverride(680)[SNew(SVerticalBox)
					+ SVerticalBox::Slot().AutoHeight()[SNew(SBox).HeightOverride(2)[SNew(SImage).Image(White()).ColorAndOpacity(Hex(KbuYellow))]]
					+ SVerticalBox::Slot().AutoHeight()[SNew(SBorder).BorderImage(White()).BorderBackgroundColor(FLinearColor::White).Padding(0)[SNew(SVerticalBox)
						+ SVerticalBox::Slot().AutoHeight().Padding(30, 20, 0, 18)[Text(TEXT("타순"), 25, KbuInk, true)]
						+ SVerticalBox::Slot().AutoHeight()[Bats9]]]]]]);
	}

	// ---- 3. 관문을 이겼다: 보상 셋 중 하나 (그림 타일 셋, 아래 이번 판 타선)
	if (Run.choosing)
	{
		const std::vector<kbu::cards::ShowdownOffer> Offers = kbu::cards::ShowdownOffers(Mine);
		const FLinearColor Line = Hex(0xD5DBE2);
		TSharedRef<SHorizontalBox> Row = SNew(SHorizontalBox);
		for (int32 I = 0; I < static_cast<int32>(Offers.size()); ++I)
		{
			const kbu::cards::ShowdownOffer& O = Offers[static_cast<size_t>(I)];
			const bool bDraft = O.kind == kbu::cards::ShowdownPrize::Draft;
			const bool bPerk = O.kind == kbu::cards::ShowdownPrize::Perk;
			const FString Kind = bDraft ? TEXT("드래프트") : bPerk ? TEXT("혜택") : TEXT("보너스 점수");
			// 혜택은 종류마다, 보너스는 점수마다 그림이 다르다 (sd_pick_*.png)
			FString Pic = TEXT("club/sd_pick_draft.png");
			if (bPerk)
			{
				const std::string Key = O.perk.empty() ? std::string() : O.perk.front().first;
				Pic = Key == "CON" ? TEXT("club/sd_pick_con.png") : Key == "POW" ? TEXT("club/sd_pick_pow.png") : Key == "SPD" ? TEXT("club/sd_pick_run.png")
					: Key == "CON_R" ? TEXT("club/sd_pick_vsr.png") : TEXT("club/sd_pick_perk.png");
			}
			else if (!bDraft)
			{
				Pic = O.bonus >= 3 ? TEXT("club/sd_pick_bonus3.png") : O.bonus == 2 ? TEXT("club/sd_pick_bonus2.png") : TEXT("club/sd_pick_bonus.png");
			}
			const FString Say = bDraft ? FString(TEXT("후보 5장 중 한 장을 더 뽑습니다.\n아직 기본 선수인 자리부터."))
				: bPerk ? FString(TEXT("타선 9명 모두에게\n이번 판 내내 붙습니다.")) : FString::Printf(TEXT("최종 보스전에서\n%d점을 안고 시작합니다."), O.bonus);
			const TSharedRef<SBorder> Face = SNew(SBorder).BorderImage(White()).BorderBackgroundColor(FLinearColor::White).Padding(0)[SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight()[SNew(SBox).HeightOverride(322)[SNew(SImage).Image(Picture(Pic))]]
				+ SVerticalBox::Slot().AutoHeight()[SNew(SBox).HeightOverride(178).Padding(FMargin(24, 16, 24, 0))[SNew(SVerticalBox)
					+ SVerticalBox::Slot().AutoHeight()[Text(Kind, 14, Dim, false)]
					+ SVerticalBox::Slot().AutoHeight().Padding(0, 2, 0, 0)[Text(KbuToFString(O.nameKo), 25, KbuInk, true)]
					+ SVerticalBox::Slot().AutoHeight().Padding(0, 8, 0, 0)[SNew(STextBlock).Text(FText::FromString(Say)).Font(Font(16, false)).ColorAndOpacity(Hex(0x2A3342))]]]];
			const TFunction<void()> Go = [this, I]
			{
				FClubRun& Rr = ClubRun();
				kbu::cards::ShowdownTake(*Rr.Mine, I);
				ClubKeep();
				bAnew = true;
				Session->Touch();
			};
			const TWeakPtr<SWidget> Self = Face;
			Face->SetCursor(EMouseCursor::Hand);
			Face->SetOnMouseButtonDown(FPointerEventHandler::CreateLambda([Go](const FGeometry&, const FPointerEvent&) { Go(); return FReply::Handled(); }));
			Pickable(Face, Go, FString::Printf(TEXT("club_sd_take_%d"), I), I == 0);
			const TSharedRef<SBorder> Frame = SNew(SBorder).BorderImage(White()).Padding(TAttribute<FMargin>::CreateLambda([Self] { return Hot(Self) ? FMargin(3) : FMargin(1); }))[Face];
			Frame->SetBorderBackgroundColor(TAttribute<FSlateColor>::CreateLambda([Self, Line] { return FSlateColor(Hot(Self) ? Hex(KbuYellow) : Line); }));
			const TSharedRef<SWidget> Bar = SNew(SBox).HeightOverride(34)[SNew(SBorder).BorderImage(White()).BorderBackgroundColor(Hex(KbuYellow)).HAlign(HAlign_Center).VAlign(VAlign_Center)[SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0, 0, 10, 0)[SNew(SBorder).BorderImage(White()).BorderBackgroundColor(Hex(0x141F33)).Padding(FMargin(7, 1))[Text(TEXT("Enter"), 11, FLinearColor::White, false)]]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[Text(TEXT("고르기"), 15, KbuInk, false)]]];
			Bar->SetVisibility(TAttribute<EVisibility>::CreateLambda([Self] { return Hot(Self) ? EVisibility::Visible : EVisibility::Hidden; }));
			Row->AddSlot().FillWidth(1.0f).Padding(0, 0, I + 1 < static_cast<int32>(Offers.size()) ? 36 : 0, 0)[SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight()[Frame]
				+ SVerticalBox::Slot().AutoHeight()[Bar]];
		}
		const int32 Won = FMath::Clamp(Run.stage, 0, N - 1);
		ClubFoot = TEXT("고르면 다음 관문으로 갑니다");
		return Full(SNew(SBox).Padding(FMargin(208, 0))[SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 6, 0, 0)[SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[Text(FString::Printf(TEXT("%s 성공"), *KbuToFString(D.stages[static_cast<size_t>(Won)].nameKo)), 33, KbuInk, true)]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(20, 6, 0, 0)[Text(TEXT("보상 하나를 고르세요"), 17, Dim, false)]
				+ SHorizontalBox::Slot().FillWidth(1.0f)
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[SNew(SBorder).BorderImage(White()).BorderBackgroundColor(Hex(0x141F33)).Padding(FMargin(17, 8))[SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[Text(TEXT("최종 보스전 시작 점수"), 15, FLinearColor::White, false)]
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(14, 0, 0, 0)[Text(FString::Printf(TEXT("+%d점"), Run.bonus), 20, FLinearColor::White, true)]]]]
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 22, 0, 22)[SNew(SBox).HeightOverride(2)[SNew(SImage).Image(White()).ColorAndOpacity(Hex(KbuYellow))]]
			+ SVerticalBox::Slot().AutoHeight()[Row]
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 24, 0, 12)[Text(TEXT("이번 판 타선"), 18, KbuInk, true)]
			+ SVerticalBox::Slot().AutoHeight()[Strip()]]);
	}

	// ---- 4. 관문 준비 (더쇼 26 쇼다운 관문 화면 그대로): 위 한 줄 보스전 시작 점수, 큰 판, 관문 다섯 칸, 아래 단추 셋
	const int32 Stage = FMath::Clamp(Run.stage, 0, N - 1);
	const kbu::cards::ShowdownStage& St = D.stages[static_cast<size_t>(Stage)];
	auto ScoreBox = [](int32 Bonus) -> TSharedRef<SWidget>
	{
		return SNew(SBorder).BorderImage(White()).BorderBackgroundColor(Hex(0x141B27)).Padding(FMargin(16, 3))[Text(FString::Printf(TEXT("+%d점"), Bonus), 21, FLinearColor::White, true)];
	};
	const TSharedRef<SWidget> TopLine = SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[Text(TEXT("중간 보스를 이겨"), 30, KbuInk, true)]
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(16, 0)[ScoreBox(Run.bonus)]
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[Text(TEXT("최종 보스전 시작 점수를 올리세요"), 30, KbuInk, true)]
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(14, 0, 0, 0)[SNew(SBox).WidthOverride(54).HeightOverride(54)[SNew(SImage).Image(Picture(TEXT("club/sd_boss.png")))]];
	const kbu::cards::GameReward Win = kbu::cards::RewardFor(kbu::cards::GameKind::Showdown, true, false, false, Stage);
	const TSharedRef<SWidget> Reward = St.final ? StaticCastSharedRef<SWidget>(Card(St.boss, 180)) : CoinPill(Win.coins);
	const int32 Need = kbu::cards::ShowdownNeed(Mine, D);
	const TSharedRef<SWidget> Middle = SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight()[Text(FString::Printf(TEXT("쇼다운 vs %s"), *KbuToFString(St.nameKo)), 22, KbuInk, true)]
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 12, 0, 0)[Text(FString::Printf(TEXT("난이도: %s"), UTF8_TO_TCHAR(kbu::cards::DifficultyName(Mine.difficulty))), 14, Dim, false)]
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 20, 0, 0)[Rich({{TEXT("라이브 시리즈"), true},
			{FString::Printf(TEXT(" 에픽 투수를 상대로 %d아웃 안에 %d점을 내세요.\n상대 투수는 경기에서 공개됩니다."), St.outs, Need), false}}, 16)];
	const TSharedRef<SWidget> RightSide = SNew(SVerticalBox)
		+ SVerticalBox::Slot().FillHeight(1.0f)[SNew(SBox).Padding(FMargin(36, 36, 36, 8))[SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight()[Text(TEXT("선수단 · 점수 보상"), 19, KbuInk, true)]
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 26, 0, 0)[Upgrade2(TEXT("라이브 시리즈 타자 추가 드래프트"), TEXT("타선 특전"))]]]
		+ SVerticalBox::Slot().AutoHeight().Padding(36, 0)[SNew(SBox).HeightOverride(1)[SNew(SImage).Image(White()).ColorAndOpacity(Hex(0xC3CBD4))]]
		+ SVerticalBox::Slot().AutoHeight()[SNew(SBox).Padding(FMargin(36, 20, 36, 30))[SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[SNew(SBorder).BorderImage(White()).BorderBackgroundColor(Hex(0x141F33)).Padding(FMargin(18, 6))[Text(TEXT("+1점"), 15, FLinearColor::White, false)]]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(18, 0, 0, 0)[Text(TEXT("최종 보스전 시작 점수 +1"), 16, Accent, false)]]];
	// 타선 보기: 큰 판 자리에 이번 판 타선 9명
	const TSharedRef<SWidget> LinePanel = SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight()[SNew(SBox).HeightOverride(2)[SNew(SImage).Image(White()).ColorAndOpacity(Hex(KbuYellow))]]
		+ SVerticalBox::Slot().AutoHeight()[SNew(SBox).HeightOverride(284)[SNew(SBorder).BorderImage(White()).BorderBackgroundColor(FLinearColor::White).Padding(FMargin(40, 30))[SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight()[Text(TEXT("이번 판 타선"), 22, KbuInk, true)]
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 6, 0, 22)[Text(TEXT("노란 줄은 드래프트한 선수"), 14, Dim, false)]
			+ SVerticalBox::Slot().AutoHeight()[Strip()]]]];
	TSharedPtr<SWidget> NowTile;
	const TSharedRef<SWidget> Gates = GateRow(Stage, TEXT("플레이"), &NowTile, false);
	// 지금 관문 칸이 직접 플레이 단추 (처음 고른 칸)
	if (NowTile.IsValid())
	{
		const TFunction<void()> Play = [this] { ClubShowdownGo(0); };
		NowTile->SetCursor(EMouseCursor::Hand);
		NowTile->SetOnMouseButtonDown(FPointerEventHandler::CreateLambda([Play](const FGeometry&, const FPointerEvent&) { Play(); return FReply::Handled(); }));
		Pickable(NowTile.ToSharedRef(), Play, TEXT("club_sd_play_0"), true);
	}
	auto Big = [&Outline](const FString& Name, TFunction<void()> Go, const FString& Key) -> TSharedRef<SWidget>
	{
		return Outline(Name, MoveTemp(Go), Key, false, 50.0f);
	};
	ClubFoot = TEXT("쇼다운");
	return Full(SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(0, 16, 0, 28)[TopLine]
		+ SVerticalBox::Slot().AutoHeight().Padding(96, 0)[bClubSdLine ? LinePanel : BigPanel(Reward, Middle, RightSide)]
		+ SVerticalBox::Slot().AutoHeight().Padding(92, 42, 92, 0)[Gates]
		+ SVerticalBox::Slot().AutoHeight().Padding(276, 46, 276, 0)[SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().FillWidth(1.0f).Padding(0, 0, 20, 0)[Big(bClubSdLine ? TEXT("타선 닫기") : TEXT("타선 보기"), [this] { bClubSdLine = !bClubSdLine; bAnew = true; Session->Touch(); }, TEXT("club_sd_line"))]
			+ SHorizontalBox::Slot().FillWidth(1.0f).Padding(0, 0, 20, 0)[Big(TEXT("관전"), [this] { ClubShowdownGo(1); }, TEXT("club_sd_play_1"))]
			+ SHorizontalBox::Slot().FillWidth(1.0f).Padding(0, 0, 20, 0)[Big(TEXT("자동 결과"), [this] { ClubShowdownGo(2); }, TEXT("club_sd_play_2"))]
			+ SHorizontalBox::Slot().FillWidth(1.0f)[Big(bClubSdQuit ? TEXT("한 번 더 누르면 포기") : TEXT("포기"), [this]
				{
					if (!bClubSdQuit)
					{
						bClubSdQuit = true;
					}
					else
					{
						bClubSdQuit = false;
						kbu::cards::QuitShowdown(*ClubRun().Mine);
						ClubKeep();
						bAnew = true;
					}
					Session->Touch();
				}, TEXT("club_sd_quit"))]]);
}

// 화면 확인용: -KbuClubShowdown=1 쇼다운 화면. -KbuSdStart=1 새 판, -KbuSdDraft=n 드래프트 n번 (매번 첫 후보),
// -KbuSdPlay=n 관문 n개를 자동 결과로 (이기면 -KbuSdTake=k 번째 보상, 기본 2 보너스), 마지막 경기 결과 화면에서 멈춤.
// -KbuSdWatch=1 은 그다음 관문을 관전으로 연다. -KbuSdWin=n 은 관문 n개를 이긴 것으로 (보상 고르는 화면)
void SKbuUi::ClubShowdownTest()
{
	static bool bDone = false;
	if (bDone)
	{
		return;
	}
	bDone = true;
	int32 On = 0;
	if (!FParse::Value(FCommandLine::Get(), TEXT("KbuClubShowdown="), On) || On == 0)
	{
		return;
	}
	FClubRun& R = ClubRun();
	ClubPage = 15;
	int32 Start = 0;
	FParse::Value(FCommandLine::Get(), TEXT("KbuSdStart="), Start);
	if (Start == 1)
	{
		kbu::cards::StartShowdown(*R.Cat, *R.Mine, kbu::cards::Showdowns().front());
	}
	int32 Draft = 0;
	FParse::Value(FCommandLine::Get(), TEXT("KbuSdDraft="), Draft);
	for (int32 I = 0; I < Draft; ++I)
	{
		kbu::cards::ShowdownDraft(*R.Cat, *R.Mine, 0);
	}
	int32 Win = 0; // -KbuSdWin=n: 관문 n개를 이긴 것으로 (사이 보상은 보너스, 마지막 보상 고르는 화면에서 멈춤)
	FParse::Value(FCommandLine::Get(), TEXT("KbuSdWin="), Win);
	int32 WinTake = 2; // -KbuSdWinTake=k: 사이 보상 (0 드래프트, 1 혜택, 2 보너스)
	FParse::Value(FCommandLine::Get(), TEXT("KbuSdWinTake="), WinTake);
	for (int32 I = 0; I < Win && R.Mine->showdown.active; ++I)
	{
		if (R.Mine->showdown.choosing)
		{
			kbu::cards::ShowdownTake(*R.Mine, WinTake);
		}
		while (R.Mine->showdown.picks > 0)
		{
			kbu::cards::ShowdownDraft(*R.Cat, *R.Mine, 0);
		}
		kbu::cards::FinishShowdownGame(*R.Mine, kbu::cards::Showdowns().front(), 99, true, false);
	}
	int32 Play = 0;
	int32 Take = 2;
	FParse::Value(FCommandLine::Get(), TEXT("KbuSdPlay="), Play);
	FParse::Value(FCommandLine::Get(), TEXT("KbuSdTake="), Take);
	for (int32 I = 0; I < Play && R.Mine->showdown.active; ++I)
	{
		if (R.Mine->showdown.choosing)
		{
			kbu::cards::ShowdownTake(*R.Mine, Take);
		}
		while (R.Mine->showdown.picks > 0)
		{
			kbu::cards::ShowdownDraft(*R.Cat, *R.Mine, 0);
		}
		ClubShowdownGo(2);
		Session->LeaveMatch();
	}
	int32 Watch = 0;
	FParse::Value(FCommandLine::Get(), TEXT("KbuSdWatch="), Watch);
	if (Watch == 1 && R.Mine->showdown.active) // 지금 관문을 관전으로 (3D 경기 화면)
	{
		if (R.Mine->showdown.choosing)
		{
			kbu::cards::ShowdownTake(*R.Mine, Take);
		}
		while (R.Mine->showdown.picks > 0)
		{
			kbu::cards::ShowdownDraft(*R.Cat, *R.Mine, 0);
		}
		Session->bShowIntro = false; // 확인용: 소개 없이 바로 첫 공부터 (설정은 저장하지 않는다)
		ClubShowdownGo(1);
		return;
	}
	ClubKeep();
}
