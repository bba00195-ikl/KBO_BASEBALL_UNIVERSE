#pragma once

#include "CoreMinimal.h"

// 핀포인트 투구: MLB The Show 26 처럼 구종마다 다른 모양을 오른쪽 스틱(마우스)으로 따라 그리고, 꼭대기에서 때를 맞춰 아래로 당겨 던진다.
// 순서: 시범 → 따라 그리기 → 꼭대기에서 기다리기 → 아래로 당기기 → 결과. 화면과 분리돼 있어 자동 시험할 수 있다.
// 자리는 반지름 1 인 둥근 판(오른쪽 +X, 위 +Y), 각도는 꼭대기에서 시계 방향으로 잰다.

enum class EKbuPin : uint8
{
	Off,
	Demo,
	Trace,
	Hold,
	Result,
};

struct FKbuPinScore
{
	double Accuracy = 0.0; // 0~1: 모양과 빠르기
	int32 Pace = 0;        // 정확도를 깎은 까닭: -1 너무 빠름, 1 너무 느림, 0 모양
	double LateSec = 0.0;  // 놓은 때. 음수 = 이름
	double AngleDeg = 0.0; // 당긴 방향. 음수 = 왼쪽
	double Quality = 0.0;  // 셋을 합친 값 0~1
	int32 Grades[3] = {};  // 정확도·때·각도: 0 좋음, 1 보통, 2 나쁨
	bool bPerfect = false;
};

class KBUCORE_API FKbuPinpoint
{
public:
	struct FDot
	{
		FVector2f At;
		uint8 Grade; // 0 초록, 1 노랑, 2 빨강
	};

	void Open(const FString& PitchCode, bool bLefty, double Rush); // Rush: 전력 투구면 1 보다 작다 (더 빨리 그린다)
	void Close();
	void Lean(double Deg) { LeanDeg = FMath::Clamp(Deg, -25.0, 25.0); } // 노린 자리에 따라 아래 고리가 옆으로 조금 간다
	bool Tick(double Sec, const FVector2D& Stick); // true = 이번에 던졌다

	EKbuPin Phase() const { return Now; }
	bool Busy() const { return Now == EKbuPin::Trace || Now == EKbuPin::Hold; } // 손을 떼면 안 되는 동안: 조준을 고정한다
	const FKbuPinScore& Score() const { return Result; }
	const TArray<FVector2f>& Shape() const { return Outline; }
	const TArray<FDot>& Trail() const { return Dots; }
	const TArray<FVector2f>& Flick() const { return Pull; }
	FVector2D Stick() const { return Last; }
	FVector2D ReleaseAt() const;                // 아래 고리의 자리
	double ResultClock() const { return Clock; } // 던진 뒤 흐른 시간
	double TopRing() const;                     // 1 → 0: 꼭대기 고리가 줄어드는 정도. 음수 = 안 보인다
	double BottomRing() const;
	FVector2D Demo(double BackSec) const;       // 시범의 흰 점이 BackSec 전에 있던 자리
	FVector2D Guide(double AheadSec) const;     // 잘 던지는 손이 지금 있어야 할 자리 (시험·화면 확인용)
	double IdealSec() const { return Total; }

	static constexpr double ResultSec = 2.0;

private:
	struct FLeg
	{
		bool bArc = false;
		FVector2D A, B;            // 곧은 선
		double From = 0.0, Turn = 0.0; // 호 (도, 시계 방향 +)
		double Len = 0.0;
		double Sec = 0.0;
		FVector2D At(double U) const;
	};

	FVector2D ShapeAt(double Sec) const;
	void Follow(const FVector2D& P, double Sec);
	void Finish(double LateSec, double AngleDeg);

	EKbuPin Now = EKbuPin::Off;
	TArray<FLeg> Legs;
	TArray<FVector2f> Outline;
	TArray<FDot> Dots;
	TArray<FVector2f> Pull;
	FKbuPinScore Result;
	FVector2D Last = FVector2D::ZeroVector;
	double LeanDeg = 0.0;
	double Total = 1.0; // 알맞은 그리기 시간
	double Wait = 0.7;  // 꼭대기에서 놓을 때까지
	double Clock = 0.0; // 지금 단계의 시간
	int32 Leg = 0;
	double U = 0.0;
	double Passed = 0.0; // 지나온 토막의 알맞은 시간
	double Took = 0.0;
	double OffSum = 0.0;
	double OffSec = 0.0;
	double CrossLate = 0.0; // 가운데를 지난 때와 그때의 각도
	double CrossDeg = 0.0;
	bool bCrossed = false;
};
