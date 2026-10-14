#include "UI/Scan/TerScanMarkerWidget.h"

#include "Companion/Scan/TerScannableComponent.h"
#include "Blueprint/WidgetLayoutLibrary.h"
#include "Blueprint/WidgetTree.h"
#include "Camera/CameraComponent.h"
#include "Components/Overlay.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/Engine.h"
#include "Engine/Font.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Rendering/DrawElementTypes.h"
#include "UObject/ConstructorHelpers.h"

UTerScanMarkerWidget::UTerScanMarkerWidget(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> Material(
		TEXT("/Game/Ter/Companion/Scan/M_ScanTargetOutline.M_ScanTargetOutline"));
	OutlineMaterial = Material.Object;
	MarkerFont = TSoftObjectPtr<UFont>(
		FSoftObjectPath(TEXT("/Game/Ter/UI/Fonts/FNT_Presentation.FNT_Presentation")));
}

void UTerScanMarkerWidget::NativeOnInitialized()
{
	Super::NativeOnInitialized();
	WidgetTree->RootWidget = WidgetTree->ConstructWidget<UOverlay>();
	SetVisibility(ESlateVisibility::HitTestInvisible);
}

void UTerScanMarkerWidget::NativeConstruct()
{
	Super::NativeConstruct();
	APlayerController* Player = GetOwningPlayer();
	if (Player && IsValid(Player->GetViewTarget()))
	{
		TInlineComponentArray<UCameraComponent*> Cameras(Player->GetViewTarget());
		for (UCameraComponent* Camera : Cameras)
		{
			if (Camera->IsActive())
			{
				OutlineCamera = Camera;
				PreviousBlendWeight = Camera->PostProcessBlendWeight;
				break;
			}
		}
	}
}

void UTerScanMarkerWidget::RevealTarget(UTerScannableComponent* Target, float Duration)
{
	APlayerController* Player = GetOwningPlayer();
	if (!IsValid(Target) || !Player || !Player->IsLocalController())
	{
		return;
	}
	FTerScanMarkerEntry& Entry = Markers.AddDefaulted_GetRef();
	Entry.Target = Target;
	Entry.Remaining = FMath::Max(Duration, 0.1f);
	APawn* Pawn = Player->GetPawn();
	Entry.OutlineColor = Target->GetOutlineColor();
	Entry.OutlineThickness = FMath::Max(Target->GetOutlineThickness(), 0.0f);
	if (!Pawn || !OutlineMaterial || !IsValid(OutlineCamera) || Entry.OutlineThickness <= 0.0f)
	{
		return;
	}
	// Identical styles share one stencil and post-process pass, not one pass per target.
	TSet<int32> UsedStencils;
	for (const FTerScanMarkerEntry& Existing : Markers)
	{
		if (Existing.OutlineMaterial)
		{
			UsedStencils.Add(Existing.OutlineStencil);
			if (Existing.OutlineColor == Entry.OutlineColor && Existing.OutlineThickness == Entry.OutlineThickness)
			{
				Entry.OutlineMaterial = Existing.OutlineMaterial;
				Entry.OutlineStencil = Existing.OutlineStencil;
				break;
			}
		}
	}
	if (!Entry.OutlineMaterial)
	{
		// 0 is background, 255 is left available for other effects.
		for (int32 Stencil = 254; Stencil > 0; --Stencil)
		{
			if (!UsedStencils.Contains(Stencil))
			{
				Entry.OutlineStencil = Stencil;
				break;
			}
		}
		if (Entry.OutlineStencil == 0)
		{
			return; // Stencil capacity exhausted: keep the location marker.
		}
		Entry.OutlineMaterial = UMaterialInstanceDynamic::Create(OutlineMaterial, this);
		Entry.OutlineMaterial->SetScalarParameterValue(TEXT("OutlineStencil"), Entry.OutlineStencil);
		Entry.OutlineMaterial->SetScalarParameterValue(TEXT("OutlineThickness"), Entry.OutlineThickness);
		Entry.OutlineMaterial->SetVectorParameterValue(TEXT("OutlineColor"), Entry.OutlineColor);
		Entry.OutlineMaterial->SetScalarParameterValue(TEXT("OutlineAlpha"), Entry.OutlineColor.A);
		OutlineCamera->AddOrUpdateBlendable(Entry.OutlineMaterial, 1.0f);
	}
	OutlineCamera->SetPostProcessBlendWeight(1.0f);
	bOutlineAttached = true;
	TInlineComponentArray<UMeshComponent*> Meshes(Target->GetOwner());
	for (UMeshComponent* Source : Meshes)
	{
		if (!Source->IsVisible())
		{
			continue;
		}
		UMeshComponent* Outline = nullptr;
		if (UStaticMeshComponent* Static = Cast<UStaticMeshComponent>(Source); Static && Static->GetStaticMesh())
		{
			UStaticMeshComponent* Copy = NewObject<UStaticMeshComponent>(Pawn);
			Copy->SetStaticMesh(Static->GetStaticMesh());
			Outline = Copy;
		}
		else if (USkeletalMeshComponent* Skeletal = Cast<USkeletalMeshComponent>(Source); Skeletal && Skeletal->GetSkeletalMeshAsset())
		{
			USkeletalMeshComponent* Copy = NewObject<USkeletalMeshComponent>(Pawn);
			Copy->SetSkeletalMesh(Skeletal->GetSkeletalMeshAsset());
			Copy->SetLeaderPoseComponent(Skeletal);
			Outline = Copy;
		}
		if (!Outline)
		{
			continue;
		}
		Outline->SetupAttachment(Source);
		Outline->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Outline->SetGenerateOverlapEvents(false);
		Outline->SetCastShadow(false);
		Outline->SetOnlyOwnerSee(true);
		Outline->SetRenderInMainPass(false);
		Outline->SetRenderInDepthPass(false);
		Outline->SetRenderCustomDepth(true);
		Outline->SetCustomDepthStencilValue(Entry.OutlineStencil);
		Outline->RegisterComponent();
		Entry.OutlineMeshes.Add(Outline);
	}
}

