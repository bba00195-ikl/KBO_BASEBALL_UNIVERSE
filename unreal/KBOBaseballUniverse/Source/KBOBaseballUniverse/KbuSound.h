#pragma once

#include "Components/ActorComponent.h"

#include "KbuSound.generated.h"

class FKbuReplay;
class UAudioComponent;
class USoundWaveProcedural;

// 경기 소리 (docs/20 7-5). 녹음 파일 없이 타구음·미트 소리·관중 함성을 그때그때 합성한다
UCLASS()
class UKbuSound : public UActorComponent
{
	GENERATED_BODY()

public:
	// 매 프레임. Stage 가 없으면 조용해진다. Volume 0~1
	void Follow(const FKbuReplay* Stage, float Volume, float DeltaSeconds);
	void Mitt(float Volume); // 야수가 공을 잡음

	// 합성한 파형 (-1~1, 초당 Rate 개). 시험에서 직접 확인할 수 있게 공개한다
	static constexpr int32 Rate = 32000;
	static TArray<float> MakeCrack(double ExitSpeedKmh);
	static TArray<float> MakeMitt();

private:
	void PlayOnce(const TArray<float>& Wave, float Volume);
	void FeedCrowd(float Volume, float DeltaSeconds);

	UPROPERTY()
	TObjectPtr<USoundWaveProcedural> Crowd;
	UPROPERTY()
	TObjectPtr<UAudioComponent> CrowdPlayer;
	const FKbuReplay* Last = nullptr;
	uint32 Sounded = 0;        // 소리를 낸 투구 번호
	std::size_t Heard = 0;     // 함성에 반영한 이벤트 수
	float Cheer = 0.0f;        // 함성 크기 (저절로 잦아든다)
	float Loud = 0.0f;         // 지금 나는 크기
	double Phase = 0.0;
	float Band[4] = {};        // 관중 소리 거르개 상태
	FRandomStream Noise{20260401};
};
