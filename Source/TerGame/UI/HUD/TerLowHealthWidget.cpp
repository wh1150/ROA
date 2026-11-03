#include "UI/HUD/TerLowHealthWidget.h"

#include "Blueprint/WidgetTree.h"
#include "Camera/Modifier/TerCameraModifier_LowHealth.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/Image.h"
#include "Components/PanelWidget.h"
#include "Components/RetainerBox.h"
#include "Components/TextBlock.h"
#include "GameFramework/PlayerController.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "MVVMSubsystem.h"
#include "View/MVVMView.h"
#include "Player/TerPlayerState.h"
#include "Player/TerPlayerTags.h"
#include "Player/TerPlayerUIMessages.h"
#include "UI/Foundation/TerHUDAnimationLibrary.h"
#include "UI/Foundation/TerHUDSurfaceWidget.h"
#include "UI/Foundation/TerUIEffectLibrary.h"
#include "UI/ViewModel/TerPlayerHealthViewModel.h"

UTerLowHealthWidget::UTerLowHealthWidget(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	bUseWorldTime = true;
}

void UTerLowHealthWidget::NativeConstruct()
{
	Super::NativeConstruct();
	ResetEffect();
	// 재사용 인스턴스는 숨긴 상태에서만 BP 기본값을 복원해 캐싱한다.
	ResetPresentation(true);
	CachePresentation();
	APlayerController* Player = GetOwningPlayer();
	// BP의 Create Instance ViewModel을 재사용한다. 표시 바인딩이 먼저 초기 스냅샷을 받는다.
	if (UMVVMView* View = UMVVMSubsystem::GetViewFromUserWidget(this))
	{
		HealthViewModel = Cast<UTerPlayerHealthViewModel>(
			View->GetViewModel(TEXT("TerPlayerHealthViewModel")).GetObject());
		if (HealthViewModel)
		{
			HealthViewModel->StartListening(Player);
		}
	}
	if (Player && UGameplayMessageSubsystem::HasInstance(Player))
	{
		HealthListener = UGameplayMessageSubsystem::Get(Player).RegisterListener(
			TerPlayerTags::UI_Health_Changed, this, &ThisClass::HandleHealth);
		Player->OnPossessedPawnChanged.AddUniqueDynamic(this, &ThisClass::HandlePawnChanged);
		RequestHealth();
	}
}

void UTerLowHealthWidget::SetHealthGaugePercent(float Percent)
{
	if (!HealthRadialMaterial && HealthRadialImage)
	{
		HealthRadialMaterial = HealthRadialImage->GetDynamicMaterial();
	}
	if (HealthRadialMaterial)
	{
		HealthRadialMaterial->SetScalarParameterValue(TEXT("Percent"), FMath::Clamp(Percent, 0.0f, 1.0f));
	}
}

