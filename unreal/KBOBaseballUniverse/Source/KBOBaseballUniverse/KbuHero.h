#pragma once

#include "Animation/AnimSingleNodeInstance.h"

#include "KbuHero.generated.h"

class USkeletalMeshComponent;
struct FReferenceSkeleton;

// 쉬는 자세의 손: 손목 자리와 세 방향. Ball 은 손목에서 잰 쥔 공의 자리
struct FKbuPalm
{
	FTransform Wrist;
	FVector Out, Palm, Row; // 손끝, 손바닥, 엄지 쪽
	FVector Ball;
	bool bOk = false;
	FKbuPalm() = default;
	FKbuPalm(const FReferenceSkeleton& Bones, bool bLeft);
	FQuat Facing(const FVector& ToFingers, const FVector& ToPalm) const; // 쉬는 자세에서 이만큼 돌리면 그쪽을 향한다
};

// 녹화한 동작을 미리 풀어 둔 것
struct FKbuTake
{
	static constexpr double Rate = 60.0;
	TArray<TArray<FTransform>> Pose;
	TArray<FVector> Knob, Dir; // 녹화에는 배트가 없어 두 손의 손가락 방향에서 구한다
	double Length() const { return (Pose.Num() - 1) / Rate; }
	void Load(USkeletalMeshComponent& Player); // 재생 준비가 된 마네킹에서 모두 뽑는다
	void Move(const FTransform& Place);
	void Sample(double Time, TArray<FTransform>& Out, FVector& OutKnob, FVector& OutDir) const;
	FVector At(const USkeletalMeshComponent& Player, int32 Frame, const TCHAR* Bone) const;
};

// 실제 선수 모형 시험 (docs/33 M5). 경기용 마네킹의 자세를 뼈 이름이 같은 다른 몸으로 옮긴다.
// 체형(뼈 배율·모프)은 재생 중인 한 프레임 애니메이션에서 오고, 방향만 마네킹을 따라간다. 손과 발은 마네킹과 같은 자리에 맞춘다 (IK)
UCLASS(Transient, NotBlueprintable)
class UKbuHeroAnim : public UAnimSingleNodeInstance
{
	GENERATED_BODY()

public:
	UPROPERTY(Transient)
	TObjectPtr<USkeletalMeshComponent> Source; // 먼저 움직이는 몸

	TArray<FTransform> Played; // 녹화한 동작 (마네킹 뼈 순서, 선수 좌표). Weight 만큼 Source 대신 따라간다
	double Weight = 0.0;
	FVector Knob = FVector::ZeroVector; // 배트 손잡이 끝과 배트 머리 쪽 방향 (선수 좌표). Hold 만큼 두 손이 감싸 쥔다
	FVector BatDir = FVector::UpVector;
	double Hold = 0.0;
	bool bLeft = false; // 왼손 타자는 왼손이 위
	int32 Mitt = -1;    // 수비 글러브를 낀 손 (0 오른손, 1 왼손). 손가락은 글러브 속에 숨긴다

protected:
	virtual FAnimInstanceProxy* CreateAnimInstanceProxy() override;
	virtual void NativePostEvaluateAnimation() override; // 관절 각도로 정한 보정 모프를 몸에 넣는다
};
