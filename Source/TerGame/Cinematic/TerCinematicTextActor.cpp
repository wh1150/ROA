#include "Cinematic/TerCinematicTextActor.h"

#include "CanvasItem.h"
#include "CanvasTypes.h"
#include "Debug/DebugDrawService.h"
#include "Engine/Canvas.h"
#include "Engine/Font.h"
#include "Fonts/FontMeasure.h"
#include "Framework/Application/SlateApplication.h"
#include "Rendering/SlateRenderer.h"
#include "SceneInterface.h"
#include "SceneView.h"
#include "UObject/ConstructorHelpers.h"

namespace TerCinematicText
{
	/** Reference view height that FontSize, ScreenPosition and ShadowOffset are authored against. */
	constexpr double ReferenceHeight = 1080.0;
}

ATerCinematicTextActor::ATerCinematicTextActor()
{
	PrimaryActorTick.bCanEverTick = false;
	SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("Root")));
	SetCanBeDamaged(false);

	// Project runtime font with Korean glyphs (Noto Sans KR / Hahmlet); shared with the dialogue UI.
	static ConstructorHelpers::FObjectFinder<UFont> DefaultFont(TEXT("/Game/Ter/UI/Fonts/FNT_Narrative.FNT_Narrative"));
	Font = DefaultFont.Object;
}

void ATerCinematicTextActor::PostRegisterAllComponents()
{
	Super::PostRegisterAllComponents();
	if (!HasAnyFlags(RF_ClassDefaultObject | RF_ArchetypeObject) && !GameDrawHandle.IsValid())
	{
		// "Game" covers game / PIE viewports and editor viewports in game view, "Editor" the other editor viewports.
		const FDebugDrawDelegate Draw = FDebugDrawDelegate::CreateUObject(this, &ATerCinematicTextActor::DrawText);
		GameDrawHandle = UDebugDrawService::Register(TEXT("Game"), Draw);
		EditorDrawHandle = UDebugDrawService::Register(TEXT("Editor"), Draw);
	}
}

void ATerCinematicTextActor::PostUnregisterAllComponents()
{
	UDebugDrawService::Unregister(GameDrawHandle);
	UDebugDrawService::Unregister(EditorDrawHandle);
	GameDrawHandle.Reset();
	EditorDrawHandle.Reset();
	Super::PostUnregisterAllComponents();
}

void ATerCinematicTextActor::DrawText(UCanvas* Canvas, APlayerController* PlayerController)
{
	const FSceneView* View = Canvas ? Canvas->SceneView : nullptr;
	if (!View || !View->Family || !View->Family->Scene || View->Family->Scene->GetWorld() != GetWorld()
		|| Text.IsEmpty() || Opacity <= 0.f || !Font || IsHidden())
	{
		return;
	}
#if WITH_EDITOR
	if (IsTemporarilyHiddenInEditor())
	{
		return;
	}
#endif
	if (LastDrawFrame == GFrameCounter && LastDrawCanvas == Canvas->Canvas)
	{
		return;
	}
	LastDrawFrame = GFrameCounter;
	LastDrawCanvas = Canvas->Canvas;

	// View rect is in pixels; the canvas may be DPI scaled (editor viewports), so convert pixels to canvas units.
	const FIntRect& Rect = View->UnscaledViewRect;
	const double DPIScale = FMath::Max(Canvas->Canvas->GetDPIScale(), UE_KINDA_SMALL_NUMBER);
	const double PixelScale = Rect.Height() / TerCinematicText::ReferenceHeight;

	FSlateFontInfo FontInfo(Font, FMath::Max(1, FMath::RoundToInt(FontSize * PixelScale / DPIScale)), Typeface);
	FontInfo.LetterSpacing = LetterSpacing;

	if (!FSlateApplication::IsInitialized() || !FSlateApplication::Get().GetRenderer())
	{
		return;
	}
	const TSharedRef<FSlateFontMeasure> Measure = FSlateApplication::Get().GetRenderer()->GetFontMeasureService();

	// Lines are measured and placed one by one so they can be justified inside the block.
	TArray<FString> Lines;
	Text.ToString().ParseIntoArrayLines(Lines, false);
	const double LineHeight = Measure->GetMaxCharacterHeight(FontInfo);
	TArray<double, TInlineAllocator<8>> Widths;
	double BlockWidth = 0.0;
	for (const FString& Line : Lines)
	{
		BlockWidth = FMath::Max(BlockWidth, Widths.Add_GetRef(Measure->Measure(Line, FontInfo).X));
	}
	const FVector2D BlockSize(BlockWidth, LineHeight * Lines.Num());
	const FVector2D Anchor = (FVector2D(Rect.Min) + ScreenPosition * FVector2D(Rect.Size())) / DPIScale;
	const FVector2D TopLeft = Anchor - BlockSize * Pivot;
	const double Justify = Justification == ETextJustify::Center ? 0.5 : Justification == ETextJustify::Right ? 1.0 : 0.0;

	FLinearColor DrawColor = Color;
	DrawColor.A *= Opacity;
	FLinearColor Shadow = ShadowColor;
	Shadow.A *= Opacity;
	for (int32 Index = 0; Index < Lines.Num(); ++Index)
	{
		const FVector2D Position(TopLeft.X + (BlockWidth - Widths[Index]) * Justify, TopLeft.Y + LineHeight * Index);
		FCanvasTextItem Item(Position, FText::FromString(Lines[Index]), FontInfo, DrawColor);
		if (bShadow)
		{
			Item.EnableShadow(Shadow, ShadowOffset * PixelScale / DPIScale);
		}
		Canvas->DrawItem(Item);
	}
}
