#include "UI/Scan/TerScanMarkerWidget.h"

#include "Suget/Scan/TerScannableComponent.h"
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
#include "Rendering/TerCustomStencil.h"
#include "UI/Foundation/TerUIEffectLibrary.h"

namespace TerScanMarkerWidgetPrivate
{
	constexpr float OutlineOpacity = 0.5f;
}

struct UTerScanMarkerWidget::FMaterialParameters
{
	inline static const FName OutlineStencil{TEXT("OutlineStencil")};
	inline static const FName OutlineThickness{TEXT("OutlineThickness")};
	inline static const FName OutlineColor{TEXT("OutlineColor")};
	inline static const FName OutlineAlpha{TEXT("OutlineAlpha")};
	inline static const FName ScanOpacity{TEXT("ScanOpacity")};
};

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

void UTerScanMarkerWidget::RevealTarget(UTerScannableComponent* Target, float Duration,
	float ExitBlinkDuration, int32 ExitBlinkCount)
{
	APlayerController* Player = GetOwningPlayer();
	if (!IsValid(Target) || !Player || !Player->IsLocalController())
	{
		return;
	}
	FTerScanMarkerEntry& Entry = Markers.AddDefaulted_GetRef();
	Entry.Target = Target;
	Entry.Remaining = FMath::Max(Duration, 0.1f);
	Entry.ExitBlinkDuration = FMath::Min(Entry.Remaining, FMath::Max(ExitBlinkDuration, 0.01f));
	Entry.ExitBlinkCount = FMath::Max(1, ExitBlinkCount);
	Entry.OutlineColor = Target->GetOutlineColor().CopyWithNewOpacity(TerScanMarkerWidgetPrivate::OutlineOpacity);
	Entry.OutlineThickness = FMath::Max(Target->GetOutlineThickness(), 0.0f);
	CreateOutline(Entry);
}

bool UTerScanMarkerWidget::AcquireOutlineStyle(FTerScanMarkerEntry& Entry)
{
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
		Entry.OutlineStencil = TerCustomStencil::AcquireDynamicStencil(GetWorld(), /*bPreferHigh=*/true, &UsedStencils);
		if (Entry.OutlineStencil == 0)
		{
			return false; // Stencil capacity exhausted: keep the location marker.
		}
		Entry.OutlineMaterial = UMaterialInstanceDynamic::Create(OutlineMaterial, this);
		Entry.OutlineMaterial->SetScalarParameterValue(FMaterialParameters::OutlineStencil, Entry.OutlineStencil);
		Entry.OutlineMaterial->SetScalarParameterValue(FMaterialParameters::OutlineThickness, Entry.OutlineThickness);
		Entry.OutlineMaterial->SetVectorParameterValue(FMaterialParameters::OutlineColor, Entry.OutlineColor);
		Entry.OutlineMaterial->SetScalarParameterValue(FMaterialParameters::OutlineAlpha, Entry.OutlineColor.A);
		Entry.OutlineMaterial->SetScalarParameterValue(FMaterialParameters::ScanOpacity, 1.0f);
		OutlineCamera->AddOrUpdateBlendable(Entry.OutlineMaterial, 1.0f);
	}
	return true;
}

void UTerScanMarkerWidget::CreateOutline(FTerScanMarkerEntry& Entry)
{
	APawn* Pawn = GetOwningPlayer()->GetPawn();
	if (!Pawn || !OutlineMaterial || !IsValid(OutlineCamera) || Entry.OutlineThickness <= 0.0f
		|| !AcquireOutlineStyle(Entry))
	{
		return;
	}
	OutlineCamera->SetPostProcessBlendWeight(1.0f);
	bOutlineAttached = true;
	TInlineComponentArray<UMeshComponent*> Meshes(Entry.Target->GetOwner());
	for (UMeshComponent* Source : Meshes)
	{
		if (!Source->IsVisible())
		{
			continue;
		}
		if (UMeshComponent* Outline = CreateOutlineMesh(Pawn, Source, Entry.OutlineStencil))
		{
			Outline->SetVisibility(Entry.Opacity > 0.0f);
			Entry.OutlineMeshes.Add(Outline);
		}
	}
}

