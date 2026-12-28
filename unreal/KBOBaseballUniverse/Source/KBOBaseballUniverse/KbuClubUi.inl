// 다이아몬드 클럽 화면 (docs/34). KbuUi.cpp 끝에서 불러 그 파일의 화면 부품(Text, Spin, Paper …)을 함께 쓴다.
// 1차례: 카드 읽기와 카드 목록·상세 (보유와 상관없이 도감으로 전부 보기)

#include "Dom/JsonObject.h"
#include "HAL/FileManager.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "kbu/cards/club_market.hpp"

namespace
{
// 등급: 베이스·노말·스페셜·레어·에픽·레전더리 (docs/31 §4.1 색)
const TCHAR* const ClubTierIds[] = {TEXT("base"), TEXT("normal"), TEXT("special"), TEXT("rare"), TEXT("epic"), TEXT("legendary")};
const TCHAR* const ClubTierKo[] = {TEXT("베이스"), TEXT("노말"), TEXT("스페셜"), TEXT("레어"), TEXT("에픽"), TEXT("레전더리")};
const uint32 ClubTierColor[] = {0x5C6168, 0x3A8DDE, 0xF08A24, 0xC8193C, 0x8E44C9, 0xE8B923};

// 구단 컬렉션 순서 (docs/31 §7.2)
const TCHAR* const ClubTeamIds[] = {TEXT("kbo:team_kia"), TEXT("kbo:team_lg"), TEXT("kbo:team_hanwha"), TEXT("kbo:team_kiwoom"), TEXT("kbo:team_nc"), TEXT("kbo:team_samsung"), TEXT("kbo:team_lotte"), TEXT("kbo:team_doosan"), TEXT("kbo:team_ssg"), TEXT("kbo:team_kt")};
const TCHAR* const ClubTeamKo[] = {TEXT("KIA"), TEXT("LG"), TEXT("한화"), TEXT("키움"), TEXT("NC"), TEXT("삼성"), TEXT("롯데"), TEXT("두산"), TEXT("SSG"), TEXT("KT")};

// 카드 목록의 시리즈 거르기 (0 은 전체)
const TCHAR* const ClubSeriesIds[] = {TEXT(""), TEXT("live27"), TEXT("newuniform27"), TEXT("original82"), TEXT("captain"), TEXT("record"), TEXT("awards"), TEXT("retired"), TEXT("prime"), TEXT("franchise"), TEXT("allstar"), TEXT("milestone"), TEXT("reward"), TEXT("rookie"), TEXT("breakout"), TEXT("veteran"), TEXT("halfhero"), TEXT("postseason"), TEXT("lastdance"), TEXT("foundation"), TEXT("weekly27"), TEXT("spotlight27")}; // reward: 구단 프로그램·컬렉션 보상 카드. 13~ 더쇼 대응 레전드 시리즈 (2026-12-25)

struct FClubCard
{
	FString Id;
	FString Series;
	FString SeriesKo;
	FString Name;
	FString Team;   // 그 시즌의 구단 (kbo:team_haitai)
	FString Org;    // 지금 구단 (kbo:team_kia)
	FString TeamKo; // 그 시즌 구단 이름
	FString Pos;    // P, C, 1B …
	FString Hand;   // 우투우타
	FString Image;  // 카드 그림 파일. 없으면 화면에서 그린다
	FString Get;    // 얻는 곳
	FString Kind;   // 거르기에 쓰는 시리즈 (live27, record, prime …)
	uint32 Color = 0x1F3A5F; // 구단 색
	int32 Ovr = 0;
	int32 Tier = 0;
	int32 Season = 0;
	bool bPitcher = false;
	bool bTrade = true;
	TArray<TPair<FString, int32>> Skills;
	TArray<FString> Pitches;
};

FString ClubPosKo(const FString& P)
{
	static const TMap<FString, FString> Names = {{TEXT("P"), TEXT("투수")}, {TEXT("SP"), TEXT("선발 투수")}, {TEXT("RP"), TEXT("중간 투수")}, {TEXT("CP"), TEXT("마무리 투수")}, {TEXT("C"), TEXT("포수")}, {TEXT("1B"), TEXT("1루수")}, {TEXT("2B"), TEXT("2루수")}, {TEXT("3B"), TEXT("3루수")}, {TEXT("SS"), TEXT("유격수")},
		{TEXT("LF"), TEXT("좌익수")}, {TEXT("CF"), TEXT("중견수")}, {TEXT("RF"), TEXT("우익수")}, {TEXT("DH"), TEXT("지명타자")}};
	const FString* Found = Names.Find(P);
	return Found ? *Found : P;
}

// 0 전체, 1 투수, 2 포수, 3 내야, 4 외야, 5 지명
int32 ClubPosGroup(const FString& P)
{
	if (P == TEXT("P") || P == TEXT("SP") || P == TEXT("RP") || P == TEXT("CP")) { return 1; }
	if (P == TEXT("C")) { return 2; }
	if (P == TEXT("1B") || P == TEXT("2B") || P == TEXT("3B") || P == TEXT("SS")) { return 3; }
	if (P == TEXT("LF") || P == TEXT("CF") || P == TEXT("RF")) { return 4; }
	return 5;
}

FString ClubTeamShort(const FString& Id)
{
	for (int32 I = 0; I < UE_ARRAY_COUNT(ClubTeamIds); ++I)
	{
		if (Id == ClubTeamIds[I])
		{
			return ClubTeamKo[I];
		}
	}
	return FString();
}

// 이 카드를 얻는 곳 (docs/31 §17)
FString ClubWhere(const TSharedPtr<FJsonObject>& C, const FString& Series)
{
	const TSharedPtr<FJsonObject>* A = nullptr;
	if (C->TryGetObjectField(TEXT("acquire"), A) && A && A->IsValid())
	{
		const FString Type = (*A)->GetStringField(TEXT("type"));
		if (Type == TEXT("xpPath"))
		{
			return FString::Printf(TEXT("1회 XP 보상 길 %s XP%s"), *FText::AsNumber(static_cast<int32>((*A)->GetNumberField(TEXT("xp")))).ToString(), (*A)->HasField(TEXT("boss")) ? TEXT(" (마지막 보상)") : TEXT(""));
		}
		if (Type == TEXT("program"))
		{
			return FString::Printf(TEXT("%s 프로그램 %d점"), Series == TEXT("original82") ? TEXT("원년 1982") : TEXT("새 유니폼"), static_cast<int32>((*A)->GetNumberField(TEXT("points"))));
		}
		if (Type == TEXT("collection"))
		{
			return FString::Printf(TEXT("%s 컬렉션 %d장 모으기"), Series == TEXT("original82") ? TEXT("원년 1982") : TEXT("새 유니폼"), static_cast<int32>((*A)->GetNumberField(TEXT("count"))));
		}
		if (Type == TEXT("chase"))
		{
			const FString Pack = (*A)->GetStringField(TEXT("pack"));
			return FString::Printf(TEXT("Chase %s 팩 특집 카드"), *Pack.RightChop(5));
		}
		if (Type == TEXT("exchange"))
		{
			return TEXT("교환소");
		}
		if (Type == TEXT("shop"))
		{
			return TEXT("시리즈 팩, 시장");
		}
		if (Type == TEXT("pack"))
		{
			return TEXT("일반·헤드라이너 팩, 시장");
		}
	}
	const TSharedPtr<FJsonObject>* P = nullptr;
	if (C->TryGetObjectField(TEXT("program"), P) && P && P->IsValid())
	{
		return FString::Printf(TEXT("%s 구단 프로그램 (%s 주장)"), *ClubTeamShort((*P)->GetStringField(TEXT("teamId"))), (*P)->GetStringField(TEXT("slot")) == TEXT("pitcher") ? TEXT("투수") : TEXT("타자"));
	}
	const TSharedPtr<FJsonObject>* L = nullptr;
	if (C->TryGetObjectField(TEXT("collection"), L) && L && L->IsValid())
	{
		const FString Type = (*L)->GetStringField(TEXT("type"));
		if (Type == TEXT("team"))
		{
			return FString::Printf(TEXT("%s 컬렉션 완성 보상"), *ClubTeamShort((*L)->GetStringField(TEXT("teamId"))));
		}
		return FString::Printf(TEXT("%s 컬렉션 완성 보상"), *(*L)->GetStringField(TEXT("nameKo")));
	}
	FString Entry;
	C->TryGetStringField(TEXT("entry"), Entry);
	return Entry == TEXT("rookie") ? TEXT("2027 신인. 팩, 시장") : Entry == TEXT("newForeign") ? TEXT("새 외국인. 팩, 시장") : TEXT("팩, 시장");
}

int32 ClubSellable(const FString& Id); // 그중 팔 수 있는 장수 (KbuClubHome.inl)
bool ClubInCollection(const std::string& Id); // 컬렉션에 등록했는가 (KbuClubHome.inl)
int32 ClubOwns(const FString& Id); // 내 구단이 가진 장수 (KbuClubHome.inl)
int64 ClubSellPrice(const FString& Id); // 시장에서 바로 사는 값, 못 팔면 -1 (KbuClubHome.inl)

// 카드 파일(cards/<시리즈>/cards.json)과 그림(cards/<시리즈>/images/team_*/<이름>_<연도>.png)을 처음 쓸 때 한 번 읽는다
const TArray<FClubCard>& ClubAll()
{
	static TArray<FClubCard> All;
	static bool bRead = false;
	if (bRead)
	{
		return All;
	}
	bRead = true;
	const FString Dir = FPaths::ConvertRelativePathToFull(FKbuCoreData::FindPackDirectory() / TEXT("cards"));
	auto Load = [](const FString& File)
	{
		FString Text;
		TSharedPtr<FJsonObject> Root;
		if (FFileHelper::LoadFileToString(Text, *File))
		{
			FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), Root);
		}
		return Root;
	};
	const TSharedPtr<FJsonObject> Index = Load(Dir / TEXT("series.json"));
	const TArray<TSharedPtr<FJsonValue>>* Series = nullptr;
	if (!Index || !Index->TryGetArrayField(TEXT("series"), Series))
	{
		return All;
	}
	for (const TSharedPtr<FJsonValue>& S : *Series)
	{
		const TSharedPtr<FJsonObject> Head = S->AsObject();
		const FString Id = Head->GetStringField(TEXT("id"));
		const FString SeriesKo = Head->GetStringField(TEXT("nameKo"));
		const TSharedPtr<FJsonObject> Root = Load(Dir / Head->GetStringField(TEXT("file")));
		const TArray<TSharedPtr<FJsonValue>>* Cards = nullptr;
		if (!Root || !Root->TryGetArrayField(TEXT("cards"), Cards))
		{
			continue;
		}
		TArray<FString> Files;
		IFileManager::Get().FindFilesRecursive(Files, *(Dir / Id / TEXT("images")), TEXT("*.png"), true, false);
		TMap<FString, FString> Images;
		for (const FString& F : Files)
		{
			// 이름_연도.png, 같은 이름이 있는 라이브 카드는 이름_연도_p선수번호.png
			const FString Base = FPaths::GetBaseFilename(F);
			Images.Add(Base, F);
			if (const int32 At = Base.Find(TEXT("_p"), ESearchCase::CaseSensitive, ESearchDir::FromEnd); At > 0)
			{
				Images.Add(Base.Mid(At + 1), F);
			}
		}
		for (const TSharedPtr<FJsonValue>& V : *Cards)
		{
			const TSharedPtr<FJsonObject> C = V->AsObject();
			FClubCard Card;
			Card.Id = C->GetStringField(TEXT("cardId"));
			Card.Series = Id;
			Card.SeriesKo = SeriesKo;
			Card.Kind = Id;
			Card.Name = C->GetStringField(TEXT("nameKo"));
			Card.Team = C->GetStringField(TEXT("teamId"));
			Card.Org = C->GetStringField(TEXT("orgTeamId"));
			Card.Pos = C->GetStringField(TEXT("primaryPosition"));
			if (FString Role; C->TryGetStringField(TEXT("pitcherRole"), Role) && !Role.IsEmpty())
			{
				Card.Pos = Role; // 투수는 P 대신 SP·RP·CP
			}
			Card.Hand = C->GetStringField(TEXT("handKo"));
			Card.Ovr = static_cast<int32>(C->GetNumberField(TEXT("ovr")));
			Card.Season = static_cast<int32>(C->GetNumberField(TEXT("season")));
			const FString Tier = C->GetStringField(TEXT("tier"));
			for (int32 T = 0; T < UE_ARRAY_COUNT(ClubTierIds); ++T)
			{
				Card.Tier = Tier == ClubTierIds[T] ? T : Card.Tier;
			}
			Card.bPitcher = C->GetStringField(TEXT("role")) == TEXT("pitcher");
			bool bSell = true;
			Card.bTrade = !C->TryGetBoolField(TEXT("tradeable"), bSell) || bSell;
			Card.TeamKo = ClubTeamShort(Card.Org);
			FString Color;
			if (C->TryGetStringField(TEXT("teamColor"), Color) && Color.Len() == 7)
			{
				Card.Color = FParse::HexNumber(*Color.RightChop(1));
			}
			const TSharedPtr<FJsonObject>* Record = nullptr;
			if (C->TryGetObjectField(TEXT("recordSeason"), Record) && Record && Record->IsValid())
			{
				Card.TeamKo = (*Record)->GetStringField(TEXT("team"));
			}
			const TSharedPtr<FJsonObject>* Kind = nullptr;
			if (C->TryGetObjectField(TEXT("cardSeries"), Kind) && Kind && Kind->IsValid())
			{
				// "컬렉션 보상"은 얻는 방법이고, 시리즈는 레코드·어워드처럼 카드마다 다르다
				Card.Kind = (*Kind)->GetStringField(TEXT("id"));
				Card.SeriesKo = (*Kind)->GetStringField(TEXT("nameKo"));
			}
			FString Player;
			C->TryGetStringField(TEXT("playerId"), Player);
			const FString* Found = Images.Find(Player.Replace(TEXT("kbo:"), TEXT("")));
			Found = Found ? Found : Images.Find(FString::Printf(TEXT("%s_%d"), *Card.Name, Card.Season));
			if (Found)
			{
				Card.Image = *Found;
			}
			Card.Get = ClubWhere(C, Id);
			const TSharedPtr<FJsonObject>* Bat = nullptr;
			const TSharedPtr<FJsonObject>* Pit = nullptr;
			if (Card.bPitcher && C->TryGetObjectField(TEXT("pitching"), Pit) && Pit && Pit->IsValid())
			{
				const TPair<const TCHAR*, const TCHAR*> Keys[] = {{TEXT("STF"), TEXT("구위")}, {TEXT("CTL"), TEXT("제구")}, {TEXT("CMD"), TEXT("커맨드")}, {TEXT("BRK"), TEXT("변화구")}, {TEXT("STA"), TEXT("체력")}, {TEXT("CLU"), TEXT("위기 관리")}};
				for (const auto& [Key, Ko] : Keys)
				{
					Card.Skills.Add({Ko, static_cast<int32>((*Pit)->GetNumberField(Key))});
				}
				const TArray<TSharedPtr<FJsonValue>>* Arsenal = nullptr;
				if (C->TryGetArrayField(TEXT("arsenal"), Arsenal))
				{
					for (const TSharedPtr<FJsonValue>& A : *Arsenal)
					{
						const TSharedPtr<FJsonObject> P = A->AsObject();
						double Top = 0.0;
						P->TryGetNumberField(TEXT("maxKmh"), Top);
						Card.Pitches.Add(FString::Printf(TEXT("%s|%.0f|%.0f"), *P->GetStringField(TEXT("nameKo")), P->GetNumberField(TEXT("kmh")), Top));
					}
				}
			}
			else if (C->TryGetObjectField(TEXT("batting"), Bat) && Bat && Bat->IsValid())
			{
				auto Get = [&Bat](const TCHAR* Key) { return static_cast<int32>((*Bat)->GetNumberField(Key)); };
				Card.Skills = {{TEXT("컨택"), (Get(TEXT("CON_L")) + Get(TEXT("CON_R"))) / 2}, {TEXT("파워"), (Get(TEXT("POW_L")) + Get(TEXT("POW_R"))) / 2}, {TEXT("선구"), Get(TEXT("EYE"))},
					{TEXT("주력"), Get(TEXT("SPD"))}, {TEXT("수비"), (Get(TEXT("FLD_RANGE")) + Get(TEXT("FLD_HANDS")) + Get(TEXT("FLD_REACT"))) / 3}, {TEXT("송구"), (Get(TEXT("ARM_STR")) + Get(TEXT("ARM_ACC"))) / 2}};
			}
			All.Add(MoveTemp(Card));
		}
	}
	return All;
}

