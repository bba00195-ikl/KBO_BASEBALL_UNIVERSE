#include "KbuEffects.h"

#include "Components/InstancedStaticMeshComponent.h"
#include "Materials/MaterialInstanceDynamic.h"

namespace
{
constexpr double RainBox = 2400.0;  // 화면 둘레의 비 상자 (cm)
constexpr double RainSpeed = 900.0; // 빗방울 낙하 (cm/s)
} // namespace

void UKbuEffects::Setup(UStaticMesh* Mesh, UMaterialInterface* Material)
{
	auto Make = [&](const FLinearColor& Color)
	{
		auto* Out = NewObject<UInstancedStaticMeshComponent>(GetOwner());
		Out->SetStaticMesh(Mesh);
		Out->SetMobility(EComponentMobility::Movable);
		Out->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Out->SetCastShadow(false);
		Out->SetupAttachment(this);
		auto* Dynamic = UMaterialInstanceDynamic::Create(Material, this);
		Dynamic->SetVectorParameterValue(TEXT("Color"), Color);
		Out->SetMaterial(0, Dynamic);
		Out->RegisterComponent();
		return Out;
	};
	const FLinearColor Colors[Kinds] = {FLinearColor(0.34f, 0.18f, 0.09f), FLinearColor(1.0f, 0.62f, 0.05f), FLinearColor(0.95f, 0.95f, 1.0f)};
	const FTransform Hidden(FQuat::Identity, FVector(0.0, 0.0, -5000.0), FVector(0.001));
	for (int32 K = 0; K < Kinds; ++K)
	{
		Pools.Add(Make(Colors[K]));
		TArray<FTransform> All;
		All.Init(Hidden, PoolSize);
		Pools[K]->AddInstances(All, false);
		Specks[K].SetNum(PoolSize);
	}
	// 비: 상자 안의 빗줄기를 통째로 내리고, 한 상자 높이를 내려가면 처음으로 돌린다
	Rain = Make(FLinearColor(0.62f, 0.66f, 0.72f));
	TArray<FTransform> Drops;
	for (int32 I = 0; I < 900; ++I)
	{
		const FVector At(Random.FRandRange(-RainBox, RainBox), Random.FRandRange(-RainBox, RainBox), Random.FRandRange(0.0, RainBox));
		for (int32 Copy = 0; Copy < 2; ++Copy)
		{
			Drops.Add(FTransform(FQuat::Identity, At + FVector(0.0, 0.0, Copy * RainBox - RainBox), FVector(0.009, 0.009, 0.55)));
		}
	}
	Rain->AddInstances(Drops, false);
	Rain->SetVisibility(false);
}

void UKbuEffects::SetRain(bool bOn)
{
	Rain->SetVisibility(bOn);
}

void UKbuEffects::Burst(EKind Kind, const FVector& At, const FVector& Push, double Spread, int32 Count, double Life)
{
	for (int32 I = 0; I < Count; ++I)
	{
		FSpeck& S = Specks[Kind][Next[Kind]];
		Next[Kind] = (Next[Kind] + 1) % PoolSize;
		S.At = At;
		S.Move = Push + Random.VRand() * Spread * Random.FRandRange(0.4f, 1.0f);
		S.Left = Life * Random.FRandRange(0.6f, 1.0f);
		S.Size = Kind == Dust ? Random.FRandRange(0.02f, 0.06f) : Random.FRandRange(0.35f, 0.7f);
	}
	bBusy[Kind] = true;
}

void UKbuEffects::Advance(double DeltaSec, const FVector& Eye)
{
	for (int32 K = 0; K < Pools.Num(); ++K)
	{
		if (!bBusy[K])
		{
			continue;
		}
		bBusy[K] = false;
		TArray<FTransform> Now;
		Now.Reserve(PoolSize);
		for (FSpeck& S : Specks[K])
		{
			if (S.Left > 0.0)
			{
				S.Left -= DeltaSec;
				S.Move *= FMath::Exp(-DeltaSec * (K == Dust ? 2.5 : 1.2));
				S.Move.Z -= (K == Dust ? 500.0 : 250.0) * DeltaSec;
				S.At += S.Move * DeltaSec;
				S.At.Z = FMath::Max(S.At.Z, 2.0);
				bBusy[K] = true;
			}
			const double Size = S.Left > 0.0 ? S.Size * FMath::Min(1.0, S.Left * 3.0) : 0.001;
			Now.Add(FTransform(FQuat::Identity, S.Left > 0.0 ? S.At : FVector(0.0, 0.0, -5000.0), FVector(FMath::Max(Size, 0.001))));
		}
		Pools[K]->BatchUpdateInstancesTransforms(0, Now, false, true, true);
	}
	if (Rain && Rain->IsVisible())
	{
		RainClock = FMath::Fmod(RainClock + DeltaSec * RainSpeed, RainBox);
		Rain->SetWorldLocation(FVector(Eye.X, Eye.Y, FMath::Max(Eye.Z, RainBox * 0.4) - RainClock + RainBox * 0.5));
	}
}