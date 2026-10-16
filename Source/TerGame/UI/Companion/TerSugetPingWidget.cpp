#include "UI/Companion/TerSugetPingWidget.h"
#include "UI/Companion/TerSugetCommandWheelWidget.h"

#include "Blueprint/WidgetLayoutLibrary.h"
#include "Blueprint/WidgetTree.h"
#include "Camera/TerCameraComponent.h"
#include "Companion/TerSuget.h"
#include "Components/BackgroundBlur.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "Materials/MaterialInterface.h"
#include "Player/TerPlayerController.h"
#include "Rendering/DrawElementTypes.h"
#include "UObject/ConstructorHelpers.h"

namespace
{
void GetSugetWheelLayout(const FVector2D& Size, bool bSideWheel, FVector2D& Center, float& Scale)
{
	// Move the center to the former three-o'clock label, without changing wheel size.
	// Leave the aim clear while fitting the tilted wheel and its outer fade beside it.
	Scale = bSideWheel ? static_cast<float>(FMath::Clamp(
		FMath::Min((Size.X * 0.42 - 32.0) / (2.0 * 197.0 * 1.18),
			(Size.Y - 48.0) / (2.0 * 197.0 * 1.18)), 0.1, static_cast<double>(UTerSugetCommandWheelWidget::WheelScale))) :
		UTerSugetCommandWheelWidget::WheelScale;
	Center = FVector2D(Size.X * (bSideWheel ? 0.69 : 0.5) + (bSideWheel ? 121.0f * Scale : 0.0f), Size.Y * 0.5);
}
}

UTerSugetPingWidget::UTerSugetPingWidget(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> GradientBlurMaterial(
		TEXT("/Game/Ter/UI/Materials/M_SugetWheelGradientBlur.M_SugetWheelGradientBlur"));
	CommandWheelGradientBlurMaterial = GradientBlurMaterial.Object;
}

void UTerSugetPingWidget::NativeOnInitialized()
{
	Super::NativeOnInitialized();
	UCanvasPanel* Root = WidgetTree->ConstructWidget<UCanvasPanel>();
	WidgetTree->RootWidget = Root;
	CommandWheelBlur = WidgetTree->ConstructWidget<UBackgroundBlur>();
	CommandWheelBlur->SetBlurStrength(6.0f);
	CommandWheelBlur->SetApplyAlphaToBlur(false);
	CommandWheelBlur->SetVisibility(ESlateVisibility::Collapsed);
	UCanvasPanelSlot* BlurSlot = Root->AddChildToCanvas(CommandWheelBlur);
	BlurSlot->SetAnchors(FAnchors(0, 0, 1, 1));
	BlurSlot->SetOffsets(FMargin(0));
	CommandWheel = WidgetTree->ConstructWidget<UTerSugetCommandWheelWidget>();
	Root->AddChildToCanvas(CommandWheel);
	CommandWheel->SetWheelOpen(false);
	SetVisibility(ESlateVisibility::HitTestInvisible);
}