// 모든 카드 그림은 1000x1560 (폭 ÷ 높이). 카드 칸도 이 비율로 그려야 그림이 퍼지지 않는다 (2026-12-28 크기 통일)
constexpr float kClubCardShape = 1000.0f / 1560.0f;

// 카드 그림. 큰 그림(1000x1560)을 그대로 올리면 무거우므로 높이 480 으로 줄여 한 번만 읽는다
const FSlateBrush* ClubArt(const FString& File)
{
	static TMap<FString, TUniquePtr<FSlateBrush>> Cache;
	TUniquePtr<FSlateBrush>& Kept = Cache.FindOrAdd(File);
	if (!Kept)
	{
		Kept = MakeUnique<FSlateBrush>();
		Kept->DrawAs = ESlateBrushDrawType::NoDrawType;
		FImage Whole;
		if (FImageUtils::LoadImage(*File, Whole))
		{
			Whole.ChangeFormat(ERawImageFormat::BGRA8, EGammaSpace::sRGB);
			FImage Less;
			const int32 Tall = FMath::Min(Whole.SizeY, 480);
			Whole.ResizeTo(Less, FMath::Max(1, Whole.SizeX * Tall / FMath::Max(Whole.SizeY, 1)), Tall, ERawImageFormat::BGRA8, EGammaSpace::sRGB);
			if (UTexture2D* Made = FImageUtils::CreateTexture2DFromImage(Less))
			{
				Made->AddToRoot();
				Kept->SetResourceObject(Made);
				Kept->ImageSize = FVector2D(Less.SizeX, Less.SizeY);
				Kept->DrawAs = ESlateBrushDrawType::Image;
			}
		}
	}
	return Kept->DrawAs == ESlateBrushDrawType::Image ? Kept.Get() : nullptr;
}

