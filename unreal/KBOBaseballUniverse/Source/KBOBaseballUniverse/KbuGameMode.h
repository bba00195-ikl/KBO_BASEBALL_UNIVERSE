#pragma once

#include "GameFramework/GameModeBase.h"
#include "GameFramework/HUD.h"

#include "KbuGameMode.generated.h"

class AKbuDirector;

// 점수판 (임시: 글자만. 7-9 에서 UMG 로 바꾼다)
UCLASS()
class AKbuHud : public AHUD
{
	GENERATED_BODY()

public:
	virtual void DrawHUD() override;
};

UCLASS()
class AKbuGameMode : public AGameModeBase
{
	GENERATED_BODY()

public:
	AKbuGameMode();
	virtual void StartPlay() override;
	virtual void RestartPlayer(AController* NewPlayer) override;
	AKbuDirector* Director() const { return Current; }

private:
	UPROPERTY()
	TObjectPtr<AKbuDirector> Current;
};