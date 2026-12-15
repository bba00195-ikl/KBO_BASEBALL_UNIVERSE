#include "KbuCoreSubsystem.h"

#include "KbuMatch.h"

DEFINE_LOG_CATEGORY_STATIC(LogKbuCore, Log, All);

void UKbuCoreSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	const FString Directory = FKbuCoreData::FindPackDirectory();
	FString Error = TEXT("데이터 팩 폴더를 찾을 수 없습니다");
	CoreData = Directory.IsEmpty() ? nullptr : FKbuCoreData::Load(Directory, Error);
	if (CoreData)
	{
		UE_LOG(LogKbuCore, Display, TEXT("데이터 팩: %s (선수 %d명)"), *Directory, static_cast<int32>(CoreData->Pack.players.size()));
	}
	else
	{
		UE_LOG(LogKbuCore, Error, TEXT("데이터 팩 오류: %s"), *Error);
	}
}