// ---- 새 화면 공통 부품 (시안 C안)

// 흰 판. bTop: 위에 노란 띠 (오른쪽 정보 판)
TSharedRef<SWidget> ClubPanel(TSharedRef<SWidget> Inside, FMargin Pad = FMargin(30, 26), bool bTop = false)
{
	return SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight()[SNew(SBox).HeightOverride(bTop ? 8.0f : 0.0f)[SNew(SImage).Image(White()).ColorAndOpacity(Hex(KbuYellow))]]
		+ SVerticalBox::Slot().FillHeight(1.0f)[SNew(SBorder).BorderImage(White()).BorderBackgroundColor(Hex(0xF7F8FA, 0.96f)).Padding(Pad)[Inside]];
}

// 단추: 왼쪽 막대 + 바탕 (주 단추는 노랑·남색 막대, 보조는 회색). 고르면 테두리와 조금 커짐
TSharedRef<SWidget> ClubDeed(const FString& Name, TFunction<void()> Run, const FString& Key, bool bMain, bool bStart = false, const FString& Sub = FString(), float Tall = 60.0f)
{
	TSharedRef<SVerticalBox> Words = SNew(SVerticalBox) + SVerticalBox::Slot().AutoHeight()[Text(Name, 22, KbuInk, true)];
	if (!Sub.IsEmpty())
	{
		Words->AddSlot().AutoHeight()[Text(Sub, 14, Hex(0x3A4656), true)];
	}
	const TSharedRef<SBorder> Body_ = SNew(SBorder).BorderImage(White()).BorderBackgroundColor(FLinearColor::Transparent).Padding(0)[SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().AutoWidth()[SNew(SBox).WidthOverride(8)[SNew(SImage).Image(White()).ColorAndOpacity(bMain ? Hex(KbuNavy) : Hex(0xC9D1D9))]]
		+ SHorizontalBox::Slot().FillWidth(1.0f)[SNew(SBorder).BorderImage(White()).BorderBackgroundColor(bMain ? Hex(KbuYellow) : Hex(0xE3E8EE)).Padding(FMargin(34, 0))[SNew(SBox).HeightOverride(Tall).VAlign(VAlign_Center).HAlign(HAlign_Center)[Words]]]];
	const TWeakPtr<SWidget> Self = Body_;
	Body_->SetCursor(EMouseCursor::Hand);
	Body_->SetOnMouseButtonDown(FPointerEventHandler::CreateLambda([Run](const FGeometry&, const FPointerEvent&) { Run(); return FReply::Handled(); }));
	Pickable(Body_, Run, Key, bStart);
	return SNew(SBorder).BorderImage(White()).Padding(3).BorderBackgroundColor(TAttribute<FSlateColor>::CreateLambda([Self] { return FSlateColor(Hot(Self) ? KbuInk : FLinearColor::Transparent); }))[Body_];
}

