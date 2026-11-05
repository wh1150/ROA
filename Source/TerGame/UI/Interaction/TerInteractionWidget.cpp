#include "UI/Interaction/TerInteractionWidget.h"

#include "UI/Viewmodel/TerInteractionViewModel.h"
#include "UI/Foundation/TerUIEffectLibrary.h"
#include "UI/Foundation/TerHUDAnimationLibrary.h"
#include "Blueprint/WidgetLayoutLibrary.h"
#include "Components/DynamicEntryBox.h"
#include "Components/MeshComponent.h"
#include "MVVMSubsystem.h"
#include "View/MVVMView.h"
#include "GameFramework/PlayerController.h"

void UTerInteractionWidget::NativeConstruct()
{
	Super::NativeConstruct();
	ViewModel = NewObject<UTerInteractionViewModel>(this);
	ViewModel->AddFieldValueChangedDelegate(UTerInteractionViewModel::FFieldNotificationClassDescriptor::Targets,
		INotifyFieldValueChanged::FFieldValueChangedDelegate::CreateUObject(this, &ThisClass::SynchronizeTargets));
	ViewModel->StartListening(GetOwningPlayer());
	ViewModel->AddFieldValueChangedDelegate(
		UTerInteractionViewModel::FFieldNotificationClassDescriptor::bPresentationSuppressed,
		INotifyFieldValueChanged::FFieldValueChangedDelegate::CreateUObject(this, &ThisClass::UpdatePresentationVisibility));
	UpdatePresentationVisibility(nullptr, {});
}

void UTerInteractionWidget::UpdatePresentationVisibility(UObject* Object, UE::FieldNotification::FFieldId Field)
{
	// 숨김 중에는 자식의 투영·그리기도 멈춘다. 해제 시 기존 엔트리를 그대로 사용한다.
	SetVisibility(ViewModel && ViewModel->bPresentationSuppressed
		? ESlateVisibility::Collapsed : ESlateVisibility::HitTestInvisible);
}

void UTerInteractionWidget::NativeDestruct()
{
	if (ViewModel)
	{
		ViewModel->RemoveAllFieldValueChangedDelegates(this);
		ViewModel->StopListening();
	}
	if (TargetEntries) TargetEntries->Reset();
	ViewModel = nullptr;
	Super::NativeDestruct();
}

void UTerInteractionWidget::SynchronizeTargets(UObject* Object, UE::FieldNotification::FFieldId Field)
{
	if (!TargetEntries || !ViewModel) return;
	for (UTerInteractionTargetViewModel* Model : ViewModel->Targets)
	{
		UTerInteractionTargetWidget* Entry = nullptr;
		for (UUserWidget* Existing : TargetEntries->GetAllEntries())
		{
			auto* Candidate = Cast<UTerInteractionTargetWidget>(Existing);
			if (Candidate && Candidate->GetTargetActor() == Model->Target.Get()) { Entry = Candidate; break; }
		}
		if (!Entry) Entry = TargetEntries->CreateEntry<UTerInteractionTargetWidget>();
		if (Entry) Entry->SetSourceModel(Model);
	}
}

void UTerInteractionWidget::NativeTick(const FGeometry& Geometry, float DeltaTime)
{
	Super::NativeTick(Geometry, DeltaTime);
	if (!TargetEntries) return;
	// Removal waits for each child to finish blinking, including when its target has been destroyed.
	TArray<UUserWidget*, TInlineAllocator<8>> Finished;
	for (UUserWidget* Entry : TargetEntries->GetAllEntries())
	{
		if (auto* Target = Cast<UTerInteractionTargetWidget>(Entry); Target && Target->HasFinishedExit())
		{
			Finished.Add(Entry);
		}
	}
	for (UUserWidget* Entry : Finished) TargetEntries->RemoveEntry(Entry);
}

