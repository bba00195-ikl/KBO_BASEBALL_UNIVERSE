#pragma once

#include "Subsystems/GameInstanceSubsystem.h"

#include "KbuCoreSubsystem.generated.h"

struct FKbuCoreData;

// 데이터 팩·규정·보정값을 게임 시작 때 한 번 읽어 둔다 (docs/20 §3.2)
UCLASS()
class KBUCORE_API UKbuCoreSubsystem : public UGameInstanceSubsystem
{
	GENERATED_BODY()

public:
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	TSharedPtr<FKbuCoreData> Data() const { return CoreData; } // 읽지 못했으면 nullptr

private:
	TSharedPtr<FKbuCoreData> CoreData;
};