void UTerLowHealthWidget::CachePresentation()
{
	AnimatedMaterials.Reset();
	PresentationStates.Reset();
	if (UImage* Image = Cast<UImage>(GetWidgetFromName(TEXT("AmbientImage"))))
	{
		AmbientMaterial = Image->GetDynamicMaterial();
		if (AmbientMaterial)
		{
			AmbientWarningColor = AmbientMaterial->K2_GetVectorParameterValue(TEXT("WarningColor"));
			AmbientShownColor = AmbientWarningColor;
		}
	}
	if (UPanelWidget* Root = WidgetTree ? Cast<UPanelWidget>(WidgetTree->RootWidget) : nullptr)
	{
		for (int32 Index = 0; Index < Root->GetChildrenCount(); ++Index)
		{
			UWidget* Widget = Root->GetChildAt(Index);
			FPresentationState& State = PresentationStates.AddDefaulted_GetRef();
			State.Widget = Widget;
			State.BaseOpacity = Widget->GetRenderOpacity();
			State.bAmbient = Widget->GetFName() == TEXT("AmbientImage");
		}
	}
	// BP가 공용 Surface에 내용을 탑재한다. C++은 이미 배치된 Retainer의 시간만 구동한다.
	if (UTerHUDSurfaceWidget* Surface = GetTypedOuter<UTerHUDSurfaceWidget>())
	{
		Surface->ApplyEffectSettings();
		NoiseRetainer = Cast<URetainerBox>(Surface->GetWidgetFromName(TEXT("HUDRetainer")));
		SetNoiseRendering(false);
	}
	ErrorIcons.Reset();
	ErrorIconOpacities.Reset();
	for (const FName Name : {FName(TEXT("UpperRightErrorImage")), FName(TEXT("LowerLeftErrorImage"))})
	{
		if (UWidget* Icon = GetWidgetFromName(Name))
		{
			ErrorIcons.Add(Icon);
			ErrorIconOpacities.Add(Icon->GetRenderOpacity());
		}
	}
	LeftDialMaterial = LeftTelemetryImage ? LeftTelemetryImage->GetDynamicMaterial() : nullptr;
	RightDialMaterial = RightTelemetryImage ? RightTelemetryImage->GetDynamicMaterial() : nullptr;
	for (UMaterialInstanceDynamic* Material : {LeftDialMaterial.Get(), RightDialMaterial.Get()})
	{
		if (Material)
		{
			AnimatedMaterials.AddUnique(Material);
		}
	}
	for (UUserWidget* Band : {TopDangerBand.Get(), BottomDangerBand.Get()})
	{
		if (UImage* Image = Band ? Cast<UImage>(Band->GetWidgetFromName(TEXT("BandImage"))) : nullptr)
		{
			if (UMaterialInstanceDynamic* Material = Image->GetDynamicMaterial())
			{
				AnimatedMaterials.AddUnique(Material);
			}
		}
	}
}

void UTerLowHealthWidget::NativeDestruct()
{
	HealthListener.Unregister();
	if (HealthViewModel)
	{
		HealthViewModel->StopListening();
		HealthViewModel = nullptr;
	}
	HealthRadialMaterial = nullptr;
	if (APlayerController* Player = GetOwningPlayer())
	{
		Player->OnPossessedPawnChanged.RemoveDynamic(this, &ThisClass::HandlePawnChanged);
	}
	ResetEffect();
	AmbientMaterial = nullptr;
	AnimatedMaterials.Reset();
	NoiseMaterial = nullptr;
	LeftDialMaterial = nullptr;
	RightDialMaterial = nullptr;
	NoiseRetainer = nullptr;
	ErrorIcons.Reset();
	ErrorIconOpacities.Reset();
	ErrorBlinkStartTimes.Reset();
	MaterialStartTimes.Reset();
	PresentationStates.Reset();
	Super::NativeDestruct();
}

void UTerLowHealthWidget::RequestHealth()
{
	if (APlayerController* Player = GetOwningPlayer(); Player && UGameplayMessageSubsystem::HasInstance(Player))
	{
		FTerPlayerUIHealthRequest Request;
		Request.PlayerController = Player;
		UGameplayMessageSubsystem::Get(Player).BroadcastMessage(TerPlayerTags::UI_Health_Request, Request);
	}
}

void UTerLowHealthWidget::HandlePawnChanged(APawn* OldPawn, APawn* NewPawn)
{
	ResetEffect();
	RequestHealth();
}

void UTerLowHealthWidget::HandleHealth(FGameplayTag Channel, const FTerPlayerUIHealthMessage& Message)
{
	const APlayerController* Player = GetOwningPlayer();
	if (!Player || !Message.PlayerState || Player->PlayerState != Message.PlayerState
		|| !FMath::IsFinite(Message.HP) || !FMath::IsFinite(Message.MaxHP) || Message.MaxHP <= 0.0f)
	{
		return;
	}
	// 0 HP는 사망 연출에 넘긴다. 스냅샷이 오기 전에는 경고를 시작하지 않는다.
	if (Message.HP <= 0.0f)
	{
		ResetEffect();
	}
	else
	{
		SetHealthRatio(FMath::Clamp(Message.HP / Message.MaxHP, 0.0f, 1.0f));
	}
}