// 그림 칸: 그림 위로 아래가 밝아지고 이름·설명. 고르면 노란 테두리
TSharedRef<SBorder> ClubTile(const FString& Name, const FString& Sub, TSharedRef<SWidget> Art, TFunction<void()> Run, const FString& Key, bool bSoon, float Tall, bool bStart = false, int32 Big = 28)
{
	TSharedRef<SVerticalBox> Fade = SNew(SVerticalBox) + SVerticalBox::Slot().FillHeight(0.3f);
	for (int32 I = 0; I < 48; ++I)
	{
		Fade->AddSlot().FillHeight(0.7f / 48.0f)[SNew(SImage).Image(White()).ColorAndOpacity(Hex(0xFAFBFC, FMath::Min(0.97f, 0.02f + I * 0.021f)))];
	}
	TSharedRef<SOverlay> Face = SNew(SOverlay)
		+ SOverlay::Slot()[SNew(SBox).Clipping(EWidgetClipping::ClipToBounds)[SNew(SScaleBox).Stretch(EStretch::ScaleToFill).VAlign(VAlign_Top)[Art]]]
		+ SOverlay::Slot()[Fade]
		+ SOverlay::Slot().VAlign(VAlign_Bottom).Padding(22, 0, 16, 16)[SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight()[Text(Name, Big, KbuInk, true)]
			+ SVerticalBox::Slot().AutoHeight()[Text(Sub, 16, Hex(0x3A4656), true)]];
	if (bSoon)
	{
		Face->AddSlot().HAlign(HAlign_Right).VAlign(VAlign_Top).Padding(0, 6, 6, 0)[SNew(SBorder).BorderImage(White()).BorderBackgroundColor(FLinearColor::White).Padding(2)[SNew(SBorder).BorderImage(White()).BorderBackgroundColor(Hex(KbuNavy)).Padding(FMargin(10, 3))[Text(TEXT("곧 열림"), 14, FLinearColor::White, true)]]];
	}
	const TSharedRef<SBorder> Frame = SNew(SBorder).BorderImage(White()).Padding(6)[SNew(SBox).HeightOverride(Tall)[Face]];
	const TWeakPtr<SWidget> Self = Frame;
	Frame->SetBorderBackgroundColor(TAttribute<FSlateColor>::CreateLambda([Self] { return FSlateColor(Hot(Self) ? Hex(KbuYellow) : Hex(0xFAFBFC, 0.0f)); }));
	Frame->SetCursor(EMouseCursor::Hand);
	Frame->SetOnMouseButtonDown(FPointerEventHandler::CreateLambda([Run](const FGeometry&, const FPointerEvent&) { if (Run) { Run(); } return FReply::Handled(); }));
	Pickable(Frame, Run, Key, bStart);
	return Frame;
}

