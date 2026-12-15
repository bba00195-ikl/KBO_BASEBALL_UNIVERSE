#pragma once

#include "Widgets/SCompoundWidget.h"

#include "KbuSession.h"

class SBox;
class SVerticalBox;

// 화면 전부 (docs/20 7-9): 첫 화면, 친선 경기, 구단 운영, 경기 중 조작 창, 경기 결과.
// 편집기 에셋 없이 Slate 로 만든다. 내용이 바뀌면(UKbuSession::Touch) 화면을 다시 만든다.
class SKbuUi : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SKbuUi) {}
	SLATE_ARGUMENT(UKbuSession*, Session)
	SLATE_END_ARGS()

	void Construct(const FArguments& Args);
	virtual void Tick(const FGeometry& Geometry, const double Time, const float Delta) override;

private:
	struct FColumn
	{
		FString Name;
		float Width = 80.0f;
	};
	struct FRow
	{
		TArray<FString> Cells;
		TFunction<void()> Click; // 줄을 누르면
		FString Button;          // 끝에 붙는 단추
		TFunction<void()> Run;
		TOptional<FLinearColor> Color;
		bool bMark = false; // 우리 구단 줄
	};
	enum class ETab : uint8
	{
		Home,
		Roster,
		Lineup,
		Schedule,
		Standings,
		Records,
		Player,
		Transactions,
	};

	TSharedRef<SWidget> Build();
	TSharedRef<SWidget> Title();
	TSharedRef<SWidget> NewFranchise();
	TSharedRef<SWidget> Friendly();
	TSharedRef<SWidget> Franchise();
	TSharedRef<SWidget> Header();
	TSharedRef<SWidget> Home();
	TSharedRef<SWidget> Roster();
	TSharedRef<SWidget> Lineup();
	TSharedRef<SWidget> Schedule();
	TSharedRef<SWidget> Standings();
	TSharedRef<SWidget> Records();
	TSharedRef<SWidget> PlayerPage();
	TSharedRef<SWidget> Transactions();
	TSharedRef<SWidget> Game();
	TSharedRef<SWidget> GameResult();
	TSharedRef<SWidget> ClipBar(); // 다시보기 중
	FString PitchText() const;     // 마지막 공의 구종·구속·판정
	TSharedRef<SWidget> Settings();

	TSharedRef<SWidget> Table(const TArray<FColumn>& Columns, const TArray<FRow>& Rows, float ScrollToRow = -1.0f);
	TSharedRef<SWidget> Teams(int32 Chosen, TFunction<void(int32)> Pick);
	TSharedRef<SWidget> Choice(const FString& Label, const TArray<FString>& Names, int32 Chosen, TFunction<void(int32)> Pick);
	void Say(const FString& Result); // 명령 결과를 보여 주고 화면을 새로 만든다
	void LoadLineup();
	void OpenPlayer(kbu::PlayerId Id);
	void UpdateOptions();
	void UpdateLog();

	const kbu::universe::Universe& World() const { return Session->Franchise()->World(); }
	FString TeamName(kbu::TeamId T) const;
	FString PlayerName(kbu::PlayerId Id) const;
	FLinearColor TeamColor(kbu::TeamId T) const;

	UKbuSession* Session = nullptr;
	TSharedPtr<SBox> Body;
	uint32 Built = 0;
	bool bBuiltResult = false;

	int32 Away = 0;
	int32 HomeTeam = 1;
	int32 Side = 1;
	int32 Club = 0;

	ETab Tab = ETab::Home;
	int32 RosterFilter = 0;
	int32 RecordsKind = 0;
	int32 TxnFilter = 0;
	kbu::PlayerId Selected;
	std::array<kbu::PlayerId, 9> Order{};
	std::array<int32, 9> Positions{};
	std::array<kbu::PlayerId, 5> Rotation{};
	int32 EditSlot = 0; // 0~8 타순, 9~13 로테이션
	bool bLineupLoaded = false;

	TSharedPtr<SVerticalBox> OptionBox;
	TArray<FString> ShownOptions;
	int32 ShownSelected = -1;
	FString LogText;
	std::size_t LogEvents = 0;
};
