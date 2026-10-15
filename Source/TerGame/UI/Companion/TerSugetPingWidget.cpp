#include "UI/Companion/TerSugetPingWidget.h"

#include "Blueprint/WidgetLayoutLibrary.h"
#include "Blueprint/WidgetTree.h"
#include "Companion/TerSuget.h"
#include "Components/Overlay.h"
#include "Player/TerPlayerController.h"
#include "Rendering/DrawElementTypes.h"

void UTerSugetPingWidget::NativeOnInitialized()
{
	Super::NativeOnInitialized();
	WidgetTree->RootWidget = WidgetTree->ConstructWidget<UOverlay>();
	SetVisibility(ESlateVisibility::HitTestInvisible);
}

void UTerSugetPingWidget::NativeTick(const FGeometry& MyGeometry, float InDeltaTime)
{
	Super::NativeTick(MyGeometry, InDeltaTime);
	InvalidateLayoutAndVolatility();
}

int32 UTerSugetPingWidget::NativePaint(const FPaintArgs& Args, const FGeometry& Geometry,
	const FSlateRect& CullingRect, FSlateWindowElementList& DrawElements, int32 LayerId,
	const FWidgetStyle& Style, bool bParentEnabled) const
{
	const int32 Layer = Super::NativePaint(Args, Geometry, CullingRect, DrawElements, LayerId, Style, bParentEnabled) + 1;
	ATerPlayerController* Player = Cast<ATerPlayerController>(GetOwningPlayer());
	if (!Player || !Player->GetPawn()) return Layer;
	if (Player->IsAimingSugetPing())
	{
		FHitResult Hit;
		const FLinearColor Color = (Player->GetSugetPingAimHit(Hit)
			? FLinearColor::White : FLinearColor(0.5f, 0.5f, 0.5f)) * Style.GetColorAndOpacityTint();
		const FVector2D Center = Geometry.GetLocalSize() * 0.5;
		for (const FVector2D& Direction : {FVector2D(1, 0), FVector2D(-1, 0), FVector2D(0, 1), FVector2D(0, -1)})
		{
			FSlateDrawElement::MakeLines(DrawElements, Layer, Geometry.ToPaintGeometry(),
				{Center + Direction * 5.0, Center + Direction * 13.0}, ESlateDrawEffect::None, Color, true, 2.0f);
		}
	}
	const ATerSuget* Suget = Player->GetActiveSuget();
	if (IsValid(Suget) && Suget->HasPingDestination())
	{
		FVector CameraLocation;
		FRotator CameraRotation;
		Player->GetPlayerViewPoint(CameraLocation, CameraRotation);
		FVector2D Position;
		if (FVector::DotProduct(Suget->GetPingLocation() - CameraLocation, CameraRotation.Vector()) > 0.0 &&
			UWidgetLayoutLibrary::ProjectWorldLocationToWidgetPosition(Player, Suget->GetPingLocation(), Position, true))
		{
			const TArray<FVector2D> Points = {Position + FVector2D(0, -16), Position + FVector2D(10, -6),
				Position, Position + FVector2D(-10, -6), Position + FVector2D(0, -16)};
			FSlateDrawElement::MakeLines(DrawElements, Layer, Geometry.ToPaintGeometry(), Points,
				ESlateDrawEffect::None, FLinearColor(0.1f, 0.8f, 1.0f) * Style.GetColorAndOpacityTint(), true, 3.0f);
		}
	}
	return Layer;
}
