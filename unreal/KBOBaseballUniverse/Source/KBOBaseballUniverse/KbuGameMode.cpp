#include "KbuGameMode.h"

#include "Engine/Engine.h"
#include "Engine/World.h"
#include "GameFramework/DefaultPawn.h"
#include "GameFramework/PlayerController.h"
#include "KbuDirector.h"
#include "KbuMatch.h"

AKbuGameMode::AKbuGameMode()
{
	DefaultPawnClass = ADefaultPawn::StaticClass(); // WASD·마우스로 날아다니는 카메라
	HUDClass = AKbuHud::StaticClass();
}

void AKbuGameMode::StartPlay()
{
	Super::StartPlay();
	Current = GetWorld()->SpawnActor<AKbuDirector>();
}

void AKbuGameMode::RestartPlayer(AController* NewPlayer)
{
	// 홈플레이트 뒤 위쪽 (중계석)
	const FTransform Seat(FRotator(-17.0, 0.0, 0.0), FVector(-2200.0, 0.0, 1100.0));
	RestartPlayerAtTransform(NewPlayer, Seat);
	if (NewPlayer)
	{
		NewPlayer->SetControlRotation(Seat.Rotator());
	}
}

void AKbuHud::DrawHUD()
{
	Super::DrawHUD();
	const auto* Mode = GetWorld()->GetAuthGameMode<AKbuGameMode>();
	FKbuMatch* Match = Mode && Mode->Director() ? Mode->Director()->Match() : nullptr;
	if (!Match)
	{
		return;
	}
	const FKbuBoard& B = Match->Replay().Board();
	const auto Setup = Match->Game().CurrentSetup();
	auto Name = [Match](kbu::TeamId Id) { return KbuToFString(Match->Data().Pack.GetTeam(Id).shortName); };
	const FString Text = FString::Printf(TEXT("%s %d : %d %s   %d회%s   B%d S%d O%d   [%s%s%s]%s"), *Name(Setup.away.team), B.Score[0],
		B.Score[1], *Name(Setup.home.team), B.Inning, B.bTop ? TEXT("초") : TEXT("말"), B.Balls, B.Strikes, B.Outs,
		B.Bases[0].IsValid() ? TEXT("1") : TEXT("-"), B.Bases[1].IsValid() ? TEXT("2") : TEXT("-"),
		B.Bases[2].IsValid() ? TEXT("3") : TEXT("-"), Match->Done() ? TEXT("   경기 종료") : TEXT(""));
	DrawRect(FLinearColor(0, 0, 0, 0.6f), 20, 20, 760, 46);
	DrawText(Text, FLinearColor::White, 32, 30, GEngine->GetLargeFont(), 1.2f);
}