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
	FVector Palm[2] = {FVector::ZeroVector, FVector::ZeroVector}; // 손바닥(글러브 주머니)이 볼 방향. 0 이면 동작 그대로
	FVector Fingers[2] = {FVector(0, 0.25, -1), FVector(0, 0.25, -1)}; // 그때 손가락이 향할 방향 (Palm 이 있을 때만)
	double PalmWeight[2] = {0.0, 0.0};
	FVector Foot[2] = {FVector::ZeroVector, FVector::ZeroVector}; // 발 이동
	FVector BatDir = FVector(0, 0, 1);
	double Tilt = 0.0; // 온몸을 발을 축으로 기울임 (도). + 앞으로 엎드림, - 뒤로 누움

	// 온몸 자세 (투구): Form 이 0 보다 크면 관절 자리와 몸 방향을 그대로 따라간다. 회전은 똑바로 선 자세에서 돌린 만큼
	double Form = 0.0;
	FVector Root = FVector::ZeroVector; // 두 엉덩관절의 가운데
	FVector Shoulder[2] = {FVector::ZeroVector, FVector::ZeroVector};
	FVector Elbow[2] = {FVector::ZeroVector, FVector::ZeroVector};
	FVector Knee[2] = {FVector::ZeroVector, FVector::ZeroVector};
	FVector Ankle[2] = {FVector::ZeroVector, FVector::ZeroVector};
	FVector Spine = FVector::UpVector; // 엉덩이에서 목으로 가는 방향
	double FingerSpread = 0.0; // 검지와 중지의 벌림각(도)
	int32 Held = -1;                   // 공을 쥔 손 (0 오른손, 1 왼손)
	double Joined = 0.0;               // 공 쥔 손을 글러브 안에 넣은 정도
	FVector HandAim[2] = {FVector::ZeroVector, FVector::ZeroVector}; // 입힌 선수 모형(KbuHero)의 손끝이 향하는 쪽과 손바닥이 향하는 쪽
	FVector HandFace[2] = {FVector::ZeroVector, FVector::ZeroVector};
	FQuat Hip = FQuat::Identity, Chest = FQuat::Identity, Look = FQuat::Identity;
	FQuat Sole[2] = {FQuat::Identity, FQuat::Identity};
	FVector Grip(int32 H) const { return Hand[H] + (Form > 0.0 ? (Hand[H] - Elbow[H]).GetSafeNormal() * 10.0 : FVector(0, 6, 0)); } // 손에 든 공 자리

	static double PitchKey(int32 I); // 표에 적힌 시각 (화면 확인용)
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

// 사람 모형은 손 메시가 손 뼈에서 14cm 쯤 떨어져 있다 (팔 방향만 마네킹에 맞춰서). 뼈 기준 좌표로 실제 손목·손 가운데·손바닥 방향
// 이게 있으면: 손 목표 = 실제 손 가운데, 손목을 돌려도 손이 팔뚝 끝(눈에 보이는 손목)에 붙어 있게 손 뼈를 옮긴다
struct FKbuGrip
{
	bool bValid = false;
	FVector WristInLower[2]; // 0 오른손, 1 왼손. 아래팔 뼈 기준 실제 손목
	FVector WristInHand[2];  // 손 뼈 기준 실제 손목
	FVector CenterInHand[2]; // 손 뼈 기준 손(글러브) 가운데
	FVector PalmInHand[2];   // 손 뼈 기준 손바닥 방향
	FVector FingerInHand[2]; // 손 뼈 기준 손가락 방향
	int32 GloveHand = INDEX_NONE; // 글러브 낀 손: 손목을 기준으로 줄여 글러브 속에 숨긴다
	static constexpr double GloveHandSize = 0.4;
	static constexpr double MaxBend = 55.0; // 손목이 꺾이는 한계 (도)
};

struct FKbuAnimProxy : public FAnimSingleNodeInstanceProxy
{
	using FAnimSingleNodeInstanceProxy::FAnimSingleNodeInstanceProxy;
	virtual void PreUpdate(UAnimInstance* Instance, float DeltaSeconds) override;
	virtual bool Evaluate(FPoseContext& Output) override;

	FKbuPose Pose;
	FKbuGrip Grip;
};

UCLASS(Transient, NotBlueprintable)
class UKbuAnim : public UAnimSingleNodeInstance
{
	GENERATED_BODY()

public:
	FKbuPose Pose;
	FKbuGrip Grip; // 사람 모형의 실제 손 자리 (감독이 넣는다)

protected:
	virtual FAnimInstanceProxy* CreateAnimInstanceProxy() override { return new FKbuAnimProxy(this); }
};
