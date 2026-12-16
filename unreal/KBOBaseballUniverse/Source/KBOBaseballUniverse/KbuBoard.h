#pragma once

#include "CoreMinimal.h"

class SWidget;
class UKbuSession;

// 구장 전광판에 띄우는 화면 (한글 글꼴 때문에 Slate 로 그린다). bLineups: 양옆에 두 팀 타순을 더한다 (잠실)
TSharedRef<SWidget> MakeKbuBoard(UKbuSession* Session, bool bLineups = false);
