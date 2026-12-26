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

void AKbuHud::DrawTrail(const UKbuSession& Session)
{
	const FKbuReplay& Replay = *Session.Stage();
	const FKbuView& View = Replay.View();
	const bool bPitch = Replay.PitchInFlight();
	if (!View.bBall || (!bPitch && !Replay.PlayRunning()) || bPitch != bTrailPitch)
	{
		Trail.Reset();
	}
	bTrailPitch = bPitch;
	if (!bPitch && !Replay.PlayRunning())
	{
		return;
	}
	const FVector Now = KbuToUe(View.Ball.X, View.Ball.Y, View.Ball.Z);
	if (Trail.IsEmpty() || FVector::Distance(Trail.Last(), Now) > 5.0)
	{
		Trail.Add(Now);
	}
	if (Trail.Num() > 26)
	{
		Trail.RemoveAt(0);
	}
	for (int32 I = 1; I < Trail.Num(); ++I)
	{
		FVector2D A;
		FVector2D B;
		const auto* Eye = GetOwningPlayerController();
		if (Eye->ProjectWorldLocationToScreen(Trail[I - 1], A) && Eye->ProjectWorldLocationToScreen(Trail[I], B))
		{
			DrawLine(A.X, A.Y, B.X, B.Y, FLinearColor(1.0f, 1.0f, 1.0f, 0.45f * I / Trail.Num()), (bPitch ? 3.0f : 2.0f) * Canvas->SizeY / 1080.0f);
		}
	}
}

void AKbuHud::DrawPitches(const UKbuSession& Session)
{
	using namespace kbu::match;
	const FKbuReplay& Replay = *Session.Stage();
	const FVector Eye = GetOwningPlayerController()->PlayerCameraManager->GetCameraLocation();
	if (Replay.PlayRunning() || Replay.SceneIsCut() || Eye.Z > 1200.0)
	{
		return;
	}
	const auto& Log = Replay.ShownEvents();
	std::size_t From = Log.size();
	while (From > 0 && Log[From - 1].type != EventType::PlateAppearanceEnd && Log[From - 1].type != EventType::InningStart)
	{
		--From;
	}
	for (std::size_t I = From; I < Log.size(); ++I)
	{
		if (Log[I].type != EventType::PitchThrown)
		{
			continue;
		}
		const auto& D = std::get<PitchThrownData>(Log[I].data);
		FLinearColor Color(0.0f, 0.0f, 0.0f, 0.0f);
		bool bCalled = false; // 판정 전의 공은 그리지 않는다 (다음 공의 자리를 미리 보여 주게 된다)
		for (std::size_t K = I + 1; K < Log.size() && Log[K].type != EventType::PitchThrown; ++K)
		{
			if (Log[K].type == EventType::PitchResult)
			{
				const PitchCall Call = std::get<PitchResultData>(Log[K].data).call;
				bCalled = true;
				Color = Call == PitchCall::Ball || Call == PitchCall::HitByPitch ? FLinearColor(0.25f, 0.8f, 0.35f, 0.85f)
					: Call == PitchCall::InPlay									 ? FLinearColor(0.3f, 0.55f, 1.0f, 0.85f)
																				 : FLinearColor(1.0f, 0.65f, 0.1f, 0.85f);
			}
		}
		if (bCalled)
		{
			Ring(FVector2D(D.plateX, D.plateZ), 3.7, Color, 2.0f * Canvas->SizeY / 1080.0f);
		}
	}
}

void AKbuHud::DrawHUD()
{
	Super::DrawHUD();
	const auto* Session = GetGameInstance()->GetSubsystem<UKbuSession>();
	if (Session->Screen() != EKbuScreen::Game || Session->Introducing() || Session->AtClutch() || Session->Passing() || !Session->Stage() || (Session->Match()->Done() && !Session->Replaying()))
	{
		return;
	}
	DrawTrail(*Session);
	const auto Hands = Session->Input();
	if (Hands && !Session->Replaying() && Hands->Prompt().bZone) // 존이 보일 때만. 구경할 때는 오른쪽 아래 투구 위치판에 나온다
	{
		DrawPitches(*Session);
	}
	if (!Hands || Session->Replaying())
	{
		return;
	}
	const FKbuPrompt& P = Hands->Prompt();
	const float U = Canvas->SizeY / 1080.0f;
	if (P.bZone)
	{
		// 더쇼처럼: 옅은 흰색으로 채우고 굵은 회백색 테두리, 안쪽 칸 선은 흐리게
		const FLinearColor Frame(0.92f, 0.94f, 0.96f, 0.95f);
		const FLinearColor Inner(1.0f, 1.0f, 1.0f, 0.18f);
		{
			FVector2D C[4];
			const FVector2D Corner[4] = {{-P.ZoneHalfWidth, P.ZoneBottom}, {P.ZoneHalfWidth, P.ZoneBottom}, {-P.ZoneHalfWidth, P.ZoneTop}, {P.ZoneHalfWidth, P.ZoneTop}};
			bool bAll = true;
			for (int32 I = 0; I < 4; ++I)
			{
				bAll &= Plate(Corner[I], C[I]);
			}
			if (bAll)
			{
				const float X0 = FMath::Min(FMath::Min(C[0].X, C[1].X), FMath::Min(C[2].X, C[3].X));
				const float X1 = FMath::Max(FMath::Max(C[0].X, C[1].X), FMath::Max(C[2].X, C[3].X));
				const float Y0 = FMath::Min(FMath::Min(C[0].Y, C[1].Y), FMath::Min(C[2].Y, C[3].Y));
				const float Y1 = FMath::Max(FMath::Max(C[0].Y, C[1].Y), FMath::Max(C[2].Y, C[3].Y));
				DrawRect(FLinearColor(1.0f, 1.0f, 1.0f, 0.16f), X0, Y0, X1 - X0, Y1 - Y0);
			}
		}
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
			Line(FVector2D(X, P.ZoneBottom), FVector2D(X, P.ZoneTop), bEdge ? Frame : Inner, (bEdge ? 4.5f : 1.0f) * U);
			Line(FVector2D(-P.ZoneHalfWidth, Z), FVector2D(P.ZoneHalfWidth, Z), bEdge ? Frame : Inner, (bEdge ? 4.5f : 1.0f) * U);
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
}
