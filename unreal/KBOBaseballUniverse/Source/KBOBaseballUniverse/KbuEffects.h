#pragma once

#include "Components/SceneComponent.h"

#include "KbuEffects.generated.h"

class UInstancedStaticMeshComponent;
class UMaterialInterface;
class UStaticMesh;

// 작은 조각으로 그리는 효과: 흙 튀김, 축포, 비 (docs/20 7-8 의 임시 효과). 조각 수가 정해져 있어 성능이 일정하다
UCLASS()
class UKbuEffects : public USceneComponent
{
	GENERATED_BODY()

public:
	enum EKind
	{
		Dust,
		Gold,
		White,
		Kinds,
	};
	void Setup(UStaticMesh* Mesh, UMaterialInterface* Material);
	void Burst(EKind Kind, const FVector& At, const FVector& Push, double Spread, int32 Count, double Life);
	void SetRain(bool bOn);
	void Advance(double DeltaSec, const FVector& Eye);

private:
	struct FSpeck
	{
		FVector At = FVector::ZeroVector;
		FVector Move = FVector::ZeroVector;
		double Left = 0.0;
		double Size = 0.0;
	};
	static constexpr int32 PoolSize = 240;
	UPROPERTY()
	TArray<TObjectPtr<UInstancedStaticMeshComponent>> Pools;
	UPROPERTY()
	TObjectPtr<UInstancedStaticMeshComponent> Rain;
	TArray<FSpeck> Specks[Kinds];
	int32 Next[Kinds] = {};
	bool bBusy[Kinds] = {};
	double RainClock = 0.0;
	FRandomStream Random = FRandomStream(7);
};