// 이름표 (작은 회색 글 위, 큰 글 아래)
TSharedRef<SWidget> ClubStat(const FString& Label, const FString& Value, int32 Size = 26, const FLinearColor& Color = KbuInk)
{
	return SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight()[Text(Label, 15, Hex(0x5B6878), true)]
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 2, 0, 0)[Text(Value, Size, Color, true)];
}

} // namespace

// 카드 그림 한 장. 그림이 없는 카드(라이브 카드 대부분)는 등급 색 바탕, 구단 마크, OVR 판, 이름 띠로 그린다 (docs/34 §4.3)
TSharedRef<SWidget> SKbuUi::ClubCard(int32 Index, float Tall)
{
	const FClubCard& C = ClubAll()[Index];
	const float Wide = FMath::RoundToFloat(Tall * kClubCardShape);
	if (const FSlateBrush* Drawn = C.Image.IsEmpty() ? nullptr : ClubArt(C.Image))
	{
		return SNew(SBox).WidthOverride(Wide).HeightOverride(Tall)[SNew(SImage).Image(Drawn)];
	}
	const FLinearColor Club_ = Hex(C.Color);
	const FLinearColor Deep = FMath::Lerp(Club_, Hex(0x0B1118), 0.45f);
	const float S = Tall / 480.0f; // 큰 카드 기준 비율
	auto Px = [S](float V) { return FMath::Max(V * S, 1.0f); };
	auto Sz = [S](int32 V) { return FMath::Max(FMath::RoundToInt(V * S), 8); };
	TeamId Mark;
	if (const auto Data = Session->Data())
	{
		for (std::size_t I = 0; I < Data->Pack.teams.size(); ++I)
		{
			if (KbuToFString(Data->Pack.teams[I].sourceId) == C.Org)
			{
				Mark = TeamId(static_cast<uint32>(I));
			}
		}
	}
	// 확정한 T 판: 판 폭은 카드 폭의 20%, 숫자는 게임이 얹는다
	const float PlateW = Wide * 0.24f;
	const float PlateH = PlateW * 245.0f / 216.0f;
	const TSharedRef<SWidget> Plate_ = SNew(SBox).WidthOverride(PlateW).HeightOverride(PlateH)[SNew(SOverlay)
		+ SOverlay::Slot()[SNew(SImage).Image(Picture(FString::Printf(TEXT("club/badge_%s.png"), ClubTierIds[C.Tier])))]
		+ SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Center).Padding(0, 0, Px(4), Px(6))[Text(FString::FromInt(C.Ovr), Sz(40), FLinearColor::White, true)]];
	// 사진이 없는 자리: 구단 색 바탕 위에 타자·투수 실루엣
	return SNew(SBox).WidthOverride(Wide).HeightOverride(Tall)[SNew(SBorder).BorderImage(White()).BorderBackgroundColor(Hex(0xF4F6F8)).Padding(Px(5))[SNew(SOverlay)
		+ SOverlay::Slot()[SNew(SImage).Image(White()).ColorAndOpacity(Deep)]
		+ SOverlay::Slot().VAlign(VAlign_Top)[SNew(SBox).HeightOverride(Tall * 0.75f)[SNew(SImage).Image(Picture(TEXT("club/glow_top.png"))).ColorAndOpacity(FMath::Lerp(Club_, FLinearColor::White, 0.25f))]]
		+ SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Top).Padding(0, Tall * 0.14f, 0, 0)[SNew(SBox).RenderOpacity(0.13f)[Badge(Mark, Tall * 0.42f)]]
		+ SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Bottom).Padding(0, 0, 0, Tall * 0.12f)[SNew(SBox).HeightOverride(Tall * 0.74f).WidthOverride(Tall * 0.74f * 0.75f)
			[SNew(SImage).Image(Picture(C.bPitcher ? TEXT("club/sil_pitch.png") : TEXT("club/sil_bat.png"))).ColorAndOpacity(FMath::Lerp(Deep, FLinearColor::White, 0.34f))]]
		+ SOverlay::Slot().VAlign(VAlign_Top).HAlign(HAlign_Left)[SNew(SBox).WidthOverride(Px(10)).HeightOverride(Tall * 0.3f)[SNew(SImage).Image(White()).ColorAndOpacity(Club_)]]
		+ SOverlay::Slot().VAlign(VAlign_Top).HAlign(HAlign_Right).Padding(0, Px(6), Px(6), 0)[Plate_]
		+ SOverlay::Slot().VAlign(VAlign_Bottom)[SNew(SBox).HeightOverride(Tall * 0.36f)[SNew(SImage).Image(Picture(TEXT("club/glow_bottom.png"))).ColorAndOpacity(Hex(0x05080C, 0.92f))]]
		+ SOverlay::Slot().VAlign(VAlign_Bottom).Padding(FMargin(Px(14), 0, Px(14), Px(12)))[SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Bottom).Padding(0, 0, Px(10), Px(2))[Badge(Mark, Tall * 0.085f)]
			+ SHorizontalBox::Slot().FillWidth(1.0f).VAlign(VAlign_Bottom)[SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Right)[Cut(C.Name, Sz(C.Name.Len() >= 5 ? 25 : C.Name.Len() == 4 ? 30 : 34), FLinearColor::White, true)]
				+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Right)[Cut(Tall < 200.0f ? C.Pos : FString::Printf(TEXT("%s · %s"), *C.Pos, *C.Hand), Sz(18), Hex(0xD5DCE3))]]]]];
}

