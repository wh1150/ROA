#include "UI/Objective/TerObjectiveMarkerWidget.h"

#include "AbilitySystemComponent.h"
#include "AbilitySystemGlobals.h"
#include "Blueprint/WidgetLayoutLibrary.h"
#include "Blueprint/WidgetTree.h"
#include "Combat/TerCombatGameplayTags.h"
#include "Components/Overlay.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "Rendering/DrawElementTypes.h"
#include "UI/Viewmodel/TerObjectiveViewModel.h"
#include "World/Objective/TerObjectiveTargetComponent.h"
#include "World/Objective/TerObjectiveTargetRegistry.h"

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
	if (UWorld* World = GetWorld())
	{
		UTerObjectiveTargetRegistry* Source = World->GetSubsystem<UTerObjectiveTargetRegistry>();
		Registry = Source;
		if (Source)
		{
			RegistryChangedHandle = Source->OnRegistryChanged.AddUObject(this, &ThisClass::RebuildTargetCache);
		}
	}
	ObjectiveViewModel = NewObject<UTerObjectiveViewModel>(this);
	ObjectiveViewModel->AddFieldValueChangedDelegate(
		UTerObjectiveViewModel::FFieldNotificationClassDescriptor::Entries,
		INotifyFieldValueChanged::FFieldValueChangedDelegate::CreateUObject(this, &ThisClass::HandleEntriesChanged));
	ObjectiveViewModel->StartListening(GetOwningPlayer());
	RebuildTargetCache();
}

void UTerObjectiveMarkerWidget::NativeDestruct()
{
	if (UTerObjectiveTargetRegistry* Source = Registry.Get())
	{
		Source->OnRegistryChanged.Remove(RegistryChangedHandle);
	}
	RegistryChangedHandle.Reset();
	Registry.Reset();
	Targets.Reset();
	if (ObjectiveViewModel)
	{
		ObjectiveViewModel->RemoveAllFieldValueChangedDelegates(this);
		ObjectiveViewModel->StopListening();
		ObjectiveViewModel = nullptr;
	}
	ForceVolatile(false);
	Super::NativeDestruct();
}

void UTerObjectiveMarkerWidget::HandleEntriesChanged(UObject* ViewModel, UE::FieldNotification::FFieldId FieldId)
{
	if (!ObjectiveViewModel)
	{
		return;
	}
	TArray<FName> CompletedIds;
	for (const FTerObjectiveViewEntry& Entry : ObjectiveViewModel->Entries)
	{
		if (Entry.bCompleted)
		{
			CompletedIds.Add(Entry.ObjectiveId);
		}
	}
	for (FName Id : CompletedIds)
	{
		ObjectiveViewModel->ReleaseCompleted(Id);
	}
	RebuildTargetCache();
}

void UTerObjectiveMarkerWidget::RebuildTargetCache()
{
	Targets.Reset();
	UTerObjectiveTargetRegistry* Source = Registry.Get();
	if (ObjectiveViewModel && Source)
	{
		TArray<TWeakObjectPtr<UTerObjectiveTargetComponent>> Found;
		for (const FTerObjectiveViewEntry& Entry : ObjectiveViewModel->Entries)
		{
			if (Entry.bShowMarker && !Entry.bCompleted && !Entry.MarkerTargetId.IsNone())
			{
				Source->FindTargets(Entry.MarkerTargetId, Found);
				for (const TWeakObjectPtr<UTerObjectiveTargetComponent>& Target : Found)
				{
					Targets.AddUnique(Target);
				}
			}
		}
	}
	const bool bHasTargets = !Targets.IsEmpty();
	SetVisibility(bHasTargets ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
	// Moving targets and camera changes require paint, without widget Tick or layout invalidation.
	ForceVolatile(bHasTargets);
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
	for (const TWeakObjectPtr<UTerObjectiveTargetComponent>& TargetPtr : Targets)
	{
		const UTerObjectiveTargetComponent* Target = TargetPtr.Get();
		if (!IsValid(Target) || !IsValid(Target->GetOwner()) || Target->GetOwner()->IsActorBeingDestroyed())
		{
			continue;
		}
		const UAbilitySystemComponent* ASC = UAbilitySystemGlobals::GetAbilitySystemComponentFromActor(Target->GetOwner());
		if (ASC && ASC->HasMatchingGameplayTag(TerCombatGameplayTags::State_Dead))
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
		// The images and their tint come from the WBP class defaults.
		const FSlateBrush& Brush = bInside ? OnScreenBrush : EdgeArrowBrush;
		const FVector2D IconSize = FVector2D(Brush.GetImageSize());
		const FPaintGeometry IconGeometry = Geometry.ToPaintGeometry(IconSize, FSlateLayoutTransform(Position - IconSize * 0.5));
		const FLinearColor Tint = Brush.GetTint(Style) * Style.GetColorAndOpacityTint();

		if (bInside)
		{
			FSlateDrawElement::MakeBox(DrawElements, Layer, IconGeometry, &Brush, ESlateDrawEffect::None, Tint);
		}
		else
		{
			// The arrow image points up; rotate it from up toward the target direction (Slate Y is down).
			const float Angle = static_cast<float>(FMath::Atan2(Direction.Y, Direction.X) + UE_HALF_PI);
			FSlateDrawElement::MakeRotatedBox(DrawElements, Layer, IconGeometry, &Brush, ESlateDrawEffect::None,
				Angle, TOptional<FVector2f>(), FSlateDrawElement::RelativeToElement, Tint);
		}
	}
	return Layer;
}