void UTerLowHealthWidget::SetHealthRatio(float Ratio)
{
	const FVector2D Next(
		FMath::Clamp(1.0f - Ratio / FMath::Max(WarningThreshold, 0.001f), 0.0f, 1.0f)
			* FMath::Clamp(MaximumWarningOpacity, 0.0f, 1.0f),
		FMath::Clamp(1.0f - Ratio / FMath::Max(DesaturationThreshold, 0.001f), 0.0f, 1.0f)
			* FMath::Clamp(MaximumDesaturation, 0.0f, 1.0f));
	if (Next.X <= 0.0f && bWarningActive && CurrentStrength.X > 0.0f)
	{
		if (!bDismissing)
		{
			// 앰비언트는 페이드 아웃, 나머지 묶음은 등장 역순으로 점멸 소멸한다.
			StartStrength = CurrentStrength;
			TargetStrength = FVector2D(CurrentStrength.X, Next.Y);
			BlendElapsed = 0.0f;
			BeginDismissal();
		}
		return;
	}
	if (bDismissing)
	{
		bDismissing = false;
		DismissElapsed = 0.0f;
		ResetPresentation(true);
		SetAmbientColor(AmbientWarningColor);
		SetRenderOpacity(CurrentStrength.X);
	}
	if (Next.Equals(TargetStrength))
	{
		return;
	}
	if (Next.X > 0.0f && !bWarningActive)
	{
		bWarningActive = true;
		EffectTime = 0.0f;
		SetNoiseRendering(true);
		BeginAppearance();
		RevealWarningText();
	}
	StartStrength = CurrentStrength;
	TargetStrength = Next;
	BlendElapsed = 0.0f;
	if (!CurrentStrength.IsNearlyZero() || !TargetStrength.IsNearlyZero())
	{
		SetVisibility(ESlateVisibility::HitTestInvisible);
	}
}

void UTerLowHealthWidget::SetNoiseRendering(bool bEnabled)
{
	if (!NoiseRetainer)
	{
		return;
	}
	UMaterialInstanceDynamic* CurrentMaterial = NoiseRetainer->GetEffectMaterial();
	if (NoiseMaterial != CurrentMaterial)
	{
		// Surface 재설정으로 교체된 MID는 시간 갱신 목록에서도 교체한다.
		AnimatedMaterials.Remove(NoiseMaterial);
		NoiseMaterial = CurrentMaterial;
	}
	if (NoiseMaterial)
	{
		AnimatedMaterials.AddUnique(NoiseMaterial);
	}
	NoiseRetainer->SetRetainRendering(bEnabled && NoiseMaterial != nullptr);
	if (bEnabled)
	{
		NoiseRetainer->RequestRender();
	}
}

void UTerLowHealthWidget::RevealWarningText()
{
	if (!WidgetTree)
	{
		return;
	}
	int32 Index = 0;
	// 경고 진입 때만 중첩 밴드를 포함한 BP 텍스트를 수집한다. 완료 후 공용 재생기가 갱신을 멈춘다.
	WidgetTree->ForEachWidgetAndDescendants([this, &Index](UWidget* Widget)
	{
		// 실시간 HP 숫자는 MVVM이 소유한다. 복호화의 이전 최종값으로 덮어쓰지 않는다.
		if (Widget->GetFName() == TEXT("HealthValueText"))
		{
			return;
		}
		if (UTextBlock* Text = Cast<UTextBlock>(Widget); Text && !Text->GetText().IsEmpty())
		{
			UTerUIEffectLibrary::RevealWidgetText(this, Text, TextReveal,
				GetAnimationStartTime(Text) + Index++ * TextRevealInterval);
		}
	});
}