void UTerSugetPingWidget::NativeTick(const FGeometry& MyGeometry, float InDeltaTime)
{
	Super::NativeTick(MyGeometry, InDeltaTime);
	const ATerPlayerController* Player = Cast<ATerPlayerController>(GetOwningPlayer());
	const bool bWheelOpen = Player && Player->IsSugetCommandWheelOpen();
	const bool bSideWheel = bWheelOpen && Player->GetSugetWheelPresentation() == ETerSugetWheelPresentation::CameraShift;
	UTerCameraComponent* Camera = bSideWheel ? UTerCameraComponent::FindCameraComponent(Player->GetPawn()) : nullptr;
	if (GradientBlurCamera.Get() != Camera) ClearGradientBlur();
	if (Camera && CommandWheelGradientBlurMaterial)
	{
		Camera->AddOrUpdateBlendable(CommandWheelGradientBlurMaterial.Get(), 1.0f);
		GradientBlurCamera = Camera;
	}
	if (CommandWheelBlur)
	{
		const ETerSugetWheelPresentation Presentation = Player ? Player->GetSugetWheelPresentation() : ETerSugetWheelPresentation::BlurredCenter;
		const bool bBlur = bWheelOpen && Presentation == ETerSugetWheelPresentation::BlurredCenter;
		if (bBlur)
		{
			UCanvasPanelSlot* BlurSlot = CastChecked<UCanvasPanelSlot>(CommandWheelBlur->Slot);
			BlurSlot->SetAlignment(FVector2D::ZeroVector);
			BlurSlot->SetAnchors(FAnchors(0, 0, 1, 1));
			BlurSlot->SetOffsets(FMargin(0));
			CommandWheelBlur->SetCornerRadius(FVector4(0, 0, 0, 0));
		}
		CommandWheelBlur->SetVisibility(bBlur ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
	}
	if (bWheelOpen && CommandWheel)
	{
		FVector2D Center;
		float Scale;
		GetSugetWheelLayout(MyGeometry.GetLocalSize(), bSideWheel, Center, Scale);
		const FVector2D Extent(197.0f * 1.18f * Scale, 197.0f * 1.18f * Scale);
		UCanvasPanelSlot* WheelSlot = CastChecked<UCanvasPanelSlot>(CommandWheel->Slot);
		WheelSlot->SetPosition(Center - Extent);
		WheelSlot->SetSize(Extent * 2.0);
		CommandWheel->SetWheelRenderScale(Scale);
		CommandWheel->SetCaptionBelowCenter(Player->GetSugetWheelPresentation() == ETerSugetWheelPresentation::ClearCenter);
	}
	InvalidateLayoutAndVolatility();
}

void UTerSugetPingWidget::ClearGradientBlur()
{
	if (UTerCameraComponent* Camera = GradientBlurCamera.Get())
	{
		Camera->RemoveBlendable(CommandWheelGradientBlurMaterial.Get());
	}
	GradientBlurCamera.Reset();
}

void UTerSugetPingWidget::NativeDestruct()
{
	ClearGradientBlur();
	Super::NativeDestruct();
}

int32 UTerSugetPingWidget::NativePaint(const FPaintArgs& Args, const FGeometry& Geometry,
	const FSlateRect& CullingRect, FSlateWindowElementList& DrawElements, int32 LayerId,
	const FWidgetStyle& Style, bool bParentEnabled) const
{
	const int32 Layer = Super::NativePaint(Args, Geometry, CullingRect, DrawElements, LayerId, Style, bParentEnabled) + 1;
	ATerPlayerController* Player = Cast<ATerPlayerController>(GetOwningPlayer());
	if (!Player || !Player->GetPawn()) return Layer;
	const ETerSugetWheelPresentation Presentation = Player->GetSugetWheelPresentation();
	if (Player->IsAimingSugetPing() && (!Player->IsSugetCommandWheelOpen() || Presentation != ETerSugetWheelPresentation::BlurredCenter))
	{
		FHitResult Hit;
		const bool bHit = Player->GetSugetPingAimHit(Hit);
		const FLinearColor Color = (bHit
			? FLinearColor::White : FLinearColor(0.5f, 0.5f, 0.5f)) * Style.GetColorAndOpacityTint();
		FVector2D AimPosition = Geometry.GetLocalSize() * 0.5;
		const bool bProjectAim = Player->IsSugetCommandWheelOpen() && Presentation == ETerSugetWheelPresentation::CameraShift;
		const bool bAimVisible = !bProjectAim || (bHit && UWidgetLayoutLibrary::ProjectWorldLocationToWidgetPosition(
			Player, Hit.ImpactPoint, AimPosition, true));
		if (bAimVisible)
		{
			for (const FVector2D& Direction : {FVector2D(1, 0), FVector2D(-1, 0), FVector2D(0, 1), FVector2D(0, -1)})
			{
				FSlateDrawElement::MakeLines(DrawElements, Layer + 3, Geometry.ToPaintGeometry(),
					{AimPosition + Direction * 5.0, AimPosition + Direction * 13.0}, ESlateDrawEffect::None, Color, true, 2.0f);
			}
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
	return Layer + 3;
}