void UTerInteractionTargetWidget::SetSourceModel(UTerInteractionTargetViewModel* Model)
{
	if (ViewModel == Model) return;
	if (ViewModel) ViewModel->RemoveAllFieldValueChangedDelegates(this);
	ViewModel = Model;
	Elapsed = LeaderElapsed = 0.0f;
	ExitElapsed = -1.0f;
	bExitFinished = false;
	CornerAlpha = 0.0f;
	PromptAlpha = -1.0f;
	LastBounds = FBox2D(ForceInit);
	if (Model)
	{
		const auto Changed = INotifyFieldValueChanged::FFieldValueChangedDelegate::CreateUObject(
			this, &ThisClass::HandleModelChanged);
		Model->AddFieldValueChangedDelegate(UTerInteractionTargetViewModel::FFieldNotificationClassDescriptor::bNearby, Changed);
		Model->AddFieldValueChangedDelegate(UTerInteractionTargetViewModel::FFieldNotificationClassDescriptor::bCanInteract, Changed);
		Model->AddFieldValueChangedDelegate(UTerInteractionTargetViewModel::FFieldNotificationClassDescriptor::bSelected, Changed);
	}
	if (UMVVMView* View = InteractionHint ? UMVVMSubsystem::GetViewFromUserWidget(InteractionHint) : nullptr)
	{
		TScriptInterface<INotifyFieldValueChanged> Source;
		Source.SetObject(Model);
		Source.SetInterface(Model);
		View->SetViewModel(TEXT("InteractionTargetViewModel"), Source);
	}
	ApplyPromptFrame(FVector2D::ZeroVector, 0.0f);
}

AActor* UTerInteractionTargetWidget::GetTargetActor() const
{
	return ViewModel ? ViewModel->Target.Get() : nullptr;
}

void UTerInteractionTargetWidget::HandleModelChanged(UObject* Object, UE::FieldNotification::FFieldId Field)
{
	if (!ViewModel->bNearby && ExitElapsed < 0.0f) ExitElapsed = 0.0f;
	if (!ViewModel->bCanInteract || !ViewModel->bSelected) LeaderElapsed = 0.0f;
}

void UTerInteractionTargetWidget::NativeDestruct()
{
	if (ViewModel) ViewModel->RemoveAllFieldValueChangedDelegates(this);
	ViewModel = nullptr;
	Super::NativeDestruct();
}

bool UTerInteractionTargetWidget::ProjectBounds(const FGeometry& Geometry, FBox2D& Bounds) const
{
	AActor* Target = GetTargetActor();
	APlayerController* Player = GetOwningPlayer();
	if (!IsValid(Target) || !Player) return false;
	FBox WorldBounds(ForceInit);
	TInlineComponentArray<UMeshComponent*> Meshes(Target);
	for (const UMeshComponent* Mesh : Meshes)
	{
		if (Mesh->IsVisible()) WorldBounds += Mesh->Bounds.GetBox();
	}
	if (!WorldBounds.IsValid) WorldBounds = Target->GetComponentsBoundingBox(true);
	if (!WorldBounds.IsValid) return false;
	const FGeometry Viewport = UWidgetLayoutLibrary::GetViewportWidgetGeometry(this);
	Bounds = FBox2D(ForceInit);
	for (int32 Corner = 0; Corner < 8; ++Corner)
	{
		const FVector Point((Corner & 1) ? WorldBounds.Max.X : WorldBounds.Min.X,
			(Corner & 2) ? WorldBounds.Max.Y : WorldBounds.Min.Y,
			(Corner & 4) ? WorldBounds.Max.Z : WorldBounds.Min.Z);
		FVector2D Screen;
		if (!UWidgetLayoutLibrary::ProjectWorldLocationToWidgetPosition(Player, Point, Screen, true)) return false;
		Bounds += Geometry.AbsoluteToLocal(Viewport.LocalToAbsolute(Screen));
	}
	return true;
}