UMeshComponent* UTerScanMarkerWidget::CreateOutlineMesh(
	APawn* OwnerPawn, UMeshComponent* Source, int32 Stencil)
{
	UMeshComponent* Outline = nullptr;
	if (UStaticMeshComponent* Static = Cast<UStaticMeshComponent>(Source); Static && Static->GetStaticMesh())
	{
		UStaticMeshComponent* Copy = NewObject<UStaticMeshComponent>(OwnerPawn);
		Copy->SetStaticMesh(Static->GetStaticMesh());
		Outline = Copy;
	}
	else if (USkeletalMeshComponent* Skeletal = Cast<USkeletalMeshComponent>(Source); Skeletal && Skeletal->GetSkeletalMeshAsset())
	{
		USkeletalMeshComponent* Copy = NewObject<USkeletalMeshComponent>(OwnerPawn);
		Copy->SetSkeletalMesh(Skeletal->GetSkeletalMeshAsset());
		Copy->SetLeaderPoseComponent(Skeletal);
		Outline = Copy;
	}
	if (!Outline)
	{
		return nullptr;
	}
	Outline->SetupAttachment(Source);
	Outline->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Outline->SetGenerateOverlapEvents(false);
	Outline->SetCastShadow(false);
	Outline->SetOnlyOwnerSee(true);
	Outline->SetRenderInMainPass(false);
	Outline->SetRenderInDepthPass(false);
	Outline->SetRenderCustomDepth(true);
	Outline->SetCustomDepthStencilValue(Stencil);
	Outline->RegisterComponent();
	return Outline;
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
	if (Entry.OutlineMaterial)
	{
		const bool bStillUsed = Markers.ContainsByPredicate([&Entry](const FTerScanMarkerEntry& Other)
		{
			return &Other != &Entry && Other.OutlineMaterial == Entry.OutlineMaterial;
		});
		if (!bStillUsed)
		{
			if (IsValid(OutlineCamera))
			{
				OutlineCamera->RemoveBlendable(Entry.OutlineMaterial);
			}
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
	for (int32 Index = Markers.Num() - 1; Index >= 0; --Index)
	{
		FTerScanMarkerEntry& Entry = Markers[Index];
		Entry.Remaining -= InDeltaTime;
		if (!Entry.Target.IsValid() || !IsValid(Entry.Target->GetOwner()) || !Entry.Target->IsScanEnabled() || Entry.Remaining <= 0.0f)
		{
			DestroyOutline(Entry);
			Markers.RemoveAt(Index);
		}
		else
		{
			const FLinearColor OutlineColor =
				Entry.Target->GetOutlineColor().CopyWithNewOpacity(TerScanMarkerWidgetPrivate::OutlineOpacity);
			if (Entry.OutlineMaterial && Entry.OutlineColor != OutlineColor)
			{
				DestroyOutline(Entry);
				Entry.OutlineColor = OutlineColor;
				CreateOutline(Entry);
			}

			UpdateMarkerOpacity(Entry);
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
	}
}

void UTerScanMarkerWidget::UpdateMarkerOpacity(FTerScanMarkerEntry& Entry)
{
	const float Progress = 1.0f - Entry.Remaining / Entry.ExitBlinkDuration;
	const float Opacity = Progress < 0.0f ? 1.0f
		: UTerUIEffectLibrary::GetToggleBlink(Progress, Entry.ExitBlinkCount);
	if (Entry.Opacity != Opacity)
	{
		Entry.Opacity = Opacity;
		// Styles share a MID, but each target keeps its own exit clock and stencil visibility.
		for (UMeshComponent* Mesh : Entry.OutlineMeshes)
		{
			if (IsValid(Mesh))
			{
				Mesh->SetVisibility(Opacity > 0.0f);
			}
		}
	}
}

int32 UTerScanMarkerWidget::NativePaint(const FPaintArgs& Args, const FGeometry& Geometry,
	const FSlateRect& CullingRect, FSlateWindowElementList& DrawElements, int32 LayerId,
	const FWidgetStyle& Style, bool bParentEnabled) const
{
	const int32 Layer = Super::NativePaint(Args, Geometry, CullingRect, DrawElements, LayerId, Style, bParentEnabled) + 1;
	APlayerController* Player = GetOwningPlayer();
	const APawn* Pawn = Player ? Player->GetPawn() : nullptr;
	if (!Player || !Player->IsLocalController() || !Pawn)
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
		MarkerFont ? FName(TEXT("SystemLog")) : NAME_None);
	TArray<FVector2D> Points;
	Points.Reserve(5);
	for (const FTerScanMarkerEntry& Entry : Markers)
	{
		UTerScannableComponent* Target = Entry.Target.Get();
		if (Entry.Opacity <= 0.0f || !Target || !IsValid(Target->GetOwner()))
		{
			continue;
		}
		const FVector Location = Target->GetMarkerWorldLocation();
		const FVector Offset = Location - CameraLocation;
		FVector2D Position;
		const bool bProjected = UWidgetLayoutLibrary::ProjectWorldLocationToWidgetPosition(Player, Location, Position, true);
		const bool bInside = bProjected && FVector::DotProduct(Offset, Forward) > 0.0 &&
			Position.X >= 48.0 && Position.X <= Size.X - 48.0 && Position.Y >= 48.0 && Position.Y <= Size.Y - 48.0;
		FVector2D Direction = FVector2D::ZeroVector;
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
		Color.A *= Entry.Opacity;
		Color *= Style.GetColorAndOpacityTint();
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
		const int32 Meters = FMath::RoundToInt(FVector::Distance(Pawn->GetActorLocation(), Target->GetScanWorldLocation()) / 100.0f);
		const FString Label = FString::Printf(TEXT("%d m"), Meters);
		// Keep text inward from edge arrows so it never leaves the player viewport.
		const FVector2D TextPosition = bInside ? Position + FVector2D(-18, 9) :
			Position - Direction * 28.0 + FVector2D(-18, -8);
		UTerUIEffectLibrary::MakeSpacedText(DrawElements, Layer + 1, Geometry, TextPosition, Label, Font,
			FLinearColor(1, 1, 1, Color.A));
	}
	return Layer + 1;
}
