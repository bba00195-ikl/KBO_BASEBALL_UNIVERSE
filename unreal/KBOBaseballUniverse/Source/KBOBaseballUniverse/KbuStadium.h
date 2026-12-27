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
	int32 ModelKind() const { return Kind; } // 세운 모형: 0 없음, 1 잠실야구장, 2 New잠실, 3 SSG랜더스필드, 4 대구삼성라이온즈파크, 5 사직야구장, 6 고척스카이돔, 7 수원KT위즈파크, 8 대전한화생명볼파크, 9 창원NC파크
	bool IsNewJamsil() const { return Kind == 2; }
	bool IsDaegu() const { return Kind == 4; }
	bool IsSajik() const { return Kind == 5; }
	bool IsGocheok() const { return Kind == 6; }
	bool IsSuwon() const { return Kind == 7; }
	bool IsDaejeon() const { return Kind == 8; }
	bool IsChangwon() const { return Kind == 9; }
	bool IsGwangju() const { return Kind == 10; }
	const UWidgetComponent* BoardScreen() const { return Screen; } // 전광판 화면 (화면 확인용 카메라)

private:
	void Add(UStaticMesh* Mesh, const FVector& Location, const FVector& Scale, const FLinearColor& Color, double Yaw = 0.0, UMaterialInterface* Look = nullptr);
	int32 Kind = 0;
	void BuildModel(const FLinearColor& HomeColor, bool bNight); // Blender 로 만든 모형 (tools/stadium)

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
	TArray<TObjectPtr<class UPointLightComponent>> BoardLights;
	UPROPERTY()
	TArray<TObjectPtr<UWidgetComponent>> ExtraScreens;
	UPROPERTY()
	TObjectPtr<UWidgetComponent> Screen; // 전광판
};
