#pragma once

#include "CoreMinimal.h"

class SWidget;
class UKbuSession;

// 구장 전광판에 띄우는 화면 (한글 글꼴 때문에 Slate 로 그린다). bLineups: 양옆에 두 팀 타순을 더한다 (잠실). bCard: 타석의 선수를 크게 띄우고 점수판을 밑에 둔다 (랜더스필드 빅보드)
TSharedRef<SWidget> MakeKbuBoard(UKbuSession* Session, bool bLineups = false, bool bCard = false);
TSharedRef<SWidget> MakeKbuTallBoard(UKbuSession* Session); // 세로로 긴 화면(1846 x 1046): 양옆 선수 명단, 가운데 투수와 타자, 아래 이닝 점수 (대구)

enum class EKbuBoardScore : uint8
{
	Bottom,       // 화면 맨 아래 전체 너비
	Top,          // 화면 맨 위 전체 너비
	CenterBottom, // 가운데 칸 아래
	CenterTop,    // 가운데 칸 위
};

enum class EKbuBoardPane : uint8
{
	Lineup,  // 그쪽 팀 타순
	Defense, // 수비 팀 배치도
};

// 실제 구장 전광판의 타순 화면 모양 (구장마다 색·배치가 다르다)
struct FKbuBoardLook
{
	EKbuBoardScore Score = EKbuBoardScore::Bottom;
	EKbuBoardPane LeftPane = EKbuBoardPane::Lineup;
	EKbuBoardPane RightPane = EKbuBoardPane::Lineup;
	bool bPitcher = false; // 가운데에 투수 칸
	bool bBand = true;     // 아래 투구 띠 (T B S K, 다음 타자, 경기시간)
	FLinearColor Field = FLinearColor(0.010f, 0.060f, 0.020f); // 수비 배치도 바탕
	const TCHAR* Art = nullptr; // data/ui/board 의 가운데 배경 그림
	const TCHAR* Stat = TEXT("AVG"); // 타순 옆 숫자: AVG 또는 OPS
	bool bHomeLeft = false; // 홈 팀 타순을 왼쪽에
	float Aspect = 2.0f; // 화면 가로/세로 (위젯 크기에서)
	float Side = 0.25f, Middle = 0.50f; // 양옆 타순 칸과 가운데 칸의 너비 비율
	float SideRight = 0.0f; // 오른쪽 칸 너비가 왼쪽과 다를 때
	FLinearColor CardInk = FLinearColor::Transparent; // 타자 이름을 따로 칠할 때 (밝은 바탕)
	FLinearColor RowOn = FLinearColor::Transparent; // 지금 타자 줄 전체에 까는 띠
	FLinearColor PitchBack = FLinearColor::Transparent, PitchInk = FLinearColor::White, PitchLabel = FLinearColor::White; // 투수 칸을 따로 칠할 때
	FLinearColor Back = FLinearColor(0.004f, 0.006f, 0.014f);
	FLinearColor Panel = FLinearColor(0.012f, 0.030f, 0.110f);
	FLinearColor PanelLine = FLinearColor(0.10f, 0.16f, 0.36f);
	FLinearColor CardBack = FLinearColor(0.005f, 0.012f, 0.080f);
	FLinearColor Head = FLinearColor(0.92f, 0.94f, 1.0f);
	FLinearColor Ink = FLinearColor(0.92f, 0.94f, 1.0f);
	FLinearColor Dim = FLinearColor(0.45f, 0.52f, 0.66f);
	FLinearColor Gold = FLinearColor(1.0f, 0.78f, 0.18f);
	FLinearColor Sky = FLinearColor(0.35f, 0.80f, 1.0f);
	FLinearColor Pink = FLinearColor(1.0f, 0.45f, 0.75f);
	FLinearColor Mark = FLinearColor(0.45f, 0.85f, 1.0f); // 수비 팀의 다음 타자 테두리
	FLinearColor ArmMark = FLinearColor(1.0f, 0.85f, 0.15f); // 지금 타자·투수 테두리
	FLinearColor Number = FLinearColor(1.0f, 0.10f, 0.12f); // 가운데 타순 번호
	FLinearColor Label = FLinearColor(1.0f, 0.70f, 0.25f); // 시즌기록 칸 이름
	FLinearColor StatBox = FLinearColor(0.10f, 0.11f, 0.13f, 0.78f); // 오늘의 기록·시즌 기록 칸 바탕
	FLinearColor StatTab = FLinearColor(0.16f, 0.16f, 0.18f, 0.95f); // 그 칸의 이름표
};

// 양옆 두 팀 타순(위치·기록), 가운데 지금 타자, 아래 투구 띠와 이닝 점수 (사직 등)
TSharedRef<SWidget> MakeKbuLineupBoard(UKbuSession* Session, const FKbuBoardLook& Look);

enum class EKbuJamsilHome : uint8 { Other, Twins, Bears };
EKbuJamsilHome KbuJamsilHome(const UKbuSession* Session);
TSharedRef<SWidget> MakeKbuSajikBoard(UKbuSession* Session); // 사직 (1920 x 900)
TSharedRef<SWidget> MakeKbuChangwonBoard(UKbuSession* Session); // 창원 (사용자가 준 사진대로)
TSharedRef<SWidget> MakeKbuDaeguBoard(UKbuSession* Session);    // 대구 (위와 같다)
TSharedRef<SWidget> MakeKbuJamsilBoard(UKbuSession* Session, EKbuJamsilHome Home);