void UTerLowHealthWidget::BeginAppearance()
{
	TArray<int32, TInlineAllocator<16>> Order;
	for (int32 Index = 0; Index < PresentationStates.Num(); ++Index)
	{
		if (!PresentationStates[Index].bAmbient)
		{
			Order.Add(Index);
		}
	}
	for (int32 Index = Order.Num() - 1; Index > 0; --Index)
	{
		Order.Swap(Index, FMath::RandRange(0, Index));
	}
	// 순서만 섞고 시작점은 고르게 분산해, 무작위 지연이 우연히 한꺼번에 몰리지 않게 한다.
	for (int32 Rank = 0; Rank < Order.Num(); ++Rank)
	{
		FPresentationState& State = PresentationStates[Order[Rank]];
		State.AppearDelay = FMath::Max(AppearMaxDelay, 0.0f) * Rank / FMath::Max(1, Order.Num() - 1);
	}
	for (FPresentationState& State : PresentationStates)
	{
		if (State.bAmbient)
		{
			State.AppearDelay = 0.0f;
		}
		State.bComplete = false;
		if (UWidget* Widget = State.Widget.Get())
		{
			Widget->SetRenderOpacity(0.0f);
		}
	}
	// 종속 연출의 시작 시각은 진입 때 한 번만 구한다. Tick/Paint에서 부모를 반복 탐색하지 않는다.
	MaterialStartTimes.Reset();
	for (UMaterialInstanceDynamic* Material : AnimatedMaterials)
	{
		Material->SetScalarParameterValue(TEXT("EffectTime"), 0.0f);
		MaterialStartTimes.Add(Material == NoiseMaterial ? 0.0f
			: GetAnimationStartTime(Material->GetTypedOuter<UWidget>()));
	}
	ErrorBlinkStartTimes.Reset();
	for (UWidget* Icon : ErrorIcons)
	{
		ErrorBlinkStartTimes.Add(GetAnimationStartTime(Icon));
	}
	EllyAnimationStartTime = GetAnimationStartTime(EllyIconFrame);
	DialAnimationStartTime = FMath::Max(GetAnimationStartTime(LeftTelemetryImage),
		GetAnimationStartTime(RightTelemetryImage));
	bAppearancePlaying = !PresentationStates.IsEmpty();
}

float UTerLowHealthWidget::GetAnimationStartTime(const UWidget* Widget) const
{
	for (const UWidget* CurrentWidget = Widget; CurrentWidget && CurrentWidget != this;)
	{
		for (const FPresentationState& State : PresentationStates)
		{
			if (State.Widget.Get() == CurrentWidget)
			{
				return State.AppearDelay + (State.bAmbient ? FMath::Max(AmbientFadeInDuration, 0.0f)
					: FMath::Max(AppearBlinkDuration, 0.0f));
			}
		}
		const UPanelWidget* Parent = CurrentWidget->GetParent();
		CurrentWidget = Parent ? static_cast<const UWidget*>(Parent)
			: CurrentWidget->GetTypedOuter<UUserWidget>();
	}
	return 0.0f;
}

void UTerLowHealthWidget::UpdateAppearance()
{
	if (!bAppearancePlaying)
	{
		return;
	}
	bAppearancePlaying = false;
	for (FPresentationState& State : PresentationStates)
	{
		UWidget* Widget = State.Widget.Get();
		if (State.bComplete || !Widget)
		{
			continue;
		}
		const float Age = EffectTime - State.AppearDelay;
		const float Duration = FMath::Max(State.bAmbient ? AmbientFadeInDuration : AppearBlinkDuration, 0.0f);
		State.bComplete = Age >= Duration
			|| FMath::IsNearlyEqual(Age, Duration, UE_KINDA_SMALL_NUMBER);
		const float Alpha = State.bComplete ? 1.0f : State.bAmbient
			? UTerUIEffectLibrary::EvaluateTimedProgress(nullptr, Age, Duration)
			: UTerUIEffectLibrary::GetTextAppearAlpha(Age, Duration, AppearBlinkInterval);
		const float Opacity = State.BaseOpacity * Alpha;
		if (!FMath::IsNearlyEqual(Widget->GetRenderOpacity(), Opacity))
		{
			Widget->SetRenderOpacity(Opacity);
		}
		bAppearancePlaying |= !State.bComplete;
	}
}

void UTerLowHealthWidget::ResetPresentation(bool bRestoreOpacity)
{
	bAppearancePlaying = false;
	for (FPresentationState& State : PresentationStates)
	{
		State.bComplete = true;
		if (UWidget* Widget = State.Widget.Get())
		{
			const float Opacity = bRestoreOpacity ? State.BaseOpacity : 0.0f;
			if (Widget->GetRenderOpacity() != Opacity)
			{
				Widget->SetRenderOpacity(Opacity);
			}
		}
	}
}

