#pragma once

#include "Animation/AnimSingleNodeInstance.h"
#include "Animation/AnimSingleNodeInstanceProxy.h"

#include "KbuCoreApi.h"

#include "KbuAnim.generated.h"

// 걷기·달리기 동작 위에 얹는 야구 자세 (docs/20 7-6 의 임시 동작). 손·발의 목표 위치를 주면 팔다리를 맞춘다 (IK).
// 좌표는 선수 기준 cm: +Y 앞, +Z 위, +X 왼쪽
struct FKbuPose
{
	FVector Pelvis = FVector::ZeroVector; // 골반 이동
	double Lean = 0.0;                    // 앞으로 숙임 (도)
	double Twist = 0.0;                   // 오른쪽으로 비틂 (도)
	double Side = 0.0;                    // 윗몸을 왼쪽으로 기울임 (도)
	FVector Hand[2] = {FVector(-25, 20, 90), FVector(25, 20, 90)}; // 0 오른손, 1 왼손
	double HandWeight[2] = {0.0, 0.0};
	FVector Foot[2] = {FVector::ZeroVector, FVector::ZeroVector}; // 발 이동
	FVector BatDir = FVector(0, 0, 1);
	double Tilt = 0.0; // 온몸을 발을 축으로 기울임 (도). + 앞으로 엎드림, - 뒤로 누움

	static FKbuPose Mix(const FKbuPose& A, const FKbuPose& B, double K);

	// PitchClock: 공을 놓은 뒤 시간(초), 놓기 전은 음수. Release: 선수 기준 놓는 위치
	// ArmAngle: 팔 각도 (90 = 수직, 0 = 사이드암, 음수 = 언더핸드)
	static FKbuPose Pitching(double PitchClock, bool bLeftHanded, const FVector& Release, double ArmAngle = 50.0);
	static FKbuPose Throwing(double Clock, bool bLeftHanded, bool bTurn = false); // 야수 송구: 공이 떠난 뒤 시간. bTurn 병살 때 뛰면서
	static FKbuPose Sliding(double Clock);                    // 다리부터. 0 = 베이스에 닿을 때
	static FKbuPose Diving(double Clock, bool bLeftHanded);   // 0 = 잡을 때
	static FKbuPose Tagging(double Clock, bool bLeftHanded, const FVector& Runner);  // Runner: 선수 기준 주자 위치
	static FKbuPose Stretching(double Clock, bool bLeftHanded, const FVector& Ball); // Ball: 선수 기준 공 위치
	static FKbuPose Running(double Speed);
	// 맞는 순간 = ContactSec. 음수 = 스윙 전. Look: 선수마다 다른 준비 자세
	static FKbuPose Batting(double SwingClock, bool bLeftHanded, const kbu::domain::PlayerLook& Look);
	static FKbuPose Bunting(bool bLeftHanded);
	static FKbuPose Jumping(double Clock, bool bLeftHanded, const FVector& Ball); // 0 = 잡을 때
	static FKbuPose Leading();                                                    // 주자 리드
	static constexpr double ContactSec = 0.17;
};

struct FKbuAnimProxy : public FAnimSingleNodeInstanceProxy
{
	using FAnimSingleNodeInstanceProxy::FAnimSingleNodeInstanceProxy;
	virtual void PreUpdate(UAnimInstance* Instance, float DeltaSeconds) override;
	virtual bool Evaluate(FPoseContext& Output) override;

	FKbuPose Pose;
};

UCLASS(Transient, NotBlueprintable)
class UKbuAnim : public UAnimSingleNodeInstance
{
	GENERATED_BODY()

public:
	FKbuPose Pose;

protected:
	virtual FAnimInstanceProxy* CreateAnimInstanceProxy() override { return new FKbuAnimProxy(this); }
};
