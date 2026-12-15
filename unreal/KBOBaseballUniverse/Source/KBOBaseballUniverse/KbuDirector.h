#pragma once

#include "GameFramework/Actor.h"
#include "Templates/SharedPointer.h"

#include "KbuDirector.generated.h"

class FKbuMatch;
class UMaterialInterface;
class UStaticMesh;
class UStaticMeshComponent;

// 재생 감독 (docs/20 §3.5 ADirector). 경기를 시작하고, 재생 상태를 캡슐 선수와 공으로 보여 준다.
// 명령줄: -KbuSeed=42 -KbuAway=0 -KbuHome=2 -KbuSpeed=4 -KbuShots=5,12 -KbuShotDir=폴더
UCLASS()
class AKbuDirector : public AActor
{
	GENERATED_BODY()

public:
	AKbuDirector();
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;
	virtual void Tick(float DeltaSeconds) override;

	bool StartGame(uint64 Seed, uint32 Away, uint32 Home);
	FKbuMatch* Match() const { return Current.Get(); }

	UPROPERTY(EditAnywhere, Category = "KBU")
	float Speed = 1.0f;

private:
	UStaticMeshComponent* AddMesh(UStaticMesh* Mesh, const FVector& Location, const FVector& Scale, const FLinearColor& Color,
		const FRotator& Rotation = FRotator::ZeroRotator);
	void BuildField();
	void TakeShots(float DeltaSeconds);
	void SetColor(UStaticMeshComponent* Mesh, const FLinearColor& Color);

	TSharedPtr<FKbuMatch> Current;

	UPROPERTY()
	TObjectPtr<UStaticMesh> Cube;
	UPROPERTY()
	TObjectPtr<UStaticMesh> Cylinder;
	UPROPERTY()
	TObjectPtr<UStaticMesh> Sphere;
	UPROPERTY()
	TObjectPtr<UMaterialInterface> Material;
	UPROPERTY()
	TArray<TObjectPtr<UStaticMeshComponent>> Field;
	UPROPERTY()
	TArray<TObjectPtr<UStaticMeshComponent>> Pawns; // 수비 9, 타자, 주자 3
	UPROPERTY()
	TObjectPtr<UStaticMeshComponent> Ball;
	int32 ShownTeam = -1;
	int32 Reported = 0;
	TArray<float> Shots; // 화면 확인용: 이 시각(초)마다 캡처하고 마지막에 끝낸다
	FString ShotDir;
	float Clock = 0.0f;
	int32 ShotsTaken = 0;
};