void UTerScanMarkerWidget::DestroyOutline(FTerScanMarkerEntry& Entry)
{
	for (UMeshComponent* Mesh : Entry.OutlineMeshes)
	{
		if (IsValid(Mesh))
		{
			Mesh->DestroyComponent();
		}
	}
	Entry.OutlineMeshes.Reset();
	if (Entry.OutlineMaterial && IsValid(OutlineCamera))
	{
		const bool bStillUsed = Markers.ContainsByPredicate([&Entry](const FTerScanMarkerEntry& Other)
		{
			return &Other != &Entry && Other.OutlineMaterial == Entry.OutlineMaterial;
		});
		if (!bStillUsed)
		{
			OutlineCamera->RemoveBlendable(Entry.OutlineMaterial);
		}
	}
	Entry.OutlineMaterial = nullptr;
}

void UTerScanMarkerWidget::ClearMarkers()
{
	for (FTerScanMarkerEntry& Entry : Markers)
	{
		DestroyOutline(Entry);
	}
	Markers.Reset();
	if (bOutlineAttached && IsValid(OutlineCamera))
	{
		OutlineCamera->SetPostProcessBlendWeight(PreviousBlendWeight);
	}
	bOutlineAttached = false;
}

void UTerScanMarkerWidget::NativeDestruct()
{
	ClearMarkers();
	Super::NativeDestruct();
}

void UTerScanMarkerWidget::NativeTick(const FGeometry& MyGeometry, float InDeltaTime)
{
	Super::NativeTick(MyGeometry, InDeltaTime);
	if (!GetOwningPlayer() || !GetOwningPlayer()->GetPawn())
	{
		ClearMarkers();
		return;
	}
	TMap<UMaterialInstanceDynamic*, float> StyleExpiries;
	for (int32 Index = Markers.Num() - 1; Index >= 0; --Index)
	{
		FTerScanMarkerEntry& Entry = Markers[Index];
		Entry.Remaining -= InDeltaTime;
		if (!Entry.Target.IsValid() || !IsValid(Entry.Target->GetOwner()) || Entry.Remaining <= 0.0f)
		{
			DestroyOutline(Entry);
			Markers.RemoveAt(Index);
		}
		else if (Entry.OutlineMaterial)
		{
			float& LastExpiry = StyleExpiries.FindOrAdd(Entry.OutlineMaterial);
			LastExpiry = FMath::Max(LastExpiry, Entry.Remaining);
		}
	}
	if (Markers.IsEmpty())
	{
		ClearMarkers();
	}
	else if (IsValid(OutlineCamera))
	{
		// The surface wave can end before the independently-lived target markers.
		OutlineCamera->SetPostProcessBlendWeight(1.0f);
		for (const TPair<UMaterialInstanceDynamic*, float>& StyleExpiry : StyleExpiries)
		{
			StyleExpiry.Key->SetScalarParameterValue(TEXT("ScanOpacity"), FMath::Clamp(StyleExpiry.Value, 0.0f, 1.0f));
		}
	}
}

