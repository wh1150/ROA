#include "UI/Objective/TerObjectiveMarkerWidget.h"

#include "Blueprint/WidgetLayoutLibrary.h"
#include "Blueprint/WidgetTree.h"
#include "Components/Overlay.h"
#include "Components/SceneComponent.h"
#include "GameFramework/PlayerController.h"
#include "Rendering/DrawElementTypes.h"
#include "UI/Viewmodel/TerObjectiveViewModel.h"

void UTerObjectiveMarkerWidget::NativeOnInitialized()
{
	Super::NativeOnInitialized();
	if (WidgetTree && !WidgetTree->RootWidget)
	{
		WidgetTree->RootWidget = WidgetTree->ConstructWidget<UOverlay>();
	}
}

void UTerObjectiveMarkerWidget::NativeConstruct()
{
	Super::NativeConstruct();
	SetVisibility(ESlateVisibility::HitTestInvisible);
	ObjectiveViewModel = NewObject<UTerObjectiveViewModel>(this);
	ObjectiveViewModel->AddFieldValueChangedDelegate(
		UTerObjectiveViewModel::FFieldNotificationClassDescriptor::Markers,
		INotifyFieldValueChanged::FFieldValueChangedDelegate::CreateUObject(this, &ThisClass::HandleMarkersChanged));
	ObjectiveViewModel->StartListening(GetOwningPlayer());
	HandleMarkersChanged(ObjectiveViewModel, UTerObjectiveViewModel::FFieldNotificationClassDescriptor::Markers);
}

void UTerObjectiveMarkerWidget::NativeDestruct()
{
	if (ObjectiveViewModel)
	{
		ObjectiveViewModel->RemoveAllFieldValueChangedDelegates(this);
		ObjectiveViewModel->StopListening();
		ObjectiveViewModel = nullptr;
	}
	ForceVolatile(false);
	Super::NativeDestruct();
}

void UTerObjectiveMarkerWidget::HandleMarkersChanged(UObject* ViewModel, UE::FieldNotification::FFieldId FieldId)
{
	const bool bHasMarkers = ObjectiveViewModel && !ObjectiveViewModel->Markers.IsEmpty();
	SetVisibility(bHasMarkers ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
	// Repaint moving targets and camera changes without ticking gameplay state or invalidating layout.
	ForceVolatile(bHasMarkers);
}

int32 UTerObjectiveMarkerWidget::NativePaint(const FPaintArgs& Args, const FGeometry& Geometry,
	const FSlateRect& CullingRect, FSlateWindowElementList& DrawElements, int32 LayerId,
	const FWidgetStyle& Style, bool bParentEnabled) const
{
	const int32 Layer = Super::NativePaint(Args, Geometry, CullingRect, DrawElements, LayerId, Style, bParentEnabled) + 1;
	APlayerController* Player = GetOwningPlayer();
	if (!Player || !Player->IsLocalController() || !ObjectiveViewModel)
	{
		return Layer;
	}
	const FVector2D Size = Geometry.GetLocalSize();
	const FVector2D Center = Size * 0.5;
	const FVector2D Half = Center - FVector2D(EdgePadding);
	if (Half.X <= 0.0 || Half.Y <= 0.0)
	{
		return Layer;
	}
	FVector CameraLocation;
	FRotator CameraRotation;
	Player->GetPlayerViewPoint(CameraLocation, CameraRotation);
	const FRotationMatrix CameraBasis(CameraRotation);
	const FGeometry ScreenGeometry = UWidgetLayoutLibrary::GetPlayerScreenWidgetGeometry(Player);
	TArray<FVector2D> Points;
	Points.Reserve(5);
	for (const FTerObjectiveMarker& Marker : ObjectiveViewModel->Markers)
	{
		const USceneComponent* Target = Marker.Target.Get();
		if (!IsValid(Target) || !IsValid(Target->GetOwner()) || Target->GetOwner()->IsActorBeingDestroyed())
		{
			continue;
		}
		const FVector Location = Target->GetComponentLocation();
		const FVector Offset = Location - CameraLocation;
		FVector2D Position = FVector2D::ZeroVector;
		const bool bProjected = UWidgetLayoutLibrary::ProjectWorldLocationToWidgetPosition(Player, Location, Position, true);
		Position = Geometry.AbsoluteToLocal(ScreenGeometry.LocalToAbsolute(Position));
		const bool bInFront = FVector::DotProduct(Offset, CameraBasis.GetUnitAxis(EAxis::X)) > 0.0;
		const bool bInside = bProjected && bInFront && Position.X >= EdgePadding && Position.X <= Size.X - EdgePadding
			&& Position.Y >= EdgePadding && Position.Y <= Size.Y - EdgePadding;
		FVector2D Direction = FVector2D::ZeroVector;
		if (!bInside)
		{
			if (bProjected && bInFront)
			{
				Direction = Position - Center;
			}
			else
			{
				Direction = FVector2D(FVector::DotProduct(Offset, CameraBasis.GetUnitAxis(EAxis::Y)),
					-FVector::DotProduct(Offset, CameraBasis.GetUnitAxis(EAxis::Z)));
			}
			if (Direction.IsNearlyZero())
			{
				Direction = FVector2D(0.0, 1.0);
			}
			Direction.Normalize();
			const double EdgeScale = 1.0 / FMath::Max(FMath::Abs(Direction.X) / Half.X, FMath::Abs(Direction.Y) / Half.Y);
			Position = Center + Direction * EdgeScale;
		}
		Points.Reset();
		if (bInside)
		{
			Points.Add(Position + FVector2D(0.0, -6.0));
			Points.Add(Position + FVector2D(6.0, 0.0));
			Points.Add(Position + FVector2D(0.0, 6.0));
			Points.Add(Position + FVector2D(-6.0, 0.0));
			Points.Add(Points[0]);
		}
		else
		{
			const FVector2D Side(-Direction.Y, Direction.X);
			Points.Add(Position - Direction * 7.0 + Side * 5.0);
			Points.Add(Position + Direction * 5.0);
			Points.Add(Position - Direction * 7.0 - Side * 5.0);
		}
		FSlateDrawElement::MakeLines(DrawElements, Layer, Geometry.ToPaintGeometry(), Points,
			ESlateDrawEffect::None, MarkerColor * Style.GetColorAndOpacityTint(), true, 2.f);
	}
	return Layer;
}
