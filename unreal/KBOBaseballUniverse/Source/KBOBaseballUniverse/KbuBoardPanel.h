#pragma once

#include "Fonts/FontMeasure.h"
#include "Framework/Application/SlateApplication.h"
#include "KbuLineupData.h"
#include "Rendering/DrawElements.h"
#include "Rendering/SlateRenderer.h"
#include "Styling/CoreStyle.h"

namespace KbuBoardPanel
{
// 화면이 바뀔 때만 글자 크기와 위치를 잰다. 긴 이름은 글자를 버리지 않고 가로만 줄인다.
struct FItem
{
	FVector2f At, Size;
	FLinearColor Tint;
	const FSlateBrush* Brush = nullptr;
	FString Label;
	FSlateFontInfo Font;
	float ScaleX = 1, ScaleY = 1, Angle = 0;
};

struct FPanel
{
	TArray<FItem> Items;
	const FSlateBrush* White = FCoreStyle::Get().GetBrush("WhiteBrush");
	TSharedRef<FSlateFontMeasure> Measure = FSlateApplication::Get().GetRenderer()->GetFontMeasureService();

	void Box(int32 X, int32 Y, int32 W, int32 H, uint32 Color, const FSlateBrush* Brush = nullptr, float Alpha = 1)
	{
		FItem& I = Items.AddDefaulted_GetRef();
		I.At = FVector2f(X, Y);
		I.Size = FVector2f(W, H);
		I.Tint = FLinearColor(FColor(Color >> 16, (Color >> 8) & 255, Color & 255));
		I.Tint.A = Alpha;
		I.Brush = Brush ? Brush : White;
	}

	void Frame(int32 X, int32 Y, int32 W, int32 H, uint32 Color, int32 D = 3)
	{
		Box(X, Y, W, D, Color);
		Box(X, Y + H - D, W, D, Color);
		Box(X, Y + D, D, H - D * 2, Color);
		Box(X + W - D, Y + D, D, H - D * 2, Color);
	}

	enum class EType { Normal, Name, Left, Banner, Slogan };

	void Text(int32 X, int32 Y, int32 W, int32 H, const FString& S, int32 Pt, uint32 Color = 0xF6F6FF, EType Type = EType::Normal)
	{
		if (S.IsEmpty()) return;
		if (Type == EType::Name && S.Len() == 2)
		{
			Text(X, Y, W / 2, H, S.Left(1), Pt, Color);
			Text(X + W / 2, Y, W / 2, H, S.Right(1), Pt, Color);
			return;
		}
		Box(X, Y, W, H, Color);
		FItem& I = Items.Last();
		I.Brush = nullptr;
		I.Label = S;
		const bool Banner = Type == EType::Banner;
		I.Font = KbuLineup::Hangul(FMath::RoundToInt(Pt * 1.16f));
		// 같은 색으로 획을 보강한다. 작은 숫자의 속공간은 남긴다.
		const int32 Stroke = Banner ? 3 : Pt >= 50 ? 2 : 1;
		I.Font.OutlineSettings.OutlineSize = Stroke;
		I.Font.OutlineSettings.OutlineColor = I.Tint;
		if (Type == EType::Slogan) I.Font.SkewAmount = 0.22f;
		I.Size = FVector2f(Measure->Measure(S, I.Font));
		const float Fit = (W - 2.f * (Stroke + 2)) / FMath::Max(1.f, I.Size.X);
		I.ScaleX = Banner ? Fit : FMath::Min(Type == EType::Slogan ? 1.35f : 1.f, Fit);
		I.ScaleY = FMath::Min(1.f, H * (Banner ? 1.55f : 1.26f) / FMath::Max(1.f, I.Size.Y));
		I.At += FVector2f(Type == EType::Left ? Stroke + 2.f : (W - I.Size.X * I.ScaleX) / 2, (H - I.Size.Y * I.ScaleY) / 2);
	}

	void Picture(int32 X, int32 Y, int32 W, int32 H, const FSlateBrush* Brush, float Opacity = 1)
	{
		if (!Brush) return;
		const FVector2f Size(Brush->GetImageSize());
		if (Size.X <= 0 || Size.Y <= 0) return;
		const double Scale = FMath::Min(W / Size.X, H / Size.Y);
		const int32 A = FMath::RoundToInt(Size.X * Scale), B = FMath::RoundToInt(Size.Y * Scale);
		Box(X + (W - A) / 2, Y + H - B, A, B, 0xFFFFFF, Brush, Opacity);
	}

	// 같은 층의 그림은 재질별로 묶여 그린 순서가 바뀌므로, 재질이 바뀔 때마다 층을 올린다. 글자는 맨 위층
	int32 Paint(const FGeometry& Geo, FSlateWindowElementList& Out, int32 Layer) const
	{
		int32 TextLayer = Layer + 1;
		const FSlateBrush* Last = nullptr;
		for (const FItem& I : Items)
		{
			TextLayer += I.Brush && I.Brush != Last ? 1 : 0;
			Last = I.Brush ? I.Brush : Last;
		}
		Last = nullptr;
		for (const FItem& I : Items)
		{
			Layer += I.Brush && I.Brush != Last ? 1 : 0;
			Last = I.Brush ? I.Brush : Last;
			const auto G = Geo.ToPaintGeometry(I.Size, FSlateLayoutTransform(I.At), I.Angle != 0 ? FSlateRenderTransform(FQuat2D(I.Angle)) : FSlateRenderTransform(FScale2D(I.ScaleX, I.ScaleY)), FVector2f::ZeroVector);
			if (I.Brush)
			{
				FSlateDrawElement::MakeBox(Out, Layer, G, I.Brush, ESlateDrawEffect::None, I.Tint);
			}
			else
			{
				FSlateDrawElement::MakeText(Out, TextLayer, G, I.Label, I.Font, ESlateDrawEffect::None, I.Tint);
			}
		}
		return TextLayer;
	}
};

}
