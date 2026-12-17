#pragma once

#include "CoreMinimal.h"

class SWidget;
class UKbuSession;

// 구장 전광판에 띄우는 화면 (한글 글꼴 때문에 Slate 로 그린다). bLineups: 양옆에 두 팀 타순을 더한다 (잠실). bCard: 타석의 선수를 크게 띄우고 점수판을 밑에 둔다 (랜더스필드 빅보드)
TSharedRef<SWidget> MakeKbuBoard(UKbuSession* Session, bool bLineups = false, bool bCard = false);
TSharedRef<SWidget> MakeKbuTallBoard(UKbuSession* Session); // 세로로 긴 화면(1846 x 1046): 양옆 선수 명단, 가운데 투수와 타자, 아래 이닝 점수 (대구)
