#pragma once

#include "GameFramework/GameModeBase.h"
#include "GameFramework/HUD.h"

#include "KbuGameMode.generated.h"

// 3D 화면 위에 겹쳐 그리는 조작 표시: 스트라이크존, 조준점, 투구 미터 (글자·단추는 SKbuUi)
UCLASS()
class AKbuHud : public AHUD
{
	GENERATED_BODY()

public:
	virtual void DrawHUD() override;

private:
	bool Plate(const FVector2D& Cm, FVector2D& Out) const; // 홈플레이트 평면 → 화면
	void DrawTrail(const class UKbuSession& Session); // 공이 지나온 길
	void DrawPitches(const class UKbuSession& Session); // 이번 타석의 공이 들어온 자리
	TArray<FVector> Trail;
	bool bTrailPitch = false;
	void Ring(const FVector2D& Center, double Radius, const FLinearColor& Color, float Thick);
};

UCLASS()
class AKbuGameMode : public AGameModeBase
{
	GENERATED_BODY()

public:
	AKbuGameMode();
	virtual void StartPlay() override;
};
