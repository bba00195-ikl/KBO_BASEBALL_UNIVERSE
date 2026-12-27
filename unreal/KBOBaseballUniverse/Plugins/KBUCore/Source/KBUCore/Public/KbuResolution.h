#pragma once
// 화면 비율 맞춤: 엔진은 그림판을 8의 배수로 잡는데, 그리는 크기가 8의 배수가 아니면
// 남는 줄에 다른 그림의 쓰레기 값이 남고, 빛 번짐이 그것을 퍼뜨려 화면 가장자리에 색 네모가 생긴다.
// 그래서 가로와 세로가 모두 8의 배수가 되는 가장 가까운 비율을 고른다.
#include "CoreMinimal.h"

inline FIntPoint KbuDrawnSize(FIntPoint Window, float Percent) // 엔진과 같은 올림
{
	const float Fraction = Percent / 100.0f;
	return FIntPoint(FMath::CeilToInt(Window.X * Fraction), FMath::CeilToInt(Window.Y * Fraction));
}

inline bool KbuFitsBuffer(FIntPoint Window, float Percent)
{
	const FIntPoint Size = KbuDrawnSize(Window, Percent);
	return Size.X % 8 == 0 && Size.Y % 8 == 0;
}

inline float KbuFitPercent(FIntPoint Window, float Percent)
{
	if (Window.X < 64 || Window.Y < 64 || Percent <= 0.0f || KbuFitsBuffer(Window, Percent))
	{
		return Percent;
	}
	float Best = Percent;
	double BestGap = Percent * 0.15; // 이보다 멀면 화질이 달라 보이므로 그대로 둔다
	for (int32 Y = 8; Y <= Window.Y * 2; Y += 8)
	{
		const int32 X = FMath::RoundToInt(static_cast<double>(Window.X) * Y / Window.Y / 8.0) * 8;
		// 올림해서 X, Y 가 되는 비율의 범위
		const double Low = FMath::Max((X - 1.0) / Window.X, (Y - 1.0) / Window.Y);
		const double High = FMath::Min(static_cast<double>(X) / Window.X, static_cast<double>(Y) / Window.Y);
		const float Try = static_cast<float>((Low + High) * 50.0);
		const double Gap = FMath::Abs(Try - Percent);
		if (Low < High && Gap < BestGap && KbuFitsBuffer(Window, Try))
		{
			Best = Try;
			BestGap = Gap;
		}
	}
	return Best;
}