void UTerLowHealthWidget::BeginDismissal()
{
	bDismissing = true;
	bAppearancePlaying = false;
	DismissElapsed = 0.0f;
	AmbientDismissStartColor = AmbientShownColor;
	TArray<int32, TInlineAllocator<16>> Order;
	for (int32 Index = 0; Index < PresentationStates.Num(); ++Index)
	{
		if (!PresentationStates[Index].bAmbient && PresentationStates[Index].Widget.IsValid())
		{
			Order.Add(Index);
		}
	}
	// 등장 역순은 유지하되 소멸 간격은 별도 설정으로 고르게 분산한다.
	Order.Sort([this](int32 A, int32 B)
	{
		return PresentationStates[A].AppearDelay == PresentationStates[B].AppearDelay
			? A > B : PresentationStates[A].AppearDelay > PresentationStates[B].AppearDelay;
	});
	for (int32 Rank = 0; Rank < Order.Num(); ++Rank)
	{
		PresentationStates[Order[Rank]].DismissDelay = FMath::Max(DismissStaggerDuration, 0.0f)
			* Rank / FMath::Max(Order.Num() - 1, 1);
	}
	float LastBlinkEnd = 0.0f;
	for (FPresentationState& State : PresentationStates)
	{
		State.DismissOpacity = State.Widget.IsValid() ? State.Widget->GetRenderOpacity() : 0.0f;
		State.bComplete = false;
		if (!State.bAmbient && State.Widget.IsValid())
		{
			LastBlinkEnd = FMath::Max(LastBlinkEnd,
				State.DismissDelay + FMath::Max(DismissBlinkDuration, 0.0f));
		}
	}
	// 모든 요소의 소멸과 색상 전환이 끝난 뒤 앰비언트 페이드를 시작한다.
	for (FPresentationState& State : PresentationStates)
	{
		if (State.bAmbient)
		{
			State.DismissDelay = FMath::Max(LastBlinkEnd, FMath::Max(AmbientRecoveryColorDuration, 0.0f));
		}
	}
}

void UTerLowHealthWidget::UpdateDismissal(float DeltaTime)
{
	DismissElapsed += DeltaTime;
	const float ColorDuration = FMath::Max(AmbientRecoveryColorDuration, 0.0f);
	const float ColorProgress = UTerUIEffectLibrary::EvaluateTimedProgress(
		AmbientRecoveryColorCurve, DismissElapsed, ColorDuration);
	FLinearColor RecoveryColor = AmbientRecoveryColor;
	RecoveryColor.A = AmbientWarningColor.A;
	SetAmbientColor(FMath::Lerp(AmbientDismissStartColor, RecoveryColor, ColorProgress));
	bool bFinished = true;
	for (FPresentationState& State : PresentationStates)
	{
		UWidget* Widget = State.Widget.Get();
		if (State.bComplete || !Widget)
		{
			continue;
		}
		const float Age = DismissElapsed - State.DismissDelay;
		const float Duration = FMath::Max(State.bAmbient ? AmbientFadeOutDuration : DismissBlinkDuration, 0.0f);
		State.bComplete = Age >= Duration
			|| FMath::IsNearlyEqual(Age, Duration, UE_KINDA_SMALL_NUMBER);
		float Alpha = 1.0f;
		if (State.bComplete)
		{
			Alpha = 0.0f;
		}
		else if (Age >= 0.0f)
		{
			if (State.bAmbient)
			{
				Alpha = 1.0f - UTerUIEffectLibrary::EvaluateTimedProgress(nullptr, Age, Duration);
			}
			else
			{
				Alpha = UTerUIEffectLibrary::GetToggleBlink(Age / Duration, DismissBlinkCount);
			}
		}
		const float Opacity = State.DismissOpacity * Alpha;
		if (!FMath::IsNearlyEqual(Widget->GetRenderOpacity(), Opacity))
		{
			Widget->SetRenderOpacity(Opacity);
		}
		bFinished &= State.bComplete;
	}
	if (bFinished && DismissElapsed >= FMath::Max(DismissBlinkDuration,
		ColorDuration + FMath::Max(AmbientFadeOutDuration, 0.0f)))
	{
		ResetEffect();
	}
}

void UTerLowHealthWidget::SetAmbientColor(const FLinearColor& Color)
{
	if (AmbientMaterial && !AmbientShownColor.Equals(Color))
	{
		AmbientMaterial->SetVectorParameterValue(TEXT("WarningColor"), Color);
		AmbientShownColor = Color;
	}
}

