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
	bool IsNewJamsil() const { return bNewJamsilModel; }
	bool IsDaegu() const { return bDaeguModel; }

private:
	void Add(UStaticMesh* Mesh, const FVector& Location, const FVector& Scale, const FLinearColor& Color, double Yaw = 0.0, UMaterialInterface* Look = nullptr);
	bool bNewJamsilModel = false; // New잠실 모형을 세웠다
	bool bDaeguModel = false;     // 대구삼성라이온즈파크 모형을 세웠다
	void BuildModel(bool bNewJamsil, const FLinearColor& HomeColor, bool bNight); // Blender 로 만든 모형: 잠실야구장, New잠실, 대구 (tools/stadium)

	UPROPERTY()
	TObjectPtr<UStaticMesh> Cube;
	UPROPERTY()
	TObjectPtr<UStaticMesh> Cylinder;
	UPROPERTY()
	TObjectPtr<UMaterialInterface> Material;
	UPROPERTY()
	TMap<FString, TObjectPtr<UInstancedStaticMeshComponent>> Groups; // 모양·색마다 한 묶음
	UPROPERTY()
	TArray<TObjectPtr<class UStaticMeshComponent>> Model; // 잠실 모형: 본체, 의자, 관중
	UPROPERTY()
	TObjectPtr<UWidgetComponent> Screen; // 전광판
};
