#pragma once

#include "CoreMinimal.h"

class UKbuSession;
class UWidgetComponent;

void SetupKbuParkBoards(int32 Kind, UKbuSession* Session, UWidgetComponent* Main,
	TArray<TObjectPtr<UWidgetComponent>>& Extras, bool bNight, void (*FitBoard)(UWidgetComponent*));