// 능력 막대. 값이 높을수록 등급 색(파랑·주황·빨강·보라)으로
static TSharedRef<SWidget> ClubMeter(const FString& Name, int32 Value)
{
	const uint32 Color = Value >= 85 ? ClubTierColor[4] : Value >= 75 ? ClubTierColor[3] : Value >= 65 ? ClubTierColor[2] : Value >= 55 ? ClubTierColor[1] : ClubTierColor[0];
	const float At = FMath::Clamp(Value / 100.0f, 0.02f, 1.0f);
	return SNew(SBox).HeightOverride(40)[SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[SNew(SBox).WidthOverride(104)[Text(Name, 17, KbuDim)]]
		+ SHorizontalBox::Slot().FillWidth(1.0f).VAlign(VAlign_Center)[SNew(SBox).HeightOverride(12)[SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().FillWidth(At)[SNew(SImage).Image(White()).ColorAndOpacity(Hex(Color))]
			+ SHorizontalBox::Slot().FillWidth(1.0f - At + 0.001f)[SNew(SImage).Image(White()).ColorAndOpacity(Hex(0xDCE1E6))]]]
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(16, 0, 0, 0)[SNew(SBox).WidthOverride(44).HAlign(HAlign_Right)[Text(FString::FromInt(Value), 22, Value >= 75 ? Hex(Color) : KbuInk, true)]]];
}

// 고른 카드를 크게: 그림, 이름·시리즈, OVR, 능력, 구종, 얻는 곳
// 카드 그림의 얼굴 쪽만 (OVR 판·이름 띠를 뺀 가운데 위)
const FSlateBrush* ClubFaceArt(const FString& File)
{
	static TMap<FString, TUniquePtr<FSlateBrush>> Cache;
	const FSlateBrush* Whole = ClubArt(File);
	if (!Whole)
	{
		return nullptr;
	}
	TUniquePtr<FSlateBrush>& Kept = Cache.FindOrAdd(File);
	if (!Kept)
	{
		Kept = MakeUnique<FSlateBrush>(*Whole);
		const FVector2f Lo(0.08f, 0.13f);
		const FVector2f Hi(0.78f, 0.58f);
		Kept->SetUVRegion(FBox2f(Lo, Hi));
		Kept->ImageSize = FVector2D(Whole->ImageSize.X * (Hi.X - Lo.X), Whole->ImageSize.Y * (Hi.Y - Lo.Y));
	}
	return Kept.Get();
}

TSharedRef<SWidget> SKbuUi::ClubBestArt(const FString& Org, bool bMine)
{
	const TArray<FClubCard>& All = ClubAll();
	int32 Best = INDEX_NONE;
	for (int32 I = 0; I < All.Num(); ++I)
	{
		const bool bOk = bMine ? ClubOwns(All[I].Id) > 0 : (All[I].Org == Org && All[I].Series == TEXT("live27"));
		if (bOk && !All[I].Image.IsEmpty() && (Best == INDEX_NONE || All[I].Ovr > All[Best].Ovr))
		{
			Best = I;
		}
	}
	if (Best != INDEX_NONE)
	{
		if (const FSlateBrush* B = ClubFaceArt(All[Best].Image))
		{
			return SNew(SImage).Image(B);
		}
	}
	return SNew(SImage).Image(Picture(TEXT("new_jamsil_night.jpg")));
}