int32 UTerLowHealthWidget::NativePaint(const FPaintArgs& Args, const FGeometry& Geometry,
	const FSlateRect& CullingRect, FSlateWindowElementList& DrawElements, int32 LayerId,
	const FWidgetStyle& Style, bool bParentEnabled) const
{
	const int32 LastLayer = Super::NativePaint(
		Args, Geometry, CullingRect, DrawElements, LayerId, Style, bParentEnabled);
	if (!bWarningActive || !EllyIconFrame || CurrentStrength.X <= 0.0f
		|| (EllyCornerThickness <= 0.0f && EllyLeaderThickness <= 0.0f))
	{
		return LastLayer;
	}
	const FGeometry& FrameGeometry = EllyIconFrame->GetCachedGeometry();
	if (FrameGeometry.GetLocalSize().IsNearlyZero())
	{
		return LastLayer;
	}
	const FVector2D Min = Geometry.AbsoluteToLocal(FrameGeometry.LocalToAbsolute(FVector2D::ZeroVector));
	const FVector2D Max = Geometry.AbsoluteToLocal(FrameGeometry.LocalToAbsolute(FrameGeometry.GetLocalSize()));
	const FBox2D Bounds(Min, Max);
	FLinearColor Color = EllyCornerColor * Style.GetColorAndOpacityTint();
	// 부모 BP의 불투명도도 공용 그리기에 반영한다. BP 계층·슬롯은 변경하지 않는다.
	for (const UWidget* Parent = EllyIconFrame; Parent && Parent != this; Parent = Parent->GetParent())
	{
		Color.A *= Parent->GetRenderOpacity();
	}
	if (EllyCornerThickness > 0.0f)
	{
		UTerUIEffectLibrary::MakeCornerScan(DrawElements, LastLayer + 1, Geometry, Bounds, Bounds,
			EllyCornerScan, EffectTime < EllyAnimationStartTime
				? UTerUIEffectLibrary::GetCornerScanAppearDuration(EllyCornerScan)
				: EffectTime - EllyAnimationStartTime,
			Color, EllyCornerThickness, CornerPoints);
	}
	if (EllyWarningIcon && EllyLeaderThickness > 0.0f)
	{
		const FGeometry& IconGeometry = EllyWarningIcon->GetCachedGeometry();
		if (!IconGeometry.GetLocalSize().IsNearlyZero())
		{
			const FVector2D End = Geometry.AbsoluteToLocal(IconGeometry.LocalToAbsolute(
				FVector2D(0.0f, IconGeometry.GetLocalSize().Y * 0.5f)));
			const FVector2D LeaderStart(Bounds.Max.X, Bounds.GetCenter().Y);
			const float Scale = FMath::Max(Geometry.GetAccumulatedLayoutTransform().GetScale(), 0.001f);
			const FVector2D Bend(End.X - FMath::Min(EllyLeaderElbowLength / Scale,
				FMath::Max(0.0, End.X - LeaderStart.X)), End.Y);
			// 박스와 아이콘의 실제 BP Geometry를 연결한다. 선만 계산하고 레이아웃은 바꾸지 않는다.
			UTerUIEffectLibrary::BuildLeaderLine(LeaderStart, Bend, End, 1.0f, LeaderPoints);
			UTerUIEffectLibrary::MakeStroke(DrawElements, LastLayer + 1, Geometry,
				LeaderPoints, Color, EllyLeaderThickness);
			const float HalfCap = EllyLeaderCapLength * 0.5f / Scale;
			LeaderPoints.Reset();
			LeaderPoints.Add(End - FVector2D(0.0f, HalfCap));
			LeaderPoints.Add(End + FVector2D(0.0f, HalfCap));
			UTerUIEffectLibrary::MakeStroke(DrawElements, LastLayer + 1, Geometry,
				LeaderPoints, Color, EllyLeaderThickness);
		}
	}
	return LastLayer + 1;
}

