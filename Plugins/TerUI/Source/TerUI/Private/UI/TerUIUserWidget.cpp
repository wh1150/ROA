#include "UI/TerUIUserWidget.h"
#include "Animation/WidgetAnimationState.h"
#include "Blueprint/WidgetBlueprintGeneratedClass.h"
#include "Engine/World.h"

UTerUIUserWidget::UTerUIUserWidget(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
}

void UTerUIUserWidget::NativeTick(const FGeometry& Geometry, float DeltaTime)
{
	UWorld* World = GetWorld();
	UpdateAnimationPause(bUseWorldTime && World && World->IsPaused());
	if (bUseWorldTime)
	{
		DeltaTime = World && !World->IsPaused() ? FMath::Max(0.f, World->GetDeltaSeconds()) : 0.f;
	}
	Super::NativeTick(Geometry, DeltaTime);
}

void UTerUIUserWidget::NativeDestruct()
{
	UpdateAnimationPause(false);
	Super::NativeDestruct();
}

void UTerUIUserWidget::UpdateAnimationPause(bool bPaused)
{
	if (!bPaused)
	{
		for (const TWeakPtr<FWidgetAnimationState>& WeakState : PausedAnimations)
		{
			const TSharedPtr<FWidgetAnimationState> State = WeakState.Pin();
			if (State && State->IsValid() && State->GetPlaybackStatus() == EMovieScenePlayerStatus::Paused)
			{
				State->SetPlaybackStatus(EMovieScenePlayerStatus::Playing);
			}
		}
		PausedAnimations.Reset();
		return;
	}
	// 엔진의 보호된 조회 API로 BP 애니메이션 상태를 얻어 방향·루프·현재 시간을 보존한다.
	for (UClass* Class = GetClass(); Class; Class = Class->GetSuperClass())
	{
		const UWidgetBlueprintGeneratedClass* WidgetClass = Cast<UWidgetBlueprintGeneratedClass>(Class);
		if (!WidgetClass) continue;
		for (UWidgetAnimation* Animation : WidgetClass->Animations)
		{
			const TSharedPtr<FWidgetAnimationState> State = GetAnimationState(Animation);
			if (State && State->GetPlaybackStatus() == EMovieScenePlayerStatus::Playing)
			{
				PausedAnimations.Add(State);
				State->SetPlaybackStatus(EMovieScenePlayerStatus::Paused);
			}
		}
	}
}