int32 UTerScanMarkerWidget::NativePaint(const FPaintArgs& Args, const FGeometry& Geometry,
	const FSlateRect& CullingRect, FSlateWindowElementList& DrawElements, int32 LayerId,
	const FWidgetStyle& Style, bool bParentEnabled) const
{
	const int32 Layer = Super::NativePaint(Args, Geometry, CullingRect, DrawElements, LayerId, Style, bParentEnabled) + 1;
	APlayerController* Player = GetOwningPlayer();
	if (!Player || !Player->IsLocalController() || !Player->GetPawn())
	{
		return Layer;
	}
	const FVector2D Size = Geometry.GetLocalSize();
	const FVector2D Center = Size * 0.5;
	const FVector2D Half = Center - FVector2D(48.0, 48.0);
	if (Half.X <= 0.0 || Half.Y <= 0.0)
	{
		return Layer;
	}
	FVector CameraLocation;
	FRotator CameraRotation;
	Player->GetPlayerViewPoint(CameraLocation, CameraRotation);
	const FRotationMatrix CameraBasis(CameraRotation);
	const FVector Forward = CameraBasis.GetUnitAxis(EAxis::X);
	const FVector Right = CameraBasis.GetUnitAxis(EAxis::Y);
	const FVector Up = CameraBasis.GetUnitAxis(EAxis::Z);
	UFont* FontObject = MarkerFont.Get();
	if (!FontObject && GEngine)
	{
		FontObject = GEngine->GetSmallFont();
	}
	const FSlateFontInfo Font(
		FontObject,
		18,
		MarkerFont.IsValid() ? FName(TEXT("SystemLog")) : NAME_None);
	for (const FTerScanMarkerEntry& Entry : Markers)
	{
		UTerScannableComponent* Target = Entry.Target.Get();
		if (!Target || !IsValid(Target->GetOwner()))
		{
			continue;
		}
		const FVector Location = Target->GetMarkerWorldLocation();
		const FVector Offset = Location - CameraLocation;
		FVector2D Position;
		const bool bProjected = UWidgetLayoutLibrary::ProjectWorldLocationToWidgetPosition(Player, Location, Position, true);
		const bool bInside = bProjected && FVector::DotProduct(Offset, Forward) > 0.0 &&
			Position.X >= 48.0 && Position.X <= Size.X - 48.0 && Position.Y >= 48.0 && Position.Y <= Size.Y - 48.0;
		FVector2D Direction;
		if (!bInside)
		{
			// Never project a behind-camera point: mirrored projections reverse its direction.
			Direction = bProjected && FVector::DotProduct(Offset, Forward) > 0.0 ? Position - Center :
				FVector2D(FVector::DotProduct(Offset, Right), -FVector::DotProduct(Offset, Up));
			if (Direction.IsNearlyZero())
			{
				Direction = FVector2D(0.0, 1.0); // A target directly behind points down.
			}
			Direction.Normalize();
			const double EdgeScale = 1.0 / FMath::Max(FMath::Abs(Direction.X) / Half.X, FMath::Abs(Direction.Y) / Half.Y);
			Position = Center + Direction * EdgeScale;
		}
		FLinearColor Color = Target->GetMarkerColor();
		Color.A *= FMath::Clamp(Entry.Remaining, 0.0f, 1.0f);
		Color *= Style.GetColorAndOpacityTint();
		TArray<FVector2D> Points;
		if (bInside)
		{
			Points = {Position + FVector2D(0, -5), Position + FVector2D(5, 0), Position + FVector2D(0, 5),
				Position + FVector2D(-5, 0), Position + FVector2D(0, -5)};
		}
		else
		{
			const FVector2D Side(-Direction.Y, Direction.X);
			Points = {Position - Direction * 7.0 + Side * 5.0, Position + Direction * 5.0,
				Position - Direction * 7.0 - Side * 5.0};
		}
		FSlateDrawElement::MakeLines(DrawElements, Layer, Geometry.ToPaintGeometry(), Points, ESlateDrawEffect::None, Color, true, 2.0f);
		const int32 Meters = FMath::RoundToInt(FVector::Distance(Player->GetPawn()->GetActorLocation(), Target->GetScanWorldLocation()) / 100.0f);
		const FString Label = FString::Printf(TEXT("%d m"), Meters);
		// Keep text inward from edge arrows so it never leaves the player viewport.
		const FVector2D TextPosition = bInside ? Position + FVector2D(-18, 9) :
			Position - Direction * 28.0 + FVector2D(-18, -8);
		FSlateDrawElement::MakeText(DrawElements, Layer + 1,
			Geometry.ToPaintGeometry(FVector2D(70, 18), FSlateLayoutTransform(TextPosition)), Label, Font,
			ESlateDrawEffect::None, FLinearColor(1, 1, 1, Color.A));
	}
	return Layer + 1;
}