void UTerLowHealthWidget::NativeTick(const FGeometry& Geometry, float DeltaTime)
{
	DeltaTime = UTerHUDAnimationLibrary::GetHUDDeltaSeconds(this);
	Super::NativeTick(Geometry, DeltaTime);
	if (DeltaTime <= 0.0f)
	{
		return;
	}
	UpdateStrength(DeltaTime);
	UpdateDesaturation();
	if (CurrentStrength.X > 0.0f && !bDismissing)
	{
		EffectTime += DeltaTime;
		UpdateAppearance();
		UpdateErrorBlink();
		UpdateIndicatorDial(DeltaTime);
		UpdateMaterialTimes();
	}
	if (bDismissing)
	{
		UpdateDismissal(DeltaTime);
	}
	else if (CurrentStrength.IsNearlyZero() && TargetStrength.IsNearlyZero())
	{
		ResetEffect();
	}
}

void UTerLowHealthWidget::UpdateStrength(float DeltaTime)
{
	if (CurrentStrength == TargetStrength)
	{
		return;
	}
	BlendElapsed += DeltaTime;
	const float Progress = UTerUIEffectLibrary::EvaluateTimedProgress(BlendCurve, BlendElapsed, BlendDuration);
	const FVector2D Previous = CurrentStrength;
	CurrentStrength = FMath::Lerp(StartStrength, TargetStrength, Progress);
	if (BlendDuration <= 0.0f || BlendElapsed >= BlendDuration)
	{
		CurrentStrength = TargetStrength;
	}
	if (Previous.X != CurrentStrength.X && !bDismissing)
	{
		SetRenderOpacity(CurrentStrength.X);
	}
}

void UTerLowHealthWidget::UpdateMaterialTimes()
{
	static const FName EffectTimeName(TEXT("EffectTime"));
	// 노이즈는 월드 시간으로만 진행한다. 정지 상태에서는 MID를 다시 전송하지 않는다.
	for (int32 Index = 0; Index < AnimatedMaterials.Num(); ++Index)
	{
		const float StartTime = MaterialStartTimes.IsValidIndex(Index) ? MaterialStartTimes[Index] : 0.0f;
		if (EffectTime >= StartTime)
		{
			AnimatedMaterials[Index]->SetScalarParameterValue(EffectTimeName, EffectTime - StartTime);
		}
	}
}

void UTerLowHealthWidget::UpdateErrorBlink()
{
	const float MinOpacity = FMath::Min(ErrorBlinkMinOpacity, ErrorBlinkMaxOpacity);
	const float MaxOpacity = FMath::Max(ErrorBlinkMinOpacity, ErrorBlinkMaxOpacity);
	for (int32 Index = 0; Index < ErrorIcons.Num(); ++Index)
	{
		const float Age = EffectTime
			- (ErrorBlinkStartTimes.IsValidIndex(Index) ? ErrorBlinkStartTimes[Index] : 0.0f);
		if (Age < 0.0f)
		{
			continue;
		}
		const float Progress = FMath::Frac(Age / FMath::Max(ErrorBlinkPeriod, 0.01f));
		const float Opacity = FMath::Lerp(MinOpacity, MaxOpacity,
			UTerUIEffectLibrary::GetBlinkPulse(Progress, 1));
		UWidget* Icon = ErrorIcons[Index];
		const float Value = ErrorIconOpacities[Index] * Opacity;
		if (Icon && !FMath::IsNearlyEqual(Icon->GetRenderOpacity(), Value))
		{
			Icon->SetRenderOpacity(Value);
		}
	}
}

void UTerLowHealthWidget::AccumulateIndicatorYaw(float CameraYaw)
{
	if (bHasCameraYaw)
	{
		const float DeltaYaw = FMath::FindDeltaAngleDegrees(LastCameraYaw, CameraYaw);
		const float Limit = FMath::Max(IndicatorDialMaxTravel, 0.0f);
		DialTargetOffset = FMath::Clamp(DialTargetOffset
			+ DeltaYaw * FMath::Max(IndicatorDialSensitivity, 0.0f), -Limit, Limit);
	}
	LastCameraYaw = CameraYaw;
	bHasCameraYaw = true;
}