void UTerInteractionTargetWidget::NativeTick(const FGeometry& Geometry, float DeltaTime)
{
	DeltaTime = UTerHUDAnimationLibrary::GetHUDDeltaSeconds(this);
	Super::NativeTick(Geometry, DeltaTime);
	if (!ViewModel || bExitFinished) return;
	if ((!ViewModel->bNearby || !ViewModel->Target.IsValid()) && ExitElapsed < 0.0f) ExitElapsed = 0.0f;
	if (ExitElapsed < 0.0f) Elapsed += DeltaTime;
	float ExitAlpha = 1.0f;
	if (ExitElapsed >= 0.0f)
	{
		ExitElapsed += DeltaTime;
		bExitFinished = ExitBlinkDuration <= 0.0f || ExitElapsed >= ExitBlinkDuration;
		ExitAlpha = bExitFinished ? 0.0f : UTerUIEffectLibrary::GetToggleBlink(ExitElapsed / ExitBlinkDuration, BlinkCount);
	}
	const float BlinkTime = FMath::Max(0.0f, AppearBlinkDuration);
	CornerAlpha = Elapsed < BlinkTime
		? UTerUIEffectLibrary::GetToggleBlink(Elapsed / BlinkTime, BlinkCount) : 1.0f;
	CornerAlpha *= ExitAlpha;
	FBox2D Projected(ForceInit);
	const bool bProjected = ProjectBounds(Geometry, Projected);
	if (bProjected)
	{
		const float Shrink = UTerUIEffectLibrary::EvaluateTimedProgress(ShrinkCurve,
			Elapsed - BlinkTime, ShrinkDuration);
		const FVector2D Extent = (Projected.GetExtent() * FMath::Max(0.01f, BoxScale) + BoxPadding)
			* FMath::Lerp(StartScale, 1.0f, Shrink);
		LastBounds = FBox2D(Projected.GetCenter() - Extent, Projected.GetCenter() + Extent);
	}
	const float ReadyTime = BlinkTime + FMath::Max(0.0f, ShrinkDuration);
	const bool bShowPrompt = ViewModel->bCanInteract && ViewModel->bSelected;
	if (ExitElapsed < 0.0f && Elapsed >= ReadyTime && bShowPrompt) LeaderElapsed += DeltaTime;
	LeaderProgress = bShowPrompt
		? UTerUIEffectLibrary::EvaluateTimedProgress(nullptr, LeaderElapsed, LeaderDuration) : 0.0f;
	// BP owns the prompt's desired size and layout; only calculated screen placement is supplied.
	const UWidget* PromptPanel = GetWidgetFromName(TEXT("PromptPanel"));
	const FVector2D PromptSize = PromptPanel ? PromptPanel->GetDesiredSize() : FVector2D(200, 32);
	FVector2D Position = PromptPosition;
	if (LastBounds.bIsValid)
	{
		const FVector2D ViewSize = Geometry.GetLocalSize();
		const bool bRight = LastBounds.Max.X + FMath::Abs(PromptOffset.X) + PromptSize.X <= ViewSize.X - ScreenPadding;
		const float X = bRight ? LastBounds.Max.X + FMath::Abs(PromptOffset.X)
			: LastBounds.Min.X - FMath::Abs(PromptOffset.X) - PromptSize.X;
		Position = FVector2D(FMath::Clamp(X, ScreenPadding, FMath::Max(ScreenPadding, ViewSize.X - PromptSize.X - ScreenPadding)),
			FMath::Clamp(LastBounds.GetCenter().Y + PromptOffset.Y, ScreenPadding,
				FMath::Max(ScreenPadding, ViewSize.Y - PromptSize.Y - ScreenPadding)));
		LeaderEnd = Position + FVector2D(bRight ? 0.0f : PromptSize.X, PromptSize.Y * 0.5f);
	}
	const float Opacity = LeaderProgress >= 1.0f && (bProjected || (ExitElapsed >= 0.0f && LastBounds.bIsValid))
		? ExitAlpha : 0.0f;
	if (Position != PromptPosition || Opacity != PromptAlpha)
	{
		PromptPosition = Position;
		PromptAlpha = Opacity;
		ApplyPromptFrame(Position, Opacity);
	}
	if (!bProjected && ExitElapsed < 0.0f) CornerAlpha = 0.0f;
}

int32 UTerInteractionTargetWidget::NativePaint(const FPaintArgs& Args, const FGeometry& Geometry,
	const FSlateRect& Culling, FSlateWindowElementList& Elements, int32 Layer,
	const FWidgetStyle& Style, bool bEnabled) const
{
	Layer = Super::NativePaint(Args, Geometry, Culling, Elements, Layer, Style, bEnabled);
	if (!LastBounds.bIsValid || CornerAlpha <= 0.0f) return Layer;
	FLinearColor Tint = (ViewModel && ViewModel->bSelected ? SelectedColor : Color) * Style.GetColorAndOpacityTint();
	Tint.A *= CornerAlpha;
	for (int32 Corner = 0; Corner < 4; ++Corner)
	{
		UTerUIEffectLibrary::MakeCornerStroke(Elements, Layer + 1, Geometry, LastBounds.Min, LastBounds.Max,
			Corner, CornerLength, 1.0f, 0.0f, Tint, CornerThickness, StrokePoints);
	}
	if (LeaderProgress > 0.0f)
	{
		const bool bRight = LeaderEnd.X > LastBounds.GetCenter().X;
		const FVector2D Start(bRight ? LastBounds.Max.X : LastBounds.Min.X, LastBounds.GetCenter().Y);
		UTerUIEffectLibrary::BuildLeaderLine(Start, FVector2D((Start.X + LeaderEnd.X) * 0.5f, LeaderEnd.Y),
			LeaderEnd, LeaderProgress, StrokePoints);
		UTerUIEffectLibrary::MakeStroke(Elements, Layer + 1, Geometry, StrokePoints, Tint, LeaderThickness);
	}
	return Layer + 1;
}
