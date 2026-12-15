#include "KbuGameMode.h"

#include "Engine/Canvas.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "KbuDirector.h"
#include "KbuPlayerController.h"
#include "KbuSession.h"

AKbuGameMode::AKbuGameMode()
{
	DefaultPawnClass = nullptr;
	PlayerControllerClass = AKbuPlayerController::StaticClass();
	HUDClass = AKbuHud::StaticClass();
}

void AKbuGameMode::StartPlay()
{
	Super::StartPlay();
	GetWorld()->SpawnActor<AKbuDirector>();
}

bool AKbuHud::Plate(const FVector2D& Cm, FVector2D& Out) const
{
	return GetOwningPlayerController()->ProjectWorldLocationToScreen(FVector(0.0, Cm.X, Cm.Y), Out);
}

void AKbuHud::Ring(const FVector2D& Center, double Radius, const FLinearColor& Color, float Thick)
{
	constexpr int32 N = 32;
	FVector2D Last = FVector2D::ZeroVector;
	for (int32 I = 0; I <= N; ++I)
	{
		const double A = UE_DOUBLE_TWO_PI * I / N;
		FVector2D P;
		if (!Plate(Center + FVector2D(FMath::Cos(A), FMath::Sin(A)) * Radius, P))
		{
			return;
		}
		if (I > 0)
		{
			DrawLine(Last.X, Last.Y, P.X, P.Y, Color, Thick);
		}
		Last = P;
	}
}

void AKbuHud::DrawHUD()
{
	Super::DrawHUD();
	const auto Hands = GetGameInstance()->GetSubsystem<UKbuSession>()->Input();
	if (!Hands)
	{
		return;
	}
	const FKbuPrompt& P = Hands->Prompt();
	const float U = Canvas->SizeY / 1080.0f;
	if (P.bZone)
	{
		const FLinearColor Frame(1.0f, 1.0f, 1.0f, 0.75f);
		const FLinearColor Inner(1.0f, 1.0f, 1.0f, 0.22f);
		auto Line = [&](const FVector2D& A, const FVector2D& B, const FLinearColor& C, float Thick)
		{
			FVector2D From;
			FVector2D To;
			if (Plate(A, From) && Plate(B, To))
			{
				DrawLine(From.X, From.Y, To.X, To.Y, C, Thick);
			}
		};
		for (int32 I = 0; I <= 3; ++I)
		{
			const double X = FMath::Lerp(-P.ZoneHalfWidth, P.ZoneHalfWidth, I / 3.0);
			const double Z = FMath::Lerp(P.ZoneBottom, P.ZoneTop, I / 3.0);
			const bool bEdge = I == 0 || I == 3;
			Line(FVector2D(X, P.ZoneBottom), FVector2D(X, P.ZoneTop), bEdge ? Frame : Inner, (bEdge ? 2.5f : 1.0f) * U);
			Line(FVector2D(-P.ZoneHalfWidth, Z), FVector2D(P.ZoneHalfWidth, Z), bEdge ? Frame : Inner, (bEdge ? 2.5f : 1.0f) * U);
		}
		const FLinearColor Mark(1.0f, 0.75f, 0.1f);
		Ring(P.Target, 3.7, Mark, 2.5f * U); // 공 크기
		Line(P.Target - FVector2D(8, 0), P.Target + FVector2D(8, 0), Mark, 1.5f * U);
		Line(P.Target - FVector2D(0, 8), P.Target + FVector2D(0, 8), Mark, 1.5f * U);
		if (P.bPitching)
		{
			Ring(P.AiTarget, 2.5, FLinearColor(0.4f, 0.75f, 1.0f, 0.8f), 1.5f * U); // 포수(AI) 사인
		}
		if (P.Ring >= 0.0)
		{
			Ring(P.Target, P.Ring, FLinearColor(0.3f, 1.0f, 0.4f), 3.0f * U);
		}
	}
	if (P.Meter >= 0.0)
	{
		const float W = 520.0f * U;
		const float H = 20.0f * U;
		const float X = (Canvas->SizeX - W) * 0.5f;
		const float Y = Canvas->SizeY - 46.0f * U;
		DrawRect(FLinearColor(0.01f, 0.015f, 0.025f, 0.85f), X - 4 * U, Y - 4 * U, W + 8 * U, H + 8 * U);
		if (P.SweetHalf > 0.0)
		{
			const float From = FMath::Clamp(P.Sweet - P.SweetHalf, 0.0, 1.0);
			const float To = FMath::Clamp(P.Sweet + P.SweetHalf, 0.0, 1.0);
			DrawRect(P.bAccuracy ? FLinearColor(0.1f, 0.35f, 0.9f) : FLinearColor(0.1f, 0.55f, 0.18f), X + From * W, Y, (To - From) * W, H);
		}
		if (P.MeterPower >= 0.0)
		{
			DrawRect(FLinearColor(1.0f, 0.75f, 0.1f), X + P.MeterPower * W - 2 * U, Y, 4 * U, H);
		}
		DrawRect(FLinearColor::White, X + P.Meter * W - 2 * U, Y - 4 * U, 4 * U, H + 8 * U);
	}
}
