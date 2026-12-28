#include "KbuUi.h"

#include "KbuOdds.h"

#include "Engine/Texture2D.h"
#include "Fonts/CompositeFont.h"
#include "Fonts/FontMeasure.h"
#include "Framework/Application/SlateApplication.h"
#include "GenericPlatform/GenericPlatformMisc.h"
#include "HAL/PlatformMisc.h"
#include "ImageCore.h"
#include "ImageUtils.h"
#include "Layout/Children.h"
#include "Misc/App.h"
#include "Misc/CommandLine.h"
#include "Misc/FileHelper.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "Styling/CoreStyle.h"
#include "Styling/SlateTypes.h"
#include "Types/ISlateMetaData.h"
#include "Widgets/Images/SImage.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Input/SEditableTextBox.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SConstraintCanvas.h"
#include "Widgets/Layout/SGridPanel.h"
#include "Camera/PlayerCameraManager.h"
#include "Engine/GameInstance.h"
#include "GameFramework/PlayerController.h"
#include "Widgets/Layout/SScrollBar.h"
#include "Widgets/Layout/SScrollBox.h"
#include "Widgets/Layout/SUniformGridPanel.h"
#include "Widgets/Layout/SWidgetSwitcher.h"
#include "Widgets/Layout/SWrapBox.h"
#include "Widgets/Layout/SScaleBox.h"
#include "Widgets/SOverlay.h"
#include "Widgets/Text/STextBlock.h"
#include "UnrealClient.h"

#include <algorithm>
#include <map>
#include <set>

using namespace kbu::match;
using kbu::PlayerId;
using kbu::TeamId;

namespace
{
FLinearColor Hex(uint32 C, float Alpha = 1.0f)
{
	FLinearColor Out(FColor((C >> 16) & 0xFF, (C >> 8) & 0xFF, C & 0xFF));
	Out.A = Alpha;
	return Out;
}

// 색은 두 벌이다. 메뉴는 밝은 은회색 바탕에 진한 글자, 경기 중에는 3D 위의 어두운 유리판에 흰 글자.
// 화면을 만들기 전에 UseColors 가 고른다 (SKbuUi::Build)
FLinearColor KbuInk;
FLinearColor KbuDim;
FLinearColor KbuPanel;
FLinearColor KbuGlass;
FLinearColor KbuButton; // 안 고른 단추
FLinearColor KbuOn;     // 켜 둔 단추
FLinearColor KbuOnInk;
FLinearColor KbuGood;
FLinearColor KbuBad;
FLinearColor KbuGold; // 눈에 띄어야 하는 글
FLinearColor KbuLine; // 표의 줄무늬
FLinearColor KbuMark; // 표에서 우리 구단 줄
bool bKbuHud = false;
TWeakPtr<SWidget> KbuCursor; // 메뉴에서 지금 고른 것. 노란색으로 칠한다
bool bKbuMouse = true;       // 마지막으로 마우스를 움직였다 (패드·키보드로 고르는 동안에는 가만히 있는 마우스를 무시한다)

const uint32 KbuYellow = 0xF5B81F;
const uint32 KbuNavy = 0x18212B;

void UseColors(bool bHud)
{
	bKbuHud = bHud;
	KbuInk = bHud ? FLinearColor(0.90f, 0.92f, 0.95f) : Hex(KbuNavy);
	KbuDim = bHud ? FLinearColor(0.45f, 0.50f, 0.58f) : Hex(0x55616E);
	KbuPanel = Hex(0xEFF3F6, 0.96f);
	KbuGlass = Hex(0x121D2A, 0.84f);
	KbuButton = bHud ? Hex(0x2B3846, 0.95f) : FLinearColor::White;
	KbuOn = bHud ? Hex(KbuYellow) : Hex(0x2A3847);
	KbuOnInk = bHud ? Hex(KbuNavy) : FLinearColor::White;
	KbuGood = bHud ? FLinearColor(0.30f, 0.75f, 0.35f) : Hex(0x1B7A36);
	KbuBad = bHud ? FLinearColor(0.90f, 0.28f, 0.24f) : Hex(0xC22F28);
	KbuGold = bHud ? Hex(0xFFCF57) : Hex(0x8A5A00);
	KbuLine = bHud ? FLinearColor(1, 1, 1, 0.018f) : Hex(KbuNavy, 0.045f);
	KbuMark = Hex(KbuYellow, 0.34f);
}

const TCHAR* PosKo[] = {TEXT("투"), TEXT("포"), TEXT("1루"), TEXT("2루"), TEXT("3루"), TEXT("유"), TEXT("좌"), TEXT("중"), TEXT("우"), TEXT("지명")};

FString PhaseKo(kbu::universe::Phase P)
{
	using kbu::universe::Phase;
	switch (P)
	{
	case Phase::Preseason: return TEXT("시즌 준비");
	case Phase::Regular: return TEXT("정규시즌");
	case Phase::Tiebreak: return TEXT("순위결정전");
	case Phase::Postseason: return TEXT("포스트시즌");
	default: return TEXT("비시즌");
	}
}

FString DayKo(const kbu::calendar::Date& Day, bool bYear)
{
	const auto D = Day.ToYmd();
	return (bYear ? FString::Printf(TEXT("%d년 "), D.year) : FString()) + FString::Printf(TEXT("%d월 %d일 %s요일"), D.month, D.day, *KbuToFString(std::string(kbu::calendar::WeekdayKo(Day.GetWeekday()))));
}

const FSlateBrush* White()
{
	return FCoreStyle::Get().GetBrush("WhiteBrush");
}

const FSlateBrush* Round() // 볼카운트 등
{
	static const FSlateRoundedBoxBrush Brush(FLinearColor::White, 5.0f);
	return &Brush;
}

const FSlateBrush* Ring() // 패드의 얼굴 버튼
{
	static const FSlateRoundedBoxBrush Brush(FLinearColor::White, 16.9f);
	return &Brush;
}

// 구종 단추 묶음 크기와 W 동그라미 가운데 자리
constexpr float KbuPadW = 640.0f, KbuPadH = 380.0f, KbuPadX = 240.0f, KbuPadY = 86.0f;

const FSlateBrush* Circle(float D) // 지름 D 의 진짜 동그라미
{
	static TMap<int32, TUniquePtr<FSlateRoundedBoxBrush>> Brushes;
	TUniquePtr<FSlateRoundedBoxBrush>& B = Brushes.FindOrAdd(FMath::RoundToInt(D * 2.0f));
	if (!B)
	{
		B = MakeUnique<FSlateRoundedBoxBrush>(FLinearColor::White, D * 0.5f);
		B->ImageSize = FVector2D(D, D);
	}
	return B.Get();
}

// 구종 단추의 키 글자: 시안처럼 아주 굵고 기울어진 글씨
FSlateFontInfo KeyFont(int32 Size)
{
	static const TSharedPtr<const FCompositeFont> Heavy = []() -> TSharedPtr<const FCompositeFont>
	{
		const FString Path = FPlatformMisc::GetEnvironmentVariable(TEXT("WINDIR")) / TEXT("Fonts/seguibli.ttf");
		return FPaths::FileExists(Path) ? MakeShared<FStandaloneCompositeFont>(NAME_None, Path, EFontHinting::None, EFontLoadingPolicy::LazyLoad) : TSharedPtr<FStandaloneCompositeFont>();
	}();
	return Heavy ? FSlateFontInfo(Heavy, Size) : FCoreStyle::GetDefaultFontStyle("BoldItalic", Size);
}

// 구종 단추 (시안): 검은 속, 번쩍이는 색 고리와 빛 번짐, 왼쪽 위의 하이라이트. 고르면 바깥에 노란 고리가 하나 더
constexpr float KbuOrbSize = 112.0f; // 번짐까지 넣은 그림 크기. 고리 지름은 64, 노란 고리는 84
const FSlateBrush* Orb(uint32 Rgb, bool bOn)
{
	static TMap<uint32, TUniquePtr<FSlateBrush>> Brushes;
	TUniquePtr<FSlateBrush>& B = Brushes.FindOrAdd(Rgb | (bOn ? 1u << 24 : 0u));
	if (B)
	{
		return B.Get();
	}
	B = MakeUnique<FSlateBrush>();
	constexpr int32 Px = static_cast<int32>(KbuOrbSize) * 2;
	FImage Out;
	Out.Init(Px, Px, ERawImageFormat::BGRA8, EGammaSpace::sRGB);
	auto Rgb3 = [](uint32 C) { return FVector3f((C >> 16) & 255, (C >> 8) & 255, C & 255) / 255.0f; };
	for (int32 Y = 0; Y < Px; ++Y)
	{
		for (int32 X = 0; X < Px; ++X)
		{
			const FVector2f P((X + 0.5f - Px * 0.5f) * 0.5f, (Y + 0.5f - Px * 0.5f) * 0.5f);
			const float D = P.Size();
			FVector3f Color(0.0f);
			float Alpha = 0.0f;
			auto Over = [&Color, &Alpha](const FVector3f& C, float A)
			{
				const float Sum = A + Alpha * (1.0f - A);
				Color = Sum > 0.0f ? (C * A + Color * Alpha * (1.0f - A)) / Sum : C;
				Alpha = Sum;
			};
			auto Band = [D](float In, float To) { return FMath::Clamp((D - In) * 2.0f + 0.5f, 0.0f, 1.0f) * FMath::Clamp((To - D) * 2.0f + 0.5f, 0.0f, 1.0f); };
			// 왼쪽 위에서 가장 밝고 멀어질수록 사라진다
			const float Turn = D > 0.01f ? FMath::Acos(FMath::Clamp((P.X * -0.62f + P.Y * -0.785f) / D, -1.0f, 1.0f)) : PI;
			auto Tube = [&](const FVector3f& C, float In, float To)
			{
				const float Mid = (In + To) * 0.5f;
				const float Up = -P.Y / To; // 위 1, 아래 -1
				const FVector3f Lit = Up > 0.0f ? FMath::Lerp(C, FVector3f(1.0f), 0.12f * Up) : C * (1.0f + 0.14f * Up);
				Over(Lit, Band(In, To));
				Over(FVector3f(1.0f), Band(In, To) * 0.95f * FMath::Exp(-FMath::Square(Turn / 0.62f)) * FMath::Exp(-FMath::Square((D - Mid - 0.7f) / 1.5f)));
			};
			const FVector3f Main = Rgb3(Rgb);
			const FVector3f Yellow = Rgb3(0xFFEA00);
			const float Edge = bOn ? 42.0f : 32.0f;
			if (D > Edge - 1.0f)
			{
				Over(bOn ? Yellow : Main, 0.62f * FMath::Exp(-FMath::Square((D - Edge + 1.0f) / 6.0f)) + 0.0f);
			}
			Over(FVector3f(0.012f, 0.014f, 0.022f), 0.96f * Band(-9.0f, Edge - 1.0f));
			if (bOn)
			{
				Tube(Yellow, 37.0f, 42.0f);
			}
			Tube(Main, 27.2f, 32.0f);
			Over(Main, D < 27.2f ? 0.34f * FMath::Exp(-(27.2f - D) / 2.6f) : 0.0f);
			auto Byte = [](float V) { return static_cast<uint8>(FMath::RoundToInt(FMath::Clamp(V, 0.0f, 1.0f) * 255.0f)); };
			Out.AsBGRA8()[Y * Px + X] = FColor(Byte(Color.X), Byte(Color.Y), Byte(Color.Z), D > KbuOrbSize * 0.5f - 0.5f ? 0 : Byte(Alpha));
		}
	}
	if (UTexture2D* Made = FImageUtils::CreateTexture2DFromImage(Out))
	{
		Made->AddToRoot();
		B->SetResourceObject(Made);
		B->ImageSize = FVector2D(KbuOrbSize, KbuOrbSize);
		B->DrawAs = ESlateBrushDrawType::Image;
	}
	return B.Get();
}

// PS 단추의 도형 △ □ ○ ×
class SKbuPadSign : public SLeafWidget
{
public:
	SLATE_BEGIN_ARGS(SKbuPadSign) {}
		SLATE_ARGUMENT(FString, Sign)
	SLATE_END_ARGS()
	void Construct(const FArguments& In) { Sign = In._Sign; }
	virtual FVector2D ComputeDesiredSize(float) const override { return FVector2D(34, 34); }
	virtual int32 OnPaint(const FPaintArgs&, const FGeometry& Geo, const FSlateRect&, FSlateWindowElementList& Out, int32 Layer, const FWidgetStyle&, bool) const override
	{
		const FVector2f Mid = FVector2f(Geo.GetLocalSize()) * 0.5f;
		auto Path = [&](TArray<FVector2f> Points)
		{
			for (FVector2f& P : Points)
			{
				P += Mid;
			}
			FSlateDrawElement::MakeLines(Out, Layer, Geo.ToPaintGeometry(), Points, ESlateDrawEffect::None, FLinearColor::White, true, 3.6f);
		};
		if (Sign == TEXT("△"))
		{
			Path({{-1, -13}, {14.5f, 11.5f}, {-14.5f, 11.5f}, {1, -13}});
		}
		else if (Sign == TEXT("□"))
		{
			Path({{-12, -12}, {12, -12}, {12, 12}, {-12, 12}, {-12, -13.5f}});
		}
		else if (Sign == TEXT("×"))
		{
			Path({{-11.5f, -11.5f}, {11.5f, 11.5f}});
			Path({{11.5f, -11.5f}, {-11.5f, 11.5f}});
		}
		else
		{
			TArray<FVector2f> Round_;
			for (int32 I = 0; I <= 42; ++I) // 두 칸 겹쳐 이음매를 없앤다
			{
				Round_.Add(FVector2f(FMath::Cos(I * PI / 20.0f), FMath::Sin(I * PI / 20.0f)) * 13.5f);
			}
			Path(Round_);
		}
		return Layer;
	}

private:
	FString Sign;
};

// 왼쪽 메뉴 뒤의 밝은 막: 왼쪽은 거의 불투명하고 가운데로 가며 사라진다
const FSlateBrush* Fade()
{
	static FSlateBrush Brush;
	if (!Brush.GetResourceObject())
	{
		FImage Veil;
		Veil.Init(512, 1, ERawImageFormat::BGRA8, EGammaSpace::sRGB);
		for (int32 X = 0; X < 512; ++X)
		{
			const float At = X / 511.0f;
			const float Alpha = At < 0.22f ? FMath::Lerp(0.97f, 0.93f, At / 0.22f) : At < 0.44f ? FMath::Lerp(0.93f, 0.0f, (At - 0.22f) / 0.22f) : 0.0f;
			Veil.AsBGRA8()[X] = FColor(243, 246, 249, static_cast<uint8>(FMath::RoundToInt(Alpha * 255.0f)));
		}
		if (UTexture2D* Made = FImageUtils::CreateTexture2DFromImage(Veil))
		{
			Made->AddToRoot();
			Brush.SetResourceObject(Made);
			Brush.ImageSize = FVector2D(512, 1);
			Brush.DrawAs = ESlateBrushDrawType::Image;
		}
	}
	return &Brush;
}

// data/ui 의 배경 그림. 처음 쓸 때 한 번 읽는다
const FSlateBrush* Picture(const FString& File)
{
	static TMap<FString, TUniquePtr<FSlateBrush>> Cache;
	TUniquePtr<FSlateBrush>& Kept = Cache.FindOrAdd(File);
	if (!Kept)
	{
		Kept = MakeUnique<FSlateBrush>();
		Kept->DrawAs = ESlateBrushDrawType::NoDrawType;
		for (const TCHAR* Up : {TEXT("../../ui"), TEXT("../ui")}) // 개발: 저장소 data/ui, 패키지: KbuData/ui
		{
			const FString Path = FPaths::ConvertRelativePathToFull(FKbuCoreData::FindPackDirectory() / Up / File);
			FImage Whole;
			if (!FPaths::FileExists(Path) || !FImageUtils::LoadImage(*Path, Whole))
			{
				continue;
			}
			Whole.ChangeFormat(ERawImageFormat::BGRA8, EGammaSpace::sRGB);
			if (UTexture2D* Made = FImageUtils::CreateTexture2DFromImage(Whole))
			{
				Made->AddToRoot();
				Kept->SetResourceObject(Made);
				Kept->ImageSize = FVector2D(Whole.SizeX, Whole.SizeY);
				Kept->DrawAs = ESlateBrushDrawType::Image;
			}
			break;
		}
	}
	return Kept.Get();
}

// 엔진 기본 한글 글꼴에는 굵은 글자가 없다. 윈도우의 맑은 고딕을 쓰고, 없으면 기본 글꼴
FSlateFontInfo Font(int32 Size, bool bBold = false)
{
	static const auto Load = [](const TCHAR* File) -> TSharedPtr<const FCompositeFont>
	{
		const FString Path = FPlatformMisc::GetEnvironmentVariable(TEXT("WINDIR")) / TEXT("Fonts") / File;
		if (!FPaths::FileExists(Path))
		{
			return nullptr;
		}
		return MakeShared<FStandaloneCompositeFont>(NAME_None, Path, EFontHinting::None, EFontLoadingPolicy::LazyLoad);
	};
	static const TSharedPtr<const FCompositeFont> Thin = Load(TEXT("malgun.ttf"));
	static const TSharedPtr<const FCompositeFont> Thick = Load(TEXT("malgunbd.ttf"));
	const TSharedPtr<const FCompositeFont>& Kind = bBold ? Thick : Thin;
	Size = bKbuHud ? Size : FMath::Max(Size, 14); // 메뉴의 가장 작은 글자
	FSlateFontInfo Out = Kind ? FSlateFontInfo(Kind, Size) : FCoreStyle::GetDefaultFontStyle(bBold ? "Bold" : "Regular", Size);
	Out.LetterSpacing = Size >= 18 ? -50 : -30;
	return Out;
}

TSharedRef<STextBlock> Text(const FString& S, int32 Size = 12, const FLinearColor& Color = KbuInk, bool bBold = false)
{
	return SNew(STextBlock).Text(FText::FromString(S)).Font(Font(Size, bBold)).ColorAndOpacity(Color).AutoWrapText(false);
}

TSharedRef<STextBlock> Live(TFunction<FString()> F, int32 Size = 12, const FLinearColor& Color = KbuInk, bool bBold = false)
{
	return SNew(STextBlock).Text_Lambda([F = MoveTemp(F)] { return FText::FromString(F()); }).Font(Font(Size, bBold)).ColorAndOpacity(Color);
}

// 바탕 없이 떠 있는 글: 검은 그림자 (더쇼의 경기 화면 글처럼)
TSharedRef<STextBlock> Glow(TSharedRef<STextBlock> T)
{
	T->SetShadowOffset(FVector2D(1.5f, 1.5f));
	T->SetShadowColorAndOpacity(FLinearColor(0, 0, 0, 0.85f));
	return T;
}

// ---- 패드·키보드로 고를 수 있는 것. 위젯에 이 표를 달아 두면 화면이 알아서 찾아 다닌다
class FKbuPick : public ISlateMetaData
{
public:
	SLATE_METADATA_TYPE(FKbuPick, ISlateMetaData)
	TFunction<void()> Run;
	FString Name;        // 화면을 새로 만든 뒤 같은 것을 다시 찾을 때
	bool bStart = false; // 화면이 열릴 때 처음 고르는 것
	bool bRow = false;   // 왼쪽·오른쪽으로 값을 바꾸는 줄
	bool bSide = false;  // 화면이나 분류를 바꾸는 단추. 처음에는 내용을 먼저 고른다
	bool bNow = false;   // 그 가운데 지금 보고 있는 것
	TFunction<void(int32)> Turn;
	TFunction<TSharedRef<SWidget>()> Look; // 고르면 옆에 자세히 보여 줄 것
	float Top = -1.0f; // 목록 안에서 줄이 시작하는 높이 (묶음 제목 포함)
	float Tall = 0.0f;
};

// 덮는 창이 떠 있을 때 그 뒤 화면: 이 표가 달린 위젯 안에서는 고를 것을 찾지 않는다
class FKbuBlock : public ISlateMetaData
{
public:
	SLATE_METADATA_TYPE(FKbuBlock, ISlateMetaData)
};

// 목록의 위치를 기억할 이름
class FKbuListKey : public ISlateMetaData
{
public:
	SLATE_METADATA_TYPE(FKbuListKey, ISlateMetaData)
	FString Key;
	float Step = 0.0f; // 줄 하나의 높이. 0 이면 줄 높이가 제각각
};

// 줄이 반쯤 잘려 보이지 않게 목록의 높이를 줄 높이의 배수로 맞춘다
class SKbuSteps : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SKbuSteps) : _Step(0.0f) {}
		SLATE_ARGUMENT(float, Step)
		SLATE_DEFAULT_SLOT(FArguments, Content)
	SLATE_END_ARGS()

	void Construct(const FArguments& Args)
	{
		Step = Args._Step;
		ChildSlot[Args._Content.Widget];
	}

	virtual void OnArrangeChildren(const FGeometry& Geo, FArrangedChildren& Out) const override
	{
		const FVector2f Size = Geo.GetLocalSize();
		const float Tall = Step > 0.0f && Size.Y >= Step ? FMath::FloorToFloat((Size.Y + 4.0f) / Step) * Step : Size.Y;
		Out.AddWidget(Geo.MakeChild(ChildSlot.GetWidget(), FVector2f(Size.X, FMath::Min(Tall, Size.Y)), FSlateLayoutTransform()));
	}

private:
	float Step = 0.0f;
};

template <typename WidgetType>
TSharedRef<WidgetType> Pickable(TSharedRef<WidgetType> W, TFunction<void()> Run, const FString& Name, bool bStart = false)
{
	const auto Tag = MakeShared<FKbuPick>();
	Tag->Run = MoveTemp(Run);
	Tag->Name = Name;
	Tag->bStart = bStart;
	W->AddMetadata(Tag);
	W->SetOnMouseEnter(FNoReplyPointerEventHandler::CreateLambda([Self = TWeakPtr<SWidget>(W)](const FGeometry&, const FPointerEvent&)
		{
			if (bKbuMouse)
			{
				KbuCursor = Self;
			}
		}));
	return W;
}

bool Hot(const TWeakPtr<SWidget>& W)
{
	const auto Pinned = W.Pin();
	return Pinned && KbuCursor.Pin() == Pinned;
}

const FButtonStyle& Bare() // 그림은 안쪽 SBorder 가 그린다
{
	static const FButtonStyle Style = []
	{
		FButtonStyle S;
		const FSlateNoResource None;
		S.SetNormal(None).SetHovered(None).SetPressed(None).SetDisabled(None);
		S.SetNormalPadding(0).SetPressedPadding(0);
		return S;
	}();
	return Style;
}

TSharedRef<SButton> Click(const TFunction<void()>& Run)
{
	return SNew(SButton)
		.ButtonStyle(&Bare())
		.IsFocusable(false)
		.HAlign(HAlign_Fill)
		.VAlign(VAlign_Fill)
		.ContentPadding(0)
		.OnClicked_Lambda([Run]
			{
				Run();
				return FReply::Handled();
			});
}

// 단추 하나. 고르는 중이면 노란색에 진한 글자, 켜 둔 것은 진한 색에 흰 글자
TSharedRef<SWidget> Press(const FString& Label, TFunction<void()> Run, bool bOn = false, int32 Size = 12, bool bStart = false)
{
	const TSharedRef<SButton> Button = Click(Run);
	const TWeakPtr<SWidget> Self = Button;
	auto Lit = [Self, bHud = bKbuHud]
	{
		const auto W = Self.Pin();
		return bHud ? W && W->IsHovered() : Hot(Self);
	};
	const FLinearColor Back = bOn ? KbuOn : KbuButton;
	const FLinearColor Ink = bOn ? KbuOnInk : KbuInk;
	Button->SetContent(SNew(SBorder)
		.BorderImage(White())
		.HAlign(HAlign_Center)
		.VAlign(VAlign_Center)
		.Padding(FMargin(Size >= 14 ? 20 : 12, Size >= 14 ? 8 : 5))
		.BorderBackgroundColor_Lambda([Lit, Back] { return FSlateColor(Lit() ? Hex(KbuYellow) : Back); })
			[SNew(STextBlock).Text(FText::FromString(Label)).Font(Font(Size, bOn || Size >= 14)).ColorAndOpacity_Lambda([Lit, Ink] { return FSlateColor(Lit() ? Hex(KbuNavy) : Ink); })]);
	return bKbuHud ? StaticCastSharedRef<SWidget>(Button) : StaticCastSharedRef<SWidget>(Pickable(Button, MoveTemp(Run), Label, bStart));
}

// 세로 메뉴 한 줄. 고르면 커지면서 노란 띠가 되고 설명이 나온다 (사용자가 확정한 디자인)
TSharedRef<SWidget> MenuItem(const FString& Label, const FString& Sub, const FString& Count, TFunction<void()> Run, float Left, bool bStart = false)
{
	const TSharedRef<SButton> Button = Click(Run);
	const TWeakPtr<SWidget> Self = Button;
	Button->SetContent(SNew(SBox).WidthOverride(564).HeightOverride_Lambda([Self] { return FOptionalSize(Hot(Self) ? 125.0f : 79.0f); })
		[SNew(SBorder).BorderImage(White()).VAlign(VAlign_Center).Padding(FMargin(Left, 0, 20, 0))
			.BorderBackgroundColor_Lambda([Self] { return FSlateColor(Hot(Self) ? Hex(KbuYellow) : FLinearColor::Transparent); })
				[SNew(SVerticalBox)
					+ SVerticalBox::Slot().AutoHeight()[SNew(SHorizontalBox)
						+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[SNew(STextBlock).Text(FText::FromString(Label))
							.Font_Lambda([Self] { return Font(Hot(Self) ? 34 : 26, true); })
							.ColorAndOpacity_Lambda([Self] { return FSlateColor(Hex(Hot(Self) ? KbuNavy : 0x3A4754)); })]
						+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(14, 4, 0, 0)[SNew(STextBlock).Text(FText::FromString(Count)).Font(Font(16, true))
							.ColorAndOpacity_Lambda([Self] { return FSlateColor(Hex(Hot(Self) ? 0x3D2E05 : 0x55616E)); })]]
					+ SVerticalBox::Slot().AutoHeight().Padding(2, 2, 0, 0)[SNew(STextBlock).Text(FText::FromString(Sub)).Font(Font(14)).ColorAndOpacity(Hex(0x3D2E05))
						.Visibility_Lambda([Self] { return Hot(Self) ? EVisibility::HitTestInvisible : EVisibility::Collapsed; })]]]);
	return Pickable(Button, MoveTemp(Run), Label, bStart);
}

// 그림 위의 어두운 정보 판. 누르면 자세한 화면으로 간다. 고르면 노란 테두리
TSharedRef<SWidget> Tile(const FString& Name, TFunction<void()> Run, TSharedRef<SWidget> Inside)
{
	const TSharedRef<SButton> Button = Click(Run);
	const TWeakPtr<SWidget> Self = Button;
	Button->SetContent(SNew(SBorder).BorderImage(White()).Padding(4)
		.BorderBackgroundColor_Lambda([Self] { return FSlateColor(Hot(Self) ? Hex(KbuYellow) : FLinearColor::Transparent); })
			[SNew(SBorder).BorderImage(White()).BorderBackgroundColor(Hex(0x121D2A, 0.90f)).Padding(FMargin(26, 18))[Inside]]);
	return Pickable(Button, MoveTemp(Run), Name);
}

TSharedRef<SWidget> Card(TSharedRef<SWidget> Inside, const FLinearColor& Color = KbuPanel, const FMargin& Pad = FMargin(16, 12))
{
	return SNew(SBorder).BorderImage(White()).BorderBackgroundColor(Color).Padding(Pad)[Inside];
}

// 글 쓰는 칸. 고르고 선택을 누르면 글을 쓸 수 있다
TSharedRef<SWidget> Field(TSharedRef<SEditableTextBox> Box, const FString& Name)
{
	const TSharedRef<SBorder> Frame = SNew(SBorder).BorderImage(White()).Padding(3)[Box];
	Frame->SetBorderBackgroundColor(TAttribute<FSlateColor>::CreateLambda([Self = TWeakPtr<SWidget>(Frame)] { return FSlateColor(Hot(Self) ? Hex(KbuYellow) : Hex(0xB9C3CD)); }));
	const auto Out = Pickable(Frame, [Weak = TWeakPtr<SEditableTextBox>(Box)]
		{
			if (const auto B = Weak.Pin())
			{
				FSlateApplication::Get().SetKeyboardFocus(B, EFocusCause::SetDirectly);
			}
		}, Name);
	Out->GetMetaData<FKbuPick>()->bSide = true;
	return Out;
}

// ---- 고를 수 있는 것들의 실제 자리. 목록에서 밀려난 줄도 자리를 알 수 있게 그린 결과가 아니라 배치를 새로 계산한다
struct FKbuSpot
{
	TSharedPtr<SWidget> Widget;
	TSharedPtr<FKbuPick> Pick;
	FSlateRect Box;
	FSlateRect Clip;
	TSharedPtr<SScrollBox> List;
	FVector2D Center() const { return FVector2D((Box.Left + Box.Right) * 0.5, (Box.Top + Box.Bottom) * 0.5); }
	bool Shown() const { return Clip.ContainsPoint(FVector2f(Center())); }
};

void Collect(const TSharedRef<SWidget>& At, const FGeometry& Geo, FSlateRect Clip, TSharedPtr<SScrollBox> List, TArray<FKbuSpot>& Out, TArray<TPair<TSharedRef<SScrollBox>, FSlateRect>>& Lists)
{
	if (At->GetMetaData<FKbuBlock>())
	{
		return;
	}
	const FSlateRect Box = Geo.GetLayoutBoundingRect();
	if (At->GetType() == TEXT("SScrollBox"))
	{
		bool bMeets = false;
		Clip = Clip.IntersectionWith(Box, bMeets);
		List = StaticCastSharedRef<SScrollBox>(At);
		Lists.Emplace(List.ToSharedRef(), Clip);
	}
	if (const auto Pick = At->GetMetaData<FKbuPick>(); Pick && Box.GetSize().X > 1.0f && Box.GetSize().Y > 1.0f)
	{
		Out.Add({At, Pick, Box, Clip, List});
	}
	FArrangedChildren Kids(EVisibility::Visible);
	At->ArrangeChildren(Geo, Kids);
	for (int32 I = 0; I < Kids.Num(); ++I)
	{
		Collect(Kids[I].Widget, Kids[I].Geometry, Clip, List, Out, Lists);
	}
}

// 고른 줄이 온전히 보이게 목록을 줄 단위로 민다
void Bring(const FKbuSpot& S)
{
	const auto Key = S.List->GetMetaData<FKbuListKey>();
	if (!Key || Key->Step <= 0.0f || S.Pick->Top < 0.0f)
	{
		if (S.Box.Top < S.Clip.Top || S.Box.Bottom > S.Clip.Bottom || S.Box.Left < S.Clip.Left - 1.0f || S.Box.Right > S.Clip.Right + 1.0f)
		{
			S.List->ScrollDescendantIntoView(S.Widget, false, EDescendantScrollDestination::IntoView, 40.0f);
		}
		return;
	}
	const float Scale = (S.Box.Bottom - S.Box.Top) / (Key->Step - 4.0f);
	const float View = FMath::Max(FMath::RoundToFloat((S.Clip.Bottom - S.Clip.Top) / Scale / Key->Step), 1.0f) * Key->Step;
	const float From = S.List->GetScrollOffset();
	const float Bottom = S.Pick->Top + S.Pick->Tall;
	if (S.Pick->Top < From)
	{
		S.List->SetScrollOffset(S.Pick->Top);
	}
	else if (Bottom > From + View + 1.0f)
	{
		S.List->SetScrollOffset(Bottom - View);
	}
}

void KeepLists(const TSharedRef<SWidget>& At, TMap<FString, float>& Scrolls)
{
	if (At->GetType() == TEXT("SScrollBox"))
	{
		if (const auto Key = At->GetMetaData<FKbuListKey>())
		{
			Scrolls.Add(Key->Key, StaticCastSharedRef<SScrollBox>(At)->GetScrollOffset());
		}
	}
	FChildren* Children = At->GetAllChildren();
	for (int32 I = 0; Children && I < Children->Num(); ++I)
	{
		KeepLists(Children->GetChildAt(I), Scrolls);
	}
}
TSharedRef<SWidget> Cut(const FString& S, int32 Size, const FLinearColor& Color = KbuInk, bool bBold = false)
{
	return SNew(STextBlock).Text(FText::FromString(S)).Font(Font(Size, bBold)).ColorAndOpacity(Color).OverflowPolicy(ETextOverflowPolicy::Ellipsis);
}

TSharedRef<SWidget> Wrap(const FString& S, int32 Size, const FLinearColor& Color = KbuInk, bool bBold = false)
{
	return SNew(STextBlock).Text(FText::FromString(S)).Font(Font(Size, bBold)).ColorAndOpacity(Color).AutoWrapText(true);
}

TSharedRef<SWidget> Rule(const FLinearColor& Color, float Height = 1.0f)
{
	return SNew(SBox).HeightOverride(Height)[SNew(SImage).Image(White()).ColorAndOpacity(Color)];
}

// 이닝: 48⅔
template <typename StatsType>
FString IpKo(const StatsType& P)
{
	return KbuToFString(P.IpText()).Replace(TEXT(" 1/3"), TEXT("⅓")).Replace(TEXT(" 2/3"), TEXT("⅔"));
}

// 목록 위아래의 어두운 그림자를 없앤다
const FScrollBoxStyle& Flat()
{
	static const FScrollBoxStyle Style = []
	{
		FScrollBoxStyle S = FCoreStyle::Get().GetWidgetStyle<FScrollBoxStyle>("ScrollBox");
		const FSlateNoResource None;
		S.SetTopShadowBrush(None).SetBottomShadowBrush(None).SetLeftShadowBrush(None).SetRightShadowBrush(None);
		return S;
	}();
	return Style;
}

// 내용만큼만 높은 종이를 위에 붙인다
TSharedRef<SWidget> Fit(TSharedRef<SWidget> Inside)
{
	return SNew(SBox).VAlign(VAlign_Top)[Inside];
}

// 책상 위의 흰 종이
TSharedRef<SWidget> Paper(TSharedRef<SWidget> Inside, const FMargin& Pad = FMargin(48, 36))
{
	return SNew(SBorder).BorderImage(White()).BorderBackgroundColor(Hex(0x101820, 0.14f)).Padding(FMargin(1, 1, 4, 5))
		[SNew(SBorder).BorderImage(White()).BorderBackgroundColor(Hex(0xFCFCFB)).Padding(Pad)[Inside]];
}

// 금속 테를 두른 은회색 판. 경기 전 화면에서 쓴다
TSharedRef<SWidget> Plate(TSharedRef<SWidget> Inside, const FMargin& Pad)
{
	return SNew(SBorder).BorderImage(White()).BorderBackgroundColor(Hex(0x101820, 0.18f)).Padding(FMargin(0, 0, 4, 5))
		[SNew(SBorder).BorderImage(White()).BorderBackgroundColor(Hex(0xA9B2BB)).Padding(2)
			[SNew(SBorder).BorderImage(White()).BorderBackgroundColor(Hex(0xFBFCFD)).Padding(FMargin(2, 2, 0, 0))
				[SNew(SBorder).BorderImage(White()).BorderBackgroundColor(Hex(0xE7EAED)).Padding(Pad)[Inside]]]];
}

// 가로 막대. At 은 0~1
TSharedRef<SWidget> Gauge(float At, const FLinearColor& Color, float Height = 7.0f)
{
	At = FMath::Clamp(At, 0.0f, 1.0f);
	TSharedRef<SHorizontalBox> Line = SNew(SHorizontalBox);
	Line->AddSlot().FillWidth(FMath::Max(At, 0.001f))[SNew(SImage).Image(White()).ColorAndOpacity(Color)];
	Line->AddSlot().FillWidth(FMath::Max(1.0f - At, 0.001f))[SNew(SImage).Image(White()).ColorAndOpacity(Hex(0xDCE1E6))];
	return SNew(SBox).HeightOverride(Height)[Line];
}

// 저울: 가운데 선에서 지금 자리까지 채우고, 지금 자리에 굵은 표시를 세운다
TSharedRef<SWidget> Balance(float At, bool bOn)
{
	At = FMath::Clamp(At, 0.01f, 0.99f);
	auto Part = [](const FLinearColor& C) { return SNew(SBox).HeightOverride(12)[SNew(SImage).Image(White()).ColorAndOpacity(C)]; };
	const FLinearColor Back = Hex(0xC9D0D7);
	const FLinearColor Full = Hex(0x5C6B7A);
	const TSharedRef<SOverlay> Box = SNew(SOverlay);
	TSharedRef<SHorizontalBox> Line = SNew(SHorizontalBox);
	if (bOn)
	{
		Line->AddSlot().FillWidth(FMath::Min(At, 0.5f)).VAlign(VAlign_Center)[Part(Back)];
		Line->AddSlot().FillWidth(FMath::Max(FMath::Abs(At - 0.5f), 0.001f)).VAlign(VAlign_Center)[Part(Full)];
		Line->AddSlot().FillWidth(1.0f - FMath::Max(At, 0.5f)).VAlign(VAlign_Center)[Part(Back)];
	}
	else
	{
		Line->AddSlot().FillWidth(1.0f).VAlign(VAlign_Center)[Part(Back)];
	}
	Box->AddSlot()[Line];
	Box->AddSlot().HAlign(HAlign_Center).VAlign(VAlign_Center)[SNew(SBox).WidthOverride(2).HeightOverride(24)[SNew(SImage).Image(White()).ColorAndOpacity(Hex(0x55616E))]];
	if (bOn)
	{
		Box->AddSlot()[SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().FillWidth(At)[SNew(SBox)]
			+ SHorizontalBox::Slot().AutoWidth()[SNew(SBox).WidthOverride(8).HeightOverride(30)[SNew(SImage).Image(White()).ColorAndOpacity(Hex(KbuNavy))]]
			+ SHorizontalBox::Slot().FillWidth(1.0f - At)[SNew(SBox)]];
	}
	return SNew(SBox).HeightOverride(30)[Box];
}

// 이름, 막대, 숫자
TSharedRef<SWidget> Meter(const FString& Name, int32 Value)
{
	return SNew(SBox).HeightOverride(43)[SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[SNew(SBox).WidthOverride(84)[Text(Name, 16)]]
		+ SHorizontalBox::Slot().FillWidth(1.0f).VAlign(VAlign_Center)[Gauge(Value / 100.0f, Hex(KbuNavy), 9)]
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[SNew(SBox).WidthOverride(46).HAlign(HAlign_Right)[Text(FString::FromInt(Value), 19, KbuInk, true)]]];
}

// 큰 숫자와 그 이름
TSharedRef<SWidget> Stat(const FString& Value, const FString& Name, int32 Size = 28, const FLinearColor& Color = KbuInk)
{
	return SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight()[Cut(Value, Size, Color, true)]
		+ SVerticalBox::Slot().AutoHeight()[Cut(Name, 16, KbuDim)];
}

// 이름은 왼쪽, 값은 오른쪽
TSharedRef<SWidget> Pair(const FString& Name, const FString& Value, const FLinearColor& Color = KbuInk)
{
	return SNew(SBox).HeightOverride(42)[SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[Text(Name, 16, KbuDim)]
		+ SHorizontalBox::Slot().FillWidth(1.0f).HAlign(HAlign_Right).VAlign(VAlign_Center).Padding(16, 0, 0, 0)[Cut(Value, 17, Color, true)]];
}

// 제목 옆에 글자로만 놓인 다른 화면의 이름
TSharedRef<SWidget> Word(const FString& Label, TFunction<void()> Run)
{
	const TSharedRef<SButton> Button = Click(Run);
	const TWeakPtr<SWidget> Self = Button;
	Button->SetContent(SNew(SBorder).BorderImage(White()).Padding(FMargin(12, 5))
		.BorderBackgroundColor_Lambda([Self] { return FSlateColor(Hot(Self) ? Hex(KbuYellow) : FLinearColor::Transparent); })
			[SNew(STextBlock).Text(FText::FromString(Label)).Font(Font(16, true)).ColorAndOpacity_Lambda([Self] { return FSlateColor(Hex(Hot(Self) ? KbuNavy : 0x6A7682)); })]);
	const auto Out = Pickable(Button, MoveTemp(Run), Label);
	Out->GetMetaData<FKbuPick>()->bSide = true;
	return Out;
}

// 화면 안의 분류를 고르는 납작한 글자 단추. 지금 보는 것은 흰 바탕
TSharedRef<SWidget> Strip(const FString& Label, TFunction<void()> Run, bool bOn, bool bStart = false, int32 Size = 16)
{
	const TSharedRef<SButton> Button = Click(Run);
	const TWeakPtr<SWidget> Self = Button;
	Button->SetContent(SNew(SBorder).BorderImage(White()).Padding(0)
		.BorderBackgroundColor_Lambda([Self, bOn] { return FSlateColor(Hot(Self) ? Hex(KbuYellow) : bOn ? Hex(0xFFFFFF) : Hex(0xFFFFFF, 0.0f)); })
			[SNew(SBox).HAlign(HAlign_Center).VAlign(VAlign_Center).Padding(FMargin(16, 0))[Text(Label, Size, bOn ? KbuInk : KbuDim, true)]]);
	const auto Out = Pickable(Button, MoveTemp(Run), Label, bStart);
	Out->GetMetaData<FKbuPick>()->bSide = true;
	Out->GetMetaData<FKbuPick>()->bNow = bOn;
	return Out;
}

// 좌우 화살표로 값을 바꾸는 띠. 설정처럼 줄로 쌓을 때(bRow)는 왼쪽·오른쪽으로도 바꾼다
TSharedRef<SWidget> Spin(const FString& Label, const TArray<FString>& Names, int32 Chosen, TFunction<void(int32)> Pick, bool bRow, float Wide = 200.0f, TFunction<TSharedRef<SWidget>()> Look = nullptr, bool bStart = false, int32 Big = 0)
{
	const int32 N = FMath::Max(Names.Num(), 1);
	TFunction<void(int32)> Turn = [Pick, N, Chosen](int32 By) { Pick((FMath::Max(Chosen, 0) + By + N) % N); };
	TFunction<void()> Run = [Turn] { Turn(1); };
	const TSharedRef<SBorder> Frame = SNew(SBorder).BorderImage(White()).Padding(0);
	const TWeakPtr<SWidget> Self = Frame;
	auto Ink = [Self](const FLinearColor& C) { return TAttribute<FSlateColor>::CreateLambda([Self, C] { return FSlateColor(Hot(Self) ? Hex(KbuNavy) : C); }); };
	auto Arrow = [&](const TCHAR* Mark, int32 By)
	{
		const TSharedRef<SButton> B = Click([Turn, By] { Turn(By); });
		B->SetContent(SNew(SBox).WidthOverride(bRow ? 52 : 38).HAlign(HAlign_Center).VAlign(VAlign_Center)[SNew(STextBlock).Text(FText::FromString(Mark)).Font(Font(bRow ? 18 : 14)).ColorAndOpacity(Ink(Hex(0x59636E)))]);
		return B;
	};
	TSharedRef<SHorizontalBox> Line = SNew(SHorizontalBox);
	const TSharedRef<SWidget> Name = SNew(STextBlock).Text(FText::FromString(Label)).Font(Font(bRow ? 21 : 17, bRow)).ColorAndOpacity(Ink(bRow ? KbuInk : KbuDim));
	if (bRow)
	{
		Line->AddSlot().FillWidth(1.0f).VAlign(VAlign_Center).Padding(28, 0, 0, 0)[Name];
	}
	else
	{
		Line->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(18, 0, 4, 0)[Name];
	}
	Line->AddSlot().AutoWidth()[Arrow(TEXT("◀"), -1)];
	Line->AddSlot().AutoWidth().VAlign(VAlign_Center)[SNew(SBox).WidthOverride(Wide).HAlign(HAlign_Center)[SNew(STextBlock).Text(FText::FromString(Names.IsValidIndex(Chosen) ? Names[Chosen] : FString(TEXT("-")))).Font(Font(Big > 0 ? Big : bRow ? 21 : 18, true)).ColorAndOpacity(Ink(KbuInk)).OverflowPolicy(ETextOverflowPolicy::Ellipsis)]];
	Line->AddSlot().AutoWidth()[Arrow(TEXT("▶"), 1)];
	Frame->SetContent(SNew(SBox).HeightOverride(Big > 0 ? 92 : bRow ? 70 : 50)[Line]);
	Frame->SetBorderBackgroundColor(TAttribute<FSlateColor>::CreateLambda([Self] { return FSlateColor(Hot(Self) ? Hex(KbuYellow) : Hex(0xFAFBFC, 0.94f)); }));
	Frame->SetCursor(EMouseCursor::Hand);
	Frame->SetOnMouseButtonDown(FPointerEventHandler::CreateLambda([Run](const FGeometry&, const FPointerEvent&) { Run(); return FReply::Handled(); }));
	Pickable(Frame, Run, Label, bStart);
	const auto Tag = Frame->GetMetaData<FKbuPick>();
	Tag->Turn = MoveTemp(Turn);
	Tag->bRow = bRow;
	Tag->bSide = !bRow;
	Tag->Look = MoveTemp(Look);
	return Frame;
}

// 분류 띠 한 줄
TSharedRef<SWidget> Strips(const TArray<FString>& Names, int32 Chosen, const TFunction<void(int32)>& Pick, int32 Size = 16)
{
	TSharedRef<SHorizontalBox> Box = SNew(SHorizontalBox);
	for (int32 I = 0; I < Names.Num(); ++I)
	{
		Box->AddSlot().AutoWidth().Padding(0, 0, 4, 0)[SNew(SBox).HeightOverride(50)[Strip(Names[I], [Pick, I] { Pick(I); }, I == Chosen, false, Size)]];
	}
	return Box;
}

// 흰 종이 위의 큰 단추
TSharedRef<SWidget> Deed(const FString& Label, TFunction<void()> Run, bool bMain = false, bool bStart = false)
{
	const TSharedRef<SButton> Button = Click(Run);
	const TWeakPtr<SWidget> Self = Button;
	Button->SetContent(SNew(SBox).HeightOverride(60)[SNew(SBorder).BorderImage(White()).HAlign(HAlign_Center).VAlign(VAlign_Center).Padding(FMargin(22, 0))
		.BorderBackgroundColor_Lambda([Self, bMain] { return FSlateColor(Hot(Self) ? Hex(KbuYellow) : Hex(bMain ? KbuNavy : 0xE1E6EB)); })
			[SNew(STextBlock).Text(FText::FromString(Label)).Font(Font(17, true)).ColorAndOpacity_Lambda([Self, bMain] { return FSlateColor(!Hot(Self) && bMain ? FLinearColor::White : Hex(KbuNavy)); })]]);
	return Pickable(Button, MoveTemp(Run), Label, bStart);
}

// 글 쓰는 칸의 밝은 모양 (엔진 기본은 검은색이다)
const FEditableTextBoxStyle& Writing()
{
	static const FEditableTextBoxStyle Style = []
	{
		FEditableTextBoxStyle S = FCoreStyle::Get().GetWidgetStyle<FEditableTextBoxStyle>("NormalEditableTextBox");
		const FSlateBrush Plain = *White();
		S.SetBackgroundImageNormal(Plain).SetBackgroundImageHovered(Plain).SetBackgroundImageFocused(Plain).SetBackgroundImageReadOnly(Plain);
		S.SetBackgroundColor(FLinearColor::White).SetForegroundColor(Hex(KbuNavy)).SetFocusedForegroundColor(Hex(KbuNavy));
		S.SetPadding(FMargin(14, 8));
		return S;
	}();
	return Style;
}

} // namespace

constexpr float IntroSec = 7.0f; // 소개 한 장면이 저절로 넘어가는 시간

void SKbuUi::Construct(const FArguments& Args)
{
	Session = Args._Session;
	Side = 1;
	UseColors(false);
	int32 First = 0;
	FParse::Value(FCommandLine::Get(), TEXT("KbuTab="), First);
	Tab = static_cast<ETab>(FMath::Clamp(First, 0, static_cast<int32>(ETab::Modes)));
	FParse::Value(FCommandLine::Get(), TEXT("KbuMarket="), MarketKind); // 화면 확인용
	FParse::Value(FCommandLine::Get(), TEXT("KbuClubSeries="), ClubSeries);
	FParse::Value(FCommandLine::Get(), TEXT("KbuClubPage="), ClubPage);
	FParse::Value(FCommandLine::Get(), TEXT("KbuClubEdit="), ClubEdit);
	FParse::Value(FCommandLine::Get(), TEXT("KbuClubView="), ClubView);
	FParse::Value(FCommandLine::Get(), TEXT("KbuClubMine="), ClubMine);
	if (FString File; FParse::Value(FCommandLine::Get(), TEXT("KbuClicks="), File))
	{
		FFileHelper::LoadFileToStringArray(Clicks, *File);
	}
	SetVisibility(EVisibility::SelfHitTestInvisible);
	ChildSlot[SAssignNew(Body, SBox).Visibility(EVisibility::SelfHitTestInvisible)];
}

void SKbuUi::Tick(const FGeometry& Geometry, const double Time, const float Delta)
{
	SCompoundWidget::Tick(Geometry, Time, Delta);
	if (ClubOpenAt > 0.0 && FPlatformTime::Seconds() >= ClubOpenAt) // 팩 열기: 마지막 카드가 뒤집히면 단추를 바꾼다
	{
		ClubOpenAt = 0.0;
		Session->Touch();
	}
	const auto Match = Session->Match();
	const bool bResult = Match && Match->Done();
	if (Session->Introducing())
	{
		if (IntroOf.Pin() != Match)
		{
			IntroOf = Match;
			IntroPage = 0;
			IntroTime = 0.0f;
		}
		else if (!bHelp && IntroPage < 2 && (IntroTime += FMath::Min(Delta, 0.1f)) > IntroSec) // 마지막 장면은 누를 때까지 기다린다
		{
			TurnIntro(1);
		}
	}
	if (Session->AtClutch() && ClutchSeen != Session->ClutchCount()) // 새 승부처는 늘 첫 화면부터
	{
		ClutchSeen = Session->ClutchCount();
		ClutchPage = 0;
		Session->Touch();
	}
	if (Match && Session->Human() && !Session->bSeenHelp && !Session->Introducing() && !FApp::IsUnattended())
	{
		Session->bSeenHelp = true;
		Session->SettingsChanged();
		ShowHelp(true);
	}
	if (Built != Session->GetRevision() || bResult != bBuiltResult)
	{
		Remember();
		if (Tab != BuiltTab)
		{
			if ((Tab == ETab::Player || Tab == ETab::Compare) && BuiltTab != ETab::Player && BuiltTab != ETab::Compare)
			{
				CameFrom = BuiltTab; // 선수 화면에서 뒤로 가면 보던 화면으로
			}
			BuiltTab = Tab;
			bJumped = false;
		}
		Built = Session->GetRevision();
		bBuiltResult = bResult;
		OptionBox.Reset();
		OptionList.Reset();
		PitchBox.Reset();
		KeyBox.Reset();
		ShownLines.Reset();
		ShownTypes.Reset();
		ShownOptions.Reset();
		ShownSelected = -1;
		LogEvents = 0;
		UseColors(!MenuOpen());
		PeekBox.Reset();
		PeekOf.Reset();
		Body->SetContent(Build());
		Body->SlatePrepass(Geometry.Scale);
		if (PeekBox && MenuOpen()) // 옆의 자세한 내용을 먼저 채워야 그 안의 단추도 다시 고를 수 있다
		{
			BuiltKey = PageKey();
			TArray<FKbuSpot> Spots;
			TArray<TPair<TSharedRef<SScrollBox>, FSlateRect>> Lists;
			Collect(Body.ToSharedRef(), Geometry, Geometry.GetLayoutBoundingRect(), nullptr, Spots, Lists);
			const FString* Last = Peeked.Find(BuiltKey);
			const FKbuSpot* To = Last ? Spots.FindByPredicate([Last](const FKbuSpot& S) { return S.Pick->Look && S.Pick->Name == *Last; }) : nullptr;
			To = To ? To : Spots.FindByPredicate([](const FKbuSpot& S) { return static_cast<bool>(S.Pick->Look); });
			if (To)
			{
				ShowPeek(To->Widget);
				Body->SlatePrepass(Geometry.Scale);
			}
		}
		Settle(Geometry);
	}
	if (MenuOpen() && FSlateApplication::IsInitialized())
	{
		const FVector2D Mouse = FSlateApplication::Get().GetCursorPos();
		if (FVector2D::Distance(Mouse, LastMouse) > 3.0)
		{
			const bool bFirst = LastMouse.X < -1.0e6;
			LastMouse = Mouse;
			if (!bKbuMouse && !bFirst)
			{
				bKbuMouse = true;
				bPad = false;
				// 마우스가 이미 올라가 있던 것에는 들어왔다는 신호가 다시 오지 않는다
				TArray<FKbuSpot> Spots;
				TArray<TPair<TSharedRef<SScrollBox>, FSlateRect>> Lists;
				Collect(Body.ToSharedRef(), Body->GetTickSpaceGeometry(), Geometry.GetLayoutBoundingRect(), nullptr, Spots, Lists);
				for (const FKbuSpot& S : Spots)
				{
					KbuCursor = S.Shown() && S.Widget->IsHovered() ? TWeakPtr<SWidget>(S.Widget) : KbuCursor;
				}
			}
		}
	}
	if (const auto Now = KbuCursor.Pin(); PeekBox && MenuOpen() && Now)
	{
		// 마우스로 옆의 단추까지 가는 길에 다른 줄을 스치면 바꾸지 않는다
		PeekWait = Now == PeekNext.Pin() ? PeekWait + Delta : 0.0f;
		PeekNext = Now;
		if (!bKbuMouse || PeekWait > 0.12f)
		{
			ShowPeek(Now);
		}
	}
	if (Match)
	{
		Clock += FMath::Min(Delta, 0.1f);
		if (bMatchMenu && (Session->Screen() != EKbuScreen::Game || Match->Done())) // 메뉴를 연 채 경기가 끝났다
		{
			bMatchMenu = false;
			Session->Hold(false);
		}
		UpdateOptions();
		UpdateLog();
		UpdateCaption();
	}
	if (!Clicks.IsEmpty())
	{
		RunClicks();
	}
}

// ---------------------------------------------------------------- 패드·키보드로 메뉴 움직이기

bool SKbuUi::MenuOpen() const
{
	const auto Match = Session->Match();
	return bHelp || bMatchMenu || Session->Introducing() || Session->AtClutch() || Session->Passing() || Session->Screen() != EKbuScreen::Game || (!Session->Replaying() && Match && Match->Done());
}

FString SKbuUi::PageKey() const
{
	const bool bClub = Session->Screen() == EKbuScreen::Franchise && !bHelp;
	const auto Run_ = Session->Franchise();
	const bool bInner = bClub && ((Run_ && Run_->Advancing()) || (Tab == ETab::Lineup && EditSlot >= 0) || (Tab == ETab::Market && TradeSide >= 0) || (Tab == ETab::Records && RoomPerson >= 0));
	const int32 Part = bHelp || (bClub && Tab == ETab::Options) ? SetKind : bClub && Tab == ETab::Market ? MarketKind + (MarketKind == 0 ? TradeStep * 10 + (OfferId > 0 ? 100 : 0) : 0) : bClub && Tab == ETab::Honors ? HonorKind : bClub && Tab == ETab::Records ? RecordsKind : Session->Introducing() ? 10 + IntroPage : Session->AtClutch() ? 20 + ClutchPage + Session->ClutchCount() * 100 : Session->Passing() ? 30 + ClutchPage : bMatchMenu ? 40 : 0;
	const int32 Diamond = Session->Screen() == EKbuScreen::DiamondClub && !bHelp ? 1 + ClubPage * 10 + (ClubEdit >= 0 ? 5 : 0) + ClubView * 100 + (ClubBuying.IsEmpty() ? 0 : 1000) : 0; // 다이아몬드 클럽의 쪽
	return FString::Printf(TEXT("%d-%d-%d-%d-%d-%d"), static_cast<int32>(Session->Screen()), bClub ? static_cast<int32>(Tab) : 0, bHelp ? 1 : 0, bInner ? 1 : 0, Part, Diamond);
}

// 화면을 새로 만들기 전에 고르고 있던 것과 목록 위치를 적어 둔다
void SKbuUi::Remember()
{
	KeepLists(Body.ToSharedRef(), Scrolls);
	const auto Was = KbuCursor.Pin();
	const auto Pick = Was ? Was->GetMetaData<FKbuPick>() : nullptr;
	if (Pick && !BuiltKey.IsEmpty())
	{
		const FGeometry& Geo = Was->GetTickSpaceGeometry();
		Places.Add(BuiltKey, {Pick->Name, FVector2D(Geo.LocalToAbsolute(Geo.GetLocalSize() * 0.5))});
	}
	KbuCursor.Reset();
}

// 새로 만든 화면에서 고르고 있던 것을 다시 찾는다. 처음 연 화면이면 첫 항목
void SKbuUi::Settle(const FGeometry& Geometry)
{
	BuiltKey = PageKey();
	if (!MenuOpen())
	{
		return;
	}
	TArray<FKbuSpot> Spots;
	TArray<TPair<TSharedRef<SScrollBox>, FSlateRect>> Lists;
	Collect(Body.ToSharedRef(), Geometry, Geometry.GetLayoutBoundingRect(), nullptr, Spots, Lists);
	const FKbuSpot* Best = nullptr;
	if (bAnew)
	{
		Places.Remove(BuiltKey);
		PeekOf.Reset();
		bAnew = false;
	}
	if (const FPlace* Place = Places.Find(BuiltKey))
	{
		const bool bSame = Spots.ContainsByPredicate([Place](const FKbuSpot& S) { return S.Pick->Name == Place->Name; });
		const bool bRows = Spots.ContainsByPredicate([](const FKbuSpot& S) { return static_cast<bool>(S.Pick->Look); });
		double Near = 1.0e18;
		for (const FKbuSpot& S : Spots)
		{
			if (!bSame && bRows && !S.Pick->Look)
			{
				continue;
			}
			const double Far = FVector2D::Distance(S.Center(), Place->At) + (S.Pick->Name == Place->Name ? 0.0 : 1.0e6);
			if (Far < Near)
			{
				Near = Far;
				Best = &S;
			}
		}
	}
	else
	{
		Best = Spots.FindByPredicate([](const FKbuSpot& S) { return S.Pick->bStart; });
		Best = Best ? Best : Spots.FindByPredicate([Was = PeekOf.Pin()](const FKbuSpot& S) { return Was && S.Widget == Was; });
		Best = Best ? Best : Spots.FindByPredicate([](const FKbuSpot& S) { return !S.Pick->bSide; });
		Best = Best ? Best : Spots.FindByPredicate([](const FKbuSpot& S) { return S.Pick->bNow; });
	}
	if (Best)
	{
		KbuCursor = Best->Widget;
		if (Best->List && Best->Pick->Top >= 0.0f)
		{
			Bring(*Best);
		}
		else if (!Best->Shown() && Best->List)
		{
			Best->List->ScrollDescendantIntoView(Best->Widget, false, EDescendantScrollDestination::Center);
		}
	}
}

void SKbuUi::Pad(EKbuPad Key, bool bGamepad)
{
	bPad = bGamepad;
	if (!MenuOpen())
	{
		return;
	}
	bKbuMouse = false;
	if ((Key == EKbuPad::Prev2 || Key == EKbuPad::Next2) && (bHelp || Session->Screen() != EKbuScreen::DiamondClub)) // 방아쇠는 클럽 큰 메뉴에만
	{
		return;
	}
	if (InMatchMenu() && Key >= EKbuPad::Back)
	{
		if (Key == EKbuPad::Back || Key == EKbuPad::Menu)
		{
			ShowMenu(false);
			return;
		}
		if (Key == EKbuPad::X || Key == EKbuPad::Y || Key == EKbuPad::Prev || Key == EKbuPad::Next)
		{
			return;
		}
	}
	if ((Session->AtClutch() || Session->Passing()) && !bHelp)
	{
		const bool bAsk = Session->AtClutch();
		if (Key == EKbuPad::Back)
		{
			if (ClutchPage > 0)
			{
				TurnClutch(0);
			}
			else if (!bAsk)
			{
				Session->WatchOn(true);
			}
			return;
		}
		if (Key == EKbuPad::Menu)
		{
			TurnClutch(ClutchPage == 3 ? 0 : 3);
			return;
		}
		if (bAsk && ClutchPage == 0 && (Key == EKbuPad::Y || (Key == EKbuPad::X && CanSwap())))
		{
			TurnClutch(Key == EKbuPad::X ? 1 : 2);
			return;
		}
		if (!bAsk && ClutchPage == 0 && Key == EKbuPad::Ok)
		{
			Session->Hurry();
			return;
		}
		if (Key == EKbuPad::X || Key == EKbuPad::Y || Key == EKbuPad::Prev || Key == EKbuPad::Next)
		{
			return;
		}
	}
	if (Session->Introducing() && !bHelp)
	{
		switch (Key)
		{
		case EKbuPad::Ok:
		case EKbuPad::Right:
		case EKbuPad::Next: TurnIntro(1); return;
		case EKbuPad::Left:
		case EKbuPad::Prev: TurnIntro(-1); return;
		case EKbuPad::Back: Session->EndIntro(); return;
		default: return;
		}
	}
	switch (Key)
	{
	case EKbuPad::Ok:
		if (const auto W = KbuCursor.Pin())
		{
			if (const auto Pick = W->GetMetaData<FKbuPick>(); Pick && Pick->Run)
			{
				const TFunction<void()> Run = Pick->Run;
				Run();
			}
		}
		return;
	case EKbuPad::Back: Back(); return;
	case EKbuPad::Up:
	case EKbuPad::Down:
	case EKbuPad::Left:
	case EKbuPad::Right:
		if (const auto W = KbuCursor.Pin(); W && Key >= EKbuPad::Left)
		{
			if (const auto Pick = W->GetMetaData<FKbuPick>(); Pick && Pick->bRow && Pick->Turn)
			{
				const TFunction<void(int32)> Turn = Pick->Turn;
				Turn(Key == EKbuPad::Right ? 1 : -1);
				return;
			}
		}
		Move(Key);
		return;
	case EKbuPad::RollUp:
	case EKbuPad::RollDown: Roll(Key == EKbuPad::RollDown ? 120.0f : -120.0f); return;
	default: break;
	}
	if (Session->Screen() == EKbuScreen::Franchise && Session->Franchise() && !bHelp && !Session->Franchise()->Advancing() && Tab == ETab::Market && Key != EKbuPad::Menu && !World().AiHandles(Session->Franchise()->Team(), 1))
	{
		const int32 Turn = Key == EKbuPad::Next ? 1 : Key == EKbuPad::Prev ? -1 : 0;
		if (Turn != 0 && (MarketKind == 1 || (MarketKind == 0 && TradeSide >= 0)))
		{
			PosFilter = (PosFilter + Turn + 6) % 6;
			bAnew = true;
			Session->Touch();
			return;
		}
		if (MarketKind == 0)
		{
			if (TradeSide < 0 && TradeStep == 0 && OfferId == 0)
			{
				if (Turn != 0)
				{
					TurnPartner(Partner + Turn);
				}
				else if (Key == EKbuPad::X && !Give.empty() && !Get.empty() && CanTrade())
				{
					TradeStep = 1;
					Session->Touch();
				}
				else if (Key == EKbuPad::Y)
				{
					Give.clear();
					Get.clear();
					Session->Touch();
				}
			}
			return;
		}
		if (MarketKind == 1 && (Key == EKbuPad::X || Key == EKbuPad::Y) && !bJumped)
		{
			if (Key == EKbuPad::X)
			{
				ToggleWatch(Looked);
			}
			else
			{
				FreeSort = 1 - FreeSort;
				bAnew = true;
				Session->Touch();
			}
			return;
		}
	}
	if (Key == EKbuPad::X) // 좌우로 바꾸는 칸에서는 앞의 값으로
	{
		const auto W = KbuCursor.Pin();
		if (const auto Pick = W ? W->GetMetaData<FKbuPick>() : nullptr; Pick && Pick->Turn)
		{
			const TFunction<void(int32)> Turn = Pick->Turn;
			Turn(-1);
			return;
		}
	}
	if (!bHelp && Session->Screen() == EKbuScreen::DiamondClub && ClubPad(Key))
	{
		return;
	}
	const auto F = Session->Franchise();
	if ((Key == EKbuPad::Prev || Key == EKbuPad::Next) && (bHelp || (Session->Screen() == EKbuScreen::Franchise && F && Tab == ETab::Options))) // 설정의 분류
	{
		const int32 N = bHelp ? 3 : 4;
		SetKind = (SetKind + (Key == EKbuPad::Next ? 1 : N - 1)) % N;
		Session->Touch();
		return;
	}
	if (bHelp || Session->Screen() != EKbuScreen::Franchise || !F || F->Advancing())
	{
		return;
	}
	const bool bHome = Tab == ETab::Home;
	if (Key == EKbuPad::Menu)
	{
		Open(Tab == ETab::Ready ? ETab::Modes : ETab::Options);
	}
	else if (Key == EKbuPad::X && Tab == ETab::Modes)
	{
		StartNext();
	}
	else if (Key == EKbuPad::X && bHome)
	{
		Session->Advance(EKbuAdvance::Day);
	}
	else if (Key == EKbuPad::Y && bHome)
	{
		Open(ETab::Desk);
	}
	else if (Key == EKbuPad::Prev || Key == EKbuPad::Next)
	{
		const int32 Turn = Key == EKbuPad::Next ? 1 : -1;
		if (bHome)
		{
			HomeSide = (HomeSide + Turn + 3) % 3;
			Session->Touch();
			return;
		}
		const TArray<TPair<ETab, FString>> Pages = GroupPages(GroupOf(Tab));
		const int32 At = Pages.IndexOfByPredicate([this](const auto& P) { return P.Key == Tab; });
		Open(Pages[(At + Turn + Pages.Num()) % Pages.Num()].Key);
	}
}

void SKbuUi::Open(ETab To)
{
	if (Tab != To)
	{
		Session->Message.Reset();
		SeenStatus = Session->Franchise() ? Session->Franchise()->Status() : FString();
	}
	Tab = To;
	Session->Touch();
}

void SKbuUi::Back()
{
	if (bHelp)
	{
		ShowHelp(false);
		return;
	}
	if (Session->Screen() == EKbuScreen::DiamondClub && ClubBack())
	{
		return;
	}
	switch (Session->Screen())
	{
	case EKbuScreen::NewFranchise:
	case EKbuScreen::Friendly:
	case EKbuScreen::Practice:
	case EKbuScreen::DiamondClub:
		Session->Message.Reset();
		Session->Go(EKbuScreen::Title);
		return;
	case EKbuScreen::Franchise:
		if (Session->Franchise() && !Session->Franchise()->Advancing() && Tab != ETab::Home)
		{
			if (CloseInner())
			{
				Session->Touch();
				return;
			}
			Session->Message.Reset();
			Open((Tab == ETab::Player || Tab == ETab::Compare) ? CameFrom : Tab == ETab::Modes ? ETab::Ready : ETab::Home);
		}
		return;
	default: return;
	}
}

// 화면 안에서 한 겹 열어 둔 것을 닫는다
bool SKbuUi::CloseInner()
{
	if (bJumped)
	{
		bJumped = false;
		if (const FString* Last = Peeked.Find(BuiltKey))
		{
			Jump(*Last);
			bJumped = false;
			return true;
		}
	}
	if (Tab == ETab::Player && bAskRelease)
	{
		bAskRelease = false;
		return true;
	}
	if (Tab == ETab::Lineup && EditSlot >= 0)
	{
		EditSlot = -1;
		return true;
	}
	if (Tab == ETab::Market && TradeSide >= 0)
	{
		TradeSide = -1;
		return true;
	}
	if (Tab == ETab::Market && MarketKind == 0 && (TradeStep > 0 || OfferId > 0))
	{
		OfferId = TradeStep == 1 ? OfferId : 0;
		TradeStep = 0;
		return true;
	}
	if (Tab == ETab::Records && RoomPerson >= 0)
	{
		RoomPerson = -1;
		return true;
	}
	return false;
}

// 이름으로 찾아 고른다. 목록의 줄에서 옆의 단추로 건너갈 때 쓴다
void SKbuUi::Jump(const FString& Name)
{
	const FGeometry& Geometry = Body->GetTickSpaceGeometry();
	TArray<FKbuSpot> Spots;
	TArray<TPair<TSharedRef<SScrollBox>, FSlateRect>> Lists;
	Collect(Body.ToSharedRef(), Geometry, Geometry.GetLayoutBoundingRect(), nullptr, Spots, Lists);
	if (const FKbuSpot* To = Spots.FindByPredicate([&Name](const FKbuSpot& S) { return S.Pick->Name == Name; }))
	{
		KbuCursor = To->Widget;
		bJumped = true;
	}
}

// 누른 쪽으로 가장 가까운 것을 고른다. 목록 안에서는 화면 밖의 줄로도 이어 가고 그만큼 목록을 민다
void SKbuUi::Move(EKbuPad Way)
{
	const FGeometry& Geometry = Body->GetTickSpaceGeometry();
	TArray<FKbuSpot> Spots;
	TArray<TPair<TSharedRef<SScrollBox>, FSlateRect>> Lists;
	Collect(Body.ToSharedRef(), Geometry, Geometry.GetLayoutBoundingRect(), nullptr, Spots, Lists);
	const auto Was = KbuCursor.Pin();
	const FKbuSpot* Now = Spots.FindByPredicate([&Was](const FKbuSpot& S) { return S.Widget == Was; });
	if (!Now)
	{
		Settle(Geometry);
		KbuCursor = KbuCursor.IsValid() || Spots.IsEmpty() ? KbuCursor : TWeakPtr<SWidget>(Spots[0].Widget); // 고를 줄이 없는 화면
		return;
	}
	const bool bTall = Way == EKbuPad::Up || Way == EKbuPad::Down;
	const bool bPlus = Way == EKbuPad::Down || Way == EKbuPad::Right;
	auto Inside = [](const FSlateRect& Big, const FSlateRect& Small) { return Big.Left <= Small.Left + 1 && Big.Right >= Small.Right - 1 && Big.Top <= Small.Top + 1 && Big.Bottom >= Small.Bottom - 1; };
	const FSlateRect& C = Now->Box;
	const FKbuSpot* Best = nullptr;
	double Least = 1.0e18;
	for (const FKbuSpot& S : Spots)
	{
		if (&S == Now || (S.List != Now->List && !S.Shown()))
		{
			continue;
		}
		const FSlateRect& B = S.Box;
		double Ahead = bTall ? (bPlus ? B.Top - C.Bottom : C.Top - B.Bottom) : (bPlus ? B.Left - C.Right : C.Left - B.Right);
		double Aside = bTall ? FMath::Max3(B.Left - C.Right, C.Left - B.Right, 0.0f) : FMath::Max3(B.Top - C.Bottom, C.Top - B.Bottom, 0.0f);
		const FVector2D Gap = S.Center() - Now->Center();
		if (Inside(C, B) || Inside(B, C)) // 줄과 그 줄 끝의 단추: 오른쪽으로 들어가고 왼쪽으로 나온다
		{
			if (bTall || Inside(C, B) != bPlus)
			{
				continue;
			}
			Ahead = Aside = 0.0;
		}
		if (Ahead < -6.0)
		{
			continue;
		}
		const double Cost = FMath::Max(Ahead, 0.0) + Aside * 2.5 + FMath::Abs(bTall ? Gap.X : Gap.Y) * 0.15;
		if (Cost < Least)
		{
			Least = Cost;
			Best = &S;
		}
	}
	if (!Best)
	{
		if (bTall)
		{
			Roll(bPlus ? 120.0f : -120.0f); // 고를 것이 더 없으면 글을 민다
		}
		return;
	}
	KbuCursor = Best->Widget;
	if (Best->List)
	{
		Bring(*Best);
	}
}

// 고른 것이 든 목록, 아니면 가장 큰 목록을 민다
void SKbuUi::Roll(float By)
{
	const FGeometry& Geometry = Body->GetTickSpaceGeometry();
	TArray<FKbuSpot> Spots;
	TArray<TPair<TSharedRef<SScrollBox>, FSlateRect>> Lists;
	Collect(Body.ToSharedRef(), Geometry, Geometry.GetLayoutBoundingRect(), nullptr, Spots, Lists);
	const auto Was = KbuCursor.Pin();
	const FKbuSpot* Now = Spots.FindByPredicate([&Was](const FKbuSpot& S) { return S.Widget == Was; });
	TSharedPtr<SScrollBox> Into = Now && Now->List && Now->List->GetScrollOffsetOfEnd() > 1.0f ? Now->List : nullptr;
	float Most = 0.0f;
	for (const auto& [List, Box] : Lists)
	{
		const float Area = Box.GetSize().X * Box.GetSize().Y;
		if (!(Now && Now->List && Into == Now->List) && Area > Most && List->GetScrollOffsetOfEnd() > 1.0f)
		{
			Most = Area;
			Into = List;
		}
	}
	if (Into)
	{
		Into->SetScrollOffset(FMath::Clamp(Into->GetScrollOffset() + By, 0.0f, Into->GetScrollOffsetOfEnd()));
	}
}

FString SKbuUi::Glyph(EKbuPad Key) const
{
	static const TCHAR* Names[4][9] = {
		{TEXT("A"), TEXT("B"), TEXT("X"), TEXT("Y"), TEXT("LB"), TEXT("RB"), TEXT("≡"), TEXT("LT"), TEXT("RT")},
		{TEXT("×"), TEXT("○"), TEXT("□"), TEXT("△"), TEXT("L1"), TEXT("R1"), TEXT("≡"), TEXT("L2"), TEXT("R2")},
		{TEXT("A"), TEXT("B"), TEXT("Y"), TEXT("X"), TEXT("L"), TEXT("R"), TEXT("+"), TEXT("ZL"), TEXT("ZR")},
		{TEXT("Enter"), TEXT("Esc"), TEXT("X"), TEXT("Y"), TEXT("Q"), TEXT("E"), TEXT("Tab"), TEXT("1"), TEXT("3")}};
	const int32 Kind = Session->PadLook > 0 ? Session->PadLook - 1 : bPad ? 0 : 3;
	return Names[FMath::Clamp(Kind, 0, 3)][FMath::Clamp(static_cast<int32>(Key) - static_cast<int32>(EKbuPad::Ok), 0, 8)];
}

// 단추 그림 하나. 얼굴 단추는 동그라미, 어깨 단추와 자판은 네모
TSharedRef<SWidget> SKbuUi::Cap(EKbuPad Key, bool bLight) const
{
	return SNew(SBox).HeightOverride(34).MinDesiredWidth_Lambda([this, Key] { return FOptionalSize(Glyph(Key).Len() > 1 ? 48.0f : 34.0f); })
		[SNew(SBorder).BorderImage_Lambda([this, Key] { return Key <= EKbuPad::Y && Glyph(Key).Len() == 1 && (Session->PadLook > 0 ? Session->PadLook < 4 : bPad) ? Ring() : White(); })
			.BorderBackgroundColor(bLight ? FLinearColor::White : Hex(KbuNavy)).HAlign(HAlign_Center).VAlign(VAlign_Center).Padding(FMargin(8, 0))
				[SNew(STextBlock).Text_Lambda([this, Key] { return FText::FromString(Glyph(Key)); }).Font(Font(13, true)).ColorAndOpacity(bLight ? Hex(KbuNavy) : FLinearColor::White)]];
}

// 화면 아래의 단추 안내. 마우스로 눌러도 된다
TSharedRef<SWidget> SKbuUi::Hints(const TArray<TPair<EKbuPad, FString>>& Left, const TArray<TPair<EKbuPad, FString>>& Right, float Side_, const FString& Middle, bool bLight)
{
	if (Middle != NoticeSaid)
	{
		NoticeSaid = Middle;
		NoticeAt = FPlatformTime::Seconds();
	}
	TSharedRef<SHorizontalBox> Line = SNew(SHorizontalBox);
	auto Add = [this, &Line, bLight](const TArray<TPair<EKbuPad, FString>>& List, bool bRight)
	{
		for (const auto& [Key, Label] : List)
		{
			const TSharedRef<SButton> Button = Click([this, K = Key] { Pad(K, bPad); bKbuMouse = true; });
			TSharedRef<SHorizontalBox> Inside = SNew(SHorizontalBox);
			if (Key == EKbuPad::Next || Key == EKbuPad::Next2) // LB RB 를 나란히
			{
				Inside->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(0, 0, 8, 0)[Cap(Key == EKbuPad::Next ? EKbuPad::Prev : EKbuPad::Prev2, bLight)];
			}
			Inside->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(0, 0, 11, 0)[Cap(Key, bLight)];
			Inside->AddSlot().AutoWidth().VAlign(VAlign_Center)[Text(Label, 16, bLight ? FLinearColor::White : Hex(KbuNavy), bLight)];
			Button->SetContent(Inside);
			Line->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(bRight ? 40 : 0, 0, bRight ? 0 : 40, 0)[Button];
		}
	};
	Add(Left, false);
	Line->AddSlot().FillWidth(1.0f).HAlign(HAlign_Center).VAlign(VAlign_Center)[SNew(SBox).Visibility_Lambda([this] { return FPlatformTime::Seconds() - NoticeAt < 5.0 ? EVisibility::HitTestInvisible : EVisibility::Hidden; })[Cut(Middle, 16, bLight ? FLinearColor::White : KbuInk, true)]];
	Add(Right, true);
	return SNew(SBox).HeightOverride(77)[SNew(SBorder).BorderImage(White()).BorderBackgroundColor(Hex(0xF0F3F6, bLight ? 0.0f : 0.96f)).VAlign(VAlign_Center).Padding(FMargin(Side_, 0))[Line]];
}

// 안쪽 화면의 바탕: 배경 그림, 목록 뒤의 밝은 막(Pane 이 0 이면 전체), 내용, 단추 안내
TSharedRef<SWidget> SKbuUi::Full(TSharedRef<SWidget> Inside, const TArray<TPair<EKbuPad, FString>>& More, TSharedRef<SWidget> Top)
{
	const bool bNight = bDark;
	bDark = false;
	const float Wide = Pane;
	const FString Back_ = Art.IsEmpty() ? FString(TEXT("desk.jpg")) : Art;
	const float Haze = Mist;
	Pane = 0.0f;
	Mist = 0.88f;
	Art.Reset();
	TArray<TPair<EKbuPad, FString>> Left = {{EKbuPad::Ok, TEXT("선택")}};
	Left.Append(LeftMore);
	Left.Add({EKbuPad::Back, TEXT("뒤로")});
	LeftMore.Reset();
	if (const TSharedPtr<SWidget> Band_ = ClubTop) // 다이아몬드 클럽: 위 띠, 밝은 그라데이션 배경, 단추 안내는 모두 왼쪽
	{
		ClubTop.Reset();
		const FString Foot = ClubFoot;
		ClubFoot.Reset();
		bClubFlat = false;
		const FLinearColor Solid = ClubSolid;
		ClubSolid = FLinearColor::Transparent;
		const bool bSolid = Solid.A > 0.0f;
		const bool bSolidDark = bSolid && Solid.GetLuminance() < 0.3f; // 어두운 단색이면 단추 안내를 흰 글자로
		for (const TPair<EKbuPad, FString>& M : More) // 선택·뒤로는 이름만 바꾼다
		{
			TPair<EKbuPad, FString>* Same = Left.FindByPredicate([&M](const TPair<EKbuPad, FString>& L) { return L.Key == M.Key; });
			if (Same)
			{
				Same->Value = M.Value;
			}
			else
			{
				Left.Add(M);
			}
		}
		const bool bCover = Top != SNullWidget::NullWidget; // 덮는 창이 있으면 뒤 화면은 고르지 않는다
		const TSharedRef<SBox> Behind = SNew(SBox);
		if (bCover)
		{
			Behind->AddMetadata(MakeShared<FKbuBlock>());
		}
		Behind->SetContent(SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight().Padding(86, 10, 86, 0)[Band_.ToSharedRef()]
			+ SVerticalBox::Slot().FillHeight(1.0f).Padding(86, 40, 86, 22)[Inside]);
		return SNew(SOverlay)
			// 배경은 사진 대신 밝은 그라데이션 그림 (옅은 사선·마름모 무늬, tools/logo/make_club_art.py). ClubSolid 를 주면 그 단색
			+ SOverlay::Slot()[bSolid ? StaticCastSharedRef<SWidget>(SNew(SImage).Image(White()).ColorAndOpacity(Solid)) : StaticCastSharedRef<SWidget>(SNew(SScaleBox).Stretch(EStretch::ScaleToFill)[SNew(SImage).Image(Picture(TEXT("club/bg_light.png")))])]
			+ SOverlay::Slot()[SNew(SVerticalBox)
				+ SVerticalBox::Slot().FillHeight(1.0f)[Behind]
				+ SVerticalBox::Slot().AutoHeight()[SNew(SOverlay)
					+ SOverlay::Slot()[Hints(Left, {}, 86, Notice(), bSolidDark)]
					// 가운데 알림이 떠 있는 동안은 오른쪽 글을 숨겨 겹치지 않게
					+ SOverlay::Slot().HAlign(HAlign_Right).VAlign(VAlign_Center).Padding(0, 0, 86, 0)[SNew(SBox).Visibility_Lambda([this, bSaid = !Notice().IsEmpty()] { return bSaid && FPlatformTime::Seconds() - NoticeAt < 5.0 ? EVisibility::Hidden : EVisibility::HitTestInvisible; })[Text(Foot, 19, bSolidDark ? Hex(0x9AA6B4) : Hex(0x3A4656), true)]]]]
			+ SOverlay::Slot()[Top];
	}
	// 구장 사진 대신 클럽과 같은 밝은 그라데이션 바탕 (2026-12-23 사용자 결정, 더쇼식). 작전판·라커처럼 그림이 내용인 화면은 따로 그린다
	(void)Back_;
	(void)Haze;
	const TSharedRef<SWidget> Veil = SNew(SImage).Image(White()).ColorAndOpacity(bNight ? Hex(0x0C1522, 0.96f) : Hex(0xFFFFFF, Wide > 0.0f ? 0.55f : 0.0f));
	return SNew(SOverlay)
		+ SOverlay::Slot()[SNew(SScaleBox).Stretch(EStretch::ScaleToFill)[SNew(SImage).Image(Picture(TEXT("club/bg_light.png")))]]
		+ SOverlay::Slot().HAlign(Wide > 0.0f ? HAlign_Left : HAlign_Fill)[Wide > 0.0f ? StaticCastSharedRef<SWidget>(SNew(SBox).WidthOverride(Wide)[Veil]) : Veil]
		+ SOverlay::Slot()[SNew(SVerticalBox)
			+ SVerticalBox::Slot().FillHeight(1.0f).Padding(64, 30, 64, 14)[Inside]
			+ SVerticalBox::Slot().AutoHeight()[Hints(Left, More, 64, Notice())]]
		+ SOverlay::Slot()[Top];
}

// 화면 아래 가운데에 보여 주는 마지막 결과. 파일 자리 같은 긴 주소는 뺀다
FString SKbuUi::Notice() const
{
	const auto F = Session->Franchise();
	FString Out = !Session->Message.IsEmpty() || !F ? Session->Message : F->Status() != SeenStatus ? F->Status() : FString();
	if (const int32 At = Out.Find(TEXT(":/")); At > 0)
	{
		int32 Colon = INDEX_NONE;
		Out.Left(At).FindLastChar(TEXT(':'), Colon);
		Out = Colon > 0 ? Out.Left(Colon) : Out.Left(FMath::Max(At - 1, 0));
	}
	return Out;
}

void SKbuUi::ShowHelp(bool bOn)
{
	bHelp = bOn;
	Session->Hold(bOn || bMatchMenu || (Session->Passing() && ClutchPage == 3));
	Session->Touch();
}

bool SKbuUi::CanOpenMenu() const
{
	return Session->Screen() == EKbuScreen::Game && Session->Match() && !Session->Replaying() && !MenuOpen();
}

void SKbuUi::ShowMenu(bool bOn)
{
	if (const auto Hands = Session->Input(); bOn && Hands && Hands->InMenu())
	{
		Hands->Press(EKbuButton::Menu); // 열어 둔 작전 창은 닫는다
	}
	bMatchMenu = bOn;
	Session->Hold(bOn);
	Session->Touch();
}

FString SKbuUi::TeamName(TeamId T) const
{
	const auto Data = Session->Data();
	return T.IsValid() && Data && T.value < Data->Pack.teams.size() ? KbuToFString(Data->Pack.GetTeam(T).nameKo) : TEXT("-");
}

FLinearColor SKbuUi::TeamColor(TeamId T) const
{
	const auto Data = Session->Data();
	const auto* Kit = Data && T.IsValid() && T.value < Data->Pack.teams.size() ? Data->Pack.appearance.FindKit(Data->Pack.GetTeam(T).sourceId) : nullptr;
	const uint32 C = Kit ? Kit->primary : 0x1F3A5F;
	return FLinearColor(FColor((C >> 16) & 0xFF, (C >> 8) & 0xFF, C & 0xFF));
}

// 로고 파일(81x59)은 처음 쓸 때 한 번 읽는다. 작게 그릴 것은 미리 줄여 두어야 글자가 뭉개지지 않는다
const FSlateBrush* SKbuUi::Logo(TeamId T, float Height) const
{
	// 큰 그림을 한 번에 작게 줄이면 거칠어지므로 크기별로 미리 줄여 두고, 그릴 높이보다 한 단계 큰 것을 쓴다
	constexpr int32 Talls[] = {30, 60, 120, 240, 472};
	struct FPair
	{
		FSlateBrush Sizes[UE_ARRAY_COUNT(Talls)];
		int32 Num = 0;
	};
	static TMap<FString, TUniquePtr<FPair>> Cache;
	const auto Data = Session->Data();
	if (!Data || !T.IsValid() || T.value >= Data->Pack.teams.size())
	{
		return nullptr;
	}
	const auto Playing = Session->Match(); // 다이아몬드 클럽 경기는 빌린 구단 칸의 로고 id 를 바꿔 둔다
	const auto& Teams = Playing && T.value < Playing->Pack().teams.size() ? Playing->Pack() : Data->Pack;
	const auto& Unit = Teams.GetTeam(T);
	const FString Id = KbuToFString((Unit.parent.IsValid() ? Teams.GetTeam(Unit.parent) : Unit).sourceId).Replace(TEXT("kbo:"), TEXT(""));
	TUniquePtr<FPair>& Kept = Cache.FindOrAdd(Id);
	if (!Kept)
	{
		Kept = MakeUnique<FPair>();
		const FString Pack = FKbuCoreData::FindPackDirectory();
		for (const TCHAR* Up : {TEXT("../../logos/hd"), TEXT("../logos/hd"), TEXT("../../logos"), TEXT("../logos")}) // 선명한 것 먼저. 개발: 저장소 data/logos, 패키지: KbuData/logos
		{
			const FString File = FPaths::ConvertRelativePathToFull(Pack / Up / Id + TEXT(".png"));
			FImage Whole;
			if (!FPaths::FileExists(File) || !FImageUtils::LoadImage(*File, Whole))
			{
				continue;
			}
			Whole.ChangeFormat(ERawImageFormat::BGRA8, EGammaSpace::sRGB);
			auto Fill = [](const FImage& From, FSlateBrush& To)
			{
				if (UTexture2D* Made = FImageUtils::CreateTexture2DFromImage(From))
				{
					Made->AddToRoot();
					To.SetResourceObject(Made);
					To.ImageSize = FVector2D(From.SizeX, From.SizeY);
					To.DrawAs = ESlateBrushDrawType::Image;
					return true;
				}
				return false;
			};
			for (const int32 Tall : Talls)
			{
				const bool bLast = Tall >= Whole.SizeY;
				FImage Less;
				if (!bLast)
				{
					Whole.ResizeTo(Less, FMath::RoundToInt(static_cast<float>(Whole.SizeX) * Tall / Whole.SizeY), Tall, ERawImageFormat::BGRA8, EGammaSpace::sRGB);
				}
				if (!Fill(bLast ? Whole : Less, Kept->Sizes[Kept->Num]))
				{
					break;
				}
				++Kept->Num;
				if (bLast)
				{
					break;
				}
			}
			break;
		}
	}
	for (int32 I = 0; I < Kept->Num; ++I)
	{
		if (Kept->Sizes[I].ImageSize.Y >= Height || I + 1 == Kept->Num)
		{
			return &Kept->Sizes[I];
		}
	}
	return nullptr;
}

TSharedRef<SWidget> SKbuUi::Badge(TeamId T, float Height) const
{
	const FSlateBrush* Brush = Logo(T, Height * 1.25f); // 화면 배율 몫으로 조금 크게
	if (!Brush)
	{
		return SNew(SBox);
	}
	return SNew(SBox).WidthOverride(Height * 81.0f / 59.0f).HeightOverride(Height)[SNew(SImage).Image(Brush)];
}

TeamId SKbuUi::TeamByName(const FString& Name) const
{
	const auto Data = Session->Data();
	if (NameTeams.IsEmpty() && Data)
	{
		for (std::size_t I = 0; I < Data->Pack.teams.size(); ++I)
		{
			const TeamId T(static_cast<uint32>(I));
			NameTeams.Add(KbuToFString(Data->Pack.teams[I].nameKo), T);
			NameTeams.Add(KbuToFString(Data->Pack.teams[I].shortName), T);
		}
	}
	const TeamId* Found = Name.IsEmpty() ? nullptr : NameTeams.Find(Name);
	return Found ? *Found : TeamId();
}

FString SKbuUi::PlayerName(PlayerId Id) const
{
	const auto Match = Session->Match();
	const auto& Pack = Match ? Match->Pack() : World().Pack();
	return Id.IsValid() ? KbuToFString(Pack.GetPlayer(Id).nameKo) : TEXT("-");
}

void SKbuUi::Say(const FString& Result)
{
	// 규칙 이름(roster.contractedMax: 등)은 떼고 설명만 보여 준다
	int32 At = 0;
	while (At < Result.Len() && (FChar::IsAlnum(Result[At]) || Result[At] == TEXT('.') || Result[At] == TEXT('_')) && Result[At] < 128)
	{
		++At;
	}
	Session->Message = At > 0 && Result.Mid(At, 2) == TEXT(": ") ? Result.Mid(At + 2) : Result.Replace(TEXT("수락·실행 — "), TEXT("트레이드가 이루어졌습니다. "));
	bLineupLoaded = false;
	Session->Touch();
}

void SKbuUi::OpenPlayer(PlayerId Id)
{
	Selected = Id;
	DuelPick = -1;
	bAskRelease = false;
	Tab = ETab::Player;
	Session->Touch();
}

TSharedRef<SWidget> SKbuUi::Build()
{
	if (bHelp)
	{
		return Help();
	}
	switch (Session->Screen())
	{
	case EKbuScreen::NewFranchise: return NewFranchise();
	case EKbuScreen::Friendly: return Friendly();
	case EKbuScreen::Practice: return PracticeRoom();
	case EKbuScreen::Franchise: return Franchise();
	case EKbuScreen::DiamondClub: return ClubScreen();
	case EKbuScreen::Game: return Session->Introducing() ? Intro() : Session->AtClutch() ? Clutch() : Session->Passing() ? PassBy() : bMatchMenu ? MatchMenu() : Session->Replaying() ? ClipBar() : bBuiltResult ? GameResult() : Game();
	default: return Title();
	}
}

// ---------------------------------------------------------------- 공통 조각

TSharedRef<SWidget> SKbuUi::Listed(const TArray<TSharedRef<SWidget>>& Rows, const FString& Key, int32 Focus, TSharedPtr<SWidget> Head, float Step)
{
	const TSharedRef<SScrollBar> Bar = SNew(SScrollBar).Thickness(FVector2D(7, 7)).Padding(0);
	TSharedRef<SScrollBox> List = SNew(SScrollBox).Style(&Flat()).ExternalScrollbar(Bar).OnUserScrolled_Lambda([this, Key](float Offset) { if (!Key.IsEmpty()) { Scrolls.Add(Key, Offset); } });
	if (!Key.IsEmpty())
	{
		const auto Mark = MakeShared<FKbuListKey>();
		Mark->Key = Key;
		Mark->Step = Step;
		List->AddMetadata(Mark);
	}
	for (const TSharedRef<SWidget>& Row : Rows)
	{
		List->AddSlot().Padding(0, 0, 0, 4)[Row];
	}
	if (Rows.IsValidIndex(Focus))
	{
		List->ScrollDescendantIntoView(Rows[Focus], false, EDescendantScrollDestination::Center);
	}
	else if (const float* Kept = Scrolls.Find(Key))
	{
		List->SetScrollOffset(*Kept);
	}
	TSharedRef<SVerticalBox> Box = SNew(SVerticalBox);
	if (Head)
	{
		Box->AddSlot().AutoHeight().Padding(0, 0, 18, 6)[Head.ToSharedRef()];
	}
	Box->AddSlot().FillHeight(1.0f)[SNew(SKbuSteps).Step(Step)[SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().FillWidth(1.0f)[List]
		+ SHorizontalBox::Slot().AutoWidth().Padding(11, 0, 0, 0)[SNew(SBox).WidthOverride(7)[Bar]]]];
	return Box;
}

// 고를 수 있는 줄의 바탕: 고르면 노란색, 우리 구단은 옅은 푸른색, 합계는 회색, 이미 고른 것은 연노란색
TSharedRef<SWidget> SKbuUi::Band(TSharedRef<SWidget> Inside, float Tall, int32 Tone, TFunction<void()> Run, const FString& Name, TFunction<TSharedRef<SWidget>()> Look, bool bStart)
{
	// 옆의 자세한 내용을 고치는 동안에도 어느 줄의 것인지 왼쪽 선으로 남긴다
	const auto Own = MakeShared<TWeakPtr<SWidget>>();
	auto Seen = [this, Own] { const auto W = Own->Pin(); return W && PeekBox && PeekOf.Pin() == W && KbuCursor.Pin() != W; };
	TSharedRef<SBorder> Row = SNew(SBorder).BorderImage(White()).Padding(0)[SNew(SBox).HeightOverride(Tall)[SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().AutoWidth()[SNew(SBox).WidthOverride(6)[SNew(SImage).Image(White()).ColorAndOpacity_Lambda([Seen] { return FSlateColor(Seen() ? Hex(KbuNavy) : FLinearColor::Transparent); })]]
		+ SHorizontalBox::Slot().FillWidth(1.0f)[Inside]]];
	*Own = Row;
	const FLinearColor Back = Tone == 1 ? Hex(0xCFDCE8, 0.97f) : Tone == 2 ? Hex(0xDCE1E6, 0.97f) : Tone == 3 ? Hex(0xFBE9B7, 0.97f) : Hex(0xF8FAFB, 0.92f);
	Row->SetBorderBackgroundColor(Back);
	if (Run || Look)
	{
		Row->SetCursor(EMouseCursor::Hand);
		Row->SetBorderBackgroundColor(TAttribute<FSlateColor>::CreateLambda([Self = TWeakPtr<SWidget>(Row), Back, Seen] { return FSlateColor(Hot(Self) ? Hex(KbuYellow) : Seen() ? Hex(0xD3DAE1, 0.97f) : Back); }));
		Pickable(Row, Run, Name, bStart);
		Row->GetMetaData<FKbuPick>()->Look = MoveTemp(Look);
		Row->SetOnMouseButtonDown(FPointerEventHandler::CreateLambda([Run](const FGeometry&, const FPointerEvent&)
			{
				if (Run)
				{
					Run();
				}
				return FReply::Handled();
			}));
	}
	return Row;
}

// 로고, 이름과 설명, 오른쪽의 큰 숫자로 된 띠 목록
TSharedRef<SWidget> SKbuUi::Bands(const TArray<FBand>& Items, const FString& Key, float Tall, int32 Focus)
{
	Tall += Tall >= 60.0f ? 6.0f : 0.0f;
	TArray<TSharedRef<SWidget>> Rows;
	const bool bLead = Items.ContainsByPredicate([](const FBand& B) { return !B.Lead.IsEmpty(); });
	int32 Longest = 0;
	for (const FBand& B : Items)
	{
		Longest = FMath::Max(Longest, B.Lead.Len());
	}
	const float Step = Tall + 4.0f;
	float Top = 0.0f;
	for (const FBand& B : Items)
	{
		// 노란 줄 위에서는 모든 글을 진하게
		const auto Own = MakeShared<TWeakPtr<SWidget>>();
		auto Say_ = [&Own](const FString& S, int32 Size, const FLinearColor& Color, bool bBold = false)
		{
			return SNew(STextBlock).Text(FText::FromString(S)).Font(Font(Size, bBold)).OverflowPolicy(ETextOverflowPolicy::Ellipsis)
				.ColorAndOpacity_Lambda([Own, Color] { return FSlateColor(Hot(*Own) ? Hex(KbuNavy) : Color); });
		};
		const bool bTall = Tall >= 60.0f;
		const int32 Plus = Tall >= 80.0f ? 2 : 0;
		TSharedRef<SHorizontalBox> Line = SNew(SHorizontalBox);
		if (bLead)
		{
			Line->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(18, 0, 0, 0)[SNew(SBox).WidthOverride(Longest <= 3 ? 50 : Longest <= 6 ? 92 : 124)[Say_(B.Lead, Longest <= 3 ? 21 : 16, KbuDim, true)]];
		}
		if (B.Club.IsValid())
		{
			const float H = bTall ? 42.0f : 32.0f;
			Line->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(18, 0, 0, 0)[SNew(SBox).WidthOverride(H * 81.0f / 59.0f)[Badge(B.Club, H)]];
		}
		TSharedRef<SVerticalBox> Words = SNew(SVerticalBox);
		if (B.Tag.IsEmpty())
		{
			Words->AddSlot().AutoHeight()[Say_(B.Name, bTall ? 19 + Plus : 17, B.NameInk.Get(KbuInk), true)];
		}
		else
		{
			Words->AddSlot().AutoHeight()[SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[Text(B.Name, bTall ? 19 + Plus : 17, B.NameInk.Get(KbuInk), true)]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(12, 2, 0, 0)[SNew(SBorder).BorderImage(White()).BorderBackgroundColor(Hex(KbuNavy)).Padding(FMargin(9, 2))[Text(B.Tag, 13, FLinearColor::White, true)]]];
		}
		if (!B.Sub.IsEmpty() && bTall)
		{
			Words->AddSlot().AutoHeight()[Say_(B.Sub, 15 + Plus, Plus > 0 ? Hex(0x59636E) : KbuDim)];
		}
		Line->AddSlot().FillWidth(1.0f).VAlign(VAlign_Center).Padding(18, 0, 10, 0)[Words];
		if (!B.Sub.IsEmpty() && !bTall)
		{
			Line->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(0, 0, 18, 0)[Say_(B.Sub, 13, KbuDim)];
		}
		if (B.Fill >= 0.0f)
		{
			Line->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(0, 0, 12, 0)[SNew(SBox).WidthOverride(200)[Gauge(B.Fill, Hex(KbuNavy), 8)]];
		}
		if (!B.Guess.IsEmpty())
		{
			Line->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(0, 0, 18, 0)[Say_(B.Guess, 16, B.GuessInk.Get(KbuDim), true)];
			Line->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(0, 0, 18, 0)[SNew(SBox).WidthOverride(76).HAlign(HAlign_Right)[Say_(B.Note, 16, KbuDim)]];
		}
		else if (!B.Note.IsEmpty())
		{
			Line->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(0, 0, 18, 0)[Say_(B.Note, 16 + Plus, Plus > 0 ? Hex(0x59636E) : KbuDim)];
		}
		if (!B.Num.IsEmpty())
		{
			Line->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(0, 0, 24, 0)[SNew(SBox).MinDesiredWidth(64).HAlign(HAlign_Right)[Say_(B.Num, B.Num.Len() > 7 ? 19 : bTall ? 26 : 22, B.Ink.Get(KbuInk), true)]];
		}
		if (!B.Button.IsEmpty())
		{
			Line->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(0, 0, 14, 0)[SNew(SBox).HeightOverride(44).MinDesiredWidth(116)[Press(B.Button, B.Run, false, 15)]];
		}
		TFunction<TSharedRef<SWidget>()> Look = B.Look;
		if (!Look && B.Who.IsValid())
		{
			Look = [this, Id = B.Who] { return Sheet(Id); };
		}
		TSharedRef<SWidget> Row = Band(Line, Tall, B.bPick ? 3 : B.bMark ? 1 : 0, B.Click, B.Lead + B.Name.Replace(TEXT(" ★"), TEXT("")) + B.Sub, MoveTemp(Look));
		*Own = Row;
		const float More = B.Above.IsEmpty() ? 0.0f : Step * 0.5f;
		if (const auto Pick = Row->GetMetaData<FKbuPick>())
		{
			Pick->Top = Top;
			Pick->Tall = More + Step;
		}
		Top += More + Step;
		if (More > 0.0f)
		{
			Row = SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight()[SNew(SBox).HeightOverride(More).VAlign(VAlign_Center).Padding(FMargin(6, 0))[Text(B.Above, 16, KbuDim, true)]]
				+ SVerticalBox::Slot().AutoHeight()[Row];
		}
		Rows.Add(Row);
	}
	return Listed(Rows, Key, Focus, nullptr, Step);
}

// 표. 칸 너비는 비율이고 줄은 화면 폭을 채운다
TSharedRef<SWidget> SKbuUi::Table(const TArray<FColumn>& Columns, const TArray<FRow>& Rows, float ScrollToRow, const FString& Key, float Tall)
{
	TArray<bool> Marked;
	for (int32 I = 0; I < Columns.Num(); ++I)
	{
		const FString& Head = Columns[I].Name;
		const bool bMaybe = Head.IsEmpty() || Head == TEXT("구단") || Head == TEXT("팀") || Head == TEXT("상대") || Head == TEXT("소속") || Head == TEXT("우승") || Head == TEXT("정규 1위");
		Marked.Add(bMaybe && Rows.ContainsByPredicate([this, I](const FRow& R) { return R.Cells.IsValidIndex(I) && Logo(TeamByName(R.Cells[I])) != nullptr; }));
	}
	const bool bButtons = Rows.ContainsByPredicate([](const FRow& R) { return !R.Button.IsEmpty(); });
	const bool bMany = Columns.Num() > 14;
	const int32 Size = bMany ? (Tall >= 52.0f ? 16 : 15) : Tall >= 50.0f ? 17 : Tall >= 46.0f ? 16 : Tall >= 36.0f ? 15 : 14;
	auto Line = [&](const FRow& R, bool bHead)
	{
		TSharedRef<SHorizontalBox> Box = SNew(SHorizontalBox);
		for (int32 I = 0; I < Columns.Num(); ++I)
		{
			const FString Cell = R.Cells.IsValidIndex(I) ? R.Cells[I] : FString();
			const FString& Head = Columns[I].Name;
			const bool bName = !bHead && (Head == TEXT("이름") || Head == TEXT("선수") || Head == TEXT("팀") || Head == TEXT("타자") || Head == TEXT("투수") || Head == TEXT("OVR") || Head == TEXT("순위") || Head == TEXT("승률") || Head == TEXT("항목"));
			const TSharedRef<SWidget> Word = Cut(bHead && Columns[I].bSort ? Cell + TEXT(" ▼") : Cell, bHead ? FMath::Max(Size - 1, 14) : !bHead && (Head == TEXT("팀") || Head == TEXT("이름")) && Tall >= 52.0f ? Size + 1 : Size, bHead ? (Columns[I].bSort ? KbuInk : KbuDim) : R.bSum && Cell.StartsWith(TEXT("-")) && Cell.EndsWith(TEXT("원")) ? Hex(0xB94646) : R.Color.Get(KbuInk), bHead || bName || Columns[I].bSort);
			const TeamId T = Marked[I] && !bHead ? TeamByName(Cell) : TeamId();
			const float H = FMath::Min(Tall - 12.0f, 32.0f);
			const float Wide = Columns[I].Width + (Marked[I] && Columns[I].Width < 100.0f ? 52.0f : 0.0f);
			Box->AddSlot().FillWidth(Wide).VAlign(VAlign_Center).Padding(I == 0 ? 14 : bMany ? 5 : 7, 0, bMany ? 3 : 5, 0)[!Logo(T) ? Word : StaticCastSharedRef<SWidget>(SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0, 0, 8, 0)[Badge(T, H)]
				+ SHorizontalBox::Slot().FillWidth(1.0f).VAlign(VAlign_Center)[Word])];
		}
		if (bButtons)
		{
			Box->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(4, 0, 10, 0)[SNew(SBox).WidthOverride(96)[bHead || R.Button.IsEmpty() ? SNullWidget::NullWidget : Press(R.Button, R.Run, false, 12)]];
		}
		return Box;
	};
	FRow Names;
	for (const FColumn& C : Columns)
	{
		Names.Cells.Add(C.Name);
	}
	TArray<TSharedRef<SWidget>> Lines;
	for (const FRow& R : Rows)
	{
		TFunction<TSharedRef<SWidget>()> Look = R.Look;
		if (!Look && R.Who.IsValid())
		{
			Look = [this, Id = R.Who] { return Sheet(Id); };
		}
		const FString Name = R.Cells.IsEmpty() ? FString() : R.Cells[0] + (R.Cells.IsValidIndex(1) ? TEXT(" ") + R.Cells[1] : FString());
		if (R.Cells.Num() == 1 && !R.Click) // 묶음 이름
		{
			Lines.Add(SNew(SBox).HeightOverride(Tall).VAlign(VAlign_Bottom).Padding(FMargin(20, 0, 0, 4))[Text(R.Cells[0], Size, KbuDim, true)]);
			continue;
		}
		Lines.Add(Band(Line(R, false), Tall, R.bSum ? 2 : R.bMark ? 1 : 0, R.Click, Name, MoveTemp(Look)));
	}
	return Listed(Lines, Key, static_cast<int32>(ScrollToRow), SNew(SBox).Padding(FMargin(6, 0, 0, 0))[Line(Names, true)]);
}

// 왼쪽 목록과 오른쪽 자세히. Wide 는 목록의 폭이고 그 뒤에만 밝은 막이 깔린다
TSharedRef<SWidget> SKbuUi::Split(TSharedRef<SWidget> Left, TSharedRef<SWidget> Right, float Wide)
{
	Pane = Wide + 64.0f + 34.0f;
	return SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().AutoWidth()[SNew(SBox).WidthOverride(Wide)[Left]]
		+ SHorizontalBox::Slot().FillWidth(1.0f).Padding(78, 0, 0, 0)[Right];
}

// 고른 줄을 자세히 보여 주는 자리. 줄을 옮기면 내용만 바뀐다 (Show)
TSharedRef<SWidget> SKbuUi::Peek()
{
	return SAssignNew(PeekBox, SBox).VAlign(VAlign_Center);
}

void SKbuUi::ShowPeek(const TSharedPtr<SWidget>& At)
{
	const auto Pick = At && PeekBox ? At->GetMetaData<FKbuPick>() : nullptr;
	if (Pick && Pick->Look && At != PeekOf.Pin())
	{
		PeekOf = At;
		Peeked.Add(BuiltKey, Pick->Name);
		PeekBox->SetContent(Pick->Look());
	}
}

// 선수 한 명을 크게: 로고와 이름, OVR, 올해 기록, 능력 막대, 계약
TSharedRef<SWidget> SKbuUi::Sheet(PlayerId Id, TSharedPtr<SWidget> More, TSharedPtr<SWidget> Lead, TSharedPtr<SWidget> Aside, int32 Guessed)
{
	using namespace kbu::domain;
	const auto& W = World();
	const auto& St = W.State();
	const auto& Pl = W.Pack().GetPlayer(Id);
	const auto& P = W.GetPerson(Id);
	const bool bArm = Pl.CanPitch();
	const auto* R = Session->Franchise()->Report().Find(Id);
	auto Rate = [](double V) { return V >= 1.0 ? FString::Printf(TEXT("%.3f"), V) : FString::Printf(TEXT("%.3f"), V).RightChop(1); };
	auto N = [](int32 V) { return FString::FromInt(V); };

	const TCHAR* Spots[] = {TEXT("투수"), TEXT("포수"), TEXT("1루수"), TEXT("2루수"), TEXT("3루수"), TEXT("유격수"), TEXT("좌익수"), TEXT("중견수"), TEXT("우익수"), TEXT("지명타자")};
	Looked = Id;
	const bool bFiled = !P.org.IsValid() && P.econ.faFiled && P.econ.faFrom.IsValid();
	const TeamId Mark = bFiled ? P.econ.faFrom : P.org;
	const FString Club_ = bFiled ? TEXT("전 ") + KbuToFString(W.Pack().GetTeam(Mark).shortName) : P.org.IsValid() ? KbuToFString(W.Pack().GetTeam(P.org).shortName) : KbuToFString(std::string(kbu::universe::PlayerStatusKo(P.status)));
	TSharedRef<SVerticalBox> Box = SNew(SVerticalBox);
	Box->AddSlot().AutoHeight()[SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0, 0, Logo(Mark) ? 24 : 0, 0)[Badge(Mark, 76)]
		+ SHorizontalBox::Slot().FillWidth(1.0f).VAlign(VAlign_Center)[SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight()[Cut(KbuToFString(Pl.nameKo), 36, KbuInk, true)]
			+ SVerticalBox::Slot().AutoHeight()[Wrap(FString::Printf(TEXT("%s, %d세, %s%s, %s투 %s타"), bArm ? (Starter(Id) ? TEXT("선발투수") : TEXT("불펜투수")) : Spots[PositionIndex(Pl.primaryPosition)], W.Age(Id, St.year), *Club_, P.org.IsValid() && P.uniform > 0 ? *FString::Printf(TEXT(" %s번"), *KbuUniform(P.uniform)) : TEXT(""),
				Pl.throws == Hand::Left ? TEXT("좌") : TEXT("우"), Pl.bats == BatSide::Left ? TEXT("좌") : Pl.bats == BatSide::Switch ? TEXT("양") : TEXT("우")), 16, KbuDim)]]
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(16, 0, 0, 0)[SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Right).Padding(0, -16, 0, -12)[Text(N(Guessed >= 0 ? Guessed : W.Overall(Id)), 66, KbuInk, true)]
			+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Right)[Text(Guessed >= 0 ? TEXT("추정 능력") : TEXT("종합 능력"), 13, KbuDim)]]];
	Box->AddSlot().AutoHeight().Padding(0, 20, 0, 18)[Rule(Hex(KbuNavy), 2)];
	if (Lead)
	{
		Box->AddSlot().AutoHeight()[Lead.ToSharedRef()];
		Box->AddSlot().AutoHeight().Padding(0, 18, 0, 18)[Rule(Hex(0xCFD5DB))];
	}

	TArray<TPair<FString, FString>> Line;
	if (bArm)
	{
		const bool bHas = R && R->pit.bf > 0;
		Line = {{bHas ? FString::Printf(TEXT("%.2f"), R->pit.Era()) : TEXT("-"), TEXT("평균자책")}, {bHas ? FString::Printf(TEXT("%d-%d"), R->pit.w, R->pit.l) : TEXT("-"), TEXT("승-패")},
			bHas && R->pit.sv + R->pit.hld > 0 ? TPair<FString, FString>(R->pit.sv >= R->pit.hld ? N(R->pit.sv) : N(R->pit.hld), R->pit.sv >= R->pit.hld ? TEXT("세이브") : TEXT("홀드")) : TPair<FString, FString>(bHas ? IpKo(R->pit) : TEXT("-"), TEXT("이닝")),
			{bHas ? N(R->pit.so) : TEXT("-"), TEXT("탈삼진")}, {bHas ? FString::Printf(TEXT("%.1f"), R->pitcherWar) : TEXT("-"), TEXT("WAR")}};
	}
	else
	{
		const bool bHas = R && R->bat.pa > 0;
		Line = {{bHas ? Rate(R->bat.Avg()) : TEXT("-"), TEXT("타율")}, {bHas ? N(R->bat.hr) : TEXT("-"), TEXT("홈런")}, {bHas ? N(R->bat.rbi) : TEXT("-"), TEXT("타점")}, {bHas ? Rate(R->bat.Obp()) : TEXT("-"), TEXT("출루율")}, {bHas ? FString::Printf(TEXT("%.1f"), R->batterWar) : TEXT("-"), TEXT("WAR")}};
	}
	TSharedRef<SHorizontalBox> Year = SNew(SHorizontalBox);
	for (const auto& [Value, Name] : Line)
	{
		Year->AddSlot().FillWidth(1.0f)[Stat(Value, Name, 32)];
	}
	const bool bBlank = !R || (bArm ? R->pit.bf : R->bat.pa) == 0;
	if (bBlank)
	{
		Year->ClearChildren();
		Year->AddSlot().FillWidth(1.0f)[Text(TEXT("올해 1군 기록이 아직 없습니다"), 17, KbuDim)];
	}
	if (!bBlank || !Lead) // 먼저 보여 줄 것이 있으면 빈 기록은 적지 않는다
	{
		Box->AddSlot().AutoHeight()[Year];
		Box->AddSlot().AutoHeight().Padding(0, 16, 0, 16)[Rule(Hex(0xCFD5DB))];
	}

	TSharedRef<SVerticalBox> Skill = SNew(SVerticalBox);
	Skill->AddSlot().AutoHeight().Padding(0, 0, 0, 6)[Text(TEXT("능력"), 18, KbuInk, true)];
	const TArray<TPair<const TCHAR*, int32>> Bars = bArm
		? TArray<TPair<const TCHAR*, int32>>{{TEXT("구위"), Pl.Pit(PitAttr::Stf)}, {TEXT("제구"), Pl.Pit(PitAttr::Ctl)}, {TEXT("커맨드"), Pl.Pit(PitAttr::Cmd)}, {TEXT("변화구"), Pl.Pit(PitAttr::Brk)}, {TEXT("체력"), Pl.Pit(PitAttr::Sta)}}
		: TArray<TPair<const TCHAR*, int32>>{{TEXT("정확"), (Pl.Bat(BatAttr::ConL) + Pl.Bat(BatAttr::ConR)) / 2}, {TEXT("장타"), (Pl.Bat(BatAttr::PowL) + Pl.Bat(BatAttr::PowR)) / 2}, {TEXT("선구"), Pl.Bat(BatAttr::Eye)}, {TEXT("주력"), Pl.Bat(BatAttr::Spd)}, {TEXT("수비"), Pl.Bat(BatAttr::FldRange)}};
	for (const auto& [Name, Value] : Bars)
	{
		if (Guessed < 0) // 추정치만 아는 선수는 세부 능력을 숨긴다 (Q13)
		{
			Skill->AddSlot().AutoHeight()[Meter(Name, Value)];
		}
	}
	if (Guessed >= 0)
	{
		Skill->AddSlot().AutoHeight()[Wrap(TEXT("세부 능력은 계약한 뒤에 정확히 보입니다. 스카우팅 예산이 많을수록 추정이 정확합니다"), 15, KbuDim)];
	}
	TSharedRef<SVerticalBox> Deal = SNew(SVerticalBox);
	const auto& Contract = P.econ.contract;
	const bool bDeal = Contract.type != kbu::universe::ContractType::None && P.org.IsValid();
	Deal->AddSlot().AutoHeight()[Text(bDeal ? TEXT("연봉") : TEXT("계약"), 18, KbuInk, true)];
	Deal->AddSlot().AutoHeight().Padding(0, 2, 0, 8)[Cut(bDeal ? KbuToFString(kbu::universe::MoneyKo(Contract.SalaryFor(FMath::Clamp(St.year, Contract.startYear, Contract.endYear)))) : FString(TEXT("없음")), 26, KbuInk, true)];
	if (bDeal)
	{
		Deal->AddSlot().AutoHeight()[Pair(TEXT("계약 끝"), FString::Printf(TEXT("%d년"), Contract.endYear))];
	}
	FString State = P.registered ? TEXT("1군") : P.status == kbu::universe::PlayerStatus::Active ? (P.developmental ? TEXT("육성") : TEXT("퓨처스")) : *KbuToFString(std::string(kbu::universe::PlayerStatusKo(P.status)));
	State += Pl.origin != Origin::Domestic ? TEXT(", 외국인") : TEXT("");
	Deal->AddSlot().AutoHeight()[Pair(TEXT("소속"), State)];
	if (P.injury.Active(St.date))
	{
		const auto Until = P.injury.until.ToYmd();
		Deal->AddSlot().AutoHeight()[Pair(TEXT("부상"), FString::Printf(TEXT("%d월 %d일까지"), Until.month, Until.day), KbuBad)];
	}
	else if (bArm)
	{
		Deal->AddSlot().AutoHeight()[Pair(TEXT("직구"), FString::Printf(TEXT("%.0fkm/h"), Pl.fastballKmh))];
	}
	else
	{
		Deal->AddSlot().AutoHeight()[Pair(TEXT("OPS"), R && R->bat.pa > 0 ? FString::Printf(TEXT("%.3f"), R->bat.Ops()) : FString(TEXT("-")))];
	}
	Deal->AddSlot().AutoHeight()[Pair(TEXT("올해 출전"), R && (bArm ? R->pit.bf : R->bat.pa) > 0 ? FString::Printf(TEXT("%d경기"), bArm ? R->pit.g : R->bat.g) : FString(TEXT("없음")))];
	Box->AddSlot().AutoHeight()[SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().FillWidth(1.0f).Padding(0, 0, 36, 0)[Skill]
		+ SHorizontalBox::Slot().FillWidth(0.94f)[Aside ? Aside.ToSharedRef() : StaticCastSharedRef<SWidget>(Deal)]];
	if (More)
	{
		Box->AddSlot().AutoHeight().Padding(0, 14, 0, 14)[Rule(Hex(0xCFD5DB))];
		Box->AddSlot().AutoHeight()[More.ToSharedRef()];
	}
	return Paper(Box);
}

TSharedRef<SWidget> SKbuUi::Blank(const FString& Head, const FString& Why, const FString& Button, TFunction<void()> Run)
{
	TSharedRef<SVerticalBox> Box = SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight()[Wrap(Head, 30, KbuInk, true)]
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 10, 0, 0)[Wrap(Why, 18, KbuDim)];
	if (!Button.IsEmpty())
	{
		Box->AddSlot().AutoHeight().HAlign(HAlign_Left).Padding(0, 24, 0, 0)[SNew(SBox).HeightOverride(64).MinDesiredWidth(320)[Press(Button, MoveTemp(Run), true, 20, true)]];
	}
	return Fit(Paper(Box));
}

TSharedRef<SWidget> SKbuUi::Choice(const FString& Label, const TArray<FString>& Names, int32 Chosen, TFunction<void(int32)> Pick)
{
	TSharedRef<SHorizontalBox> Box = SNew(SHorizontalBox);
	if (!bKbuHud)
	{
		if (Names.Num() > 5)
		{
			int32 Most = 0;
			for (const FString& Name : Names)
			{
				Most = FMath::Max(Most, Name.Len());
			}
			Box->AddSlot().AutoWidth()[Spin(Label, Names, Chosen, MoveTemp(Pick), false, 60.0f + Most * 17.0f)];
			return Box;
		}
		for (int32 I = 0; I < Names.Num(); ++I)
		{
			Box->AddSlot().AutoWidth().Padding(0, 0, 4, 0)[SNew(SBox).HeightOverride(50)[Strip(Names[I], [Pick, I] { Pick(I); }, I == Chosen, false, 17)]];
		}
		return Box;
	}
	Box->AddSlot().AutoWidth().VAlign(VAlign_Center)[SNew(SBox).WidthOverride(170)[Text(Label, 13, KbuDim)]];
	for (int32 I = 0; I < Names.Num(); ++I)
	{
		Box->AddSlot().AutoWidth().Padding(0, 3, 3, 3)[Press(Names[I], [Pick, I] { Pick(I); }, I == Chosen, 13)];
	}
	return Box;
}

// 설정 한 줄의 설명: 이름, 지금 값, 값마다 무엇이 다른지
static TFunction<TSharedRef<SWidget>()> About(const FString& Name, const FString& What, const TArray<FString>& Names, const TArray<FString>& Each, int32 Chosen)
{
	return [=]
	{
		TSharedRef<SVerticalBox> Box = SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight()[Wrap(Name, 28, KbuInk, true)]
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 8, 0, 20)[Wrap(What, 17, KbuDim)]
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 14)[Rule(Hex(KbuNavy), 2)];
		for (int32 I = 0; I < Names.Num(); ++I)
		{
			const bool bNow = I == Chosen;
			Box->AddSlot().AutoHeight().Padding(0, 11)[SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth().Padding(0, 0, 16, 0)[SNew(SBox).WidthOverride(6)[SNew(SImage).Image(White()).ColorAndOpacity(bNow ? Hex(KbuYellow) : FLinearColor::Transparent)]]
				+ SHorizontalBox::Slot().FillWidth(1.0f)[SNew(SVerticalBox)
					+ SVerticalBox::Slot().AutoHeight()[Text(Names[I], bNow ? 26 : 19, bNow ? KbuInk : KbuDim, true)]
					+ SVerticalBox::Slot().AutoHeight()[SNew(SBox).Visibility(Each.IsValidIndex(I) ? EVisibility::SelfHitTestInvisible : EVisibility::Collapsed)[Wrap(Each.IsValidIndex(I) ? Each[I] : FString(), 16, KbuDim)]]]];
		}
		return Paper(Box);
	};
}

// 경기 방식(0) 또는 화면과 소리(1)의 줄들. MLB 더 쇼처럼 한 줄에 이름과 좌우로 바꾸는 값 하나
TSharedRef<SWidget> SKbuUi::Settings(int32 Kind)
{
	UKbuSession* S = Session;
	TSharedRef<SVerticalBox> Box = SNew(SVerticalBox);
	auto Add = [&Box](const FString& Name, const FString& What, const TArray<FString>& Names, const TArray<FString>& Each, int32 Chosen, TFunction<void(int32)> Pick)
	{
		const bool bFirst = Box->NumSlots() == 0;
		Box->AddSlot().AutoHeight().Padding(0, 0, 0, 5)[Spin(Name, Names, Chosen, MoveTemp(Pick), true, 260, About(Name, What, Names, Each, Chosen), bFirst)];
	};
	if (Kind == 1)
	{
		const int32 Delays[] = {0, 30, 60, 90, 120};
		int32 Delay = 0;
		for (int32 I = 0; I < 5; ++I)
		{
			Delay = S->LatencyMs == Delays[I] ? I : Delay;
		}
		Add(TEXT("화질"), TEXT("움직임이 끊기면 한 단계 낮추세요."), {TEXT("낮음"), TEXT("보통"), TEXT("높음")}, {TEXT("가장 부드럽게 움직입니다"), TEXT("그림자와 잔디를 알맞게 보여 줍니다"), TEXT("구장을 가장 자세히 보여 줍니다")}, S->Quality, [S](int32 I) { S->Quality = I; S->SettingsChanged(); S->ApplyQuality(); });
		Add(TEXT("소리"), TEXT("경기 소리의 크기입니다."), {TEXT("끔"), TEXT("작게"), TEXT("보통")}, {}, S->Volume, [S](int32 I) { S->Volume = I; S->SettingsChanged(); });
		Add(TEXT("버튼 안내 모양"), TEXT("화면 아래와 안내에 나오는 버튼 그림을 고릅니다."), {TEXT("자동"), TEXT("Xbox"), TEXT("PlayStation"), TEXT("Switch"), TEXT("키보드")}, {TEXT("마지막으로 누른 기기에 맞춥니다"), TEXT("A B X Y"), TEXT("× ○ □ △"), TEXT("A B X Y (자리가 다릅니다)"), TEXT("Enter, Esc")}, S->PadLook, [S](int32 I) { S->PadLook = I; S->SettingsChanged(); });
		Add(TEXT("화면 지연 보정"), TEXT("텔레비전이나 원격 화면은 그림이 조금 늦게 나옵니다. 정확히 눌러도 늦다고 나오면 값을 올리세요."), {TEXT("없음"), TEXT("30ms"), TEXT("60ms"), TEXT("90ms"), TEXT("120ms")}, {}, Delay, [S, Delays](int32 I) { S->LatencyMs = Delays[I]; S->SettingsChanged(); });
		return Box;
	}
	Add(TEXT("투구 방식"), TEXT("공을 던질 때 정확도를 정하는 방법입니다."), {TEXT("미터 2단계"), TEXT("미터 3단계"), TEXT("핀포인트"), TEXT("클래식")}, {TEXT("초록 칸에서 한 번 멈춥니다. 처음이라면 이것이 쉽습니다"), TEXT("힘과 정확도를 따로 멈춥니다"), TEXT("구종마다 다른 모양을 따라 그리고 아래로 당겨 던집니다"), TEXT("구종만 고르면 바로 던집니다")}, S->PitchKind, [S](int32 I) { S->PitchKind = I; S->SettingsChanged(); });
	Add(TEXT("타격 방식"), TEXT("방망이를 휘두르는 방법입니다."), {TEXT("타이밍만"), TEXT("커서 타격"), TEXT("존 타격")}, {TEXT("공이 홈에 올 때 맞춰 누르면 됩니다"), TEXT("공을 따라가며 파워, 일반, 컨택 가운데 골라 칩니다"), TEXT("노릴 칸을 미리 정하고 타이밍을 맞춥니다")}, S->BatKind, [S](int32 I) { S->BatKind = I; S->SettingsChanged(); });
	Add(TEXT("타격 때 공 속도"), TEXT("내가 칠 때만 공이 느리게 옵니다. 결과에는 영향이 없습니다."), {TEXT("실제 속도"), TEXT("1.5배 느리게"), TEXT("2배 느리게")}, {}, S->SlowIndex, [S](int32 I) { S->SlowIndex = I; S->SettingsChanged(); });
	if (S->Screen() != EKbuScreen::Practice)
	{
		Add(TEXT("경기 전 소개"), TEXT("경기가 시작되기 전에 두 팀과 선발투수, 선발 명단을 보여 줍니다."), {TEXT("끔"), TEXT("켬")}, {TEXT("바로 첫 공부터 시작합니다"), TEXT("보다가 언제든 넘길 수 있습니다")}, S->bShowIntro ? 1 : 0, [S](int32 I) { S->bShowIntro = I == 1; S->SettingsChanged(); });
		const TTuple<const TCHAR*, const TCHAR*, bool*> Flags[] = {{TEXT("투구 직접 하기"), TEXT("우리 투수가 던질 공과 자리를 직접 정합니다."), &S->bPitch}, {TEXT("타격 직접 하기"), TEXT("우리 타자가 언제 휘두를지 직접 정합니다."), &S->bBat}, {TEXT("작전 직접 하기"), TEXT("번트, 도루, 투수 교체와 대타를 직접 지시합니다."), &S->bTactics},
			{TEXT("주루 직접 하기"), TEXT("주자가 더 뛸지 멈출지 직접 정합니다."), &S->bRunning}, {TEXT("승부처만 직접 하기"), TEXT("중요한 순간마다 멈춰서 물어보고, 나머지 타석은 AI가 치릅니다."), &S->bClutchOnly}};
		for (const auto& [Name, What, Flag] : Flags)
		{
			Add(Name, What, {TEXT("끔"), TEXT("켬")}, {}, *Flag ? 1 : 0, [S, Flag](int32 I) { *Flag = I == 1; S->SettingsChanged(); });
		}
		if (S->bClutchOnly)
		{
			Add(TEXT("승부처가 아닌 타석"), TEXT("승부처 사이에 AI 가 치르는 타석을 어떻게 보여 줄지 고릅니다."), {TEXT("빨리 넘김"), TEXT("3D로 보기")}, {TEXT("이닝별 점수와 일어난 일만 보여 줍니다"), TEXT("중계처럼 봅니다")}, S->bClutchWatch ? 1 : 0, [S](int32 I) { S->bClutchWatch = I == 1; S->SettingsChanged(); });
		}
	}
	return Box;
}

// ---------------------------------------------------------------- 첫 화면·친선 경기

// 구장 그림, 왼쪽의 밝은 막, 세로 메뉴. 첫 화면과 구단 홈이 함께 쓴다
TSharedRef<SWidget> SKbuUi::Stage(TSharedRef<SWidget> Head, TSharedRef<SWidget> Menu, TSharedRef<SWidget> Side_, TSharedRef<SWidget> Bar, const FString& Back)
{
	(void)Back;
	return SNew(SOverlay)
		// 구장 사진 대신 클럽과 같은 밝은 그라데이션 바탕 (2026-12-23 사용자 결정)
		+ SOverlay::Slot()[SNew(SScaleBox).Stretch(EStretch::ScaleToFill)[SNew(SImage).Image(Picture(TEXT("club/bg_light.png")))]]
		+ SOverlay::Slot().HAlign(HAlign_Left).VAlign(VAlign_Top).Padding(86, 72, 0, 0)[Head]
		+ SOverlay::Slot().HAlign(HAlign_Left).VAlign(VAlign_Top).Padding(0, 262, 0, 0)[Menu]
		+ SOverlay::Slot().HAlign(HAlign_Right).VAlign(VAlign_Bottom).Padding(0, 0, 82, 92)[Side_]
		+ SOverlay::Slot().HAlign(HAlign_Left).VAlign(VAlign_Bottom).Padding(86, 0, 0, 96)[SNew(SBox).WidthOverride(620)[SNew(STextBlock).Text(FText::FromString(Session->Message.IsEmpty() ? FString() : Notice())).Font(Font(13, true)).ColorAndOpacity(KbuInk).AutoWrapText(true)]]
		+ SOverlay::Slot().VAlign(VAlign_Bottom)[Bar];
}

TSharedRef<SWidget> SKbuUi::Title()
{
	UKbuSession* S = Session;
	TSharedRef<SVerticalBox> Menu = SNew(SVerticalBox);
	auto Add = [&Menu](const TCHAR* Name, const TCHAR* Sub, TFunction<void()> Run, bool bStart = false) { Menu->AddSlot().AutoHeight()[MenuItem(Name, Sub, FString(), MoveTemp(Run), 86, bStart)]; };
	Add(TEXT("새 구단 운영"), TEXT("한 구단을 맡아 시즌을 치릅니다"), [S] { S->Go(EKbuScreen::NewFranchise); }, true);
	Add(TEXT("다이아몬드 클럽"), TEXT("카드를 모아 나만의 팀으로 경기합니다"), [this, S] { S->Message.Reset(); ClubPage = 0; ClubEdit = -1; S->Go(EKbuScreen::DiamondClub); });
	Add(TEXT("친선 경기"), TEXT("두 팀을 골라 한 경기만 합니다"), [S] { S->Go(EKbuScreen::Friendly); });
	Add(TEXT("투구·타격 연습"), TEXT("1회초만 되풀이하며 손에 익힙니다"), [S] { S->Message.Reset(); S->Go(EKbuScreen::Practice); });
	Add(TEXT("설정"), TEXT("조작 방식, 화면, 소리, 조작 안내"), [this] { ShowHelp(true); });
	Add(TEXT("끝내기"), TEXT("게임을 닫습니다"), [] { FPlatformMisc::RequestExit(false); });
	TSharedRef<SWidget> Kept = SNew(SBox);
	if (!S->SaveFiles().IsEmpty())
	{
		Kept = SNew(SBox).WidthOverride(840).MaxDesiredHeight(640)[Card(SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 10)[Text(TEXT("저장한 구단"), 20, KbuInk, true)]
			+ SVerticalBox::Slot().FillHeight(1.0f)[SNew(SScrollBox).Style(&Flat()) + SScrollBox::Slot()[Saves()]], Hex(0xEBEFF3, 0.94f), FMargin(22, 18))];
	}
	// 공식 로고 (tools/logo/make_logo.py). 세로 메뉴 위에 들어가도록 머리 자리보다 조금 위에서 시작한다
	return Stage(SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().Padding(0, -48, 0, 0)[SNew(SBox).WidthOverride(208).HeightOverride(208)[SNew(SImage).Image(Picture(TEXT("logo/kbo_prime_cut_light.png")))]]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Bottom).Padding(20, 0, 0, 4)[Text(S->Data() ? TEXT("2026년 실제 구단과\n선수로 시작합니다") : TEXT("데이터 팩을\n읽지 못했습니다"), 15, KbuInk)],
		Menu, Kept, Hints({{EKbuPad::Ok, TEXT("선택")}}, {}, 86));
}

TSharedRef<SWidget> SKbuUi::NewFranchise()
{
	using namespace kbu::domain;
	UKbuSession* S = Session;
	const auto Data = S->Data();
	if (!Data)
	{
		return Title();
	}
	const auto List = Data->Pack.TopTeams();
	TArray<FBand> Clubs;
	for (int32 I = 0; I < static_cast<int32>(List.size()); ++I)
	{
		const TeamId T = List[I];
		const auto& Unit = Data->Pack.GetTeam(T);
		FBand B;
		B.Club = T;
		B.Name = TeamName(T);
		B.Sub = KbuToFString(Data->Pack.GetStadium(Unit.homeStadium).nameKo);
		B.Click = [this] { Jump(TEXT("이 구단으로 시작")); };
		B.Look = [this, S, Data, T, I]
		{
			// 1군 명단의 능력을 종류마다 앞선 선수들로 평균 낸다
			const auto& Unit = Data->Pack.GetTeam(T);
			std::vector<std::pair<int32, PlayerId>> Bats, Starts, Pens;
			std::vector<int32> Gloves, Legs;
			for (const PlayerId Id : Unit.roster)
			{
				const auto& Pl = Data->Pack.GetPlayer(Id);
				if (Pl.CanPitch())
				{
					(Pl.Pit(PitAttr::Sta) >= 55 ? Starts : Pens).emplace_back((Pl.Pit(PitAttr::Stf) + Pl.Pit(PitAttr::Ctl) + Pl.Pit(PitAttr::Cmd) + Pl.Pit(PitAttr::Brk)) / 4, Id);
				}
				else
				{
					Bats.emplace_back((Pl.Bat(BatAttr::ConL) + Pl.Bat(BatAttr::ConR) + Pl.Bat(BatAttr::PowL) + Pl.Bat(BatAttr::PowR)) / 4, Id);
					Gloves.push_back((Pl.Bat(BatAttr::FldRange) + Pl.Bat(BatAttr::FldHands)) / 2);
					Legs.push_back(Pl.Bat(BatAttr::Spd));
				}
			}
			auto Mean = [](auto Values, std::size_t Most)
			{
				std::sort(Values.begin(), Values.end(), std::greater<>());
				Values.resize(std::min(Values.size(), Most));
				int32 Sum = 0;
				for (const auto& V : Values)
				{
					if constexpr (std::is_same_v<std::decay_t<decltype(V)>, int32>) { Sum += V; } else { Sum += V.first; }
				}
				return Values.empty() ? 0 : Sum / static_cast<int32>(Values.size());
			};
			TSharedRef<SVerticalBox> Power = SNew(SVerticalBox);
			Power->AddSlot().AutoHeight().Padding(0, 0, 0, 6)[Text(TEXT("전력"), 17, KbuInk, true)];
			Power->AddSlot().AutoHeight()[Meter(TEXT("타격"), Mean(Bats, 9))];
			Power->AddSlot().AutoHeight()[Meter(TEXT("선발진"), Mean(Starts, 5))];
			Power->AddSlot().AutoHeight()[Meter(TEXT("불펜"), Mean(Pens, 7))];
			Power->AddSlot().AutoHeight()[Meter(TEXT("수비"), Mean(Gloves, 9))];
			Power->AddSlot().AutoHeight()[Meter(TEXT("주루"), Mean(Legs, 9))];
			TSharedRef<SVerticalBox> Stars = SNew(SVerticalBox);
			Stars->AddSlot().AutoHeight().Padding(0, 0, 0, 6)[Text(TEXT("주요 선수"), 17, KbuInk, true)];
			auto Best = [&](std::vector<std::pair<int32, PlayerId>> From, int32 Most)
			{
				std::sort(From.begin(), From.end(), [](const auto& A, const auto& B) { return A.first > B.first; });
				for (int32 K = 0; K < Most && K < static_cast<int32>(From.size()); ++K)
				{
					const auto& Pl = Data->Pack.GetPlayer(From[K].second);
					Stars->AddSlot().AutoHeight()[Pair(Pl.CanPitch() ? (Pl.Pit(PitAttr::Sta) >= 55 ? TEXT("선발투수") : TEXT("불펜투수")) : TEXT("타자"), KbuToFString(Pl.nameKo))];
				}
			};
			Best(Bats, 2);
			Best(Starts, 2);
			Best(Pens, 1);
			return Paper(SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight()[SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0, 0, 32, 0)[Badge(T, 140)]
					+ SHorizontalBox::Slot().FillWidth(1.0f).VAlign(VAlign_Center)[SNew(SVerticalBox)
						+ SVerticalBox::Slot().AutoHeight()[Cut(TeamName(T), 36, KbuInk, true)]
						+ SVerticalBox::Slot().AutoHeight()[Cut(KbuToFString(Data->Pack.GetStadium(Unit.homeStadium).nameKo) + FString::Printf(TEXT(", 1군 %d명"), static_cast<int32>(Unit.roster.size())), 16, KbuDim)]]]
				+ SVerticalBox::Slot().AutoHeight().Padding(0, 26, 0, 22)[Rule(Hex(KbuNavy), 2)]
				+ SVerticalBox::Slot().AutoHeight()[SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().FillWidth(1.0f).Padding(0, 0, 56, 0)[Power]
					+ SHorizontalBox::Slot().FillWidth(0.9f)[Stars]]
				+ SVerticalBox::Slot().AutoHeight().Padding(0, 22, 0, 18)[Rule(Hex(0xCFD5DB))]
				+ SVerticalBox::Slot().AutoHeight()[Wrap(TEXT("라인업과 선발투수, 경기는 직접 맡고 로스터, 계약, 드래프트는 AI 가 맡은 채로 시작합니다. 구단 운영의 '주요 현안'에서 언제든 바꿀 수 있습니다."), 15, KbuDim)]
				+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Left).Padding(0, 24, 0, 0)[SNew(SBox).MinDesiredWidth(440)[Deed(TEXT("이 구단으로 시작"), [this, S, T]
					{
						S->NewFranchise(T, FPlatformTime::Cycles64() % 1000000 + 1);
						Tab = ETab::Home;
					}, true)]]);
		};
		Clubs.Add(MoveTemp(B));
	}
	Art = TEXT("field_soft.jpg");
	return Full(SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight()[Text(TEXT("맡을 구단"), 32, KbuInk, true)]
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 2, 0, 18)[Text(TEXT("2026년 실제 구단과 선수로 시작합니다"), 15, KbuDim)]
		+ SVerticalBox::Slot().FillHeight(1.0f)[Split(Bands(Clubs, TEXT("clubs"), 78), Peek(), 700)]);
}

TSharedRef<SWidget> SKbuUi::Friendly()
{
	UKbuSession* S = Session;
	const auto Data = S->Data();
	if (!Data)
	{
		return Title();
	}
	const auto List = Data->Pack.TopTeams();
	TArray<FString> Names;
	for (const TeamId T : List)
	{
		Names.Add(TeamName(T));
	}
	auto Corner = [&](const TCHAR* Where, int32& Which, int32 Mine)
	{
		const TeamId T = List[Which];
		return Paper(SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)[Text(FString(Where) + (Side == Mine ? TEXT(", 내 팀") : TEXT("")), 16, KbuDim, true)]
			+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(0, 14, 0, 10)[Badge(T, 160)]
			+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)[Text(TeamName(T), 32, KbuInk, true)]
			+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(0, 0, 0, 16)[Text(KbuToFString(Data->Pack.GetStadium(Data->Pack.GetTeam(T).homeStadium).nameKo), 15, KbuDim)]
			+ SVerticalBox::Slot().AutoHeight()[Spin(FString(Where) + TEXT(" 구단"), Names, Which, [this, &Which](int32 I) { Which = I; Session->Touch(); }, true, 240)], FMargin(36, 28));
	};
	const TCHAR* Throws[] = {TEXT("미터 2단계"), TEXT("미터 3단계"), TEXT("핀포인트"), TEXT("클래식")};
	const TCHAR* Swings[] = {TEXT("타이밍만"), TEXT("커서 타격"), TEXT("존 타격")};
	TSharedRef<SVerticalBox> Rows = SNew(SVerticalBox);
	Rows->AddSlot().AutoHeight().Padding(0, 0, 0, 5)[Spin(TEXT("내 팀"), {TEXT("원정"), TEXT("홈"), TEXT("관전")}, Side, [this](int32 I) { Side = I; Session->Touch(); }, true, 240)];
	Rows->AddSlot().AutoHeight().Padding(0, 0, 0, 5)[Spin(TEXT("경기 방식"), {TEXT("처음부터 끝까지"), TEXT("승부처만")}, S->bClutchOnly ? 1 : 0, [S](int32 I) { S->bClutchOnly = I == 1; S->SettingsChanged(); }, true, 240)];
	Rows->AddSlot().AutoHeight().Padding(0, 0, 0, 5)[Spin(TEXT("경기 시간"), {TEXT("낮"), TEXT("밤")}, S->FriendlyTime, [S](int32 I) { S->FriendlyTime = I; S->SettingsChanged(); }, true, 240)];
	Rows->AddSlot().AutoHeight().Padding(0, 0, 0, 5)[Band(SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().FillWidth(1.0f).VAlign(VAlign_Center).Padding(22, 0)[Text(TEXT("조작과 화면 설정"), 20, KbuInk, true)]
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0, 0, 28, 0)[Text(FString::Printf(TEXT("%s, %s"), Throws[FMath::Clamp(S->PitchKind, 0, 3)], Swings[FMath::Clamp(S->BatKind, 0, 2)]), 17, KbuDim)], 70, false, [this] { SetKind = 0; ShowHelp(true); }, TEXT("조작과 화면 설정"))];
	Art = TEXT("new_jamsil_day.jpg");
	Mist = 0.66f;
	return Full(SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 22)[Text(TEXT("친선 경기"), 32, KbuInk, true)]
		+ SVerticalBox::Slot().AutoHeight()[SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().FillWidth(1.0f)[Corner(TEXT("원정"), Away, 0)]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[SNew(SBox).WidthOverride(220).HAlign(HAlign_Center)[Text(TEXT("VS"), 56, KbuInk, true)]]
			+ SHorizontalBox::Slot().FillWidth(1.0f)[Corner(TEXT("홈"), HomeTeam, 1)]]
		+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(0, 26, 0, 0)[SNew(SBox).WidthOverride(1000)[Rows]]
		+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(0, 16, 0, 0)[SNew(SBox).WidthOverride(1000).HeightOverride(72)[Deed(TEXT("경기 시작"), [this, S]
			{
				const auto List = S->Data()->Pack.TopTeams();
				S->StartFriendly(List[Away], List[HomeTeam], Side, FPlatformTime::Cycles64() % 1000000 + 1);
			}, true, true)]]);
}

TSharedRef<SWidget> SKbuUi::PracticeRoom()
{
	using namespace kbu::domain;
	UKbuSession* S = Session;
	const auto Data = S->Data();
	if (!Data)
	{
		return Title();
	}
	const auto& Pack = Data->Pack;
	const auto List = Pack.TopTeams();
	TArray<FString> Names;
	for (const TeamId T : List)
	{
		Names.Add(TeamName(T));
	}
	Plan.Mine = List[PracticeTeam];
	Plan.Rival = List[PracticeRival];
	// 선수 고르기: 맨 위는 AI 에게 맡기는 줄
	auto Picker = [this, &Pack](TeamId T, bool bPitchers, const TCHAR* Any, PlayerId FKbuPractice::* Slot, const FString& Key)
	{
		TArray<TPair<int32, PlayerId>> Who;
		for (const PlayerId Id : Pack.GetTeam(T).roster)
		{
			const auto& Pl = Pack.GetPlayer(Id);
			if (bPitchers ? Pl.CanPitch() : Pl.role != RegisteredRole::Pitcher)
			{
				const int32 Score = bPitchers ? Pl.Pit(PitAttr::Stf) + Pl.Pit(PitAttr::Ctl) + Pl.Pit(PitAttr::Cmd) + Pl.Pit(PitAttr::Brk)
											  : Pl.Bat(BatAttr::ConL) + Pl.Bat(BatAttr::ConR) + Pl.Bat(BatAttr::PowL) + Pl.Bat(BatAttr::PowR);
				Who.Emplace(Score, Id);
			}
		}
		Who.StableSort([](const auto& A, const auto& B) { return A.Key > B.Key; });
		const bool bKnown = Who.ContainsByPredicate([&](const auto& E) { return E.Value == Plan.*Slot; });
		Plan.*Slot = bKnown ? Plan.*Slot : PlayerId();
		TArray<FBand> Rows;
		FBand First;
		First.Name = Any;
		First.Sub = TEXT("선수를 정하지 않습니다");
		First.bPick = !(Plan.*Slot).IsValid();
		First.Click = [this, Slot] { Plan.*Slot = PlayerId(); Session->Touch(); };
		Rows.Add(MoveTemp(First));
		for (const auto& [Score, Id] : Who)
		{
			const auto& Pl = Pack.GetPlayer(Id);
			FBand B;
			B.Name = KbuToFString(Pl.nameKo);
			B.Sub = bPitchers ? FString::Printf(TEXT("%s, 직구 %.0fkm/h"), Pl.throws == Hand::Left ? TEXT("좌투") : TEXT("우투"), Pl.fastballKmh)
							  : FString::Printf(TEXT("%s, %s"), Pl.bats == BatSide::Left ? TEXT("좌타") : Pl.bats == BatSide::Switch ? TEXT("양타") : TEXT("우타"), PosKo[PositionIndex(Pl.primaryPosition)]);
			B.Note = bPitchers ? FString::Printf(TEXT("구위 %d  제구 %d  변화 %d"), Pl.Pit(PitAttr::Stf), Pl.Pit(PitAttr::Ctl), Pl.Pit(PitAttr::Brk))
							   : FString::Printf(TEXT("정확 %d  장타 %d  선구 %d"), (Pl.Bat(BatAttr::ConL) + Pl.Bat(BatAttr::ConR)) / 2, (Pl.Bat(BatAttr::PowL) + Pl.Bat(BatAttr::PowR)) / 2, Pl.Bat(BatAttr::Eye));
			B.bPick = Plan.*Slot == Id;
			B.Click = [this, Slot, Id] { Plan.*Slot = Id; Session->Touch(); };
			Rows.Add(MoveTemp(B));
		}
		return Bands(Rows, Key + FString::FromInt(static_cast<int32>(T.value)), 76);
	};
	TSharedRef<SVerticalBox> Left = SNew(SVerticalBox);
	Left->AddSlot().AutoHeight()[Text(TEXT("투구·타격 연습"), 32, KbuInk, true)];
	Left->AddSlot().AutoHeight().Padding(0, 2, 0, 22)[Wrap(TEXT("1회초만 되풀이합니다. 3아웃이 되면 저절로 다시 시작하고, 기록은 저장되지 않습니다"), 15, KbuDim)];
	auto Add = [&Left](TSharedRef<SWidget> Row) { Left->AddSlot().AutoHeight().Padding(0, 0, 0, 5)[Row]; };
	Add(Spin(TEXT("연습할 것"), {TEXT("투구"), TEXT("타격")}, Plan.bBatting ? 1 : 0, [this](int32 I) { Plan.bBatting = I == 1; Plan.Who = PlayerId(); Session->Touch(); }, true, 240, nullptr, true));
	Add(Spin(TEXT("내 팀"), Names, PracticeTeam, [this](int32 I) { PracticeTeam = I; Session->Touch(); }, true, 240));
	Add(Spin(TEXT("상대 팀"), Names, PracticeRival, [this](int32 I) { PracticeRival = I; Session->Touch(); }, true, 240));
	Add(Spin(TEXT("경기 시간"), {TEXT("낮"), TEXT("밤")}, S->FriendlyTime, [S](int32 I) { S->FriendlyTime = I; S->SettingsChanged(); }, true, 240));
	if (Plan.bBatting)
	{
		Add(Spin(TEXT("타격 방식"), {TEXT("타이밍만"), TEXT("커서 타격"), TEXT("존 타격")}, S->BatKind, [S](int32 I) { S->BatKind = I; S->SettingsChanged(); }, true, 240));
		Add(Spin(TEXT("타격 때 공 속도"), {TEXT("실제 속도"), TEXT("1.5배 느리게"), TEXT("2배 느리게")}, S->SlowIndex, [S](int32 I) { S->SlowIndex = I; S->SettingsChanged(); }, true, 240));
	}
	else
	{
		Add(Spin(TEXT("투구 방식"), {TEXT("미터 2단계"), TEXT("미터 3단계"), TEXT("핀포인트"), TEXT("클래식")}, S->PitchKind, [S](int32 I) { S->PitchKind = I; S->SettingsChanged(); }, true, 240));
	}
	Add(Band(SNew(SBox).VAlign(VAlign_Center).Padding(FMargin(22, 0))[Text(TEXT("화면과 소리 설정"), 20, KbuInk, true)], 70, false, [this] { SetKind = 1; ShowHelp(true); }, TEXT("화면과 소리 설정")));
	Left->AddSlot().AutoHeight().Padding(0, 14, 0, 0)[SNew(SBox).HeightOverride(72)[Deed(TEXT("연습 시작"), [this, S] { S->StartPractice(Plan); }, true)]];

	TSharedRef<SHorizontalBox> Right = SNew(SHorizontalBox);
	auto Side_ = [&Right, S](const TCHAR* Name, TSharedRef<SWidget> Rows, PlayerId Chosen)
	{
		Right->AddSlot().FillWidth(1.0f).Padding(0, 0, 14, 0)[SNew(SBorder).BorderImage(White()).BorderBackgroundColor(Hex(0xEBEFF3, 0.95f)).Padding(FMargin(18, 16, 10, 10))[SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 18, 14)[SNew(SBox).HeightOverride(100)[SNew(SBorder).BorderImage(White()).BorderBackgroundColor(Hex(0xFCFCFB)).VAlign(VAlign_Center).Padding(FMargin(24, 0))[SNew(SVerticalBox)
					+ SVerticalBox::Slot().AutoHeight()[Text(Name, 16, KbuDim)]
					+ SVerticalBox::Slot().AutoHeight()[Cut(Chosen.IsValid() ? KbuToFString(S->Data()->Pack.GetPlayer(Chosen).nameKo) : FString(TEXT("차례대로")), 30, KbuInk, true)]]]]
			+ SVerticalBox::Slot().FillHeight(1.0f)[Rows]]];
	};
	Side_(Plan.bBatting ? TEXT("내 타자") : TEXT("내 투수"), Picker(Plan.Mine, !Plan.bBatting, Plan.bBatting ? TEXT("타선 차례대로") : TEXT("선발진 차례대로"), &FKbuPractice::Who, TEXT("drill0")), Plan.Who);
	if (Plan.bBatting)
	{
		Side_(TEXT("상대 투수"), Picker(Plan.Rival, true, TEXT("선발진 차례대로"), &FKbuPractice::Against, TEXT("drill1")), Plan.Against);
	}
	else
	{
		Plan.Against = PlayerId();
	}
	Art = TEXT("field_soft.jpg");
	return Full(Split(Left, Right, 700));
}

TSharedRef<SWidget> SKbuUi::PracticeCard()
{
	UKbuSession* S = Session;
	const bool bBat = S->Practice()->bBatting;
	auto Share = [](int32 Part, int32 Whole) { return Whole > 0 ? FString::Printf(TEXT("%.0f%%"), 100.0 * Part / Whole) : FString(TEXT("-")); };
	auto First = [S, bBat, Share]
	{
		const FKbuPracticeScore P = S->PracticeScore();
		return bBat ? FString::Printf(TEXT("타석 %d   안타 %d   홈런 %d   삼진 %d   볼넷 %d"), P.Batters, P.Hits, P.Homers, P.Strikeouts, P.Walks)
					: FString::Printf(TEXT("투구 %d   스트라이크 %s   삼진 %d   볼넷 %d   안타 %d"), P.Pitches, *Share(P.Strikes, P.Pitches), P.Strikeouts, P.Walks, P.Hits);
	};
	auto Second = [S, bBat, Share]
	{
		const FKbuSkill K = S->PracticeSkill();
		if (bBat)
		{
			const FKbuPracticeScore P = S->PracticeScore();
			const double Lean = K.Swings > 0 ? K.SignedMs / K.Swings : 0.0;
			return FString::Printf(TEXT("스윙 %d   맞힌 공 %s   정타 타이밍 %s   가장 빠른 타구 %.0fkm/h\n"), K.Swings, *Share(P.Contacts, P.Contacts + P.Misses), *Share(K.OnTime, K.Swings), P.BestKmh) +
				(K.Swings > 0 ? FString::Printf(TEXT("타이밍이 평균 %.0fms 어긋남%s"), K.OffMs / K.Swings, Lean < -8.0 ? TEXT(" (빠른 편)") : Lean > 8.0 ? TEXT(" (늦은 편)") : TEXT("")) : FString(TEXT("공이 홈에 닿는 순간에 맞춰 치세요")));
		}
		return S->PitchKind == 3 ? FString(TEXT("클래식은 미터가 없습니다"))
			: K.Pitches > 0 ? FString::Printf(TEXT("투구 정확도 평균 %.0f%%   직전 %.0f%%"), 100.0 * K.Quality / K.Pitches, 100.0 * K.LastQuality) : S->PitchKind == 2 ? FString(TEXT("모양을 따라 그린 뒤 고리가 맞을 때 아래로 당기세요")) : FString(TEXT("초록 칸에서 멈추세요"));
	};
	TSharedRef<SVerticalBox> Box = SNew(SVerticalBox);
	Box->AddSlot().AutoHeight()[Text(bBat ? TEXT("타격 연습") : TEXT("투구 연습"), 14, KbuGold, true)];
	Box->AddSlot().AutoHeight().Padding(0, 4)[Live(First, 12)];
	Box->AddSlot().AutoHeight().Padding(0, 0, 0, 6)[Live(Second, 12)];
	if (bBat)
	{
		Box->AddSlot().AutoHeight()[Choice(TEXT("타격 방식"), {TEXT("타이밍만"), TEXT("커서 타격"), TEXT("존 타격")}, S->BatKind, [S](int32 I) { S->BatKind = I; S->SettingsChanged(); })];
		Box->AddSlot().AutoHeight()[Choice(TEXT("공 속도"), {TEXT("실제"), TEXT("1.5배 느리게"), TEXT("2배 느리게")}, S->SlowIndex, [S](int32 I) { S->SlowIndex = I; S->SettingsChanged(); })];
	}
	else
	{
		Box->AddSlot().AutoHeight()[Choice(TEXT("투구 방식"), {TEXT("미터 2단계"), TEXT("미터 3단계"), TEXT("핀포인트"), TEXT("클래식")}, S->PitchKind, [S](int32 I) { S->PitchKind = I; S->SettingsChanged(); })];
	}
	return Card(Box, KbuGlass, FMargin(14, 10));
}
// ---------------------------------------------------------------- 구단 운영

// 세로 메뉴의 일곱 묶음과 그 안의 화면들
TArray<TPair<SKbuUi::ETab, FString>> SKbuUi::GroupPages(int32 Group)
{
	switch (Group)
	{
	case 0: return {{ETab::Ready, TEXT("경기 준비")}, {ETab::Lineup, TEXT("라인업과 선발투수")}, {ETab::Modes, TEXT("경기 방식")}};
	case 1: return {{ETab::Roster, TEXT("로스터")}, {ETab::Player, TEXT("선수 기록")}, {ETab::Search, TEXT("선수 찾기")}, {ETab::Compare, TEXT("선수 비교")}, {ETab::Away, TEXT("부상·군 복무")}};
	case 2: return {{ETab::Schedule, TEXT("일정")}};
	case 3: return {{ETab::Market, TEXT("영입·계약")}, {ETab::Transactions, TEXT("거래 기록")}};
	case 4: return {{ETab::Standings, TEXT("순위")}, {ETab::Records, TEXT("기록")}, {ETab::News, TEXT("새 소식")}, {ETab::Honors, TEXT("시상·역대")}};
	case 5: return {{ETab::Desk, TEXT("주요 현안")}, {ETab::Office, TEXT("살림·코치")}};
	default: return {{ETab::Options, TEXT("설정")}};
	}
}

int32 SKbuUi::GroupOf(ETab T)
{
	for (int32 G = 0; G < 6; ++G)
	{
		if (GroupPages(G).ContainsByPredicate([T](const auto& P) { return P.Key == T; }))
		{
			return G;
		}
	}
	return 6;
}

TSharedRef<SWidget> SKbuUi::Franchise()
{
	UKbuSession* S = Session;
	const auto F = S->Franchise();
	if (!F)
	{
		return Title();
	}
	if (F->Advancing())
	{
		Art = TEXT("new_jamsil_day.jpg");
		Mist = 0.25f;
		return Full(SNew(SBox).HAlign(HAlign_Center).VAlign(VAlign_Center)[SNew(SBox).WidthOverride(900)[Paper(SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(0, 0, 0, 14)[Badge(F->Team(), 96)]
			+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)[Text(TEXT("시즌 진행 중"), 34, KbuInk, true)]
			+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(0, 4, 0, 24)[Text(TEXT("우리 경기가 있는 날에는 경기 화면으로 넘어갑니다"), 15, KbuDim)]
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 10)[Spin(TEXT("우리 경기"), {TEXT("직접"), TEXT("관전"), TEXT("결과만")}, S->LiveMode, [S](int32 I) { S->LiveMode = I; S->SettingsChanged(); }, true)]
			+ SVerticalBox::Slot().AutoHeight()[Deed(TEXT("오늘까지만 하고 멈추기"), [F] { F->CancelAdvance(); }, true, true)])]]);
	}
	TSharedPtr<SWidget> Page;
	switch (Tab)
	{
	case ETab::Roster: Page = Roster(); break;
	case ETab::Lineup: Page = Lineup(); break;
	case ETab::Schedule: Page = Calendar(); break;
	case ETab::Standings: Page = Standings(); break;
	case ETab::Records: Page = Records(); break;
	case ETab::Player: Page = PlayerPage(); break;
	case ETab::Transactions: Page = Transactions(); break;
	case ETab::Market:
		if (MarketKind == 0 && !World().AiHandles(F->Team(), 1))
		{
			return TradeDesk();
		}
		Page = Market();
		break;
	case ETab::Honors: Page = Honors(); break;
	case ETab::Office: Page = Office(); break;
	case ETab::Search: Page = Search(); break;
	case ETab::Away: Page = Absent(); break;
	case ETab::Compare: Page = Compare(); break;
	case ETab::News: Page = NewsPage(); break;
	case ETab::Desk: Page = Desk(); break;
	case ETab::Modes: return Modes();
	case ETab::Ready: return Ready();
	case ETab::Options: return Help();
	default: return Home();
	}
	// 배경은 화면의 쓰임에 맞춘다
	switch (Tab)
	{
	case ETab::Roster:
	case ETab::Player:
	case ETab::Search:
	case ETab::Compare:
	case ETab::Away: Art = TEXT("locker_soft.jpg"); break;
	case ETab::Schedule:
	case ETab::Honors: Art = TEXT("field_soft.jpg"); break;
	case ETab::Market:
	case ETab::Transactions: Art = TEXT("desk.jpg"); break;
	case ETab::News:
	case ETab::Desk:
	case ETab::Office: Art = TEXT("paper.jpg"); break;
	default: Art = TEXT("metal.jpg"); break;
	}
	const bool bMany = GroupPages(GroupOf(Tab)).Num() > 1;
	return Full(SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 16)[Header()]
			+ SVerticalBox::Slot().FillHeight(1.0f)[Page.ToSharedRef()],
		Tab == ETab::Market && MarketKind == 1 && !LeftMore.IsEmpty() ? TArray<TPair<EKbuPad, FString>>{{EKbuPad::Next, TEXT("포지션")}} : bMany ? TArray<TPair<EKbuPad, FString>>{{EKbuPad::Next, TEXT("옆 화면")}} : TArray<TPair<EKbuPad, FString>>());
}

// 선발투수인가: 올해 나온 방식대로, 아직 안 나왔으면 체력으로
bool SKbuUi::Starter(PlayerId Id) const
{
	const auto* R = Session->Franchise()->Report().Find(Id);
	return R && R->pit.g > 0 ? R->pit.gs * 2 >= R->pit.g : World().Pack().GetPlayer(Id).Pit(kbu::domain::PitAttr::Sta) >= 55;
}

// 포지션 이름과 나이
FString SKbuUi::Job(PlayerId Id) const
{
	using namespace kbu::domain;
	const TCHAR* Names[] = {TEXT("투수"), TEXT("포수"), TEXT("1루수"), TEXT("2루수"), TEXT("3루수"), TEXT("유격수"), TEXT("좌익수"), TEXT("중견수"), TEXT("우익수"), TEXT("지명타자")};
	const auto& Pl = World().Pack().GetPlayer(Id);
	return FString::Printf(TEXT("%s, %d세"), Pl.CanPitch() ? (Starter(Id) ? TEXT("선발투수") : TEXT("불펜투수")) : Names[PositionIndex(Pl.primaryPosition)], World().Age(Id, World().State().year));
}

// 선수 한 명의 띠: 이름, 포지션과 나이, OVR. 고르면 오른쪽에 자세히 나온다
SKbuUi::FBand SKbuUi::Man(PlayerId Id, bool bClub)
{
	FBand B;
	const auto& W = World();
	B.Who = Id;
	B.Name = KbuToFString(W.Pack().GetPlayer(Id).nameKo);
	B.Sub = Job(Id);
	B.Num = FString::FromInt(W.Overall(Id));
	B.Click = [this, Id] { OpenPlayer(Id); };
	if (bClub)
	{
		B.Club = W.GetPerson(Id).org;
	}
	return B;
}

// 올해 기록을 짧게
FString SKbuUi::YearLine(PlayerId Id) const
{
	const auto* R = Session->Franchise()->Report().Find(Id);
	if (World().Pack().GetPlayer(Id).CanPitch())
	{
		return R && R->pit.bf > 0 ? FString::Printf(TEXT("%d경기 %d승 %d패 %.2f"), R->pit.g, R->pit.w, R->pit.l, R->pit.Era()) : FString();
	}
	return R && R->bat.pa > 0 ? FString::Printf(TEXT("%d경기 %.3f %d홈런"), R->bat.g, R->bat.Avg(), R->bat.hr) : FString();
}

const TCHAR* const MenuNames[] = {TEXT("다음 경기"), TEXT("선수단"), TEXT("일정 진행"), TEXT("이적 시장"), TEXT("리그"), TEXT("구단 운영"), TEXT("설정")};

TSharedRef<SWidget> SKbuUi::Header()
{
	const auto F = Session->Franchise();
	const auto& W = World();
	FString Line = TeamName(F->Team());
	for (const auto& R : W.Standings(0))
	{
		if (R.team == F->Team() && Tab != ETab::Honors)
		{
			Line += FString::Printf(TEXT(", %d위 %d승 %d패 %d무"), R.displayRank, R.wins, R.losses, R.ties);
		}
	}
	Line += TEXT(", ") + DayKo(W.State().date, true);
	const auto Pages = GroupPages(GroupOf(Tab));
	TSharedRef<SHorizontalBox> Tabs = SNew(SHorizontalBox);
	for (const auto& [To, Name] : Pages)
	{
		if (Tab == To)
		{
			Tabs->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(Tabs->NumSlots() > 0 ? 12 : 0, 0, 12, 0)[Text(Name, 30, KbuInk, true)];
		}
		else
		{
			Tabs->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(0, 6, 0, 0)[Word(Name, [this, T = To] { Open(T); })];
		}
	}
	return SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0, 0, 20, 0)[Badge(F->Team(), 66)]
		+ SHorizontalBox::Slot().FillWidth(1.0f).VAlign(VAlign_Center)[SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight()[Tabs]
			+ SVerticalBox::Slot().AutoHeight()[Text(Line, 15, KbuDim)]];
}

// 우리 구단이 아직 답하지 않은 것
std::vector<const kbu::universe::PendingDecision*> SKbuUi::Waiting() const
{
	std::vector<const kbu::universe::PendingDecision*> Out;
	for (const auto& D : World().State().decisions)
	{
		if (D.team == Session->Franchise()->Team() && D.answer < 0)
		{
			Out.push_back(&D);
		}
	}
	return Out;
}

// 다음 경기 판의 내용. 글자는 흰색이라 어두운 판 위에 놓는다
TSharedRef<SWidget> SKbuUi::NextGame()
{
	const auto F = Session->Franchise();
	const auto& W = World();
	const FLinearColor Soft = Hex(0xC3CBD4);
	const auto* G = W.NextGameOf(F->Team());
	if (!G)
	{
		return SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight()[Text(TEXT("다음 경기"), 14, Soft)]
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 8, 0, 0)[Text(TEXT("남은 경기가 없습니다"), 20, FLinearColor::White, true)];
	}
	const auto Table_ = W.Standings(0);
	auto Row = [&](TeamId T)
	{
		FString Record;
		for (const auto& R : Table_)
		{
			Record = R.team == T ? FString::Printf(TEXT("%d승 %d패"), R.wins, R.losses) + (R.ties > 0 ? FString::Printf(TEXT(" %d무"), R.ties) : FString()) : Record;
		}
		return SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[SNew(SBox).WidthOverride(82)[Badge(T, 56)]]
			+ SHorizontalBox::Slot().FillWidth(1.0f).VAlign(VAlign_Center).Padding(14, 0, 0, 0)[Text(KbuToFString(W.Pack().GetTeam(T).shortName), 25, FLinearColor::White, true)]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[Text(Record, 19, Hex(0xE4E8ED), true)];
	};
	auto Line = [&Soft](const FString& Name, const FString& Value)
	{
		return SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().FillWidth(1.0f).VAlign(VAlign_Center)[Text(Name, 14, Soft)]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[Text(Value, 15, FLinearColor::White)];
	};
	// 선발투수: 로테이션을 직접 정했으면 순서대로 나온다. AI 로테이션은 경기 날 정해진다
	FString Arm = TEXT("경기 날 정해집니다");
	if (const auto* U = W.User(F->Team()); U && !U->aiGame && !U->rotation.empty())
	{
		const auto& Played = W.State().teamGamesThisSeason;
		const auto It = Played.find(F->Team().value);
		const PlayerId Id = U->rotation[static_cast<std::size_t>(It == Played.end() ? 0 : It->second) % U->rotation.size()];
		const auto* R = F->Report().Find(Id);
		Arm = PlayerName(Id) + (R && R->pit.bf > 0 ? FString::Printf(TEXT("  %.2f"), R->pit.Era()) : FString());
	}
	const TeamId Them = G->home == F->Team() ? G->away : G->home;
	int32 Wins = 0;
	int32 Losses = 0;
	int32 Ties = 0;
	for (const auto& R : W.State().games)
	{
		if (R.league != 0 || R.type != kbu::league::GameType::Regular || !((R.home == F->Team() && R.away == Them) || (R.away == F->Team() && R.home == Them)))
		{
			continue;
		}
		const int32 Edge = R.home == F->Team() ? R.homeRuns - R.awayRuns : R.awayRuns - R.homeRuns;
		++(R.tie ? Ties : Edge > 0 ? Wins : Losses);
	}
	const FString Past = Wins + Losses + Ties == 0 ? FString(TEXT("첫 만남")) : FString::Printf(TEXT("%d승 %d패"), Wins, Losses) + (Ties > 0 ? FString::Printf(TEXT(" %d무"), Ties) : FString());
	return SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight()[Text(DayKo(G->date, false) + TEXT(", ") + KbuToFString(W.Pack().GetStadium(W.Pack().GetTeam(G->home).homeStadium).nameKo), 14, Soft)]
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 10, 0, 0)[Row(G->away)]
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 6, 0, 0)[Row(G->home)]
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 14, 0, 12)[SNew(SBox).HeightOverride(1)[SNew(SImage).Image(White()).ColorAndOpacity(FLinearColor(1, 1, 1, 0.2f))]]
		+ SVerticalBox::Slot().AutoHeight()[Line(TEXT("우리 선발투수"), Arm)]
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 6, 0, 0)[Line(TEXT("올 시즌 상대 전적"), Past)];
}

TSharedRef<SWidget> SKbuUi::Home()
{
	UKbuSession* S = Session;
	const auto F = S->Franchise();
	const auto& W = World();
	const FLinearColor Soft = Hex(0xC3CBD4);
	const auto Asks = Waiting();

	int32 Hurt = 0;
	for (const PlayerId Id : W.OrgPlayers(F->Team()))
	{
		Hurt += W.State().people[Id.value].injury.Active(W.State().date) ? 1 : 0;
	}
	const TTuple<const TCHAR*, FString, ETab> Items[] = {
		{TEXT("라인업, 선발투수, 경기 시작"), FString(), ETab::Ready},
		{TEXT("로스터, 부상 선수, 선수 찾기"), Hurt > 0 ? FString::Printf(TEXT("부상 %d"), Hurt) : FString(), ETab::Roster},
		{TEXT("하루, 일주일, 시즌 끝까지 넘기기"), FString(), ETab::Schedule},
		{TEXT("트레이드, FA, 연봉, 드래프트"), !Asks.empty() ? FString::Printf(TEXT("제안 %d"), static_cast<int32>(Asks.size())) : FString(), ETab::Market},
		{TEXT("순위, 기록, 새 소식, 시상"), FString(), ETab::Standings},
		{TEXT("주요 현안, 맡길 일, 살림과 코치"), FString(), ETab::Desk},
		{TEXT("조작 방식, 화면, 소리, 저장"), FString(), ETab::Options}};
	TSharedRef<SVerticalBox> Menu = SNew(SVerticalBox);
	for (int32 I = 0; I < 7; ++I)
	{
		const auto& [Sub, Count, To] = Items[I];
		Menu->AddSlot().AutoHeight()[MenuItem(MenuNames[I], Sub, Count, [this, T = To] { Open(T); }, 86, I == 0)];
	}

	TSharedRef<SVerticalBox> Side_ = SNew(SVerticalBox);
	auto Add = [&Side_](TSharedRef<SWidget> One) { Side_->AddSlot().AutoHeight().Padding(0, 2, 0, 0)[SNew(SBox).WidthOverride(524)[One]]; };
	auto Wrapped = [](const FString& Words, int32 Size, const FLinearColor& Color, bool bBold) { return SNew(STextBlock).Text(FText::FromString(Words)).Font(Font(Size, bBold)).ColorAndOpacity(Color).AutoWrapText(true); };
	if (HomeSide == 0)
	{
		Add(Tile(TEXT("경기"), [this] { Open(ETab::Ready); }, NextGame()));
		// 주요 현안: 답해야 할 제안, 없으면 가장 최근의 우리 구단 소식
		TSharedRef<SVerticalBox> Issue = SNew(SVerticalBox);
		Issue->AddSlot().AutoHeight()[SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().FillWidth(1.0f)[Text(TEXT("주요 현안"), 14, Soft)]
			+ SHorizontalBox::Slot().AutoWidth()[Text(Asks.empty() ? FString() : FString::Printf(TEXT("%d건"), static_cast<int32>(Asks.size())), 14, Soft)]];
		if (Asks.empty())
		{
			Issue->AddSlot().AutoHeight().Padding(0, 6, 0, 0)[Text(TEXT("지금 답할 일이 없습니다"), 16, FLinearColor::White, true)];
		}
		else
		{
			const auto& D = *Asks.front();
			const int32 Left = D.deadline - W.State().date;
			Issue->AddSlot().AutoHeight().Padding(0, 6, 0, 0)[SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[SNew(SBox).WidthOverride(82)[Badge(D.other, 52)]]
				+ SHorizontalBox::Slot().FillWidth(1.0f).VAlign(VAlign_Center).Padding(14, 0, 0, 0)[SNew(SVerticalBox)
					+ SVerticalBox::Slot().AutoHeight()[D.kind == "trade_offer" && D.other.IsValid() ? Text(KbuToFString(W.Pack().GetTeam(D.other).shortName) + TEXT("의 트레이드 제안"), 18, FLinearColor::White, true) : Wrapped(KbuToFString(D.text), 14, FLinearColor::White, true)]
					+ SVerticalBox::Slot().AutoHeight()[Text(Left <= 0 ? FString(TEXT("오늘까지 답해야 합니다")) : Left == 1 ? FString(TEXT("내일까지 답해야 합니다")) : FString::Printf(TEXT("%d일 안에 답해야 합니다"), Left), 14, Soft)]]];
		}
		Add(Tile(TEXT("현안"), [this] { Open(ETab::Desk); }, Issue));
		// 순위: 앞의 세 팀. 우리 구단이 그 아래면 세 번째 줄에 우리 구단
		TSharedRef<SVerticalBox> Ranks = SNew(SVerticalBox);
		Ranks->AddSlot().AutoHeight().Padding(0, 0, 0, 4)[Text(TEXT("순위"), 14, Soft)];
		const auto Rows = W.Standings(0);
		std::vector<const kbu::league::StandingRow*> Top;
		for (const auto& R : Rows)
		{
			if (Top.size() < 3)
			{
				Top.push_back(&R);
			}
			else if (R.team == F->Team())
			{
				Top.back() = &R;
			}
		}
		for (const auto* R : Top)
		{
			const FLinearColor Ink = R->team == F->Team() ? Hex(0xFFCF57) : FLinearColor::White;
			Ranks->AddSlot().AutoHeight().Padding(0, 3)[SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[SNew(SBox).WidthOverride(34)[Text(FString::FromInt(R->displayRank), 16, Ink, true)]]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[SNew(SBox).WidthOverride(60).HAlign(HAlign_Left)[Badge(R->team, 32)]]
				+ SHorizontalBox::Slot().FillWidth(1.0f).VAlign(VAlign_Center)[Text(KbuToFString(W.Pack().GetTeam(R->team).shortName), 16, Ink, R->team == F->Team())]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[Text(FString::Printf(TEXT("%d승 %d패"), R->wins, R->losses), 16, Ink, true)]];
		}
		Add(Tile(TEXT("순위판"), [this] { Open(ETab::Standings); }, Ranks));
	}
	else if (HomeSide == 1)
	{
		// 큰 소식: 우리 구단과 리그의 큰 소식, 새것부터
		TSharedRef<SVerticalBox> Heads = SNew(SVerticalBox);
		Heads->AddSlot().AutoHeight().Padding(0, 0, 0, 6)[Text(TEXT("큰 소식"), 14, Soft)];
		const auto& Wire = F->Desk().Items();
		int32 Shown = 0;
		for (auto It = Wire.rbegin(); It != Wire.rend() && Shown < 6; ++It)
		{
			const bool bOurs = std::find(It->teams.begin(), It->teams.end(), F->Team()) != It->teams.end();
			if (It->weight < 2 || (It->weight < 3 && !bOurs))
			{
				continue;
			}
			const auto Day = It->date.ToYmd();
			Heads->AddSlot().AutoHeight().Padding(0, 7)[SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Top)[SNew(SBox).WidthOverride(58).HAlign(HAlign_Left)[Badge(bOurs ? F->Team() : It->teams.empty() ? TeamId() : It->teams.front(), 34)]]
				+ SHorizontalBox::Slot().FillWidth(1.0f)[SNew(SVerticalBox)
					+ SVerticalBox::Slot().AutoHeight()[Wrapped(KbuToFString(It->title), 15, FLinearColor::White, true)]
					+ SVerticalBox::Slot().AutoHeight()[Text(FString::Printf(TEXT("%d월 %d일"), Day.month, Day.day), 12, Soft)]]];
			++Shown;
		}
		if (Shown == 0)
		{
			Heads->AddSlot().AutoHeight()[Text(TEXT("아직 큰 소식이 없습니다"), 16, FLinearColor::White, true)];
		}
		Add(Tile(TEXT("큰 소식"), [this] { NewsScope = 0; Open(ETab::News); }, Heads));
	}
	else
	{
		TSharedRef<SVerticalBox> Log = SNew(SVerticalBox);
		Log->AddSlot().AutoHeight().Padding(0, 0, 0, 6)[Text(TEXT("진행 기록"), 14, Soft)];
		const TArray<FString> Lines = F->Notices();
		for (int32 I = Lines.Num() - 1; I >= FMath::Max(0, Lines.Num() - 10); --I)
		{
			Log->AddSlot().AutoHeight().Padding(0, 4)[Wrapped(Lines[I], 14, FLinearColor::White, false)];
		}
		if (Lines.IsEmpty())
		{
			Log->AddSlot().AutoHeight()[Text(TEXT("아직 기록이 없습니다"), 16, FLinearColor::White, true)];
		}
		Add(Tile(TEXT("진행 기록"), [this] { Open(ETab::Desk); }, Log));
	}
	return Stage(SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[Badge(F->Team(), 92)]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(20, 0, 0, 0)[SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight()[Text(TeamName(F->Team()), 22, KbuInk, true)]
				+ SVerticalBox::Slot().AutoHeight()[Text(DayKo(W.State().date, true), 15, KbuDim)]],
		Menu, Side_, Hints({{EKbuPad::Ok, TEXT("선택")}, {EKbuPad::X, TEXT("하루 진행")}, {EKbuPad::Y, TEXT("주요 현안")}}, {{EKbuPad::Next, TEXT("오른쪽 정보 넘기기")}, {EKbuPad::Menu, TEXT("설정")}}, 86));
}

// 작전판: 양쪽에 두 팀의 타순, 가운데에 Field 쪽의 수비 자리. 경기 준비와 경기 전 소개가 함께 쓴다
TSharedRef<SOverlay> SKbuUi::Tactics(const FCrew& Left, const FCrew& Right, int32 Field)
{
	using namespace kbu::domain;
	const auto Club_ = Session->Franchise(); // 친선 경기에는 올해 기록이 없다
	const auto& Pack = Session->Match() ? Session->Match()->Pack() : World().Pack();
	const TSharedRef<SOverlay> Board = SNew(SOverlay) + SOverlay::Slot()[SNew(SScaleBox).Stretch(EStretch::ScaleToFill)[SNew(SImage).Image(Picture(TEXT("tactic.jpg")))]];
	auto Put = [&Board](float X, float Y, TSharedRef<SWidget> One) { Board->AddSlot().HAlign(HAlign_Left).VAlign(VAlign_Top).Padding(X, Y, 0, 0)[One]; };
	const TCHAR* Places_[] = {TEXT("투수"), TEXT("포수"), TEXT("1루수"), TEXT("2루수"), TEXT("3루수"), TEXT("유격수"), TEXT("좌익수"), TEXT("중견수"), TEXT("우익수"), TEXT("지명타자")};
	auto Rate = [](double V) { return V >= 1.0 ? FString::Printf(TEXT("%.3f"), V) : FString::Printf(TEXT("%.3f"), V).RightChop(1); };
	const FLinearColor Soft = Hex(0x4C5763);
	auto Crew = [&](TeamId T, const std::array<PlayerId, 9>& Who, const std::array<int32, 9>& Where, bool bRight)
	{
		const float X = bRight ? 1435.0f : 103.0f;
		FString Record;
		for (const auto& R : Club_ ? Club_->World().Standings(0) : std::vector<kbu::league::StandingRow>())
		{
			Record = R.team == T ? FString::Printf(TEXT("%d승 %d패"), R.wins, R.losses) + (R.ties > 0 ? FString::Printf(TEXT(" %d무"), R.ties) : FString()) : Record;
		}
		const TSharedRef<SWidget> Words = SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight().HAlign(bRight ? HAlign_Right : HAlign_Left)[Text(KbuToFString(Pack.GetTeam(T).shortName), 25, KbuInk, true)]
			+ SVerticalBox::Slot().AutoHeight().HAlign(bRight ? HAlign_Right : HAlign_Left)[Text(Record, 16, KbuInk, true)];
		TSharedRef<SHorizontalBox> Head = SNew(SHorizontalBox);
		if (bRight)
		{
			Head->AddSlot().FillWidth(1.0f).VAlign(VAlign_Center).Padding(0, 0, 22, 0)[Words];
			Head->AddSlot().AutoWidth().VAlign(VAlign_Center)[Badge(T, 68)];
		}
		else
		{
			Head->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(0, 0, 22, 0)[Badge(T, 68)];
			Head->AddSlot().FillWidth(1.0f).VAlign(VAlign_Center)[Words];
		}
		Put(X, 76, SNew(SBox).WidthOverride(374)[Head]);
		TSharedRef<SVerticalBox> Rows = SNew(SVerticalBox);
		for (int32 K = 0; K < 9; ++K)
		{
			const auto* R = Club_ && Who[K].IsValid() ? Club_->Report().Find(Who[K]) : nullptr;
			Rows->AddSlot().AutoHeight()[SNew(SBox).HeightOverride(58)[SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[SNew(SBox).WidthOverride(42)[Text(FString::FromInt(K + 1), 18, Soft, true)]]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[Text(Who[K].IsValid() ? KbuToFString(Pack.GetPlayer(Who[K]).nameKo) : FString(TEXT("비어 있음")), 17, KbuInk, true)]
				+ SHorizontalBox::Slot().FillWidth(1.0f).VAlign(VAlign_Center).Padding(10, 2, 0, 0)[Text(Places_[FMath::Clamp(Where[K] - 1, 0, 9)], 13, Soft)]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[Text(!Club_ && Who[K].IsValid() ? FString(Pack.GetPlayer(Who[K]).bats == BatSide::Left ? TEXT("좌타") : Pack.GetPlayer(Who[K]).bats == BatSide::Switch ? TEXT("양타") : TEXT("우타")) : R && R->bat.pa > 0 ? Rate(R->bat.Avg()) : FString(TEXT("-")), Club_ ? 18 : 15, KbuInk, Club_.IsValid())]]];
			Rows->AddSlot().AutoHeight()[Rule(Hex(0x17212D, 0.28f))];
		}
		Put(X, 168, SNew(SBox).WidthOverride(374)[Rows]);
	};
	Crew(Left.Team, Left.Who, Left.Where, false);
	Crew(Right.Team, Right.Who, Right.Where, true);

	const FCrew& Nine = Field == 0 ? Left : Right;
	const FVector2D At[] = {{934, 592}, {934, 798}, {1158, 536}, {1040, 416}, {709, 536}, {827, 416}, {671, 256}, {934, 148}, {1196, 256}};
	for (int32 Spot = 1; Spot <= 9; ++Spot)
	{
		PlayerId Who = Spot == 1 ? Nine.Arm : PlayerId();
		for (int32 K = 0; K < 9; ++K)
		{
			Who = Nine.Where[K] == Spot && Spot != 1 ? Nine.Who[K] : Who;
		}
		if (!Who.IsValid())
		{
			continue;
		}
		const bool bArm = Spot == 1;
		Put(At[Spot - 1].X - 90, At[Spot - 1].Y - 9, SNew(SBox).WidthOverride(180)[SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)[SNew(SBox).WidthOverride(19).HeightOverride(19)[SNew(SImage).Image(Ring()).ColorAndOpacity(bArm ? Hex(KbuYellow) : FLinearColor::White)]]
			+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(0, 6, 0, 0)[SNew(SBorder).BorderImage(White()).BorderBackgroundColor(bArm ? FLinearColor::White : Hex(0x1D2832, 0.94f)).Padding(FMargin(14, 5, 14, 7))[Text(PlayerName(Who), 16, bArm ? KbuInk : FLinearColor::White, true)]]]);
	}

	return Board;
}

TSharedRef<SWidget> SKbuUi::Ready()
{
	UKbuSession* S = Session;
	const auto F = S->Franchise();
	const auto& W = World();
	const TeamId Us = F->Team();
	const auto* G = W.NextGameOf(Us);
	if (!G)
	{
		return Full(SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 16)[Header()]
			+ SVerticalBox::Slot().FillHeight(1.0f).HAlign(HAlign_Center).VAlign(VAlign_Center)[SNew(SBox).WidthOverride(980)[Blank(TEXT("올해 남은 경기가 없습니다"), TEXT("일정 진행에서 다음 시즌 개막까지 넘기면 새 일정이 나옵니다."), TEXT("일정 진행으로"), [this] { Open(ETab::Schedule); })]]);
	}
	const TeamId Them = G->home == Us ? G->away : G->home;
	const auto& Report = F->Report();
	LoadLineup();
	std::array<PlayerId, 9> Others{};
	std::array<int32, 9> Spots{};
	Guess(Them, Others, Spots);

	const PlayerId Arm = NextArm();
	const TSharedRef<SOverlay> Board = Tactics({Us, Order, Positions, Arm}, {Them, Others, Spots, PlayerId()}, 0);
	auto Put = [&Board](float X, float Y, TSharedRef<SWidget> One) { Board->AddSlot().HAlign(HAlign_Left).VAlign(VAlign_Top).Padding(X, Y, 0, 0)[One]; };
	const FLinearColor Soft = Hex(0x4C5763);

	const auto* R = Arm.IsValid() ? Report.Find(Arm) : nullptr;
	Put(103, 728, SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight()[Text(TEXT("선발투수"), 13, Soft)]
		+ SVerticalBox::Slot().AutoHeight()[Text(Arm.IsValid() ? PlayerName(Arm) : FString(TEXT("경기 날 정해집니다")), 22, KbuInk, true)]
		+ SVerticalBox::Slot().AutoHeight()[Text(R && R->pit.bf > 0 ? FString::Printf(TEXT("%d승 %d패 %.2f"), R->pit.w, R->pit.l, R->pit.Era()) : FString(), 18, KbuInk, true)]);
	int32 Wins = 0, Losses = 0, Ties = 0;
	for (const auto& Old : W.State().games)
	{
		if (Old.league == 0 && Old.type == kbu::league::GameType::Regular && ((Old.home == Us && Old.away == Them) || (Old.away == Us && Old.home == Them)))
		{
			const int32 Edge = Old.home == Us ? Old.homeRuns - Old.awayRuns : Old.awayRuns - Old.homeRuns;
			++(Old.tie ? Ties : Edge > 0 ? Wins : Losses);
		}
	}
	Put(1435, 728, SNew(SBox).WidthOverride(374)[SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Right)[Text(TEXT("올 시즌 상대 전적"), 13, Soft)]
		+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Right)[Text(Wins + Losses + Ties == 0 ? FString(TEXT("첫 만남")) : FString::Printf(TEXT("%d승 %d패"), Wins, Losses) + (Ties > 0 ? FString::Printf(TEXT(" %d무"), Ties) : FString()), 22, KbuInk, true)]
		+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Right)[Text(TEXT("타순은 지난 경기 기준입니다"), 13, Soft)]]);
	Put(534, 728, SNew(SVerticalBox) // 구장 이름이 길어도 잔디 그림에 닿지 않는 자리
		+ SVerticalBox::Slot().AutoHeight()[Text(DayKo(G->date, false), 13, Soft)]
		+ SVerticalBox::Slot().AutoHeight()[Text(KbuToFString(W.Pack().GetStadium(W.Pack().GetTeam(G->home).homeStadium).nameKo), 18, KbuInk, true)]);

	// 경기 방식 넷. 고르면 바로 시작한다
	const TPair<const TCHAR*, const TCHAR*> Modes[] = {{TEXT("직접 플레이"), TEXT("처음부터 끝까지 직접")}, {TEXT("승부처만 플레이"), TEXT("중요한 순간에만 직접")}, {TEXT("관전"), TEXT("3D 중계로 보기")}, {TEXT("결과만 보기"), TEXT("바로 경기 결과로")}};
	const int32 Now = ModeNow();
	for (int32 I = 0; I < 4; ++I)
	{
		TFunction<void()> Run = [this, I]
		{
			PickMode(I);
			StartNext();
		};
		const TSharedRef<SButton> Button = Click(Run);
		const TWeakPtr<SWidget> Self = Button;
		Button->SetContent(SNew(SBorder).BorderImage(White()).VAlign(VAlign_Center).HAlign(HAlign_Center).Padding(0)
			.BorderBackgroundColor_Lambda([Self] { return FSlateColor(Hot(Self) ? Hex(KbuYellow) : Hex(0xF5F7F9, 0.96f)); })
				[SNew(SVerticalBox)
					+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)[Text(Modes[I].Key, 19, Hex(KbuNavy), true)]
					+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)[Text(Modes[I].Value, 13, Hex(0x3A4754))]]);
		Put(274 + I * 345.6f, 912, SNew(SBox).WidthOverride(336).HeightOverride(82)[Pickable(Button, Run, Modes[I].Key, I == Now)]);
	}
	const bool bToday = G->date == W.State().date;
	return SNew(SVerticalBox)
		+ SVerticalBox::Slot().FillHeight(1.0f)[SNew(SBox).Clipping(EWidgetClipping::ClipToBounds)[Board]]
		+ SVerticalBox::Slot().AutoHeight()[Hints({{EKbuPad::Ok, TEXT("경기 시작")}, {EKbuPad::Back, TEXT("뒤로")}}, {{EKbuPad::Menu, TEXT("경기 방식 자세히")}, {EKbuPad::Next, TEXT("라인업과 선발투수 변경")}}, 86, bToday ? FString() : DayKo(G->date, false) + TEXT("까지 저절로 넘어갑니다"))];
}

// 우리 다음 선발투수. 로테이션을 직접 정했으면 순서대로 나온다. AI 로테이션은 경기 날 정해져 빈 값
// 0 직접, 1 승부처만, 2 관전, 3 결과만
int32 SKbuUi::ModeNow() const
{
	return Session->LiveMode == 0 ? (Session->bClutchOnly ? 1 : 0) : Session->LiveMode + 1;
}

void SKbuUi::PickMode(int32 Mode)
{
	Session->LiveMode = Mode < 2 ? 0 : Mode - 1;
	Session->bClutchOnly = Mode < 2 ? Mode == 1 : Session->bClutchOnly;
	const FString Ready_ = FString::Printf(TEXT("%d-%d-"), static_cast<int32>(EKbuScreen::Franchise), static_cast<int32>(ETab::Ready)); // 경기 준비로 돌아가면 새로 고른 방식이 노랗게 보이도록
	for (auto It = Places.CreateIterator(); It; ++It)
	{
		if (It->Key.StartsWith(Ready_))
		{
			It.RemoveCurrent();
		}
	}
	Session->SettingsChanged();
}

void SKbuUi::StartNext()
{
	Session->bShowResult = ModeNow() == 3;
	Session->Advance(EKbuAdvance::NextGame);
}

// 경기 방식 자세히: 왼쪽에서 고르면 오른쪽에 무엇을 직접 하는지와 그 방식의 조작 설정이 나온다
TSharedRef<SWidget> SKbuUi::Modes()
{
	UKbuSession* S = Session;
	const int32 Now = ModeNow();
	const TCHAR* Names[] = {TEXT("직접 플레이"), TEXT("승부처만 플레이"), TEXT("관전"), TEXT("결과만 보기")};
	const TCHAR* Subs[] = {TEXT("처음부터 끝까지 직접"), TEXT("중요한 순간에만 직접"), TEXT("3D 중계로 보기"), TEXT("바로 경기 결과로")};
	const TCHAR* Whats[] = {
		TEXT("모든 공을 직접 던지고 칩니다. 아래에서 AI에게 맡길 일을 고를 수 있습니다."),
		TEXT("득점권에 주자가 있거나 7회부터 3점 차 안이면 경기를 멈추고 어떻게 할지 묻습니다. 나머지 타석은 AI가 치릅니다."),
		TEXT("두 팀 모두 AI가 맡고, 경기를 중계처럼 봅니다."),
		TEXT("경기를 보지 않고 바로 기록지를 엽니다. 지고 이기는 것은 우리 라인업과 선수 능력으로 정해집니다.")};
	TSharedRef<SVerticalBox> List = SNew(SVerticalBox);
	for (int32 I = 0; I < 4; ++I)
	{
		List->AddSlot().AutoHeight().Padding(0, 0, 0, 6)[Band(SNew(SVerticalBox)
			+ SVerticalBox::Slot().FillHeight(1.0f).VAlign(VAlign_Bottom).Padding(28, 0)[Text(Names[I], 28, KbuInk, true)]
			+ SVerticalBox::Slot().FillHeight(1.0f).VAlign(VAlign_Top).Padding(28, 3)[Text(Subs[I], 18, Hex(0x3A4754))], 145, I == Now ? 3 : 0, [this, I] { PickMode(I); }, Names[I], nullptr, I == Now)];
	}
	TSharedRef<SVerticalBox> Right = SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 16)[Plate(SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight()[Text(Names[Now], 32, KbuInk, true)]
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 6, 0, 0)[Wrap(Whats[Now], 18, Hex(0x3A4754))], FMargin(28, 20))];
	if (Now >= 2) // 고를 설정이 적은 방식은 무엇을 볼 수 있는지 적는다
	{
		const TArray<TPair<FString, FString>> Rows = Now == 2
			? TArray<TPair<FString, FString>>{{TEXT("보는 속도"), TEXT("1배, 2배, 4배로 바꿀 수 있습니다")}, {TEXT("다음 타석"), TEXT("지금 타석을 빨리 넘깁니다")}, {TEXT("다시보기"), TEXT("직전 타석의 마지막 공을 다시 봅니다")}, {TEXT("AI에게 맡기기"), TEXT("남은 경기를 빨리 끝까지 넘깁니다")}}
			: TArray<TPair<FString, FString>>{{TEXT("이닝별 점수"), TEXT("두 팀의 점수, 안타, 실책")}, {TEXT("선수 기록"), TEXT("타자와 투수가 오늘 남긴 기록")}, {TEXT("하이라이트"), TEXT("홈런과 득점 장면을 3D로 다시 보기")}, {TEXT("문자 중계"), TEXT("첫 타석부터 마지막 타석까지")}};
		TSharedRef<SVerticalBox> Box = SNew(SVerticalBox) + SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 10)[Text(Now == 2 ? TEXT("보면서 할 수 있는 일") : TEXT("바로 볼 수 있는 것"), 22, KbuInk, true)] + SVerticalBox::Slot().AutoHeight()[Rule(Hex(KbuNavy), 2)];
		for (const auto& [Name, What] : Rows)
		{
			Box->AddSlot().AutoHeight()[SNew(SBox).HeightOverride(74)[SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[SNew(SBox).WidthOverride(250)[Text(Name, 20, KbuInk, true)]]
				+ SHorizontalBox::Slot().FillWidth(1.0f).VAlign(VAlign_Center)[Cut(What, 18, KbuDim)]]];
			Box->AddSlot().AutoHeight()[Rule(Hex(0xD5DBE1))];
		}
		Right->AddSlot().AutoHeight().Padding(0, 0, 0, 14)[Plate(Box, FMargin(28, 22, 28, 18))];
	}
	auto Add = [&Right](const FString& Name, const TArray<FString>& Values, int32 Chosen, TFunction<void(int32)> Pick)
	{
		Right->AddSlot().AutoHeight().Padding(0, 0, 0, 6)[Spin(Name, Values, Chosen, MoveTemp(Pick), true, 260)];
	};
	if (Now < 2)
	{
		auto Flag = [&](const TCHAR* Name, bool* On) { Add(Name, {TEXT("AI에게 맡김"), TEXT("직접")}, *On ? 1 : 0, [S, On](int32 I) { *On = I == 1; S->SettingsChanged(); }); };
		Flag(TEXT("투구"), &S->bPitch);
		if (S->bPitch)
		{
			Add(TEXT("투구 방식"), {TEXT("미터 2단계"), TEXT("미터 3단계"), TEXT("핀포인트"), TEXT("클래식")}, S->PitchKind, [S](int32 I) { S->PitchKind = I; S->SettingsChanged(); });
		}
		Flag(TEXT("타격"), &S->bBat);
		if (S->bBat)
		{
			Add(TEXT("타격 방식"), {TEXT("타이밍만"), TEXT("커서 타격"), TEXT("존 타격")}, S->BatKind, [S](int32 I) { S->BatKind = I; S->SettingsChanged(); });
			Add(TEXT("타격 때 공 속도"), {TEXT("실제 속도"), TEXT("1.5배 느리게"), TEXT("2배 느리게")}, S->SlowIndex, [S](int32 I) { S->SlowIndex = I; S->SettingsChanged(); });
		}
		Flag(TEXT("작전과 선수 교체"), &S->bTactics);
		Flag(TEXT("주루"), &S->bRunning);
	}
	if (Now == 1)
	{
		Add(TEXT("승부처가 아닌 타석"), {TEXT("빨리 넘김"), TEXT("3D로 보기")}, S->bClutchWatch ? 1 : 0, [S](int32 I) { S->bClutchWatch = I == 1; S->SettingsChanged(); });
	}
	if (Now < 3)
	{
		Add(TEXT("경기 전 소개"), {TEXT("끔"), TEXT("켬")}, S->bShowIntro ? 1 : 0, [S](int32 I) { S->bShowIntro = I == 1; S->SettingsChanged(); });
	}
	List->AddSlot().FillHeight(1.0f)[SNullWidget::NullWidget];
	List->AddSlot().AutoHeight().Padding(0, 0, 0, 18)[SNew(SBox).HeightOverride(84)[Deed(TEXT("경기 시작"), [this] { StartNext(); }, true)]];
	const auto& W = World();
	const auto* G = W.NextGameOf(S->Franchise()->Team());
	const FString Next = G ? DayKo(G->date, false) + TEXT(",  ") + KbuToFString(W.Pack().GetTeam(G->away).shortName) + TEXT(" 대 ") + KbuToFString(W.Pack().GetTeam(G->home).shortName) : FString(TEXT("남은 경기가 없습니다"));
	Art = TEXT("metal.jpg");
	return Full(Split(SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight()[Text(TEXT("경기 방식"), 34, KbuInk, true)]
			+ SVerticalBox::Slot().AutoHeight().Padding(2, 2, 0, 24)[Text(Next, 18, Hex(0x4C5763))]
			+ SVerticalBox::Slot().FillHeight(1.0f)[List], SNew(SBox).Padding(FMargin(0, 16, 0, 0)).VAlign(VAlign_Top)[Right], 620),
		{{EKbuPad::X, TEXT("경기 시작")}, {EKbuPad::Next, TEXT("옆 화면")}});
}

// ---------------------------------------------------------------- 경기 전 소개

void SKbuUi::TurnIntro(int32 By)
{
	IntroTime = 0.0f;
	if (IntroPage + By > 2)
	{
		Session->EndIntro();
		return;
	}
	IntroPage = FMath::Max(IntroPage + By, 0);
	Session->Touch();
}

FString SKbuUi::IntroName() const
{
	const auto F = Session->Franchise();
	if (!F)
	{
		return TEXT("친선 경기");
	}
	// 진행 스레드는 우리 경기가 끝날 때까지 멈춰 있어 읽어도 된다
	const auto& W = F->World();
	const auto* G = W.NextGameOf(F->Team());
	if (!G || G->type == kbu::league::GameType::Regular)
	{
		return G && G->doubleheader > 0 ? FString::Printf(TEXT("정규시즌, 더블헤더 %d차전"), G->doubleheader) : FString(TEXT("정규시즌"));
	}
	for (const auto& R : W.Pack().leagues[0].postseason.rounds)
	{
		if (R.id == G->roundId)
		{
			return KbuToFString(R.nameKo) + (R.maxGames > 1 && G->seriesGame > 0 ? FString::Printf(TEXT(" %d차전"), G->seriesGame) : FString());
		}
	}
	return TEXT("순위 결정전");
}

FString SKbuUi::IntroPlace() const
{
	const auto F = Session->Franchise();
	const auto Match = Session->Match();
	const auto& Pack = Match->Pack();
	const auto& Park = Pack.GetStadium(Pack.GetTeam(Match->Setup().home.team).homeStadium);
	FString Out = F ? DayKo(F->World().State().date, false) + TEXT(",  ") : FString();
	Out += KbuToFString(Park.nameKo) + (Session->bNight ? TEXT(",  밤 경기") : TEXT(",  낮 경기"));
	return Park.roof == kbu::domain::Roof::Dome ? Out : Out + FString::Printf(TEXT(",  %.0f도"), Match->Replay().Start().temperatureC);
}

TSharedRef<SWidget> SKbuUi::Intro()
{
	std::array<FCrew, 2> Crews;
	int32 Known = 0;
	const auto Match = Session->Match();
	for (const GameEvent& E : Match->Replay().ShownEvents())
	{
		if (E.type == EventType::LineupSet)
		{
			const auto& D = std::get<LineupData>(E.data);
			FCrew& C = Crews[D.team == kAway ? 0 : 1];
			C.Arm = D.pitcher;
			for (int32 K = 0; K < 9; ++K)
			{
				C.Who[K] = D.order[K];
				C.Where[K] = static_cast<int32>(D.positions[K]);
			}
			++Known;
		}
	}
	Crews[0].Team = Match->Setup().away.team;
	Crews[1].Team = Match->Setup().home.team;
	TSharedRef<SWidget> Page = Known < 2 ? StaticCastSharedRef<SWidget>(SNew(SImage).Image(White()).ColorAndOpacity(Hex(0xD9E0E7))) : IntroPage == 0 ? IntroTeams(Crews) : IntroPage == 1 ? IntroArms(Crews) : IntroOrder(Crews);
	// 장면 셋의 진행 줄
	TSharedRef<SHorizontalBox> Steps = SNew(SHorizontalBox);
	for (int32 I = 0; I < 3; ++I)
	{
		Steps->AddSlot().FillWidth(1.0f).Padding(0, 0, I < 2 ? 6 : 0, 0)[SNew(SOverlay)
			+ SOverlay::Slot()[SNew(SImage).Image(White()).ColorAndOpacity(Hex(0xB9C2CB))]
			+ SOverlay::Slot()[SNew(SImage).Image(White()).ColorAndOpacity(Hex(KbuYellow)).RenderTransformPivot(FVector2D(0, 0))
				.RenderTransform_Lambda([this, I]() -> TOptional<FSlateRenderTransform> { return FSlateRenderTransform(FScale2D(I < IntroPage || IntroPage == 2 ? 1.0f : I > IntroPage ? 0.0f : FMath::Clamp(IntroTime / IntroSec, 0.0f, 1.0f), 1.0f)); })]];
	}
	TArray<TPair<EKbuPad, FString>> Keys = {{EKbuPad::Ok, IntroPage < 2 ? TEXT("다음") : TEXT("경기 시작")}};
	if (IntroPage < 2)
	{
		Keys.Add({EKbuPad::Back, TEXT("소개 건너뛰기")});
	}
	return SNew(SVerticalBox)
		+ SVerticalBox::Slot().FillHeight(1.0f)[SNew(SBox).Clipping(EWidgetClipping::ClipToBounds)[Page]]
		+ SVerticalBox::Slot().AutoHeight()[SNew(SBox).HeightOverride(6)[SNew(SBorder).BorderImage(White()).BorderBackgroundColor(Hex(0xF0F3F6)).Padding(0)[Steps]]]
		+ SVerticalBox::Slot().AutoHeight()[Hints(Keys, {{EKbuPad::Next, TEXT("장면 넘기기")}}, 86)];
}

// 첫 장면: 두 팀
TSharedRef<SWidget> SKbuUi::IntroTeams(const std::array<FCrew, 2>& Crews)
{
	using namespace kbu::domain;
	const auto F = Session->Franchise();
	const auto& Pack = Session->Match()->Pack();
	TArray<TTuple<FString, FString, FString>> Lines; // 왼쪽 값, 이름, 오른쪽 값
	FString Records[2];
	if (F)
	{
		const auto& W = F->World();
		kbu::league::StandingRow Rows[2];
		for (const auto& R : W.Standings(0))
		{
			for (int32 K = 0; K < 2; ++K)
			{
				Rows[K] = R.team == Crews[K].Team ? R : Rows[K];
			}
		}
		auto Score = [](int32 A, int32 B, int32 C) { return FString::Printf(TEXT("%d승 %d패"), A, B) + (C > 0 ? FString::Printf(TEXT(" %d무"), C) : FString()); };
		for (int32 K = 0; K < 2; ++K)
		{
			Records[K] = Rows[K].Games() > 0 ? FString::Printf(TEXT("%d위  "), Rows[K].displayRank) + Score(Rows[K].wins, Rows[K].losses, Rows[K].ties) : FString(TEXT("시즌 첫 경기"));
		}
		int32 Won[2] = {};
		int32 Tied = 0;
		for (const auto& G : W.State().games)
		{
			const bool bSame = G.away == Crews[0].Team && G.home == Crews[1].Team;
			if (G.league == 0 && G.type == kbu::league::GameType::Regular && (bSame || (G.home == Crews[0].Team && G.away == Crews[1].Team)))
			{
				++(G.tie ? Tied : Won[(G.awayRuns > G.homeRuns) == bSame ? 0 : 1]);
			}
		}
		if (Won[0] + Won[1] + Tied > 0)
		{
			Lines.Add({Score(Won[0], Won[1], Tied), TEXT("올 시즌 맞대결"), Score(Won[1], Won[0], Tied)});
		}
		if (Rows[0].Games() > 0 && Rows[1].Games() > 0)
		{
			Lines.Add({Score(Rows[0].last10W, Rows[0].last10L, Rows[0].last10T), TEXT("최근 10경기"), Score(Rows[1].last10W, Rows[1].last10L, Rows[1].last10T)});
			auto Streak = [](const kbu::league::StandingRow& R) { const FString S = KbuToFString(R.streak); return S.IsEmpty() ? FString(TEXT("-")) : S.StartsWith(TEXT("1")) && S.Len() == 2 ? S : S.Left(S.Len() - 1) + TEXT("연") + S.Right(1); };
			Lines.Add({Streak(Rows[0]), TEXT("지금 흐름"), Streak(Rows[1])});
			auto Per = [](int32 Runs, const kbu::league::StandingRow& R) { return FString::Printf(TEXT("%.1f점"), static_cast<double>(Runs) / R.Games()); };
			Lines.Add({Per(Rows[0].runsFor, Rows[0]), TEXT("경기당 득점"), Per(Rows[1].runsFor, Rows[1])});
			Lines.Add({Per(Rows[0].runsAgainst, Rows[0]), TEXT("경기당 실점"), Per(Rows[1].runsAgainst, Rows[1])});
		}
	}
	if (Lines.IsEmpty()) // 기록이 없으면 오늘 나오는 타자들의 능력
	{
		auto Mean = [&](int32 K, TFunction<int32(const Player&)> Of)
		{
			int32 Sum = 0;
			for (const PlayerId Id : Crews[K].Who)
			{
				Sum += Of(Pack.GetPlayer(Id));
			}
			return FString::FromInt(FMath::RoundToInt(Sum / 9.0));
		};
		const TPair<const TCHAR*, TFunction<int32(const Player&)>> Kinds[] = {{TEXT("타선 정확"), [](const Player& P) { return (P.Bat(BatAttr::ConL) + P.Bat(BatAttr::ConR)) / 2; }}, {TEXT("타선 장타"), [](const Player& P) { return (P.Bat(BatAttr::PowL) + P.Bat(BatAttr::PowR)) / 2; }},
			{TEXT("타선 선구"), [](const Player& P) { return P.Bat(BatAttr::Eye); }}, {TEXT("주력"), [](const Player& P) { return P.Bat(BatAttr::Spd); }}, {TEXT("수비"), [](const Player& P) { return P.Bat(BatAttr::FldRange); }}};
		for (const auto& [Name, Of] : Kinds)
		{
			Lines.Add({Mean(0, Of), Name, Mean(1, Of)});
		}
	}
	auto Half = [&](int32 K)
	{
		const TeamId T = Crews[K].Team;
		const EHorizontalAlignment Side_ = K == 0 ? HAlign_Right : HAlign_Left;
		const TSharedRef<SWidget> Words = SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight().HAlign(Side_)[Text(K == 0 ? TEXT("원정") : TEXT("홈"), 18, KbuDim, true)]
			+ SVerticalBox::Slot().AutoHeight().HAlign(Side_)[Text(KbuToFString(Pack.GetTeam(T).nameKo), 46, KbuInk, true)]
			+ SVerticalBox::Slot().AutoHeight().HAlign(Side_).Padding(0, 4, 0, 0)[Text(Records[K], 23, KbuInk, true)];
		TSharedRef<SHorizontalBox> Box = SNew(SHorizontalBox);
		if (K == 0)
		{
			Box->AddSlot().FillWidth(1.0f).HAlign(HAlign_Center).VAlign(VAlign_Center)[Badge(T, 190)];
			Box->AddSlot().AutoWidth().VAlign(VAlign_Center)[Words];
		}
		else
		{
			Box->AddSlot().AutoWidth().VAlign(VAlign_Center)[Words];
			Box->AddSlot().FillWidth(1.0f).HAlign(HAlign_Center).VAlign(VAlign_Center)[Badge(T, 190)];
		}
		return Box;
	};
	TSharedRef<SVerticalBox> Facts = SNew(SVerticalBox);
	for (int32 I = 0; I < Lines.Num(); ++I)
	{
		Facts->AddSlot().AutoHeight()[SNew(SBox).HeightOverride(66)[SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().FillWidth(1.0f).HAlign(HAlign_Center).VAlign(VAlign_Center)[Text(Lines[I].Get<0>(), 26, KbuInk, true)]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[SNew(SBox).WidthOverride(240).HAlign(HAlign_Center)[Text(Lines[I].Get<1>(), 20, Hex(0x36414D), true)]]
			+ SHorizontalBox::Slot().FillWidth(1.0f).HAlign(HAlign_Center).VAlign(VAlign_Center)[Text(Lines[I].Get<2>(), 26, KbuInk, true)]]];
		if (I + 1 < Lines.Num())
		{
			Facts->AddSlot().AutoHeight()[Rule(Hex(0xBFC7CF))];
		}
	}
	return SNew(SOverlay)
		+ SOverlay::Slot()[SNew(SScaleBox).Stretch(EStretch::ScaleToFill)[SNew(SImage).Image(Picture(TEXT("club/bg_light.png")))]]
		+ SOverlay::Slot()[SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight().Padding(80, 64, 0, 0).HAlign(HAlign_Left)[SNew(SBorder).BorderImage(White()).BorderBackgroundColor(Hex(KbuNavy)).Padding(FMargin(34, 12, 40, 14))[SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[Text(IntroName(), 27, FLinearColor::White, true)]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(34, 4, 0, 0)[Text(IntroPlace(), 18, Hex(0xD3DAE1))]]]
			+ SVerticalBox::Slot().AutoHeight().Padding(80, 0)[SNew(SBox).HeightOverride(306)[Plate(SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth()[SNew(SBox).WidthOverride(16)[SNew(SImage).Image(White()).ColorAndOpacity(TeamColor(Crews[0].Team))]]
				+ SHorizontalBox::Slot().FillWidth(1.0f)[Half(0)]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[SNew(SBox).WidthOverride(230).HAlign(HAlign_Center)[Text(TEXT("VS"), 60, KbuInk, true)]]
				+ SHorizontalBox::Slot().FillWidth(1.0f)[Half(1)]
				+ SHorizontalBox::Slot().AutoWidth()[SNew(SBox).WidthOverride(16)[SNew(SImage).Image(White()).ColorAndOpacity(TeamColor(Crews[1].Team))]], FMargin(0))]]
			+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(0, 40, 0, 0)[SNew(SBox).WidthOverride(1240)[Plate(Facts, FMargin(34, 10))]]];
}

// 둘째 장면: 선발투수
TSharedRef<SWidget> SKbuUi::IntroArms(const std::array<FCrew, 2>& Crews)
{
	using namespace kbu::domain;
	const auto F = Session->Franchise();
	const auto& Pack = Session->Match()->Pack();
	auto Arm = [&](int32 K) -> TSharedRef<SWidget>
	{
		const PlayerId Id = Crews[K].Arm;
		const auto& P = Pack.GetPlayer(Id);
		const auto* R = F ? F->Report().Find(Id) : nullptr;
		TSharedRef<SVerticalBox> Box = SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight()[SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0, 0, 28, 0)[Badge(Crews[K].Team, 104)]
				+ SHorizontalBox::Slot().FillWidth(1.0f).VAlign(VAlign_Center)[SNew(SVerticalBox)
					+ SVerticalBox::Slot().AutoHeight()[Text(KbuToFString(P.nameKo), 48, KbuInk, true)]
					+ SVerticalBox::Slot().AutoHeight()[Text(FString::Printf(TEXT("%s, %s투, 직구 %.0fkm/h"), *KbuToFString(Pack.GetTeam(Crews[K].Team).shortName), P.throws == Hand::Left ? TEXT("좌") : TEXT("우"), P.fastballKmh), 18, KbuDim)]]]
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 22, 0, 20)[Rule(Hex(KbuNavy), 2)];
		if (R && R->pit.bf > 0)
		{
			TSharedRef<SHorizontalBox> Year = SNew(SHorizontalBox);
			const TPair<FString, const TCHAR*> Cells[] = {{FString::Printf(TEXT("%.2f"), R->pit.Era()), TEXT("평균자책")}, {FString::Printf(TEXT("%d-%d"), R->pit.w, R->pit.l), TEXT("승-패")}, {IpKo(R->pit), TEXT("이닝")}, {FString::FromInt(R->pit.so), TEXT("탈삼진")}};
			for (const auto& [Value, Name] : Cells)
			{
				Year->AddSlot().FillWidth(1.0f)[SNew(SVerticalBox)
					+ SVerticalBox::Slot().AutoHeight()[Cut(Value, 39, KbuInk, true)]
					+ SVerticalBox::Slot().AutoHeight()[Cut(Name, 18, Hex(0x4C5763))]];
			}
			Box->AddSlot().AutoHeight()[Year];
			Box->AddSlot().AutoHeight().Padding(0, 20, 0, 14)[Rule(Hex(0xCFD5DB))];
		}
		else if (F)
		{
			Box->AddSlot().AutoHeight()[Text(TEXT("올 시즌 첫 등판"), 26, KbuInk, true)];
			Box->AddSlot().AutoHeight().Padding(0, 20, 0, 14)[Rule(Hex(0xCFD5DB))];
		}
		for (const auto& [Name, Value] : TArray<TPair<const TCHAR*, int32>>{{TEXT("구위"), P.Pit(PitAttr::Stf)}, {TEXT("제구"), P.Pit(PitAttr::Ctl)}, {TEXT("커맨드"), P.Pit(PitAttr::Cmd)}, {TEXT("변화구"), P.Pit(PitAttr::Brk)}, {TEXT("체력"), P.Pit(PitAttr::Sta)}})
		{
			Box->AddSlot().AutoHeight()[SNew(SBox).HeightOverride(48)[SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[SNew(SBox).WidthOverride(100)[Text(Name, 18)]]
				+ SHorizontalBox::Slot().FillWidth(1.0f).VAlign(VAlign_Center)[Gauge(Value / 100.0f, Hex(KbuNavy), 12)]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[SNew(SBox).WidthOverride(56).HAlign(HAlign_Right)[Text(FString::FromInt(Value), 22, KbuInk, true)]]]];
		}
		TArray<FString> Types;
		for (const auto& A : P.arsenal)
		{
			Types.Add(KbuToFString(Pack.pitchTypes[A.typeIndex].nameKo));
		}
		Box->AddSlot().AutoHeight().Padding(0, 14, 0, 0)[Rule(Hex(0xCFD5DB))];
		Box->AddSlot().AutoHeight().Padding(0, 14, 0, 0)[SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth()[SNew(SBox).WidthOverride(100)[Text(TEXT("구종"), 18)]]
			+ SHorizontalBox::Slot().FillWidth(1.0f)[Wrap(FString::Join(Types, TEXT(", ")), 18, KbuInk, true)]];
		return Plate(Box, FMargin(48, 32));
	};
	return SNew(SOverlay)
		+ SOverlay::Slot()[SNew(SScaleBox).Stretch(EStretch::ScaleToFill)[SNew(SImage).Image(Picture(TEXT("club/bg_light.png")))]]
		+ SOverlay::Slot()[SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight().Padding(86, 46, 0, 0).HAlign(HAlign_Left)[SNew(SBorder).BorderImage(White()).BorderBackgroundColor(Hex(KbuNavy)).Padding(FMargin(34, 12, 40, 14))[SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[Text(TEXT("선발투수"), 27, FLinearColor::White, true)]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(34, 4, 0, 0)[Text(IntroName() + TEXT(",  ") + IntroPlace(), 18, Hex(0xD3DAE1))]]]
			+ SVerticalBox::Slot().FillHeight(1.0f).VAlign(VAlign_Center).Padding(86, 0)[SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().FillWidth(1.0f)[Arm(0)]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[SNew(SBox).WidthOverride(170).HAlign(HAlign_Center)[Text(TEXT("VS"), 56, KbuInk, true)]]
				+ SHorizontalBox::Slot().FillWidth(1.0f)[Arm(1)]]];
}

// 셋째 장면: 선발 명단과 1회초 수비
TSharedRef<SWidget> SKbuUi::IntroOrder(const std::array<FCrew, 2>& Crews)
{
	const auto F = Session->Franchise();
	const auto& Pack = Session->Match()->Pack();
	const FLinearColor Soft = Hex(0x4C5763);
	const bool bShow = Session->Match()->HomeBatsOnly(); // 쇼다운: 원정이 수비만 하고 홈은 던지지 않는다
	const int32 Def = bShow ? 0 : 1;
	const TSharedRef<SOverlay> Board = Tactics(Crews[0], Crews[1], Def);
	auto Put = [&Board](float X, float Y, TSharedRef<SWidget> One) { Board->AddSlot().HAlign(HAlign_Left).VAlign(VAlign_Top).Padding(X, Y, 0, 0)[One]; };
	for (int32 K = 0; K < (bShow ? 1 : 2); ++K)
	{
		const PlayerId Id = Crews[K].Arm;
		const auto* R = F ? F->Report().Find(Id) : nullptr;
		const EHorizontalAlignment Side_ = K == 0 ? HAlign_Left : HAlign_Right;
		Put(K == 0 ? 103 : 1435, 728, SNew(SBox).WidthOverride(374)[SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight().HAlign(Side_)[Text(TEXT("선발투수"), 13, Soft)]
			+ SVerticalBox::Slot().AutoHeight().HAlign(Side_)[Text(KbuToFString(Pack.GetPlayer(Id).nameKo), 22, KbuInk, true)]
			+ SVerticalBox::Slot().AutoHeight().HAlign(Side_)[Text(R && R->pit.bf > 0 ? FString::Printf(TEXT("%d승 %d패 %.2f"), R->pit.w, R->pit.l, R->pit.Era()) : F ? FString(TEXT("올 시즌 첫 등판")) : FString(), 18, KbuInk, true)]]);
	}
	Put(496, 84, SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight()[Text(TEXT("선발 명단"), 22, KbuInk, true)]
		+ SVerticalBox::Slot().AutoHeight()[Text(KbuToFString(Pack.GetTeam(Crews[Def].Team).shortName) + TEXT(" 수비"), 15, Soft)]);
	Put(792, 912, SNew(SBox).WidthOverride(336).HeightOverride(82)[Deed(TEXT("경기 시작"), [this] { Session->EndIntro(); }, true, true)]);
	return Board;
}
PlayerId SKbuUi::NextArm() const
{
	const auto& W = World();
	const TeamId Us = Session->Franchise()->Team();
	const auto* U = W.User(Us);
	if (!U || U->aiGame || U->rotation.empty())
	{
		return PlayerId();
	}
	const auto& Played = W.State().teamGamesThisSeason;
	const auto It = Played.find(Us.value);
	return U->rotation[static_cast<std::size_t>(It == Played.end() ? 0 : It->second) % U->rotation.size()];
}

// 일정 진행: 왼쪽은 일정, 오른쪽은 고른 경기와 얼마나 넘길지
TSharedRef<SWidget> SKbuUi::Calendar()
{
	UKbuSession* S = Session;
	const TSharedRef<SWidget> List = Schedule();
	TSharedRef<SUniformGridPanel> Go = SNew(SUniformGridPanel).SlotPadding(3);
	const TPair<const TCHAR*, EKbuAdvance> Steps[] = {{TEXT("다음 우리 경기까지"), EKbuAdvance::NextGame}, {TEXT("하루"), EKbuAdvance::Day}, {TEXT("일주일"), EKbuAdvance::Week},
		{TEXT("정규시즌 끝까지"), EKbuAdvance::RegularEnd}, {TEXT("다음 시즌 개막까지"), EKbuAdvance::NextSeason}};
	int32 I = 0;
	for (const auto& [Name, Mode] : Steps)
	{
		Go->AddSlot(I % 2, I / 2)[Deed(Name, [S, M = Mode] { S->Advance(M); }, Mode == EKbuAdvance::NextGame)];
		++I;
	}
	return Split(List, SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight()[Peek()]
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 22, 0, 0)[Paper(SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight().Padding(3, 0, 0, 12)[Text(TEXT("날짜 넘기기"), 22, KbuInk, true)]
			+ SVerticalBox::Slot().AutoHeight()[Go], FMargin(48, 24, 48, 28))], 900);
}

// 구단 운영: 답할 일, 누가 맡을지, 진행 기록
TSharedRef<SWidget> SKbuUi::Desk()
{
	const auto F = Session->Franchise();
	const auto& W = World();
	TSharedRef<SVerticalBox> Left = SNew(SVerticalBox);
	const auto Asks = Waiting();
	Left->AddSlot().AutoHeight().Padding(0, 0, 0, 10)[SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().FillWidth(1.0f).VAlign(VAlign_Center)[Text(TEXT("답할 일"), 24, KbuInk, true)]
		+ SHorizontalBox::Slot().AutoWidth()[Text(FString::Printf(TEXT("%d건"), static_cast<int32>(Asks.size())), 34, KbuInk, true)]];
	if (Asks.empty())
	{
		Left->AddSlot().AutoHeight()[Band(SNew(SBox).VAlign(VAlign_Center).Padding(FMargin(22, 0))[SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight()[Text(TEXT("지금 답할 일이 없습니다"), 20, KbuInk, true)]
			+ SVerticalBox::Slot().AutoHeight()[Text(TEXT("다른 구단이 트레이드를 제안하면 여기에 나옵니다"), 17, KbuDim)]], 92, false, nullptr, FString())];
	}
	for (const auto* D : Asks)
	{
		auto Answer = [this, F, Id = D->id](const char* A) { Say(F->Command("answer", {std::to_string(Id), A})); };
		TSharedRef<SVerticalBox> One = SNew(SVerticalBox);
		One->AddSlot().AutoHeight()[SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0, 0, 20, 0)[Badge(D->other, 62)]
			+ SHorizontalBox::Slot().FillWidth(1.0f).VAlign(VAlign_Center)[SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight()[Wrap(D->kind == "trade_offer" && D->other.IsValid() ? TeamName(D->other) + TEXT("의 트레이드 제안") : KbuToFString(D->text), 20, KbuInk, true)]
				+ SVerticalBox::Slot().AutoHeight()[Wrap(DayKo(D->deadline, false) + (D->value > 0 ? TEXT("까지 답하지 않으면 수락한 것이 됩니다") : TEXT("까지 답하지 않으면 거절한 것이 됩니다")), 14, KbuDim)]]];
		if (D->kind == "trade_offer")
		{
			TSharedRef<SHorizontalBox> Both = SNew(SHorizontalBox);
			for (const bool bGive : {true, false})
			{
				TSharedRef<SVerticalBox> Side_ = SNew(SVerticalBox);
				Side_->AddSlot().AutoHeight().Padding(0, 0, 0, 4)[Text(bGive ? TEXT("내주는 선수") : TEXT("받는 선수"), 14, KbuDim)];
				for (const PlayerId Id : bGive ? D->give : D->get)
				{
					Side_->AddSlot().AutoHeight().Padding(0, 4)[SNew(SHorizontalBox)
						+ SHorizontalBox::Slot().FillWidth(1.0f).VAlign(VAlign_Center)[SNew(SVerticalBox)
							+ SVerticalBox::Slot().AutoHeight()[Cut(KbuToFString(W.Pack().GetPlayer(Id).nameKo), 19, KbuInk, true)]
							+ SVerticalBox::Slot().AutoHeight()[Cut(Job(Id), 13, KbuDim)]]
						+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[Text(FString::FromInt(W.Overall(Id)), 28, KbuInk, true)]];
				}
				Both->AddSlot().FillWidth(1.0f).Padding(bGive ? FMargin(0, 0, 30, 0) : FMargin(30, 0, 0, 0))[Side_];
			}
			One->AddSlot().AutoHeight().Padding(0, 18, 0, 0)[Both];
		}
		One->AddSlot().AutoHeight().Padding(0, 20, 0, 0)[SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().FillWidth(D->kind == "trade_offer" ? 1.0f : 0.001f).Padding(0, 0, D->kind == "trade_offer" ? 6 : 0, 0)[D->kind == "trade_offer" ? Deed(TEXT("자세히 보기"), [this, Id = D->id] { MarketKind = 0; TradeSide = -1; TradeStep = 0; OfferId = Id; Open(ETab::Market); }) : SNullWidget::NullWidget]
			+ SHorizontalBox::Slot().FillWidth(1.0f).Padding(0, 0, 6, 0)[Deed(TEXT("수락"), [Answer] { Answer("yes"); }, true)]
			+ SHorizontalBox::Slot().FillWidth(1.0f)[Deed(TEXT("거절"), [Answer] { Answer("no"); })]];
		Left->AddSlot().AutoHeight().Padding(0, 0, 0, 10)[Card(One, Hex(0xFCFDFD), FMargin(30, 24))];
	}
	if (const auto* U = W.User(F->Team()))
	{
		Left->AddSlot().AutoHeight().Padding(0, 26, 0, 10)[Text(TEXT("누가 맡을까요"), 24, KbuInk, true)];
		const TTuple<const TCHAR*, const char*, bool> Areas[] = {{TEXT("로스터"), "roster", U->aiRoster}, {TEXT("계약·트레이드"), "contract", U->aiContract},
			{TEXT("드래프트"), "draft", U->aiDraft}, {TEXT("경기 운영"), "game", U->aiGame}};
		for (const auto& [Name, Key, bAi] : Areas)
		{
			Left->AddSlot().AutoHeight().Padding(0, 0, 0, 5)[Spin(Name, {TEXT("내가"), TEXT("AI")}, bAi ? 1 : 0, [this, F, K = std::string(Key)](int32 I) { Say(F->Command("delegate", {K, I == 1 ? "ai" : "user"})); }, true)];
		}
	}
	// 진행 기록: 새것부터. 아직 없으면 우리 구단 소식으로 채운다
	TSharedRef<SVerticalBox> Log = SNew(SVerticalBox);
	const TArray<FString> Lines = F->Notices();
	for (int32 I = Lines.Num() - 1; I >= FMath::Max(0, Lines.Num() - 14); --I)
	{
		Log->AddSlot().AutoHeight().Padding(0, 9)[Wrap(Lines[I], 15)];
		Log->AddSlot().AutoHeight()[Rule(Hex(0xDDE2E7))];
	}
	if (Lines.IsEmpty())
	{
		const auto& Wire = F->Desk().Items();
		int32 Shown = 0;
		for (auto It = Wire.rbegin(); It != Wire.rend() && Shown < 9; ++It)
		{
			if (std::find(It->teams.begin(), It->teams.end(), F->Team()) == It->teams.end())
			{
				continue;
			}
			const auto Day = It->date.ToYmd();
			Log->AddSlot().AutoHeight().Padding(0, 10)[SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth()[SNew(SBox).WidthOverride(130)[Text(FString::Printf(TEXT("%d월 %d일"), Day.month, Day.day), 16, KbuDim)]]
				+ SHorizontalBox::Slot().FillWidth(1.0f)[Wrap(KbuToFString(It->title), 18)]];
			Log->AddSlot().AutoHeight()[Rule(Hex(0xDDE2E7))];
			++Shown;
		}
	}
	return Split(SNew(SScrollBox).Style(&Flat()) + SScrollBox::Slot()[Left], SNew(SBox).VAlign(VAlign_Top)[Paper(SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight()[Text(Lines.IsEmpty() ? TEXT("최근 구단 소식") : TEXT("진행 기록"), 24, KbuInk, true)]
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 14, 0, 6)[Rule(Hex(KbuNavy), 2)]
		+ SVerticalBox::Slot().AutoHeight()[Log])], 940);
}


// ---------------------------------------------------------------- 새 소식

// 고른 소식: 큰 제목, 본문, 걸려 있는 선수나 경기
TSharedRef<SWidget> SKbuUi::NewsCard(const kbu::universe::NewsItem& N)
{
	const auto Mine = std::find(N.teams.begin(), N.teams.end(), Session->Franchise()->Team());
	const TeamId T = Mine != N.teams.end() ? *Mine : N.teams.empty() ? TeamId() : N.teams.front();
	TSharedRef<SVerticalBox> Box = SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight()[SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0, 0, Logo(T) ? 22 : 0, 0)[Badge(T, 60)]
			+ SHorizontalBox::Slot().FillWidth(1.0f).VAlign(VAlign_Center)[SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight()[Text(T.IsValid() ? TeamName(T) : FString(TEXT("리그 소식")), 18, KbuInk, true)]
				+ SVerticalBox::Slot().AutoHeight()[Text(DayKo(N.date, true), 14, KbuDim)]]]
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 18, 0, 18)[Rule(Hex(KbuNavy), 2)]
		+ SVerticalBox::Slot().AutoHeight()[Wrap(KbuToFString(N.title), 25, KbuInk, true)]
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 12, 0, 0)[Wrap(KbuToFString(N.body), 16, KbuDim)];
	TSharedRef<SHorizontalBox> Go = SNew(SHorizontalBox);
	if (N.player.IsValid())
	{
		Go->AddSlot().AutoWidth().Padding(0, 0, 6, 0)[Deed(TEXT("선수 기록"), [this, Id = N.player] { OpenPlayer(Id); }, true)];
	}
	if (N.game.IsValid())
	{
		Go->AddSlot().AutoWidth()[Deed(TEXT("경기 보기"), [this, Id = N.game] { Session->OpenPast(Id); }, !N.player.IsValid())];
	}
	Box->AddSlot().AutoHeight().Padding(0, N.player.IsValid() || N.game.IsValid() ? 24 : 0, 0, 0)[Go];
	return Paper(Box);
}

TSharedRef<SWidget> SKbuUi::NewsPage()
{
	const auto F = Session->Franchise();
	const auto& W = World();
	const auto& Desk = F->Desk();
	const TeamId Our = F->Team();
	const FString Key = FString::Printf(TEXT("news%d-%d"), NewsScope, NewsTopic); // 경기를 보고 돌아와도 보던 자리
	TArray<FBand> Feed;
	bool bMore = false;
	const auto& Items = Desk.Items();
	for (auto It = Items.rbegin(); It != Items.rend(); ++It)
	{
		const bool bOurs = std::find(It->teams.begin(), It->teams.end(), Our) != It->teams.end();
		const bool bPass = NewsScope == 0 ? bOurs || (It->teams.empty() && It->weight >= 2) : NewsScope == 2 || It->weight >= 2;
		if (!bPass || (NewsTopic > 0 && static_cast<int32>(It->kind) != NewsTopic - 1))
		{
			continue;
		}
		if (Feed.Num() == NewsCount)
		{
			bMore = true;
			break;
		}
		const auto Day = It->date.ToYmd();
		FBand B;
		B.Lead = FString::Printf(TEXT("%d.%02d"), Day.month, Day.day);
		B.Club = bOurs ? Our : It->teams.empty() ? TeamId() : It->teams.front();
		B.Name = KbuToFString(It->title);
		B.Sub = KbuToFString(It->body);
		B.Num = It->weight >= 3 ? TEXT("큰 소식") : TEXT("");
		B.Ink = KbuGold;
		B.Look = [this, N = *It] { return NewsCard(N); };
		B.Click = [this, Player = It->player, Game = It->game]
		{
			if (Player.IsValid())
			{
				OpenPlayer(Player);
			}
			else if (Game.IsValid())
			{
				Session->OpenPast(Game);
			}
		};
		Feed.Add(MoveTemp(B));
	}
	if (bMore)
	{
		FBand B;
		B.Name = TEXT("이전 소식 더 보기");
		B.Click = [this] { NewsCount += 100; Session->Touch(); };
		Feed.Add(MoveTemp(B));
	}
	TSharedRef<SVerticalBox> Near = SNew(SVerticalBox);
	int32 Count = 0;
	for (const auto& C : Desk.Chases(W, Our))
	{
		if (++Count > 6)
		{
			break;
		}
		const int32 Left = C.goal - C.value;
		const FString Goal = KbuToFString(C.note.empty() ? "통산 " + kbu::universe::RecordText(C.stat, C.goal) : C.note + " 넘기");
		if (Count > 3)
		{
			break;
		}
		Near->AddSlot().AutoHeight().Padding(0, 4)[SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().FillWidth(1.0f).VAlign(VAlign_Center)[SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight()[Cut(KbuToFString(W.Pack().GetPlayer(C.player).nameKo) + TEXT(", ") + Goal, 18, KbuInk, true)]
				+ SVerticalBox::Slot().AutoHeight().Padding(0, 8, 24, 6)[Gauge(C.goal > 0 ? static_cast<float>(C.value) / C.goal : 0.0f, Hex(KbuNavy), 9)]]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[Text((C.stat == kbu::universe::RecordStat::Outs ? FString::Printf(TEXT("%d.%d"), Left / 3, Left % 3) : FString::FromInt(Left)), 33, KbuInk, true)]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(8, 8, 0, 0)[Text(TEXT("남음"), 15, KbuDim)]];
	}
	if (Count == 0)
	{
		Near->AddSlot().AutoHeight()[Text(TEXT("가까운 기록이 없습니다"), 15, KbuDim)];
	}
	auto Pick = [this](int32& Field) { return [this, &Field](int32 I) { Field = I; NewsCount = 60; Session->Touch(); }; };
	const TSharedRef<SWidget> List = Feed.IsEmpty() ? StaticCastSharedRef<SWidget>(Text(TEXT("해당하는 소식이 아직 없습니다"), 16, KbuDim)) : Bands(Feed, Key, 68);
	return Split(SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 12)[SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth()[Strips({TEXT("우리 구단"), TEXT("주요 소식"), TEXT("리그 전체")}, NewsScope, Pick(NewsScope))]
				+ SHorizontalBox::Slot().AutoWidth().Padding(16, 0, 0, 0)[Spin(TEXT("종류"), {TEXT("모두"), TEXT("경기·기록"), TEXT("순위·연승"), TEXT("이적·계약"), TEXT("부상·군대"), TEXT("시상·대표팀")}, NewsTopic, Pick(NewsTopic), false, 170)]]
			+ SVerticalBox::Slot().FillHeight(1.0f)[List],
		SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight()[Peek()]
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 20, 0, 0)[Paper(SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 8)[Text(TEXT("곧 달성할 기록"), 22, KbuInk, true)]
				+ SVerticalBox::Slot().AutoHeight()[Near], FMargin(48, 24))], 960);
}

TSharedRef<SWidget> SKbuUi::Roster()
{
	const auto F = Session->Franchise();
	const auto& W = World();
	const auto& St = W.State();
	const bool bAi = W.AiHandles(F->Team(), 0);
	std::vector<PlayerId> List = W.OrgPlayers(F->Team());
	std::sort(List.begin(), List.end(), [&W](PlayerId A, PlayerId B)
		{
			const bool PA = W.Pack().GetPlayer(A).CanPitch();
			const bool PB = W.Pack().GetPlayer(B).CanPitch();
			return PA != PB ? PA : W.Overall(A) > W.Overall(B);
		});
	TArray<FBand> Rows;
	int32 Registered = 0;
	for (const PlayerId Id : List)
	{
		const auto& P = St.people[Id.value];
		Registered += P.registered ? 1 : 0;
		const bool bFutures = !P.registered && P.status == kbu::universe::PlayerStatus::Active;
		if ((RosterFilter == 0 && !P.registered) || (RosterFilter == 1 && !bFutures))
		{
			continue;
		}
		FBand B = Man(Id, false);
		B.Lead = P.uniform > 0 ? KbuUniform(P.uniform) : TEXT("-");
		B.Note = YearLine(Id);
		if (P.injury.Active(St.date))
		{
			const auto Until = P.injury.until.ToYmd();
			B.NameInk = KbuBad;
			B.Note = FString::Printf(TEXT("부상, %d월 %d일까지"), Until.month, Until.day);
		}
		else if (!P.registered && P.status != kbu::universe::PlayerStatus::Active)
		{
			B.Note = KbuToFString(std::string(kbu::universe::PlayerStatusKo(P.status)));
		}
		if (!P.registered && P.developmental)
		{
			B.Sub += TEXT(", 육성");
		}
		if (!bAi && (P.registered || (bFutures && !P.developmental)))
		{
			B.Button = P.registered ? TEXT("말소") : TEXT("1군 등록");
			B.Run = [this, F, Key = W.Pack().GetPlayer(Id).sourceId, bOff = P.registered] { Say(F->Command(bOff ? "deregister" : "register", {Key})); };
		}
		Rows.Add(MoveTemp(B));
	}
	return Split(SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 12)[SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth()[Strips({TEXT("1군"), TEXT("퓨처스·육성"), TEXT("전체")}, RosterFilter, [this](int32 I) { RosterFilter = I; Session->Touch(); })]
				+ SHorizontalBox::Slot().FillWidth(1.0f).HAlign(HAlign_Right).VAlign(VAlign_Center).Padding(0, 0, 18, 0)[Text(FString::Printf(TEXT("1군 %d명, 전체 %d명%s"), Registered, static_cast<int32>(List.size()), bAi ? TEXT(", AI 가 관리 중") : TEXT("")), 14, KbuDim)]]
			+ SVerticalBox::Slot().FillHeight(1.0f)[Bands(Rows, FString::Printf(TEXT("roster%d"), RosterFilter), 64)],
		Peek(), 880);
}

void SKbuUi::LoadLineup()
{
	if (bLineupLoaded)
	{
		return;
	}
	bLineupLoaded = true;
	const TeamId Team = Session->Franchise()->Team();
	const auto* U = World().User(Team);
	Order = {};
	Rotation = {};
	Positions = {7, 4, 9, 3, 10, 8, 5, 2, 6};
	if (!U)
	{
		return;
	}
	for (std::size_t K = 0; K < U->rotation.size() && K < 5; ++K)
	{
		Rotation[K] = U->rotation[K];
	}
	if (U->lineupSet)
	{
		for (int32 K = 0; K < 9; ++K)
		{
			Order[K] = U->lineupOrder[K];
			Positions[K] = static_cast<int32>(U->lineupPositions[K]);
		}
		return;
	}
	Guess(Team, Order, Positions);
}

// 그 구단의 마지막 경기 라인업. 아직 경기가 없으면 자리마다 가장 나은 선수
void SKbuUi::Guess(TeamId Team, std::array<PlayerId, 9>& Who, std::array<int32, 9>& Where_) const
{
	const auto& W = World();
	Who = {};
	Where_ = {7, 4, 9, 3, 10, 8, 5, 2, 6};
	const kbu::universe::GameRecord* Last = nullptr;
	for (const auto& G : W.State().games)
	{
		Last = G.away == Team || G.home == Team ? &G : Last;
	}
	if (const auto Events = Last ? W.GameEvents(*Last) : kbu::Result<std::vector<GameEvent>>(std::vector<GameEvent>()); Events)
	{
		for (const GameEvent& E : Events.Value())
		{
			if (E.type == EventType::LineupSet)
			{
				const auto& D = std::get<LineupData>(E.data);
				for (int32 K = 0; K < 9 && (D.team == kAway) == (Last->away == Team); ++K)
				{
					Who[K] = D.order[K];
					Where_[K] = static_cast<int32>(D.positions[K]);
				}
			}
		}
	}
	if (Last)
	{
		return;
	}
	const bool bDh = W.TopRules().game.designatedHitter;
	std::vector<PlayerId> Free;
	for (const PlayerId Id : W.OrgPlayers(Team))
	{
		const auto& P = W.State().people[Id.value];
		if (P.registered && !W.Pack().GetPlayer(Id).CanPitch() && !P.injury.Active(W.State().date))
		{
			Free.push_back(Id);
		}
	}
	for (const int32 Spot : {2, 6, 8, 4, 5, 9, 7, 3, 10}) // 포수·유격수처럼 사람이 적은 자리부터
	{
		const auto At = std::find(Where_.begin(), Where_.end(), bDh || Spot != 10 ? Spot : 1);
		PlayerId Best;
		double Top = -1.0;
		for (const PlayerId Id : Free)
		{
			const int32 Skill = Spot == 10 ? 60 : W.Pack().GetPlayer(Id).PositionSkill(static_cast<kbu::domain::Position>(Spot));
			const double Value = W.Overall(Id) + Skill * 0.3;
			if (Skill > 0 && Value > Top)
			{
				Top = Value;
				Best = Id;
			}
		}
		if (Best.IsValid() && At != Where_.end())
		{
			Who[At - Where_.begin()] = Best;
			Free.erase(std::find(Free.begin(), Free.end(), Best));
		}
	}
}

// 타순과 선발 로테이션. 자리를 고르면 왼쪽이 넣을 선수 목록으로 바뀐다
TSharedRef<SWidget> SKbuUi::Lineup()
{
	const auto F = Session->Franchise();
	const auto& W = World();
	if (W.AiHandles(F->Team(), 3))
	{
		return SNew(SBox).HAlign(HAlign_Center).VAlign(VAlign_Center)[SNew(SBox).WidthOverride(980)[Blank(TEXT("경기 운영을 AI 가 맡고 있습니다"), TEXT("직접 짜면 타순과 선발 로테이션이 그대로 경기에 나갑니다."), TEXT("내가 맡기"), [this, F] { Say(F->Command("delegate", {"game", "user"})); })]];
	}
	LoadLineup();
	const auto* U = W.User(F->Team());
	const TCHAR* Names[] = {TEXT("투수"), TEXT("포수"), TEXT("1루수"), TEXT("2루수"), TEXT("3루수"), TEXT("유격수"), TEXT("좌익수"), TEXT("중견수"), TEXT("우익수"), TEXT("지명타자")};
	if (EditSlot >= 0)
	{
		const bool bPitcher = EditSlot >= 9;
		std::vector<PlayerId> List;
		for (const PlayerId Id : W.OrgPlayers(F->Team()))
		{
			if (W.State().people[Id.value].registered && W.Pack().GetPlayer(Id).CanPitch() == bPitcher)
			{
				List.push_back(Id);
			}
		}
		TArray<FBand> Rows;
		const auto Spot = static_cast<kbu::domain::Position>(bPitcher ? 1 : Positions[EditSlot]);
		auto Can = [&](PlayerId Id) { return bPitcher || Spot == kbu::domain::Position::DesignatedHitter || W.Pack().GetPlayer(Id).PositionSkill(Spot) > 0; };
		std::sort(List.begin(), List.end(), [&](PlayerId A, PlayerId B) { return Can(A) != Can(B) ? Can(A) : W.Overall(A) > W.Overall(B); });
		for (const PlayerId Id : List)
		{
			const auto& Pl = W.Pack().GetPlayer(Id);
			const auto& P = W.State().people[Id.value];
			const int32 Skill = Pl.PositionSkill(Spot == kbu::domain::Position::DesignatedHitter ? Pl.primaryPosition : Spot);
			FBand B = Man(Id, false);
			B.Note = P.injury.Active(W.State().date) ? FString(TEXT("부상")) : bPitcher ? FString::Printf(TEXT("체력 %d, 피로 %d"), Pl.Pit(kbu::domain::PitAttr::Sta), P.fatigue) : Skill == 0 ? FString(TEXT("이 자리 불가")) : FString::Printf(TEXT("수비 %d"), Skill);
			B.NameInk = P.injury.Active(W.State().date) ? KbuBad : !bPitcher && Skill == 0 ? KbuDim : KbuInk;
			B.bPick = bPitcher ? std::find(Rotation.begin(), Rotation.end(), Id) != Rotation.end() : std::find(Order.begin(), Order.end(), Id) != Order.end();
			B.Click = [this, Id, bPitcher]
			{
				if (bPitcher)
				{
					const PlayerId Old = Rotation[EditSlot - 9];
					std::replace(Rotation.begin(), Rotation.end(), Id, Old); // 이미 있으면 자리를 맞바꾼다
					Rotation[EditSlot - 9] = Id;
				}
				else
				{
					const PlayerId Old = Order[EditSlot];
					std::replace(Order.begin(), Order.end(), Id, Old);
					Order[EditSlot] = Id;
				}
				EditSlot = -1;
				Session->Touch();
			};
			Rows.Add(MoveTemp(B));
		}
		return Split(SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 12)[Text(bPitcher ? FString::Printf(TEXT("%d선발로 넣을 투수"), EditSlot - 8) : FString::Printf(TEXT("%d번 %s로 넣을 선수"), EditSlot + 1, Names[Positions[EditSlot] - 1]), 20, KbuInk, true)]
				+ SVerticalBox::Slot().FillHeight(1.0f)[Bands(Rows, FString(), 64)],
			Peek(), 880);
	}
	const bool bDh = W.TopRules().game.designatedHitter;
	TArray<FBand> Bats;
	for (int32 K = 0; K < 9; ++K)
	{
		FBand B;
		if (Positions[K] == 1)
		{
			B.Name = TEXT("선발투수");
		}
		else if (Order[K].IsValid())
		{
			B = Man(Order[K], false);
			const FString Line = YearLine(Order[K]);
			B.Sub = Line.IsEmpty() ? B.Sub : Line;
		}
		else
		{
			B.Name = TEXT("비어 있음");
		}
		B.Lead = FString::FromInt(K + 1);
		B.Click = Positions[K] == 1 ? TFunction<void()>([] {}) : TFunction<void()>([this, K] { EditSlot = K; Session->Touch(); });
		B.Button = Names[Positions[K] - 1];
		B.Run = [this, K, bDh]
		{
			do
			{
				Positions[K] = Positions[K] % 10 + 1;
			} while (Positions[K] == (bDh ? 1 : 10));
			Session->Touch();
		};
		Bats.Add(MoveTemp(B));
	}
	if (std::none_of(Rotation.begin(), Rotation.end(), [](PlayerId Id) { return Id.IsValid(); }))
	{
		std::vector<std::pair<int32, PlayerId>> Used;
		for (const PlayerId Id : W.OrgPlayers(F->Team()))
		{
			const auto* R = F->Report().Find(Id);
			if (R && R->pit.gs > 0 && W.GetPerson(Id).registered)
			{
				Used.emplace_back(R->pit.gs, Id);
			}
		}
		std::sort(Used.begin(), Used.end(), [](const auto& A, const auto& B) { return A.first != B.first ? A.first > B.first : A.second < B.second; });
		for (std::size_t K = 0; K < Used.size() && K < Rotation.size(); ++K)
		{
			Rotation[K] = Used[K].second;
		}
	}
	TArray<FBand> Arms;
	for (int32 K = 0; K < 5; ++K)
	{
		FBand B;
		if (Rotation[K].IsValid())
		{
			B = Man(Rotation[K], false);
			const auto* R = F->Report().Find(Rotation[K]);
			B.Sub = R && R->pit.bf > 0 ? FString::Printf(TEXT("%d승 %d패 %.2f"), R->pit.w, R->pit.l, R->pit.Era()) : B.Sub;
		}
		else
		{
			B.Name = TEXT("비어 있음");
			B.Sub = TEXT("선수를 고르세요");
		}
		B.Lead = FString::Printf(TEXT("%d"), K + 1);
		B.Click = [this, K] { EditSlot = 9 + K; Session->Touch(); };
		Arms.Add(MoveTemp(B));
	}
	auto Head = [](const TCHAR* Name, bool bMine)
	{
		return SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().FillWidth(1.0f)[Text(Name, 22, KbuInk, true)]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0, 0, 18, 0)[Text(bMine ? TEXT("내가 정함") : TEXT("AI 가 정함"), 14, KbuDim)];
	};
	const TSharedRef<SWidget> Left = SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().FillWidth(1.0f).Padding(0, 0, 16, 0)[SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 10)[Head(TEXT("타순"), U && U->lineupSet)]
			+ SVerticalBox::Slot().AutoHeight()[SNew(SBox).HeightOverride(9 * 70 + 6)[Bands(Bats, FString(), 60)]]
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 12, 18, 0)[SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().FillWidth(1.0f).Padding(0, 0, 6, 0)[Deed(TEXT("타순 적용"), [this, F]
					{
						std::vector<std::string> Args;
						for (int32 K = 0; K < 9; ++K)
						{
							const auto P = static_cast<kbu::domain::Position>(Positions[K]);
							const std::string Key(kbu::domain::kPositionKeys[kbu::domain::PositionIndex(P)]);
							Args.push_back(P == kbu::domain::Position::Pitcher ? "-:P" : (Order[K].IsValid() ? World().Pack().GetPlayer(Order[K]).sourceId : std::string("?")) + ":" + Key);
						}
						Session->Message = F->Command("lineup", Args); // 실패하면 고치던 내용을 남긴다
						Session->Message = Session->Message.StartsWith(TEXT("라인업:")) ? FString(TEXT("타순을 적용했습니다. 못 나오는 선수가 있는 날은 AI 가 짭니다")) : Session->Message;
						Session->Touch();
					}, true)]
				+ SHorizontalBox::Slot().FillWidth(1.0f)[Deed(TEXT("타순은 AI 에게"), [this, F] { Say(F->Command("lineup", {"ai"})); })]]]
		+ SHorizontalBox::Slot().AutoWidth()[SNew(SBox).WidthOverride(410)[SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 10)[Head(TEXT("선발 로테이션"), U && !U->rotation.empty())]
			+ SVerticalBox::Slot().AutoHeight()[SNew(SBox).HeightOverride(9 * 70 + 6)[Bands(Arms, FString(), 60)]]
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 12, 18, 0)[SNew(SHorizontalBox) + SHorizontalBox::Slot().FillWidth(1.3f).Padding(0, 0, 6, 0)[Deed(TEXT("로테이션 적용"), [this, F]
				{
					std::vector<std::string> Args;
					for (const PlayerId Id : Rotation)
					{
						if (Id.IsValid())
						{
							Args.push_back(World().Pack().GetPlayer(Id).sourceId);
						}
					}
					Session->Message = F->Command("rotation", Args.empty() ? std::vector<std::string>{"ai"} : Args);
					Session->Touch();
				}, true)]
			+ SHorizontalBox::Slot().FillWidth(1.0f)[Deed(TEXT("AI 에게"), [this, F] { Say(F->Command("rotation", {"ai"})); })]]]];
	return Split(Left, Peek(), 1010);
}

// 한 구단의 시즌 일정. 끝난 경기를 고르면 그 경기를 다시 볼 수 있다
TSharedRef<SWidget> SKbuUi::Schedule()
{
	const auto& W = World();
	const std::vector<TeamId> Clubs = W.Pack().TopTeams();
	const int32 Mine_ = static_cast<int32>(std::find(Clubs.begin(), Clubs.end(), Session->Franchise()->Team()) - Clubs.begin());
	const int32 Shown = ScheduleTeam >= 0 && ScheduleTeam < static_cast<int32>(Clubs.size()) ? ScheduleTeam : Mine_;
	const TeamId Team = Clubs[Shown];
	TArray<FString> ClubNames;
	for (const TeamId T : Clubs)
	{
		ClubNames.Add(KbuToFString(W.Pack().GetTeam(T).shortName));
	}
	std::vector<const kbu::league::ScheduledGame*> List;
	if (const auto* Year = W.Season(0))
	{
		for (const auto& G : Year->schedule)
		{
			if (G.away == Team || G.home == Team)
			{
				List.push_back(&G);
			}
		}
	}
	std::sort(List.begin(), List.end(), [](auto* A, auto* B) { return A->date < B->date || (A->date == B->date && A->id < B->id); });
	std::map<uint32, const kbu::universe::GameRecord*> Results;
	for (const auto& R : W.State().games)
	{
		Results[R.id.value] = &R;
	}
	TArray<FBand> Rows;
	int32 Today = -1;
	for (const auto* G : List)
	{
		const bool bHome = G->home == Team;
		const TeamId Other = bHome ? G->away : G->home;
		const auto Day = G->date.ToYmd();
		FBand B;
		B.Lead = FString::Printf(TEXT("%d.%02d %s"), Day.month, Day.day, *KbuToFString(std::string(kbu::calendar::WeekdayKo(G->date.GetWeekday()))));
		B.Club = Other;
		B.Name = KbuToFString(W.Pack().GetTeam(Other).shortName);
		const FString Kind = G->type == kbu::league::GameType::Postseason ? TEXT("포스트시즌") : G->type == kbu::league::GameType::Tiebreak ? TEXT("순위결정전") : TEXT("정규시즌");
		B.Sub = FString(bHome ? TEXT("홈, ") : TEXT("원정, ")) + Kind + (G->doubleheader > 0 ? FString::Printf(TEXT(", 더블헤더 %d차전"), G->doubleheader) : FString());
		const auto It = Results.find(G->id.value);
		const kbu::universe::GameRecord* Done = It != Results.end() ? It->second : nullptr;
		if (Done)
		{
			const int32 Mine = bHome ? Done->homeRuns : Done->awayRuns;
			const int32 Theirs = bHome ? Done->awayRuns : Done->homeRuns;
			B.Num = FString::Printf(TEXT("%s %d:%d"), Done->tie ? TEXT("무") : Mine > Theirs ? TEXT("승") : TEXT("패"), Mine, Theirs);
			B.Ink = Done->tie ? KbuInk : Mine > Theirs ? KbuGood : KbuBad;
			B.Click = [this, Id = Done->id] { Session->OpenPast(Id); };
		}
		else
		{
			B.Note = G->status == kbu::league::GameStatus::Postponed ? TEXT("우천 취소") : TEXT("예정");
			B.Click = [] {};
			if (Today < 0)
			{
				Today = Rows.Num();
				B.bMark = true;
				B.Note = TEXT("다음 경기");
			}
		}
		B.Look = [this, G = *G, Kind, Id = Done ? Done->id : kbu::GameId(), Away_ = Done ? Done->awayRuns : 0, Home_ = Done ? Done->homeRuns : 0, Crowd = Done ? Done->attendance : 0, Innings = Done ? Done->innings : 0, bDone = Done != nullptr]
		{
			const auto& World_ = World();
			auto Corner = [&](TeamId T, const TCHAR* Where)
			{
				FString Record;
				for (const auto& R : World_.Standings(0))
				{
					Record = R.team == T ? FString::Printf(TEXT("%d위 %d승 %d패"), R.displayRank, R.wins, R.losses) : Record;
				}
				return SNew(SVerticalBox)
					+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)[Badge(T, 96)]
					+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(0, 10, 0, 0)[Text(KbuToFString(World_.Pack().GetTeam(T).shortName), 26, KbuInk, true)]
					+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)[Text(FString(Where) + TEXT(", ") + Record, 14, KbuDim)];
			};
			TSharedRef<SVerticalBox> Box = SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight()[SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().FillWidth(1.0f)[Text(DayKo(G.date, false), 28, KbuInk, true)]
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[Text(Kind, 15, KbuDim)]]
				+ SVerticalBox::Slot().AutoHeight()[Text(KbuToFString(World_.Pack().GetStadium(World_.Pack().GetTeam(G.home).homeStadium).nameKo), 15, KbuDim)]
				+ SVerticalBox::Slot().AutoHeight().Padding(0, 16, 0, 26)[Rule(Hex(KbuNavy), 2)]
				+ SVerticalBox::Slot().AutoHeight()[SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().FillWidth(1.0f)[Corner(G.away, TEXT("원정"))]
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[Text(bDone ? FString::Printf(TEXT("%d : %d"), Away_, Home_) : FString(TEXT("VS")), bDone ? 58 : 50, KbuInk, true)]
					+ SHorizontalBox::Slot().FillWidth(1.0f)[Corner(G.home, TEXT("홈"))]];
			if (bDone)
			{
				Box->AddSlot().AutoHeight().Padding(0, 24, 0, 8)[Rule(Hex(0xCFD5DB))];
				Box->AddSlot().AutoHeight()[Pair(TEXT("이닝"), FString::FromInt(Innings))];
				Box->AddSlot().AutoHeight()[Pair(TEXT("관중"), Crowd > 0 ? FString::FormatAsNumber(Crowd) + TEXT("명") : FString(TEXT("-")))];
				Box->AddSlot().AutoHeight().Padding(0, 14, 0, 0)[Deed(TEXT("경기 보기"), [this, Id] { Session->OpenPast(Id); }, true)];
			}
			return Paper(Box);
		};
		Rows.Add(MoveTemp(B));
	}
	const FString Key = FString::Printf(TEXT("schedule%d"), Shown); // 경기를 보고 돌아와도 보던 자리
	if (const int32 Day = W.State().date.Days(); Day != CalendarDay) // 날짜가 바뀌면 다음 경기부터 보여 준다
	{
		CalendarDay = Day;
		Scrolls.Remove(Key);
		if (Rows.IsValidIndex(Today))
		{
			Peeked.Add(PageKey(), Rows[Today].Lead + Rows[Today].Name + Rows[Today].Sub);
			Places.Remove(PageKey());
		}
	}
	return SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 12).HAlign(HAlign_Left)[Choice(TEXT("구단"), ClubNames, Shown, [this](int32 I) { ScheduleTeam = I; Session->Touch(); })]
		+ SVerticalBox::Slot().FillHeight(1.0f)[Bands(Rows, Key, 66, Scrolls.Contains(Key) ? -1 : Today)];
}

bool SKbuUi::Ours(TeamId T) const
{
	const TeamId Mine = Session->Franchise()->Team();
	return T.IsValid() && (T == Mine || World().Pack().GetTeam(T).parent == Mine);
}

TSharedRef<SWidget> SKbuUi::YearBar()
{
	const auto& St = World().State();
	std::set<int32> Years = {St.year};
	for (const auto& A : St.archives)
	{
		if (A.league == StatLeague)
		{
			Years.insert(A.year);
		}
	}
	if (!Years.count(StatYear))
	{
		StatYear = St.year;
	}
	TArray<int32> All;
	TArray<FString> Names;
	for (const int32 Y : Years)
	{
		All.Add(Y);
		Names.Add(FString::Printf(TEXT("%d년"), Y));
	}
	return SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().AutoWidth()[Strips({TEXT("1군"), TEXT("퓨처스")}, StatLeague, [this](int32 I) { StatLeague = I; Session->Touch(); })]
		+ SHorizontalBox::Slot().AutoWidth().Padding(16, 0, 0, 0)[Spin(TEXT("시즌"), Names, All.Find(StatYear), [this, All](int32 I) { StatYear = All[I]; Session->Touch(); }, false, 110)];
}

TSharedRef<SWidget> SKbuUi::Standings()
{
	const TSharedRef<SWidget> Bar = YearBar();
	const auto& W = World();
	const auto& St = W.State();
	const auto& League = W.Pack().leagues[StatLeague];
	const kbu::universe::SeasonArchive* Old = nullptr;
	for (const auto& A : St.archives)
	{
		Old = A.year == StatYear && A.league == StatLeague ? &A : Old;
	}
	const std::vector<kbu::league::StandingRow> All = Old ? Old->standings : W.Standings(StatLeague);
	const auto* Now = W.Season(StatLeague);
	const std::vector<kbu::league::SeriesState> Series = Old ? Old->series : Now ? Now->series : std::vector<kbu::league::SeriesState>();
	const bool bRunning = !Old && Now && Now->phase == kbu::universe::Phase::Regular;
	// 고른 구단의 자세한 성적
	auto Detail = [this, bRunning](const kbu::league::StandingRow& R, int32 Rank)
	{
		return [this, R, Rank, bRunning]
		{
			auto Wlt = [](int32 Win, int32 Loss, int32 Tie) { return FString::Printf(TEXT("%d승 %d패"), Win, Loss) + (Tie > 0 ? FString::Printf(TEXT(" %d무"), Tie) : FString()); };
			const FString Race = !bRunning || R.Games() == 0 ? FString() : R.magicNumber == 0 ? FString(TEXT("1위 확정")) : R.magicNumber > 0 ? FString::Printf(TEXT("1위까지 %d승"), R.magicNumber)
				: R.tragicNumber == 0 ? FString(TEXT("포스트시즌 탈락")) : R.tragicNumber > 0 ? FString::Printf(TEXT("탈락까지 %d"), R.tragicNumber) : FString();
			TSharedRef<SVerticalBox> Box = SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight()[SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0, 0, 20, 0)[Badge(R.team, 76)]
					+ SHorizontalBox::Slot().FillWidth(1.0f).VAlign(VAlign_Center)[SNew(SVerticalBox)
						+ SVerticalBox::Slot().AutoHeight()[Cut(KbuToFString(World().Pack().GetTeam(R.team).shortName), 28, KbuInk, true)]
						+ SVerticalBox::Slot().AutoHeight()[Cut(Wlt(R.wins, R.losses, R.ties), 15, KbuDim)]]
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[Text(FString::Printf(TEXT("%d위"), Rank), 40, KbuInk, true)]]
				+ SVerticalBox::Slot().AutoHeight().Padding(0, 18, 0, 16)[Rule(Hex(KbuNavy), 2)]
				+ SVerticalBox::Slot().AutoHeight()[SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().FillWidth(1.0f)[Stat(FString::Printf(TEXT("%.3f"), R.pct).RightChop(R.pct < 1.0 ? 1 : 0), TEXT("승률"), 34)]
					+ SHorizontalBox::Slot().FillWidth(1.0f)[Stat(FString::Printf(TEXT("%.1f"), R.gamesBehind), TEXT("게임차"), 34)]
					+ SHorizontalBox::Slot().FillWidth(1.0f)[Stat(FString::Printf(TEXT("%+d"), R.runsFor - R.runsAgainst), TEXT("득실차"), 34, R.runsFor >= R.runsAgainst ? KbuGood : KbuBad)]]
				+ SVerticalBox::Slot().AutoHeight().Padding(0, 16, 0, 10)[Rule(Hex(0xCFD5DB))]
				+ SVerticalBox::Slot().AutoHeight()[Pair(TEXT("연속"), KbuToFString(R.streak))]
				+ SVerticalBox::Slot().AutoHeight()[Pair(TEXT("최근 10경기"), Wlt(R.last10W, R.last10L, R.last10T))]
				+ SVerticalBox::Slot().AutoHeight()[Pair(TEXT("홈 경기"), Wlt(R.homeW, R.homeL, R.homeT))]
				+ SVerticalBox::Slot().AutoHeight()[Pair(TEXT("원정 경기"), Wlt(R.awayW, R.awayL, R.awayT))]
				+ SVerticalBox::Slot().AutoHeight()[Pair(TEXT("득점"), FString::FromInt(R.runsFor))]
				+ SVerticalBox::Slot().AutoHeight()[Pair(TEXT("실점"), FString::FromInt(R.runsAgainst))];
			if (!Race.IsEmpty())
			{
				Box->AddSlot().AutoHeight()[Pair(TEXT("순위 싸움"), Race, KbuGold)];
			}
			return Paper(Box, FMargin(40, 32));
		};
	};
	// 지구가 있으면(퓨처스 북부·남부) 지구마다 순위와 게임차를 따로 낸다
	auto Group = [&](const std::vector<TeamId>* Teams)
	{
		TArray<FRow> Rows;
		const kbu::league::StandingRow* First = nullptr;
		const kbu::league::StandingRow* Prev = nullptr;
		int32 Rank = 0;
		for (const auto& R : All)
		{
			if (Teams && std::find(Teams->begin(), Teams->end(), R.team) == Teams->end())
			{
				continue;
			}
			First = First ? First : &R;
			Rank = Prev && Prev->pct == R.pct ? Rank : Rows.Num() + 1;
			Prev = &R;
			const double Behind = Teams ? ((First->wins - R.wins) + (R.losses - First->losses)) / 2.0 : R.gamesBehind;
			FRow Row;
			Row.Cells = {FString::FromInt(Teams ? Rank : R.displayRank), Teams ? KbuToFString(W.Pack().GetTeam(R.team).shortName) : TeamName(R.team), FString::FromInt(R.Games()), FString::FromInt(R.wins), FString::FromInt(R.losses), FString::FromInt(R.ties),
				FString::Printf(TEXT("%.3f"), R.pct), FString::Printf(TEXT("%.1f"), Behind), KbuToFString(R.streak)};
			if (!Teams)
			{
				Row.Cells.Add(FString::Printf(TEXT("%d-%d-%d"), R.last10W, R.last10T, R.last10L));
			}
			Row.bMark = Ours(R.team);
			Row.Look = Detail(R, Teams ? Rank : R.displayRank);
			Rows.Add(MoveTemp(Row));
		}
		TArray<FColumn> Columns = {{TEXT("순위"), 60}, {TEXT("팀"), 230}, {TEXT("경기"), 64}, {TEXT("승"), 56}, {TEXT("패"), 56}, {TEXT("무"), 56}, {TEXT("승률"), 84}, {TEXT("게임차"), 78}, {TEXT("연속"), 72}};
		if (!Teams)
		{
			Columns.Add({TEXT("최근 10경기"), 124});
		}
		return Table(Columns, Rows, -1.0f, FString(), 52);
	};
	TSharedRef<SHorizontalBox> Groups = SNew(SHorizontalBox);
	if (League.divisions.empty())
	{
		Groups->AddSlot().FillWidth(1.0f)[Group(nullptr)];
	}
	for (std::size_t I = 0; I < League.divisions.size(); ++I)
	{
		Groups->AddSlot().FillWidth(1.0f).Padding(0, 0, 10, 0)[SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 6)[Text(I < League.divisionNames.size() ? KbuToFString(League.divisionNames[I]) : FString(), 17, KbuInk, true)]
			+ SVerticalBox::Slot().FillHeight(1.0f)[Group(&League.divisions[I])]];
	}
	return Split(SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 10)[Bar]
			+ SVerticalBox::Slot().AutoHeight()[SNew(SBox).HeightOverride(606)[Groups]]
			+ SVerticalBox::Slot().FillHeight(1.0f).Padding(0, 6, 18, 0)[Bracket(Series, All, StatYear == St.year)],
		Peek(), 1100);
}

// 아래 라운드부터 차례로. 한 시리즈를 고르면 오른쪽에 치른 경기가 나온다
TSharedRef<SWidget> SKbuUi::Bracket(const std::vector<kbu::league::SeriesState>& Series, const std::vector<kbu::league::StandingRow>& Rows, bool bNow)
{
	using Kind = kbu::domain::BracketSlot::Kind;
	const auto& W = World();
	const auto& League = W.Pack().leagues[StatLeague];
	const auto& Rounds = League.postseason.rounds;
	const bool bGuess = Series.empty(); // 정규시즌 중: 지금 순위대로 채워 보여 준다
	auto RoundName = [&Rounds](const std::string& Id)
	{
		const auto It = std::find_if(Rounds.begin(), Rounds.end(), [&Id](const auto& R) { return R.id == Id; });
		return It == Rounds.end() ? FString() : KbuToFString(It->nameKo).Replace(TEXT(" 결정전"), TEXT(""));
	};
	auto SlotName = [&](const kbu::domain::BracketSlot& Slot, TeamId& Out) -> FString
	{
		if (Slot.kind == Kind::Winner)
		{
			return RoundName(Slot.roundId) + TEXT(" 승자");
		}
		const std::vector<TeamId>* Part = Slot.kind == Kind::DivisionSeed && static_cast<std::size_t>(Slot.division) < League.divisions.size() ? &League.divisions[Slot.division] : nullptr;
		int32 Left = Slot.seed;
		for (const auto& R : Rows)
		{
			if ((!Part || std::find(Part->begin(), Part->end(), R.team) != Part->end()) && --Left == 0)
			{
				Out = R.team;
			}
		}
		const FString Group = Part && static_cast<std::size_t>(Slot.division) < League.divisionNames.size() ? KbuToFString(League.divisionNames[Slot.division]) + TEXT(" ") : FString();
		return Group + FString::Printf(TEXT("%d위"), Slot.seed);
	};
	TSharedRef<SHorizontalBox> Line = SNew(SHorizontalBox);
	for (std::size_t I = 0; I < Rounds.size(); ++I)
	{
		const auto& Round_ = Rounds[I];
		const kbu::league::SeriesState* S = I < Series.size() ? &Series[I] : nullptr;
		TeamId Ids[2];
		FString Names[2] = {SlotName(Round_.slotA, Ids[0]), SlotName(Round_.slotB, Ids[1])};
		int32 Wins[2] = {Round_.higherStartWins, 0};
		if (S && S->ready)
		{
			Ids[0] = S->higher;
			Ids[1] = S->lower;
			Wins[0] = S->winsHigher;
			Wins[1] = S->winsLower;
			for (int32 K = 0; K < 2; ++K)
			{
				const int32 Seed = K == 0 ? S->higherSeed : S->lowerSeed;
				Names[K] = Seed > 0 && League.divisions.empty() ? FString::Printf(TEXT("%d위"), Seed) : FString();
			}
		}
		const FString Rule_ = Round_.maxGames == 1 ? FString(TEXT("단판")) : FString::Printf(TEXT("%d승 먼저"), Round_.winsNeeded);
		TSharedRef<SVerticalBox> Box = SNew(SVerticalBox);
		Box->AddSlot().AutoHeight().Padding(0, 0, 0, 4)[SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().FillWidth(1.0f)[Cut(RoundName(Round_.id), 16, KbuInk, true)]
			+ SHorizontalBox::Slot().AutoWidth()[Text(Rule_, 14, KbuDim)]];
		for (int32 K = 0; K < 2; ++K)
		{
			const bool bWon = S && S->done && S->winner == Ids[K];
			const bool bLost = S && S->done && S->winner != Ids[K];
			const bool bKnown = Ids[K].IsValid();
			const FLinearColor Ink = bLost || !bKnown ? KbuDim : KbuInk;
			Box->AddSlot().AutoHeight()[SNew(SBox).HeightOverride(42)[SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0, 0, bKnown ? 10 : 0, 0)[Badge(Ids[K], 30)]
				+ SHorizontalBox::Slot().FillWidth(1.0f).VAlign(VAlign_Center)[Cut(bKnown ? KbuToFString(W.Pack().GetTeam(Ids[K]).shortName) + (Names[K].IsEmpty() ? FString() : TEXT(" ") + Names[K]) : Names[K], 17, Ink, bWon || (bKnown && !bLost))]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[Text(S && S->ready ? FString::FromInt(Wins[K]) : FString(), 18, Ink, true)]]];
		}
		std::vector<kbu::universe::GameRecord> Played;
		for (const auto& G : W.State().games)
		{
			if (bNow && G.league == StatLeague && G.type == kbu::league::GameType::Postseason && G.roundId == Round_.id)
			{
				Played.push_back(G);
			}
		}
		const FString Title_ = KbuToFString(Round_.nameKo);
		const FString Lead_ = Rule_ + (Round_.higherStartWins > 0 ? FString::Printf(TEXT(", 윗순위가 %d승을 안고 시작"), Round_.higherStartWins) : FString()) + (bGuess ? TEXT(". 지금 순위로 본 대진입니다") : TEXT(""));
		TFunction<TSharedRef<SWidget>()> Look = [this, Title_, Lead_, Played, A = Ids[0], B = Ids[1], NameA = Names[0], NameB = Names[1], WinsA = Wins[0], WinsB = Wins[1], bReady = S && S->ready]
		{
			const auto& Pack = World().Pack();
			auto Half = [&](TeamId T, const FString& Name)
			{
				return SNew(SVerticalBox)
					+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)[Badge(T, 80)]
					+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(0, 8, 0, 0)[Text(T.IsValid() ? KbuToFString(Pack.GetTeam(T).shortName) : Name, 21, KbuInk, true)]
					+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)[Text(T.IsValid() ? Name : FString(), 14, KbuDim)];
			};
			TSharedRef<SVerticalBox> Box_ = SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight()[Text(Title_, 27, KbuInk, true)]
				+ SVerticalBox::Slot().AutoHeight()[Wrap(Lead_, 14, KbuDim)]
				+ SVerticalBox::Slot().AutoHeight().Padding(0, 16, 0, 22)[Rule(Hex(KbuNavy), 2)]
				+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 18)[SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().FillWidth(1.0f).VAlign(VAlign_Center)[Half(A, NameA)]
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[Text(bReady ? FString::Printf(TEXT("%d : %d"), WinsA, WinsB) : FString(TEXT("VS")), 36, KbuInk, true)]
					+ SHorizontalBox::Slot().FillWidth(1.0f).VAlign(VAlign_Center)[Half(B, NameB)]];
			for (std::size_t K = 0; K < Played.size(); ++K)
			{
				const auto& G = Played[K];
				Box_->AddSlot().AutoHeight().Padding(0, 0, 0, 4)[Deed(FString::Printf(TEXT("%d차전  %s %d : %d %s"), static_cast<int32>(K) + 1, *KbuToFString(Pack.GetTeam(G.away).shortName), G.awayRuns, G.homeRuns, *KbuToFString(Pack.GetTeam(G.home).shortName)), [this, Id = G.id] { Session->OpenPast(Id); })];
			}
			return Paper(Box_, FMargin(40, 32));
		};
		Line->AddSlot().FillWidth(1.0f).Padding(0, 0, I + 1 < Rounds.size() ? 8 : 0, 0)[Band(SNew(SBox).Padding(FMargin(12, 10, 14, 6))[Box], 140, S && S->ready && (Ours(Ids[0]) || Ours(Ids[1])), [] {}, Title_, MoveTemp(Look))];
	}
	const TeamId Best = kbu::league::Champion(Series);
	const FString Head = Best.IsValid() ? FString::Printf(TEXT("포스트시즌, 우승 %s"), *TeamName(Best)) : bGuess ? FString(TEXT("포스트시즌, 지금 순위로 끝나면")) : FString(TEXT("포스트시즌"));
	return SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 8)[Text(Head, 17, Best.IsValid() ? KbuGold : KbuInk, true)]
		+ SVerticalBox::Slot().AutoHeight()[Line];
}
TSharedRef<SWidget> SKbuUi::Records()
{
	const auto F = Session->Franchise();
	const auto& W = World();
	const TSharedRef<SWidget> Bar = YearBar();
	const auto& Report = F->Report(StatYear, StatLeague);
	auto Last = [](const kbu::stats::PlayerReport* R) { return R && !R->teams.empty() ? R->teams.back() : TeamId(); };
	const TSharedRef<SWidget> Kind = Strips({TEXT("우리 타자"), TEXT("우리 투수"), TEXT("부문별 순위"), TEXT("통산 순위"), TEXT("한 시즌 최고"), TEXT("달성 기록"), TEXT("과거 기록실")}, RecordsKind, [this](int32 I) { RecordsKind = I; RoomPerson = -1; Session->Touch(); });
	if (RecordsKind == 6)
	{
		return SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 10)[Kind]
			+ SVerticalBox::Slot().FillHeight(1.0f)[RoomPerson >= 0 ? OldPerson() : YearRoom()];
	}
	if (RecordsKind >= 3) // 연도와 상관없는 기록
	{
		return Split(SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 10)[Kind]
				+ SVerticalBox::Slot().FillHeight(1.0f)[RecordsKind == 5 ? Milestones() : RankBoards(RecordsKind == 4)],
			Peek(), RecordsKind < 2 ? 1100 : 1010);
	}
	TSharedPtr<SWidget> Page;
	if (RecordsKind == 2)
	{
		const TTuple<const char*, const TCHAR*, int32> Kinds[] = {{"avg", TEXT("타율"), 3}, {"hr", TEXT("홈런"), 0}, {"rbi", TEXT("타점"), 0}, {"ops", TEXT("OPS"), 3}, {"sb", TEXT("도루"), 0}, {"war", TEXT("타자 WAR"), 2},
			{"era", TEXT("평균자책"), 2}, {"w", TEXT("승"), 0}, {"sv", TEXT("세이브"), 0}, {"hld", TEXT("홀드"), 0}, {"so_p", TEXT("탈삼진"), 0}, {"war_p", TEXT("투수 WAR"), 2}};
		TArray<FString> Names[2];
		for (int32 I = 0; I < 12; ++I)
		{
			Names[I / 6].Add(Kinds[I].Get<1>());
		}
		const auto& [Key, Name, Digits] = Kinds[FMath::Clamp(LeaderKind, 0, 11)];
		TArray<FBand> Rows;
		if (const auto Top = kbu::stats::Leaders(Report, W.StatsParams(), Key, 30))
		{
			const double Best = Top.Value().empty() ? 1.0 : Top.Value().front().value;
			for (const auto& E : Top.Value())
			{
				const TeamId T = Last(Report.Find(E.player));
				FBand B = Man(E.player, false);
				B.Lead = FString::FromInt(Rows.Num() + 1);
				B.Club = T;
				B.Num = FString::Printf(TEXT("%.*f"), Digits, E.value);
				B.bMark = Ours(T);
				B.Look = [this, Id = E.player, Rank = B.Lead, Value = B.Num, What = FString(Name)]
				{
					return Sheet(Id, nullptr, SNew(SHorizontalBox)
						+ SHorizontalBox::Slot().FillWidth(1.0f)[Stat(Rank + TEXT("위"), TEXT("리그 순위"), 40)]
						+ SHorizontalBox::Slot().FillWidth(1.4f)[Stat(Value, What, 40)]);
				};
				B.Fill = Best > 0.0 && E.value > 0.0 ? static_cast<float>(FCStringAnsi::Strcmp(Key, "era") == 0 ? Best / E.value : E.value / Best) : 0.0f;
				Rows.Add(MoveTemp(B));
			}
		}
		Page = SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 12)[SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth().Padding(0, 0, 10, 0)[Spin(TEXT("부문"), {TEXT("타자"), TEXT("투수")}, LeaderKind / 6, [this](int32 I) { LeaderKind = I * 6; Session->Touch(); }, false, 60)]
				+ SHorizontalBox::Slot().AutoWidth()[Strips(Names[LeaderKind / 6], LeaderKind % 6, [this](int32 I) { LeaderKind = LeaderKind / 6 * 6 + I; Session->Touch(); })]]
			+ SVerticalBox::Slot().FillHeight(1.0f)[Rows.IsEmpty() ? StaticCastSharedRef<SWidget>(Text(TEXT("이 시즌에는 아직 기록이 없습니다"), 16, KbuDim)) : Bands(Rows, FString::Printf(TEXT("lead%d"), LeaderKind), 62)];
	}
	else
	{
		const bool bBat = RecordsKind == 0;
		std::vector<const kbu::stats::PlayerReport*> List;
		for (const auto& R : Report.players)
		{
			if (Ours(Last(&R)) && (bBat ? R.bat.pa > 0 : R.pit.bf > 0))
			{
				List.push_back(&R);
			}
		}
		std::sort(List.begin(), List.end(), [bBat](auto* A, auto* B) { return bBat ? A->bat.pa > B->bat.pa : A->pit.outs > B->pit.outs; });
		TArray<FRow> Rows;
		auto Num = [](double V, int32 D) { return FString::Printf(TEXT("%.*f"), D, V); };
		for (const auto* R : List)
		{
			FRow Row;
			const FString Name = KbuToFString(W.Pack().GetPlayer(R->player).nameKo);
			const auto& B = R->bat;
			const auto& P = R->pit;
			Row.Cells = bBat ? TArray<FString>{Name, FString::FromInt(B.g), FString::FromInt(B.pa), Num(B.Avg(), 3), Num(B.Obp(), 3), Num(B.Slg(), 3), Num(B.Ops(), 3), FString::FromInt(B.hr), FString::FromInt(B.rbi), FString::FromInt(B.sb), Num(R->wrcPlus, 0), Num(R->batterWar, 2)}
							 : TArray<FString>{Name, FString::FromInt(P.g), FString::FromInt(P.gs), IpKo(P), FString::FromInt(P.w), FString::FromInt(P.l), FString::FromInt(P.sv), FString::FromInt(P.hld), Num(P.Era(), 2), FString::FromInt(P.so), Num(R->fip, 2), Num(R->pitcherWar, 2)};
			Row.Click = [this, Id = R->player] { OpenPlayer(Id); };
			Row.Who = R->player;
			Row.Look = [this, Id = R->player, bBat, B, P]
			{
				TSharedRef<SVerticalBox> More = SNew(SVerticalBox) + SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 6)[Text(TEXT("시즌 기록"), 18, KbuInk, true)];
				auto Put = [&More](const TCHAR* Name_, const FString& Value) { More->AddSlot().AutoHeight()[Pair(Name_, Value)]; };
				if (bBat)
				{
					Put(TEXT("경기"), FString::FromInt(B.g));
					Put(TEXT("안타"), FString::FromInt(B.h));
					Put(TEXT("2루타·3루타"), FString::Printf(TEXT("%d·%d"), B.d2, B.d3));
					Put(TEXT("볼넷·삼진"), FString::Printf(TEXT("%d·%d"), B.bb + B.ibb, B.so));
					Put(TEXT("OPS"), FString::Printf(TEXT("%.3f"), B.Ops()));
				}
				else
				{
					Put(TEXT("경기·선발"), FString::Printf(TEXT("%d·%d"), P.g, P.gs));
					Put(TEXT("이닝"), IpKo(P));
					Put(TEXT("피안타·피홈런"), FString::Printf(TEXT("%d·%d"), P.h, P.hr));
					Put(TEXT("볼넷"), FString::FromInt(P.bb + P.ibb));
					Put(TEXT("이닝당 출루"), FString::Printf(TEXT("%.2f"), P.Whip()));
				}
				return Sheet(Id, nullptr, nullptr, More);
			};
			Rows.Add(MoveTemp(Row));
		}
		TArray<FColumn> Columns = {{TEXT("이름"), 130}};
		for (const TCHAR* C : bBat ? std::initializer_list<const TCHAR*>{TEXT("경기"), TEXT("타석"), TEXT("타율"), TEXT("출루"), TEXT("장타"), TEXT("OPS"), TEXT("홈런"), TEXT("타점"), TEXT("도루"), TEXT("wRC+"), TEXT("WAR")}
								   : std::initializer_list<const TCHAR*>{TEXT("경기"), TEXT("선발"), TEXT("이닝"), TEXT("승"), TEXT("패"), TEXT("세"), TEXT("홀"), TEXT("평균자책"), TEXT("탈삼진"), TEXT("FIP"), TEXT("WAR")})
		{
			Columns.Add({C, 76});
		}
		Page = Table(Columns, Rows, -1.0f, bBat ? TEXT("ourbats") : TEXT("ourarms"), 52);
	}
	return Split(SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 8)[Kind]
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 12)[Bar]
			+ SVerticalBox::Slot().FillHeight(1.0f)[Page.ToSharedRef()],
		Peek(), RecordsKind < 2 ? 1100 : 1010);
}

TSharedRef<SWidget> SKbuUi::RankBoards(bool bSeason)
{
	using kbu::universe::PlayerStatus;
	using kbu::universe::RecordStat;
	const auto& W = World();
	const auto& Desk = Session->Franchise()->Desk();
	std::vector<RecordStat> Stats = RecordsBoard == 0
		? std::vector<RecordStat>{RecordStat::Hits, RecordStat::HomeRuns, RecordStat::Rbi, RecordStat::Runs, RecordStat::Steals, RecordStat::BatterGames}
		: std::vector<RecordStat>{RecordStat::Wins, RecordStat::Saves, RecordStat::Holds, RecordStat::Strikeouts, RecordStat::Outs, RecordStat::PitcherGames};
	if (bSeason) // 실제 시즌 최고 자료가 없는 부문은 뺀다
	{
		Stats.erase(std::remove_if(Stats.begin(), Stats.end(), [](RecordStat S) { return S == RecordStat::BatterGames || S == RecordStat::PitcherGames || S == RecordStat::Outs; }), Stats.end());
	}
	BoardStat = FMath::Clamp(BoardStat, 0, static_cast<int32>(Stats.size()) - 1);
	TArray<FString> Names;
	for (const RecordStat S : Stats)
	{
		Names.Add(KbuToFString(std::string(kbu::universe::RecordStatKo(S))));
	}
	const RecordStat S = Stats[BoardStat];
	const auto Top = bSeason ? Desk.SeasonTop(W, S, 30) : Desk.CareerTop(W, S, 30);
	const int32 Best = Top.empty() ? 1 : FMath::Max(Top.front().value, 1);
	TArray<FBand> Rows;
	for (const auto& K : Top)
	{
		FBand B;
		const FString Value = S == RecordStat::Outs ? FString::Printf(TEXT("%d.%d"), K.value / 3, K.value % 3) : FString::FormatAsNumber(K.value);
		B.Lead = FString::FromInt(K.rank);
		B.Name = KbuToFString(K.name);
		B.Sub = KbuToFString(K.team);
		B.Num = Value;
		B.Fill = static_cast<float>(K.value) / Best;
		B.Club = TeamByName(KbuToFString(K.team));
		B.NameInk = KbuDim;
		if (K.player.IsValid())
		{
			const auto& P = W.GetPerson(K.player);
			const bool bGone = P.status == PlayerStatus::Retired;
			B.Sub = bGone ? TEXT("은퇴") : P.org.IsValid() ? TeamName(P.org) : KbuToFString(std::string(kbu::universe::PlayerStatusKo(P.status)));
			B.Club = P.org.IsValid() ? P.org : B.Club;
			B.NameInk = bGone ? KbuDim : KbuInk;
			B.bMark = !bGone && Ours(P.org);
			B.Who = K.player;
			B.Click = [this, Id = K.player] { OpenPlayer(Id); };
		}
		else
		{
			B.Look = [this, Name = B.Name, Team = B.Sub, Value, Rank = K.rank, Year = K.year, What = Names[BoardStat], bSeason]
			{
				return Paper(SNew(SVerticalBox)
					+ SVerticalBox::Slot().AutoHeight()[Text(Name, 34, KbuInk, true)]
					+ SVerticalBox::Slot().AutoHeight()[Text(Team, 16, KbuDim)]
					+ SVerticalBox::Slot().AutoHeight().Padding(0, 20, 0, 16)[Rule(Hex(KbuNavy), 2)]
					+ SVerticalBox::Slot().AutoHeight()[Text(Value, 64, KbuInk, true)]
					+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 14)[Text(bSeason ? FString::Printf(TEXT("%d년 %s"), Year, *What) : TEXT("통산 ") + What, 18, KbuDim)]
					+ SVerticalBox::Slot().AutoHeight()[Pair(TEXT("순위"), FString::Printf(TEXT("%d위"), Rank))]
					+ SVerticalBox::Slot().AutoHeight()[Pair(TEXT("자료"), TEXT("실제 KBO 기록"))]);
			};
		}
		if (bSeason)
		{
			B.Sub = FString::Printf(TEXT("%d년, "), K.year) + B.Sub;
		}
		Rows.Add(MoveTemp(B));
	}
	return SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 12)[SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().Padding(0, 0, 10, 0)[Spin(TEXT("부문"), {TEXT("타자"), TEXT("투수")}, RecordsBoard, [this](int32 N) { RecordsBoard = N; BoardStat = 0; Session->Touch(); }, false, 60)]
			+ SHorizontalBox::Slot().AutoWidth()[Strips(Names, BoardStat, [this](int32 I) { BoardStat = I; Session->Touch(); })]]
		+ SVerticalBox::Slot().FillHeight(1.0f)[Bands(Rows, FString::Printf(TEXT("board%d-%d-%d"), bSeason ? 1 : 0, RecordsBoard, BoardStat), 62)]
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 8, 0, 0)[Text(bSeason ? TEXT("실제 KBO 한 시즌 최고 기록과 이 세계의 기록을 함께 봅니다") : TEXT("실제 KBO 통산 기록에 이 세계의 1군 정규시즌 기록을 더했습니다"), 13, KbuDim)];
}

// 1982년부터 운영 직전 해까지는 실제 기록, 그 뒤는 이 세계의 1군 정규시즌
TSharedRef<SWidget> SKbuUi::YearRoom()
{
	const auto F = Session->Franchise();
	const auto& W = World();
	const auto& Real = F->RealYears();
	const auto& Book = bRoomArms ? Real.pitchers : Real.batters;
	auto N = [](int32 V) { return FString::FromInt(V); };
	auto D = [](double V, int32 Digits) { return FString::Printf(TEXT("%.*f"), Digits, V); };
	auto Find = SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(12, 0, 8, 0)[Text(TEXT("이름으로 찾기"), 16, KbuDim)]
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[SNew(SBox).WidthOverride(200).HeightOverride(50)[Field(SNew(SEditableTextBox).Style(&Writing()).Font(Font(16)).Text(FText::FromString(RoomName)).HintText(FText::FromString(TEXT("이름 쓰고 Enter"))).OnTextCommitted_Lambda([this](const FText& T, ETextCommit::Type How)
			{
				if (How == ETextCommit::OnEnter)
				{
					RoomName = T.ToString().TrimStartAndEnd();
					Session->Touch();
				}
			}), TEXT("이름 찾기"))]];
	if (!RoomName.IsEmpty())
	{
		Find->AddSlot().AutoWidth().Padding(8, 0)[SNew(SBox).HeightOverride(50)[Press(TEXT("연도별로 돌아가기"), [this] { RoomName.Reset(); Session->Touch(); }, false, 16)]];
	}

	if (!RoomName.IsEmpty())
	{
		struct FSpan
		{
			int32 First = 0;
			int32 Last = 0;
			TArray<FString> Clubs;
			kbu::universe::CareerLine Sum;
		};
		std::map<uint32, FSpan> Found;
		for (const auto& [Year, List] : Book)
		{
			for (const auto& L : List)
			{
				if (KbuToFString(Real.people[L.person].name).Contains(RoomName))
				{
					FSpan& S = Found[L.person];
					S.First = S.First == 0 ? Year : S.First;
					S.Last = Year;
					S.Clubs.AddUnique(KbuToFString(Real.teams[L.team]));
					S.Sum.bat.Add(L.line.bat);
					S.Sum.pit.Add(L.line.pit);
				}
			}
		}
		TArray<FRow> Rows;
		for (const auto& [Who, S] : Found)
		{
			FRow R;
			const auto& B = S.Sum.bat;
			const auto& P = S.Sum.pit;
			R.Cells = {KbuToFString(Real.people[Who].name), FString::Printf(TEXT("%d~%d"), S.First, S.Last), FString::Join(S.Clubs, TEXT(", "))};
			R.Cells.Append(bRoomArms ? TArray<FString>{N(P.g), IpKo(P), N(P.w), N(P.l), N(P.sv), N(P.hld), N(P.so), D(P.Era(), 2)} : TArray<FString>{N(B.g), N(B.pa), N(B.h), N(B.hr), N(B.rbi), N(B.sb), N(B.bb), D(B.Avg(), 3)});
			R.Click = [this, Who] { RoomPerson = static_cast<int32>(Who); Session->Touch(); };
			Rows.Add(MoveTemp(R));
		}
		TArray<FColumn> Columns = {{TEXT("이름"), 120}, {TEXT("기간"), 120}, {TEXT("구단"), 330}};
		for (const TCHAR* C : bRoomArms ? std::initializer_list<const TCHAR*>{TEXT("경기"), TEXT("이닝"), TEXT("승"), TEXT("패"), TEXT("세"), TEXT("홀"), TEXT("탈삼진"), TEXT("평균자책")} : std::initializer_list<const TCHAR*>{TEXT("경기"), TEXT("타석"), TEXT("안타"), TEXT("홈런"), TEXT("타점"), TEXT("도루"), TEXT("볼넷"), TEXT("타율")})
		{
			Columns.Add({C, 80});
		}
		return SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 12)[SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth()[Choice(TEXT("부문"), {TEXT("타자"), TEXT("투수")}, bRoomArms ? 1 : 0, [this](int32 I) { bRoomArms = I == 1; RoomSort = 0; Session->Touch(); })]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[Find]]
			+ SVerticalBox::Slot().FillHeight(1.0f)[Rows.IsEmpty() ? StaticCastSharedRef<SWidget>(Text(bRoomArms ? TEXT("그 이름으로 던진 기록이 없습니다. 타자로도 찾아보세요") : TEXT("그 이름으로 친 기록이 없습니다. 투수로도 찾아보세요"), 16, KbuDim)) : Table(Columns, Rows, -1.0f, FString(), 50)];
	}

	// 연도 고르기: 10년 단위와 그 안의 해
	std::set<int32> Years;
	for (const auto& [Year, List] : Book)
	{
		Years.insert(Year);
	}
	const int32 LastReal = Years.empty() ? 0 : *Years.rbegin();
	for (const auto& A : W.State().archives)
	{
		if (A.league == 0)
		{
			Years.insert(A.year);
		}
	}
	Years.insert(W.State().year);
	if (!Years.count(RoomYear))
	{
		RoomYear = LastReal > 0 ? LastReal : *Years.rbegin();
	}
	TArray<FString> Decades;
	TArray<int32> Starts;
	TArray<FString> Names;
	TArray<int32> Inside;
	for (const int32 Y : Years)
	{
		if (Starts.IsEmpty() || Starts.Last() != Y / 10 * 10)
		{
			Starts.Add(Y / 10 * 10);
			Decades.Add(FString::Printf(TEXT("%d년대"), Y / 10 * 10));
		}
		if (Y / 10 == RoomYear / 10)
		{
			Inside.Add(Y);
			Names.Add(N(Y));
		}
	}

	struct FLine
	{
		FString Name;
		FString Team;
		kbu::universe::CareerLine Line;
		bool bRuns = true;
		PlayerId Player;
		int32 Person = -1;
	};
	std::vector<FLine> All;
	const auto It = Book.find(RoomYear);
	if (It != Book.end())
	{
		for (const auto& L : It->second)
		{
			All.push_back({KbuToFString(Real.people[L.person].name), KbuToFString(Real.teams[L.team]), L.line, L.runs, Real.people[L.person].player, static_cast<int32>(L.person)});
		}
	}
	else
	{
		for (const auto& R : F->Report(RoomYear, 0).players)
		{
			if (bRoomArms ? R.pit.bf > 0 : R.bat.pa > 0)
			{
				FLine L;
				L.Name = KbuToFString(W.Pack().GetPlayer(R.player).nameKo);
				L.Team = R.teams.empty() ? FString() : KbuToFString(W.Pack().GetTeam(R.teams.back()).shortName);
				L.Line.bat = R.bat;
				L.Line.pit = R.pit;
				L.Player = R.player;
				All.push_back(MoveTemp(L));
			}
		}
	}
	TArray<FString> Clubs;
	int32 Games = 0;
	for (const FLine& L : All)
	{
		Clubs.AddUnique(L.Team);
	}
	for (const auto& L : It != Book.end() ? Real.batters.at(RoomYear) : std::vector<kbu::universe::RealSeasons::Line>())
	{
		Games = FMath::Max(Games, L.line.bat.g);
	}
	if (It == Book.end())
	{
		Games = F->Report(RoomYear, 0).league.teamGames;
	}
	Clubs.Sort();
	Clubs.Insert(TEXT("전체"), 0);
	const int32 Club_ = RoomTeam.IsEmpty() ? 0 : Clubs.Find(RoomTeam);

	// 차례. 비율 기록은 규정타석(팀 경기 x 3.1)·규정이닝(팀 경기 x 1)을 채운 선수만
	using FGet = double (*)(const kbu::universe::CareerLine&);
	const TTuple<const TCHAR*, FGet, bool> BatSorts[] = {{TEXT("타석"), [](const kbu::universe::CareerLine& L) -> double { return L.bat.pa; }, false}, {TEXT("타율"), [](const kbu::universe::CareerLine& L) { return L.bat.Avg(); }, true},
		{TEXT("안타"), [](const kbu::universe::CareerLine& L) -> double { return L.bat.h; }, false}, {TEXT("홈런"), [](const kbu::universe::CareerLine& L) -> double { return L.bat.hr; }, false}, {TEXT("타점"), [](const kbu::universe::CareerLine& L) -> double { return L.bat.rbi; }, false},
		{TEXT("도루"), [](const kbu::universe::CareerLine& L) -> double { return L.bat.sb; }, false}, {TEXT("장타율"), [](const kbu::universe::CareerLine& L) { return L.bat.Slg(); }, true}};
	const TTuple<const TCHAR*, FGet, bool> PitSorts[] = {{TEXT("이닝"), [](const kbu::universe::CareerLine& L) -> double { return L.pit.outs; }, false}, {TEXT("평균자책"), [](const kbu::universe::CareerLine& L) { return -L.pit.Era(); }, true},
		{TEXT("승"), [](const kbu::universe::CareerLine& L) -> double { return L.pit.w; }, false}, {TEXT("세이브"), [](const kbu::universe::CareerLine& L) -> double { return L.pit.sv; }, false}, {TEXT("홀드"), [](const kbu::universe::CareerLine& L) -> double { return L.pit.hld; }, false},
		{TEXT("탈삼진"), [](const kbu::universe::CareerLine& L) -> double { return L.pit.so; }, false}, {TEXT("경기"), [](const kbu::universe::CareerLine& L) -> double { return L.pit.g; }, false}};
	TArray<FString> Sorts;
	for (int32 I = 0; I < 7; ++I)
	{
		Sorts.Add(bRoomArms ? PitSorts[I].Get<0>() : BatSorts[I].Get<0>());
	}
	const auto& Sort = bRoomArms ? PitSorts[RoomSort] : BatSorts[RoomSort];
	const FGet Value = Sort.Get<1>();
	All.erase(std::remove_if(All.begin(), All.end(), [&](const FLine& L)
		{
			const bool bShort = bRoomArms ? L.Line.pit.outs < Games * 3 : L.Line.bat.pa < static_cast<int32>(Games * 3.1);
			return (Club_ > 0 && L.Team != RoomTeam) || (Sort.Get<2>() && bShort);
		}), All.end());
	std::stable_sort(All.begin(), All.end(), [Value](const FLine& A, const FLine& B) { return Value(A.Line) > Value(B.Line); });
	TArray<FRow> Rows;
	for (const FLine& L : All)
	{
		const auto& B = L.Line.bat;
		const auto& P = L.Line.pit;
		FRow R;
		R.Cells = {N(Rows.Num() + 1), L.Name, L.Team};
		R.Cells.Append(bRoomArms ? TArray<FString>{N(P.g), IpKo(P), N(P.w), N(P.l), N(P.sv), N(P.hld), N(P.cg), P.outs > 0 ? D(P.Era(), 2) : TEXT("-"), N(P.so), N(P.bb + P.ibb), N(P.h), N(P.hr), P.outs > 0 ? D((P.h + P.bb + P.ibb) * 3.0 / P.outs, 2) : TEXT("-")}
								 : TArray<FString>{N(B.g), N(B.pa), D(B.Avg(), 3), N(B.h), N(B.d2), N(B.d3), N(B.hr), N(B.rbi), L.bRuns ? N(B.r) : TEXT("-"), N(B.sb), N(B.bb + B.ibb), N(B.so), L.bRuns ? D(B.Obp(), 3) : TEXT("-"), D(B.Slg(), 3)});
		if (L.Player.IsValid() && Ours(W.GetPerson(L.Player).org))
		{
			R.bMark = true;
		}
		R.Click = [this, Id = L.Player, Who = L.Person]
		{
			if (Id.IsValid())
			{
				OpenPlayer(Id);
				return;
			}
			RoomPerson = Who;
			Session->Touch();
		};
		Rows.Add(MoveTemp(R));
	}
	TArray<FColumn> Columns = {{TEXT(""), 44}, {TEXT("이름"), 130}, {TEXT("구단"), 90}};
	for (const TCHAR* C : bRoomArms ? std::initializer_list<const TCHAR*>{TEXT("경기"), TEXT("이닝"), TEXT("승"), TEXT("패"), TEXT("세"), TEXT("홀"), TEXT("완투"), TEXT("평균자책"), TEXT("탈삼진"), TEXT("볼넷"), TEXT("피안타"), TEXT("피홈런"), TEXT("WHIP")}
									: std::initializer_list<const TCHAR*>{TEXT("경기"), TEXT("타석"), TEXT("타율"), TEXT("안타"), TEXT("2루타"), TEXT("3루타"), TEXT("홈런"), TEXT("타점"), TEXT("득점"), TEXT("도루"), TEXT("볼넷"), TEXT("삼진"), TEXT("출루율"), TEXT("장타율")})
	{
		const FString Key_ = Sorts[RoomSort] == TEXT("세이브") ? FString(TEXT("세")) : Sorts[RoomSort] == TEXT("홀드") ? FString(TEXT("홀")) : Sorts[RoomSort];
		Columns.Add({C, 78, Key_ == C});
	}
	const FString Key = FString::Printf(TEXT("room%d-%d-%d-%d"), RoomYear, bRoomArms ? 1 : 0, RoomSort, Club_);
	FString Note = FString::Printf(TEXT("%d 정규시즌 1군 %d명 (%s). 이름을 누르면 그 선수의 모든 해가 나옵니다"), RoomYear, Rows.Num(), It != Book.end() ? TEXT("실제 기록") : TEXT("이 세계의 기록"));
	if (Sort.Get<2>())
	{
		Note += bRoomArms ? TEXT(". 규정이닝을 채운 선수만") : TEXT(". 규정타석을 채운 선수만");
	}
	if (!bRoomArms && It != Book.end() && !It->second.empty() && !It->second.front().runs)
	{
		Note += TEXT(". 득점과 출루율은 2002년부터 있습니다");
	}
	return SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight()[SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().Padding(0, 0, 8, 0)[Choice(TEXT("부문"), {TEXT("타자"), TEXT("투수")}, bRoomArms ? 1 : 0, [this](int32 I) { bRoomArms = I == 1; RoomSort = 0; Session->Touch(); })]
			+ SHorizontalBox::Slot().AutoWidth().Padding(0, 0, 8, 0)[Spin(TEXT("시대"), Decades, Starts.Find(RoomYear / 10 * 10), [this, Starts, Years](int32 I) { RoomYear = *Years.lower_bound(Starts[I]); RoomTeam.Reset(); Session->Touch(); }, false, 110)]
			+ SHorizontalBox::Slot().AutoWidth().Padding(0, 0, 8, 0)[Spin(TEXT("연도"), Names, Inside.Find(RoomYear), [this, Inside](int32 I) { RoomYear = Inside[I]; RoomTeam.Reset(); Session->Touch(); }, false, 80)]
			+ SHorizontalBox::Slot().AutoWidth().Padding(0, 0, 8, 0)[Spin(TEXT("구단"), Clubs, Club_, [this, Clubs](int32 I) { RoomTeam = I == 0 ? FString() : Clubs[I]; Session->Touch(); }, false, 110)]
			+ SHorizontalBox::Slot().AutoWidth().Padding(0, 0, 8, 0)[Spin(TEXT("순서"), Sorts, RoomSort, [this](int32 I) { RoomSort = I; Session->Touch(); }, false, 110)]
			+ SHorizontalBox::Slot().AutoWidth()[Find]]
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 8, 0, 8)[Text(Note, 15, KbuDim)]
		+ SVerticalBox::Slot().FillHeight(1.0f)[Table(Columns, Rows, -1.0f, Key, 52)];
}

TSharedRef<SWidget> SKbuUi::OldPerson()
{
	const auto& Real = Session->Franchise()->RealYears();
	const auto& Who = Real.people[RoomPerson];
	auto N = [](int32 V) { return FString::FromInt(V); };
	auto D = [](double V, int32 Digits) { return FString::Printf(TEXT("%.*f"), Digits, V); };
	TSharedRef<SVerticalBox> Box = SNew(SVerticalBox);
	Box->AddSlot().AutoHeight().Padding(0, 0, 0, 10)[SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[Text(KbuToFString(Who.name), 32, KbuInk, true)]
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(16, 0)[Text(TEXT("실제 KBO 1군 정규시즌 기록"), 15, KbuDim)]
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[Press(TEXT("기록실로 돌아가기"), [this] { RoomPerson = -1; Session->Touch(); }, false, 14)]
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(6, 0)[Who.player.IsValid() ? Press(TEXT("선수 화면"), [this, Id = Who.player] { RoomPerson = -1; OpenPlayer(Id); }, false, 14) : StaticCastSharedRef<SWidget>(SNew(SBox))]];
	for (const bool bArm : {false, true})
	{
		const auto Lines = Real.Of(static_cast<uint32>(RoomPerson), bArm);
		if (Lines.empty() || (!bArm && Real.Of(static_cast<uint32>(RoomPerson), true).size() > Lines.size()))
		{
			continue; // 투수가 잠깐 타석에 선 기록은 뺀다
		}
		TArray<FRow> Rows;
		kbu::universe::CareerLine Sum;
		bool bAllRuns = true;
		auto Cells = [&](const kbu::universe::CareerLine& L, bool bRuns) -> TArray<FString>
		{
			const auto& B = L.bat;
			const auto& P = L.pit;
			return bArm ? TArray<FString>{N(P.g), IpKo(P), N(P.w), N(P.l), N(P.sv), N(P.hld), N(P.cg), P.outs > 0 ? D(P.Era(), 2) : TEXT("-"), N(P.so), N(P.bb), N(P.h), N(P.hr), P.outs > 0 ? D((P.h + P.bb) * 3.0 / P.outs, 2) : TEXT("-")}
						: TArray<FString>{N(B.g), N(B.pa), D(B.Avg(), 3), N(B.h), N(B.d2), N(B.d3), N(B.hr), N(B.rbi), bRuns ? N(B.r) : TEXT("-"), N(B.sb), N(B.bb), N(B.so), bRuns ? D(B.Obp(), 3) : TEXT("-"), D(B.Slg(), 3)};
		};
		for (const auto& L : Lines)
		{
			FRow R;
			R.Cells = {N(L.year), KbuToFString(Real.teams[L.team])};
			R.Cells.Append(Cells(L.line, L.runs));
			Rows.Add(MoveTemp(R));
			Sum.bat.Add(L.line.bat);
			Sum.pit.Add(L.line.pit);
			bAllRuns = bAllRuns && L.runs;
		}
		FRow Total;
		Total.Cells = {TEXT("통산"), FString::Printf(TEXT("%d시즌"), static_cast<int32>(Lines.size()))};
		Total.Cells.Append(Cells(Sum, bAllRuns));
		Total.bSum = true;
		Rows.Add(MoveTemp(Total));
		TArray<FColumn> Columns = {{TEXT("연도"), 70}, {TEXT("구단"), 90}};
		for (const TCHAR* C : bArm ? std::initializer_list<const TCHAR*>{TEXT("경기"), TEXT("이닝"), TEXT("승"), TEXT("패"), TEXT("세"), TEXT("홀"), TEXT("완투"), TEXT("평균자책"), TEXT("탈삼진"), TEXT("볼넷"), TEXT("피안타"), TEXT("피홈런"), TEXT("WHIP")}
								   : std::initializer_list<const TCHAR*>{TEXT("경기"), TEXT("타석"), TEXT("타율"), TEXT("안타"), TEXT("2루타"), TEXT("3루타"), TEXT("홈런"), TEXT("타점"), TEXT("득점"), TEXT("도루"), TEXT("볼넷"), TEXT("삼진"), TEXT("출루율"), TEXT("장타율")})
		{
			Columns.Add({C, 76});
		}
		Box->AddSlot().FillHeight(1.0f).Padding(0, 0, 0, 8)[Table(Columns, Rows, -1.0f, FString(), 46)];
	}
	return Box;
}

TSharedRef<SWidget> SKbuUi::Milestones()
{
	const auto& W = World();
	const auto& List = Session->Franchise()->Desk().Achievements();
	TArray<FBand> Rows;
	for (auto It = List.rbegin(); It != List.rend() && Rows.Num() < 400; ++It)
	{
		if (!bAllMilestones && !Ours(It->team))
		{
			continue;
		}
		FBand B = Man(It->player, false);
		const auto Day = It->date.ToYmd();
		B.Lead = It->date.Days() > 0 ? FString::Printf(TEXT("%d.%02d.%02d"), Day.year, Day.month, Day.day) : FString::Printf(TEXT("%d"), It->year);
		B.Club = It->team;
		B.Num = TEXT("통산 ") + KbuToFString(kbu::universe::RecordText(It->stat, It->value));
		B.bMark = bAllMilestones && Ours(It->team);
		Rows.Add(MoveTemp(B));
	}
	return SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 12)[Strips({TEXT("우리 구단"), TEXT("리그 전체")}, bAllMilestones ? 1 : 0, [this](int32 I) { bAllMilestones = I == 1; Session->Touch(); })]
		+ SVerticalBox::Slot().FillHeight(1.0f)[Rows.IsEmpty() ? StaticCastSharedRef<SWidget>(Text(TEXT("구단 운영을 시작한 뒤 달성한 통산 기록이 아직 없습니다"), 16, KbuDim)) : Bands(Rows, TEXT("miles"), 64)];
}

// ---------------------------------------------------------------- 선수 찾기

TSharedRef<SWidget> SKbuUi::Search()
{
	const auto Teams = World().Pack().TopTeams();
	TArray<FString> Clubs = {TEXT("전체")};
	for (const TeamId T : Teams)
	{
		Clubs.Add(KbuToFString(World().Pack().GetTeam(T).shortName));
	}
	Clubs.Append({TEXT("무소속"), TEXT("은퇴")});
	TSharedRef<SVerticalBox> Left = SNew(SVerticalBox);
	if (DuelPick >= 0)
	{
		const PlayerId Other = Duel[1 - DuelPick];
		Left->AddSlot().AutoHeight().Padding(0, 0, 0, 12)[SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().FillWidth(1.0f).VAlign(VAlign_Center)[Text((Other.IsValid() ? PlayerName(Other) + TEXT(" 선수와 ") : FString()) + TEXT("비교할 선수를 고르세요"), 18, KbuGold, true)]
			+ SHorizontalBox::Slot().AutoWidth()[Press(TEXT("비교 그만두기"), [this] { DuelPick = -1; Session->Touch(); }, false, 14)]];
	}
	Left->AddSlot().AutoHeight().Padding(0, 0, 0, 8)[SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().FillWidth(1.0f)[SNew(SBox).HeightOverride(46)[Field(SAssignNew(WantBox, SEditableTextBox)
			.Style(&Writing())
			.Text(FText::FromString(Wanted))
			.HintText(FText::FromString(TEXT("선수 이름 (일부만 넣어도 됩니다)")))
			.Font(Font(14))
			.OnTextChanged_Lambda([this](const FText& T) // 화면을 새로 만들면 글 상자를 잃으므로 목록만 바꾼다
				{
					Wanted = T.ToString();
					Scrolls.Remove(TEXT("search"));
					if (WantList)
					{
						WantList->SetContent(SearchResult());
					}
				}), TEXT("이름 찾기"))]]
		+ SHorizontalBox::Slot().AutoWidth().Padding(6, 0)[SNew(SBox).HeightOverride(46)[Press(TEXT("지우기"), [this] { Wanted.Reset(); Session->Touch(); }, false, 14)]]
		+ SHorizontalBox::Slot().AutoWidth().Padding(8, 0, 18, 0)[Choice(TEXT("구단"), Clubs, WantTeam, [this](int32 I) { WantTeam = I; Scrolls.Remove(TEXT("search")); Session->Touch(); })]];
	Left->AddSlot().AutoHeight().Padding(0, 0, 0, 12)[SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().AutoWidth()[Strips({TEXT("전체"), TEXT("투수"), TEXT("포수"), TEXT("내야수"), TEXT("외야수")}, WantPos, [this](int32 I) { WantPos = I; Session->Touch(); })]
		+ SHorizontalBox::Slot().FillWidth(1.0f)[SNew(SBox)]
		+ SHorizontalBox::Slot().AutoWidth().Padding(0, 0, 14, 0)[Strips({TEXT("실력 순"), TEXT("어린 순"), TEXT("이름 순")}, WantSort, [this](int32 I) { WantSort = I; Session->Touch(); })]];
	Left->AddSlot().FillHeight(1.0f)[SAssignNew(WantList, SBox)];
	WantList->SetContent(SearchResult());
	return Split(Left, Peek(), 940);
}

TSharedRef<SWidget> SKbuUi::SearchResult()
{
	using namespace kbu::domain;
	using kbu::universe::PlayerStatus;
	const auto& W = World();
	const auto& St = W.State();
	const auto Teams = W.Pack().TopTeams();
	const int32 Clubs = static_cast<int32>(Teams.size());
	const FString Key = Wanted.TrimStartAndEnd();
	std::vector<std::pair<double, PlayerId>> Sorted;
	for (std::size_t I = 0; I < St.people.size(); ++I)
	{
		const auto& P = St.people[I];
		const PlayerId Id(static_cast<uint32>(I));
		const auto& Pl = W.Pack().GetPlayer(Id);
		const int32 Spot = static_cast<int32>(PositionIndex(Pl.primaryPosition));
		const bool bClub = WantTeam == 0 ? P.status != PlayerStatus::Retired || !Key.IsEmpty() : WantTeam <= Clubs ? P.org == Teams[WantTeam - 1] && P.status != PlayerStatus::Retired
			: WantTeam == Clubs + 1 ? P.status == PlayerStatus::FreeAgent : P.status == PlayerStatus::Retired;
		const bool bSpot = WantPos == 0 || (WantPos == 1 ? Pl.CanPitch() : WantPos == 2 ? Spot == 1 : WantPos == 3 ? Spot >= 2 && Spot <= 5 : Spot >= 6 && Spot <= 8);
		if (bClub && bSpot && (Key.IsEmpty() || KbuToFString(Pl.nameKo).Contains(Key)))
		{
			Sorted.emplace_back(WantSort == 1 ? W.Age(Id, St.year) * 100.0 - W.Overall(Id) : -W.Overall(Id), Id);
		}
	}
	std::sort(Sorted.begin(), Sorted.end(), [&](const auto& A, const auto& B)
		{ return WantSort == 2 ? W.Pack().GetPlayer(A.second).nameKo < W.Pack().GetPlayer(B.second).nameKo : A.first != B.first ? A.first < B.first : A.second.value < B.second.value; });
	constexpr int32 Most = 200;
	TArray<FBand> Rows;
	for (const auto& [Order_, Id] : Sorted)
	{
		if (Rows.Num() >= Most)
		{
			break;
		}
		const auto& P = St.people[Id.value];
		FBand B = Man(Id, true);
		B.Sub += P.registered ? TEXT(", 1군") : P.status == PlayerStatus::Active ? (P.developmental ? TEXT(", 육성") : TEXT(", 퓨처스")) : *(TEXT(", ") + KbuToFString(std::string(kbu::universe::PlayerStatusKo(P.status))));
		B.Sub += P.injury.Active(St.date) ? TEXT(", 부상") : TEXT("");
		B.Sub += W.Pack().GetPlayer(Id).origin != Origin::Domestic ? TEXT(", 외국인") : TEXT("");
		const auto& Deal = P.econ.contract;
		if (Deal.type != kbu::universe::ContractType::None && P.org.IsValid())
		{
			B.Note = KbuToFString(kbu::universe::MoneyKo(Deal.SalaryFor(FMath::Clamp(St.year, Deal.startYear, Deal.endYear))));
		}
		B.bMark = Ours(P.org);
		B.Click = [this, Id]
		{
			if (DuelPick < 0 || Id == Duel[1 - DuelPick]) // 같은 선수끼리는 비교하지 않는다
			{
				OpenPlayer(Id);
				return;
			}
			Duel[DuelPick] = Id;
			DuelPick = -1;
			Tab = ETab::Compare;
			Session->Touch();
		};
		Rows.Add(MoveTemp(B));
	}
	const int32 Found = static_cast<int32>(Sorted.size());
	return SNew(SVerticalBox)
		+ SVerticalBox::Slot().FillHeight(1.0f)[Bands(Rows, TEXT("search"), 64)]
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 8, 0, 0)[Text(Found == 0 ? FString(TEXT("맞는 선수가 없습니다")) : FString::Printf(TEXT("%d명%s"), Found, Found > Most ? *FString::Printf(TEXT(" 가운데 앞 %d명"), Most) : TEXT("")), 14, KbuDim)];
}

// ---------------------------------------------------------------- 부상·군 복무

// 부상·군 복무 현황: 지금 다친 선수, 지난 부상, 복무 중, 아직 안 간 선수
TSharedRef<SWidget> SKbuUi::Absent()
{
	using namespace kbu::domain;
	using kbu::data::MilitaryStatus;
	using kbu::universe::PlayerStatus;
	const auto& W = World();
	const auto& St = W.State();
	const kbu::calendar::Date Today = St.date;
	auto Hurt = [&W](int32 Def) { return Def >= 0 && Def < static_cast<int32>(W.Pack().injuries.size()) ? KbuToFString(W.Pack().injuries[Def].nameKo) : FString(TEXT("부상")); };
	auto Day = [](const kbu::calendar::Date& D, bool bYear = false) { const auto Y = D.ToYmd(); return (bYear ? FString::Printf(TEXT("%d년 "), Y.year) : FString()) + FString::Printf(TEXT("%d월 %d일"), Y.month, Y.day); };
	struct FLine
	{
		int32 Sort = 0;
		FBand Band;
	};
	TArray<FLine> Lines;
	int32 Counts[4] = {};
	auto Add = [&](PlayerId Id, TeamId T, int32 Sort, const FString& Sub, const FString& Note, const FString& Num, float Fill, TArray<TPair<FString, FString>> More)
	{
		FLine L;
		L.Sort = Sort;
		L.Band = Man(Id, false);
		L.Band.Club = bAllAbsent ? T : TeamId();
		L.Band.Sub += TEXT(", ") + Sub;
		L.Band.Note = Note;
		L.Band.Num = Num;
		L.Band.Fill = Fill;
		L.Band.bMark = bAllAbsent && Ours(T);
		L.Band.Look = [this, Id, Num, Note, Sub, Fill, More = MoveTemp(More)] { TSharedRef<SVerticalBox> Top = SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight()[SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().AutoWidth().Padding(0, 0, 56, 0)[Stat(Num, Note.IsEmpty() ? FString(TEXT("종합 능력")) : Note, 38)]
					+ SHorizontalBox::Slot().FillWidth(1.0f).VAlign(VAlign_Bottom)[Stat(Sub, More.IsEmpty() ? FString() : More[0].Key, 24)]];
			if (Fill >= 0.0f)
			{
				Top->AddSlot().AutoHeight().Padding(0, 14, 0, 0)[Gauge(Fill, Hex(KbuNavy), 10)];
			}
			for (int32 I = 1; I < More.Num(); ++I)
			{
				Top->AddSlot().AutoHeight().Padding(0, I == 1 ? 10 : 0, 0, 0)[Pair(More[I].Key, More[I].Value)];
			}
			return Sheet(Id, nullptr, Top); };
		Lines.Add(MoveTemp(L));
	};
	for (std::size_t I = 0; I < St.people.size(); ++I)
	{
		const auto& P = St.people[I];
		const PlayerId Id(static_cast<uint32>(I));
		if (!P.org.IsValid() || P.status == PlayerStatus::Retired || (bAllAbsent ? W.Pack().GetTeam(P.org).level != TeamLevel::First : P.org != Session->Franchise()->Team()))
		{
			continue;
		}
		const auto& Pl = W.Pack().GetPlayer(Id);
		if (P.injury.Active(Today))
		{
			++Counts[0];
			if (AbsentLeft == 0)
			{
				const int32 More = P.injury.until - Today;
				// 부상자 명단에 있으면 그 기간도 채워야 올라올 수 있다
				const FString List = !P.il.active ? FString(TEXT("올리지 않음")) : P.il.earliestReturn > P.injury.until ? FString::Printf(TEXT("%d일 (%s부터)"), P.il.days, *Day(P.il.earliestReturn)) : FString::Printf(TEXT("%d일"), P.il.days);
				Add(Id, P.org, More, Hurt(P.injury.def), Day(P.injury.until) + TEXT(" 복귀"), FString::Printf(TEXT("%d일"), More), static_cast<float>(Today - P.injury.start) / FMath::Max(P.injury.until - P.injury.start, 1),
					{{TEXT("부상"), Hurt(P.injury.def)}, {TEXT("다친 날"), Day(P.injury.start, true)}, {TEXT("부상자 명단"), List}});
			}
		}
		const bool bServing = P.status == PlayerStatus::Military;
		Counts[2] += bServing ? 1 : 0;
		const bool bWaiting = !bServing && P.military == MilitaryStatus::Pending && Pl.origin == Origin::Domestic;
		Counts[3] += bWaiting ? 1 : 0;
		if (AbsentLeft == 2 && bServing)
		{
			const FString Kind = P.military == MilitaryStatus::ServingSangmu ? TEXT("상무") : TEXT("일반 복무");
			Add(Id, P.org, P.discharge - Today, Kind, Day(P.discharge, true) + TEXT(" 전역"), FString::Printf(TEXT("%d일"), P.discharge - Today), static_cast<float>(Today - P.enlist) / FMath::Max(P.discharge - P.enlist, 1),
				{{TEXT("복무"), Kind}, {TEXT("입대"), Day(P.enlist, true)}, {TEXT("전역"), Day(P.discharge, true)}});
		}
		else if (AbsentLeft == 3 && bWaiting)
		{
			const FString Army = P.sangmuAccepted ? TEXT("상무 합격") : P.sangmuApplied ? TEXT("상무 지원") : TEXT("미정");
			Add(Id, P.org, -W.Age(Id, St.year) * 100 - W.Overall(Id), Army, FString(), FString::FromInt(W.Overall(Id)), -1.0f, {{TEXT("병역"), TEXT("아직 안 마침")}, {TEXT("상무"), Army}});
		}
	}
	for (auto It = St.injuryLog.rbegin(); AbsentLeft == 1 && It != St.injuryLog.rend() && Lines.Num() < 200; ++It)
	{
		if (It->player.IsValid() && (bAllAbsent || Ours(It->team)))
		{
			Add(It->player, It->team, Lines.Num(), Hurt(It->def), Day(It->start, true), FString::Printf(TEXT("%d일"), It->until - It->start), -1.0f,
				{{TEXT("부상"), Hurt(It->def)}, {TEXT("다친 날"), Day(It->start, true)}, {TEXT("언제"), It->inGame ? TEXT("경기 중") : TEXT("훈련·일상")}});
		}
	}
	Lines.StableSort([](const FLine& A, const FLine& B) { return A.Sort < B.Sort; });
	TArray<FBand> Rows;
	for (FLine& L : Lines)
	{
		Rows.Add(MoveTemp(L.Band));
	}
	const TCHAR* None[] = {TEXT("지금 다친 선수가 없습니다"), TEXT("지난 부상 기록이 없습니다"), TEXT("복무 중인 선수가 없습니다"), TEXT("병역이 남은 선수가 없습니다")};
	return Split(SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 8)[Strips({TEXT("우리 구단"), TEXT("모든 구단")}, bAllAbsent ? 1 : 0, [this](int32 I) { bAllAbsent = I == 1; Session->Touch(); })]
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 12)[Strips({FString::Printf(TEXT("지금 부상 %d"), Counts[0]), TEXT("지난 부상"), FString::Printf(TEXT("군 복무 중 %d"), Counts[2]), FString::Printf(TEXT("아직 안 간 선수 %d"), Counts[3])}, AbsentLeft, [this](int32 I) { AbsentLeft = I; Session->Touch(); })]
			+ SVerticalBox::Slot().FillHeight(1.0f)[Rows.IsEmpty() ? Blank(None[FMath::Clamp(AbsentLeft, 0, 3)], TEXT("위에서 다른 분류를 골라 보세요.")) : Bands(Rows, FString::Printf(TEXT("absent%d"), AbsentLeft), 68)],
		Peek(), 960);
}
TSharedRef<SWidget> SKbuUi::PlayerPage()
{
	using namespace kbu::domain;
	if (!Selected.IsValid())
	{
		return SNew(SBox).HAlign(HAlign_Center).VAlign(VAlign_Center)[SNew(SBox).WidthOverride(980)[Blank(TEXT("볼 선수를 고르세요"), TEXT("로스터나 기록, 선수 찾기에서 선수를 누르면 모든 해의 기록이 여기에 나옵니다."), TEXT("로스터로"), [this] { Open(ETab::Roster); })]];
	}
	const auto F = Session->Franchise();
	const auto& W = World();
	const auto& Pl = W.Pack().GetPlayer(Selected);
	const auto& P = W.GetPerson(Selected);
	TSharedRef<SVerticalBox> More = SNew(SVerticalBox);
	More->AddSlot().AutoHeight()[SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().FillWidth(1.0f)[Stat(FString::Printf(TEXT("%+d"), P.condition), TEXT("컨디션"), 19)]
		+ SHorizontalBox::Slot().FillWidth(1.0f)[Stat(FString::FromInt(P.morale), TEXT("사기"), 19)]
		+ SHorizontalBox::Slot().FillWidth(1.0f)[Stat(FString::FromInt(P.fatigue), TEXT("피로"), 19)]
		+ SHorizontalBox::Slot().FillWidth(1.3f)[Stat(FString::Printf(TEXT("%d일"), P.serviceDays), TEXT("1군 등록"), 19)]
		+ SHorizontalBox::Slot().FillWidth(1.9f)[Stat(FString::Printf(TEXT("%.0fcm %.0fkg"), static_cast<double>(Pl.heightCm), static_cast<double>(Pl.weightKg)), TEXT("체격"), 19)]];
	if (Pl.CanPitch())
	{
		TArray<FString> Types;
		for (const auto& A : Pl.arsenal)
		{
			Types.Add(KbuToFString(W.Pack().pitchTypes[A.typeIndex].nameKo));
		}
		More->AddSlot().AutoHeight().Padding(0, 12, 0, 0)[Wrap(TEXT("구종: ") + FString::Join(Types, TEXT(", ")), 14)];
	}
	if (Pl.role != RegisteredRole::Pitcher)
	{
		TArray<FString> Field;
		for (std::size_t I = 1; I + 1 < kPositionCount; ++I)
		{
			if (Pl.positionSkill[I] > 0)
			{
				Field.Add(FString::Printf(TEXT("%s %d"), PosKo[I], Pl.positionSkill[I]));
			}
		}
		More->AddSlot().AutoHeight().Padding(0, 12, 0, 0)[Wrap(FString::Printf(TEXT("정확 왼손 %d 오른손 %d, 장타 왼손 %d 오른손 %d"), Pl.Bat(BatAttr::ConL), Pl.Bat(BatAttr::ConR), Pl.Bat(BatAttr::PowL), Pl.Bat(BatAttr::PowR)), 14)];
		More->AddSlot().AutoHeight().Padding(0, 2, 0, 0)[Wrap(TEXT("수비: ") + FString::Join(Field, TEXT(", ")), 14)];
	}
	const auto& Deal = P.econ.contract;
	if (Deal.type != kbu::universe::ContractType::None)
	{
		More->AddSlot().AutoHeight().Padding(0, 2, 0, 0)[Wrap(FString::Printf(TEXT("계약: %s, %d~%d년"), *KbuToFString(std::string(kbu::universe::ContractTypeKo(Deal.type))), Deal.startYear, Deal.endYear), 14)];
	}
	TSharedRef<SHorizontalBox> Go = SNew(SHorizontalBox);
	const bool bOurs = P.org == F->Team();
	if (bAskRelease)
	{
		More->AddSlot().AutoHeight().Padding(0, 14, 0, 0)[Wrap(TEXT("정말 방출할까요? 되돌릴 수 없습니다"), 15, KbuBad, true)];
		Go->AddSlot().FillWidth(1.0f).Padding(0, 0, 6, 0)[Deed(TEXT("취소"), [this] { bAskRelease = false; Session->Touch(); }, false, true)];
		Go->AddSlot().FillWidth(1.0f)[Deed(TEXT("방출한다"), [this, F, Key = Pl.sourceId] { bAskRelease = false; Say(F->Command("release", {Key})); }, true)];
	}
	else
	{
		Go->AddSlot().FillWidth(1.0f).Padding(0, 0, 6, 0)[Deed(TEXT("선수 비교"), [this]
			{
				Duel = {Selected, PlayerId()};
				DuelPick = 1;
				Open(ETab::Search);
				DuelPick = 1;
			}, true)];
		if (bOurs && !W.AiHandles(F->Team(), 0) && (P.registered || P.status == kbu::universe::PlayerStatus::Active))
		{
			Go->AddSlot().FillWidth(1.0f).Padding(0, 0, 6, 0)[Deed(P.registered ? TEXT("1군 말소") : TEXT("1군 등록"), [this, F, Key = Pl.sourceId, bOff = P.registered] { Say(F->Command(bOff ? "deregister" : "register", {Key})); })];
		}
		if (bOurs && P.status == kbu::universe::PlayerStatus::Active && (Pl.origin == Origin::Domestic || !World().AiHandles(F->Team(), 1))) // 외국인은 계약을 직접 맡을 때만 (docs/30)
		{
			Go->AddSlot().FillWidth(1.0f)[Deed(TEXT("방출"), [this] { bAskRelease = true; Session->Touch(); })];
		}
	}
	More->AddSlot().AutoHeight().Padding(0, 18, 0, 0)[Go];
	const TSharedRef<SWidget> Left = SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 10)[Strips({TEXT("연도별 기록"), TEXT("상황별 기록"), TEXT("수비 기록")}, PageKind, [this](int32 I) { PageKind = I; Session->Touch(); })]
		+ SVerticalBox::Slot().FillHeight(1.0f)[PageKind == 1 ? Splits() : PageKind == 2 ? Fielding() : Career()];
	return Split(Left, SNew(SScrollBox).Style(&Flat()) + SScrollBox::Slot()[Sheet(Selected, More)], 1050);
}

TSharedRef<SWidget> SKbuUi::Transactions()
{
	const auto& W = World();
	const TeamId Team = Session->Franchise()->Team();
	const auto& List = W.State().txns;
	TArray<FBand> Rows;
	for (auto It = List.rbegin(); It != List.rend() && Rows.Num() < 300; ++It)
	{
		if (It->type == kbu::universe::TxnType::UserCommand || (TxnFilter == 0 && It->team != Team && It->team2 != Team))
		{ // 사용자 명령은 재현용 내부 기록이다
			continue;
		}
		const FString Kind = KbuToFString(std::string(kbu::universe::TxnTypeKo(It->type)));
		const FString Clubs = TeamName(It->team) + (It->team2.IsValid() ? TEXT(" → ") + TeamName(It->team2) : FString());
		const FString Note = KbuToFString(It->note);
		const auto Day = It->date.ToYmd();
		FBand B;
		if (It->player.IsValid())
		{
			B = Man(It->player, false);
		}
		else
		{
			B.Name = Clubs;
		}
		B.Lead = FString::Printf(TEXT("%d.%02d"), Day.month, Day.day);
		B.Club = It->team2.IsValid() && It->team2 != Team ? It->team2 : It->team;
		B.Sub = Note.IsEmpty() ? Clubs : Note;
		B.Num = Kind;
		B.Look = [this, T = *It, Kind, Clubs, Note]
		{
			TSharedRef<SVerticalBox> Facts = SNew(SVerticalBox);
			Facts->AddSlot().AutoHeight().Padding(0, 0, 0, 6)[Text(Kind, 30, KbuInk, true)];
			Facts->AddSlot().AutoHeight()[Pair(TEXT("날짜"), DayKo(T.date, true))];
			Facts->AddSlot().AutoHeight()[Pair(TEXT("구단"), Clubs)];
			if (!Note.IsEmpty())
			{
				Facts->AddSlot().AutoHeight().Padding(0, 6, 0, 0)[Wrap(Note, 15, KbuDim)];
			}
			return T.player.IsValid() ? Sheet(T.player, nullptr, Facts) : Paper(Facts);
		};
		Rows.Add(MoveTemp(B));
	}
	return Split(SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 12)[Strips({TEXT("우리 구단"), TEXT("리그 전체")}, TxnFilter, [this](int32 I) { TxnFilter = I; Session->Touch(); })]
			+ SVerticalBox::Slot().FillHeight(1.0f)[Rows.IsEmpty() ? StaticCastSharedRef<SWidget>(Text(TEXT("아직 거래가 없습니다"), 16, KbuDim)) : Bands(Rows, FString::Printf(TEXT("txn%d"), TxnFilter), 70)],
		Peek(), 920);
}

// ---------------------------------------------------------------- 영입·계약

namespace
{
using kbu::universe::Money;
using kbu::universe::PlayerStatus;

FString MoneyText(Money M)
{
	return KbuToFString(kbu::universe::MoneyKo(M));
}

// 짧게: 5.3억, 3300만
FString ShortMoney(Money M)
{
	const Money A = M < 0 ? -M : M;
	FString S = A >= 10000 ? FString::Printf(TEXT("%.1f"), A / 10000.0) : FString::Printf(TEXT("%lld만"), static_cast<long long>(A));
	if (A >= 10000)
	{
		S.RemoveFromEnd(TEXT(".0"));
		S += TEXT("억");
	}
	return (M < 0 ? TEXT("-") : TEXT("")) + S;
}

FString PosText(const kbu::domain::Player& Pl)
{
	return Pl.CanPitch() ? (Pl.Pit(kbu::domain::PitAttr::Sta) >= 55 ? TEXT("선발") : TEXT("불펜")) : PosKo[kbu::domain::PositionIndex(Pl.primaryPosition)];
}

Money RoundTo(double V)
{
	return static_cast<Money>(FMath::RoundToDouble(V / 100.0)) * 100; // 100만 원 단위
}

bool Toggle(std::vector<PlayerId>& List, PlayerId Id, std::size_t Max)
{
	const auto It = std::find(List.begin(), List.end(), Id);
	if (It != List.end())
	{
		List.erase(It);
		return true;
	}
	if (List.size() < Max)
	{
		List.push_back(Id);
		return true;
	}
	return false;
}
} // namespace

TSharedRef<SWidget> SKbuUi::MarketTabs()
{
	return Strips({TEXT("트레이드"), TEXT("FA·무소속"), TEXT("연봉"), TEXT("신인 드래프트"), TEXT("외국인")}, MarketKind, [this](int32 I) { MarketKind = I; Session->Touch(); });
}

// 연봉 총액과 예산을 막대로
TSharedRef<SWidget> SKbuUi::Purse()
{
	const auto& W = World();
	const TeamId Team = Session->Franchise()->Team();
	const int32 Year = W.State().date.Month() >= 10 ? W.State().date.Year() + 1 : W.State().date.Year();
	const auto* Money_ = W.Finance(Team);
	const Money Sum = W.ExpectedPayroll(Team, Year);
	const double Paid = static_cast<double>(Sum);
	const double Whole = Money_ ? static_cast<double>(Money_->budget) : 0.0;
	return SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight()[SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().FillWidth(1.0f)[Text(FString::Printf(TEXT("%d년 예상 연봉 %s"), Year, *ShortMoney(Sum)), 21, KbuInk, true)]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Bottom)[Text(FString::Printf(TEXT("예산 %s, 소속선수 %d / %d명"), Money_ ? *ShortMoney(Money_->budget) : TEXT("-"), kbu::universe::ContractedCount(W.State(), Team, true), W.TopRules().roster.contractedMax), 15, KbuDim)]]
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 6, 0, 0)[Gauge(Whole > 0.0 ? static_cast<float>(Paid / Whole) : 0.0f, Paid > Whole ? KbuBad : Hex(KbuNavy), 10)];
}

TSharedRef<SWidget> SKbuUi::Market()
{
	const auto F = Session->Franchise();
	const int32 Area = MarketKind == 3 ? 2 : 1;
	if (World().AiHandles(F->Team(), Area))
	{
		return SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 20)[MarketTabs()]
			+ SVerticalBox::Slot().FillHeight(1.0f).HAlign(HAlign_Center).VAlign(VAlign_Center)[SNew(SBox).WidthOverride(980)[Blank(Area == 2 ? TEXT("드래프트는 AI 가 맡고 있습니다") : TEXT("계약과 트레이드는 AI 가 맡고 있습니다"), Area == 2 ? TEXT("직접 맡으면 지명할 선수의 순서를 정할 수 있습니다.") : TEXT("직접 맡으면 트레이드를 제안하고, FA 와 연봉 협상을 직접 합니다."), TEXT("내가 맡기"),
				[this, F, Area] { Say(F->Command("delegate", {Area == 2 ? "draft" : "contract", "user"})); })]];
	}
	return MarketKind == 1 ? FreeAgents() : MarketKind == 2 ? Salaries() : MarketKind == 4 ? ForeignMarket() : DraftRoom();
}

// 라커룸에 걸린 유니폼이 곧 거래 명단이다. 한 쪽에 세 명까지.
// 받은 제안(OfferId)도 같은 자리에서 보고 답한다. TradeStep: 0 고르기, 1 보내기 전 확인, 2 이루어짐, 3 거절됨
TSharedRef<SWidget> SKbuUi::TradeDesk()
{
	const auto F = Session->Franchise();
	const auto& W = World();
	const auto& St = W.State();
	std::vector<TeamId> Others = W.Pack().TopTeams();
	Others.erase(std::remove(Others.begin(), Others.end(), F->Team()), Others.end());
	std::vector<const kbu::universe::PendingDecision*> Asks;
	const kbu::universe::PendingDecision* Offer = nullptr;
	for (const auto* D : Waiting())
	{
		if (D->kind == "trade_offer" && D->other.IsValid())
		{
			Asks.push_back(D);
			Offer = D->id == OfferId ? D : Offer;
		}
	}
	if (!Offer && TradeStep == 0)
	{
		OfferId = 0;
	}
	Partner = FMath::Clamp(Partner, 0, static_cast<int32>(Others.size()) - 1);
	const TeamId Other = Offer ? Offer->other : Others[Partner];
	const int32 Year = St.date.Month() >= 11 ? St.date.Year() + 1 : St.date.Year();
	// 그사이 팀을 옮긴 선수는 뺀다
	auto Clean = [&St](std::vector<PlayerId>& List, TeamId Org) { List.erase(std::remove_if(List.begin(), List.end(), [&](PlayerId Id) { return St.people[Id.value].org != Org; }), List.end()); };
	Clean(Give, F->Team());
	Clean(Get, Others[Partner]);
	const FString Short = KbuToFString(W.Pack().GetTeam(Other).shortName);
	if (TradeSide >= 0)
	{
		const TeamId Org = TradeSide == 0 ? F->Team() : Other;
		std::vector<PlayerId>& Chosen = TradeSide == 0 ? Give : Get;
		const bool bBoth = TradeSide == 0 ? !Get.empty() : !Give.empty();
		std::vector<PlayerId> List;
		for (const PlayerId Id : W.OrgPlayers(Org))
		{
			if (St.people[Id.value].status == PlayerStatus::Active && W.Pack().GetPlayer(Id).origin == kbu::domain::Origin::Domestic && (PosFilter == 0 || KindOf(Id) == PosFilter - 1))
			{
				List.push_back(Id);
			}
		}
		std::sort(List.begin(), List.end(), [&W](PlayerId A, PlayerId B) { return W.Overall(A) > W.Overall(B); });
		TArray<FBand> Rows;
		for (const PlayerId Id : List)
		{
			const auto& P = St.people[Id.value];
			FBand B = Man(Id, false);
			B.Lead = P.uniform > 0 ? KbuUniform(P.uniform) : TEXT("-");
			B.Sub += P.registered ? TEXT(", 1군") : P.developmental ? TEXT(", 육성") : TEXT(", 퓨처스");
			B.Note = ShortMoney(P.econ.contract.SalaryFor(Year));
			B.bPick = std::find(Chosen.begin(), Chosen.end(), Id) != Chosen.end();
			// 이 선수를 넣으면 상대가 받아들일지 미리 알려 준다
			FString Then;
			if (B.bPick)
			{
				Then = TEXT("이미 고른 선수입니다. 다시 누르면 빠집니다");
				B.Tag = TEXT("고름");
			}
			else if (bBoth)
			{
				std::vector<PlayerId> Try = Chosen;
				if (TradeSlot < static_cast<int32>(Try.size()))
				{
					Try[TradeSlot] = Id;
				}
				else
				{
					Try.push_back(Id);
				}
				const auto O = TradeSide == 0 ? W.JudgeTrade(F->Team(), Other, Try, Get) : W.JudgeTrade(F->Team(), Other, Give, Try);
				const bool bYes = O && O.Value().Accepts();
				B.Guess = bYes ? TEXT("받아들일 듯") : TEXT("부족");
				B.GuessInk = bYes ? KbuGood : KbuDim;
				Then = bYes ? FString::Printf(TEXT("이 선수를 넣으면 %s에서 받아들일 듯합니다"), *Short) : FString::Printf(TEXT("이 선수를 넣어도 %s에는 아직 부족합니다"), *Short);
			}
			B.Look = [this, Id, Then]
			{
				TSharedRef<SVerticalBox> Box = SNew(SVerticalBox);
				if (!Then.IsEmpty())
				{
					Box->AddSlot().AutoHeight().Padding(0, 0, 0, 14)[Wrap(Then, 17, KbuInk, true)];
				}
				Box->AddSlot().AutoHeight().HAlign(HAlign_Left)[SNew(SBox).WidthOverride(260)[Deed(TEXT("선수 기록"), [this, Id] { OpenPlayer(Id); })]];
				return Sheet(Id, Box);
			};
			B.Click = [this, &Chosen, Id]
			{
				const auto It = std::find(Chosen.begin(), Chosen.end(), Id);
				if (It != Chosen.end())
				{
					Chosen.erase(It); // 다시 고르면 뺀다
				}
				else if (TradeSlot < static_cast<int32>(Chosen.size()))
				{
					Chosen[TradeSlot] = Id;
				}
				else
				{
					Chosen.push_back(Id);
				}
				TradeSide = -1;
				Session->Touch();
			};
			Rows.Add(MoveTemp(B));
		}
		auto Title_ = [](const TCHAR* S) { return Text(S, 15, KbuDim, true); };
		TSharedRef<SHorizontalBox> Heads = SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().Padding(24, 0, 0, 0)[SNew(SBox).WidthOverride(68)[Title_(TEXT("번호"))]]
			+ SHorizontalBox::Slot().FillWidth(1.0f)[Title_(TEXT("선수"))];
		if (bBoth)
		{
			Heads->AddSlot().AutoWidth().Padding(0, 0, 18, 0)[Title_(TEXT("상대의 생각"))];
		}
		Heads->AddSlot().AutoWidth().Padding(0, 0, 18, 0)[SNew(SBox).WidthOverride(76).HAlign(HAlign_Right)[Title_(TEXT("연봉"))]];
		Heads->AddSlot().AutoWidth().Padding(0, 0, 42, 0)[SNew(SBox).WidthOverride(64).HAlign(HAlign_Right)[Title_(TEXT("능력"))]];
		const TSharedRef<SWidget> Names_ = SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 8)[Heads]
			+ SVerticalBox::Slot().FillHeight(1.0f)[Bands(Rows, FString::Printf(TEXT("%s%d"), TradeSide == 0 ? TEXT("give") : TEXT("get"), PosFilter), 64)];
		return Full(SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Left).Padding(0, 0, 0, 14)[SNew(SBox).WidthOverride(902)[SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0, 0, 18, 0)[Badge(Org, 58)]
				+ SHorizontalBox::Slot().FillWidth(1.0f).VAlign(VAlign_Center)[SNew(SVerticalBox)
					+ SVerticalBox::Slot().AutoHeight()[Text(TradeSide == 0 ? TEXT("내줄 선수 고르기") : TEXT("받을 선수 고르기"), 28, KbuInk, true)]
					+ SVerticalBox::Slot().AutoHeight()[Text(TeamName(Org), 16, KbuDim)]]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[PosSpin()]]]
			+ SVerticalBox::Slot().FillHeight(1.0f)[Split(Rows.IsEmpty() ? Blank(TEXT("이 포지션의 선수가 없습니다"), TEXT("포지션을 바꿔 보세요.")) : Names_, Peek(), 920)],
			{{EKbuPad::Next, TEXT("포지션")}});
	}

	const bool bPast = TradeStep == 2; // 이미 주고받은 뒤
	const std::vector<PlayerId>& Out = bPast || TradeStep == 3 ? DoneGive : Offer ? Offer->give : Give;
	const std::vector<PlayerId>& In = bPast || TradeStep == 3 ? DoneGet : Offer ? Offer->get : Get;
	const bool bFree = !Offer && TradeStep == 0; // 명단을 고칠 수 있다
	const int32 Today = St.date.Month() * 100 + St.date.ToYmd().day;
	const int32 Limit = W.TopRules().economy.tradeDeadlineMmdd;
	const bool bShut = Today > Limit && Today < 1101;

	const TSharedRef<SOverlay> Room = SNew(SOverlay) + SOverlay::Slot()[SNew(SScaleBox).Stretch(EStretch::ScaleToFill)[SNew(SImage).Image(Picture(TEXT("locker.jpg")))]];
	auto Put = [&Room](float X, float Y, TSharedRef<SWidget> One) { Room->AddSlot().HAlign(HAlign_Left).VAlign(VAlign_Top).Padding(X, Y, 0, 0)[One]; };
	auto Name = [&](TeamId T, const TCHAR* What, EHorizontalAlignment Side_)
	{
		return SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight().HAlign(Side_)[Text(What, 15, Hex(0x3A4754))]
			+ SVerticalBox::Slot().AutoHeight().HAlign(Side_)[Text(KbuToFString(W.Pack().GetTeam(T).shortName), 25, KbuInk, true)];
	};
	Put(64, 18, SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0, 0, 22, 0)[Badge(F->Team(), 72)]
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[Name(F->Team(), bPast ? TEXT("보낸 선수") : TEXT("내주는 선수"), HAlign_Left)]);
	Room->AddSlot().HAlign(HAlign_Right).VAlign(VAlign_Top).Padding(0, 18, 64, 0)[SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0, 0, 22, 0)[Name(Other, bPast ? TEXT("새로 온 선수") : TEXT("받는 선수"), HAlign_Right)]
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[Badge(Other, 72)]];
	FString When;
	if (Offer && TradeStep == 0)
	{
		When = DayKo(Offer->deadline, false) + (Offer->value > 0 ? TEXT("까지 답하지 않으면 자동으로 수락됩니다") : TEXT("까지 답하지 않으면 자동으로 거절됩니다"));
	}
	else if (bShut)
	{
		When = TEXT("올해 트레이드는 끝났습니다. 11월 1일에 다시 열립니다");
	}
	else
	{
		const int32 Left = kbu::calendar::Date::FromMmdd(Year, Limit) - St.date;
		When = Left == 0 ? FString(TEXT("오늘이 트레이드 마감일입니다")) : Left <= 120 ? FString::Printf(TEXT("트레이드 마감까지 %d일"), Left) : FString::Printf(TEXT("%d년 %d월 %d일까지 트레이드할 수 있습니다"), Year, Limit / 100, Limit % 100);
	}
	Room->AddSlot().HAlign(HAlign_Center).VAlign(VAlign_Top).Padding(0, 14, 0, 0)[SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)[bFree ? MarketTabs() : StaticCastSharedRef<SWidget>(SNew(SBox).HeightOverride(50).VAlign(VAlign_Center)[Text(TradeStep >= 2 ? FString(TEXT("트레이드 결과")) : OfferId > 0 ? Short + TEXT("의 트레이드 제안") : FString(TEXT("트레이드 협상")), 26, KbuInk, true)])]
		+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(0, Offer && TradeStep == 0 ? 0 : 5, 0, 0)[Offer && TradeStep == 0 ? Text(When, 19, KbuInk, true) : Text(When, 15, Hex(0x3A4754))]];

	for (int32 Half = 0; Half < 2; ++Half)
	{
		const std::vector<PlayerId>& List = Half == 0 ? Out : In;
		for (int32 K = 0; K < 3; ++K)
		{
			const PlayerId Id = K < static_cast<int32>(List.size()) ? List[K] : PlayerId();
			const FString Place_ = FString::Printf(TEXT("%s %d"), Half == 0 ? TEXT("내줄 자리") : TEXT("받을 자리"), K + 1);
			const bool bPick = bFree || (Offer && TradeStep == 0 && Id.IsValid());
			if (!Id.IsValid() && (!bFree || K > static_cast<int32>(List.size())))
			{
				// 이번 거래에 쓰지 않는 칸은 어둡게
				Put(Half * 1000.0f + K * 310.0f, 106, SNew(SBox).WidthOverride(310).HeightOverride(628)[SNew(SImage).Image(White()).ColorAndOpacity(Hex(0x1C1A18, 0.30f))]);
			}
			if (!bPick && !Id.IsValid())
			{
				continue;
			}
			TFunction<void()> Run = [this, Half, K, Id, bFree]
			{
				if (!bFree)
				{
					OpenPlayer(Id); // 받은 제안에서는 그 선수의 기록을 본다
					return;
				}
				TradeSide = Half;
				TradeSlot = K;
				Session->Touch();
			};
			const TSharedRef<SButton> Button = Click(Run);
			const TWeakPtr<SWidget> Self = Button;
			TSharedRef<SVerticalBox> Back_ = SNew(SVerticalBox);
			TSharedRef<SHorizontalBox> Foot = SNew(SHorizontalBox);
			if (Id.IsValid())
			{
				const auto& P = St.people[Id.value];
				Back_->AddSlot().AutoHeight().HAlign(HAlign_Center)[Text(KbuToFString(W.Pack().GetPlayer(Id).nameKo), 20, KbuInk, true)];
				Back_->AddSlot().AutoHeight().HAlign(HAlign_Center).Padding(0, -14, 0, 0)[Text(P.uniform > 0 ? KbuUniform(P.uniform) : FString(TEXT("-")), 78, KbuInk, true)];
				Foot->AddSlot().FillWidth(1.0f).VAlign(VAlign_Center)[SNew(SVerticalBox)
					+ SVerticalBox::Slot().AutoHeight()[Cut(Job(Id), 17, KbuInk, true)]
					+ SVerticalBox::Slot().AutoHeight()[Cut(TEXT("연봉 ") + ShortMoney(P.econ.contract.SalaryFor(Year)), 16, Hex(0x3A4754))]];
				Foot->AddSlot().AutoWidth().VAlign(VAlign_Center)[SNew(SVerticalBox)
					+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Right)[Text(TEXT("종합 능력"), 14, Hex(0x3A4754))]
					+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Right).Padding(0, -8, 0, -4)[Text(FString::FromInt(W.Overall(Id)), 36, KbuInk, true)]];
			}
			else
			{
				const bool bNext = K == static_cast<int32>(List.size());
				Foot->AddSlot().FillWidth(1.0f).VAlign(VAlign_Center).HAlign(HAlign_Center)[SNew(STextBlock).Text(FText::FromString(bNext ? TEXT("+  선수 고르기") : TEXT("빈 자리"))).Font(Font(bNext ? 19 : 17, bNext))
					.ColorAndOpacity_Lambda([Self, bNext] { return FSlateColor(Hex(bNext || Hot(Self) ? KbuNavy : 0x55616E)); })];
			}
			const bool bFull = Id.IsValid() || K == static_cast<int32>(List.size());
			const TSharedRef<SWidget> Inside = SNew(SOverlay)
				+ SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Top).Padding(0, 212, 0, 0)[Back_]
				+ SOverlay::Slot().VAlign(VAlign_Bottom)[SNew(SBox).HeightOverride(100)[SNew(SBorder).BorderImage(White()).Padding(FMargin(20, 0))
					.BorderBackgroundColor_Lambda([Self, bPick, bFull] { return FSlateColor(bPick && Hot(Self) ? Hex(KbuYellow) : Hex(0xF5F7F9, bFull ? 0.95f : 0.72f)); })[Foot]]];
			TSharedRef<SWidget> One = Inside;
			if (bPick)
			{
				Button->SetContent(Inside);
				One = Pickable(Button, Run, Place_, bFree && Half == 0 && K == 0);
			}
			Put(Half * 990.0f + K * 310.0f + 10.0f, 140, SNew(SBox).WidthOverride(290).HeightOverride(594)[One]);
		}
	}

	// 아래 판: 상대의 생각과 저울
	const FString Lacks = NeedText(Other);
	const FString Want = Lacks.IsEmpty() ? FString() : Short + TEXT("에 부족한 포지션: ") + Lacks;
	FString Verdict = TEXT("양쪽에서 선수를 고르세요");
	FString Why = Want;
	float Fill = 0.0f;
	const bool bReady = !Out.empty() && !In.empty();
	bool bCan = bReady && !bShut;
	// 우리 구단의 눈으로 본 값: 여럿을 묶으면 값이 줄어드는 것도 같이 센다
	auto Ours_ = [&](const std::vector<PlayerId>& List)
	{
		std::vector<double> Values;
		for (const PlayerId Id : List)
		{
			Values.push_back(W.TradeValue(F->Team(), Id, Year));
		}
		std::sort(Values.begin(), Values.end(), std::greater<>());
		double Sum = 0.0;
		double Weight = 1.0;
		for (const double V : Values)
		{
			Sum += V * Weight;
			Weight *= W.Economy().tradeManyDiscount;
		}
		return Sum;
	};
	if (bReady && !bPast)
	{
		const double Lose = Ours_(Out);
		const double Gain = Ours_(In);
		const bool bMuch = Lose > Gain * 1.3 + 0.5;
		if (const auto O = W.JudgeTrade(F->Team(), Other, Out, In); O)
		{
			const double Ratio = O.Value().gives > 0.0 ? O.Value().gets / O.Value().gives : 2.0;
			Verdict = Short + (O.Value().Accepts() ? TEXT(": 받아들일 듯합니다") : Ratio > 0.8 ? TEXT(": 조금만 더 원합니다") : TEXT(": 조건을 더 올려야 합니다"));
			Why = bMuch ? FString(TEXT("우리 구단 평가로는 우리가 많이 내줍니다")) : Want;
			Fill = static_cast<float>(FMath::Clamp(Ratio * 0.5, 0.02, 1.0));
			if (Offer)
			{
				Verdict = bMuch ? TEXT("우리가 많이 내주는 거래입니다") : Gain > Lose * 1.2 + 0.5 ? TEXT("우리에게 이득인 거래입니다") : TEXT("서로 비슷한 거래입니다");
				Fill = static_cast<float>(FMath::Clamp(Lose / FMath::Max(Lose + Gain, 0.01), 0.02, 1.0));
				Why = TEXT("선수를 누르면 기록을 볼 수 있습니다");
			}
		}
		else
		{
			Verdict = TEXT("이 거래는 할 수 없습니다");
			Why = KbuToFString(O.GetError().message);
			bCan = false;
		}
	}
	if (bShut && !Offer)
	{
		Verdict = TEXT("지금은 트레이드 기간이 아닙니다");
	}
	Money Pay = 0;
	for (const PlayerId Id : In)
	{
		Pay += St.people[Id.value].econ.contract.SalaryFor(Year);
	}
	for (const PlayerId Id : Out)
	{
		Pay -= St.people[Id.value].econ.contract.SalaryFor(Year);
	}
	const FString Change = Pay == 0 ? FString(TEXT("그대로")) : (Pay > 0 ? TEXT("+") : TEXT("-")) + ShortMoney(Pay > 0 ? Pay : -Pay);
	const bool bSay = TradeStep > 0; // 묻거나 결과를 알리는 중: 어두운 띠
	const FLinearColor Ink = bSay ? FLinearColor::White : KbuInk;
	const FLinearColor Soft = bSay ? Hex(0xC3CBD4) : KbuDim;
	if (TradeStep == 1)
	{
		Verdict = Offer ? Short + TEXT("의 제안을 받아들일까요?") : Short + TEXT("에 이대로 제안할까요?");
		Why = Offer ? TEXT("바로 이루어지고, 되돌릴 수 없습니다") : TEXT("상대가 받아들이면 바로 이루어지고, 되돌릴 수 없습니다");
	}
	else if (TradeStep >= 2)
	{
		Verdict = bPast ? TEXT("트레이드가 이루어졌습니다") : TradeLine.IsEmpty() ? Short + TEXT("에서 거절했습니다") : FString(TEXT("트레이드를 하지 못했습니다"));
		Why = bPast ? FString(TEXT("새로 온 선수는 라인업과 선발투수에서 바로 쓸 수 있습니다")) : TradeLine.IsEmpty() ? FString(TEXT("조건을 올려서 다시 제안할 수 있습니다")) : TradeLine;
	}
	TSharedRef<SHorizontalBox> Scale = SNew(SHorizontalBox);
	Scale->AddSlot().FillWidth(1.0f).HAlign(HAlign_Left)[Text(Offer ? TEXT("우리에게 이득") : TEXT("부족"), 14, Soft)];
	Scale->AddSlot().AutoWidth()[Text(Offer ? TEXT("비슷함") : TEXT("받아들이는 선"), 14, Soft)];
	Scale->AddSlot().FillWidth(1.0f).HAlign(HAlign_Right)[Text(Offer ? TEXT("우리가 많이 내줌") : TEXT("넉넉함"), 14, Soft)];
	TSharedRef<SHorizontalBox> Plank = SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[SNew(SBox).WidthOverride(bSay ? 1000 : 620)[SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight()[Cut(Verdict, bSay ? 27 : 23, Ink, true)]
			+ SVerticalBox::Slot().AutoHeight()[Cut(Why, 16, Soft)]]];
	if (!bSay)
	{
		Plank->AddSlot().FillWidth(1.0f).VAlign(VAlign_Center).Padding(24, 0, 44, 0)[SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight()[SNew(SOverlay)
				+ SOverlay::Slot().VAlign(VAlign_Center)[Balance(Fill, bReady)]]
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 6, 0, 0)[Scale]];
	}
	else
	{
		Plank->AddSlot().FillWidth(1.0f).VAlign(VAlign_Center)[Text(FString::Printf(TEXT("%s 선수 %d명, %s 선수 %d명"), bPast ? TEXT("보낸") : TEXT("내주는"), static_cast<int32>(Out.size()), bPast ? TEXT("새로 온") : TEXT("받는"), static_cast<int32>(In.size())), 21, Ink, true)];
	}
	Plank->AddSlot().AutoWidth().VAlign(VAlign_Center)[SNew(SBox).WidthOverride(190)[SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Right)[Text(bReady ? Change : FString(TEXT("-")), 25, Ink, true)]
		+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Right)[Text(TEXT("우리 팀 연봉"), 15, Soft)]]];
	Put(10, 752, SNew(SBox).WidthOverride(1900).HeightOverride(104)[SNew(SBorder).BorderImage(White()).BorderBackgroundColor(bSay ? Hex(0x121D2A, 0.95f) : Hex(0xF2F5F7, 0.95f)).VAlign(VAlign_Center).Padding(FMargin(34, 0))[Plank]]);

	// 맨 아래 단추들: 왼쪽은 상대와 받은 제안, 오른쪽은 보내기
	TSharedRef<SHorizontalBox> Go = SNew(SHorizontalBox);
	auto Add = [&Go](const TCHAR* Label, float Wide, TFunction<void()> Run, bool bMain = false, bool bStart = false)
	{
		Go->AddSlot().AutoWidth().Padding(8, 0, 0, 0)[SNew(SBox).WidthOverride(Wide).HeightOverride(70)[Deed(Label, MoveTemp(Run), bMain, bStart)]];
	};
	TArray<TPair<EKbuPad, FString>> Hint = {{EKbuPad::Ok, TEXT("선택")}};
	TArray<TPair<EKbuPad, FString>> Beside;
	if (TradeStep == 1)
	{
		Go->AddSlot().FillWidth(1.0f)[SNew(SBox)];
		Add(Offer ? TEXT("돌아가기") : TEXT("더 고치기"), 300, [this] { TradeStep = 0; Session->Touch(); }, false, true); // 되돌릴 수 없으니 처음에는 물러서는 쪽
		Add(Offer ? TEXT("받아들이기") : TEXT("이대로 보내기"), 420, [this, bAnswer = Offer != nullptr]
			{
				if (bAnswer)
				{
					AnswerTrade(true);
				}
				else
				{
					SendTrade();
				}
			}, true);
	}
	else if (TradeStep >= 2)
	{
		Go->AddSlot().FillWidth(1.0f)[SNew(SBox)];
		if (bPast)
		{
			Add(TEXT("라인업 보기"), 300, [this] { TradeStep = 0; OfferId = 0; Open(ETab::Lineup); });
		}
		Add(TEXT("확인"), 420, [this] { TradeStep = 0; OfferId = 0; Session->Touch(); }, true, true);
	}
	else if (Offer)
	{
		Go->AddSlot().FillWidth(1.0f)[SNew(SBox)];
		Add(TEXT("거절"), 300, [this] { AnswerTrade(false); });
		Add(TEXT("조건을 바꿔 다시 제안"), 420, [this, Others, Other, Out, In]
			{
				Partner = static_cast<int32>(std::find(Others.begin(), Others.end(), Other) - Others.begin());
				Give = std::vector<PlayerId>(Out);
				Get = std::vector<PlayerId>(In);
				OfferId = 0;
				Session->Touch();
			});
		Add(TEXT("수락"), 420, [this] { TradeStep = 1; Session->Touch(); }, true, true);
	}
	else
	{
		TArray<FString> Names;
		for (const TeamId T : Others)
		{
			Names.Add(TeamName(T));
		}
		Go->AddSlot().AutoWidth()[SNew(SBox).WidthOverride(600)[Spin(TEXT("상대 구단"), Names, Partner, [this](int32 I) { TurnPartner(I); }, true, 230)]];
		if (!Asks.empty())
		{
			const FString Label = FString::Printf(TEXT("받은 제안 %d건 보기"), static_cast<int32>(Asks.size()));
			Add(*Label, 320, [this, Id = Asks.front()->id] { OfferId = Id; Session->Touch(); });
		}
		Go->AddSlot().FillWidth(1.0f)[SNew(SBox)];
		if (!Give.empty() || !Get.empty())
		{
			Add(TEXT("비우기"), 240, [this] { Give.clear(); Get.clear(); Session->Touch(); });
		}
		if (bCan)
		{
			Add(TEXT("제안 보내기"), 420, [this] { TradeStep = 1; Session->Touch(); }, true);
			Hint.Add({EKbuPad::X, TEXT("제안 보내기")});
		}
		if (!Give.empty() || !Get.empty())
		{
			Hint.Add({EKbuPad::Y, TEXT("비우기")});
		}
		Beside = {{EKbuPad::Next, TEXT("구단 변경")}};
	}
	Hint.Add({EKbuPad::Back, TEXT("뒤로")});
	Put(10, 872, SNew(SBox).WidthOverride(1900)[Go]);
	return SNew(SVerticalBox)
		+ SVerticalBox::Slot().FillHeight(1.0f)[SNew(SBox).Clipping(EWidgetClipping::ClipToBounds)[Room]]
		+ SVerticalBox::Slot().AutoHeight()[Hints(Hint, Beside, 64, Session->Message.IsEmpty() ? FString() : Notice())];
}

bool SKbuUi::CanTrade() const
{
	const auto& Day = World().State().date;
	const int32 Today = Day.Month() * 100 + Day.ToYmd().day;
	return Today <= World().TopRules().economy.tradeDeadlineMmdd || Today >= 1101;
}

// 상대 구단을 바꾼다. 받을 선수는 그 구단의 선수라 비운다
void SKbuUi::TurnPartner(int32 To)
{
	const int32 N = FMath::Max(static_cast<int32>(World().Pack().TopTeams().size()) - 1, 1);
	Partner = (To % N + N) % N;
	Get.clear();
	for (int32 I = 0; I < 6; ++I)
	{
		Scrolls.Remove(FString::Printf(TEXT("get%d"), I));
	}
	Session->Touch();
}

void SKbuUi::SendTrade()
{
	const auto F = Session->Franchise();
	std::vector<TeamId> Others = World().Pack().TopTeams();
	Others.erase(std::remove(Others.begin(), Others.end(), F->Team()), Others.end());
	auto Join = [this](const std::vector<PlayerId>& List)
	{
		std::string Out;
		for (const PlayerId Id : List)
		{
			Out += (Out.empty() ? "" : ",") + World().Pack().GetPlayer(Id).sourceId;
		}
		return Out;
	};
	DoneGive = Give;
	DoneGet = Get;
	const FString Said = F->Command("trade", {World().Pack().GetTeam(Others[Partner]).sourceId, Join(Give), Join(Get)});
	EndTrade(Said);
}

// 받은 제안에 답한다
void SKbuUi::AnswerTrade(bool bYes)
{
	for (const auto* D : Waiting())
	{
		if (D->id != OfferId)
		{
			continue;
		}
		DoneGive = D->give;
		DoneGet = D->get;
		std::vector<TeamId> Others = World().Pack().TopTeams();
		Others.erase(std::remove(Others.begin(), Others.end(), Session->Franchise()->Team()), Others.end());
		Partner = FMath::Min(static_cast<int32>(std::find(Others.begin(), Others.end(), D->other) - Others.begin()), static_cast<int32>(Others.size()) - 1);
		break;
	}
	const FString Said = Session->Franchise()->Command("answer", {std::to_string(OfferId), bYes ? "yes" : "no"});
	if (bYes)
	{
		EndTrade(Said);
		return;
	}
	OfferId = 0;
	Say(TEXT("트레이드 제안을 거절했습니다"));
}

void SKbuUi::EndTrade(const FString& Said)
{
	const bool bDone = Said.Contains(TEXT("수락·실행"));
	TradeStep = bDone ? 2 : 3;
	Say(Said);
	TradeLine = bDone || Said.StartsWith(TEXT("거절")) ? FString() : Session->Message;
	Session->Message.Reset();
	SeenStatus = Session->Franchise()->Status(); // 결과는 화면에 크게 나오니 아래 줄에는 다시 적지 않는다
}

// 트레이드와 FA 목록의 포지션 거르기: 0 전체, 1~ 포수, 내야, 외야, 선발, 불펜
int32 SKbuUi::KindOf(PlayerId Id) const
{
	const auto& Pl = World().Pack().GetPlayer(Id);
	return Pl.CanPitch() ? (Starter(Id) ? 3 : 4) : kbu::universe::Universe::PositionGroup(Pl);
}

TSharedRef<SWidget> SKbuUi::PosSpin()
{
	return Spin(TEXT("포지션"), {TEXT("전체"), TEXT("포수"), TEXT("내야수"), TEXT("외야수"), TEXT("선발투수"), TEXT("불펜투수")}, PosFilter, [this](int32 I) { PosFilter = I; Session->Touch(); }, false, 110);
}

// 그 구단에 부족한 포지션 두 곳까지. 없으면 빈 글
FString SKbuUi::NeedText(TeamId T) const
{
	const TCHAR* Names[] = {TEXT("포수"), TEXT("내야수"), TEXT("외야수"), TEXT("선발투수"), TEXT("불펜투수")};
	FString Out;
	for (const int G : World().TeamNeeds(T, 2))
	{
		Out += (Out.IsEmpty() ? TEXT("") : TEXT(", ")) + FString(Names[G]);
	}
	return Out;
}

// 관심 선수: 저장 파일마다 따로 적어 둔다 (게임 설정 파일)
FString SKbuUi::WatchKey(PlayerId Id) const
{
	return FPaths::GetBaseFilename(Session->Franchise()->SaveFile()) + TEXT("|") + KbuToFString(World().Pack().GetPlayer(Id).sourceId);
}

void SKbuUi::ToggleWatch(PlayerId Id)
{
	if (!Id.IsValid())
	{
		return;
	}
	const FString Key = WatchKey(Id);
	const bool bOut = Session->Watched.Remove(Key) > 0;
	if (!bOut)
	{
		Session->Watched.Add(Key);
	}
	Session->SettingsChanged();
	Session->Message = PlayerName(Id) + (bOut ? TEXT(" 선수를 관심 선수에서 뺐습니다") : TEXT(" 선수를 관심 선수에 넣었습니다"));
	Session->Touch();
}

TSharedRef<SWidget> SKbuUi::FreeAgents()
{
	const auto F = Session->Franchise();
	const auto& W = World();
	const auto& St = W.State();
	const auto* U = W.User(F->Team());
	const int32 Year = St.date.Month() >= 7 ? St.date.Year() + 1 : St.date.Year();
	std::vector<PlayerId> Filed;
	std::vector<PlayerId> Free;
	for (std::size_t I = 0; I < St.people.size(); ++I)
	{
		const PlayerId Id(static_cast<uint32>(I));
		if (St.people[I].status == PlayerStatus::FreeAgent && W.Pack().GetPlayer(Id).origin == kbu::domain::Origin::Domestic)
		{
			(St.people[I].econ.faFiled ? Filed : Free).push_back(Id);
		}
	}
	const int32 AllFiled = static_cast<int32>(Filed.size());
	const int32 AllFree = static_cast<int32>(Free.size());
	const bool bFree = FreeKind < 0 ? Filed.empty() : FreeKind == 1;
	std::vector<PlayerId>& Shown = bFree ? Free : Filed;
	if (PosFilter > 0)
	{
		Shown.erase(std::remove_if(Shown.begin(), Shown.end(), [this](PlayerId Id) { return KindOf(Id) != PosFilter - 1; }), Shown.end());
	}
	std::map<uint32, bool> Star;
	for (const PlayerId Id : Shown)
	{
		Star[Id.value] = Session->Watched.Contains(WatchKey(Id));
	}
	// 관심 선수가 먼저, 그다음 고른 차례
	std::sort(Shown.begin(), Shown.end(), [&](PlayerId A, PlayerId B)
		{
			if (Star[A.value] != Star[B.value])
			{
				return Star[A.value];
			}
			const int32 AgeA = W.Age(A, Year);
			const int32 AgeB = W.Age(B, Year);
			if (FreeSort == 1 && AgeA != AgeB)
			{
				return AgeA < AgeB;
			}
			const int32 OvrA = W.Overall(A);
			const int32 OvrB = W.Overall(B);
			return OvrA != OvrB ? OvrA > OvrB : A < B;
		});
	if (Shown.size() > 150)
	{
		Shown.resize(150);
	}
	const Money Room_ = W.Finance(F->Team()) ? W.Finance(F->Team())->budget - W.ExpectedPayroll(F->Team(), Year) : 0;
	const std::vector<int> Needs = W.TeamNeeds(F->Team(), 2);
	const FString Sent = TEXT("제안 보내기");
	const FString Sign = TEXT("최저 연봉으로 계약");
	TArray<FBand> Rows;
	for (const PlayerId Id : Shown)
	{
		const auto& E = St.people[Id.value].econ;
		FBand B = Man(Id, false);
		// 관심 선수가 있으면 두 묶음으로 나눠 보인다
		if (Star[Shown.front().value] && (Rows.IsEmpty() || (!Star[Id.value] && Star[Shown[Rows.Num() - 1].value])))
		{
			B.Above = Star[Id.value] ? FString(TEXT("관심 선수")) : bFree ? FString(TEXT("다른 무소속 선수")) : FString(TEXT("다른 FA 선수"));
		}
		B.Name += Star[Id.value] ? TEXT(" ★") : TEXT("");
		B.Tag = std::find(Needs.begin(), Needs.end(), kbu::universe::Universe::PositionGroup(W.Pack().GetPlayer(Id))) != Needs.end() ? TEXT("필요") : TEXT("");
		const FString Mark = Star[Id.value] ? TEXT("관심 선수 빼기") : TEXT("관심 선수 넣기");
		if (bFree)
		{
			B.Note = YearLine(Id);
			B.Click = [this, Sign] { Jump(Sign); };
			B.Look = [this, F, Id, Sign, Mark]
			{
				const auto& World_ = World();
				const auto Day = World_.State().date;
				return Sheet(Id, SNew(SVerticalBox)
					+ SVerticalBox::Slot().AutoHeight()[Pair(TEXT("최저 연봉"), ShortMoney(World_.MinSalary(Day.Month() >= 10 ? Day.Year() + 1 : Day.Year())))]
					+ SVerticalBox::Slot().AutoHeight().Padding(0, 10, 0, 0)[Deed(Sign, [this, F, Key = World_.Pack().GetPlayer(Id).sourceId] { Say(F->Command("sign", {Key})); }, true)]
					+ SVerticalBox::Slot().AutoHeight().Padding(0, 6, 0, 0)[SNew(SHorizontalBox)
						+ SHorizontalBox::Slot().FillWidth(1.0f).Padding(0, 0, 3, 0)[Deed(Mark, [this, Id] { ToggleWatch(Id); })]
						+ SHorizontalBox::Slot().FillWidth(1.0f).Padding(3, 0, 0, 0)[Deed(TEXT("선수 기록"), [this, Id] { OpenPlayer(Id); })]]);
			};
			Rows.Add(MoveTemp(B));
			continue;
		}
		B.Club = E.faFrom;
		const FString Grade_ = KbuToFString(std::string(kbu::universe::FaGradeKo(E.faGrade)));
		B.Sub += TEXT(", ") + Grade_ + TEXT("등급");
		FString Mine;
		for (const auto& O : U->faOffers)
		{
			Mine = O.player == Id ? FString::Printf(TEXT("%d년 %s"), O.years, *ShortMoney(O.annual * O.years)) : Mine;
		}
		B.Note = Mine.IsEmpty() ? FString() : TEXT("제시 ") + Mine;
		B.Click = [this] { Jump(TEXT("계약 기간")); };
		B.Look = [this, F, Id, Year, Mine, Sent, Grade_, Room_, Mark]
		{
			const auto& World_ = World();
			const auto& Econ = World_.GetPerson(Id).econ;
			const auto& Rule_ = World_.TopRules().economy;
			const int32 MaxYears = static_cast<int32>(World_.Economy().faMaxYears);
			TArray<FString> Years;
			for (int32 Y = 1; Y <= MaxYears; ++Y)
			{
				Years.Add(FString::Printf(TEXT("%d년"), Y));
			}
			OfferYears = FMath::Clamp(OfferYears, 1, MaxYears);
			const double Rates[] = {0.8, 0.9, 1.0, 1.1, 1.25, 1.5};
			const Money Worth = World_.FaAnnualValue(Id, Year);
			TArray<FString> Prices;
			for (const double R : Rates)
			{
				Prices.Add(MoneyText(RoundTo(Worth * R)));
			}
			OfferStep = FMath::Clamp(OfferStep, 0, 5);
			const Money Annual = RoundTo(Worth * Rates[OfferStep]);
			const auto View = World_.FaOutlook(Id);
			// 경쟁 구단
			FString Rivals;
			for (std::size_t K = 0; K < View.suitors.size() && K < 3; ++K)
			{
				Rivals += (K > 0 ? TEXT(", ") : TEXT("")) + KbuToFString(World_.Pack().GetTeam(View.suitors[K]).shortName);
			}
			Rivals += View.suitors.size() > 3 ? FString::Printf(TEXT(" 외 %d"), static_cast<int32>(View.suitors.size()) - 3) : FString();
			// 보상: 원래 우리 선수였으면 없다
			FString Pay = TEXT("없음");
			if (Econ.faFrom != F->Team())
			{
				const bool bA = Econ.faGrade == kbu::universe::FaGrade::A;
				const bool bB = Econ.faGrade == kbu::universe::FaGrade::B;
				const int32 Part = bA ? Rule_.faCompAPlayerPct : bB ? Rule_.faCompBPlayerPct : Rule_.faCompCMoneyPct;
				Pay = (bA || bB ? TEXT("선수 1명, ") : TEXT("")) + ShortMoney(static_cast<Money>(Econ.salaryHistory[0] * Part / 100.0));
			}
			const double Total = static_cast<double>(Annual) * OfferYears * (Econ.faFrom == F->Team() ? 1.0 + World_.Economy().faHomeDiscount : 1.0);
			const Money Budget = World_.Finance(F->Team())->budget;
			FString Odds;
			FLinearColor Tone = KbuInk;
			if (Annual < View.floor)
			{
				Odds = TEXT("금액이 적어 거절할 것입니다");
				Tone = KbuBad;
			}
			else if (World_.Payroll(F->Team(), Year) + Annual > Budget)
			{
				Odds = TEXT("구단 예산을 넘어 계약할 수 없습니다");
				Tone = KbuBad;
			}
			else if (View.suitors.empty() || Total >= View.rival * 1.15)
			{
				Odds = TEXT("받아들일 가능성이 높습니다");
				Tone = KbuGood;
			}
			else
			{
				Odds = Total >= View.rival * 0.85 ? TEXT("다른 구단과 경쟁하는 조건입니다") : TEXT("총액이 다른 구단보다 적습니다");
				Tone = Total >= View.rival * 0.85 ? KbuInk : KbuBad;
			}
			return Sheet(Id, SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 4)[Spin(TEXT("계약 기간"), Years, OfferYears - 1, [this](int32 I) { OfferYears = I + 1; Session->Touch(); }, true)]
				+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 10)[Spin(TEXT("한 해 금액"), Prices, OfferStep, [this](int32 I) { OfferStep = I; Session->Touch(); }, true)]
				+ SVerticalBox::Slot().AutoHeight()[SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().FillWidth(1.0f).VAlign(VAlign_Center)[SNew(SVerticalBox)
						+ SVerticalBox::Slot().AutoHeight()[Text(FString::Printf(TEXT("%d년 %s"), OfferYears, *MoneyText(Annual * OfferYears)), 28, KbuInk, true)]
						+ SVerticalBox::Slot().AutoHeight()[Text(Odds, 16, Tone, true)]]
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[SNew(SBox).WidthOverride(250)[Deed(Sent, [this, F, Annual, Id]
						{
							Say(F->Command("faoffer", {World().Pack().GetPlayer(Id).sourceId, std::to_string(OfferYears), std::to_string(Annual)}));
							if (Session->Message.StartsWith(TEXT("FA 제시 저장")))
							{
								Session->Message = FString::Printf(TEXT("%s 선수에게 %d년 %s을 제안했습니다. 답은 며칠 걸립니다"), *PlayerName(Id), OfferYears, *MoneyText(Annual * OfferYears));
							}
						}, true)]]],
				nullptr, SNew(SVerticalBox)
					+ SVerticalBox::Slot().AutoHeight()[Text(TEXT("시장 가치, 한 해"), 18, KbuInk, true)]
					+ SVerticalBox::Slot().AutoHeight().Padding(0, 2, 0, 4)[Cut(MoneyText(RoundTo(Worth)), 26, KbuInk, true)]
					+ SVerticalBox::Slot().AutoHeight()[Pair(TEXT("관심 구단"), Rivals.IsEmpty() ? FString(TEXT("없음")) : Rivals)]
					+ SVerticalBox::Slot().AutoHeight()[Pair(TEXT("FA 보상"), Pay)]
					+ SVerticalBox::Slot().AutoHeight()[Pair(TEXT("영입 후 예산"), ShortMoney(Room_ - Annual), Room_ < Annual ? KbuBad : KbuInk)]
					+ SVerticalBox::Slot().AutoHeight()[Pair(TEXT("우리 제안"), Mine.IsEmpty() ? FString(TEXT("아직 없음")) : Mine)]);
		};
		Rows.Add(MoveTemp(B));
	}
	const int32 Open_ = W.TopRules().economy.faOpenMmdd;
	const TSharedRef<SWidget> List = !Rows.IsEmpty() ? Bands(Rows, FString::Printf(TEXT("%s%d%d"), bFree ? TEXT("free") : TEXT("fa"), PosFilter, FreeSort), 72)
		: PosFilter > 0 && (bFree ? AllFree : AllFiled) > 0 ? Blank(TEXT("이 포지션의 선수가 없습니다"), TEXT("포지션을 바꿔 보세요."))
		: bFree ? Blank(TEXT("무소속 선수가 없습니다"), TEXT("방출된 선수가 나오면 여기에 나옵니다."))
				: Blank(TEXT("FA 시장이 아직 열리지 않았습니다"), FString::Printf(TEXT("%d월 %d일에 공시됩니다. 선수는 며칠 뒤 여러 구단의 제시 가운데 고릅니다."), Open_ / 100, Open_ % 100));
	LeftMore = {{EKbuPad::X, TEXT("관심 선수")}, {EKbuPad::Y, TEXT("정렬")}};
	const auto* Cash = W.Finance(F->Team());
	const FString Lacks = NeedText(F->Team());
	auto Cell = [](const FString& Name_, const FString& Value, const FLinearColor& Color)
	{
		return SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight()[Text(Name_, 15, KbuDim)]
			+ SVerticalBox::Slot().AutoHeight()[Cut(Value, 22, Color, true)];
	};
	return Split(SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 12)[MarketTabs()]
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 18, 12)[SNew(SBox).HeightOverride(86)[SNew(SBorder).BorderImage(White()).BorderBackgroundColor(Hex(0xF8FAFB, 0.92f)).VAlign(VAlign_Center).Padding(FMargin(24, 0))[SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().FillWidth(1.0f)[Cell(TEXT("남는 예산"), ShortMoney(Room_), Room_ < 0 ? KbuBad : KbuInk)]
				+ SHorizontalBox::Slot().FillWidth(1.0f)[Cell(TEXT("소속선수"), FString::Printf(TEXT("%d / %d명"), kbu::universe::ContractedCount(St, F->Team(), true), W.TopRules().roster.contractedMax), KbuInk)]
				+ SHorizontalBox::Slot().FillWidth(1.0f)[Cell(TEXT("올겨울 FA 영입"), FString::Printf(TEXT("%d / %d명"), Cash ? Cash->faSignedThisWinter : 0, W.TopRules().economy.faIntakeMax), KbuInk)]
				+ SHorizontalBox::Slot().FillWidth(1.3f)[Cell(TEXT("우리 팀에 부족한 포지션"), Lacks.IsEmpty() ? FString(TEXT("없음")) : Lacks, KbuInk)]]]]
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 18, 12)[SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().FillWidth(1.0f)[Strips({FString::Printf(TEXT("FA %d"), AllFiled), FString::Printf(TEXT("무소속 %d"), AllFree)}, bFree ? 1 : 0, [this](int32 I) { FreeKind = I; Session->Touch(); })]
				+ SHorizontalBox::Slot().AutoWidth().Padding(0, 0, 8, 0)[PosSpin()]
				+ SHorizontalBox::Slot().AutoWidth()[Spin(TEXT("정렬"), {TEXT("능력"), TEXT("나이")}, FreeSort, [this](int32 I) { FreeSort = I; Session->Touch(); }, false, 64)]]
			+ SVerticalBox::Slot().FillHeight(1.0f)[List],
		Peek(), 860);
}

// 외국인 시장 (docs/30): 우리 외국인 선수와 재계약 결정, 미주권·아시아권 후보. 후보는 추정 능력으로 보여 주고, 제시는 다음 날 결정된다.
TSharedRef<SWidget> SKbuUi::ForeignMarket()
{
	using kbu::domain::Origin;
	const auto F = Session->Franchise();
	const auto& W = World();
	const auto& St = W.State();
	const TeamId Team = F->Team();
	const auto* U = W.User(Team);
	const auto Day = St.date;
	const int32 Season = Day.Month() >= 10 ? Day.Year() + 1 : Day.Year();
	const bool bAsia = ForeignAsia == 1;
	const bool bOpen = W.ForeignMarketOpen(Day);
	const bool bInSeason = W.ForeignInSeasonChange(Day);
	const double Krw = W.Economy().usdKrw;
	auto Usd = [](int32 V) { return FString::Printf(TEXT("%d만 달러"), V); };
	auto Won = [Krw](int32 V) { return ShortMoney(static_cast<Money>(V * Krw)); };

	// 우리 외국인 선수
	int32 Regular = 0;
	int32 Arms = 0;
	int32 Asia = 0;
	std::vector<PlayerId> Ours;
	for (const PlayerId Id : W.OrgPlayers(Team))
	{
		const auto& Pl = W.Pack().GetPlayer(Id);
		if (St.people[Id.value].status != PlayerStatus::Active || Pl.origin == Origin::Domestic)
		{
			continue;
		}
		Ours.push_back(Id);
		Regular += Pl.origin == Origin::Foreign ? 1 : 0;
		Arms += Pl.origin == Origin::Foreign && Pl.CanPitch() ? 1 : 0;
		Asia += Pl.origin == Origin::AsiaQuota ? 1 : 0;
	}
	std::map<uint32, const kbu::universe::PendingDecision*> Asked; // 재계약을 묻고 있는 선수
	for (const auto* D : Waiting())
	{
		if (D->kind == "foreign_resign")
		{
			Asked[D->player.value] = D;
		}
	}
	std::map<uint32, int32> Offered; // 오늘 제시한 금액
	if (U)
	{
		for (const auto& O : U->foreignOffers)
		{
			Offered[O.player.value] = O.usd;
		}
	}

	TArray<FBand> Rows;
	for (const PlayerId Id : Ours)
	{
		const auto& P = St.people[Id.value];
		FBand B = Man(Id, false);
		if (Rows.IsEmpty())
		{
			B.Above = TEXT("우리 외국인 선수");
		}
		B.Sub = Job(Id) + (W.Pack().GetPlayer(Id).origin == Origin::AsiaQuota ? TEXT(", 아시아쿼터") : TEXT(""));
		B.Note = FString::Printf(TEXT("%s, %d년까지"), *Usd(P.econ.contract.usdSalary), P.econ.contract.endYear);
		const auto It = Asked.find(Id.value);
		if (It != Asked.end())
		{
			const auto* D = It->second;
			B.Tag = TEXT("재계약 결정");
			const auto Until = D->deadline.ToYmd();
			B.Note = FString::Printf(TEXT("%s, %d/%d까지 결정"), *Usd(P.econ.contract.usdSalary), Until.month, Until.day);
			B.Click = [this] { Jump(TEXT("수락")); };
			B.Look = [this, F, Id, Usd, Default = D->value > 0, Now = P.econ.contract.usdSalary]
			{
				// 요구액은 올해 연봉 +10%. 협상 금액은 올해 연봉부터 요구액 아래까지
				const int32 Want = World().ForeignResignAsk(Id);
				std::vector<int32> Steps;
				for (const double R : {1.0, 1.03, 1.05, 1.07})
				{
					const int32 V = FMath::RoundToInt(FMath::Max(Now, 1) * R);
					if (V < Want && (Steps.empty() || V > Steps.back()))
					{
						Steps.push_back(V);
					}
				}
				TArray<FString> Names;
				for (const int32 V : Steps)
				{
					Names.Add(Usd(V));
				}
				ForeignStep = FMath::Clamp(ForeignStep, 0, FMath::Max(0, Names.Num() - 1));
				const int32 Pick = Steps.empty() ? Want : Steps[ForeignStep];
				const auto Key = World().Pack().GetPlayer(Id).sourceId;
				TSharedRef<SVerticalBox> Box = SNew(SVerticalBox);
				Box->AddSlot().AutoHeight().Padding(0, 0, 0, 10)[Wrap(FString::Printf(TEXT("계약이 올해로 끝납니다. 선수 요구는 %s (올해 %s). 정하지 않으면 기한에 프런트가 %s"),
					*Usd(Want), *Usd(Now), Default ? TEXT("요구대로 재계약합니다") : TEXT("재계약을 포기합니다")), 15, KbuDim)];
				if (!Steps.empty())
				{
					Box->AddSlot().AutoHeight().Padding(0, 0, 0, 10)[Spin(TEXT("협상 금액"), Names, ForeignStep, [this](int32 I) { ForeignStep = I; Session->Touch(); }, true)];
				}
				else
				{
					Box->AddSlot().AutoHeight().Padding(0, 0, 0, 10)[Wrap(TEXT("요구가 올해 연봉과 같아 깎을 여지가 없습니다. 수락하거나 거절하세요"), 15, KbuDim)];
				}
				TSharedRef<SHorizontalBox> Row = SNew(SHorizontalBox);
				Row->AddSlot().FillWidth(1.0f).Padding(0, 0, 6, 0)[Deed(TEXT("수락"), [this, F, Key] { Say(F->Command("foreign-resign", {Key, "yes"})); }, true)];
				if (!Steps.empty())
				{
					Row->AddSlot().FillWidth(1.0f).Padding(0, 0, 6, 0)[Deed(TEXT("협상"), [this, F, Key, Pick] { Say(F->Command("foreign-resign", {Key, std::to_string(Pick)})); })];
				}
				Row->AddSlot().FillWidth(1.0f)[Deed(TEXT("거절"), [this, F, Key] { Say(F->Command("foreign-resign", {Key, "no"})); })];
				Box->AddSlot().AutoHeight()[Row];
				return Sheet(Id, Box);
			};
		}
		Rows.Add(MoveTemp(B));
	}

	// 후보
	std::vector<PlayerId> Pool = W.ForeignCandidates(bAsia);
	const int32 AllPool = static_cast<int32>(Pool.size());
	if (PosFilter > 0)
	{
		Pool.erase(std::remove_if(Pool.begin(), Pool.end(), [this](PlayerId Id) { return KindOf(Id) != PosFilter - 1; }), Pool.end());
	}
	std::map<uint32, int32> Guess_;
	std::map<uint32, int32> Ask;
	for (const PlayerId Id : Pool)
	{
		Guess_[Id.value] = FMath::RoundToInt(W.ScoutedOverall(Team, Id, Season));
		Ask[Id.value] = W.ForeignAsk(Id);
	}
	std::sort(Pool.begin(), Pool.end(), [&](PlayerId A, PlayerId B)
		{
			if (Offered.count(A.value) != Offered.count(B.value))
			{
				return Offered.count(A.value) > 0; // 제시한 선수가 먼저
			}
			const int32 Ka = ForeignSort == 1 ? -W.Age(A, Season) : ForeignSort == 2 ? -Ask[A.value] : Guess_[A.value];
			const int32 Kb = ForeignSort == 1 ? -W.Age(B, Season) : ForeignSort == 2 ? -Ask[B.value] : Guess_[B.value];
			return Ka != Kb ? Ka > Kb : Guess_[A.value] != Guess_[B.value] ? Guess_[A.value] > Guess_[B.value] : A < B;
		});
	if (Pool.size() > 150)
	{
		Pool.resize(150);
	}
	const int32 Cap = W.ForeignCapLeft(Team, bAsia);
	const int32 ChangesLeft = W.ForeignChangesLeft(Team, bAsia);
	for (const PlayerId Id : Pool)
	{
		const auto& Pl = W.Pack().GetPlayer(Id);
		FBand B;
		B.Who = Id;
		if (Rows.Num() == static_cast<int32>(Ours.size()))
		{
			B.Above = bAsia ? TEXT("아시아권 후보 (NPB·호주리그)") : TEXT("미주권 후보 (트리플A)");
		}
		B.Name = KbuToFString(Pl.nameKo);
		B.Sub = FString::Printf(TEXT("%s, %d세"), *PosText(Pl), W.Age(Id, Day.Year())) +(Pl.market.country.empty() ? FString() : TEXT(", ") + KbuToFString(Pl.market.country))
			+ TEXT(", ") + (Pl.market.Empty() ? FString(TEXT("가상 후보")) : KbuToFString(Pl.market.league));
		const int32 Want = Ask[Id.value];
		B.Note = TEXT("요구 ") + Usd(Want);
		B.NameInk = Want > Cap ? TOptional<FLinearColor>(KbuDim) : TOptional<FLinearColor>();
		B.Num = FString::FromInt(Guess_[Id.value]);
		const auto Mine = Offered.find(Id.value);
		B.Tag = Mine != Offered.end() ? TEXT("제시함") : TEXT("");
		B.Click = [this] { Jump(TEXT("이 금액을 제시")); };
		B.Look = [this, F, Id, Want, Cap, ChangesLeft, bOpen, bInSeason, bAsia, Usd, Won, Shown = Guess_[Id.value], Before = Mine != Offered.end() ? Mine->second : 0]
		{
			const auto& World_ = World();
			const auto& Pl_ = World_.Pack().GetPlayer(Id);
			// 제시 금액: 요구 연봉부터 상한까지
			std::vector<int32> Steps;
			for (const double R : {1.0, 1.1, 1.2, 1.35, 1.5})
			{
				const int32 V = FMath::RoundToInt(Want * R);
				if (V <= Cap && (Steps.empty() || V > Steps.back()))
				{
					Steps.push_back(V);
				}
			}
			if (Cap >= Want && (Steps.empty() || Cap > Steps.back()))
			{
				Steps.push_back(Cap);
			}
			std::string Why;
			FString Block;
			if (!bOpen)
			{
				Block = TEXT("지금은 계약할 수 없습니다. 외국인 계약은 12월 10일부터 다음 해 8월 15일까지입니다");
			}
			else if (!World_.ForeignSlotOpen(Session->Franchise()->Team(), Id, &Why))
			{
				Block = KbuToFString(Why) + TEXT(". 자리를 비우려면 선수를 방출하세요");
			}
			else if (Steps.empty())
			{
				Block = FString::Printf(TEXT("요구 연봉이 남은 상한(%d만 달러)보다 큽니다"), Cap);
			}
			else if (bInSeason && ChangesLeft <= 0)
			{
				Block = bAsia ? TEXT("올해 아시아쿼터 교체(1회)를 다 썼습니다") : TEXT("올해 외국인 교체(2회)를 다 썼습니다");
			}
			TArray<FString> Names;
			for (const int32 V : Steps)
			{
				Names.Add(Usd(V));
			}
			ForeignStep = FMath::Clamp(ForeignStep, 0, FMath::Max(0, Names.Num() - 1));
			const int32 Pick = Steps.empty() ? Want : Steps[ForeignStep];
			TSharedRef<SVerticalBox> Box = SNew(SVerticalBox);
			if (!Block.IsEmpty())
			{
				Box->AddSlot().AutoHeight().Padding(0, 0, 0, 10)[Wrap(Block, 16, KbuBad, true)];
			}
			else
			{
				Box->AddSlot().AutoHeight().Padding(0, 0, 0, 10)[Spin(TEXT("제시 금액"), Names, ForeignStep, [this](int32 I) { ForeignStep = I; Session->Touch(); }, true)];
				Box->AddSlot().AutoHeight()[SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().FillWidth(1.0f).VAlign(VAlign_Center)[SNew(SVerticalBox)
						+ SVerticalBox::Slot().AutoHeight()[Text(FString::Printf(TEXT("%s (약 %s)"), *Usd(Pick), *Won(Pick)), 24, KbuInk, true)]
						+ SVerticalBox::Slot().AutoHeight()[Text(bInSeason ? FString(TEXT("시즌 중 계약은 남은 달수만큼 줍니다. 교체 1회를 씁니다")) : FString(TEXT("다른 구단이 더 많이 제시하면 그쪽으로 갑니다")), 15, KbuDim)]]
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[SNew(SBox).WidthOverride(230)[Deed(TEXT("이 금액을 제시"), [this, F, Id, Pick, Usd]
						{
							Say(F->Command("foreign-offer", {World().Pack().GetPlayer(Id).sourceId, std::to_string(Pick)}));
							if (Session->Message.StartsWith(TEXT("외국인 제시 저장")))
							{
								Session->Message = FString::Printf(TEXT("%s 선수에게 %s을 제시했습니다. 내일 답이 옵니다"), *PlayerName(Id), *Usd(Pick));
							}
						}, true)]]];
			}
			const TSharedRef<SWidget> Lead = SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight()[Text(TEXT("2026 기록"), 18, KbuInk, true)]
				+ SVerticalBox::Slot().AutoHeight().Padding(0, 2, 0, 0)[Wrap(Pl_.market.Empty() ? FString(TEXT("자료가 없는 가상 후보입니다")) : KbuToFString(Pl_.market.league + " " + Pl_.market.team), 17, KbuInk, true)]
				+ SVerticalBox::Slot().AutoHeight()[Wrap(KbuToFString(Pl_.market.line), 16, KbuDim)];
			const TSharedRef<SWidget> Aside = SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight()[Text(TEXT("요구 연봉"), 18, KbuInk, true)]
				+ SVerticalBox::Slot().AutoHeight().Padding(0, 2, 0, 8)[Cut(Usd(Want), 26, KbuInk, true)]
				+ SVerticalBox::Slot().AutoHeight()[Pair(TEXT("원화"), TEXT("약 ") + Won(Want))]
				+ SVerticalBox::Slot().AutoHeight()[Pair(TEXT("남은 상한"), Usd(Cap), Cap < Want ? KbuBad : KbuInk)]
				+ SVerticalBox::Slot().AutoHeight()[Pair(TEXT("국적"), Pl_.market.country.empty() ? FString(TEXT("-")) : KbuToFString(Pl_.market.country))]
				+ SVerticalBox::Slot().AutoHeight()[Pair(TEXT("우리 제시"), Before > 0 ? Usd(Before) : FString(TEXT("아직 없음")))];
			return Sheet(Id, Box, Lead, Aside, Shown);
		};
		Rows.Add(MoveTemp(B));
	}

	// 위 칸: 자리, 상한, 교체 횟수
	const auto& R = W.TopRules().roster;
	auto Cell = [](const FString& Name_, const FString& Value, const FLinearColor& Color)
	{
		return SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight()[Text(Name_, 15, KbuDim)]
			+ SVerticalBox::Slot().AutoHeight()[Cut(Value, 22, Color, true)];
	};
	const FString Window = bInSeason ? FString::Printf(TEXT("외국인 %d회, 아시아 %d회"), FMath::Max(0, W.ForeignChangesLeft(Team, false)), FMath::Max(0, W.ForeignChangesLeft(Team, true)))
		: bOpen ? FString(TEXT("8월 15일까지")) : FString(TEXT("12월 10일에 열림"));
	const TSharedRef<SWidget> List = !Rows.IsEmpty() ? Bands(Rows, FString::Printf(TEXT("foreign%d%d%d"), ForeignAsia, PosFilter, ForeignSort), 72)
		: Blank(TEXT("후보가 없습니다"), PosFilter > 0 && AllPool > 0 ? TEXT("포지션을 바꿔 보세요.") : TEXT("12월 10일에 새 후보가 들어옵니다."));
	return Split(SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 12)[MarketTabs()]
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 18, 12)[SNew(SBox).HeightOverride(86)[SNew(SBorder).BorderImage(White()).BorderBackgroundColor(Hex(0xF8FAFB, 0.92f)).VAlign(VAlign_Center).Padding(FMargin(24, 0))[SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().FillWidth(0.9f)[Cell(FString::Printf(TEXT("외국인 (투수 %d)"), Arms), FString::Printf(TEXT("%d / %d명"), Regular, R.foreignMax), Regular < R.foreignMax ? KbuBad : KbuInk)]
				+ SHorizontalBox::Slot().FillWidth(0.8f)[Cell(TEXT("아시아쿼터"), FString::Printf(TEXT("%d / %d명"), Asia, R.asiaQuotaMax), Asia < R.asiaQuotaMax ? KbuBad : KbuInk)]
				+ SHorizontalBox::Slot().FillWidth(0.9f)[Cell(bAsia ? TEXT("아시아 상한") : TEXT("남은 상한"), Usd(Cap), KbuInk)]
				+ SHorizontalBox::Slot().FillWidth(1.3f)[Cell(bInSeason ? TEXT("남은 교체") : TEXT("외국인 시장"), Window, KbuInk)]]]]
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 18, 12)[SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().FillWidth(1.0f)[Strips({FString::Printf(TEXT("미주권 %d"), static_cast<int32>(W.ForeignCandidates(false).size())), FString::Printf(TEXT("아시아권 %d"), static_cast<int32>(W.ForeignCandidates(true).size()))}, ForeignAsia, [this](int32 I) { ForeignAsia = I; ForeignStep = 0; Session->Touch(); })]
				+ SHorizontalBox::Slot().AutoWidth().Padding(0, 0, 8, 0)[PosSpin()]
				+ SHorizontalBox::Slot().AutoWidth()[Spin(TEXT("정렬"), {TEXT("능력"), TEXT("나이"), TEXT("요구 연봉")}, ForeignSort, [this](int32 I) { ForeignSort = I; Session->Touch(); }, false, 96)]]
			+ SVerticalBox::Slot().FillHeight(1.0f)[List],
		Peek(), 860);
}

TSharedRef<SWidget> SKbuUi::Salaries()
{
	const auto F = Session->Franchise();
	const auto& W = World();
	const auto& St = W.State();
	const auto* U = W.User(F->Team());
	std::vector<PlayerId> List;
	bool bTalks = false;
	for (const PlayerId Id : W.OrgPlayers(F->Team()))
	{
		bTalks |= St.people[Id.value].econ.demand > 0;
	}
	const int32 Next = bTalks && St.date.Month() == 1 ? St.date.Year() : St.date.Year() + 1;
	for (const PlayerId Id : W.OrgPlayers(F->Team()))
	{
		const auto& P = St.people[Id.value];
		if (P.status != PlayerStatus::Active || P.developmental || W.Pack().GetPlayer(Id).origin != kbu::domain::Origin::Domestic)
		{
			continue;
		}
		if (bTalks ? P.econ.demand > 0 : !P.econ.contract.Active(Next))
		{
			List.push_back(Id);
		}
	}
	std::sort(List.begin(), List.end(), [&W](PlayerId A, PlayerId B) { return W.Overall(A) > W.Overall(B); });
	TArray<FBand> Rows;
	for (const PlayerId Id : List)
	{
		const auto& E = St.people[Id.value].econ;
		FString Ours_ = E.offer > 0 ? MoneyText(E.offer) : FString();
		for (const auto& [Who, M] : U->offers)
		{
			Ours_ = Who == Id ? MoneyText(M) : Ours_;
		}
		FBand B = Man(Id, false);
		B.Sub += E.arbitration ? TEXT(", 조정 신청") : W.FaEligible(Id) ? TEXT(", FA 자격") : TEXT("");
		B.Guess = E.arbitration ? TEXT("조정 중") : Ours_.IsEmpty() ? TEXT("제시 전") : TEXT("제시함");
		B.GuessInk = E.arbitration ? KbuGold : Ours_.IsEmpty() ? KbuDim : KbuGood;
		B.Note = ShortMoney(E.contract.SalaryFor(E.contract.endYear));
		B.Click = [this] { Jump(TEXT("이 금액을 제시")); };
		B.Look = [this, F, Id, Next, bTalks, Ours_]
		{
			const auto& World_ = World();
			const auto& E = World_.GetPerson(Id).econ;
			const Money Was = E.contract.SalaryFor(E.contract.endYear);
			const Money Fair = World_.FairSalary(Id, Next);
			TSharedRef<SVerticalBox> Box = SNew(SVerticalBox);
			const TSharedRef<SWidget> Now_ = SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight()[Text(TEXT("지금 연봉"), 18, KbuInk, true)]
				+ SVerticalBox::Slot().AutoHeight().Padding(0, 2, 0, 8)[Cut(MoneyText(Was), 28, KbuInk, true)]
				+ SVerticalBox::Slot().AutoHeight()[Pair(TEXT("적정 연봉"), MoneyText(Fair), Fair > Was ? KbuBad : KbuGood)]
				+ SVerticalBox::Slot().AutoHeight()[Pair(TEXT("선수 요구"), E.demand > 0 ? MoneyText(E.demand) : FString(TEXT("아직 없음")))]
				+ SVerticalBox::Slot().AutoHeight()[Pair(TEXT("계약 끝"), FString::Printf(TEXT("%d년"), E.contract.endYear))];
			if (E.arbitration)
			{
				Box->AddSlot().AutoHeight().Padding(0, 14, 0, 0)[Wrap(TEXT("연봉 조정을 신청했습니다. 조정 결과를 기다립니다"), 15, KbuGold, true)];
				return Sheet(Id, Box, nullptr, Now_);
			}
			TArray<Money> Values;
			TArray<FString> Names;
			for (int32 K = 0; K < 5; ++K)
			{
				const double V = bTalks ? FMath::Lerp(static_cast<double>(E.offer), static_cast<double>(E.demand), K / 4.0) : static_cast<double>(Fair) * (0.8 + 0.1 * K);
				Values.Add(bTalks && K == 4 ? E.demand : FMath::Max(RoundTo(V), World_.MinSalary(Next)));
				Names.Add(MoneyText(Values.Last()));
			}
			OfferStep = FMath::Clamp(OfferStep, 0, 4);
			const Money Gap = Values[OfferStep] - Was;
			const FString Than = Gap == 0 || Was <= 0 ? FString(TEXT("지금과 같습니다")) : FString::Printf(TEXT("지금보다 %s %s (%+.1f%%)"), *MoneyText(Gap > 0 ? Gap : -Gap), Gap > 0 ? TEXT("인상") : TEXT("삭감"), 100.0 * Gap / Was);
			Box->AddSlot().AutoHeight()[SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().FillWidth(1.0f).VAlign(VAlign_Center)[Text(Ours_.IsEmpty() ? FString(TEXT("우리 제시액")) : TEXT("이미 제시한 금액: ") + Ours_, 17, KbuInk, true)]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[Text(Than, 17, Gap > 0 ? KbuGood : Gap < 0 ? KbuBad : KbuDim, true)]];
			Box->AddSlot().AutoHeight().Padding(0, 10, 0, 10)[Spin(FString::Printf(TEXT("%d년"), Next), Names, OfferStep, [this](int32 I) { OfferStep = I; Session->Touch(); }, true, 400, nullptr, false, 34)];
			Box->AddSlot().AutoHeight()[SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().FillWidth(1.0f).Padding(0, 0, 6, 0)[Deed(TEXT("이 금액을 제시"), [this, F, Id, Values] { Say(F->Command("offer", {World().Pack().GetPlayer(Id).sourceId, std::to_string(Values[OfferStep])})); }, true)]
				+ SHorizontalBox::Slot().FillWidth(0.6f)[Deed(TEXT("선수 기록"), [this, Id] { OpenPlayer(Id); })]];
			return Sheet(Id, Box, nullptr, Now_);
		};
		Rows.Add(MoveTemp(B));
	}
	return Split(SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 12)[MarketTabs()]
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 18, 14)[Purse()]
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 18, 12)[Wrap(bTalks ? TEXT("협상 중입니다. 요구액에 가까울수록 빨리 끝나고, 마감일까지 못 정하면 구단 제시액으로 계약합니다")
				: TEXT("협상은 12월 1일에 시작합니다. 미리 정한 금액이 첫 제시액이 되고, 정하지 않은 선수는 프런트가 정합니다"), 14, KbuDim)]
			+ SVerticalBox::Slot().FillHeight(1.0f)[Rows.IsEmpty() ? Blank(TEXT("연봉을 정할 선수가 없습니다"), TEXT("내년 계약이 이미 모두 있습니다.")) : Bands(Rows, TEXT("salary"), 68)],
		Peek(), 840);
}

TSharedRef<SWidget> SKbuUi::DraftRoom()
{
	const auto F = Session->Franchise();
	const auto& W = World();
	const auto& St = W.State();
	const auto* U = W.User(F->Team());
	const kbu::calendar::Date Day = W.NextDraftDay();
	std::vector<PlayerId> Pool = W.DraftPool();
	TSharedRef<SVerticalBox> Left = SNew(SVerticalBox);
	Left->AddSlot().AutoHeight().Padding(0, 0, 0, 14)[MarketTabs()];
	if (Pool.empty())
	{
		TArray<FBand> Rows;
		std::vector<PlayerId> Ours_;
		int32 Last = 0;
		for (const PlayerId Id : W.OrgPlayers(F->Team()))
		{
			Last = St.people[Id.value].draftTeam == F->Team() && St.people[Id.value].draftPick > 0 ? FMath::Max(Last, St.people[Id.value].draftYear) : Last;
		}
		for (const PlayerId Id : W.OrgPlayers(F->Team()))
		{
			if (Last > 0 && St.people[Id.value].draftYear == Last && St.people[Id.value].draftTeam == F->Team())
			{
				Ours_.push_back(Id);
			}
		}
		std::sort(Ours_.begin(), Ours_.end(), [&St](PlayerId A, PlayerId B) { return St.people[A.value].draftPick < St.people[B.value].draftPick; });
		for (const PlayerId Id : Ours_)
		{
			FBand B = Man(Id, false);
			B.Lead = FString::Printf(TEXT("%dR"), St.people[Id.value].draftRound);
			B.Note = FString::Printf(TEXT("전체 %d번"), St.people[Id.value].draftPick);
			Rows.Add(MoveTemp(B));
		}
		Left->AddSlot().AutoHeight().Padding(0, 0, 18, 16)[Card(SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight()[Text(TEXT("다음 신인 드래프트"), 14, KbuDim)]
			+ SVerticalBox::Slot().AutoHeight()[Text(DayKo(Day, true), 24, KbuInk, true)]
			+ SVerticalBox::Slot().AutoHeight()[Text(Day - St.date <= 30 ? FString(TEXT("하루를 진행하면 지원자가 공개됩니다")) : FString::Printf(TEXT("%d일 남았습니다. 지원자는 30일 전에 공개됩니다"), Day - St.date), 14, KbuDim)], Hex(0xF8FAFB, 0.90f), FMargin(28, 18))];
		if (!Rows.IsEmpty())
		{
			Left->AddSlot().AutoHeight().Padding(0, 0, 0, 10)[Text(FString::Printf(TEXT("%d년 우리 지명"), Last), 20, KbuInk, true)];
			Left->AddSlot().FillHeight(1.0f)[Bands(Rows, TEXT("picks"), 66)];
		}
		return Split(Left, Rows.IsEmpty() ? Blank(TEXT("아직 우리가 지명한 선수가 없습니다"), TEXT("드래프트가 끝나면 지명한 선수가 여기에 나옵니다.")) : Peek(), 860);
	}
	auto Send = [this, F](const std::vector<PlayerId>& Wish)
	{
		std::vector<std::string> Keys;
		for (const PlayerId Id : Wish)
		{
			Keys.push_back(World().Pack().GetPlayer(Id).sourceId);
		}
		Say(F->Command("draftlist", Keys));
	};
	// 스카우트 순위: 지금 실력과 장래성을 함께 본 우리 구단의 평가 (오차가 있다)
	std::map<uint32, double> Grade;
	for (const PlayerId Id : Pool)
	{
		Grade[Id.value] = W.DraftScout(F->Team(), Id, Day);
	}
	std::sort(Pool.begin(), Pool.end(), [&Grade](PlayerId A, PlayerId B) { return Grade[A.value] != Grade[B.value] ? Grade[A.value] > Grade[B.value] : A < B; });
	std::map<uint32, int32> Scout;
	for (std::size_t K = 0; K < Pool.size(); ++K)
	{
		Scout[Pool[K].value] = static_cast<int32>(K) + 1;
	}
	const std::vector<PlayerId> Wish = U->draftList;
	TArray<FBand> Rows;
	if (DraftKind == 0)
	{
		for (const PlayerId Id : Pool)
		{
			const auto& Pl = W.Pack().GetPlayer(Id);
			using kbu::domain::EntryPath;
			FBand B = Man(Id, false);
			const bool bIn = std::find(Wish.begin(), Wish.end(), Id) != Wish.end();
			B.Lead = FString::FromInt(Scout[Id.value]);
			B.Sub += Pl.entryPath == EntryPath::HighSchool ? TEXT(", 고졸") : Pl.entryPath == EntryPath::College ? TEXT(", 대졸") : Pl.entryPath == EntryPath::Overseas ? TEXT(", 해외") : TEXT(", 독립");
			B.Note = FString::Printf(TEXT("%.0fcm %.0fkg"), static_cast<double>(Pl.heightCm), static_cast<double>(Pl.weightKg));
			const FString Deed_ = bIn ? TEXT("희망 순서에서 빼기") : TEXT("희망 순서에 넣기");
			TFunction<void()> Put = [Send, Wish, Id]
			{
				std::vector<PlayerId> More = Wish;
				Toggle(More, Id, 200);
				Send(More);
			};
			B.Click = [this, Deed_] { Jump(Deed_); };
			B.Look = [this, Id, Put, Deed_, Rank = Scout[Id.value], Body_ = B.Note, From = B.Sub]
			{
				const int32 Cut_ = From.Find(TEXT(", "), ESearchCase::CaseSensitive, ESearchDir::FromEnd);
				const auto& One = World().Pack().GetPlayer(Id);
				using kbu::domain::Hand;
				return Sheet(Id, SNew(SHorizontalBox)
						+ SHorizontalBox::Slot().FillWidth(1.0f).Padding(0, 0, 6, 0)[Deed(Deed_, Put, true)]
						+ SHorizontalBox::Slot().FillWidth(0.6f)[Deed(TEXT("선수 기록"), [this, Id] { OpenPlayer(Id); })],
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().FillWidth(1.0f)[Stat(FString::Printf(TEXT("%d위"), Rank), TEXT("스카우트 순위"), 30)]
					+ SHorizontalBox::Slot().FillWidth(1.0f)[Stat(From.Mid(Cut_ + 2), TEXT("출신"), 30)]
					+ SHorizontalBox::Slot().FillWidth(1.4f)[Stat(Body_, TEXT("체격"), 30)],
					SNew(SVerticalBox)
						+ SVerticalBox::Slot().AutoHeight()[Text(TEXT("나이"), 18, KbuInk, true)]
						+ SVerticalBox::Slot().AutoHeight().Padding(0, 2, 0, 8)[Text(FString::Printf(TEXT("%d세"), World().Age(Id, World().State().year)), 26, KbuInk, true)]
						+ SVerticalBox::Slot().AutoHeight()[Pair(TEXT("던지는 손"), One.throws == Hand::Left ? TEXT("왼손") : TEXT("오른손"))]
						+ SVerticalBox::Slot().AutoHeight()[One.CanPitch() ? Pair(TEXT("직구"), FString::Printf(TEXT("%.0fkm/h"), One.fastballKmh)) : Pair(TEXT("포지션"), PosText(One))]);
			};
			B.bPick = bIn;
			Rows.Add(MoveTemp(B));
		}
	}
	else
	{
		for (std::size_t K = 0; K < Wish.size(); ++K)
		{
			FBand B = Man(Wish[K], false);
			B.Lead = FString::FromInt(static_cast<int32>(K) + 1);
			B.Note = Scout.count(Wish[K].value) ? FString::Printf(TEXT("스카우트 %d위"), Scout[Wish[K].value]) : FString();
			if (K > 0)
			{
				B.Button = TEXT("위로");
				B.Run = [Send, Wish, K]
				{
					std::vector<PlayerId> More = Wish;
					std::swap(More[K], More[K - 1]);
					Send(More);
				};
			}
			Rows.Add(MoveTemp(B));
		}
	}
	Left->AddSlot().AutoHeight().Padding(0, 0, 0, 8)[Strips({FString::Printf(TEXT("지원자 %d"), static_cast<int32>(Pool.size())), FString::Printf(TEXT("희망 순서 %d"), static_cast<int32>(Wish.size()))}, DraftKind, [this](int32 I) { DraftKind = I; Session->Touch(); })];
	Left->AddSlot().AutoHeight().Padding(0, 0, 18, 12)[Wrap(DraftKind == 0 ? TEXT("지명일은 ") + DayKo(Day, true) + TEXT("입니다. 연노란 줄은 희망 순서에 넣은 선수입니다") : FString(TEXT("우리 차례에 남아 있는 첫 선수를 지명합니다. 목록이 끝나면 스카우트 순위대로 지명합니다")), 14, KbuDim)];
	Left->AddSlot().FillHeight(1.0f)[Rows.IsEmpty() ? Blank(TEXT("희망 순서가 비어 있습니다"), TEXT("지원자에서 선수를 고르면 이 순서대로 지명합니다.")) : Bands(Rows, DraftKind == 0 ? TEXT("pool") : TEXT("wish"), 64)];
	return Split(Left, Peek(), 900);
}

// ---------------------------------------------------------------- 조작 안내

// 설정 화면. 위쪽 분류를 LB RB 로 넘긴다. 첫 화면, 구단 운영, 경기 중에 함께 쓴다
TSharedRef<SWidget> SKbuUi::Help()
{
	UKbuSession* S = Session;
	const bool bClub = !bHelp && S->Franchise().IsValid();
	TArray<FString> Kinds = {TEXT("경기 방식"), TEXT("화면과 소리"), TEXT("조작 안내")};
	if (bClub)
	{
		Kinds.Add(TEXT("저장"));
	}
	SetKind = FMath::Clamp(SetKind, 0, Kinds.Num() - 1);
	TSharedRef<SHorizontalBox> Tabs = SNew(SHorizontalBox);
	for (int32 I = 0; I < Kinds.Num(); ++I)
	{
		Tabs->AddSlot().AutoWidth().Padding(0, 0, 4, 0)[SNew(SBox).HeightOverride(52)[Strip(Kinds[I], [this, I] { SetKind = I; Session->Touch(); }, I == SetKind, false, 16)]];
	}
	TSharedRef<SVerticalBox> Top = SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight()[SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().FillWidth(1.0f)[Text(TEXT("설정"), 30, KbuInk, true)]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[bHelp && S->Match() ? Press(TEXT("경기로 돌아가기"), [this] { ShowHelp(false); }, true, 15) : SNullWidget::NullWidget]]
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 12, 0, 18)[Tabs];
	const TArray<TPair<EKbuPad, FString>> More = {{EKbuPad::Next, TEXT("분류")}};
	if (SetKind == 3)
	{
		const auto F = S->Franchise();
		auto Row = [this](const FString& Name, const FString& Why, TFunction<void()> Run, bool bStart)
		{
			return Band(SNew(SVerticalBox)
				+ SVerticalBox::Slot().FillHeight(1.0f).VAlign(VAlign_Bottom).Padding(28, 0)[Text(Name, 24, KbuInk, true)]
				+ SVerticalBox::Slot().FillHeight(1.0f).VAlign(VAlign_Top).Padding(28, 2)[Text(Why, 17, KbuDim)], 112, false, MoveTemp(Run), Name, nullptr, bStart);
		};
		Top->AddSlot().AutoHeight().Padding(0, 0, 0, 6)[Row(TEXT("저장"), TEXT("지금까지의 시즌을 저장하고 계속합니다"), [S, F] { F->Save(S->Message); S->Touch(); }, true)];
		Top->AddSlot().AutoHeight()[Row(TEXT("저장하고 첫 화면"), TEXT("저장한 뒤 첫 화면으로 나갑니다"), [S] { S->CloseFranchise(); }, false)];
		const auto& W = World();
		const FKbuSaveInfo Last = FKbuFranchise::Peek(F->SaveFile());
		Art = TEXT("metal.jpg");
		return Full(Split(Top, SNew(SBox).Padding(FMargin(0, 130, 0, 0)).VAlign(VAlign_Top)[Paper(SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight()[SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth().Padding(0, 0, 24, 0)[Badge(F->Team(), 84)]
				+ SHorizontalBox::Slot().FillWidth(1.0f).VAlign(VAlign_Center)[Text(TeamName(F->Team()), 32, KbuInk, true)]]
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 22, 0, 18)[Rule(Hex(KbuNavy), 2)]
			+ SVerticalBox::Slot().AutoHeight()[Stat(DayKo(W.State().date, true), TEXT("시즌 날짜"), 26)]
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 18, 0, 0)[Stat(Last.bGood ? Last.Saved : FString(TEXT("아직 없음")), TEXT("마지막 저장"), 26)]
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 20, 0, 16)[Rule(Hex(0xCFD5DB))]
			+ SVerticalBox::Slot().AutoHeight()[Wrap(TEXT("날짜를 넘기면 한 달마다, 그리고 큰 일정이 지날 때 저절로도 저장합니다. 첫 화면의 '저장한 구단'에서 전 저장으로 되돌릴 수 있습니다."), 18, KbuDim)])], 980), More);
	}
	if (SetKind < 2)
	{
		Top->AddSlot().AutoHeight()[Settings(SetKind)];
		Art = TEXT("metal.jpg");
		return Full(Split(Top, SNew(SBox).Padding(FMargin(0, 130, 0, 0))[Peek()], 980), More);
	}
	// 글쇠 이름은 네모 안에, 말로 된 조작은 글자로
	auto Caps = [](const FString& Line) -> TSharedRef<SWidget>
	{
		TArray<FString> Parts;
		Line.ParseIntoArray(Parts, TEXT(", "));
		if (Parts.Num() == 1 && Parts[0] != TEXT("스페이스") && Parts[0][0] >= 0x3000)
		{
			return Wrap(Line, 17, KbuInk, true);
		}
		TSharedRef<SWrapBox> Box = SNew(SWrapBox).UseAllottedSize(true).InnerSlotPadding(FVector2D(6, 6));
		for (const FString& One : Parts)
		{
			const bool bKey = One == TEXT("스페이스") || One[0] < 0x3000;
			Box->AddSlot().VAlign(VAlign_Center)[bKey
				? StaticCastSharedRef<SWidget>(SNew(SBox).MinDesiredWidth(38).HeightOverride(38)[SNew(SBorder).BorderImage(White()).BorderBackgroundColor(Hex(KbuNavy)).HAlign(HAlign_Center).VAlign(VAlign_Center).Padding(FMargin(7, 0))[Text(One, 16, FLinearColor::White, true)]])
				: Wrap(One, 17, KbuInk, true)];
		}
		return Box;
	};
	auto Keys = [this, &Caps](const TCHAR* Title, const TArray<TArray<FString>>& Lines)
	{
		TSharedRef<SVerticalBox> Rows = SNew(SVerticalBox);
		auto Row = [&Rows, &Caps](const TArray<FString>& L, bool bHead)
		{
			TSharedRef<SHorizontalBox> Cells = SNew(SHorizontalBox);
			for (int32 I = 0; I < 3; ++I)
			{
				Cells->AddSlot().FillWidth(I == 0 ? 0.95f : 1.1f).VAlign(VAlign_Center).Padding(0, 0, 8, 0)[bHead || I == 0 || L[I] == TEXT("-") ? Wrap(L[I], bHead ? 16 : 17, bHead ? KbuDim : KbuInk) : Caps(L[I])];
			}
			Rows->AddSlot().AutoHeight()[SNew(SBox).MinDesiredHeight(bHead ? 40 : 92)[Cells]];
			Rows->AddSlot().AutoHeight()[Rule(bHead ? Hex(KbuNavy) : Hex(0xDDE2E7), bHead ? 2 : 1)];
		};
		Row({TEXT("할 일"), TEXT("키보드·마우스"), TEXT("게임패드")}, true);
		for (const TArray<FString>& L : Lines)
		{
			Row(L, false);
		}
		return Paper(SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 6)[Text(Title, 26, KbuInk, true)]
			+ SVerticalBox::Slot().AutoHeight()[Rows], FMargin(28, 18, 12, 16));
	};
	TArray<TArray<FString>> Pitch;
	const bool bClassic = S->PitchKind == 3;
	Pitch.Add({TEXT("던질 곳 정하기"), TEXT("마우스 움직이기"), TEXT("왼쪽 스틱")});
	Pitch.Add({bClassic ? TEXT("구종 고르고 던지기") : TEXT("구종 고르기"), TEXT("W, A, S, D, Z, X, C"), TEXT("Y, X, B, RB, LB, RT, LT")});
	if (S->PitchKind == 0)
	{
		Pitch.Add({TEXT("미터 시작"), TEXT("스페이스"), TEXT("A")});
		Pitch.Add({TEXT("초록 칸에 멈추기"), TEXT("스페이스"), TEXT("A")});
	}
	else if (S->PitchKind == 1)
	{
		Pitch.Add({TEXT("미터 시작"), TEXT("스페이스"), TEXT("A")});
		Pitch.Add({TEXT("초록 칸에서 멈추기 (힘)"), TEXT("스페이스"), TEXT("A")});
		Pitch.Add({TEXT("파란 칸에서 멈추기 (정확도)"), TEXT("스페이스"), TEXT("A")});
	}
	else if (S->PitchKind == 2)
	{
		Pitch.Add({TEXT("모양 따라 그리기"), TEXT("왼쪽 버튼을 누른 채 마우스로 그리기"), TEXT("오른쪽 스틱")});
		Pitch.Add({TEXT("던지기 (아래 고리가 맞을 때)"), TEXT("누른 채 아래로 당기기"), TEXT("오른쪽 스틱을 아래로")});
	}
	Pitch.Add({TEXT("전력 투구"), TEXT("F"), TEXT("왼쪽 스틱 누르기")});
	Pitch.Add({TEXT("AI 추천 투구"), TEXT("R"), TEXT("오른쪽 스틱 누르기")});

	TArray<TArray<FString>> Bat;
	if (S->BatKind == 1)
	{
		Bat.Add({TEXT("공을 따라가기"), TEXT("마우스 움직이기"), TEXT("왼쪽 스틱")});
		Bat.Add({TEXT("파워 스윙"), TEXT("A"), TEXT("X")});
		Bat.Add({TEXT("일반 스윙"), TEXT("S"), TEXT("B")});
		Bat.Add({TEXT("컨택 스윙"), TEXT("D"), TEXT("RB")});
	}
	else
	{
		Bat.Add({TEXT("스윙"), TEXT("스페이스"), TEXT("A")});
		Bat.Add({TEXT("스윙 바꾸기"), TEXT("1, 2, 3"), TEXT("-")});
		if (S->BatKind == 2)
		{
			Bat.Add({TEXT("노리는 칸 (왼쪽·가운데·오른쪽)"), TEXT("←, ↑, →"), TEXT("십자 버튼")});
		}
	}
	Bat.Add({TEXT("공 지켜보기"), TEXT("아무것도 누르지 않기"), TEXT("같음")});
	Bat.Add({TEXT("번트 (마우스로 방향)"), TEXT("F"), TEXT("왼쪽 스틱 누르기")});
	Bat.Add({TEXT("AI 에게 맡기기"), TEXT("R"), TEXT("오른쪽 스틱 누르기")});

	const TArray<TArray<FString>> Rest = {{TEXT("메뉴 조작"), TEXT("방향키, Enter, Esc"), TEXT("십자 버튼, A, B")}, {TEXT("작전 창"), TEXT("Tab"), TEXT("보기 버튼")}, {TEXT("목록에서 고르기"), TEXT("↑, ↓, Enter, 마우스"), TEXT("십자 버튼, A")},
		{TEXT("경기 메뉴 (멈추기)"), TEXT("Esc, P"), TEXT("메뉴 버튼")}, {TEXT("화면 시점 바꾸기"), TEXT("V"), TEXT("-")}, {TEXT("다음 타석 (관전)"), TEXT("스페이스"), TEXT("A")}, {TEXT("다시보기 닫기"), TEXT("아무 조작 키"), TEXT("아무 버튼")}};
	Top->AddSlot().AutoHeight().Padding(0, 0, 0, 12)[Text(TEXT("'경기 방식'에서 고른 투구·타격 방식에 맞춘 조작입니다"), 16, KbuDim)];
	Top->AddSlot().AutoHeight()[SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().FillWidth(1.0f).Padding(0, 0, 18, 0)[Keys(TEXT("투구"), Pitch)]
		+ SHorizontalBox::Slot().FillWidth(1.0f).Padding(0, 0, 18, 0)[Keys(TEXT("타격"), Bat)]
		+ SHorizontalBox::Slot().FillWidth(1.0f)[Keys(TEXT("경기 중"), Rest)]];
	Art = TEXT("metal.jpg");
	return Full(Top, More);
}

// ---------------------------------------------------------------- 저장 목록

TSharedRef<SWidget> SKbuUi::Saves()
{
	UKbuSession* S = Session;
	TSharedRef<SVerticalBox> Box = SNew(SVerticalBox);
	for (const FString& File : S->SaveFiles())
	{
		const FKbuSaveInfo Info = FKbuFranchise::Peek(S->SavePath(File));
		const bool bOpen = Managing == File;
		if (!bOpen && S->SaveFiles().Contains(Managing)) // 관리 중에는 그 구단만 보여 준다
		{
			continue;
		}
		const FString Base = FPaths::GetBaseFilename(File);
		const FString Name = Info.bGood && !Info.Team.IsEmpty() ? Info.Team : Base;
		Box->AddSlot().AutoHeight().Padding(0, 0, 0, 4)[Band(SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(16, 0, 0, 0)[SNew(SBox).WidthOverride(62)[Badge(TeamByName(Info.Team), 44)]]
			+ SHorizontalBox::Slot().FillWidth(1.0f).VAlign(VAlign_Center).Padding(16, 0)[SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight()[Cut(Name, 20, KbuInk, true)]
				+ SVerticalBox::Slot().AutoHeight()[Cut(Info.bGood ? Info.Date + TEXT(", ") + Base : FString(TEXT("읽을 수 없습니다")), 13, KbuDim)]]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0, 0, 18, 0)[Text(Info.bGood ? Info.Saved + TEXT(" 저장") : FString(), 15, KbuDim)]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0, 0, 14, 0)[SNew(SBox).HeightOverride(40)[Press(bOpen ? TEXT("목록으로") : TEXT("관리"), [this, File, bOpen] { Managing = bOpen ? FString() : File; bAskDelete = false; Session->Touch(); }, bOpen, 13)]],
			80, false, [S, File] { S->OpenFranchise(File); }, File)];
		if (!bOpen)
		{
			continue;
		}
		TSharedRef<SVerticalBox> Inside = SNew(SVerticalBox);
		Inside->AddSlot().AutoHeight().Padding(0, 0, 0, 8)[Wrap(TEXT("전 저장으로 되돌리면 지금 저장과 자리를 바꿉니다. 다시 누르면 원래대로 돌아옵니다"), 13, KbuDim)];
		bool bAny = false;
		for (int32 I = 1; I <= FKbuFranchise::Backups; ++I)
		{
			const FKbuSaveInfo Old = FKbuFranchise::Peek(S->SavePath(File), I);
			if (!Old.bGood)
			{
				continue;
			}
			bAny = true;
			Inside->AddSlot().AutoHeight().HAlign(HAlign_Left).Padding(0, 2)[Press(FString::Printf(TEXT("%s 로 되돌리기 (%s 저장)"), *Old.Date, *Old.Saved), [this, S, File, I]
				{
					FKbuFranchise::SwapBackup(S->SavePath(File), I, S->Message);
					S->Touch();
				}, false, 13)];
		}
		if (!bAny)
		{
			Inside->AddSlot().AutoHeight()[Text(TEXT("전 저장이 없습니다"), 13, KbuDim)];
		}
		TSharedRef<SHorizontalBox> Drop = SNew(SHorizontalBox);
		if (!bAskDelete)
		{
			Drop->AddSlot().AutoWidth()[Press(TEXT("이 구단 지우기"), [this] { bAskDelete = true; Session->Touch(); }, false, 13)];
		}
		else
		{
			Drop->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(0, 0, 14, 0)[Text(TEXT("전 저장까지 모두 지웁니다. 되돌릴 수 없습니다"), 14, KbuBad, true)];
			Drop->AddSlot().AutoWidth().Padding(0, 0, 6, 0)[Press(TEXT("취소"), [this] { bAskDelete = false; Session->Touch(); }, false, 13)];
			Drop->AddSlot().AutoWidth()[Press(TEXT("지운다"), [this, S, File]
				{
					bAskDelete = false;
					Managing.Reset();
					FKbuFranchise::Remove(S->SavePath(File), S->Message);
					S->Touch();
				}, true, 13)];
		}
		Inside->AddSlot().AutoHeight().Padding(0, 12, 0, 0)[Drop];
		Box->AddSlot().AutoHeight().Padding(0, 0, 0, 10)[Card(Inside, Hex(0xFCFDFD), FMargin(26, 16))];
	}
	return Box;
}

// ---------------------------------------------------------------- 선수의 연도별 기록

TSharedRef<SWidget> SKbuUi::Career()
{
	using namespace kbu::domain;
	const auto& W = World();
	const auto& Pl = W.Pack().GetPlayer(Selected);
	const auto& P = W.GetPerson(Selected);
	const bool bPitcher = Pl.role == RegisteredRole::Pitcher;
	const std::vector<FKbuYearLine> Lines = Session->Franchise()->Career(Selected);
	std::map<int32, int32> Ovr;
	for (const auto& O : P.ovrHistory)
	{
		Ovr[O.year] = O.ovr;
	}
	if (P.status != kbu::universe::PlayerStatus::Retired && !Ovr.count(W.State().year))
	{
		Ovr[W.State().year] = W.Overall(Selected);
	}
	std::set<int32> Years;
	for (const auto& [Y, O] : Ovr)
	{
		Years.insert(Y);
	}
	for (const auto& L : Lines)
	{
		Years.insert(L.Year);
	}
	auto N = [](int32 V) { return FString::FromInt(V); };
	auto D = [](double V, int32 Digits) { V = FMath::Abs(V) < 0.5 * FMath::Pow(10.0, -Digits) ? 0.0 : V; return FString::Printf(TEXT("%.*f"), Digits, V); };
	auto Stats = [&](const kbu::stats::BattingStats& B, const kbu::stats::PitchingStats& Q, double Rate, double War) -> TArray<FString>
	{
		return bPitcher ? TArray<FString>{N(Q.g), N(Q.gs), IpKo(Q), N(Q.w), N(Q.l), N(Q.sv), N(Q.hld), Q.outs > 0 ? D(Q.Era(), 2) : TEXT("-"), N(Q.so), N(Q.bb + Q.ibb), Rate >= 0.0 ? D(Rate, 2) : TEXT(""), D(War, 1)}
						: TArray<FString>{N(B.g), N(B.pa), D(B.Avg(), 3), N(B.h), N(B.hr), N(B.rbi), N(B.sb), D(B.Obp(), 3), D(B.Slg(), 3), D(B.Ops(), 3), Rate >= 0.0 ? D(Rate, 0) : TEXT(""), D(War, 1)};
	};
	TArray<FRow> Rows;
	kbu::stats::BattingStats Bat[2];
	kbu::stats::PitchingStats Pit[2];
	double War[2] = {};
	int32 Seasons[2] = {};
	// 운영을 시작하기 전의 실제 연도별 기록
	const auto& Real = Session->Franchise()->RealYears();
	for (const auto& L : Real.Of(Selected, bPitcher))
	{
		const auto& B = L.line.bat;
		const auto& Q = L.line.pit;
		FRow R;
		R.Cells = {N(L.year), TEXT(""), TEXT("실제"), KbuToFString(Real.teams[L.team])};
		R.Cells.Append(bPitcher ? TArray<FString>{N(Q.g), TEXT("-"), IpKo(Q), N(Q.w), N(Q.l), N(Q.sv), N(Q.hld), Q.outs > 0 ? D(Q.Era(), 2) : TEXT("-"), N(Q.so), N(Q.bb)}
								: TArray<FString>{N(B.g), N(B.pa), D(B.Avg(), 3), N(B.h), N(B.hr), N(B.rbi), N(B.sb), L.runs ? D(B.Obp(), 3) : TEXT("-"), D(B.Slg(), 3), L.runs ? D(B.Ops(), 3) : TEXT("-")});
		Rows.Add(MoveTemp(R));
	}
	for (const int32 Y : Years)
	{
		bool bFirst = true;
		for (const auto& L : Lines)
		{
			if (L.Year != Y)
			{
				continue;
			}
			const double Mine = bPitcher ? L.PitWar : L.BatWar;
			FRow R;
			R.Cells = {bFirst ? N(Y) : FString(), bFirst && Ovr.count(Y) ? N(Ovr[Y]) : FString(), L.League == 0 ? TEXT("1군") : TEXT("퓨처스"), L.Team.IsValid() ? KbuToFString(W.Pack().GetTeam(L.Team).shortName) : TEXT("-")};
			R.Cells.Append(Stats(L.Bat, L.Pit, bPitcher ? L.Fip : L.Wrc, Mine));
			if (L.League != 0)
			{
				R.Color = KbuDim;
			}
			Rows.Add(MoveTemp(R));
			Bat[L.League].Add(L.Bat);
			Pit[L.League].Add(L.Pit);
			War[L.League] += Mine;
			++Seasons[L.League];
			bFirst = false;
		}
		if (bFirst)
		{
			FRow R;
			R.Cells = {N(Y), Ovr.count(Y) ? N(Ovr[Y]) : FString(), TEXT("기록 없음")};
			R.Color = KbuDim;
			Rows.Add(MoveTemp(R));
		}
	}
	for (int32 I = 0; I < 2; ++I)
	{
		if (Seasons[I] > 0)
		{
			FRow R;
			R.Cells = {TEXT("통산"), TEXT(""), I == 0 ? TEXT("1군") : TEXT("퓨처스"), FString::Printf(TEXT("%d시즌"), Seasons[I])};
			R.Cells.Append(Stats(Bat[I], Pit[I], -1.0, War[I]));
			R.bSum = true;
			Rows.Add(MoveTemp(R));
		}
	}
	// 운영을 시작하기 전의 실제 기록까지 더한 통산. 실제 자료에 없는 항목은 비운다
	const kbu::universe::CareerLine Whole = Session->Franchise()->Desk().Career(Selected);
	const bool bReal = bPitcher ? Whole.pit.g > Pit[0].g : Whole.bat.g > Bat[0].g;
	if (bReal)
	{
		const auto& B = Whole.bat;
		const auto& Q = Whole.pit;
		FRow R;
		R.Cells = {TEXT("KBO"), TEXT(""), TEXT("통산"), TEXT("전체")};
		R.Cells.Append(bPitcher ? TArray<FString>{N(Q.g), TEXT("-"), IpKo(Q), N(Q.w), N(Q.l), N(Q.sv), N(Q.hld), Q.outs > 0 ? D(Q.Era(), 2) : TEXT("-"), N(Q.so), N(Q.bb + Q.ibb)}
								: TArray<FString>{N(B.g), N(B.pa), D(B.Avg(), 3), N(B.h), N(B.hr), N(B.rbi), N(B.sb), TEXT("-"), D(B.Slg(), 3), TEXT("-")});
		R.bSum = true;
		Rows.Add(MoveTemp(R));
	}
	TArray<FColumn> Columns = {{TEXT("연도"), 70}, {TEXT("OVR"), 60}, {TEXT("리그"), 76}, {TEXT("구단"), 116}};
	const TArray<FString> Names = bPitcher ? TArray<FString>{TEXT("경기"), TEXT("선발"), TEXT("이닝"), TEXT("승"), TEXT("패"), TEXT("세"), TEXT("홀"), TEXT("평균자책"), TEXT("탈삼진"), TEXT("볼넷"), TEXT("FIP"), TEXT("WAR")}
										   : TArray<FString>{TEXT("경기"), TEXT("타석"), TEXT("타율"), TEXT("안타"), TEXT("홈런"), TEXT("타점"), TEXT("도루"), TEXT("출루"), TEXT("장타"), TEXT("OPS"), TEXT("wRC+"), TEXT("WAR")};
	for (const FString& Name : Names)
	{
		Columns.Add({Name, Name.Len() >= 4 ? (bPitcher ? 94.0f : 74.0f) : Name == TEXT("이닝") ? 78.0f : Name == TEXT("탈삼진") ? 74.0f : Name == TEXT("타율") || Name == TEXT("출루") || Name == TEXT("장타") || Name == TEXT("OPS") ? 70.0f : Name.Len() == 1 ? 44.0f : 60.0f});
	}
	TSharedRef<SVerticalBox> Box = SNew(SVerticalBox);
	Box->AddSlot().AutoHeight().Padding(0, 0, 18, 8)[Wrap(bReal ? TEXT("'실제'는 구단 운영을 시작하기 전의 진짜 KBO 1군 기록입니다. 짙은 줄은 모두 더한 통산입니다") : TEXT("이 구단 운영을 시작한 해부터 나옵니다. 지난해 OVR 은 시즌이 끝났을 때의 값입니다"), 13, KbuDim)];
	TArray<FString> Prizes;
	for (const auto& A : W.State().awards)
	{
		if (A.player == Selected && A.league == 0)
		{
			Prizes.Add(FString::Printf(TEXT("%d %s%s"), A.year, *KbuToFString(std::string(kbu::universe::AwardTypeKo(A.type))), A.type == kbu::universe::AwardType::Title ? *(TEXT(" ") + KbuToFString(std::string(kbu::universe::TitleKo(A.key)))) : TEXT("")));
		}
	}
	if (!Prizes.IsEmpty())
	{
		Box->AddSlot().AutoHeight().Padding(0, 0, 0, 8)[SNew(STextBlock).Text(FText::FromString(TEXT("수상: ") + FString::Join(Prizes, TEXT(", ")))).Font(Font(14)).ColorAndOpacity(KbuInk).AutoWrapText(true)];
	}
	Box->AddSlot().AutoHeight()[SNew(SBox).HeightOverride(FMath::Min(Rows.Num() * 52.0f + 44.0f, 570.0f))[Table(Columns, Rows, -1.0f, TEXT("career"), 48)]];
	{
		const auto& B = bReal ? Whole.bat : Bat[0];
		const auto& Q = bReal ? Whole.pit : Pit[0];
		const TArray<TPair<FString, FString>> Big = bPitcher
			? TArray<TPair<FString, FString>>{{N(Q.g), TEXT("경기")}, {N(Q.w), TEXT("승")}, {N(Q.sv), TEXT("세이브")}, {IpKo(Q), TEXT("이닝")}, {N(Q.so), TEXT("탈삼진")}, {Q.outs > 0 ? D(Q.Era(), 2) : TEXT("-"), TEXT("평균자책")}}
			: TArray<TPair<FString, FString>>{{N(B.g), TEXT("경기")}, {N(B.h), TEXT("안타")}, {N(B.hr), TEXT("홈런")}, {N(B.rbi), TEXT("타점")}, {N(B.sb), TEXT("도루")}, {B.pa > 0 ? D(B.Avg(), 3) : TEXT("-"), TEXT("타율")}};
		TSharedRef<SHorizontalBox> Line = SNew(SHorizontalBox);
		for (const auto& [Value, Name] : Big)
		{
			Line->AddSlot().FillWidth(1.0f)[Stat(Value, Name, 32)];
		}
		Box->AddSlot().AutoHeight().Padding(0, 24, 18, 0)[Card(SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 12)[Text(bReal ? TEXT("KBO 1군 통산") : TEXT("1군 통산"), 20, KbuInk, true)]
			+ SVerticalBox::Slot().AutoHeight()[Line], Hex(0xF8FAFB, 0.92f), FMargin(28, 22))];
	}
	return Box;
}

TSharedRef<SWidget> SKbuUi::Splits()
{
	using kbu::stats::Split;
	using kbu::stats::SplitLine;
	const TSharedRef<SWidget> Bar = YearBar();
	const bool bPitcher = World().Pack().GetPlayer(Selected).role == kbu::domain::RegisteredRole::Pitcher;
	const auto* R = Session->Franchise()->Report(StatYear, StatLeague).Find(Selected);
	TArray<FRow> Rows;
	if (R)
	{
		const auto& Parts = bPitcher ? R->pitSplits : R->batSplits;
		auto Add = [&Rows](const FString& Name, const SplitLine& L, const FLinearColor& Color = KbuInk)
		{
			if (L.pa == 0)
			{
				return;
			}
			auto N = [](int32 V) { return FString::FromInt(V); };
			auto D = [](double V, bool bAny) { return bAny ? FString::Printf(TEXT("%.3f"), V) : FString(TEXT("-")); };
			FRow Row;
			Row.Cells = {Name, N(L.pa), D(L.Avg(), L.ab > 0), D(L.Obp(), true), D(L.Slg(), L.ab > 0), D(L.Obp() + L.Slg(), L.ab > 0), N(L.h), N(L.d2 + L.d3), N(L.hr), N(L.rbi), N(L.bb), N(L.so)};
			Row.Color = Color;
			Rows.Add(MoveTemp(Row));
		};
		auto Head = [&Rows](const TCHAR* Name)
		{
			FRow Row;
			Row.Cells = {Name};
			Row.Color = KbuDim;
			Rows.Add(MoveTemp(Row));
		};
		auto At = [&Parts](Split S) -> const SplitLine& { return Parts[static_cast<std::size_t>(S)]; };
		SplitLine All = At(Split::Home);
		All.Add(At(Split::Away));
		Add(TEXT("전체"), All, KbuGold);
		Head(TEXT("구장"));
		Add(TEXT("홈 경기"), At(Split::Home));
		Add(TEXT("원정 경기"), At(Split::Away));
		Head(TEXT("상대"));
		Add(bPitcher ? TEXT("왼손 타자") : TEXT("왼손 투수"), At(Split::VsLeft));
		Add(bPitcher ? TEXT("오른손 타자") : TEXT("오른손 투수"), At(Split::VsRight));
		Head(TEXT("주자"));
		Add(TEXT("득점권"), At(Split::RunnersInScoringPosition));
		Add(TEXT("주자 없음"), At(Split::BasesEmpty));
		const TTuple<const TCHAR*, Split, Split> Groups[] = {{TEXT("이닝"), Split::Inning1To3, Split::MonthFirst}, {TEXT("월"), Split::MonthFirst, Split::CountFirst}, {TEXT("볼카운트"), Split::CountFirst, Split::Count}};
		for (const auto& [Name, From, Until] : Groups)
		{
			Head(Name);
			for (std::size_t I = static_cast<std::size_t>(From); I < static_cast<std::size_t>(Until); ++I)
			{
				Add(KbuToFString(kbu::stats::SplitName(I)), Parts[I]);
			}
		}
	}
	TSharedRef<SVerticalBox> Box = SNew(SVerticalBox);
	Box->AddSlot().AutoHeight().Padding(0, 0, 0, 8)[Text(Rows.IsEmpty() ? TEXT("이 시즌에는 기록이 없습니다") : bPitcher ? TEXT("타자가 이 투수를 상대로 낸 성적입니다 (낮을수록 좋습니다)") : TEXT("정규시즌 기록입니다"), 14, KbuDim)];
	Box->AddSlot().FillHeight(1.0f)[Table({{TEXT("상황"), 130}, {TEXT("타석"), 56}, {bPitcher ? TEXT("피안타율") : TEXT("타율"), 76}, {TEXT("출루"), 64}, {TEXT("장타"), 64}, {TEXT("OPS"), 64}, {TEXT("안타"), 54}, {TEXT("2·3루타"), 72}, {TEXT("홈런"), 54}, {TEXT("타점"), 54}, {TEXT("볼넷"), 54}, {TEXT("삼진"), 54}}, Rows, -1.0f, TEXT("splits"), 44)];
	return SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 6)[Bar]
		+ SVerticalBox::Slot().FillHeight(1.0f)[Box];
}

TSharedRef<SWidget> SKbuUi::Fielding()
{
	const TSharedRef<SWidget> Bar = YearBar();
	const auto& W = World();
	const auto* R = Session->Franchise()->Report(StatYear, StatLeague).Find(Selected);
	TSharedRef<SVerticalBox> Box = SNew(SVerticalBox);
	auto Innings = [](int32 Outs) { return FString::Printf(TEXT("%d%s"), Outs / 3, Outs % 3 == 0 ? TEXT("") : Outs % 3 == 1 ? TEXT("⅓") : TEXT("⅔")); };
	if (!R || R->fld.TotalOuts() == 0)
	{
		Box->AddSlot().AutoHeight()[Text(TEXT("이 시즌에는 수비 기록이 없습니다"), 16, KbuDim)];
	}
	else
	{
		const auto& G = R->fld;
		const int32 Tries = G.po + G.a + G.e;
		TArray<FRow> Rows;
		for (std::size_t I = 0; I + 1 < kbu::domain::kPositionCount; ++I)
		{
			if (G.games[I] > 0)
			{
				FRow Row;
				Row.Cells = {PosKo[I], FString::FromInt(G.games[I]), Innings(G.outs[I]), FString::FromInt(G.chances[I]), FString::Printf(TEXT("%+.1f"), G.oaa[I]), W.Pack().GetPlayer(Selected).positionSkill[I] > 0 ? FString::FromInt(W.Pack().GetPlayer(Selected).positionSkill[I]) : FString(TEXT("-"))};
				Rows.Add(MoveTemp(Row));
			}
		}
		const TPair<const TCHAR*, FString> Sums[] = {{TEXT("수비율"), Tries > 0 ? FString::Printf(TEXT("%.3f"), static_cast<double>(G.po + G.a) / Tries) : FString(TEXT("-"))}, {TEXT("자살"), FString::FromInt(G.po)}, {TEXT("보살"), FString::FromInt(G.a)},
			{TEXT("실책"), FString::FromInt(G.e)}, {TEXT("더 잡은 아웃"), FString::Printf(TEXT("%+.1f"), G.TotalOaa())}, {TEXT("막은 점수"), FString::Printf(TEXT("%+.1f"), R->fieldingRuns)}};
		TSharedRef<SHorizontalBox> Line = SNew(SHorizontalBox);
		for (const auto& [Name, Value] : Sums)
		{
			Line->AddSlot().AutoWidth().Padding(0, 0, 34, 0)[SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight()[Text(Value, 26, KbuInk, true)]
				+ SVerticalBox::Slot().AutoHeight()[Text(Name, 13, KbuDim)]];
		}
		Box->AddSlot().AutoHeight().Padding(0, 0, 0, 14)[Line];
		Box->AddSlot().AutoHeight().Padding(0, 0, 0, 8)[Text(TEXT("'더 잡은 아웃'은 같은 타구에서 평균 수비수보다 아웃을 몇 개 더 잡았는지입니다"), 14, KbuDim)];
		Box->AddSlot().FillHeight(1.0f)[Table({{TEXT("위치"), 70}, {TEXT("경기"), 70}, {TEXT("수비 이닝"), 100}, {TEXT("맡은 타구"), 100}, {TEXT("더 잡은 아웃"), 110}, {TEXT("위치 숙련도"), 110}}, Rows, -1.0f, FString(), 50)];
	}
	return SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 6)[Bar]
		+ SVerticalBox::Slot().FillHeight(1.0f)[Box];
}

// ---------------------------------------------------------------- 선수 비교

TSharedRef<SWidget> SKbuUi::Compare()
{
	using namespace kbu::domain;
	const auto& W = World();
	const auto& St = W.State();
	// 양쪽의 선수 한 명씩. 아직 없으면 고르는 자리
	auto Person = [&](int32 I)
	{
		const PlayerId Id = Duel[I];
		TSharedRef<SVerticalBox> Box = SNew(SVerticalBox);
		auto Mid = [&Box](TSharedRef<SWidget> One, const FMargin& Pad = FMargin(0)) { Box->AddSlot().AutoHeight().HAlign(HAlign_Center).Padding(Pad)[One]; };
		if (Id.IsValid())
		{
			const TeamId Org = W.GetPerson(Id).org;
			Mid(Badge(Org, 104), FMargin(0, 8, 0, 14));
			Mid(Text(KbuToFString(W.Pack().GetPlayer(Id).nameKo), 33, KbuInk, true));
			Mid(Text(Org.IsValid() ? KbuToFString(W.Pack().GetTeam(Org).shortName) : FString(TEXT("무소속")), 16, KbuDim));
			Mid(Text(Job(Id), 16, KbuDim));
			Mid(Text(FString::FromInt(W.Overall(Id)), 88, KbuInk, true), FMargin(0, 4, 0, -14));
			Mid(Text(TEXT("종합 능력"), 14, KbuDim), FMargin(0, 0, 0, 24));
			Box->AddSlot().AutoHeight().Padding(0, 0, 0, 6)[Deed(TEXT("다른 선수로"), [this, I] { DuelPick = I; Tab = ETab::Search; Session->Touch(); }, true, I == 0)];
			Box->AddSlot().AutoHeight()[Deed(TEXT("선수 기록"), [this, I] { OpenPlayer(Duel[I]); })];
		}
		else
		{
			Mid(Text(TEXT("?"), 110, Hex(0xC9D0D7), true), FMargin(0, 60, 0, 10));
			Mid(Text(I == 0 ? TEXT("첫 번째 선수") : TEXT("두 번째 선수"), 24, KbuInk, true));
			Mid(Text(TEXT("아직 고르지 않았습니다"), 15, KbuDim), FMargin(0, 4, 0, 60));
			Box->AddSlot().AutoHeight()[Deed(TEXT("선수 고르기"), [this, I] { DuelPick = I; Tab = ETab::Search; Session->Touch(); }, true, I == 0 || Duel[0].IsValid())];
		}
		return Paper(Box, FMargin(40, 32));
	};
	auto Lay = [&](TSharedRef<SWidget> Mid)
	{
		return SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth()[SNew(SBox).WidthOverride(400).VAlign(VAlign_Top)[Person(0)]]
			+ SHorizontalBox::Slot().FillWidth(1.0f).Padding(28, 0)[Mid]
			+ SHorizontalBox::Slot().AutoWidth()[SNew(SBox).WidthOverride(400).VAlign(VAlign_Top)[Person(1)]];
	};
	if (!Duel[0].IsValid() || !Duel[1].IsValid())
	{
		return Lay(SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(0, 170, 0, 20)[Text(TEXT("VS"), 76, KbuInk, true)]
			+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)[Text(TEXT("두 선수를 나란히 견줍니다"), 22, KbuInk, true)]
			+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(0, 6, 0, 0)[Text(TEXT("능력, 시즌 기록, 통산 기록, 계약을 한 화면에서 봅니다"), 15, KbuDim)]);
	}
	// 이름, 두 값, 어느 쪽이 나은지 (+1 높을수록, -1 낮을수록, 0 견주지 않음)
	struct FLine
	{
		FString Name;
		FString Value[2];
		double Number[2] = {};
		int32 Better = 0;
		bool bHas[2] = {false, false};
	};
	const Player* Pl[2] = {&W.Pack().GetPlayer(Duel[0]), &W.Pack().GetPlayer(Duel[1])};
	const kbu::universe::Person* P[2] = {&W.GetPerson(Duel[0]), &W.GetPerson(Duel[1])};
	auto Num = [](double V, int32 Digits) { return FString::Printf(TEXT("%.*f"), Digits, V); };

	TArray<FLine> Skill;
	TArray<FLine> Year;
	TArray<FLine> Total;
	TArray<FLine> Life;
	const bool bArm = Pl[0]->CanPitch() || Pl[1]->CanPitch();
	const bool bBat = Pl[0]->role != RegisteredRole::Pitcher || Pl[1]->role != RegisteredRole::Pitcher;
	auto Both = [](TArray<FLine>& To, const TCHAR* Name, int32 Better, TFunctionRef<bool(int32, double&, FString&)> Read)
	{
		FLine L;
		L.Name = Name;
		L.Better = Better;
		for (int32 I = 0; I < 2; ++I)
		{
			L.bHas[I] = Read(I, L.Number[I], L.Value[I]);
		}
		To.Add(MoveTemp(L));
	};
	auto Whole = [&Both](TArray<FLine>& To, const TCHAR* Name, TFunctionRef<bool(int32)> Has, TFunctionRef<int32(int32)> Value, int32 Better = 1)
	{
		Both(To, Name, Better, [&](int32 I, double& V, FString& S) { if (!Has(I)) { return false; } V = Value(I); S = FString::FromInt(Value(I)); return true; });
	};
	auto Always = [](int32) { return true; };
	auto Part = [](TArray<FLine>& To, const TCHAR* Name_) { FLine L; L.Name = Name_; L.Better = 9; To.Add(MoveTemp(L)); };
	Whole(Skill, TEXT("종합 능력"), Always, [&](int32 I) { return W.Overall(Duel[I]); });
	Whole(Skill, TEXT("나이"), Always, [&](int32 I) { return W.Age(Duel[I], St.year); }, 0);
	if (bBat)
	{
		Part(Skill, TEXT("타격"));
		auto Has = [&](int32 I) { return Pl[I]->role != RegisteredRole::Pitcher; };
		const TPair<const TCHAR*, BatAttr> Keys[] = {{TEXT("컨택 (왼손 투수)"), BatAttr::ConL}, {TEXT("컨택 (오른손 투수)"), BatAttr::ConR}, {TEXT("파워 (왼손 투수)"), BatAttr::PowL}, {TEXT("파워 (오른손 투수)"), BatAttr::PowR}, {TEXT("선구안"), BatAttr::Eye}, {TEXT("주력"), BatAttr::Spd},
			{TEXT("도루"), BatAttr::Stl}, {TEXT("수비 범위"), BatAttr::FldRange}, {TEXT("포구"), BatAttr::FldHands}, {TEXT("어깨"), BatAttr::ArmStr}, {TEXT("송구 정확도"), BatAttr::ArmAcc}};
		for (const auto& [Name, Key] : Keys)
		{
			if (Key == BatAttr::Spd)
			{
				Part(Skill, TEXT("주루·수비"));
			}
			Whole(Skill, Name, Has, [&, K = Key](int32 I) { return Pl[I]->Bat(K); });
		}
	}
	if (bArm)
	{
		Part(Skill, TEXT("투구"));
		auto Has = [&](int32 I) { return Pl[I]->CanPitch(); };
		const TPair<const TCHAR*, PitAttr> Keys[] = {{TEXT("구위"), PitAttr::Stf}, {TEXT("제구"), PitAttr::Ctl}, {TEXT("커맨드"), PitAttr::Cmd}, {TEXT("변화구"), PitAttr::Brk}, {TEXT("체력"), PitAttr::Sta}, {TEXT("위기관리"), PitAttr::Clu}, {TEXT("견제"), PitAttr::Hld}};
		for (const auto& [Name, Key] : Keys)
		{
			Whole(Skill, Name, Has, [&, K = Key](int32 I) { return Pl[I]->Pit(K); });
		}
		Both(Skill, TEXT("직구 km/h"), 1, [&](int32 I, double& V, FString& S) { V = Pl[I]->fastballKmh; S = Num(V, 0); return Pl[I]->CanPitch() ? true : (S.Reset(), false); });
	}

	const TSharedRef<SWidget> Bar = YearBar();
	const auto& Report = Session->Franchise()->Report(StatYear, StatLeague);
	const kbu::stats::PlayerReport* R[2] = {Report.Find(Duel[0]), Report.Find(Duel[1])};
	kbu::stats::BattingStats Bat[2];
	kbu::stats::PitchingStats Pit[2];
	double War[2] = {};
	int32 Seasons[2] = {};
	for (int32 I = 0; I < 2; ++I)
	{
		for (const FKbuYearLine& L : Session->Franchise()->Career(Duel[I]))
		{
			if (L.League == 0)
			{
				Bat[I].Add(L.Bat);
				Pit[I].Add(L.Pit);
				War[I] += L.BatWar + L.PitWar;
				++Seasons[I];
			}
		}
	}
	auto Stats = [&](TArray<FLine>& To, TFunctionRef<const kbu::stats::BattingStats*(int32)> B, TFunctionRef<const kbu::stats::PitchingStats*(int32)> Q)
	{
		using FB = kbu::stats::BattingStats;
		using FP = kbu::stats::PitchingStats;
		auto ByBat = [&](const TCHAR* Name, int32 Digits, int32 Better, TFunctionRef<double(const FB&)> Get_)
		{
			Both(To, Name, Better, [&](int32 I, double& V, FString& S) { const FB* L = B(I); if (!L || L->pa == 0) { return false; } V = Get_(*L); S = Num(V, Digits); return true; });
		};
		auto ByArm = [&](const TCHAR* Name, int32 Digits, int32 Better, TFunctionRef<double(const FP&)> Get_)
		{
			Both(To, Name, Better, [&](int32 I, double& V, FString& S) { const FP* L = Q(I); if (!L || L->bf == 0) { return false; } V = Get_(*L); S = Num(V, Digits); return true; });
		};
		if (bBat)
		{
			Part(To, TEXT("타격"));
			ByBat(TEXT("타자 경기"), 0, 1, [](const FB& L) { return L.g; });
			ByBat(TEXT("타석"), 0, 1, [](const FB& L) { return L.pa; });
			ByBat(TEXT("타율"), 3, 1, [](const FB& L) { return L.Avg(); });
			ByBat(TEXT("출루율"), 3, 1, [](const FB& L) { return L.Obp(); });
			ByBat(TEXT("장타율"), 3, 1, [](const FB& L) { return L.Slg(); });
			ByBat(TEXT("OPS"), 3, 1, [](const FB& L) { return L.Ops(); });
			ByBat(TEXT("안타"), 0, 1, [](const FB& L) { return L.h; });
			ByBat(TEXT("홈런"), 0, 1, [](const FB& L) { return L.hr; });
			ByBat(TEXT("타점"), 0, 1, [](const FB& L) { return L.rbi; });
			ByBat(TEXT("도루"), 0, 1, [](const FB& L) { return L.sb; });
		}
		if (bArm)
		{
			Part(To, TEXT("투구"));
			ByArm(TEXT("투수 경기"), 0, 1, [](const FP& L) { return L.g; });
			ByArm(TEXT("이닝"), 1, 1, [](const FP& L) { return L.outs / 3 + (L.outs % 3) * 0.1; });
			ByArm(TEXT("승"), 0, 1, [](const FP& L) { return L.w; });
			ByArm(TEXT("패"), 0, 0, [](const FP& L) { return L.l; });
			ByArm(TEXT("세이브"), 0, 1, [](const FP& L) { return L.sv; });
			ByArm(TEXT("홀드"), 0, 1, [](const FP& L) { return L.hld; });
			ByArm(TEXT("평균자책"), 2, -1, [](const FP& L) { return L.Era(); });
			ByArm(TEXT("이닝당 출루"), 2, -1, [](const FP& L) { return L.Whip(); });
			ByArm(TEXT("탈삼진"), 0, 1, [](const FP& L) { return L.so; });
			ByArm(TEXT("볼넷"), 0, 0, [](const FP& L) { return L.bb + L.ibb; });
		}
	};
	Stats(Year, [&](int32 I) { return R[I] ? &R[I]->bat : nullptr; }, [&](int32 I) { return R[I] ? &R[I]->pit : nullptr; });
	Both(Year, TEXT("WAR"), 1, [&](int32 I, double& V, FString& S) { if (!R[I]) { return false; } V = R[I]->war; S = Num(V, 1); return true; });
	Whole(Total, TEXT("1군 시즌"), Always, [&](int32 I) { return Seasons[I]; }, 0);
	Stats(Total, [&](int32 I) { return &Bat[I]; }, [&](int32 I) { return &Pit[I]; });
	Both(Total, TEXT("WAR"), 1, [&](int32 I, double& V, FString& S) { V = War[I]; S = Num(V, 1); return Seasons[I] > 0; });

	// 실제 기록까지 더한 통산
	const kbu::universe::CareerLine Ever[2] = {Session->Franchise()->Desk().Career(Duel[0]), Session->Franchise()->Desk().Career(Duel[1])};
	for (int32 K = 0; K < static_cast<int32>(kbu::universe::kRecordStats); ++K)
	{
		const auto Stat = static_cast<kbu::universe::RecordStat>(K);
		if (Stat != kbu::universe::RecordStat::Outs && kbu::universe::RecordValue(Ever[0], Stat) + kbu::universe::RecordValue(Ever[1], Stat) > 0)
		{
			Whole(Total, *(TEXT("KBO 통산 ") + KbuToFString(std::string(kbu::universe::RecordStatKo(Stat)))), Always, [&](int32 I) { return kbu::universe::RecordValue(Ever[I], Stat); });
		}
	}

	auto Deal = [&](int32 I) -> const kbu::universe::Contract* { const auto& C = P[I]->econ.contract; return C.type != kbu::universe::ContractType::None && P[I]->org.IsValid() ? &C : nullptr; };
	Both(Life, TEXT("구단"), 0, [&](int32 I, double&, FString& S) { S = P[I]->org.IsValid() ? KbuToFString(W.Pack().GetTeam(P[I]->org).shortName) : FString(TEXT("없음")); return true; });
	Both(Life, TEXT("상태"), 0, [&](int32 I, double&, FString& S) { S = P[I]->registered ? FString(TEXT("1군")) : KbuToFString(std::string(kbu::universe::PlayerStatusKo(P[I]->status))); return true; });
	Both(Life, TEXT("포지션"), 0, [&](int32 I, double&, FString& S) { S = PosText(*Pl[I]); return true; });
	Both(Life, TEXT("투타"), 0, [&](int32 I, double&, FString& S) { S = FString::Printf(TEXT("%s투 %s타"), Pl[I]->throws == Hand::Left ? TEXT("좌") : TEXT("우"), Pl[I]->bats == BatSide::Left ? TEXT("좌") : Pl[I]->bats == BatSide::Switch ? TEXT("양") : TEXT("우")); return true; });
	Both(Life, TEXT("체격"), 0, [&](int32 I, double&, FString& S) { S = FString::Printf(TEXT("%.0fcm %.0fkg"), static_cast<double>(Pl[I]->heightCm), static_cast<double>(Pl[I]->weightKg)); return true; });
	Both(Life, TEXT("연봉"), 0, [&](int32 I, double&, FString& S) { const auto* C = Deal(I); S = C ? MoneyText(C->SalaryFor(FMath::Clamp(St.year, C->startYear, C->endYear))) : FString(); return C != nullptr; });
	Both(Life, TEXT("계약"), 0, [&](int32 I, double&, FString& S) { const auto* C = Deal(I); S = C ? FString::Printf(TEXT("%s ~%d년"), *KbuToFString(std::string(kbu::universe::ContractTypeKo(C->type))), C->endYear) : FString(); return C != nullptr; });
	Whole(Life, TEXT("1군 등록일수"), Always, [&](int32 I) { return P[I]->serviceDays; }, 0);
	const TArray<FLine>* Pages[] = {&Skill, &Year, &Total, &Life};
	CompareKind = FMath::Clamp(CompareKind, 0, 3);
	TSharedRef<SScrollBox> Rows_ = SNew(SScrollBox).Style(&Flat());
	auto Alone = [&](int32 I) { return Pages[CompareKind]->ContainsByPredicate([I](const FLine& L) { return L.Better != 9 && L.Better != 0 && L.bHas[I] && !L.bHas[1 - I]; }); };
	const bool bApart = CompareKind < 3 && Alone(0) && Alone(1);
	TSharedRef<SVerticalBox> Own[2] = {SNew(SVerticalBox), SNew(SVerticalBox)};
	const FString* Group_[2] = {nullptr, nullptr};
	for (const FLine& L : *Pages[CompareKind])
	{
		if (bApart && (L.Better == 9 || L.bHas[0] != L.bHas[1] || !L.bHas[0]))
		{
			if (L.Better == 9)
			{
				Group_[0] = Group_[1] = &L.Name;
				continue;
			}
			if (!L.bHas[0] && !L.bHas[1])
			{
				continue;
			}
			const int32 I = L.bHas[0] ? 0 : 1;
			if (Group_[I])
			{
				Own[I]->AddSlot().AutoHeight().Padding(4, 12, 0, 8)[Text(*Group_[I], 18, KbuInk, true)];
				Group_[I] = nullptr;
			}
			TSharedRef<SHorizontalBox> One = SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(20, 0, 0, 0)[SNew(SBox).WidthOverride(CompareKind == 0 ? 196.0f : 260.0f)[Cut(L.Name, 17, KbuInk)]];
			if (CompareKind == 0)
			{
				One->AddSlot().FillWidth(1.0f).VAlign(VAlign_Center)[Gauge(FMath::Clamp(static_cast<float>(L.Number[I] / (L.Number[I] > 100.0 ? 165.0 : 100.0)), 0.0f, 1.0f), Hex(KbuNavy), 8)];
			}
			else
			{
				One->AddSlot().FillWidth(1.0f)[SNullWidget::NullWidget];
			}
			One->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(0, 0, 20, 0)[SNew(SBox).MinDesiredWidth(62).HAlign(HAlign_Right)[Text(L.Value[I], 21, KbuInk, true)]];
			Own[I]->AddSlot().AutoHeight().Padding(0, 0, 0, 4)[Card(SNew(SBox).HeightOverride(46)[One], Hex(0xF8FAFB, 0.90f), FMargin(0))];
			continue;
		}
		if (L.Better == 9) // 묶음 이름
		{
			Rows_->AddSlot().Padding(0, 8, 0, 6).HAlign(HAlign_Center)[Text(L.Name, 18, KbuInk, true)];
			continue;
		}
		const bool bBoth = L.bHas[0] && L.bHas[1] && L.Better != 0;
		const double Most = CompareKind == 0 ? 100.0 : FMath::Max3(FMath::Abs(L.Number[0]), FMath::Abs(L.Number[1]), 1.0e-9);
		auto Cell = [&](int32 I)
		{
			const bool bWin = bBoth && (L.Number[I] - L.Number[1 - I]) * L.Better > 1e-9;
			return SNew(SBox).WidthOverride(L.Better != 0 ? 84.0f : 250.0f).HAlign(I == 0 ? HAlign_Left : HAlign_Right)[Cut(L.Value[I].IsEmpty() ? FString(TEXT("-")) : L.Value[I], L.Better != 0 ? 21 : 17, (bBoth && !bWin) || !L.bHas[I] ? KbuDim : KbuInk, true)];
		};
		auto Bar_ = [&](int32 I)
		{
			const bool bWin = bBoth && (L.Number[I] - L.Number[1 - I]) * L.Better > 1e-9;
			const float At = FMath::Clamp(static_cast<float>(FMath::Max(L.Number[I], 0.0) / Most), 0.0f, 1.0f);
			const TSharedRef<SWidget> On = SNew(SImage).Image(White()).ColorAndOpacity(Hex(bBoth && !bWin ? 0x66727F : KbuNavy));
			const TSharedRef<SWidget> Off = SNew(SImage).Image(White()).ColorAndOpacity(Hex(L.bHas[I] ? 0xDCE1E6 : 0xE8ECEF));
			return SNew(SBox).HeightOverride(8).Visibility(L.Better != 0 ? EVisibility::HitTestInvisible : EVisibility::Hidden)[SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().FillWidth(FMath::Max(I == 0 ? 1.0f - At : At, 0.001f))[I == 0 ? Off : On]
				+ SHorizontalBox::Slot().FillWidth(FMath::Max(I == 0 ? At : 1.0f - At, 0.001f))[I == 0 ? On : Off]];
		};
		TSharedRef<SHorizontalBox> Line = SNew(SHorizontalBox);
		Line->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(24, 0, 0, 0)[Cell(0)];
		Line->AddSlot().FillWidth(1.0f).VAlign(VAlign_Center)[Bar_(0)];
		Line->AddSlot().AutoWidth().VAlign(VAlign_Center)[SNew(SBox).WidthOverride(214).HAlign(HAlign_Center)[Text(L.Name, 17, KbuInk)]];
		Line->AddSlot().FillWidth(1.0f).VAlign(VAlign_Center)[Bar_(1)];
		Line->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(0, 0, 24, 0)[Cell(1)];
		Rows_->AddSlot().Padding(0, 0, 0, 4)[Card(SNew(SBox).HeightOverride(46)[Line], Hex(0xF8FAFB, 0.90f), FMargin(0))];
	}
	if (bApart)
	{
		Rows_->AddSlot()[SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().FillWidth(1.0f).Padding(0, 0, 12, 0)[Own[0]]
			+ SHorizontalBox::Slot().FillWidth(1.0f).Padding(12, 0, 0, 0)[Own[1]]];
	}
	TSharedRef<SVerticalBox> Mid = SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(0, 0, 0, 12)[Strips({TEXT("능력"), TEXT("시즌 기록"), TEXT("1군 통산"), TEXT("계약·신상")}, CompareKind, [this](int32 I) { CompareKind = I; Session->Touch(); })];
	if (CompareKind == 1)
	{
		Mid->AddSlot().AutoHeight().HAlign(HAlign_Center).Padding(0, 0, 0, 12)[Bar];
	}
	Mid->AddSlot().FillHeight(1.0f)[Rows_];
	return Lay(Mid);
}

// ---------------------------------------------------------------- 시상·역대

TSharedRef<SWidget> SKbuUi::Honors()
{
	TSharedPtr<SWidget> Page;
	switch (HonorKind)
	{
	case 1: Page = AllStars(); break;
	case 2: Page = Tournaments(); break;
	case 3: Page = HallOfFame(); break;
	default: Page = Seasons(); break;
	}
	return SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 14)[Strips({TEXT("시즌과 시상"), TEXT("올스타전"), TEXT("국제대회"), TEXT("명예의 전당")}, HonorKind, [this](int32 I) { HonorKind = I; Session->Touch(); })]
		+ SVerticalBox::Slot().FillHeight(1.0f)[Page.ToSharedRef()];
}

TSharedRef<SWidget> SKbuUi::AllStars()
{
	using kbu::universe::AwardType;
	const auto& W = World();
	const auto& St = W.State();
	if (St.allStars.empty())
	{
		return SNew(SBox).HAlign(HAlign_Center).VAlign(VAlign_Center)[SNew(SBox).WidthOverride(980)[Blank(TEXT("아직 열린 올스타전이 없습니다"), TEXT("해마다 7월에 열립니다. 끝나면 점수와 명단, MVP, 홈런 더비 우승자가 여기에 쌓입니다."))]];
	}
	auto Named = [&W](int32 I) { const auto& N = W.LeagueSettings().allStarNames[I]; return N.empty() ? FString::Printf(TEXT("올스타 %d"), I + 1) : KbuToFString(N); };
	auto Winner = [&](int32 Year, AwardType Type) -> const kbu::universe::AwardRecord*
	{
		for (const auto& A : St.awards)
		{
			if (A.year == Year && A.league == 0 && A.type == Type)
			{
				return &A;
			}
		}
		return nullptr;
	};
	auto Who = [&](const kbu::universe::AwardRecord* A) { return A && A->player.IsValid() ? KbuToFString(W.Pack().GetPlayer(A->player).nameKo) + (A->team.IsValid() ? TEXT(" (") + KbuToFString(W.Pack().GetTeam(A->team).shortName) + TEXT(")") : FString()) : FString(TEXT("-")); };
	const auto* Seen = &St.allStars.back();
	for (const auto& A : St.allStars)
	{
		Seen = A.year == HonorYear ? &A : Seen;
	}
	TArray<FBand> Years;
	for (auto It = St.allStars.rbegin(); It != St.allStars.rend(); ++It)
	{
		FBand B;
		B.Lead = FString::FromInt(It->year);
		B.Name = TEXT("MVP ") + Who(Winner(It->year, AwardType::AllStarMvp));
		B.Sub = TEXT("홈런 더비 ") + Who(Winner(It->year, AwardType::HrDerby));
		B.Num = FString::Printf(TEXT("%d : %d"), It->runs[0], It->runs[1]);
		B.bPick = &*It == Seen;
		B.Click = [this, Y = It->year] { HonorYear = Y; Session->Touch(); };
		Years.Add(MoveTemp(B));
	}
	TSharedRef<SHorizontalBox> Sides = SNew(SHorizontalBox);
	for (int32 I = 0; I < 2; ++I)
	{
		std::vector<PlayerId> List = Seen->rosters[I];
		std::stable_sort(List.begin(), List.end(), [&W](PlayerId A, PlayerId B) { return kbu::domain::PositionIndex(W.Pack().GetPlayer(A).primaryPosition) < kbu::domain::PositionIndex(W.Pack().GetPlayer(B).primaryPosition); });
		TArray<FRow> Rows;
		for (const PlayerId Id : List)
		{
			const auto& P = St.people[Id.value];
			TeamId Then = P.org; // 그해에 뛰던 구단 (지난 시즌은 기록에 남아 있다)
			for (const auto& S : P.history)
			{
				Then = S.year == Seen->year && S.level == 0 ? S.team : Then;
			}
			const auto* Mvp = Winner(Seen->year, AwardType::AllStarMvp);
			const auto* Derby = Winner(Seen->year, AwardType::HrDerby);
			FRow R;
			R.Cells = {PosKo[kbu::domain::PositionIndex(W.Pack().GetPlayer(Id).primaryPosition)], KbuToFString(W.Pack().GetPlayer(Id).nameKo), Then.IsValid() ? KbuToFString(W.Pack().GetTeam(Then).shortName) : FString(TEXT("-")),
				FString(Mvp && Mvp->player == Id ? TEXT("MVP ") : TEXT("")) + (Derby && Derby->player == Id ? TEXT("홈런 더비") : TEXT(""))};
			R.bMark = Ours(Then);
			R.Click = [this, Id] { OpenPlayer(Id); };
			Rows.Add(MoveTemp(R));
		}
		Sides->AddSlot().FillWidth(1.0f).Padding(I == 0 ? FMargin(0, 0, 20, 0) : FMargin(0))[Paper(SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 10)[SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().FillWidth(1.0f).VAlign(VAlign_Center)[Text(Named(I), 28, KbuInk, true)]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0, 0, 18, 0)[Text(FString::FromInt(Seen->runs[I]), 72, Seen->runs[I] > Seen->runs[1 - I] ? KbuInk : KbuDim, true)]]
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 16)[Stat(Who(Winner(Seen->year, I == 0 ? AwardType::AllStarMvp : AwardType::HrDerby)), I == 0 ? TEXT("올스타전 MVP") : TEXT("홈런 더비 우승"), 30)]
			+ SVerticalBox::Slot().FillHeight(1.0f)[Table({{TEXT("포지션"), 66}, {TEXT("선수"), 120}, {TEXT("구단"), 90}, {TEXT(""), 110}}, Rows, -1.0f, I == 0 ? TEXT("star0") : TEXT("star1"), 50)], FMargin(28, 24, 18, 20))];
	}
	return Split(Bands(Years, TEXT("stars"), 74), Sides, 610);
}

TSharedRef<SWidget> SKbuUi::Tournaments()
{
	const auto& W = World();
	const auto& St = W.State();
	const auto& Defs = W.LeagueSettings().tournaments;
	auto CupName = [&Defs](const std::string& Id)
	{
		const auto It = std::find_if(Defs.begin(), Defs.end(), [&Id](const auto& D) { return D.id == Id; });
		return KbuToFString(It != Defs.end() ? It->nameKo : Id);
	};
	const TCHAR* Medals[] = {TEXT("메달 없음"), TEXT("금메달"), TEXT("은메달"), TEXT("동메달")};
	// 다음 대회: 정해진 해마다 열린다
	std::vector<std::pair<int32, const kbu::universe::TournamentDef*>> Coming;
	for (const auto& D : Defs)
	{
		int32 Year = FMath::Max(D.firstYear, St.date.Year());
		while ((Year - D.firstYear) % FMath::Max(D.cycleYears, 1) != 0 || kbu::calendar::Date::FromMmdd(Year, D.startMmdd) < St.date)
		{
			++Year;
		}
		Coming.emplace_back(Year * 10000 + D.startMmdd, &D);
	}
	std::sort(Coming.begin(), Coming.end());
	TArray<FBand> Next;
	for (const auto& [When, D] : Coming)
	{
		FBand B;
		B.Lead = FString::FromInt(When / 10000);
		B.Name = KbuToFString(D->nameKo);
		B.Sub = (D->maxAge > 0 ? FString::Printf(TEXT("%d세까지, 나이 제한 없는 선수 %d명"), D->maxAge, D->overAgeSlots) : FString(TEXT("나이 제한 없음"))) + (D->exemptionOnGold ? TEXT(", 금메달이면 병역 특례") : TEXT(""));
		B.Note = FString::Printf(TEXT("%d월 %d일 시작"), When / 100 % 100, When % 100);
		Next.Add(MoveTemp(B));
	}
	const int32 N = static_cast<int32>(St.tournaments.size());
	CupIndex = CupIndex < 0 || CupIndex >= N ? N - 1 : CupIndex;
	TArray<FBand> Past;
	for (int32 I = N - 1; I >= 0; --I)
	{
		const auto& T = St.tournaments[I];
		FBand B;
		B.Lead = FString::FromInt(T.year);
		B.Name = CupName(T.id);
		B.Sub = FString::Printf(TEXT("%d승 %d패"), T.wins, T.losses);
		B.Num = Medals[FMath::Clamp(T.medal, 0, 3)];
		B.Ink = T.medal == 1 ? KbuGold : KbuInk;
		B.bPick = I == CupIndex;
		B.Click = [this, I] { CupIndex = I; Session->Touch(); };
		Past.Add(MoveTemp(B));
	}
	TSharedRef<SVerticalBox> Left = SNew(SVerticalBox);
	Left->AddSlot().AutoHeight().Padding(0, 0, 0, 10)[Text(TEXT("다음 대회"), 20, KbuInk, true)];
	Left->AddSlot().AutoHeight()[SNew(SBox).HeightOverride(FMath::Min(Next.Num(), 4) * 82.0f + 6.0f)[Bands(Next, FString(), 72)]];
	Left->AddSlot().AutoHeight().Padding(0, 20, 0, 10)[Text(TEXT("지난 대회"), 20, KbuInk, true)];
	if (N == 0)
	{
		Left->AddSlot().AutoHeight()[Text(TEXT("아직 치른 대회가 없습니다"), 15, KbuDim)];
		return Split(Left, Blank(TEXT("대표 선수"), TEXT("대회가 끝나면 나라를 대표해 뛴 선수와 성적이 여기에 나옵니다.")), 860);
	}
	Left->AddSlot().FillHeight(1.0f)[Bands(Past, TEXT("cups"), 72)];
	const auto& T = St.tournaments[CupIndex];
	std::vector<PlayerId> List = T.roster;
	std::stable_sort(List.begin(), List.end(), [&W](PlayerId A, PlayerId B) { return kbu::domain::PositionIndex(W.Pack().GetPlayer(A).primaryPosition) < kbu::domain::PositionIndex(W.Pack().GetPlayer(B).primaryPosition); });
	TArray<FRow> Squad;
	for (const PlayerId Id : List)
	{
		const auto& P = St.people[Id.value];
		TeamId Then = P.org;
		for (const auto& S : P.history)
		{
			Then = S.year == T.year && S.team.IsValid() ? S.team : Then;
		}
		const TeamId Parent = Then.IsValid() && W.Pack().GetTeam(Then).parent.IsValid() ? W.Pack().GetTeam(Then).parent : Then;
		FRow R;
		R.Cells = {PosKo[kbu::domain::PositionIndex(W.Pack().GetPlayer(Id).primaryPosition)], KbuToFString(W.Pack().GetPlayer(Id).nameKo), Parent.IsValid() ? KbuToFString(W.Pack().GetTeam(Parent).shortName) : FString(TEXT("-")), FString::Printf(TEXT("%d세"), W.Age(Id, T.year))};
		R.bMark = Ours(Parent);
		R.Click = [this, Id] { OpenPlayer(Id); };
		Squad.Add(MoveTemp(R));
	}
	return Split(Left, Fit(Paper(SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 14)[SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().FillWidth(1.0f)[SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight()[Text(FString::Printf(TEXT("%d %s"), T.year, *CupName(T.id)), 22, KbuInk, true)]
				+ SVerticalBox::Slot().AutoHeight()[Text(FString::Printf(TEXT("%d승 %d패"), T.wins, T.losses), 44, KbuInk, true)]]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Bottom).Padding(0, 0, 18, 0)[Text(Medals[FMath::Clamp(T.medal, 0, 3)], 44, T.medal == 1 ? KbuGold : KbuInk, true)]]
		+ SVerticalBox::Slot().FillHeight(1.0f)[Table({{TEXT("포지션"), 60}, {TEXT("선수"), 130}, {TEXT("구단"), 110}, {TEXT("나이"), 60}}, Squad, -1.0f, TEXT("squad"), 50)], FMargin(36, 28, 24, 20))), 860);
}

TSharedRef<SWidget> SKbuUi::HallOfFame()
{
	const auto& W = World();
	const auto& St = W.State();
	struct FStar
	{
		double War = 0.0;
		FBand Row;
	};
	TArray<FStar> Stars;
	for (std::size_t I = 0; I < St.people.size(); ++I)
	{
		const auto& P = St.people[I];
		if (!P.hallOfFame)
		{
			continue;
		}
		const PlayerId Id(static_cast<uint32>(I));
		const auto& Pl = W.Pack().GetPlayer(Id);
		FStar S;
		std::map<uint32, int32> Years; // 가장 오래 뛴 구단
		int32 G = 0, Hits = 0, Homers = 0, Wins = 0, Saves_ = 0, Strikeouts = 0;
		for (const auto& Y : P.history)
		{
			S.War += Y.war;
			if (Y.level == 0 && Y.team.IsValid())
			{
				++Years[Y.team.value];
				G += Y.g;
				Hits += Y.h;
				Homers += Y.hr;
				Wins += Y.w;
				Saves_ += Y.sv;
				Strikeouts += Y.so;
			}
		}
		const auto Long = std::max_element(Years.begin(), Years.end(), [](const auto& A, const auto& B) { return A.second < B.second; });
		const TeamId Club_ = Long != Years.end() ? TeamId(Long->first) : TeamId();
		S.Row.Club = Club_;
		S.Row.Name = KbuToFString(Pl.nameKo);
		S.Row.Sub = FString::Printf(TEXT("%s, %d년 은퇴"), PosKo[kbu::domain::PositionIndex(Pl.primaryPosition)], P.retiredYear);
		S.Row.Note = Pl.CanPitch() ? FString::Printf(TEXT("%d경기 %d승 %d세이브 %d탈삼진"), G, Wins, Saves_, Strikeouts) : FString::Printf(TEXT("%d경기 %d안타 %d홈런"), G, Hits, Homers);
		S.Row.Num = FString::Printf(TEXT("%.1f"), S.War);
		S.Row.bMark = Ours(Club_);
		S.Row.Click = [this, Id] { OpenPlayer(Id); };
		Stars.Add(MoveTemp(S));
	}
	Stars.StableSort([](const FStar& A, const FStar& B) { return A.War > B.War; });
	TArray<FBand> Hall;
	for (FStar& S : Stars)
	{
		Hall.Add(MoveTemp(S.Row));
	}
	TArray<FRow> Numbers;
	for (const TeamId T : W.Pack().TopTeams())
	{
		const auto Kept = St.retiredNumbers.find(T.value);
		if (Kept == St.retiredNumbers.end())
		{
			continue;
		}
		for (const int32 Number : Kept->second)
		{
			PlayerId Who;
			FString Year = TEXT("-");
			// 같은 번호로 그 구단에서 은퇴한 선수 가운데 업적이 가장 큰 선수다 (번호는 은퇴한 뒤에도 남는다)
			double Best = -1.0;
			for (std::size_t I = 0; I < St.people.size(); ++I)
			{
				const auto& P = St.people[I];
				double War = 0.0;
				TeamId Last;
				for (const auto& Y : P.history)
				{
					War += Y.level == 0 && Y.team == T ? Y.war + 0.5 : 0.0;
					Last = Y.team.IsValid() && W.Pack().GetTeam(Y.team).parent.IsValid() ? W.Pack().GetTeam(Y.team).parent : Y.team;
				}
				if (P.status == kbu::universe::PlayerStatus::Retired && P.uniform == Number && Last == T && War > Best)
				{
					Best = War;
					Who = PlayerId(static_cast<uint32>(I));
					Year = FString::FromInt(P.retiredYear);
				}
			}
			FRow R;
			R.Cells = {KbuToFString(W.Pack().GetTeam(T).shortName), FString::Printf(TEXT("%s번"), *KbuUniform(Number)), Who.IsValid() ? KbuToFString(W.Pack().GetPlayer(Who).nameKo) : FString(TEXT("-")), Year};
			R.bMark = Ours(T);
			if (Who.IsValid())
			{
				R.Click = [this, Who] { OpenPlayer(Who); };
			}
			Numbers.Add(MoveTemp(R));
		}
	}
	const FString Rule_ = FString::Printf(TEXT("은퇴하고 %d년이 지난 선수 가운데 통산 WAR %.0f 이상이면 들어갑니다"), static_cast<int32>(W.Career().hofWaitYears), W.Career().hofWar);
	auto Empty = [](const TCHAR* Head, const TCHAR* Unit_, const FString& Why)
	{
		return Fit(Paper(SNew(SBox).MinDesiredHeight(330)[SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight()[Text(Head, 32, KbuInk, true)]
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 14, 0, 14)[Rule(Hex(KbuNavy), 2)]
			+ SVerticalBox::Slot().AutoHeight()[Text(FString(TEXT("0")) + Unit_, 68, KbuInk, true)]
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 6, 0, 0)[Wrap(Why, 20, KbuDim)]]));
	};
	if (Hall.IsEmpty() && Numbers.IsEmpty())
	{
		return SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().FillWidth(1.0f).Padding(0, 80, 24, 0)[Empty(TEXT("명예의 전당"), TEXT("명"), Rule_ + TEXT(". 아직 들어간 선수가 없습니다."))]
			+ SHorizontalBox::Slot().FillWidth(1.0f).Padding(0, 80, 0, 0)[Empty(TEXT("영구결번"), TEXT("개"), TEXT("한 구단에서 큰 업적을 남긴 선수가 은퇴하면 그 번호를 다시 쓰지 않습니다. 아직 없습니다."))];
	}
	return Split(SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 12)[Text(Rule_, 16, KbuDim)]
			+ SVerticalBox::Slot().FillHeight(1.0f)[Hall.IsEmpty() ? Blank(TEXT("아직 명예의 전당에 들어간 선수가 없습니다"), TEXT("큰 업적을 남긴 선수가 은퇴하고 시간이 지나면 이름이 올라갑니다.")) : Bands(Hall, TEXT("hall"), 72)],
		Fit(Paper(SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight()[Text(TEXT("영구결번"), 26, KbuInk, true)]
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 2, 0, 14)[Wrap(Numbers.IsEmpty() ? TEXT("아직 없습니다. 한 구단에서 큰 업적을 남긴 선수가 은퇴하면 생깁니다") : TEXT("이 번호는 그 구단에서 다시 쓰지 않습니다"), 15, KbuDim)]
			+ SVerticalBox::Slot().FillHeight(1.0f)[Numbers.IsEmpty() ? SNullWidget::NullWidget : Table({{TEXT("구단"), 110}, {TEXT("번호"), 70}, {TEXT("선수"), 130}, {TEXT("은퇴"), 70}}, Numbers, -1.0f, TEXT("numbers"), 46)], FMargin(36, 28, 24, 20))), 940);
}

TSharedRef<SWidget> SKbuUi::Seasons()
{
	using kbu::universe::AwardType;
	const auto& W = World();
	const auto& St = W.State();
	std::map<int32, const kbu::universe::SeasonArchive*> Years;
	for (const auto& A : St.awards)
	{
		if (A.league == 0)
		{
			Years.emplace(A.year, nullptr);
		}
	}
	for (const auto& A : St.archives)
	{
		if (A.league == 0)
		{
			Years[A.year] = &A;
		}
	}
	if (Years.empty())
	{
		return SNew(SBox).HAlign(HAlign_Center).VAlign(VAlign_Center)[SNew(SBox).WidthOverride(980)[Blank(TEXT("아직 끝난 시즌이 없습니다"), TEXT("첫 시즌이 끝나면 우승팀과 수상자가 여기에 쌓입니다."))]];
	}
	if (!Years.count(HonorYear))
	{
		HonorYear = Years.rbegin()->first;
	}
	auto Short = [&W](TeamId T) { return T.IsValid() ? KbuToFString(W.Pack().GetTeam(T).shortName) : FString(TEXT("-")); };
	auto Who = [&W](PlayerId Id) { return Id.IsValid() ? KbuToFString(W.Pack().GetPlayer(Id).nameKo) : FString(TEXT("-")); };
	auto Winner = [&](int32 Year, AwardType Type) -> const kbu::universe::AwardRecord*
	{
		for (const auto& A : St.awards)
		{
			if (A.year == Year && A.league == 0 && A.type == Type)
			{
				return &A;
			}
		}
		return nullptr;
	};
	TArray<FBand> List;
	for (auto It = Years.rbegin(); It != Years.rend(); ++It)
	{
		const auto* A = It->second;
		const auto* Mvp = Winner(It->first, AwardType::Mvp);
		FBand B;
		B.Lead = FString::FromInt(It->first);
		B.Club = A ? A->champion : TeamId();
		B.Name = A ? Short(A->champion) + TEXT(" 우승") : FString(TEXT("진행 중"));
		B.Sub = (A && !A->standings.empty() ? TEXT("정규 1위 ") + Short(A->standings.front().team) : FString()) + (Mvp ? TEXT(", MVP ") + Who(Mvp->player) : FString());
		B.bPick = It->first == HonorYear;
		B.Click = [this, Y = It->first] { HonorYear = Y; Session->Touch(); };
		List.Add(MoveTemp(B));
	}
	const std::map<std::string, const TCHAR*> Spots = {{"P", TEXT("투수")}, {"C", TEXT("포수")}, {"1B", TEXT("1루수")}, {"2B", TEXT("2루수")}, {"3B", TEXT("3루수")}, {"SS", TEXT("유격수")}, {"OF", TEXT("외야수")},
		{"LF", TEXT("좌익수")}, {"CF", TEXT("중견수")}, {"RF", TEXT("우익수")}, {"DH", TEXT("지명타자")}};
	TArray<FRow> Prizes;
	for (const AwardType Type : {AwardType::Mvp, AwardType::Rookie, AwardType::KsMvp, AwardType::AllStarMvp, AwardType::HrDerby, AwardType::Title, AwardType::GoldenGlove, AwardType::Defense})
	{
		for (const auto& A : St.awards)
		{
			if (A.year != HonorYear || A.league != 0 || A.type != Type)
			{
				continue;
			}
			const auto Spot = Spots.find(A.key);
			const FString Part = Type == AwardType::Title ? KbuToFString(std::string(kbu::universe::TitleKo(A.key))) : Spot != Spots.end() ? FString(Spot->second) : FString();
			FString Value;
			if (Type == AwardType::Title)
			{
				const bool bRate = A.key == "avg" || A.key == "obp" || A.key == "slg" || A.key == "wpct";
				Value = bRate ? FString::Printf(TEXT("%.3f"), A.value) : A.key == "era" ? FString::Printf(TEXT("%.2f"), A.value) : FString::Printf(TEXT("%.0f"), A.value);
			}
			else if (Type == AwardType::Mvp || Type == AwardType::Rookie)
			{
				Value = FString::Printf(TEXT("WAR %.1f"), A.value);
			}
			FRow R;
			R.Cells = {KbuToFString(std::string(kbu::universe::AwardTypeKo(Type))) + (Part.IsEmpty() ? FString() : TEXT(" ") + Part), Who(A.player), Short(A.team), Value};
			R.bMark = A.team == Session->Franchise()->Team();
			if (A.player.IsValid())
			{
				R.Click = [this, Id = A.player] { OpenPlayer(Id); };
			}
			Prizes.Add(MoveTemp(R));
		}
	}
	TSharedRef<SVerticalBox> Mid = SNew(SVerticalBox);
	TArray<FRow> Table1;
	TArray<FRow> Table2;
	if (const auto* Year = Years[HonorYear])
	{
		for (const auto& R : Year->standings)
		{
			FRow Row;
			Row.Cells = {FString::FromInt(R.displayRank), Short(R.team), FString::FromInt(R.wins), FString::FromInt(R.losses), FString::FromInt(R.ties), FString::Printf(TEXT("%.3f"), R.pct)};
			Row.bMark = R.team == Session->Franchise()->Team();
			Table1.Add(MoveTemp(Row));
		}
		const auto& Rounds = W.Pack().leagues[0].postseason.rounds;
		for (std::size_t I = 0; I < Year->series.size() && I < Rounds.size(); ++I)
		{
			const auto& X = Year->series[I];
			if (!X.done)
			{
				continue;
			}
			const bool bHigh = X.winner == X.higher;
			FRow Row;
			// 위 순위 구단이 안고 시작한 승수는 빼고 실제 경기 결과만 적는다
			const int32 High = X.winsHigher - Rounds[I].higherStartWins;
			Row.Cells = {KbuToFString(Rounds[I].nameKo).Replace(TEXT(" 결정전"), TEXT("")), Short(X.winner), FString::Printf(TEXT("%d : %d"), bHigh ? High : X.winsLower, bHigh ? X.winsLower : High), Short(bHigh ? X.lower : X.higher)};
			Table2.Add(MoveTemp(Row));
		}
	}
	Mid->AddSlot().AutoHeight().Padding(0, 0, 0, 8)[Text(FString::Printf(TEXT("%d 정규시즌"), HonorYear), 20, KbuInk, true)];
	Mid->AddSlot().FillHeight(1.0f)[Table({{TEXT("순위"), 50}, {TEXT("구단"), 120}, {TEXT("승"), 46}, {TEXT("패"), 46}, {TEXT("무"), 40}, {TEXT("승률"), 70}}, Table1, -1.0f, FString(), 36)];
	Mid->AddSlot().AutoHeight().Padding(0, 10, 0, 8)[Text(TEXT("포스트시즌"), 20, KbuInk, true)];
	Mid->AddSlot().AutoHeight()[SNew(SBox).HeightOverride(220)[Table({{TEXT("시리즈"), 160}, {TEXT("우승"), 84}, {TEXT("결과"), 76}, {TEXT("상대"), 84}}, Table2, -1.0f, FString(), 40)]];
	return Split(Bands(List, TEXT("honors"), 74), SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().FillWidth(0.94f).Padding(0, 0, 16, 0)[Paper(Mid, FMargin(24, 22, 14, 18))]
		+ SHorizontalBox::Slot().FillWidth(1.1f)[Paper(SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 16)[SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0, 0, 20, 0)[Badge(Years[HonorYear] ? Years[HonorYear]->champion : TeamId(), 100)]
				+ SHorizontalBox::Slot().FillWidth(1.0f).VAlign(VAlign_Center)[Stat(Years[HonorYear] ? Short(Years[HonorYear]->champion) + TEXT(" 우승") : FString(TEXT("진행 중")), FString::Printf(TEXT("%d 한국시리즈"), HonorYear), 38)]]
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 8)[Text(TEXT("수상자"), 22, KbuInk, true)]
			+ SVerticalBox::Slot().FillHeight(1.0f)[Table({{TEXT("상"), 200}, {TEXT("선수"), 104}, {TEXT("구단"), 78}, {TEXT("기록"), 104}}, Prizes, -1.0f, TEXT("prizes"), 48)], FMargin(24, 22, 14, 18))], 530);
}

// ---------------------------------------------------------------- 살림·코치

TSharedRef<SWidget> SKbuUi::Office()
{
	using namespace kbu::universe;
	const auto& W = World();
	const TeamId Team = Session->Franchise()->Team();
	const int32 Year = W.State().date.Year();
	TSharedRef<SVerticalBox> Left = SNew(SVerticalBox);
	if (const TeamFinance* Purse_ = W.Finance(Team))
	{
		Left->AddSlot().AutoHeight().Padding(0, 0, 18, 12)[Card(SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 16)[SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().FillWidth(1.5f)[Stat(MoneyText(Purse_->balance), TEXT("남은 돈"), 30, Purse_->balance < 0 ? Hex(0xB94646) : KbuInk)]
				+ SHorizontalBox::Slot().FillWidth(0.7f)[Stat(FString::Printf(TEXT("%.0f"), Purse_->popularity), TEXT("인기도"), 32)]
				+ SHorizontalBox::Slot().FillWidth(1.5f)[Stat(MoneyText(W.CapUpper(Year) - W.CapPayroll(Team, Year)), TEXT("샐러리캡 여유"), 30)]
				+ SHorizontalBox::Slot().FillWidth(0.8f)[Stat(KbuToFString(std::string(GmStyleKo(Purse_->style))), TEXT("단장 성향"), 30)]]
			+ SVerticalBox::Slot().AutoHeight()[Purse()], Hex(0xF8FAFB, 0.90f), FMargin(28, 18))];
		std::vector<const SeasonLedger*> Books;
		// 시즌이 끝나 장부를 넘긴 뒤에는 올해 장부가 지난 시즌 쪽에도 있을 수 있다
		if (Purse_->history.empty() || Purse_->history.back().year != Purse_->current.year)
		{
			Books.push_back(&Purse_->current);
		}
		for (auto It = Purse_->history.rbegin(); It != Purse_->history.rend() && Books.size() < 4; ++It)
		{
			Books.push_back(&*It);
		}
		TArray<FColumn> Columns = {{TEXT("항목"), 170}};
		for (const SeasonLedger* B : Books)
		{
			Columns.Add({B == &Purse_->current ? FString::Printf(TEXT("%d (지금까지)"), B->year) : FString::FromInt(B->year), 150});
		}
		TArray<FRow> Rows;
		auto Line = [&](const FString& Name, TFunction<FString(const SeasonLedger&)> Value, const FLinearColor& Color, bool bMark = false)
		{
			FRow R;
			R.Cells.Add(Name);
			for (const SeasonLedger* B : Books)
			{
				R.Cells.Add(Value(*B));
			}
			R.Color = Color;
			R.bSum = bMark;
			Rows.Add(MoveTemp(R));
		};
		Line(TEXT("손익"), [](const SeasonLedger& B) { return MoneyText(B.Net()); }, KbuInk, true);
		for (const bool bIn : {true, false})
		{
			Line(bIn ? TEXT("수입") : TEXT("지출"), [bIn](const SeasonLedger& B)
				{
					Money Sum = 0;
					for (const Money V : B.sum)
					{
						Sum += (V > 0) == bIn ? V : 0;
					}
					return MoneyText(Sum);
				}, bIn ? KbuGood : KbuBad, true);
			for (std::size_t I = 0; I < kLedgerCatCount; ++I)
			{
				const bool bHere = std::any_of(Books.begin(), Books.end(), [I, bIn](const SeasonLedger* B) { return B->sum[I] != 0 && (B->sum[I] > 0) == bIn; });
				if (bHere)
				{
					Line(TEXT("   ") + KbuToFString(std::string(LedgerCatKo(static_cast<LedgerCat>(I)))), [I, bIn](const SeasonLedger& B) { return B.sum[I] != 0 && (B.sum[I] > 0) == bIn ? MoneyText(B.sum[I]) : FString(TEXT("-")); }, KbuInk);
				}
			}
		}
		Line(TEXT("홈 관중"), [](const SeasonLedger& B) { return B.homeGames > 0 ? FString::Printf(TEXT("%s명 (%d경기)"), *FString::FormatAsNumber(static_cast<int32>(B.attendance)), B.homeGames) : FString(TEXT("-")); }, KbuInk);
		Line(TEXT("경기당 관중"), [](const SeasonLedger& B) { return B.homeGames > 0 ? FString::Printf(TEXT("%s명"), *FString::FormatAsNumber(static_cast<int32>(B.attendance / B.homeGames))) : FString(TEXT("-")); }, KbuInk);
		Left->AddSlot().FillHeight(1.0f)[Table(Columns, Rows, -1.0f, TEXT("ledger"), 50)];
	}
	std::vector<const Staff*> Crew;
	for (const Staff& S : W.State().staff)
	{
		if (S.team == Team && !S.retired)
		{
			Crew.push_back(&S);
		}
	}
	std::sort(Crew.begin(), Crew.end(), [](const Staff* A, const Staff* B) { return A->role != B->role ? A->role < B->role : A->id < B->id; });
	TArray<FRow> Rows;
	for (const Staff* S : Crew)
	{
		FRow R;
		R.Cells = {KbuToFString(std::string(StaffRoleKo(S->role))), KbuToFString(S->name), FString::FromInt(Year - S->birthYear), FString::FromInt(S->teaching), FString::FromInt(S->tactics), FString::FromInt(S->medical), FString::FromInt(S->evaluation),
			S->contractUntil > 0 ? FString::Printf(TEXT("%d년"), S->contractUntil) : TEXT("-")};
		if (S->formerPlayer.IsValid())
		{
			R.Click = [this, Id = S->formerPlayer] { OpenPlayer(Id); };
		}
		Rows.Add(MoveTemp(R));
	}
	return Split(Left, Fit(Paper(SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight()[Text(TEXT("코치진"), 30, KbuInk, true)]
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 2, 0, 14)[Wrap(TEXT("선임과 재계약은 구단이 알아서 합니다. 지도는 성장, 의무는 회복, 평가는 스카우트 정확도에 쓰입니다"), 16, KbuDim)]
		+ SVerticalBox::Slot().FillHeight(1.0f)[Table({{TEXT("역할"), 134}, {TEXT("이름"), 92}, {TEXT("나이"), 56}, {TEXT("지도"), 56}, {TEXT("전술"), 56}, {TEXT("의무"), 56}, {TEXT("평가"), 56}, {TEXT("계약"), 84}}, Rows, -1.0f, TEXT("crew"), 54)], FMargin(28, 28, 12, 20))), 960);
}

// ---------------------------------------------------------------- 화면 확인용 자동 누르기
// 파일 한 줄에 단추 하나. "#2 이름" 은 같은 이름 중 세 번째, "~글자" 는 표의 줄, "*글자" 는 그 글자가 든 단추, "!shot 이름" 은 캡처, "!wait" 는 시즌 진행이 끝날 때까지.

namespace
{
bool FindLabel(const TSharedRef<SWidget>& At, const FString& Label, const TCHAR* Holder, int32& Skip, TArray<TSharedRef<SWidget>>& Path)
{
	Path.Add(At);
	if (At->GetType() == TEXT("STextBlock"))
	{
		const FString Text = StaticCastSharedRef<STextBlock>(At)->GetText().ToString();
		const bool bSame = Label.StartsWith(TEXT("*")) ? Text.Contains(Label.Mid(1)) : Text == Label;
		if (bSame && Path.ContainsByPredicate([Holder](const TSharedRef<SWidget>& W) { return W->GetType() == Holder; }) && Skip-- == 0)
		{
			return true;
		}
	}
	FChildren* Children = At->GetAllChildren();
	for (int32 I = 0; Children && I < Children->Num(); ++I)
	{
		if (FindLabel(Children->GetChildAt(I), Label, Holder, Skip, Path))
		{
			return true;
		}
	}
	Path.Pop();
	return false;
}
} // namespace

void SKbuUi::RunClicks()
{
	auto Log = [](const FString& S) { UE_LOG(LogTemp, Display, TEXT("[누르기] %s"), *S); };
	const FString Said = Session->Message.IsEmpty() && Session->Franchise() ? Session->Franchise()->Status() : Session->Message;
	if (Said != ClickSaid)
	{
		ClickSaid = Said;
		Log(TEXT("   → ") + Said);
	}
	if (++ClickWait < 12)
	{
		return;
	}
	FString Line = Clicks[0].TrimStartAndEnd();
	auto Next = [this] { Clicks.RemoveAt(0); ClickWait = 0; };
	if (Line.IsEmpty())
	{
		Next();
		return;
	}
	if (Line == TEXT("!intro")) // 경기 전 소개가 나올 때까지
	{
		if (Session->Introducing() && Session->Match()->Replay().ShownEvents().size() > 2)
		{
			Next();
		}
		return;
	}
	if (Line.RemoveFromStart(TEXT("!clutch"))) // 크기가 그 이상인 승부처가 나올 때까지. 작은 것은 건너뛴다
	{
		if (Session->AtClutch() && Session->ClutchCount() == ClutchSeen)
		{
			if (Session->ClutchBig() >= FCString::Atoi(*Line))
			{
				Log(TEXT("승부처: ") + MomentName());
				Next();
				return;
			}
			Session->Answer(EKbuClutch::Skip);
		}
		if (Session->Passing())
		{
			Session->Hurry();
		}
		return;
	}
	if (Line.RemoveFromStart(TEXT("!speed")))
	{
		Session->Speed = FCString::Atof(*Line);
		Next();
		return;
	}
	if (Line == TEXT("!throw")) // 우리가 던질 차례까지
	{
		if (Session->AtClutch())
		{
			Session->Answer(Session->ClutchState().FieldingTeam() == Session->MySide() ? EKbuClutch::Play : EKbuClutch::Skip);
		}
		else if (Session->Passing())
		{
			Session->Hurry();
		}
		else if (Session->Input() && (Session->Input()->Prompt().Meter >= 0.0 || Session->Input()->Pinpoint().Phase() != EKbuPin::Off))
		{
			Next();
		}
		return;
	}
	if (Line == TEXT("!caption")) // 큰 자막이 뜰 때까지
	{
		FString Big, Sub;
		int32 Team = -1;
		if (Session->AtClutch())
		{
			Session->Answer(EKbuClutch::Watch);
		}
		else if (Session->Passing())
		{
			Session->WatchOn(true);
		}
		if (!MenuOpen() && Caption(Big, Sub, Team))
		{
			Log(TEXT("자막: ") + Big + TEXT(" / ") + Sub);
			Next();
		}
		return;
	}
	if (Line == TEXT("!pass")) // 빨리 넘기는 장면이 나올 때까지
	{
		if (Session->AtClutch())
		{
			Session->Answer(EKbuClutch::Skip);
		}
		if (Session->Passing())
		{
			Next();
		}
		return;
	}
	if (Line == TEXT("!wait"))
	{
		if (!Session->Franchise() || !Session->Franchise()->Advancing())
		{
			Next();
		}
		return;
	}
	if (Line.RemoveFromStart(TEXT("!pad "))) // 패드로 누른 것처럼: 방향, 선택, 뒤로, X, Y, 옆 화면, 설정
	{
		const TCHAR* Names[] = {TEXT("up"), TEXT("down"), TEXT("left"), TEXT("right"), TEXT("rollup"), TEXT("rolldown"), TEXT("ok"), TEXT("back"), TEXT("x"), TEXT("y"), TEXT("prev"), TEXT("next"), TEXT("menu")};
		for (int32 I = 0; I < UE_ARRAY_COUNT(Names); ++I)
		{
			if (Line == Names[I])
			{
				Pad(static_cast<EKbuPad>(I), true);
			}
		}
		const auto W = KbuCursor.Pin();
		const auto Pick = W ? W->GetMetaData<FKbuPick>() : nullptr;
		Log(TEXT("패드 ") + Line + TEXT(" → ") + (Pick ? Pick->Name : FString(TEXT("없음"))));
		Next();
		return;
	}
	if (Line == TEXT("!msg")) // 지금 아래에 뜬 알림을 기록에 남긴다
	{
		Log(TEXT("알림: ") + Session->Message);
		Next();
		return;
	}
	if (Line == TEXT("!quit"))
	{
		FPlatformMisc::RequestExit(false);
		Next();
		return;
	}
	if (Line.RemoveFromStart(TEXT("!shot ")))
	{
		FString Dir;
		FParse::Value(FCommandLine::Get(), TEXT("KbuShotDir="), Dir);
		FScreenshotRequest::RequestScreenshot(Dir / Line + TEXT(".png"), true, false);
		Next();
		return;
	}
	if (Line.StartsWith(TEXT("!drill "))) // 연습을 타자 N명까지 AI 추천대로 진행
	{
		const auto Hands = Session->Input();
		if (!Session->Practicing() || !Hands || Session->PracticeScore().Batters >= FCString::Atoi(*Line.Mid(7)))
		{
			const FKbuPracticeScore S = Session->PracticeScore();
			Log(FString::Printf(TEXT("연습 %d번째 묶음, 타자 %d 투구 %d 삼진 %d 볼넷 %d 안타 %d"), Session->PracticeRound(), S.Batters, S.Pitches, S.Strikeouts, S.Walks, S.Hits));
			Next();
			return;
		}
		Session->Speed = 8.0f;
		if (!Hands->Prompt().Title.IsEmpty())
		{
			Hands->Press(Hands->Prompt().Options.IsEmpty() ? EKbuButton::Ai : EKbuButton::Confirm);
		}
		return;
	}
	if (Line.RemoveFromStart(TEXT("!find ")) && WantBox)
	{
		WantBox->SetText(FText::FromString(Line));
		Log(TEXT("찾기 ") + Line);
		Next();
		return;
	}
	if (Line.RemoveFromStart(TEXT("!room ")))
	{
		RoomName = Line; // 과거 기록실의 이름 찾기
		Session->Touch();
		Log(TEXT("기록실에서 찾기 ") + Line);
		Next();
		return;
	}
	const bool bRow = Line.RemoveFromStart(TEXT("~"));
	int32 Skip = 0;
	if (Line.StartsWith(TEXT("#")))
	{
		FString Count;
		Line.RightChopInline(1);
		Line.Split(TEXT(" "), &Count, &Line);
		Skip = FCString::Atoi(*Count);
	}
	TArray<TSharedRef<SWidget>> Path;
	TSharedPtr<SWidget> Hit;
	const TCHAR* Holder = bRow ? TEXT("SBorder") : TEXT("SButton");
	if (FindLabel(Body.ToSharedRef(), Line, Holder, Skip, Path))
	{
		for (int32 I = Path.Num() - 1; I >= 0 && !Hit; --I)
		{
			Hit = Path[I]->GetType() == Holder ? Path[I].ToSharedPtr() : nullptr;
		}
	}
	const FGeometry Geo = Hit ? Hit->GetTickSpaceGeometry() : FGeometry();
	const FVector2D Pos = Geo.LocalToAbsolute(Geo.GetLocalSize() * 0.5);
	// 화면과 목록 칸 안에 들어와 있어야 누를 수 있다
	bool bReach = Hit && Geo.GetLocalSize().X > 1.0 && Body->GetTickSpaceGeometry().IsUnderLocation(Pos);
	for (const TSharedRef<SWidget>& W : Path)
	{
		bReach &= W->GetType() != TEXT("SScrollBox") || W->GetTickSpaceGeometry().IsUnderLocation(Pos);
	}
	if (!bReach)
	{
		for (int32 I = Path.Num() - 1; Hit && I >= 0; --I)
		{
			if (Path[I]->GetType() == TEXT("SScrollBox")) // 목록 밖이면 보이게 옮기고 다음 프레임에 다시
			{
				StaticCastSharedRef<SScrollBox>(Path[I])->ScrollDescendantIntoView(Hit, false, EDescendantScrollDestination::Center);
				break;
			}
		}
		if (ClickWait > 120)
		{
			Log((Hit ? TEXT("실패(가려짐): ") : TEXT("실패(없음): ")) + Line);
			Next();
		}
		return;
	}
	Log(Line);
	const FPointerEvent Event(0, Pos, Pos, TSet<FKey>{EKeys::LeftMouseButton}, EKeys::LeftMouseButton, 0.0f, FModifierKeysState());
	if (!bRow)
	{
		StaticCastSharedRef<SButton>(Hit.ToSharedRef())->SetClickMethod(EButtonClickMethod::MouseDown);
	}
	Next(); // 누르면 화면이 바뀌므로 먼저 넘긴다
	Hit->OnMouseButtonDown(Geo, Event);
}
// ---------------------------------------------------------------- 경기

namespace
{
const uint32 KbuSoft = 0xC3CCD5; // 어두운 판 위의 작은 글자

// 그림 위의 어두운 판
TSharedRef<SBorder> Shade(TSharedRef<SWidget> Inside, const FMargin& Pad = FMargin(0), float Alpha = 0.92f, EVerticalAlignment Up = VAlign_Center)
{
	return SNew(SBorder).BorderImage(White()).BorderBackgroundColor(Hex(0x121D2A, Alpha)).VAlign(Up).Padding(Pad)[Inside];
}

// 아래로 갈수록 어두워지는 막. 흰 글자의 단추 안내가 잔디 위에서도 읽힌다
const FSlateBrush* Dusk()
{
	static FSlateBrush Brush;
	if (!Brush.GetResourceObject())
	{
		FImage Veil;
		Veil.Init(1, 256, ERawImageFormat::BGRA8, EGammaSpace::sRGB);
		for (int32 Y = 0; Y < 256; ++Y)
		{
			Veil.AsBGRA8()[Y] = FColor(14, 24, 36, static_cast<uint8>(FMath::RoundToInt(FMath::Clamp((Y / 255.0f - 0.58f) / 0.42f, 0.0f, 1.0f) * 0.80f * 255.0f)));
		}
		if (UTexture2D* Made = FImageUtils::CreateTexture2DFromImage(Veil))
		{
			Made->AddToRoot();
			Brush.SetResourceObject(Made);
			Brush.ImageSize = FVector2D(1, 256);
			Brush.DrawAs = ESlateBrushDrawType::Image;
		}
	}
	return &Brush;
}

// 그림 위의 큰 단추. 고르면 노란색
TSharedRef<SWidget> Block(const FString& Label, TFunction<void()> Run, bool bStart = false, float Tall = 75.0f)
{
	const TSharedRef<SButton> Button = Click(Run);
	const TWeakPtr<SWidget> Self = Button;
	Button->SetContent(SNew(SBox).HeightOverride(Tall)[SNew(SBorder).BorderImage(White()).HAlign(HAlign_Center).VAlign(VAlign_Center).Padding(FMargin(16, 0, 16, 2))
		.BorderBackgroundColor_Lambda([Self] { return FSlateColor(Hot(Self) ? Hex(KbuYellow) : Hex(0x121D2A, 0.94f)); })
			[SNew(STextBlock).Text(FText::FromString(Label)).Font(Font(20, true)).ColorAndOpacity_Lambda([Self] { return FSlateColor(Hot(Self) ? Hex(KbuNavy) : FLinearColor::White); })]]);
	return Pickable(Button, MoveTemp(Run), Label, bStart);
}

// 던지는 힘의 게이지: 초록 칸에서 멈추면 잘 들어간다
class SKbuGauge : public SLeafWidget
{
public:
	SLATE_BEGIN_ARGS(SKbuGauge) {}
		SLATE_ARGUMENT(TFunction<FKbuPrompt()>, Prompt)
	SLATE_END_ARGS()
	void Construct(const FArguments& In) { Ask = In._Prompt; }
	virtual FVector2D ComputeDesiredSize(float) const override { return FVector2D(600, 26); }
	virtual int32 OnPaint(const FPaintArgs& Args, const FGeometry& Geo, const FSlateRect& Cull, FSlateWindowElementList& Out, int32 Layer, const FWidgetStyle& Style, bool bEnabled) const override
	{
		const FKbuPrompt P = Ask();
		const float W = Geo.GetLocalSize().X;
		const float H = Geo.GetLocalSize().Y;
		auto Box = [&](int32 Up, double From, double To, float Top, const FLinearColor& Color)
		{
			FSlateDrawElement::MakeBox(Out, Layer + Up, Geo.ToPaintGeometry(FVector2f((To - From) * W, H - Top * 2.0f), FSlateLayoutTransform(FVector2f(From * W, Top))), White(), ESlateDrawEffect::None, Color);
		};
		Box(0, 0.0, 1.0, 4, FLinearColor(1, 1, 1, 0.16f));
		if (P.SweetHalf > 0.0)
		{
			Box(1, FMath::Clamp(P.Sweet - P.SweetHalf, 0.0, 1.0), FMath::Clamp(P.Sweet + P.SweetHalf, 0.0, 1.0), 4, P.bAccuracy ? Hex(0x4A8CFF) : Hex(0x4CC46A));
		}
		const double Half_ = 2.5 / FMath::Max(W, 1.0f);
		if (P.MeterPower >= 0.0)
		{
			Box(2, P.MeterPower - Half_, P.MeterPower + Half_, 2, Hex(KbuYellow));
		}
		Box(3, P.Meter - Half_, P.Meter + Half_, 0, FLinearColor::White);
		return Layer + 3;
	}

private:
	TFunction<FKbuPrompt()> Ask;
};

// 구단 색을 위는 밝고 아래는 짙게. 아주 어두운 색(남색·검정)도 위쪽은 색이 살아나게 밝힌다
void TeamShade(const FLinearColor& Main, FLinearColor& Top, FLinearColor& Bottom)
{
	const FColor C = Main.ToFColor(true);
	const FLinearColor Hsv = FLinearColor(C.R / 255.0f, C.G / 255.0f, C.B / 255.0f).LinearRGBToHSV(); // 눈에 보이는 밝기 기준
	auto Make = [&Hsv](float V)
	{
		const FLinearColor Rgb = FLinearColor(Hsv.R, Hsv.G, FMath::Clamp(V, 0.0f, 1.0f)).HSVToLinearRGB();
		return FLinearColor(FColor(FMath::RoundToInt(Rgb.R * 255), FMath::RoundToInt(Rgb.G * 255), FMath::RoundToInt(Rgb.B * 255)));
	};
	Top = Make(FMath::Max(Hsv.B * 1.12f, FMath::Min(Hsv.B * 2.3f, 0.62f) + (Hsv.B < 0.1f ? 0.24f : 0.0f)));
	Bottom = Make(Hsv.B * 0.52f);
}

// 중계 그래픽의 바탕: 위에서 아래로 그라데이션, 그 위에 비스듬한 빛 (시안 out/hud_sian/hud_b.png)
class SKbuGloss : public SLeafWidget
{
public:
	SLATE_BEGIN_ARGS(SKbuGloss) : _Top(FLinearColor::White), _Bottom(FLinearColor::White), _Shine(0.12f), _At(0.55f) {}
		SLATE_ARGUMENT(FLinearColor, Top)
		SLATE_ARGUMENT(FLinearColor, Bottom)
		SLATE_ARGUMENT(float, Shine)
		SLATE_ARGUMENT(float, At) // 빛이 시작하는 자리 (폭에 대한 비율)
	SLATE_END_ARGS()
	void Construct(const FArguments& In)
	{
		Top = In._Top;
		Bottom = In._Bottom;
		Shine = In._Shine;
		At = In._At;
	}
	virtual FVector2D ComputeDesiredSize(float) const override { return FVector2D::ZeroVector; }
	virtual int32 OnPaint(const FPaintArgs&, const FGeometry& Geo, const FSlateRect&, FSlateWindowElementList& Out, int32 Layer, const FWidgetStyle&, bool) const override
	{
		const FVector2f Size = Geo.GetLocalSize();
		TArray<FSlateGradientStop> Stops;
		Stops.Add(FSlateGradientStop(FVector2D(0, 0), Top));
		Stops.Add(FSlateGradientStop(FVector2D(0, Size.Y), Bottom));
		FSlateDrawElement::MakeGradient(Out, Layer, Geo.ToPaintGeometry(), Stops, Orient_Horizontal);
		// 비스듬한 빛: 왼쪽 가장자리가 또렷하고 오른쪽으로 사라진다
		const float X = Size.X * At;
		const float Lean = FMath::Min(Size.Y * 0.9f, X);
		const float Far = FMath::Min(Size.X * 0.42f, Size.X - X);
		const FVector2f P[4] = {{X, 0}, {X + Far, 0}, {X + Far - Lean, Size.Y}, {X - Lean, Size.Y}};
		const FColor Lit = FLinearColor(1, 1, 1, Shine).ToFColor(false);
		const FColor Off(255, 255, 255, 0);
		TArray<FSlateVertex> Verts;
		for (int32 I = 0; I < 4; ++I)
		{
			Verts.Add(FSlateVertex::Make<ESlateVertexRounding::Disabled>(Geo.GetAccumulatedRenderTransform(), P[I], FVector2f::ZeroVector, I == 0 || I == 3 ? Lit : Off));
		}
		FSlateDrawElement::MakeCustomVerts(Out, Layer + 1, FSlateApplication::Get().GetRenderer()->GetResourceHandle(*White()), Verts, {0, 1, 2, 0, 2, 3}, nullptr, 0, 0);
		return Layer + 1;
	}

private:
	FLinearColor Top, Bottom;
	float Shine = 0.0f;
	float At = 0.0f;
};

TSharedRef<SWidget> Gloss(TSharedRef<SWidget> In, const FLinearColor& Top, const FLinearColor& Bottom, float Shine, float At, const FMargin& Pad, EHorizontalAlignment Side = HAlign_Fill)
{
	return SNew(SOverlay)
		+ SOverlay::Slot()[SNew(SKbuGloss).Top(Top).Bottom(Bottom).Shine(Shine).At(At)]
		+ SOverlay::Slot().HAlign(Side).VAlign(VAlign_Center).Padding(Pad)[In];
}

// 흰 줄의 바탕: 위는 희고 아래는 옅은 회색
TSharedRef<SWidget> WhiteRow(TSharedRef<SWidget> In, const FMargin& Pad, float At = 0.6f, EHorizontalAlignment Side = HAlign_Fill)
{
	return Gloss(In, Hex(0xFBFBFD), Hex(0xDEDFE5), 0.55f, At, Pad, Side);
}

// 판정별 색: 볼 초록, 스트라이크 노랑, 헛스윙 빨강, 파울 주황, 친 공 파랑
FLinearColor CallColor(kbu::match::PitchCall Call)
{
	using kbu::match::PitchCall;
	switch (Call)
	{
	case PitchCall::Ball:
	case PitchCall::HitByPitch: return Hex(0x12A348);
	case PitchCall::CalledStrike: return Hex(0xFFD400);
	case PitchCall::SwingingStrike:
	case PitchCall::FoulTip: return Hex(0xF00A14);
	case PitchCall::InPlay: return Hex(0x2F7BEA);
	default: return Hex(0xFF8A00);
	}
}

bool IsBallCall(kbu::match::PitchCall Call) { return Call == kbu::match::PitchCall::Ball || Call == kbu::match::PitchCall::HitByPitch; }

// 판정 표시 하나: 판정 색 동그라미
class SKbuCallMark : public SLeafWidget
{
public:
	SLATE_BEGIN_ARGS(SKbuCallMark) {}
		SLATE_ARGUMENT(TFunction<std::optional<kbu::match::PitchCall>()>, Call)
	SLATE_END_ARGS()
	void Construct(const FArguments& In) { Ask = In._Call; ForceVolatile(true); }
	virtual FVector2D ComputeDesiredSize(float) const override { return FVector2D(14, 14); }
	virtual int32 OnPaint(const FPaintArgs&, const FGeometry& Geo, const FSlateRect&, FSlateWindowElementList& Out, int32 Layer, const FWidgetStyle&, bool) const override
	{
		if (const auto Call = Ask())
		{
			const float D = Geo.GetLocalSize().X * 0.94f;
			FSlateDrawElement::MakeBox(Out, Layer, Geo.ToPaintGeometry(FVector2f(D), FSlateLayoutTransform((Geo.GetLocalSize() - FVector2f(D)) * 0.5f)), Circle(D), ESlateDrawEffect::None, CallColor(*Call));
		}
		return Layer;
	}

private:
	TFunction<std::optional<kbu::match::PitchCall>()> Ask;
};

// 핀포인트 투구의 둥근 판 (MLB The Show 26): 따라 그릴 모양, 시범, 줄어드는 고리, 지나온 길, 결과 세 줄
class SKbuPinBoard : public SLeafWidget
{
public:
	SLATE_BEGIN_ARGS(SKbuPinBoard) {}
	SLATE_END_ARGS()
	void Construct(const FArguments&, UKbuSession* In)
	{
		Session = In;
		ForceVolatile(true);
		SetVisibility(EVisibility::HitTestInvisible);
	}
	virtual FVector2D ComputeDesiredSize(float) const override { return FVector2D(700, 236); }
	virtual int32 OnPaint(const FPaintArgs&, const FGeometry& Geo, const FSlateRect&, FSlateWindowElementList& Out, int32 Layer, const FWidgetStyle&, bool) const override
	{
		const UKbuSession* S = Session.Get();
		const auto Hands = S && !S->Replaying() ? S->Input() : nullptr;
		if (!Hands || Hands->Pinpoint().Phase() == EKbuPin::Off)
		{
			return Layer;
		}
		const FKbuPinpoint& Pin = Hands->Pinpoint();
		const EKbuPin Now = Pin.Phase();
		constexpr float R = 86.0f;
		const FVector2f Mid(Geo.GetLocalSize().X * 0.5f, 108.0f);
		const float Alpha = Now == EKbuPin::Result ? FMath::Clamp(static_cast<float>(FKbuPinpoint::ResultSec - Pin.ResultClock()) / 0.3f, 0.0f, 1.0f) : 1.0f;
		const FLinearColor Cyan = Hex(0x35E0E6);
		const FLinearColor Marks[] = {Hex(0x35C94A), Hex(0xF2C318), Hex(0xE23B30)};
		auto Tint = [Alpha](FLinearColor C, float A = 1.0f) { C.A *= A * Alpha; return C; };
		auto Spot = [&](const FVector2f& P) { return Mid + FVector2f(P.X, -P.Y) * R; };
		auto Disc = [&](int32 Up, const FVector2f& At, float D, const FLinearColor& C)
		{
			FSlateDrawElement::MakeBox(Out, Layer + Up, Geo.ToPaintGeometry(FVector2f(D), FSlateLayoutTransform(At - FVector2f(D * 0.5f))), Circle(D), ESlateDrawEffect::None, C);
		};
		auto Path = [&](int32 Up, const TArray<FVector2f>& Points, const FLinearColor& C, float Thick)
		{
			if (Points.Num() > 1)
			{
				FSlateDrawElement::MakeLines(Out, Layer + Up, Geo.ToPaintGeometry(), Points, ESlateDrawEffect::None, C, true, Thick);
			}
		};
		auto Arc = [&](int32 Up, const FVector2f& At, float Radius, float From, float To, const FLinearColor& C, float Thick)
		{
			TArray<FVector2f> Points;
			const int32 Steps = FMath::Max(6, FMath::CeilToInt(Radius * FMath::Abs(To - From) / 230.0f));
			for (int32 I = 0; I <= Steps; ++I)
			{
				const float A = FMath::DegreesToRadians(FMath::Lerp(From, To, static_cast<float>(I) / Steps));
				Points.Add(At + FVector2f(FMath::Sin(A), -FMath::Cos(A)) * Radius);
			}
			Path(Up, Points, C, Thick);
		};
		// 판
		Disc(0, Mid, R * 2.0f + 10.0f, Tint(Hex(0x0A1017, 0.66f)));
		Arc(1, Mid, R + 4.0f, 0, 360, Tint(Hex(0x9AA3AC, 0.85f)), 1.6f);
		Arc(1, Mid, R, 0, 360, Tint(Hex(0x6E7780, 0.55f)), 2.0f);
		TArray<FVector2f> Line;
		for (const FVector2f& P : Pin.Shape())
		{
			Line.Add(Spot(P));
		}
		Path(2, Line, Tint(Hex(0xA9B0B7, 0.80f)), 5.0f);
		// 시범: 흰 점과 청록 꼬리
		if (Now == EKbuPin::Demo)
		{
			TArray<FVector2f> Tail;
			for (int32 I = 0; I <= 14; ++I)
			{
				Tail.Add(Spot(FVector2f(Pin.Demo(I * 0.025))));
			}
			Path(3, Tail, Tint(Cyan), 5.0f);
			Disc(7, Tail[0], 13.0f, Tint(FLinearColor::White));
		}
		// 지나온 길: 알맞으면 초록, 벗어나거나 빠르고 느리면 노랑, 크게 벗어나면 빨강
		const auto& Trail = Pin.Trail();
		for (int32 I = 1, Start = 0; I <= Trail.Num(); ++I)
		{
			if (I == Trail.Num() || Trail[I].Grade != Trail[Start].Grade)
			{
				TArray<FVector2f> Part;
				for (int32 K = FMath::Max(0, Start - 1); K < I; ++K)
				{
					Part.Add(Spot(Trail[K].At));
				}
				Path(4, Part, Tint(Marks[Trail[Start].Grade]), 5.0f);
				Start = I;
			}
		}
		// 위아래의 작은 고리와 놓을 방향
		const FVector2f Top = Spot(FVector2f(0, 1));
		const FVector2f Low = Spot(FVector2f(Pin.ReleaseAt()));
		Arc(5, Top, 7.0f, 0, 360, Tint(Cyan), 2.4f);
		Arc(5, Low, 7.0f, 0, 360, Tint(Cyan), 2.4f);
		const FVector2f Way = (Low - Mid).GetSafeNormal();
		const FVector2f Across(-Way.Y, Way.X);
		for (int32 I = 0; I <= 9; ++I) // 놓을 자리를 가리키는 세모
		{
			const FVector2f At = Low + Way * (12.0f + I);
			Path(5, {At - Across * (0.4f + I * 0.55f), At + Across * (0.4f + I * 0.55f)}, Tint(FLinearColor::White), 1.6f);
		}
		// 네 토막 고리가 작은 고리까지 줄어드는 것이 알맞은 때다
		auto Shrink = [&](const FVector2f& At, double Left)
		{
			if (Left >= 0.0)
			{
				const float Wide = 9.5f + 27.0f * static_cast<float>(Left);
				for (int32 I = 0; I < 4; ++I)
				{
					Arc(6, At, Wide, I * 90.0f + 14.0f, I * 90.0f + 76.0f, Tint(Cyan), 4.2f);
				}
			}
		};
		Shrink(Top, Pin.TopRing());
		Shrink(Low, Pin.BottomRing());
		if (Now == EKbuPin::Trace || Now == EKbuPin::Hold)
		{
			Disc(7, Spot(FVector2f(Pin.Stick())), 13.0f, Tint(FLinearColor::White));
		}
		if (Now != EKbuPin::Result)
		{
			return Layer + 7;
		}

		// 결과: 당긴 선과 세 줄
		const FKbuPinScore& Score = Pin.Score();
		const FLinearColor Blue = Hex(0x2F9BFF);
		TArray<FVector2f> Pulled = {Top};
		for (const FVector2f& P : Pin.Flick())
		{
			Pulled.Add(Spot(P));
		}
		const int32 Worst = FMath::Max(Score.Grades[1], Score.Grades[2]);
		Path(6, Pulled, Tint(Worst == 0 ? Blue : Worst == 1 ? Marks[0] : Marks[1]), 5.0f);
		const TSharedRef<FSlateFontMeasure> Ruler = FSlateApplication::Get().GetRenderer()->GetFontMeasureService();
		auto Write = [&](int32 Up, const FString& Words, const FSlateFontInfo& Face, const FVector2f& At, const FLinearColor& C)
		{
			FSlateDrawElement::MakeText(Out, Layer + Up, Geo.ToPaintGeometry(FVector2f(Geo.GetLocalSize()), FSlateLayoutTransform(At)), Words, Face, ESlateDrawEffect::None, C);
		};
		const float X = Mid.X + R + 26.0f;
		if (Score.bPerfect)
		{
			const FSlateFontInfo Big = FCoreStyle::GetDefaultFontStyle("BoldItalic", 25);
			Write(8, TEXT("PERFECT!"), Big, FVector2f(X + 2, 12), Tint(FLinearColor(0, 0, 0, 0.7f)));
			Write(9, TEXT("PERFECT!"), Big, FVector2f(X, 10), Tint(FLinearColor::White));
			FSlateDrawElement::MakeBox(Out, Layer + 8, Geo.ToPaintGeometry(FVector2f(212, 2), FSlateLayoutTransform(FVector2f(X, 51)))
				, White(), ESlateDrawEffect::None, Tint(FLinearColor(1, 1, 1, 0.9f)));
		}
		const TCHAR* Paces[] = {TEXT("너무 빠름"), TEXT("정확도"), TEXT("너무 느림")};
		const int32 Turned = FMath::RoundToInt(FMath::Abs(Score.AngleDeg));
		const TTuple<FString, FString> Rows[3] = {
			{FString::Printf(TEXT("%.0f%%"), Score.Accuracy * 100.0), Paces[Score.Pace + 1]},
			{FString::Printf(TEXT("%.2f초"), FMath::Abs(Score.LateSec)), FMath::Abs(Score.LateSec) < 0.005 ? TEXT("딱 맞음") : Score.LateSec < 0.0 ? TEXT("이름") : TEXT("늦음")},
			{FString::Printf(TEXT("%d°"), Turned), Turned == 0 ? TEXT("한가운데") : Score.AngleDeg < 0.0 ? TEXT("왼쪽") : TEXT("오른쪽")}};
		static const FSlateRoundedBoxBrush Pill(FLinearColor::White, 15.0f);
		for (int32 I = 0; I < 3; ++I)
		{
			const FVector2f At(X, 62.0f + I * 38.0f);
			const FLinearColor Edge = Marks[Score.Grades[I]];
			const FSlateFontInfo Thick = Font(14, true);
			const FSlateFontInfo Thin = Font(14, false);
			const float First = Ruler->Measure(Rows[I].Get<0>(), Thick).X;
			const float Wide = 40.0f + First + 7.0f + Ruler->Measure(Rows[I].Get<1>(), Thin).X + 16.0f;
			FSlateDrawElement::MakeBox(Out, Layer + 7, Geo.ToPaintGeometry(FVector2f(Wide, 30), FSlateLayoutTransform(At)), &Pill, ESlateDrawEffect::None, Tint(Edge));
			FSlateDrawElement::MakeBox(Out, Layer + 8, Geo.ToPaintGeometry(FVector2f(Wide - 4, 26), FSlateLayoutTransform(At + FVector2f(2, 2))), &Pill, ESlateDrawEffect::None, Tint(Hex(0x0D1B30)));
			// 그림: 과녁, 시계, 네 방향
			const FVector2f Icon = At + FVector2f(19, 15);
			const FLinearColor Ink = Tint(FLinearColor::White);
			Arc(9, Icon, 7.5f, 0, 360, Ink, 1.5f);
			if (I == 0)
			{
				Arc(9, Icon, 3.0f, 0, 360, Ink, 1.5f);
			}
			else if (I == 1)
			{
				Path(9, {Icon + FVector2f(0, -5), Icon, Icon + FVector2f(3.5f, 0)}, Ink, 1.5f);
			}
			else
			{
				Path(9, {Icon - FVector2f(7.5f, 0), Icon + FVector2f(7.5f, 0)}, Ink, 1.5f);
				Path(9, {Icon - FVector2f(0, 7.5f), Icon + FVector2f(0, 7.5f)}, Ink, 1.5f);
			}
			Write(9, Rows[I].Get<0>(), Thick, At + FVector2f(36, 4), Ink);
			Write(9, Rows[I].Get<1>(), Thin, At + FVector2f(36 + First + 7, 4), Ink);
		}
		return Layer + 9;
	}

private:
	TWeakObjectPtr<UKbuSession> Session;
};

// 중계 화면의 투구 위치판: 이번 타석에 던진 공이 홈플레이트를 지난 자리와 순서. 판정이 나온 공만 찍는다
class SKbuPitchMap : public SLeafWidget
{
public:
	SLATE_BEGIN_ARGS(SKbuPitchMap) {}
	SLATE_END_ARGS()
	void Construct(const FArguments&, UKbuSession* In)
	{
		Session = In;
		ForceVolatile(true);
	}
	virtual FVector2D ComputeDesiredSize(float) const override { return FVector2D(306, 250); }
	virtual int32 OnPaint(const FPaintArgs&, const FGeometry& Geo, const FSlateRect&, FSlateWindowElementList& Out, int32 Layer, const FWidgetStyle&, bool) const override
	{
		using namespace kbu::match;
		const UKbuSession* S = Session.Get();
		const FKbuReplay* Stage = S ? S->Stage() : nullptr;
		if (!Stage)
		{
			return Layer;
		}
		const float W = Geo.GetLocalSize().X;
		const float H = Geo.GetLocalSize().Y;
		// 화면이 투수 뒤에서 보면 좌우를 뒤집어, 보이는 그대로 맞춘다
		const auto* Pc = S->GetGameInstance() ? S->GetGameInstance()->GetFirstLocalPlayerController() : nullptr;
		const bool bBehindArm = Pc && Pc->PlayerCameraManager && Pc->PlayerCameraManager->GetCameraLocation().X > 1000.0;
		struct FDot
		{
			FVector2f At;
			PitchCall Call;
		};
		TArray<FDot, TInlineAllocator<16>> Dots;
		double Top = 105.0;
		double Bottom = 48.0;
		const auto& Log = Stage->ShownEvents();
		bool bPitch = false; // 가장 최근 공이 있는 타석까지만
		const PitchResultData* Result = nullptr;
		bool bZone = false;
		for (auto It = Log.rbegin(); It != Log.rend(); ++It)
		{
			if (It->type == EventType::InningStart || (bPitch && It->type == EventType::PlateAppearanceEnd))
			{
				break;
			}
			if (It->type == EventType::PitchResult)
			{
				Result = &std::get<PitchResultData>(It->data);
				if (!bZone && Result->zoneTopCm > Result->zoneBottomCm)
				{
					Top = Result->zoneTopCm;
					Bottom = Result->zoneBottomCm;
					bZone = true;
				}
			}
			else if (It->type == EventType::PitchThrown)
			{
				const auto& D = std::get<PitchThrownData>(It->data);
				bPitch = true;
				if (Result)
				{
					Dots.Add({FVector2f(static_cast<float>(D.plateX), static_cast<float>(D.plateZ)), Result->call});
				}
				Result = nullptr;
			}
		}
		constexpr float Scale = 2.3f; // 1cm 의 화면 크기
		constexpr double Half_ = 23.6; // 홈플레이트 절반 21.6 + 판정 여유 2.0
		const float Mid = W * 0.5f;
		const float ZoneY = 28.0f; // 존 위끝
		auto Spot = [&](double X, double Z) { return FVector2f(Mid + static_cast<float>(bBehindArm ? -X : X) * Scale, ZoneY + static_cast<float>(Top - Z) * Scale); };
		auto Rect = [&](int32 Up, const FVector2f& A, const FVector2f& Size, const FLinearColor& C, const FSlateBrush* Brush = nullptr)
		{
			FSlateDrawElement::MakeBox(Out, Layer + Up, Geo.ToPaintGeometry(Size, FSlateLayoutTransform(A)), Brush ? Brush : White(), ESlateDrawEffect::None, C);
		};
		// 존: 바깥보다 조금 밝은 속, 흐린 칸 선, 굵은 흰 테두리. 가장 최근 공이 든 칸은 판정 색으로 비친다
		const FVector2f Z0(Mid - Half_ * Scale, ZoneY);
		const FVector2f Zs(Half_ * 2.0 * Scale, (Top - Bottom) * Scale);
		Rect(0, Z0, Zs, FLinearColor(1, 1, 1, 0.045f));
		if (!Dots.IsEmpty() && !IsBallCall(Dots[0].Call))
		{
			const FVector2f In = (Spot(Dots[0].At.X, Dots[0].At.Y) - Z0) / Zs * 3.0f;
			const FVector2f One(FMath::Clamp(FMath::FloorToFloat(In.X), 0.0f, 2.0f), FMath::Clamp(FMath::FloorToFloat(In.Y), 0.0f, 2.0f));
			FLinearColor Lit = CallColor(Dots[0].Call);
			Lit.A = 0.30f;
			Rect(0, Z0 + One * Zs / 3.0f, Zs / 3.0f, Lit);
		}
		for (int32 I = 1; I < 3; ++I)
		{
			Rect(1, Z0 + FVector2f(Zs.X * I / 3.0f - 0.5f, 0), FVector2f(1, Zs.Y), FLinearColor(1, 1, 1, 0.55f));
			Rect(1, Z0 + FVector2f(0, Zs.Y * I / 3.0f - 0.5f), FVector2f(Zs.X, 1), FLinearColor(1, 1, 1, 0.55f));
		}
		Rect(2, Z0 - FVector2f(3, 3), FVector2f(Zs.X + 6, 3), FLinearColor::White);
		Rect(2, Z0 + FVector2f(-3, Zs.Y), FVector2f(Zs.X + 6, 3), FLinearColor::White);
		Rect(2, Z0 - FVector2f(3, 0), FVector2f(3, Zs.Y), FLinearColor::White);
		Rect(2, Z0 + FVector2f(Zs.X, 0), FVector2f(3, Zs.Y), FLinearColor::White);
		// 바닥의 홈플레이트와 양쪽 선. 투수 쪽에서 보면 뾰족한 끝이 멀리 있다
		const float PlateY = H - 36.0f;
		for (int32 I = 0; I < 25; ++I)
		{
			const float T = (bBehindArm ? I : 24 - I) / 24.0f;
			const float Half2 = 40.0f * (T < 0.42f ? T / 0.42f * 0.88f : FMath::Lerp(0.88f, 1.0f, (T - 0.42f) / 0.58f));
			Rect(1, FVector2f(Mid - Half2, PlateY + I), FVector2f(Half2 * 2.0f, 1), FLinearColor::White);
		}
		Rect(1, FVector2f(20, PlateY + 14), FVector2f(Mid - 40 - 18 - 20, 2), FLinearColor(1, 1, 1, 0.85f));
		Rect(1, FVector2f(Mid + 40 + 18, PlateY + 14), FVector2f(Mid - 40 - 18 - 20, 2), FLinearColor(1, 1, 1, 0.85f));
		// 공: 던진 순서 번호, 가장 최근 공은 흰 테두리로 크게. Dots 는 최근 공이 먼저다
		const TSharedRef<FSlateFontMeasure> Ruler = FSlateApplication::Get().GetRenderer()->GetFontMeasureService();
		for (int32 I = Dots.Num() - 1; I >= 0; --I)
		{
			const float Size = I == 0 ? 30.0f : 26.0f;
			const int32 Up = 3 + (Dots.Num() - 1 - I) * 6;
			FVector2f At = Spot(Dots[I].At.X, Dots[I].At.Y);
			At.X = FMath::Clamp(At.X, 24.0f, W - 24.0f); // 크게 빠진 공은 판 가장자리에
			At.Y = FMath::Clamp(At.Y, 24.0f, H - 22.0f);
			const FLinearColor Paint = CallColor(Dots[I].Call);
			auto Mark = [&](int32 On, float D, const FLinearColor& C)
			{
				FSlateDrawElement::MakeBox(Out, Layer + Up + On, Geo.ToPaintGeometry(FVector2f(D), FSlateLayoutTransform(At - FVector2f(D * 0.5f))), Circle(D), ESlateDrawEffect::None, C);
			};
			if (I == 0) // 방금 던진 공: 색 번짐, 흰 고리
			{
				Mark(0, Size + 20, Paint.CopyWithNewOpacity(0.20f));
				Mark(1, Size + 13, Paint.CopyWithNewOpacity(0.38f));
				Mark(2, Size + 7, Paint);
				Mark(3, Size + 4, FLinearColor::White);
			}
			else
			{
				Mark(3, Size + 2, FLinearColor(0, 0, 0, 0.75f));
			}
			Mark(4, Size, Paint);
			const FString No = FString::FromInt(Dots.Num() - I);
			const FSlateFontInfo Face_ = Font(I == 0 ? 14 : 12, true);
			const bool bDark = Paint.GetLuminance() > 0.35f; // 노랑·주황 위에는 검은 숫자
			const FVector2f Wide = FVector2f(Ruler->Measure(No, Face_));
			FSlateDrawElement::MakeText(Out, Layer + Up + 5, Geo.ToPaintGeometry(Wide, FSlateLayoutTransform(At - Wide * 0.5f - FVector2f(0, 0.5f))), No, Face_, ESlateDrawEffect::None, bDark ? Hex(0x111111) : FLinearColor::White);
		}
		return Layer + 4 + Dots.Num() * 6;
	}

private:
	TWeakObjectPtr<UKbuSession> Session;
};

// 루 세 개. 주자가 있으면 노란색
TSharedRef<SWidget> Diamonds(TFunction<bool(int32)> On, float Size, const FLinearColor& Off)
{
	const float Half_ = Size * 0.5f;
	const float Wide = Size * 3.2f;
	const FVector2D Spots[] = {FVector2D(Wide - Size * 1.22f, Size * 1.02f), FVector2D(Wide * 0.5f - Half_, Size * 0.2f), FVector2D(Size * 0.22f, Size * 1.02f)};
	TSharedRef<SOverlay> Box = SNew(SOverlay);
	for (int32 B = 0; B < 3; ++B)
	{
		Box->AddSlot().HAlign(HAlign_Left).VAlign(VAlign_Top).Padding(Spots[B].X, Spots[B].Y, 0, 0)[SNew(SBox).WidthOverride(Size).HeightOverride(Size)[SNew(SImage).Image(White())
			.ColorAndOpacity_Lambda([On, B, Off] { return On(B) ? Hex(0xE5A300) : Off; })
			.RenderTransformPivot(FVector2D(0.5, 0.5)).RenderTransform(FSlateRenderTransform(FQuat2D(UE_PI * 0.25f)))]];
	}
	return SNew(SBox).WidthOverride(Wide).HeightOverride(Size * 2.25f)[Box];
}

FString RateKo(double V)
{
	const FString Out = FString::Printf(TEXT("%.3f"), V);
	return V >= 1.0 ? Out : Out.RightChop(1);
}

// 문자 중계의 한 줄에서 경기 화면에 필요 없는 기호와 괄호를 뺀다. 첫머리가 # 이면 이닝 제목
FString Plain(FString L)
{
	L.TrimStartAndEndInline();
	if (L.StartsWith(TEXT("===")) || L.StartsWith(TEXT("기온")) || (L.StartsWith(TEXT("[")) && L.Contains(TEXT("선발투수"))))
	{
		return FString();
	}
	if (L.StartsWith(TEXT("---")))
	{
		return TEXT("#") + L.Replace(TEXT("---"), TEXT("")).Replace(TEXT("("), TEXT(" ")).Replace(TEXT(")"), TEXT("")).Replace(TEXT("  "), TEXT(" ")).TrimStartAndEnd();
	}
	if (const int32 From = L.Find(TEXT(" (vs ")); From > 0)
	{
		const int32 To = L.Find(TEXT("): "), ESearchCase::CaseSensitive, ESearchDir::FromStart, From);
		L = To > From ? L.Left(From) + TEXT("  ") + L.Mid(To + 3) : L;
	}
	if (const int32 From = L.Find(TEXT("  [")); From > 0 && L.EndsWith(TEXT("아웃]")))
	{
		L.LeftInline(From);
	}
	L = L.Replace(TEXT(" — "), TEXT(", ")).Replace(TEXT("▶ "), TEXT("")).Replace(TEXT("· "), TEXT("")).Replace(TEXT("! "), TEXT(""));
	if (const int32 To = L.Find(TEXT("] ")); L.StartsWith(TEXT("[")) && To > 0)
	{
		L.RightChopInline(To + 2);
	}
	const TPair<const TCHAR*, const TCHAR*> Over[] = {{TEXT("좌익수 홈런"), TEXT("좌월 홈런")}, {TEXT("좌중간 홈런"), TEXT("좌중월 홈런")}, {TEXT("중견수 홈런"), TEXT("중월 홈런")}, {TEXT("우중간 홈런"), TEXT("우중월 홈런")}, {TEXT("우익수 홈런"), TEXT("우월 홈런")}};
	for (const auto& [From, To] : Over)
	{
		L.ReplaceInline(From, To);
	}
	if (L.StartsWith(TEXT("(")) && L.EndsWith(TEXT(")")))
	{
		L = L.Mid(1, L.Len() - 2);
	}
	return L.TrimStartAndEnd();
}
} // namespace

const TeamSetup& SKbuUi::MyBench(const GameSetup& Setup) const
{
	return Session->MySide() == kAway ? Setup.away : Setup.home;
}

// 화면에 나온 일 가운데 마지막 Keep 줄. #로 시작하면 이닝 제목
TArray<FString> SKbuUi::Said(int32 Keep, int32 Innings) const
{
	const auto& Log = Session->Match()->Replay().ShownEvents();
	TArray<FString> Out;
	if (Log.empty() || Log.front().type != EventType::GameStart)
	{
		return Out;
	}
	std::size_t From = Log.size();
	while (From > 1 && Innings > 0)
	{
		--From;
		Innings -= Log[From].type == EventType::InningStart ? 1 : 0;
	}
	std::vector<GameEvent> Part(Log.begin() + static_cast<std::ptrdiff_t>(FMath::Max<std::size_t>(From, 1)), Log.end());
	Part.insert(Part.begin(), Log.front()); // 팀 이름은 경기 시작 이벤트에 있다
	TArray<FString> Lines;
	KbuToFString(RenderTextLog(Session->Match()->Pack(), Part)).ParseIntoArrayLines(Lines);
	for (const FString& L : Lines)
	{
		const FString Clean = Plain(L);
		if (!Clean.IsEmpty())
		{
			Out.Add(Clean);
		}
	}
	Out.RemoveAt(0, FMath::Max(Out.Num() - Keep, 0));
	return Out;
}

// 두 팀의 점수와 이닝·아웃·주자 (경기 화면과 승부처 장면이 함께 쓴다)
TSharedRef<SWidget> SKbuUi::ScoreBand(float Tall, bool bCount)
{
	UKbuSession* S = Session;
	const auto Match = S->Match();
	const auto Setup = Match->Setup();
	auto Board = [S]() -> const FKbuBoard&
	{
		static const FKbuBoard Empty;
		return S->Match() ? S->Match()->Replay().Board() : Empty;
	};
	const int32 Big = FMath::RoundToInt(Tall * 0.42f);
	const int32 Mid = FMath::RoundToInt(Tall * 0.30f);
	TSharedRef<SHorizontalBox> Teams = SNew(SHorizontalBox);
	const TeamId Ids[2] = {Setup.away.team, Setup.home.team};
	for (int32 I = 0; I < 2; ++I)
	{
		Teams->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(I == 0 ? 0 : 30, 0, 0, 0)[Badge(Ids[I], Tall * 0.62f)];
		Teams->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(12, 0, 0, 3)[Text(KbuToFString(Match->Pack().GetTeam(Ids[I]).shortName), Mid, FLinearColor::White, true)];
		Teams->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(14, 0, 0, 4)[Live([Board, I] { return FString::FromInt(Board().Score[I]); }, Big, FLinearColor::White, true)];
	}
	TSharedRef<SHorizontalBox> Now = SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0, 0, 0, 3)[Live([Board] { return FString::Printf(TEXT("%d회%s"), Board().Inning, Board().bTop ? TEXT("초") : TEXT("말")); }, Mid, Hex(KbuNavy), true)]
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(14, 0, 16, 3)[Live([Board] { return Board().Outs == 0 ? FString(TEXT("무사")) : FString::Printf(TEXT("%d사"), FMath::Min(Board().Outs, 2)); }, Mid, Hex(KbuNavy), true)]
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[Diamonds([Board](int32 B) { return Board().Bases[B].IsValid(); }, Tall * 0.26f, Hex(0xCBD2D9))];
	TSharedRef<SHorizontalBox> Line = SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().AutoWidth()[Shade(Teams, FMargin(24, 0, 26, 0))]
		+ SHorizontalBox::Slot().AutoWidth()[SNew(SBorder).BorderImage(White()).BorderBackgroundColor(FLinearColor::White).VAlign(VAlign_Center).Padding(FMargin(22, 0))[Now]];
	if (bCount)
	{
		TSharedRef<SHorizontalBox> Ball = SNew(SHorizontalBox);
		const TPair<const TCHAR*, int32 FKbuBoard::*> Parts[] = {{TEXT("볼"), &FKbuBoard::Balls}, {TEXT("스트라이크"), &FKbuBoard::Strikes}};
		for (const auto& [Name, Of] : Parts)
		{
			Ball->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(Of == &FKbuBoard::Balls ? 0 : 16, 0, 8, 2)[Text(Name, Mid - 4, Hex(KbuSoft))];
			Ball->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(0, 0, 0, 3)[Live([Board, Of = Of] { return FString::FromInt(Board().*Of); }, Mid + 3, FLinearColor::White, true)];
		}
		Line->AddSlot().AutoWidth()[Shade(Ball, FMargin(20, 0))];
	}
	return SNew(SBox).HeightOverride(Tall)[Line];
}

// 이닝별 점수
TSharedRef<SWidget> SKbuUi::LineScore()
{
	const auto Match = Session->Match();
	const BoxScore& Box = Match->Replay().Today();
	const auto Setup = Match->Setup();
	const TeamId Ids[2] = {Setup.away.team, Setup.home.team};
	const int32 N = FMath::Max(Match->Replay().Board().Inning, 9);
	auto Cell = [](const FString& S, float Wide, const FLinearColor& C, bool bBold) { return SNew(SBox).WidthOverride(Wide).HAlign(HAlign_Center).VAlign(VAlign_Center)[Text(S, 18, C, bBold)]; };
	TSharedRef<SVerticalBox> All = SNew(SVerticalBox);
	for (int32 Row = -1; Row < 2; ++Row)
	{
		const FLinearColor Soft = Hex(KbuSoft);
		TSharedRef<SHorizontalBox> Line = SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth()[SNew(SBox).WidthOverride(230).VAlign(VAlign_Center)[Row < 0 ? StaticCastSharedRef<SWidget>(SNew(SBox)) : StaticCastSharedRef<SWidget>(SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[Badge(Ids[Row], 36)]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(14, 0, 0, 0)[Text(KbuToFString(Match->Pack().GetTeam(Ids[Row]).shortName), 19, FLinearColor::White, true)])]];
		for (int32 I = 0; I < N; ++I)
		{
			const bool bHas = Row >= 0 && I < static_cast<int32>(Box.teams[Row].lineScore.size());
			Line->AddSlot().FillWidth(1.0f)[Cell(Row < 0 ? FString::FromInt(I + 1) : bHas ? FString::FromInt(Box.teams[Row].lineScore[I]) : FString(), 60, Row < 0 || (bHas && Box.teams[Row].lineScore[I] == 0) ? Soft : FLinearColor::White, bHas)];
		}
		const int32 Sums[3] = {Row < 0 ? 0 : Match->Replay().Board().Score[Row], Row < 0 ? 0 : Box.teams[Row].hits, Row < 0 ? 0 : Box.teams[Row].errors};
		const TCHAR* Names[3] = {TEXT("점수"), TEXT("안타"), TEXT("실책")};
		for (int32 I = 0; I < 3; ++I)
		{
			Line->AddSlot().AutoWidth()[Cell(Row < 0 ? FString(Names[I]) : FString::FromInt(Sums[I]), 84, Row < 0 ? Soft : I == 0 ? Hex(0xFFCF57) : FLinearColor::White, Row >= 0)];
		}
		All->AddSlot().AutoHeight()[SNew(SBox).HeightOverride(Row < 0 ? 38 : 54)[Line]];
		if (Row < 1)
		{
			All->AddSlot().AutoHeight()[Rule(FLinearColor(1, 1, 1, 0.13f))];
		}
	}
	return Shade(All, FMargin(32, 10));
}

// ---------------------------------------------------------------- 승부처

// 8회말 만루 위기
FString SKbuUi::MomentName() const
{
	const GameState& G = Session->ClutchState();
	const bool bOurs = G.BattingTeam() == Session->MySide();
	const int32 Lead = G.Lead(G.BattingTeam());
	const int32 Level = KbuClutchLevel(G);
	const int32 Regular = Session->Data() && Session->Data()->Rules ? Session->Data()->Rules->game.regulationInnings : 9;
	const TCHAR* Turn = bOurs ? TEXT("기회") : TEXT("위기");
	FString What = Lead == 0 ? FString(TEXT("동점 승부")) : FString::Printf(TEXT("%d점 차 접전"), FMath::Abs(Lead));
	if (Level >= 2)
	{
		const bool bLast = G.half == Half::Bottom && G.inning >= Regular && Lead <= 0 && Lead + G.RunnersOn() > 0;
		What = FString::Printf(TEXT("%s %s"), bLast ? TEXT("끝내기") : Level == 3 ? TEXT("만루") : TEXT("득점권"), Turn);
	}
	return FString::Printf(TEXT("%d회%s %s"), G.inning, G.half == Half::Top ? TEXT("초") : TEXT("말"), *What);
}

// 투수의 남은 힘. 코어가 피로를 매기는 한계 투구 수를 기준으로 한다
FString SKbuUi::ArmLeft(PlayerId Id, int32 Pitches) const
{
	const auto& P = Session->Match()->Data().Params;
	const double Limit = FMath::Max(P.staminaBasePitches + P.staminaPerPoint * (Session->Match()->Pack().GetPlayer(Id).Pit(kbu::domain::PitAttr::Sta) - 50), 1.0);
	const double Used = Pitches / Limit;
	return Used < 0.55 ? TEXT("체력 충분") : Used < 0.85 ? TEXT("체력 보통") : Used < 1.0 ? TEXT("체력 떨어짐") : TEXT("많이 지침");
}

// 지금 교체할 수 있는 우리 선수. 투수는 던지는 능력, 타자는 지금 투수의 손을 상대하는 능력 차례
std::vector<PlayerId> SKbuUi::Reserves(bool bArms) const
{
	using namespace kbu::domain;
	const auto Match = Session->Match();
	const auto& Pack = Match->Pack();
	const GameSetup Setup = Match->Setup();
	const TeamSetup& Mine = MyBench(Setup);
	const TeamState& T = Session->ClutchState().teams[Session->MySide()];
	const Hand Arm = Pack.GetPlayer(Session->ClutchState().CurrentPitcher()).throws;
	std::vector<PlayerId> Out;
	for (const PlayerId Id : Mine.roster.empty() ? Pack.GetTeam(Mine.team).roster : Mine.roster)
	{
		if (Pack.GetPlayer(Id).role != (bArms ? RegisteredRole::Fielder : RegisteredRole::Pitcher) && !T.IsInGame(Id) && !T.IsRemoved(Id) && T.pitcher != Id &&
			std::find(Mine.unavailable.begin(), Mine.unavailable.end(), Id) == Mine.unavailable.end())
		{
			Out.push_back(Id);
		}
	}
	auto Worth = [&](PlayerId Id)
	{
		const Player& P = Pack.GetPlayer(Id);
		return bArms ? P.Pit(PitAttr::Stf) + P.Pit(PitAttr::Ctl) + P.Pit(PitAttr::Cmd) : Arm == Hand::Left ? P.Bat(BatAttr::ConL) + P.Bat(BatAttr::PowL) : P.Bat(BatAttr::ConR) + P.Bat(BatAttr::PowR);
	};
	std::stable_sort(Out.begin(), Out.end(), [&](PlayerId A, PlayerId B) { return Worth(A) > Worth(B); });
	return Out;
}

bool SKbuUi::CanSwap() const
{
	const GameState& G = Session->ClutchState();
	const int32 Me = Session->MySide();
	if (G.BattingTeam() == Me)
	{
		return !Reserves(false).empty();
	}
	const int32 At = G.currentAppearance[Me];
	const bool bFresh = At >= 0 && G.appearances[At].battersFaced == 0 && G.appearances[At].entryHalfIndex == G.halfIndex; // 막 올라온 투수는 한 타자를 상대해야 한다
	return !bFresh && !Reserves(true).empty();
}

void SKbuUi::TurnClutch(int32 Page)
{
	ClutchPage = Page;
	if (Session->Passing())
	{
		Session->Hold(Page == 3);
	}
	Session->Touch();
}

// 구장 그림 위에 놓는 승부처의 네 화면과 넘기는 장면의 바탕
TSharedRef<SWidget> SKbuUi::Backdrop(TSharedRef<SWidget> Inside, float Veil, const TArray<TPair<EKbuPad, FString>>& Left, const TArray<TPair<EKbuPad, FString>>& Right)
{
	return SNew(SOverlay)
		+ SOverlay::Slot()[SNew(SScaleBox).Stretch(EStretch::ScaleToFill)[SNew(SImage).Image(Picture(Session->bNight ? TEXT("new_jamsil_night.jpg") : TEXT("new_jamsil_day.jpg")))]]
		+ SOverlay::Slot()[SNew(SImage).Image(White()).ColorAndOpacity(Hex(0x0E1824, Veil))]
		+ SOverlay::Slot()[SNew(SImage).Image(Dusk())]
		+ SOverlay::Slot()[SNew(SVerticalBox)
			+ SVerticalBox::Slot().FillHeight(1.0f).Padding(86, 53, 86, 0)[Inside]
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 24, 0, 14)[Hints(Left, Right, 86, FString(), true)]];
}

// 투수와 타자. 왼쪽은 던지는 쪽, 오른쪽은 치는 쪽
TSharedRef<SWidget> SKbuUi::DuelBand()
{
	using namespace kbu::domain;
	const auto Match = Session->Match();
	const auto& Pack = Match->Pack();
	const GameState& G = Session->ClutchState();
	const auto F = Session->Franchise();
	const BoxScore& Today = Match->Replay().Today();
	auto Side_ = [&](TeamId Team, const FString& Label, const FString& Name, const FString& Sub, const TArray<TPair<FString, FString>>& Stats)
	{
		TSharedRef<SHorizontalBox> Line = SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[Badge(Team, 62)]
			+ SHorizontalBox::Slot().FillWidth(1.0f).VAlign(VAlign_Center).Padding(30, 0, 12, 0)[SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight()[Cut(Label, 15, Hex(KbuSoft))]
				+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 2)[Cut(Name, 32, FLinearColor::White, true)]
				+ SVerticalBox::Slot().AutoHeight()[Cut(Sub, 15, Hex(KbuSoft))]];
		for (const auto& [Value, What] : Stats)
		{
			Line->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(34, 0, 0, 0)[SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)[Text(Value, 34, FLinearColor::White, true)]
				+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)[Text(What, 15, Hex(KbuSoft))]];
		}
		return Line;
	};
	const PlayerId Arm = G.CurrentPitcher();
	const PlayerId Bat_ = G.CurrentBatter();
	const Player& A = Pack.GetPlayer(Arm);
	const Player& B = Pack.GetPlayer(Bat_);
	const auto* YearA = F ? F->Report().Find(Arm) : nullptr;
	const auto* YearB = F ? F->Report().Find(Bat_) : nullptr;
	const auto* DayA = Today.FindPitcher(Arm);
	const auto* DayB = Today.FindBatter(Bat_);
	const int32 Thrown = DayA ? DayA->pitches : 0;
	TArray<TPair<FString, FString>> NumsA;
	if (YearA && YearA->pit.bf > 0)
	{
		const auto& Y = YearA->pit;
		NumsA = {{FString::Printf(TEXT("%.2f"), Y.Era()), TEXT("평균자책점")}, Y.sv > 0 ? TPair<FString, FString>{FString::FromInt(Y.sv), TEXT("세이브")} : Y.hld > 0 ? TPair<FString, FString>{FString::FromInt(Y.hld), TEXT("홀드")} : TPair<FString, FString>{FString::FromInt(Y.so), TEXT("탈삼진")}};
	}
	else
	{
		NumsA = {{FString::FromInt(A.Pit(PitAttr::Stf)), TEXT("구위")}, {FString::FromInt(A.Pit(PitAttr::Ctl)), TEXT("제구")}};
	}
	const bool bLefty = A.throws == Hand::Left;
	TArray<TPair<FString, FString>> NumsB;
	FString More;
	if (YearB && YearB->bat.ab > 0)
	{
		NumsB = {{RateKo(YearB->bat.Avg()), TEXT("타율")}, {FString::FromInt(YearB->bat.hr), TEXT("홈런")}};
		const auto& Chance = YearB->batSplits[static_cast<std::size_t>(kbu::stats::Split::RunnersInScoringPosition)];
		const auto& Hand_ = YearB->batSplits[static_cast<std::size_t>(bLefty ? kbu::stats::Split::VsLeft : kbu::stats::Split::VsRight)];
		More = (G.bases[1] || G.bases[2]) && Chance.ab > 0 ? TEXT("득점권 타율 ") + RateKo(Chance.Avg()) : Hand_.ab > 0 ? FString(bLefty ? TEXT("왼손 투수 상대 ") : TEXT("오른손 투수 상대 ")) + RateKo(Hand_.Avg()) : FString();
	}
	else
	{
		NumsB = {{FString::FromInt(B.Bat(bLefty ? BatAttr::ConL : BatAttr::ConR)), TEXT("컨택")}, {FString::FromInt(B.Bat(bLefty ? BatAttr::PowL : BatAttr::PowR)), TEXT("파워")}};
	}
	const FString DayText = DayB && DayB->pa > 0 ? FString::Printf(TEXT("오늘 %d타수 %d안타"), DayB->ab, DayB->h) : FString(TEXT("오늘 첫 타석"));
	return Shade(SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().FillWidth(1.0f).VAlign(VAlign_Center)[Side_(G.Defense().team, A.throws == Hand::Left ? TEXT("투수, 왼손") : TEXT("투수, 오른손"), KbuToFString(A.nameKo), Thrown > 0 ? FString::Printf(TEXT("오늘 %d구, %s"), Thrown, *ArmLeft(Arm, Thrown)) : FString(TEXT("방금 올라온 투수")), NumsA)]
		+ SHorizontalBox::Slot().AutoWidth().Padding(38, 26)[SNew(SBox).WidthOverride(1)[SNew(SImage).Image(White()).ColorAndOpacity(FLinearColor(1, 1, 1, 0.22f))]]
		+ SHorizontalBox::Slot().FillWidth(1.0f).VAlign(VAlign_Center)[Side_(G.Offense().team, FString::Printf(TEXT("%d번 타자, %s"), G.Offense().nextSlot + 1, B.bats == BatSide::Left ? TEXT("왼손") : B.bats == BatSide::Switch ? TEXT("양손") : TEXT("오른손")), KbuToFString(B.nameKo), More.IsEmpty() ? DayText : More + TEXT(", ") + DayText, NumsB)], FMargin(44, 0));
}

TSharedRef<SWidget> SKbuUi::Clutch()
{
	UKbuSession* S = Session;
	if (ClutchPage == 1)
	{
		return Reliefs();
	}
	if (ClutchPage == 2)
	{
		return DuelSheet();
	}
	if (ClutchPage == 3)
	{
		return Breather();
	}
	const GameState& G = S->ClutchState();
	const bool bOurs = G.BattingTeam() == S->MySide();
	const auto& Rules = S->Match()->Data().Rules;
	const FKbuOdds Odds = KbuWinOdds(G, S->MySide(), Rules->game.regulationInnings, Rules->game.maxInnings);
	TSharedRef<SHorizontalBox> Doors = SNew(SHorizontalBox);
	auto Door = [&Doors](const FString& Label, TFunction<void()> Run, bool bStart = false)
	{
		Doors->AddSlot().FillWidth(1.0f).Padding(Doors->NumSlots() > 0 ? 10 : 0, 0, 0, 0)[Block(Label, MoveTemp(Run), bStart)];
	};
	Door(TEXT("직접 플레이"), [S] { S->Answer(EKbuClutch::Play); }, true);
	const bool bSwap = CanSwap();
	if (bSwap)
	{
		Door(bOurs ? TEXT("대타 내고 플레이") : TEXT("투수 교체 후 플레이"), [this] { TurnClutch(1); });
	}
	Door(TEXT("관전"), [S] { S->Answer(EKbuClutch::Watch); });
	Door(TEXT("건너뛰기"), [S] { S->Answer(EKbuClutch::Skip); });
	TArray<TPair<EKbuPad, FString>> Keys = {{EKbuPad::Ok, TEXT("선택")}};
	if (bSwap)
	{
		Keys.Add({EKbuPad::X, bOurs ? TEXT("대타 명단 보기") : TEXT("불펜 보기")});
	}
	Keys.Add({EKbuPad::Y, TEXT("기록 보기")});
	return Backdrop(SNew(SOverlay)
		+ SOverlay::Slot().HAlign(HAlign_Left).VAlign(VAlign_Top)[ScoreBand(67, false)]
		+ SOverlay::Slot().HAlign(HAlign_Right).VAlign(VAlign_Top)[SNew(SBox).HeightOverride(67)[Shade(SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0, 0, 16, 2)[Text(TEXT("승리 확률"), 18, FLinearColor::White)]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0, 0, 0, 3)[Text(FString::Printf(TEXT("%d%%"), FMath::Clamp(FMath::RoundToInt32(Odds.Win * 100.0), 1, 99)), 28, FLinearColor::White, true)], FMargin(24, 0))]]
		+ SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Top).Padding(0, 92, 0, 0)[SNew(STextBlock).Text(FText::FromString(MomentName())).Font(Font(66, true)).ColorAndOpacity(FLinearColor::White).ShadowOffset(FVector2D(2, 4)).ShadowColorAndOpacity(Hex(0x0A1420, 0.55f))]
		+ SOverlay::Slot().VAlign(VAlign_Bottom)[SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight()[SNew(SBox).HeightOverride(163)[DuelBand()]]
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 14, 0, 0)[Doors]], 0.0f, Keys, {{EKbuPad::Menu, TEXT("일시 정지")}});
}

// 불펜 또는 대타 명단. 고르면 바로 그 선수로 승부한다
TSharedRef<SWidget> SKbuUi::Reliefs()
{
	using namespace kbu::domain;
	UKbuSession* S = Session;
	const auto& Pack = S->Match()->Pack();
	const GameState& G = S->ClutchState();
	const bool bArms = G.BattingTeam() != S->MySide();
	const bool bLefty = Pack.GetPlayer(G.CurrentPitcher()).throws == Hand::Left;
	const auto F = S->Franchise();
	struct FCell
	{
		FString Name;
		float Wide;
	};
	const TArray<FCell> Heads = bArms ? TArray<FCell>{{TEXT("투수"), 0}, {TEXT("던지는 손"), 120}, {TEXT("구위"), 110}, {TEXT("제구"), 110}, {TEXT("체력"), 110}, {TEXT("평균자책점"), 170}, {TEXT("이닝"), 130}, {TEXT("승-패"), 130}, {TEXT("세이브"), 120}, {TEXT("홀드"), 110}}
									  : TArray<FCell>{{TEXT("타자"), 0}, {TEXT("포지션"), 130}, {TEXT("타석"), 120}, {bLefty ? TEXT("좌투수 상대 컨택") : TEXT("우투수 상대 컨택"), 190}, {TEXT("파워"), 110}, {TEXT("주력"), 110}, {TEXT("타율"), 130}, {TEXT("홈런"), 110}, {TEXT("타점"), 110}};
	auto Row = [&Heads](const TArray<FString>& Cells, TFunction<FSlateColor(bool)> Ink, int32 Size, float Tall)
	{
		TSharedRef<SHorizontalBox> Line = SNew(SHorizontalBox);
		for (int32 I = 0; I < Heads.Num(); ++I)
		{
			const TSharedRef<SWidget> One = SNew(STextBlock).Text(FText::FromString(Cells[I])).Font(Font(I == 0 ? Size + 2 : Size, I == 0)).ColorAndOpacity_Lambda([Ink, I] { return Ink(I == 0); });
			if (I == 0)
			{
				Line->AddSlot().FillWidth(200).VAlign(VAlign_Center).Padding(28, 0, 0, 0)[One];
			}
			else
			{
				Line->AddSlot().FillWidth(Heads[I].Wide).HAlign(HAlign_Center).VAlign(VAlign_Center)[One];
			}
		}
		return SNew(SBox).HeightOverride(Tall)[Line];
	};
	const TCHAR* Spots_[] = {TEXT("투수"), TEXT("포수"), TEXT("1루수"), TEXT("2루수"), TEXT("3루수"), TEXT("유격수"), TEXT("좌익수"), TEXT("중견수"), TEXT("우익수"), TEXT("지명타자")};
	TSharedRef<SScrollBox> List = SNew(SScrollBox).Style(&Flat()).ScrollBarVisibility(EVisibility::Collapsed);
	bool bFirst = true;
	for (const PlayerId Id : Reserves(bArms))
	{
		const Player& P = Pack.GetPlayer(Id);
		const auto* Y = F ? F->Report().Find(Id) : nullptr;
		const bool bHas = Y && (bArms ? Y->pit.bf > 0 : Y->bat.pa > 0);
		const FString No = TEXT("-");
		auto N = [](int32 V) { return FString::FromInt(V); };
		const FString HandKo = bArms ? (P.throws == Hand::Left ? TEXT("왼손") : TEXT("오른손")) : P.bats == BatSide::Left ? TEXT("왼손") : P.bats == BatSide::Switch ? TEXT("양손") : TEXT("오른손");
		const TArray<FString> Cells = bArms
			? TArray<FString>{KbuToFString(P.nameKo), HandKo, N(P.Pit(PitAttr::Stf)), N(P.Pit(PitAttr::Ctl)), N(P.Pit(PitAttr::Sta)), bHas ? FString::Printf(TEXT("%.2f"), Y->pit.Era()) : No, bHas ? IpKo(Y->pit) : No, bHas ? FString::Printf(TEXT("%d-%d"), Y->pit.w, Y->pit.l) : No, bHas ? N(Y->pit.sv) : No, bHas ? N(Y->pit.hld) : No}
			: TArray<FString>{KbuToFString(P.nameKo), Spots_[PositionIndex(P.primaryPosition)], HandKo, N(P.Bat(bLefty ? BatAttr::ConL : BatAttr::ConR)), N(P.Bat(bLefty ? BatAttr::PowL : BatAttr::PowR)), N(P.Bat(BatAttr::Spd)), bHas ? RateKo(Y->bat.Avg()) : No, bHas ? N(Y->bat.hr) : No, bHas ? N(Y->bat.rbi) : No};
		TFunction<void()> Run = [S, Id, bArms]
		{
			TacticOrder O;
			O.kind = bArms ? OrderKind::ChangePitcher : OrderKind::PinchHit;
			O.team = S->MySide();
			O.player = Id;
			S->Answer(EKbuClutch::Play, O);
		};
		const TSharedRef<SButton> Button = Click(Run);
		const TWeakPtr<SWidget> Self = Button;
		Button->SetContent(SNew(SBorder).BorderImage(White()).Padding(0).BorderBackgroundColor_Lambda([Self] { return FSlateColor(Hot(Self) ? Hex(KbuYellow) : FLinearColor(1, 1, 1, 0.0f)); })
			[Row(Cells, [Self](bool) { return FSlateColor(Hot(Self) ? Hex(KbuNavy) : FLinearColor::White); }, 18, 70)]);
		List->AddSlot()[Pickable(Button, MoveTemp(Run), Cells[0], bFirst)];
		List->AddSlot()[Rule(FLinearColor(1, 1, 1, 0.10f))];
		bFirst = false;
	}
	TArray<FString> Names;
	for (const FCell& H : Heads)
	{
		Names.Add(H.Name);
	}
	const PlayerId Now = bArms ? G.CurrentPitcher() : G.CurrentBatter();
	const auto* Day = S->Match()->Replay().Today().FindPitcher(Now);
	const FString Sub = bArms ? FString::Printf(TEXT("지금 투수 %s, 오늘 %d구, %s. 고르면 바로 올라와 이 타자를 상대합니다"), *PlayerName(Now), Day ? Day->pitches : 0, *ArmLeft(Now, Day ? Day->pitches : 0))
							  : FString::Printf(TEXT("지금 타자 %s 대신 나갈 선수를 고르세요. 바로 타석에 들어섭니다"), *PlayerName(Now));
	return Backdrop(SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Left)[ScoreBand(67, false)]
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 30, 0, 18)[SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[Text(bArms ? TEXT("투수 교체") : TEXT("대타"), 36, FLinearColor::White, true)]
			+ SHorizontalBox::Slot().FillWidth(1.0f).VAlign(VAlign_Center).Padding(28, 8, 0, 0)[Cut(Sub, 18, FLinearColor::White)]]
		+ SVerticalBox::Slot().FillHeight(1.0f).VAlign(VAlign_Top)[SNew(SBorder).BorderImage(White()).BorderBackgroundColor(Hex(0x121D2A, 0.94f)).Padding(0)[SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight()[Row(Names, [](bool) { return FSlateColor(Hex(KbuSoft)); }, 15, 52)]
			+ SVerticalBox::Slot().AutoHeight()[Rule(FLinearColor(1, 1, 1, 0.30f), 2)]
			+ SVerticalBox::Slot().AutoHeight()[SNew(SBox).MaxDesiredHeight(640)[List]]]], 0.42f, {{EKbuPad::Ok, bArms ? TEXT("이 투수로 플레이") : TEXT("이 타자로 플레이")}, {EKbuPad::Back, TEXT("뒤로")}}, {});
}

// 이 승부의 두 선수: 오늘과 올 시즌
TSharedRef<SWidget> SKbuUi::DuelSheet()
{
	using namespace kbu::domain;
	using kbu::stats::Split;
	const auto Match = Session->Match();
	const auto& Pack = Match->Pack();
	const GameState& G = Session->ClutchState();
	const auto F = Session->Franchise();
	const BoxScore& Today = Match->Replay().Today();
	using FPairs = TArray<TPair<FString, FString>>;
	auto Page = [&](TeamId Team, const FString& Name, const FString& Sub, const FPairs& Now, const FPairs& Year)
	{
		TSharedRef<SVerticalBox> Box = SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight()[SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[Badge(Team, 54)]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(22, 0, 0, 0)[Text(Name, 28, FLinearColor::White, true)]
				+ SHorizontalBox::Slot().FillWidth(1.0f).VAlign(VAlign_Center).Padding(18, 8, 0, 0)[Cut(Sub, 16, Hex(KbuSoft))]];
		auto Part = [&Box](const TCHAR* Head, const FPairs& Rows)
		{
			Box->AddSlot().AutoHeight().Padding(0, 16, 0, 6)[Text(Head, 16, Hex(0xFFCF57), true)];
			Box->AddSlot().AutoHeight()[Rule(FLinearColor(1, 1, 1, 0.30f), 2)];
			TSharedRef<SUniformGridPanel> Grid = SNew(SUniformGridPanel);
			for (int32 I = 0; I < Rows.Num(); ++I)
			{
				Grid->AddSlot(I % 2, I / 2)[SNew(SBox).HeightOverride(54).Padding(FMargin(I % 2 == 0 ? 0 : 24, 0, I % 2 == 0 ? 24 : 0, 0))[SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[Text(Rows[I].Key, 17, Hex(KbuSoft))]
					+ SHorizontalBox::Slot().FillWidth(1.0f).HAlign(HAlign_Right).VAlign(VAlign_Center)[Text(Rows[I].Value, 20, FLinearColor::White, true)]]];
			}
			Box->AddSlot().AutoHeight()[Grid];
		};
		Part(TEXT("오늘"), Now);
		Part(F ? TEXT("올 시즌") : TEXT("능력"), Year);
		return SNew(SBorder).BorderImage(White()).BorderBackgroundColor(Hex(0x121D2A, 0.94f)).Padding(FMargin(36, 24, 36, 18))[Box];
	};
	const PlayerId Arm = G.CurrentPitcher();
	const PlayerId Bat_ = G.CurrentBatter();
	const Player& A = Pack.GetPlayer(Arm);
	const Player& B = Pack.GetPlayer(Bat_);
	const bool bLefty = A.throws == Hand::Left;
	const bool bBatLeft = B.bats == BatSide::Left || (B.bats == BatSide::Switch && !bLefty);
	auto N = [](int32 V) { return FString::FromInt(V); };
	auto Avg = [](const auto& L) { return L.ab > 0 ? RateKo(L.Avg()) : FString(TEXT("-")); };
	const auto* DayA = Today.FindPitcher(Arm);
	const auto* DayB = Today.FindBatter(Bat_);
	const PitcherLine PA = DayA ? *DayA : PitcherLine();
	const BatterLine BA = DayB ? *DayB : BatterLine();
	const FPairs NowA = {{TEXT("이닝"), FString::Printf(TEXT("%d%s"), PA.outs / 3, PA.outs % 3 == 0 ? TEXT("") : PA.outs % 3 == 1 ? TEXT("⅓") : TEXT("⅔"))}, {TEXT("투구"), N(PA.pitches)}, {TEXT("맞은 안타"), N(PA.h)}, {TEXT("탈삼진"), N(PA.so)}, {TEXT("볼넷"), N(PA.bb + PA.ibb)}, {TEXT("실점"), N(PA.r)}};
	const FPairs NowB = {{TEXT("타수"), N(BA.ab)}, {TEXT("안타"), N(BA.h)}, {TEXT("홈런"), N(BA.hr)}, {TEXT("타점"), N(BA.rbi)}, {TEXT("볼넷"), N(BA.bb + BA.ibb)}, {TEXT("삼진"), N(BA.so)}};
	const auto* YearA = F ? F->Report().Find(Arm) : nullptr;
	const auto* YearB = F ? F->Report().Find(Bat_) : nullptr;
	FPairs SeasonA = {{TEXT("구위"), N(A.Pit(PitAttr::Stf))}, {TEXT("제구"), N(A.Pit(PitAttr::Ctl))}, {TEXT("변화구"), N(A.Pit(PitAttr::Brk))}, {TEXT("체력"), N(A.Pit(PitAttr::Sta))}};
	if (F)
	{
		SeasonA = {{TEXT("기록"), TEXT("없음")}};
		if (YearA && YearA->pit.bf > 0)
		{
			const auto& P = YearA->pit;
			SeasonA = {{TEXT("평균자책점"), FString::Printf(TEXT("%.2f"), P.Era())}, {TEXT("승-패-세이브"), FString::Printf(TEXT("%d-%d-%d"), P.w, P.l, P.sv)}, {TEXT("이닝"), IpKo(P)}, {TEXT("탈삼진"), N(P.so)}, {TEXT("볼넷"), N(P.bb)}, {TEXT("이닝당 출루"), FString::Printf(TEXT("%.2f"), P.Whip())},
				{bBatLeft ? TEXT("왼손 타자에게") : TEXT("오른손 타자에게"), Avg(YearA->pitSplits[static_cast<std::size_t>(bBatLeft ? Split::VsLeft : Split::VsRight)])}, {TEXT("득점권에서"), Avg(YearA->pitSplits[static_cast<std::size_t>(Split::RunnersInScoringPosition)])}};
		}
	}
	FPairs SeasonB = {{TEXT("컨택"), N(B.Bat(bLefty ? BatAttr::ConL : BatAttr::ConR))}, {TEXT("파워"), N(B.Bat(bLefty ? BatAttr::PowL : BatAttr::PowR))}, {TEXT("선구안"), N(B.Bat(BatAttr::Eye))}, {TEXT("주력"), N(B.Bat(BatAttr::Spd))}};
	if (F)
	{
		SeasonB = {{TEXT("기록"), TEXT("없음")}};
		if (YearB && YearB->bat.pa > 0)
		{
			const auto& P = YearB->bat;
			SeasonB = {{TEXT("타율"), RateKo(P.Avg())}, {TEXT("출루율"), RateKo(P.Obp())}, {TEXT("장타율"), RateKo(P.Slg())}, {TEXT("홈런"), N(P.hr)}, {TEXT("타점"), N(P.rbi)}, {TEXT("도루"), N(P.sb)},
				{bLefty ? TEXT("왼손 투수에게") : TEXT("오른손 투수에게"), Avg(YearB->batSplits[static_cast<std::size_t>(bLefty ? Split::VsLeft : Split::VsRight)])}, {TEXT("득점권에서"), Avg(YearB->batSplits[static_cast<std::size_t>(Split::RunnersInScoringPosition)])}};
		}
	}
	return Backdrop(SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Left)[ScoreBand(67, false)]
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 22, 0, 14)[LineScore()]
		+ SVerticalBox::Slot().FillHeight(1.0f)[SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().FillWidth(1.0f).Padding(0, 0, 7, 0)[Page(G.Defense().team, KbuToFString(A.nameKo), bLefty ? TEXT("왼손 투수") : TEXT("오른손 투수"), NowA, SeasonA)]
			+ SHorizontalBox::Slot().FillWidth(1.0f).Padding(7, 0, 0, 0)[Page(G.Offense().team, KbuToFString(B.nameKo), FString::Printf(TEXT("%d번 타자"), G.Offense().nextSlot + 1), NowB, SeasonB)]], 0.42f, {{EKbuPad::Back, TEXT("뒤로")}}, {});
}

// 일시 정지
TSharedRef<SWidget> SKbuUi::Breather()
{
	UKbuSession* S = Session;
	TSharedRef<SVerticalBox> List = SNew(SVerticalBox);
	auto Add = [&List](const FString& Label, TFunction<void()> Run, bool bStart = false) { List->AddSlot().AutoHeight().Padding(0, 0, 0, 10)[Block(Label, MoveTemp(Run), bStart)]; };
	Add(TEXT("계속하기"), [this] { TurnClutch(0); }, true);
	Add(TEXT("설정과 조작 안내"), [this] { ShowHelp(true); });
	Add(TEXT("남은 경기를 AI에게 맡기기"), [this, S] { ClutchPage = 0; S->Hold(false); S->DelegateRest(); });
	Add(TEXT("경기에서 나가기"), [this, S] { ClutchPage = 0; S->LeaveMatch(); });
	return Backdrop(SNew(SOverlay)
		+ SOverlay::Slot().HAlign(HAlign_Left).VAlign(VAlign_Top)[ScoreBand(67, false)]
		+ SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Center)[SNew(SBox).WidthOverride(560)[SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(0, 0, 0, 28)[Text(TEXT("일시 정지"), 44, FLinearColor::White, true)]
			+ SVerticalBox::Slot().AutoHeight()[List]
			+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(0, 12, 0, 0)[Text(TEXT("나가면 남은 경기는 AI가 치릅니다"), 16, Hex(KbuSoft))]]], 0.55f, {{EKbuPad::Ok, TEXT("선택")}, {EKbuPad::Back, TEXT("계속하기")}}, {});
}

// 경기 중의 메뉴. 뒤의 경기 화면은 멈춘 채 어둡게 비친다
TSharedRef<SWidget> SKbuUi::MatchMenu()
{
	UKbuSession* S = Session;
	TSharedRef<SVerticalBox> List = SNew(SVerticalBox);
	auto Add = [this, &List](const FString& Label, TFunction<void()> Run)
	{
		const bool bFirst = List->NumSlots() == 0;
		List->AddSlot().AutoHeight().Padding(0, 0, 0, 8)[Block(Label, [this, Run] { ShowMenu(false); Run(); }, bFirst, 66)];
	};
	Add(TEXT("계속하기"), [] {});
	Add(TEXT("직전 타석 다시보기"), [S] { if (S->Match()) { S->PlayClip(S->Match()->LastPlayPitch(), TEXT("직전 타석")); } });
	Add(TEXT("다음 타석으로 넘기기"), [S] { S->SkipPlateAppearance(); });
	if (S->AiTurn())
	{
		Add(TEXT("다음 승부처로 넘기기"), [S] { S->WatchOn(false); });
	}
	if (S->Human() && !S->Practicing())
	{
		Add(TEXT("작전 지시"), [S] { if (S->Input()) { S->Input()->Press(EKbuButton::Menu); } });
	}
	if (S->Practicing())
	{
		Add(TEXT("연습 기록 지우기"), [S] { S->ResetPractice(); });
	}
	List->AddSlot().AutoHeight().Padding(0, 0, 0, 8)[Block(TEXT("설정과 조작 안내"), [this] { ShowHelp(true); }, false, 66)];
	if (!S->Practicing())
	{
		Add(TEXT("남은 경기를 AI에게 맡기기"), [S] { S->DelegateRest(); });
	}
	Add(S->Practicing() ? TEXT("연습 끝내기") : TEXT("경기에서 나가기"), [S] { S->LeaveMatch(); });
	return SNew(SOverlay)
		+ SOverlay::Slot()[SNew(SImage).Image(White()).ColorAndOpacity(Hex(0x0E1824, 0.62f))]
		+ SOverlay::Slot().HAlign(HAlign_Left).VAlign(VAlign_Top).Padding(86, 53)[ScoreBand(67, false)]
		+ SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Center)[SNew(SBox).WidthOverride(560)[SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(0, 0, 0, 24)[Text(TEXT("경기 메뉴"), 40, FLinearColor::White, true)]
			+ SVerticalBox::Slot().AutoHeight()[List]
			+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(0, 10, 0, 0)[Text(S->Practicing() ? FString() : FString(TEXT("나가면 남은 경기는 AI가 치릅니다")), 16, Hex(KbuSoft))]]]
		+ SOverlay::Slot().VAlign(VAlign_Bottom).Padding(0, 0, 0, 14)[Hints({{EKbuPad::Ok, TEXT("선택")}, {EKbuPad::Back, TEXT("계속하기")}}, {}, 86, FString(), true)];
}

// 승부처 사이의 타석을 빨리 넘기는 동안: 이닝별 점수와 방금 일어난 일
TSharedRef<SWidget> SKbuUi::PassBy()
{
	if (ClutchPage == 3)
	{
		return Breather();
	}
	TSharedRef<SVerticalBox> List = SNew(SVerticalBox);
	const TArray<FString> Lines = Said(10, 3);
	for (int32 I = 0; I < Lines.Num(); ++I)
	{
		if (Lines[I].StartsWith(TEXT("#")))
		{
			List->AddSlot().AutoHeight()[SNew(SBox).HeightOverride(44)[SNew(SBorder).BorderImage(White()).BorderBackgroundColor(Hex(0x26374B)).VAlign(VAlign_Center).Padding(FMargin(34, 0, 34, 2))[Text(Lines[I].RightChop(1), 17, FLinearColor::White, true)]]];
			continue;
		}
		const bool bLast = I == Lines.Num() - 1;
		// 이름, 일어난 일, 점수의 세 칸으로 나눈다
		FString Who, What = Lines[I], Score;
		if (int32 At = 0; What.EndsWith(TEXT(")")) && What.FindLastChar(TEXT('('), At))
		{
			Score = What.Mid(At + 1, What.Len() - At - 2).Replace(TEXT(":"), TEXT(" : "));
			What = What.Left(At).TrimEnd();
		}
		if (!What.Split(TEXT("  "), &Who, &What) && !What.Split(TEXT(": "), &Who, &What) && !What.Split(TEXT(" "), &Who, &What))
		{
			Who = What;
			What.Reset();
		}
		What.TrimStartAndEndInline();
		if (Who.EndsWith(TEXT("종료")))
		{
			Score = What.Replace(TEXT(":"), TEXT(" : "));
			What = TEXT("공수 교대");
		}
		const bool bRun = What.Contains(TEXT("타점")) || What.Contains(TEXT("홈인"));
		const int32 Size = bLast ? 22 : 20;
		const FLinearColor Ink = bRun ? Hex(0xFFCF57) : bLast ? FLinearColor::White : Hex(0xDFE5EB);
		List->AddSlot().AutoHeight()[SNew(SBox).HeightOverride(bLast ? 56 : 48)[SNew(SBorder).BorderImage(White()).BorderBackgroundColor(FLinearColor(1, 1, 1, bLast ? 0.12f : 0.0f)).VAlign(VAlign_Center).Padding(FMargin(34, 0, 34, 2))[SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[SNew(SBox).WidthOverride(300)[Cut(Who, 18, Ink)]]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[SNew(SBox).WidthOverride(760)[Cut(What, Size, Ink, true)]]
			+ SHorizontalBox::Slot().FillWidth(1.0f).VAlign(VAlign_Center)[Text(Score, Size, Ink, true)]]]];
	}
	return Backdrop(SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Left)[ScoreBand(67, false)]
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 30, 0, 18)[SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[Text(TEXT("다음 승부처까지"), 36, FLinearColor::White, true)]
			+ SHorizontalBox::Slot().FillWidth(1.0f).VAlign(VAlign_Center).Padding(28, 8, 0, 0)[Cut(TEXT("AI가 치르는 타석을 빨리 넘기고 있습니다"), 18, FLinearColor::White)]]
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 14)[LineScore()]
		+ SVerticalBox::Slot().FillHeight(1.0f)[SNew(SBorder).BorderImage(White()).BorderBackgroundColor(Hex(0x121D2A, 0.92f)).VAlign(VAlign_Top).Padding(0)[List]], 0.42f,
		{{EKbuPad::Ok, TEXT("바로 넘기기")}, {EKbuPad::Back, TEXT("3D로 보기")}}, {{EKbuPad::Menu, TEXT("일시 정지")}});
}

// ---------------------------------------------------------------- 중계 화면

// 화면에 새로 나온 일을 큰 자막으로 만든다
void SKbuUi::UpdateCaption()
{
	const auto Match = Session->Match();
	const auto& Log = Match->Replay().ShownEvents();
	const double Now = Clock;
	if (CaptionOf.Pin() != Match || Log.size() < CaptionSeen || Log.size() > CaptionSeen + 60 || MenuOpen()) // 건너뛴 일은 알리지 않는다
	{
		CaptionOf = Match;
		CaptionSeen = Log.size();
		CaptionUntil = 0.0;
		return;
	}
	const auto& Pack = Match->Pack();
	const auto Setup = Match->Setup();
	const BoxScore& Today = Match->Replay().Today();
	const auto F = Session->Franchise();
	auto Say_ = [&](const FString& Big, const FString& Sub, int32 Team, double Sec)
	{
		CaptionBig = Big;
		CaptionSub = Sub;
		CaptionTeam = Team;
		CaptionUntil = Now + Sec;
	};
	for (; CaptionSeen < Log.size(); ++CaptionSeen)
	{
		const GameEvent& E = Log[CaptionSeen];
		const int32 Bat = E.snap.half == Half::Top ? 0 : 1;
		if (E.type == EventType::Substitution)
		{
			const auto& D = std::get<SubstitutionData>(E.data);
			if (D.kind != SubKind::Pitcher && D.kind != SubKind::PinchHitter && D.kind != SubKind::PinchRunner)
			{
				continue;
			}
			const auto* Y = F ? F->Report().Find(D.in) : nullptr;
			const bool bArm = D.kind == SubKind::Pitcher;
			const FString Year = !Y ? FString() : bArm ? (Y->pit.bf > 0 ? FString::Printf(TEXT(",  평균자책점 %.2f"), Y->pit.Era()) : FString()) : Y->bat.ab > 0 ? TEXT(",  타율 ") + RateKo(Y->bat.Avg()) : FString();
			Say_(FString(bArm ? TEXT("투수 교체") : D.kind == SubKind::PinchHitter ? TEXT("대타") : TEXT("대주자")) + TEXT("  ") + PlayerName(D.in), PlayerName(D.out) + TEXT(" 대신 나왔습니다") + Year, D.team, 3.6);
		}
		else if (E.type == EventType::PlateAppearanceEnd)
		{
			const auto& D = std::get<PlateAppearanceEndData>(E.data);
			const FString Score = FString::Printf(TEXT("%s %d : %d %s"), *KbuToFString(Pack.GetTeam(Setup.away.team).shortName), Match->Replay().Board().Score[0], Match->Replay().Board().Score[1], *KbuToFString(Pack.GetTeam(Setup.home.team).shortName));
			if (D.rbi > 0 && D.result != PaResult::HomeRun)
			{
				const TCHAR* What = IsHit(D.result) ? TEXT("적시타") : D.result == PaResult::SacrificeFly ? TEXT("희생플라이") : D.result == PaResult::Walk || D.result == PaResult::HitByPitch ? TEXT("밀어내기") : TEXT("아웃되며 1타점");
				Say_(FString::Printf(TEXT("%s  %s"), *PlayerName(D.batter), IsHit(D.result) && D.rbi > 1 ? *FString::Printf(TEXT("%d타점 적시타"), D.rbi) : What), Score, Bat, 3.2);
			}
			else if (D.result == PaResult::Strikeout)
			{
				const auto* P = Today.FindPitcher(D.pitcher);
				Say_(TEXT("삼진"), FString::Printf(TEXT("%s,  오늘 탈삼진 %d개"), *PlayerName(D.pitcher), P ? P->so : 1), 1 - Bat, 2.2);
			}
			else if (D.groundIntoDoublePlay || D.result == PaResult::DoublePlay)
			{
				Say_(TEXT("병살"), FString::Printf(TEXT("%s이 타자와 주자를 함께 잡았습니다"), *KbuToFString(Pack.GetTeam(Bat == 0 ? Setup.home.team : Setup.away.team).shortName)), 1 - Bat, 2.6);
			}
		}
		else if (E.type == EventType::StolenBaseAttempt)
		{
			const auto& D = std::get<StolenBaseData>(E.data);
			Say_(D.success ? TEXT("도루 성공") : TEXT("도루 실패"), FString::Printf(TEXT("%s,  %s"), *PlayerName(D.runner), D.toBase >= kHomePlate ? TEXT("홈") : *FString::Printf(TEXT("%d루"), D.toBase)), D.success ? Bat : 1 - Bat, 2.4);
		}
	}
}

// 이닝 교대와 홈런은 장면에 맞춰, 나머지는 잠깐 보여 준다
bool SKbuUi::Caption(FString& Big, FString& Sub, int32& Team) const
{
	const FKbuReplay* Stage_ = Session->Stage();
	if (!Stage_ || !Session->Match())
	{
		return false;
	}
	const FKbuBoard& B = Stage_->Board();
	const auto& Pack = Session->Match()->Pack();
	const auto Teams = Session->Match()->Setup();
	auto Short = [&Pack](TeamId T) { return KbuToFString(Pack.GetTeam(T).shortName); };
	if (Stage_->InningBreak())
	{
		Sub = FString::Printf(TEXT("%s %d : %d %s"), *Short(Teams.away.team), B.Score[0], B.Score[1], *Short(Teams.home.team));
		Team = Stage_->SceneIsCut() ? B.BattingTeam() : -1;
		Big = Stage_->SceneIsCut() ? FString::Printf(TEXT("%d회%s  %s 공격"), B.Inning, B.bTop ? TEXT("초") : TEXT("말"), *Short(B.bTop ? Teams.away.team : Teams.home.team)) : FString::Printf(TEXT("%d회%s 종료"), B.Inning, B.bTop ? TEXT("초") : TEXT("말"));
		return true;
	}
	const auto* Play = Stage_->Play();
	const double Since = Stage_->SceneClock() - Stage_->BallEndSec();
	if (Play && Play->homeRun && Since > -0.2 && Since < 5.0)
	{
		const auto& Log = Stage_->ShownEvents();
		const auto Hit = std::find_if(Log.rbegin(), Log.rend(), [](const GameEvent& E) { return E.type == EventType::BattedBall; });
		const double Far = Hit == Log.rend() ? 0.0 : FMath::Sqrt(FMath::Square(std::get<BattedBallData>(Hit->data).landingX) + FMath::Square(std::get<BattedBallData>(Hit->data).landingY)) / 100.0;
		const int32 Runs = static_cast<int32>(Play->runners.size());
		Big = FString::Printf(TEXT("%s  %s"), *PlayerName(B.Batter), Runs >= 4 ? TEXT("만루 홈런") : Runs == 1 ? TEXT("솔로 홈런") : *FString::Printf(TEXT("%d점 홈런"), Runs));
		Sub = FString::Printf(TEXT("비거리 %.0fm"), Far);
		Team = B.BattingTeam();
		return true;
	}
	if (Clock < CaptionUntil && !Session->Replaying())
	{
		Big = CaptionBig;
		Sub = CaptionSub;
		Team = CaptionTeam;
		return true;
	}
	return false;
}

PlayerId SKbuUi::AtBat() const
{
	const FKbuReplay* Stage_ = Session->Stage();
	const PlayerId Shown_ = Stage_ ? Stage_->Board().Batter : PlayerId();
	const auto Hands = Session->Input();
	const GameState* Asked = Hands && !Session->Replaying() ? Hands->State() : nullptr;
	return Shown_.IsValid() || !Asked || !Stage_ || Stage_->InningBreak() ? Shown_ : Asked->CurrentBatter();
}

// 왼쪽 위 점수판: 우리나라 중계 화면과 같은 모양 (사용자 지정, 2026-12-26)
// 위 흰 줄은 구장, 가운데는 구단 색 두 줄(이름·점수)과 주자·이닝, 볼카운트·아웃, 아래 두 줄은 투수(투구 수)와 타자(타순·등번호·오늘 기록)
TSharedRef<SWidget> SKbuUi::Plates()
{
	UKbuSession* S = Session;
	const auto Setup = S->Match()->Setup();
	auto Board = [S]() -> const FKbuBoard&
	{
		static const FKbuBoard Empty;
		return S->Match() ? S->Match()->Replay().Board() : Empty;
	};
	auto Cell = [](TSharedRef<SWidget> In, const FLinearColor& Back, const FMargin& Pad = FMargin(0), EHorizontalAlignment Side = HAlign_Fill) -> TSharedRef<SWidget>
	{
		return SNew(SBorder).BorderImage(White()).BorderBackgroundColor(Back).HAlign(Side).VAlign(VAlign_Center).Padding(Pad)[In];
	};
	const FLinearColor White_ = Hex(0xF4F4F7);
	const FLinearColor Ink = Hex(0x17191C);
	const TeamId Ids[2] = {Setup.away.team, Setup.home.team};
	auto Team = [&](int32 I) -> TSharedRef<SWidget>
	{
		FLinearColor Top, Bottom;
		TeamShade(TeamColor(Ids[I]), Top, Bottom);
		return SNew(SBox).HeightOverride(48)[Gloss(SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().FillWidth(1.0f).VAlign(VAlign_Center)[Text(KbuToFString(S->Match()->Pack().GetTeam(Ids[I]).shortName), 22, FLinearColor::White, true)]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[Live([Board, I] { return FString::FromInt(Board().Score[I]); }, 26, FLinearColor::White, true)], Top, Bottom, 0.16f, 0.68f, FMargin(18, 0, 15, 2))];
	};
	auto Batter = [this, S]() -> const kbu::match::BatterLine*
	{
		const FKbuReplay* R = S->Stage();
		const PlayerId Id = R ? AtBat() : PlayerId();
		return Id.IsValid() ? R->Today().FindBatter(Id) : nullptr;
	};
	auto Name = [this, S](bool bArm) -> FString
	{
		const FKbuReplay* R = S->Stage();
		const PlayerId Id = !R || !S->Match() ? PlayerId() : bArm ? R->Board().Pitcher : AtBat();
		return Id.IsValid() ? KbuToFString(S->Match()->Pack().GetPlayer(Id).nameKo) : FString();
	};
	auto Number = [this, S]() -> FString // 타자 등번호. 모르면 빈 글
	{
		const PlayerId Id = S->Stage() && S->Match() ? AtBat() : PlayerId();
		if (!Id.IsValid())
		{
			return FString();
		}
		const auto Club = S->Franchise();
		const auto& Careers = S->Match()->Pack().careers;
		const int32 No = Club && Id.value < Club->World().State().people.size() ? Club->World().GetPerson(Id).uniform : Id.value < Careers.size() ? Careers[Id.value].uniformNumber : 0;
		return KbuUniform(No);
	};
	auto Pitches = [S]() -> FString
	{
		const FKbuReplay* R = S->Stage();
		const auto* Arm = R && R->Board().Pitcher.IsValid() ? R->Today().FindPitcher(R->Board().Pitcher) : nullptr;
		return FString::FromInt(Arm ? Arm->pitches : 0);
	};
	auto Park = [S]() -> FString
	{
		const FKbuReplay* R = S->Stage();
		const auto Match = S->Match();
		return R && Match && R->Start().stadium.IsValid() ? KbuToFString(Match->Pack().GetStadium(R->Start().stadium).nameKo) : FString();
	};
	TSharedRef<SHorizontalBox> Outs = SNew(SHorizontalBox); // 아웃: 회색 동그라미 두 개, 아웃이면 빨강
	for (int32 O = 0; O < 2; ++O)
	{
		Outs->AddSlot().AutoWidth().Padding(O == 0 ? 0 : 7, 0, 0, 0)[SNew(SBox).WidthOverride(19).HeightOverride(19)[SNew(SImage).Image(Circle(19)).ColorAndOpacity_Lambda([Board, O] { return FSlateColor(Board().Outs > O ? Hex(0xFFC000) : Hex(0xB4B5B9)); })]];
	}
	const TSharedRef<SWidget> Middle = SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().FillWidth(1.0f)[SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight()[Team(0)]
			+ SVerticalBox::Slot().AutoHeight()[Team(1)]]
		+ SHorizontalBox::Slot().AutoWidth()[SNew(SBox).WidthOverride(94)[Cell(SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)[Diamonds([Board](int32 B) { return Board().Bases[B].IsValid(); }, 23.0f, Hex(0xB4B5B9))]
			+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(0, 3, 0, 0)[Live([Board] { return FString::Printf(TEXT("%d%s"), Board().Inning, Board().bTop ? TEXT("▲") : TEXT("▼")); }, 18, Ink, true)], White_, FMargin(0, 3, 0, 3), HAlign_Center)]]
		+ SHorizontalBox::Slot().AutoWidth()[SNew(SBox).WidthOverride(1)[SNew(SImage).Image(White()).ColorAndOpacity(Hex(0xB9BBC2))]]
		+ SHorizontalBox::Slot().AutoWidth()[SNew(SBox).WidthOverride(82)[Cell(SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)[Live([Board] { return FString::Printf(TEXT("%d-%d"), Board().Balls, Board().Strikes); }, 25, Ink, true)]
			+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(0, 5, 0, 0)[Outs], White_, FMargin(0, 2, 0, 6), HAlign_Center)]];
	return SNew(SBox).WidthOverride(368)[SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight()[SNew(SBox).HeightOverride(33).Visibility_Lambda([Park] { return Park().IsEmpty() ? EVisibility::Collapsed : EVisibility::HitTestInvisible; })[WhiteRow(Live(Park, 15, Ink, true), FMargin(0, 0, 0, 1), 0.2f, HAlign_Center)]]
		+ SVerticalBox::Slot().AutoHeight()[SNew(SBox).HeightOverride(96)[Middle]]
		+ SVerticalBox::Slot().AutoHeight()[SNew(SBox).HeightOverride(38)[WhiteRow(SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().FillWidth(1.0f).VAlign(VAlign_Center)[Live([Name] { return Name(true); }, 17, Ink, true)]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0, 0, 12, 0)[Text(TEXT("P"), 16, Ink, true)]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[Live(Pitches, 18, Ink, true)], FMargin(16, 0, 13, 1), 0.75f)]]
		+ SVerticalBox::Slot().AutoHeight()[SNew(SBox).HeightOverride(1)[SNew(SImage).Image(White()).ColorAndOpacity(Hex(0xA9ABB3))]]
		+ SVerticalBox::Slot().AutoHeight()[SNew(SBox).HeightOverride(38)[WhiteRow(SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[Live([Batter] { const auto* B = Batter(); return B && B->slot >= 0 ? FString::FromInt(B->slot + 1) : FString(); }, 16, Ink, true)]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(9, 0, 9, 0)[SNew(SBox).Visibility_Lambda([Number] { return Number().IsEmpty() ? EVisibility::Collapsed : EVisibility::HitTestInvisible; })[Cell(Cell(Live(Number, 14, Ink, true), White_, FMargin(4, 0, 4, 1), HAlign_Center), Ink, FMargin(2), HAlign_Center)]]
			+ SHorizontalBox::Slot().FillWidth(1.0f).VAlign(VAlign_Center)[Live([Name] { return Name(false); }, 17, Ink, true)]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[Live([Batter, Name] { const auto* B = Batter(); return Name(false).IsEmpty() ? FString() : FString::Printf(TEXT("%d타수 %d안타"), B ? B->ab : 0, B ? B->h : 0); }, 15, Ink, true)], FMargin(16, 0, 13, 1), 0.6f)]]];
}

// 오른쪽 아래 투구 위치판: 방금 던진 공의 구종·구속·판정, 존과 공 자리, 색 풀이
TSharedRef<SWidget> SKbuUi::PitchMap()
{
	using kbu::match::PitchCall;
	UKbuSession* S = Session;
	auto Called = [this]() -> std::optional<PitchCall> { std::optional<PitchCall> C; PitchText(&C); return C; };
	auto Half_ = [this](bool bLeft) -> FString
	{
		FString A, B;
		const FString All = PitchText();
		return All.Split(TEXT("   "), &A, &B) ? (bLeft ? A : B) : bLeft ? All : FString();
	};
	TSharedRef<SHorizontalBox> Key = SNew(SHorizontalBox);
	const TPair<const TCHAR*, PitchCall> Rows[] = {{TEXT("볼"), PitchCall::Ball}, {TEXT("스트라이크"), PitchCall::CalledStrike}, {TEXT("헛스윙"), PitchCall::SwingingStrike}, {TEXT("파울"), PitchCall::Foul}, {TEXT("타격"), PitchCall::InPlay}};
	for (const auto& R : Rows)
	{
		Key->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(Key->NumSlots() > 0 ? 7 : 0, 0, 3, 0)[SNew(SBox).WidthOverride(11).HeightOverride(11)[SNew(SKbuCallMark).Call([C = R.Value] { return std::optional<PitchCall>(C); })]];
		Key->AddSlot().AutoWidth().VAlign(VAlign_Center)[Text(R.Key, 10, Hex(0x17191C), true)];
	}
	const FLinearColor Ink = Hex(0x17191C);
	return SNew(SBox).WidthOverride(306)[SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight()[SNew(SBox).HeightOverride(38)[WhiteRow(SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().FillWidth(1.0f).VAlign(VAlign_Center).HAlign(HAlign_Left).Padding(0, 0, 8, 0)[SNew(SScaleBox).Stretch(EStretch::ScaleToFit).StretchDirection(EStretchDirection::DownOnly).HAlign(HAlign_Left)[Live([Half_] { const FString T = Half_(true); return T.IsEmpty() ? FString(TEXT("투구 위치")) : T.Replace(TEXT(" 패스트볼"), TEXT("")); }, 14, Ink, true)]]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0, 0, 7, 0)[SNew(SBox).WidthOverride(16).HeightOverride(16)[SNew(SKbuCallMark).Call(Called)]]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[Live([Half_] { return Half_(false); }, 14, Ink, true)], FMargin(13, 0, 13, 1), 0.7f)]]
		+ SVerticalBox::Slot().AutoHeight()[SNew(SBorder).BorderImage(White()).BorderBackgroundColor(Hex(0x142027, 0.95f)).Padding(0)[SNew(SKbuPitchMap, S)]]
		+ SVerticalBox::Slot().AutoHeight()[SNew(SBox).HeightOverride(34)[WhiteRow(Key, FMargin(0, 0, 0, 1), 0.7f, HAlign_Center)]]];
}

TSharedRef<SWidget> SKbuUi::Game()
{
	UKbuSession* S = Session;
	if (!S->Match())
	{
		return SNullWidget::NullWidget;
	}
	const auto Setup = S->Match()->Setup();
	// 오른쪽 위의 납작한 도구 띠
	TSharedRef<SHorizontalBox> Tools = SNew(SHorizontalBox);
	auto Tool = [&Tools](const FString& Label, TFunction<void()> Run, bool bOn = false)
	{
		const TSharedRef<SButton> Button = Click(Run);
		const TWeakPtr<SWidget> Self = Button;
		auto Lit = [Self, bOn] { const auto W = Self.Pin(); return bOn || (W && W->IsHovered()); };
		Button->SetContent(SNew(SBorder).BorderImage(White()).HAlign(HAlign_Center).VAlign(VAlign_Center).Padding(FMargin(20, 0, 20, 2))
			.BorderBackgroundColor_Lambda([Lit] { return FSlateColor(Lit() ? Hex(KbuYellow) : FLinearColor(1, 1, 1, 0.0f)); })
				[SNew(STextBlock).Text(FText::FromString(Label)).Font(Font(15, true)).ColorAndOpacity_Lambda([Lit] { return FSlateColor(Lit() ? Hex(KbuNavy) : FLinearColor::White); })]);
		Tools->AddSlot().AutoWidth()[Button];
	};
	Tool(FString::Printf(TEXT("%.0f배속"), S->Speed), [S] { S->Speed = S->Speed >= 4.0f ? 1.0f : S->Speed * 2.0f; S->Touch(); }, S->Speed > 1.0f); // 누를 때마다 1, 2, 4배
	if (S->AiTurn())
	{
		Tool(TEXT("승부처로"), [S] { S->WatchOn(false); });
	}
	Tool(TEXT("경기 메뉴 (") + ((S->PadLook > 0 ? S->PadLook < 4 : bPad) ? Glyph(EKbuPad::Menu) : FString(TEXT("Esc"))) + TEXT(")"), [this] { ShowMenu(true); });
	TSharedRef<SVerticalBox> Corner = SNew(SVerticalBox) + SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Right)[SNew(SBox).HeightOverride(60)[SNew(SBorder).BorderImage(White()).BorderBackgroundColor(Hex(0x121D2A, 0.92f)).Padding(0)[Tools]]];
	if (S->Practicing())
	{
		Corner->AddSlot().AutoHeight().HAlign(HAlign_Right).Padding(0, 8)[PracticeCard()];
	}
	auto Prompt = [S] { return S->Input() ? S->Input()->Prompt() : FKbuPrompt(); };
	auto Seen_ = [this] { FString A, B; int32 T = -1; return Caption(A, B, T); };
	const FSlateBrush* Marks[2] = {Logo(Setup.away.team, 90.0f), Logo(Setup.home.team, 90.0f)};
	auto Mark = [this, A = Marks[0], H = Marks[1]]() -> const FSlateBrush* { FString X, Y; int32 T = -1; return !Caption(X, Y, T) || T < 0 ? nullptr : T == 0 ? A : H; };
	return SNew(SOverlay)
		// 큰 자막: 노란 띠, 로고, 큰 글, 작은 글
		+ SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Top).Padding(0, 128, 0, 0)[SNew(SBox).Visibility_Lambda([Seen_] { return Seen_() ? EVisibility::HitTestInvisible : EVisibility::Collapsed; }).MinDesiredWidth(560).HeightOverride(112)[Shade(SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth()[SNew(SBox).WidthOverride(10)[SNew(SImage).Image(White()).ColorAndOpacity(Hex(KbuYellow))]]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(34, 0, 0, 0)[SNew(SBox).WidthOverride(99).HeightOverride(72).Visibility_Lambda([Mark] { return Mark() ? EVisibility::HitTestInvisible : EVisibility::Collapsed; })[SNew(SImage).Image_Lambda([Mark] { return Mark(); })]]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(34, 0, 56, 4)[SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight()[Live([this] { FString A, B; int32 T; Caption(A, B, T); return A; }, 30, FLinearColor::White, true)]
				+ SVerticalBox::Slot().AutoHeight().Padding(0, 1, 0, 0)[Live([this] { FString A, B; int32 T; Caption(A, B, T); return B; }, 18, Hex(KbuSoft))]], FMargin(0), 0.92f, VAlign_Fill)]]
		+ SOverlay::Slot().HAlign(HAlign_Left).VAlign(VAlign_Top).Padding(40, 34)[SNew(SBox).Visibility(EVisibility::HitTestInvisible)[Plates()]] // 중계식 점수판
		+ SOverlay::Slot().HAlign(HAlign_Right).VAlign(VAlign_Top).Padding(40, 34)[Corner]
		// 오른쪽 아래 투구 위치판. 작전을 고르는 목록이 열리면 겹치지 않게 숨긴다
		+ SOverlay::Slot().HAlign(HAlign_Right).VAlign(VAlign_Bottom).Padding(40, 30)[SNew(SBox).Visibility_Lambda([Prompt] { return Prompt().Options.IsEmpty() ? EVisibility::HitTestInvisible : EVisibility::Collapsed; })[PitchMap()]]
		// 핀포인트 판: 더쇼처럼 위 가운데
		+ SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Top).Padding(0, 26, 0, 0)[SNew(SKbuPinBoard, S)]
		// 구종 단추: 더쇼 25 처럼 존 왼쪽 옆에 동그라미로 모은다
		// 투수 뒤 시점이면 더쇼처럼 포수 오른쪽 옆에, 홈 뒤 시점이면 존 왼쪽 옆에
		+ SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Center).Padding(TAttribute<FMargin>::CreateLambda([S]
		{
			const APlayerController* Pc = S->GetGameInstance() ? S->GetGameInstance()->GetFirstLocalPlayerController() : nullptr;
			const bool bBehindArm = Pc && Pc->PlayerCameraManager && Pc->PlayerCameraManager->GetCameraLocation().X > 1000.0;
			return bBehindArm ? FMargin(620, 0, 0, 40) : FMargin(0, 150, 470, 0);
		}))[SNew(SBox).Visibility_Lambda([Prompt] { return Prompt().Types.IsEmpty() ? EVisibility::Collapsed : EVisibility::HitTestInvisible; }).WidthOverride(KbuPadW).HeightOverride(KbuPadH)[SNew(SOverlay)
			// 시안: "체력 92%" 글이 W 위에서 끝나고 바로 오른쪽에 둥근 초록 막대
			+ SOverlay::Slot()[SNew(SConstraintCanvas)
				+ SConstraintCanvas::Slot().Anchors(FAnchors(0, 0)).Alignment(FVector2D(1, 0.5)).AutoSize(true).Offset(FMargin(KbuPadX - 6, KbuPadY - 75, 0, 0))
					[Glow(Live([Prompt] { return FString::Printf(TEXT("체력 %.0f%%"), 100.0 * (1.0 - FMath::Max(Prompt().Fatigue, 0.0))); }, 16, FLinearColor::White, true))]
				+ SConstraintCanvas::Slot().Anchors(FAnchors(0, 0)).Alignment(FVector2D(0, 0.5)).AutoSize(true).Offset(FMargin(KbuPadX + 4, KbuPadY - 75, 0, 0))
					[SNew(SBox).WidthOverride(192).HeightOverride(14)[SNew(SBorder).BorderImage(Circle(14)).BorderBackgroundColor(FLinearColor(1, 1, 1, 0.55f)).Padding(1.5f)
						[SNew(SBorder).BorderImage(Circle(11)).BorderBackgroundColor(FLinearColor(0, 0, 0, 0.6f)).Padding(0).HAlign(HAlign_Left)
							[SNew(SBox).WidthOverride_Lambda([Prompt] { return FOptionalSize(189.0f * FMath::Clamp(1.0f - static_cast<float>(FMath::Max(Prompt().Fatigue, 0.0)), 0.0f, 1.0f)); })
								[SNew(SImage).Image(Circle(11)).ColorAndOpacity_Lambda([Prompt] { const double Left = 1.0 - FMath::Max(Prompt().Fatigue, 0.0); return FSlateColor(Left > 0.6 ? Hex(0x3EE0A0) : Left > 0.3 ? Hex(0xF5B81F) : Hex(0xE5483D)); })]]]]]]
			+ SOverlay::Slot()[SAssignNew(PitchBox, SConstraintCanvas)]]]
		// 던지고 칠 때의 안내: 왼쪽 아래 작은 카드 (존과 타자를 가리지 않게)
		+ SOverlay::Slot().HAlign(HAlign_Left).VAlign(VAlign_Bottom).Padding(40, 0, 0, 30)[SNew(SBox).WidthOverride(430).Visibility_Lambda([Prompt] { return Prompt().Title.IsEmpty() ? EVisibility::Collapsed : EVisibility::HitTestInvisible; })[Shade(
			SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight()[SNew(SOverlay)
					+ SOverlay::Slot().HAlign(HAlign_Left)[Live([Prompt] { return Prompt().Title; }, 14, FLinearColor::White, true)]
				]
				+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Left).Padding(0, 2, 0, 0)[SAssignNew(KeyBox, SVerticalBox)]
				+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Fill).Padding(0, 7, 0, 1)[SNew(SKbuGauge).Visibility_Lambda([Prompt] { return Prompt().Meter >= 0.0 ? EVisibility::HitTestInvisible : EVisibility::Collapsed; }).Prompt(Prompt)], FMargin(12, 7, 12, 8), 0.30f)]]
		+ SOverlay::Slot().HAlign(HAlign_Right).VAlign(VAlign_Center).Padding(40)[SNew(SBox).WidthOverride(560).MaxDesiredHeight(470)
			.Visibility_Lambda([Prompt] { return Prompt().Options.IsEmpty() ? EVisibility::Collapsed : EVisibility::SelfHitTestInvisible; })[SNew(SBorder).BorderImage(White()).BorderBackgroundColor(Hex(0x121D2A, 0.92f)).Padding(0)[
				SAssignNew(OptionList, SScrollBox).Style(&Flat()).ScrollBarVisibility(EVisibility::Collapsed) + SScrollBox::Slot()[SAssignNew(OptionBox, SVerticalBox)]]]];
}

// 아래 왼쪽의 두 줄: Line 0 은 이름, 1 은 기록
FString SKbuUi::PlateText(bool bPitcher, int32 Line) const
{
	using namespace kbu::domain;
	const FKbuReplay* Stage_ = Session->Stage();
	if (!Stage_ || !Session->Match())
	{
		return FString();
	}
	const PlayerId Id = bPitcher ? Stage_->Board().Pitcher : AtBat();
	if (!Id.IsValid())
	{
		return FString();
	}
	const auto& Pl = Session->Match()->Pack().GetPlayer(Id);
	const auto* DayA = Stage_->Today().FindPitcher(Id);
	const auto* DayB = Stage_->Today().FindBatter(Id);
	if (Line == 0)
	{
		const FString Hand_ = bPitcher ? (Pl.throws == Hand::Left ? TEXT("왼손 투수") : TEXT("오른손 투수")) : Pl.bats == BatSide::Left ? TEXT("왼손") : Pl.bats == BatSide::Switch ? TEXT("양손") : TEXT("오른손");
		const FString Spot = bPitcher ? Hand_ : DayB && DayB->slot >= 0 ? FString::Printf(TEXT("%d번 타자"), DayB->slot + 1) : TEXT("타자");
		return Spot + TEXT("  ") + KbuToFString(Pl.nameKo);
	}
	// 시즌 기록은 구단 운영에만 있다 (어제까지의 기록)
	const auto Mine = Session->Franchise();
	const auto* Year = Mine ? Mine->Report().Find(Id) : nullptr;
	TArray<FString> Parts;
	if (bPitcher)
	{
		if (DayA && DayA->pitches > 0)
		{
			Parts.Add(FString::Printf(TEXT("오늘 %d구 탈삼진 %d 실점 %d"), DayA->pitches, DayA->so, DayA->r));
		}
		if (Year && Year->pit.bf > 0)
		{
			if (Parts.IsEmpty())
			{
				Parts.Add(FString::Printf(TEXT("%d승 %d패%s"), Year->pit.w, Year->pit.l, Year->pit.sv > 0 ? *FString::Printf(TEXT(" %d세이브"), Year->pit.sv) : TEXT("")));
			}
			Parts.Add(FString::Printf(TEXT("평균자책점 %.2f"), Year->pit.Era()));
		}
	}
	else
	{
		if (DayB && DayB->pa > 0)
		{
			Parts.Add(FString::Printf(TEXT("오늘 %d타수 %d안타%s"), DayB->ab, DayB->h, DayB->hr > 0 ? *FString::Printf(TEXT(" %d홈런"), DayB->hr) : TEXT("")));
		}
		if (Year && Year->bat.ab > 0)
		{
			const auto& Chance = Year->batSplits[static_cast<std::size_t>(kbu::stats::Split::RunnersInScoringPosition)];
			Parts.Add(FString::Printf(TEXT("타율 %s  %d홈런"), *RateKo(Year->bat.Avg()), Year->bat.hr));
			if ((Stage_->Board().Bases[1].IsValid() || Stage_->Board().Bases[2].IsValid()) && Chance.ab > 0)
			{
				Parts.Add(TEXT("득점권 ") + RateKo(Chance.Avg()));
			}
			else if (Parts.Num() < 2)
			{
				Parts.Add(FString::Printf(TEXT("%d타점"), Year->bat.rbi));
			}
		}
	}
	if (Parts.IsEmpty())
	{
		const PlayerId Arm = Stage_->Board().Pitcher;
		const bool bLefty = Arm.IsValid() && Session->Match()->Pack().GetPlayer(Arm).throws == Hand::Left; // 승부처 화면처럼 상대 투수의 손에 맞춘 값
		return bPitcher ? FString::Printf(TEXT("구위 %d  제구 %d  직구 %.0fkm/h"), Pl.Pit(PitAttr::Stf), Pl.Pit(PitAttr::Ctl), Pl.fastballKmh) : FString::Printf(TEXT("컨택 %d  파워 %d"), Pl.Bat(bLefty ? BatAttr::ConL : BatAttr::ConR), Pl.Bat(bLefty ? BatAttr::PowL : BatAttr::PowR));
	}
	return FString::Join(Parts, TEXT(",  "));
}

FString SKbuUi::PitchText(std::optional<kbu::match::PitchCall>* Out) const
{
	const FKbuReplay* Stage_ = Session->Stage();
	if (!Stage_)
	{
		return FString();
	}
	const auto& Log = Stage_->ShownEvents();
	std::optional<PitchCall> Call; // 판정이 화면에 나온 공만 쓴다. 던지는 중에 구종과 결과를 미리 알리지 않는다
	for (auto It = Log.rbegin(); It != Log.rend() && It->type != EventType::InningStart; ++It)
	{
		if (It->type == EventType::PitchResult)
		{
			Call = std::get<PitchResultData>(It->data).call;
		}
		if (It->type == EventType::PitchThrown && Call)
		{
			const TCHAR* Names[] = {TEXT("볼"), TEXT("스트라이크"), TEXT("헛스윙"), TEXT("파울"), TEXT("파울팁"), TEXT("번트 파울"), TEXT("몸에 맞는 공"), TEXT("타격")};
			const auto& D = std::get<PitchThrownData>(It->data);
			if (Out)
			{
				*Out = Call;
			}
			return FString::Printf(TEXT("%s  %.0fkm/h   %s"), *KbuToFString(Session->Match()->Pack().pitchTypes[D.pitchType].nameKo), D.speedKmh, Names[static_cast<int32>(*Call)]);
		}
	}
	return FString();
}

TSharedRef<SWidget> SKbuUi::ClipBar()
{
	UKbuSession* S = Session;
	return SNew(SOverlay)
		+ SOverlay::Slot().HAlign(HAlign_Left).VAlign(VAlign_Top).Padding(40, 34)[SNew(SBox).HeightOverride(60)[SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth()[SNew(SBorder).BorderImage(White()).BorderBackgroundColor(Hex(KbuYellow)).VAlign(VAlign_Center).Padding(FMargin(24, 0, 24, 3))[Text(TEXT("다시보기"), 19, Hex(KbuNavy), true)]]
			+ SHorizontalBox::Slot().AutoWidth()[Shade(Text(S->ClipLabel, 18, FLinearColor::White, true), FMargin(24, 0, 28, 3))]]]
		+ SOverlay::Slot().HAlign(HAlign_Right).VAlign(VAlign_Top).Padding(40, 34)[SNew(SBox).HeightOverride(44)[Press(TEXT("닫기 (아무 키)"), [S] { S->StopClip(); }, false, 13)]];
}

FString SKbuUi::KeyName(const FString& Key) const
{
	const int32 Kind = Session->PadLook > 0 ? Session->PadLook - 1 : bPad ? 0 : 3;
	static const TMap<FString, TArray<FString>> Pads = {{TEXT("스페이스"), {TEXT("A"), TEXT("×"), TEXT("B")}}, {TEXT("W"), {TEXT("Y"), TEXT("△"), TEXT("X")}}, {TEXT("A"), {TEXT("X"), TEXT("□"), TEXT("Y")}}, {TEXT("S"), {TEXT("A"), TEXT("×"), TEXT("B")}},
		{TEXT("D"), {TEXT("B"), TEXT("○"), TEXT("A")}}, {TEXT("Z"), {TEXT("RB"), TEXT("R1"), TEXT("R")}}, {TEXT("X"), {TEXT("LB"), TEXT("L1"), TEXT("L")}}, {TEXT("C"), {TEXT("RT"), TEXT("R2"), TEXT("ZR")}},
		{TEXT("그리기"), {TEXT("오른쪽 스틱"), TEXT("오른쪽 스틱"), TEXT("오른쪽 스틱")}}, {TEXT("F"), {TEXT("L3"), TEXT("L3"), TEXT("L3")}}, {TEXT("R"), {TEXT("R3"), TEXT("R3"), TEXT("R3")}}, {TEXT("방향키"), {TEXT("십자"), TEXT("십자"), TEXT("십자")}}, {TEXT("Enter"), {TEXT("A"), TEXT("×"), TEXT("B")}}, {TEXT("Tab"), {TEXT("View"), TEXT("Create"), TEXT("-")}}};
	const auto* Row = Kind < 3 ? Pads.Find(Key) : nullptr;
	return Row ? (*Row)[Kind] : Key == TEXT("그리기") ? FString(TEXT("마우스 누른 채")) : Key;
}

TSharedRef<SWidget> SKbuUi::KeyLine(const FString& Line) const
{
	TArray<FString> Parts;
	Line.ParseIntoArray(Parts, TEXT("  "));
	TSharedRef<SHorizontalBox> Out = SNew(SHorizontalBox);
	for (FString Part : Parts)
	{
		Part.TrimStartAndEndInline();
		FString Key;
		if (Part.StartsWith(TEXT("[")) && Part.Split(TEXT("]"), &Key, &Part))
		{
			Key.RightChopInline(1);
			const bool bOn = Key.RemoveFromEnd(TEXT("*"));
			Out->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(Out->NumSlots() > 0 ? 14 : 0, 0, 0, 0)[SNew(SBox).HeightOverride(22).MinDesiredWidth(22)[SNew(SBorder).BorderImage(White())
				.BorderBackgroundColor(bOn ? Hex(KbuYellow) : FLinearColor::White).HAlign(HAlign_Center).VAlign(VAlign_Center).Padding(FMargin(6, 0, 6, 1))[Text(KeyName(Key), 10, Hex(KbuNavy), true)]]];
			Out->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(6, 0, 0, 1)[Text(Part.TrimStart(), 12, FLinearColor::White)];
		}
		else
		{
			Out->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(Out->NumSlots() > 0 ? 14 : 0, 0, 0, 1)[Text(Part, 12, FLinearColor::White)];
		}
	}
	return Out;
}

void SKbuUi::UpdateOptions()
{
	const auto Hands = Session->Input();
	if (!OptionBox || !Hands)
	{
		return;
	}
	const FKbuPrompt& P = Hands->Prompt();
	if (KeyBox && P.Lines != ShownLines)
	{
		ShownLines = P.Lines;
		KeyBox->ClearChildren();
		for (const FString& L : ShownLines)
		{
			KeyBox->AddSlot().AutoHeight().HAlign(HAlign_Left).Padding(0, 5, 0, 0)[KeyLine(L)];
		}
	}
	static int32 ShownPad = -1; // 키보드와 패드를 오가면 단추 글자도 바꾼다
	const int32 PadNow = Session->PadLook > 0 ? Session->PadLook : bPad ? 1 : 4;
	if (PitchBox && (P.Types != ShownTypes || PadNow != ShownPad))
	{
		ShownPad = PadNow;
		ShownTypes = P.Types;
		PitchBox->ClearChildren();
		// 구종별 테두리 색 (구종 시안): 빠른 공은 하늘·파랑·민트, 휘는 공은 주황·빨강·분홍·보라, 느린 공은 노랑·연두·초록
		static const TMap<FString, uint32> Rims = {{TEXT("FF"), 0x00D9FF}, {TEXT("FT"), 0x368BFF}, {TEXT("SI"), 0x00E5B0},
			{TEXT("FC"), 0xFF8A20}, {TEXT("SL"), 0xFF3535}, {TEXT("SW"), 0xFF397D}, {TEXT("SV"), 0xE745FF}, {TEXT("CU"), 0xAB59FF}, {TEXT("KC"), 0x745CFF},
			{TEXT("CH"), 0xF5B81F}, {TEXT("FS"), 0xFFE338}, {TEXT("FO"), 0xBEF52A}, {TEXT("SC"), 0x65ED35}, {TEXT("KN"), 0x20DC80},
			{TEXT("CC"), 0xFFB36B}, {TEXT("VC"), 0xD9C2FF}, {TEXT("TC"), 0x8F7BFF}};
		// 자리와 크기는 단추 시안(KEYBOARD·PLAYSTATION·XBOX)을 재서 옮겼다: W 위, A·D 가까이, S 아래, Z 는 S 오른쪽 아래. X·C 는 여섯째·일곱째 구종이 있을 때만
		const TSharedRef<FSlateFontMeasure> Ruler = FSlateApplication::Get().GetRenderer()->GetFontMeasureService();
		constexpr float Gap = 43.0f; // 동그라미 가운데에서 글까지
		auto Called = [](const FKbuPitchChip& C) { return C.Name.Replace(TEXT(" 패스트볼"), TEXT("")); };
		float Next = 84.0f; // 고른 노란 고리가 A 의 속도 글자에 닿지 않는 거리
		for (const FKbuPitchChip& C : ShownTypes) // A 의 이름이 길면(써클 체인지업) D 를 그만큼 민다
		{
			Next = C.Key == TEXT("A") ? FMath::Max(Next, -88.0f + Gap + static_cast<float>(Ruler->Measure(Called(C), Font(16, true)).X) + 42.0f) : Next;
		}
		const TMap<FString, FVector2D> Spots = {{TEXT("W"), {0, 0}}, {TEXT("A"), {-88, 88}}, {TEXT("D"), {Next, 88}}, {TEXT("S"), {-6, 179}}, {TEXT("Z"), {60, 267}}, {TEXT("X"), {-88, 267}}, {TEXT("C"), {208, 267}}};
		for (const FKbuPitchChip& C : ShownTypes) // 고른 구종은 노란 고리가 하나 더 붙어 커지고 이름이 노랗다
		{
			const FVector2D* At = Spots.Find(C.Key);
			const uint32* Rim = Rims.Find(C.Code);
			const FString Key = KeyName(C.Key);
			const bool bShape = Key == TEXT("△") || Key == TEXT("□") || Key == TEXT("○") || Key == TEXT("×");
			const TSharedRef<SWidget> Sign = bShape ? StaticCastSharedRef<SWidget>(SNew(SKbuPadSign).Sign(Key)) : StaticCastSharedRef<SWidget>(SNew(STextBlock).Text(FText::FromString(Key)).Font(KeyFont(Key.Len() > 1 ? 21 : 28)).ColorAndOpacity(FLinearColor::White));
			const TSharedRef<SWidget> Dot = SNew(SBox).WidthOverride(KbuOrbSize).HeightOverride(KbuOrbSize)[SNew(SOverlay)
				+ SOverlay::Slot()[SNew(SImage).Image(Orb(Rim ? *Rim : 0x00D9FF, C.bOn))]
				+ SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Center).Padding(FMargin(0, 0, bShape ? 0 : 1, bShape ? 0 : 3))[Sign]];
			TSharedRef<STextBlock> Name = Glow(Text(Called(C), 16, C.bOn ? Hex(0xFFD20A) : FLinearColor::White, true));
			TSharedRef<STextBlock> Speed = Glow(Text(FString::Printf(TEXT("%.0f km/h"), C.Kmh), 13, FLinearColor::White, true));
			const FVector2D Mid = FVector2D(KbuPadX, KbuPadY) + (At ? *At : FVector2D(150, 0));
			PitchBox->AddSlot().Anchors(FAnchors(0, 0)).Alignment(FVector2D(0.5, 0.5)).AutoSize(true).Offset(FMargin(Mid.X, Mid.Y, 0, 0))[Dot];
			PitchBox->AddSlot().Anchors(FAnchors(0, 0)).Alignment(FVector2D(0, 0.5)).AutoSize(true).Offset(FMargin(Mid.X + Gap + (C.bOn ? 9 : 0), Mid.Y - 1, 0, 0))[SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight()[Name]
				+ SVerticalBox::Slot().AutoHeight().Padding(0, -3, 0, 0)[Speed]];
		}
	}
	if (P.Options == ShownOptions && P.Selected == ShownSelected)
	{
		return;
	}
	ShownOptions = P.Options;
	ShownSelected = P.Selected;
	OptionBox->ClearChildren();
	TSharedPtr<SWidget> Now;
	for (int32 I = 0; I < ShownOptions.Num(); ++I)
	{
		const bool bOn = I == ShownSelected;
		const TSharedRef<SButton> Button = Click([this, I] { if (Session->Input()) { Session->Input()->Choose(I); } });
		const TWeakPtr<SWidget> Self = Button;
		Button->SetContent(SNew(SBox).HeightOverride(46)[SNew(SBorder).BorderImage(White()).VAlign(VAlign_Center).Padding(FMargin(20, 0, 14, 1))
			.BorderBackgroundColor_Lambda([Self, bOn] { const auto W = Self.Pin(); return FSlateColor(bOn ? Hex(KbuYellow) : FLinearColor(1, 1, 1, W && W->IsHovered() ? 0.16f : 0.0f)); })
				[Cut(ShownOptions[I], 14, bOn ? Hex(KbuNavy) : FLinearColor::White, bOn)]]);
		OptionBox->AddSlot().AutoHeight()[Button];
		Now = bOn ? TSharedPtr<SWidget>(Button) : Now;
	}
	if (OptionList && Now)
	{
		OptionList->ScrollDescendantIntoView(Now, false, EDescendantScrollDestination::IntoView);
	}
}

void SKbuUi::UpdateLog()
{
	const FKbuReplay& Replay = Session->Match()->Replay();
	const auto& Log = Replay.ShownEvents();
	if (Log.size() == LogEvents || (Replay.PlayRunning() && LogEvents > 0)) // 플레이가 끝나기 전에 결과를 알리지 않는다
	{
		return;
	}
	LogEvents = Log.size();
	TArray<FString> Lines = Said(5, 1); // 이번 이닝의 마지막 몇 줄
	for (FString& L : Lines)
	{
		L.RemoveFromStart(TEXT("#"));
	}
	LogText = FString::Join(Lines, TEXT("\n"));
}

TSharedRef<SWidget> SKbuUi::GameResult()
{
	UKbuSession* S = Session;
	const auto Match = S->Match();
	const BoxScore Box = BuildBoxScore(Match->Replay().ShownEvents());
	const auto Setup = Match->Setup();
	const TeamId Ids[2] = {Setup.away.team, Setup.home.team};
	TSharedRef<SWrapBox> Moments = SNew(SWrapBox).UseAllottedSize(true).InnerSlotPadding(FVector2D(5, 5));
	Moments->AddSlot().VAlign(VAlign_Center)[Text(TEXT("하이라이트"), 12, KbuDim)];
	for (const FKbuHighlight& H : Match->Highlights())
	{
		Moments->AddSlot()[Press(H.Label, [S, H] { S->PlayClip(H.PitchSeq, H.Label); }, false, 10)];
	}
	TArray<FColumn> Innings = {{TEXT(""), 160}};
	const int32 N = FMath::Max(Box.innings, 9);
	for (int32 I = 0; I < N; ++I)
	{
		Innings.Add({FString::FromInt(I + 1), 34});
	}
	Innings.Append({{TEXT("R"), 44}, {TEXT("H"), 44}, {TEXT("E"), 44}});
	TArray<FRow> Lines;
	TSharedRef<SHorizontalBox> Bats = SNew(SHorizontalBox);
	TSharedRef<SHorizontalBox> Arms = SNew(SHorizontalBox);
	for (int32 T = 0; T < 2; ++T)
	{
		FRow R;
		R.Cells.Add(TeamName(Ids[T]));
		for (int32 I = 0; I < N; ++I)
		{
			R.Cells.Add(I < static_cast<int32>(Box.teams[T].lineScore.size()) ? FString::FromInt(Box.teams[T].lineScore[I]) : TEXT("-"));
		}
		R.Cells.Append({FString::FromInt(Box.teams[T].runs), FString::FromInt(Box.teams[T].hits), FString::FromInt(Box.teams[T].errors)});
		Lines.Add(MoveTemp(R));
		TArray<FRow> Bat;
		for (const BatterLine& B : Box.batters)
		{
			if (B.team == T && B.slot >= 0)
			{
				Bat.Add({{FString::FromInt(B.slot + 1), PlayerName(B.player), PosKo[kbu::domain::PositionIndex(B.position)], FString::FromInt(B.ab), FString::FromInt(B.r), FString::FromInt(B.h), FString::FromInt(B.hr), FString::FromInt(B.rbi), FString::FromInt(B.bb), FString::FromInt(B.so)}});
			}
		}
		Bat.StableSort([](const FRow& A, const FRow& B) { return FCString::Atoi(*A.Cells[0]) < FCString::Atoi(*B.Cells[0]); });
		TArray<FRow> Pit;
		for (const PitcherLine& P : Box.pitchers)
		{
			if (P.team == T)
			{
				const TCHAR* Mark = P.win ? TEXT(" 승") : P.loss ? TEXT(" 패") : P.save ? TEXT(" 세") : P.hold ? TEXT(" 홀") : TEXT("");
				Pit.Add({{PlayerName(P.player) + Mark, FString::Printf(TEXT("%d.%d"), P.outs / 3, P.outs % 3), FString::FromInt(P.pitches), FString::FromInt(P.h), FString::FromInt(P.r), FString::FromInt(P.er), FString::FromInt(P.bb), FString::FromInt(P.so)}});
			}
		}
		const FMargin Gap(T == 0 ? 0 : 6, 0, T == 0 ? 6 : 0, 0);
		Bats->AddSlot().FillWidth(1.0f).Padding(Gap)[Card(Table({{TEXT(""), 26}, {TEXT("타자"), 96}, {TEXT(""), 44}, {TEXT("타수"), 46}, {TEXT("득"), 34}, {TEXT("안"), 34}, {TEXT("홈"), 34}, {TEXT("타점"), 46}, {TEXT("볼"), 34}, {TEXT("삼"), 34}}, Bat, -1.0f, FString(), 32), KbuPanel, FMargin(10, 8))];
		Arms->AddSlot().FillWidth(1.0f).Padding(Gap)[Card(Table({{TEXT("투수"), 130}, {TEXT("이닝"), 50}, {TEXT("투구"), 50}, {TEXT("안"), 36}, {TEXT("실"), 36}, {TEXT("자"), 36}, {TEXT("볼"), 36}, {TEXT("삼"), 36}}, Pit, -1.0f, FString(), 32), KbuPanel, FMargin(10, 8))];
	}
	TSharedRef<SVerticalBox> Pages_ = SNew(SVerticalBox);
	if (ResultKind == 1)
	{
		Pages_->AddSlot().FillHeight(1.0f)[Commentary()];
	}
	else
	{
		Pages_->AddSlot().FillHeight(0.62f)[Bats];
		Pages_->AddSlot().FillHeight(0.38f).Padding(0, 10, 0, 0)[Arms];
	}
	// 이 경기에서 나온 기록 (구단 운영 경기만)
	TSharedRef<SWrapBox> Feats = SNew(SWrapBox).UseAllottedSize(true).InnerSlotPadding(FVector2D(14, 4));
	if (const auto F = S->Franchise())
	{
		for (const auto& Item : F->GameNews(S->ViewingPast() ? S->PastGame : kbu::GameId(), *Match))
		{
			Feats->AddSlot()[Text(TEXT("★ ") + KbuToFString(Item.title), 12, Item.weight >= 2 ? KbuGold : KbuInk, Item.weight >= 2)];
		}
	}
	return SNew(SBorder).BorderImage(White()).BorderBackgroundColor(Hex(0xD9E0E7, 0.96f)).Padding(FMargin(36, 22))[SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight()[SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0, 0, 30, 0)[Text(S->ViewingPast() ? S->PastDay + TEXT(" 경기") : FString(Box.finished ? TEXT("경기 종료") : TEXT("경기 중단 (비)")), 24, KbuInk, true)]
			+ SHorizontalBox::Slot().FillWidth(1.0f).VAlign(VAlign_Center)[Choice(TEXT("보기"), {TEXT("기록지"), TEXT("문자 중계")}, ResultKind, [this](int32 I) { ResultKind = I; Session->Touch(); })]
			+ SHorizontalBox::Slot().AutoWidth()[Press(S->ViewingPast() ? TEXT("돌아가기") : S->Franchise() ? TEXT("구단으로 (진행 계속)") : TEXT("첫 화면으로"), [S] { S->LeaveMatch(); }, true, 14)]]
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 10)[Card(SNew(SBox).HeightOverride(142)[Table(Innings, Lines, -1.0f, FString(), 42)])]
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, Feats->GetChildren()->Num() > 0 ? 8 : 0)[Feats]
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 10)[Moments]
		+ SVerticalBox::Slot().FillHeight(1.0f)[Pages_]];
}

// 경기 전체 문자 중계. 타석마다 그 장면을 다시 볼 수 있다
TSharedRef<SWidget> SKbuUi::Commentary()
{
	const auto Match = Session->Match();
	const auto& Log = Match->Replay().ShownEvents();
	if (const uint64 Seed = Match->Setup().seed; Seed != CommentaryGame) // 다른 경기는 처음부터 보여 준다
	{
		CommentaryGame = Seed;
		Scrolls.Remove(TEXT("commentary"));
	}
	TSharedRef<SScrollBox> List = SNew(SScrollBox).Style(&Flat()).OnUserScrolled_Lambda([this](float Offset) { Scrolls.Add(TEXT("commentary"), Offset); });
	std::vector<GameEvent> Part;
	uint32 Pitch = 0;
	PlayerId Who;
	auto Flush = [&]
	{
		if (Part.empty())
		{
			return;
		}
		const bool bFirst = Part.front().type == EventType::GameStart;
		if (!bFirst)
		{
			Part.insert(Part.begin(), Log.front()); // 팀 이름은 경기 시작 이벤트에 있다
		}
		TArray<FString> Lines;
		KbuToFString(RenderTextLog(Match->Pack(), Part)).ParseIntoArrayLines(Lines);
		if (!bFirst)
		{
			Lines.RemoveAt(0, FMath::Min(2, Lines.Num())); // 넣어 준 경기 시작 두 줄
		}
		for (FString& L : Lines)
		{
			L.TrimStartAndEndInline();
		}
		const bool bPlay = Who.IsValid() && Pitch > 0;
		if (!Lines.IsEmpty())
		{
			const bool bHead = Lines[0].StartsWith(TEXT("---"));
			if (bHead)
			{
				List->AddSlot().Padding(0, 12, 0, 4)[Text(Lines[0].Replace(TEXT("---"), TEXT("")).TrimStartAndEnd(), 14, KbuGold, true)];
				Lines.RemoveAt(0);
			}
			TSharedRef<SHorizontalBox> Row = SNew(SHorizontalBox);
			Row->AddSlot().AutoWidth().VAlign(VAlign_Top).Padding(0, 0, 12, 0)[SNew(SBox).WidthOverride(64)[bPlay ? Press(TEXT("장면"), [S = Session, Pitch, Label = PlayerName(Who)] { S->PlayClip(Pitch, Label); }, false, 10) : StaticCastSharedRef<SWidget>(SNew(SBox))]];
			Row->AddSlot().FillWidth(1.0f).VAlign(VAlign_Center)[SNew(STextBlock).Text(FText::FromString(FString::Join(Lines, TEXT("\n")))).Font(Font(12)).ColorAndOpacity(bPlay ? KbuInk : KbuDim).AutoWrapText(true)];
			if (!Lines.IsEmpty())
			{
				List->AddSlot().Padding(0, 2)[Row];
			}
		}
		Part.clear();
		Pitch = 0;
		Who = PlayerId();
	};
	for (const GameEvent& E : Log)
	{
		if (E.type == EventType::InningStart)
		{
			Flush();
		}
		Part.push_back(E);
		Pitch = E.type == EventType::PitchThrown ? E.seq : Pitch;
		if (E.type == EventType::PlateAppearanceEnd)
		{
			Who = std::get<PlateAppearanceEndData>(E.data).batter;
			Flush();
		}
	}
	Flush();
	if (const float* Kept = Scrolls.Find(TEXT("commentary")))
	{
		List->SetScrollOffset(*Kept);
	}
	return Card(List);
}

#include "KbuClubUi.inl"
#include "KbuClubHome.inl"
#include "KbuClubShop.inl"
#include "KbuClubGame.inl"
#include "KbuClubLeague.inl"
#include "KbuClubEvent.inl"
#include "KbuClubShowdown.inl"
#include "KbuClubConquest.inl"
#include "KbuClubProgram.inl"
#include "KbuClubMarket.inl"
#include "KbuClubFront.inl"
