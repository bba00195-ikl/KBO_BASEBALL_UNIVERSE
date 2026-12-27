#pragma once

#include "GameFramework/PlayerController.h"

#include "KbuPlayerController.generated.h"

class ACameraActor;
class FKbuInput;
class SKbuUi;
class UInputAction;
class UInputMappingContext;
enum class EKbuButton : uint8;

// 키보드·마우스·게임패드 입력 (Enhanced Input), 카메라, 화면(Slate) 붙이기
UCLASS()
class AKbuPlayerController : public APlayerController
{
	GENERATED_BODY()

public:
	AKbuPlayerController();
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;
	virtual void SetupInputComponent() override;
	virtual void PlayerTick(float DeltaTime) override;

private:
	void OnButton(EKbuButton Button);
	void OnView();
	void OnPadBottom();
	void MenuInput(float DeltaTime);
	void UpdateCursor(float DeltaTime);
	FVector2D DrawStick(const FKbuInput& Hands); // 핀포인트를 그리는 손: 오른쪽 스틱, 또는 왼쪽 단추를 누른 마우스
	void UpdateCamera(float DeltaTime);

	UPROPERTY()
	TObjectPtr<UInputMappingContext> Mapping;
	UPROPERTY()
	TArray<TObjectPtr<UInputAction>> Actions;
	UPROPERTY()
	TObjectPtr<ACameraActor> Lens;
	TSharedPtr<SKbuUi> Ui;
	uint64 MenuFrame = 0; // 경기 메뉴를 연 프레임. 같은 단추로 바로 닫히지 않게 한다
	int32 HeldWay = -1; // 메뉴에서 누르고 있는 방향
	double HeldFor = 0.0;
	int32 ViewMode = 0;  // 관전할 때: 0 자동, 1 중계석 고정, 2 타자 뒤 고정 (V)
	int32 BatView = 0;   // 직접 칠 때 카메라 (V, KbuBatCams 차례)
	int32 PitchView = 0; // 직접 던질 때 카메라 (V, KbuPitchCams 차례)
	int32 LastShot = -1; // 바뀌면 부드럽게 잇지 않고 화면을 자른다
	double BreakClock = 0.0; // 이닝 교대 화면이 이어진 시간
	FVector2D PadCursor = FVector2D(0.0, 75.0);
	FVector2D LastMouse = FVector2D::ZeroVector;
	FVector2D DrawFrom = FVector2D::ZeroVector; // 마우스로 그릴 때 판의 가운데로 치는 자리
	bool bDrawing = false;
};