TSharedRef<SWidget> SKbuUi::ClubLook(int32 Index, bool bNarrow)
{
	// 카드 화면 오른쪽 판 (시안 07): 시리즈·등급, 이름과 큰 OVR, 능력 막대, 구종, 얻는 곳·가진 장수·시세
	const FClubCard& C = ClubAll()[Index];
	TSharedRef<SVerticalBox> Info = SNew(SVerticalBox);
	Info->AddSlot().AutoHeight()[SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().FillWidth(1.0f).VAlign(VAlign_Top)[SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Left)[SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth()[SNew(SBorder).BorderImage(White()).BorderBackgroundColor(KbuInk).Padding(FMargin(12, 3))[Text(C.SeriesKo, 15, FLinearColor::White, true)]]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(10, 0, 6, 0)[SNew(SBox).WidthOverride(11).HeightOverride(11)[SNew(SImage).Image(White()).ColorAndOpacity(Hex(ClubTierColor[C.Tier]))]]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[Text(ClubTierKo[C.Tier], 15, KbuInk, true)]]
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 10, 0, 0)[Cut(C.Name, 44, KbuInk, true)]
			+ SVerticalBox::Slot().AutoHeight()[Cut(FString::Printf(TEXT("%d %s · %s · %s"), C.Season, *C.TeamKo, *ClubPosKo(C.Pos), *C.Hand), 17, Hex(0x3A4656), true)]]
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Top).Padding(14, -10, 0, 0)[Text(FString::FromInt(C.Ovr), 82, KbuInk, true)]];
	Info->AddSlot().AutoHeight().Padding(0, 20, 0, 4)[Text(C.bPitcher ? TEXT("투구 능력") : TEXT("타격·수비 능력"), 15, Hex(0x5B6878), true)];
	for (const auto& [Name, Value] : C.Skills)
	{
		Info->AddSlot().AutoHeight()[ClubMeter(Name, Value)];
	}
	if (!C.Pitches.IsEmpty())
	{
		FString Line;
		for (const FString& P : C.Pitches)
		{
			TArray<FString> Part;
			P.ParseIntoArray(Part, TEXT("|"));
			Line += (Line.IsEmpty() ? TEXT("") : TEXT(" · ")) + (Part.IsValidIndex(0) ? Part[0] : FString()) + (Part.IsValidIndex(1) ? TEXT(" ") + Part[1] : FString());
		}
		Info->AddSlot().AutoHeight().Padding(0, 14, 0, 0)[Text(TEXT("구종 (km/h)"), 15, Hex(0x5B6878), true)];
		Info->AddSlot().AutoHeight().Padding(0, 2, 0, 0)[Wrap(Line, 17, KbuInk, true)];
	}
	const int32 Have = ClubOwns(C.Id);
	const int64 Sell = C.bTrade ? ClubSellPrice(C.Id) : -1;
	const FString Price = Sell >= 0 ? FText::AsNumber(Sell).ToString() + TEXT(" 코인") : FString(TEXT("No Sell"));
	auto Row = [](const FString& L, const FString& V)
	{
		return SNew(SBox).HeightOverride(30)[SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[Text(L, 16, Hex(0x3A4656), true)]
			+ SHorizontalBox::Slot().FillWidth(1.0f).VAlign(VAlign_Center).HAlign(HAlign_Right).Padding(16, 0, 0, 0)[Cut(V, 16, KbuInk, true)]];
	};
	Info->AddSlot().AutoHeight().Padding(0, 22, 0, 0)[SNew(SBorder).BorderImage(White()).BorderBackgroundColor(Hex(0xE9EDF1)).Padding(FMargin(18, 10))[SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight()[Row(TEXT("획득처"), C.Get)]
		+ SVerticalBox::Slot().AutoHeight()[Row(TEXT("보유 수량"), (Have > 0 ? FString::Printf(TEXT("%d장"), Have) : FString(TEXT("없음"))) + (C.bTrade && Have > ClubSellable(C.Id) ? FString::Printf(TEXT(" (No Sell %d장)"), Have - ClubSellable(C.Id)) : FString()) + (ClubInCollection(KbuToUtf8(C.Id)) ? TEXT(" · 컬렉션 등록됨") : TEXT("")))]
		+ SVerticalBox::Slot().AutoHeight()[Row(TEXT("시장 시세"), Price)]]];
	return Info;
}