void UTerLowHealthWidget::UpdateIndicatorDial(float DeltaTime)
{
	if (!LeftDialMaterial && !RightDialMaterial)
	{
		return;
	}
	if (EffectTime < DialAnimationStartTime)
	{
		bHasCameraYaw = false;
		return;
	}
	APlayerController* Player = GetOwningPlayer();
	APlayerCameraManager* Camera = Player ? Player->PlayerCameraManager : nullptr;
	if (!bIndicatorDialEnabled || !Camera)
	{
		bHasCameraYaw = false;
		return;
	}
	if (DialCamera.Get() != Camera)
	{
		DialCamera = Camera;
		bHasCameraYaw = false;
	}
	AccumulateIndicatorYaw(Camera->GetCameraRotation().Yaw);
	if (FMath::IsNearlyEqual(DialOffset, DialTargetOffset, 0.001f))
	{
		return;
	}
	const float Weight = 1.0f - FMath::Exp(-FMath::Max(IndicatorDialSpeed, 0.01f) * DeltaTime);
	DialOffset = FMath::Lerp(DialOffset, DialTargetOffset, Weight);
	if (FMath::IsNearlyEqual(DialOffset, DialTargetOffset, 0.001f))
	{
		DialOffset = DialTargetOffset;
	}
	// 눈금 좌표만 옮긴다. BP 위젯의 렌더 회전·배치와 고정 화살표에는 관여하지 않는다.
	static const FName DialOffsetName(TEXT("DialOffset"));
	if (LeftDialMaterial)
	{
		LeftDialMaterial->SetScalarParameterValue(DialOffsetName, -DialOffset);
	}
	if (RightDialMaterial)
	{
		RightDialMaterial->SetScalarParameterValue(DialOffsetName, DialOffset);
	}
}

void UTerLowHealthWidget::UpdateDesaturation()
{
	APlayerController* Player = GetOwningPlayer();
	APlayerCameraManager* Camera = Player ? Player->PlayerCameraManager : nullptr;
	if (EffectCamera.Get() != Camera)
	{
		ReleaseCameraEffect();
	}
	if (CurrentStrength.Y <= 0.0f || !Camera)
	{
		ReleaseCameraEffect();
		return;
	}
	if (!CameraEffect.IsValid())
	{
		CameraEffect = Cast<UTerCameraModifier_LowHealth>(
			Camera->AddNewCameraModifier(UTerCameraModifier_LowHealth::StaticClass()));
		EffectCamera = Camera;
	}
	if (CameraEffect.IsValid())
	{
		CameraEffect->SetDesaturation(CurrentStrength.Y);
	}
}

void UTerLowHealthWidget::ReleaseCameraEffect()
{
	if (EffectCamera.IsValid() && CameraEffect.IsValid())
	{
		EffectCamera->RemoveCameraModifier(CameraEffect.Get());
	}
	CameraEffect.Reset();
	EffectCamera.Reset();
}

void UTerLowHealthWidget::ResetEffect()
{
	// Retainer 우회 전에 부모를 숨기고, 자식은 다음 진입까지 0을 유지한다.
	SetRenderOpacity(0.0f);
	SetVisibility(ESlateVisibility::Hidden);
	SetAmbientColor(AmbientWarningColor);
	if (UTerUITextRevealExtension* Reveal = GetExtension<UTerUITextRevealExtension>())
	{
		Reveal->StopAll();
	}
	bWarningActive = false;
	bDismissing = false;
	DismissElapsed = 0.0f;
	// 소멸 완료 상태는 다음 등장까지 0으로 유지한다. Retainer 전환 중 기본값 재노출을 막는다.
	ResetPresentation(false);
	bHasCameraYaw = false;
	DialCamera.Reset();
	DialOffset = DialTargetOffset = 0.0f;
	static const FName DialOffsetName(TEXT("DialOffset"));
	if (LeftDialMaterial)
	{
		LeftDialMaterial->SetScalarParameterValue(DialOffsetName, 0.0f);
	}
	if (RightDialMaterial)
	{
		RightDialMaterial->SetScalarParameterValue(DialOffsetName, 0.0f);
	}
	SetNoiseRendering(false);
	for (int32 Index = 0; Index < ErrorIcons.Num(); ++Index)
	{
		if (ErrorIcons[Index])
		{
			ErrorIcons[Index]->SetRenderOpacity(ErrorIconOpacities[Index]);
		}
	}
	ReleaseCameraEffect();
	CurrentStrength = StartStrength = TargetStrength = FVector2D::ZeroVector;
	BlendElapsed = EffectTime = 0.0f;
}
