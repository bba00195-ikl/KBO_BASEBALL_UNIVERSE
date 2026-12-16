#pragma once

#include "GameFramework/Actor.h"

#include "KbuStadium.generated.h"

class UInstancedStaticMeshComponent;
class UMaterialInterface;
class UStaticMesh;
class UWidgetComponent;

namespace kbu::domain
{
struct Stadium;
}

// 구장 (docs/20 7-5). 팩의 펜스 거리·높이로 그라운드와 관중석을 만든다. 외부 에셋을 쓰지 않는다
UCLASS()
class AKbuStadium : public AActor
{
	GENERATED_BODY()

public:
	AKbuStadium();
	void Build(const kbu::domain::Stadium& Stadium, const FLinearColor& HomeColor, bool bNight);

private:
	void Add(UStaticMesh* Mesh, const FVector& Location, const FVector& Scale, const FLinearColor& Color, double Yaw = 0.0);

	UPROPERTY()
	TObjectPtr<UStaticMesh> Cube;
	UPROPERTY()
	TObjectPtr<UStaticMesh> Cylinder;
	UPROPERTY()
	TObjectPtr<UMaterialInterface> Material;
	UPROPERTY()
	TMap<FString, TObjectPtr<UInstancedStaticMeshComponent>> Groups; // 모양·색마다 한 묶음
	UPROPERTY()
	TObjectPtr<UWidgetComponent> Screen; // 전광판
};