// 카드 목록: 위쪽에 거르기, 왼쪽에 카드 격자, 오른쪽에 고른 카드
TSharedRef<SWidget> SKbuUi::ClubCards()
{
	const TArray<FClubCard>& All = ClubAll();
	TArray<int32> Shown;
	for (int32 I = 0; I < All.Num(); ++I)
	{
		const FClubCard& C = All[I];
		if ((ClubMine == 1 && ClubOwns(C.Id) <= 0) || (ClubSeries == 12 ? !(C.Series == TEXT("captain") || C.Series == TEXT("collection")) : ClubSeries > 0 && C.Kind != ClubSeriesIds[ClubSeries]) || (ClubTier > 0 && C.Tier != UE_ARRAY_COUNT(ClubTierIds) - ClubTier) || (ClubPos > 0 && ClubPosGroup(C.Pos) != ClubPos) || (ClubTeam > 0 && C.Org != ClubTeamIds[ClubTeam - 1]))
		{
			continue;
		}
		Shown.Add(I);
	}
	Shown.Sort([&All, this](int32 A, int32 B)
		{
			const FClubCard& X = All[A];
			const FClubCard& Y = All[B];
			if (ClubSort == 1)
			{
				return X.Name < Y.Name;
			}
			return X.Ovr != Y.Ovr ? X.Ovr > Y.Ovr : X.Name < Y.Name;
		});

	auto Pick = [this](int32& Field) { return [this, &Field](int32 I) { Field = I; Scrolls.Remove(TEXT("clubcards")); Peeked.Remove(BuiltKey); Session->Touch(); }; };
	TArray<FString> Teams = {TEXT("전체")};
	for (const TCHAR* T : ClubTeamKo)
	{
		Teams.Add(T);
	}
	TSharedRef<SHorizontalBox> Filters = SNew(SHorizontalBox);
	auto Add = [&Filters](TSharedRef<SWidget> W) { Filters->AddSlot().AutoWidth().Padding(0, 0, 10, 0)[W]; };
	Add(Spin(TEXT("시리즈"), {TEXT("전체"), TEXT("라이브 2027"), TEXT("새 유니폼"), TEXT("원년 1982"), TEXT("CAPTAIN"), TEXT("레코드"), TEXT("어워드"), TEXT("영구결번"), TEXT("프라임"), TEXT("프랜차이즈"), TEXT("올스타"), TEXT("마일스톤"), TEXT("보상 카드"), TEXT("루키"), TEXT("브레이크스루"), TEXT("베테랑"), TEXT("후반기 영웅"), TEXT("포스트시즌"), TEXT("라스트 댄스"), TEXT("파운데이션"), TEXT("주간 명장면"), TEXT("스포트라이트")}, ClubSeries, Pick(ClubSeries), false, 164));
	Add(Spin(TEXT("등급"), {TEXT("전체"), TEXT("레전더리"), TEXT("에픽"), TEXT("레어"), TEXT("스페셜"), TEXT("노말"), TEXT("베이스")}, ClubTier, Pick(ClubTier), false, 92));
	Add(Spin(TEXT("포지션"), {TEXT("전체"), TEXT("투수"), TEXT("포수"), TEXT("내야"), TEXT("외야"), TEXT("지명")}, ClubPos, Pick(ClubPos), false, 66));
	Add(Spin(TEXT("구단"), Teams, ClubTeam, Pick(ClubTeam), false, 66));
	Add(Spin(TEXT("정렬"), {TEXT("OVR 높은 순"), TEXT("이름 순")}, ClubSort, Pick(ClubSort), false, 150));

	// 시안 07: 한 줄 일곱 장(카드 폭 통일 뒤 여섯에서 늘림), 가진 카드는 그대로·없는 카드는 흐리게, 고르면 노란 테두리
	constexpr int32 Columns = 7;
	constexpr float Tall = 220.0f;
	const float Step = Tall + 16.0f + 12.0f;
	TArray<TSharedRef<SWidget>> Rows;
	for (int32 R = 0; R * Columns < Shown.Num(); ++R)
	{
		TSharedRef<SHorizontalBox> Line = SNew(SHorizontalBox);
		for (int32 K = 0; K < Columns; ++K)
		{
			const int32 At = R * Columns + K;
			if (!Shown.IsValidIndex(At))
			{
				Line->AddSlot().AutoWidth()[SNew(SBox).WidthOverride(FMath::RoundToFloat(Tall * kClubCardShape) + 16.0f)];
				continue;
			}
			const int32 Index = Shown[At];
			const bool bHave = ClubOwns(All[Index].Id) > 0;
			const TSharedRef<SBorder> Frame = SNew(SBorder).BorderImage(White()).Padding(8)[SNew(SBorder).BorderImage(White()).BorderBackgroundColor(FLinearColor::Transparent).Padding(0)
				.ColorAndOpacity(bHave ? FLinearColor::White : FLinearColor(0.75f, 0.77f, 0.8f, 0.45f))[ClubCard(Index, Tall)]];
			const TWeakPtr<SWidget> Self = Frame;
			Frame->SetBorderBackgroundColor(TAttribute<FSlateColor>::CreateLambda([Self] { return FSlateColor(Hot(Self) ? Hex(KbuYellow) : FLinearColor::Transparent); }));
			Frame->SetCursor(EMouseCursor::Hand);
			Pickable(Frame, TFunction<void()>(), All[Index].Id, At == 0);
			const auto Spot = Frame->GetMetaData<FKbuPick>();
			Spot->Look = [this, Index] { return ClubLook(Index, true); };
			Spot->Top = R * Step;
			Spot->Tall = Step;
			Line->AddSlot().AutoWidth().Padding(0, 0, 12, 0)[Frame];
		}
		Rows.Add(SNew(SBox).HeightOverride(Tall + 16.0f)[Line]);
	}
	TSharedRef<SWidget> Grid = Shown.IsEmpty() ? StaticCastSharedRef<SWidget>(SNew(SBox).Padding(FMargin(6, 20))[Text(TEXT("조건에 맞는 카드가 없습니다"), 20, KbuDim, true)]) : Listed(Rows, TEXT("clubcards"), -1, nullptr, Step);
	Pane = 0.0f;
	Art = TEXT("field_soft.jpg");
	ClubFoot = FString::Printf(TEXT("%s장 중 %s장%s"), *FText::AsNumber(All.Num()).ToString(), *FText::AsNumber(Shown.Num()).ToString(), ClubMine == 1 ? TEXT(" · 보유 카드") : TEXT(""));
	return Full(SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().AutoWidth()[SNew(SBox).WidthOverride(Columns * (FMath::RoundToFloat(Tall * kClubCardShape) + 28.0f) + 14.0f)[SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 16)[SNew(SScaleBox).Stretch(EStretch::ScaleToFit).StretchDirection(EStretchDirection::DownOnly).HAlign(HAlign_Left)[Filters]]
			+ SVerticalBox::Slot().FillHeight(1.0f)[Grid]]]
		+ SHorizontalBox::Slot().FillWidth(1.0f).Padding(30, 0, 0, 0)[ClubPanel(SAssignNew(PeekBox, SBox).VAlign(VAlign_Top), FMargin(34, 30), true)],
		{{EKbuPad::Y, ClubMine == 1 ? TEXT("모든 카드 보기") : TEXT("보유 카드만")}});
}
