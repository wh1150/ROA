#include "World/DropPod/TerDropPod.h"

#include "DefaultLevelSequenceInstanceData.h"
#include "EntitySystem/MovieSceneSharedPlaybackState.h"
#include "Evaluation/EventTriggerControlPlaybackCapability.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "LevelSequence.h"
#include "LevelSequenceActor.h"
#include "LevelSequencePlayer.h"
#include "MovieSceneSpawnRegister.h"
#include "TimerManager.h"
#include "World/Spawn/TerSpawnAppearance_SpawnAnim.h"

bool ATerDropPod::CreateSequence(const UTerSpawnAppearance_SpawnAnim& Definition, const FTransform& Origin, uint64 Generation)
{
	if (!Definition.Sequence)
	{
		return false;
	}

	FMovieSceneSequencePlaybackSettings Settings;
	Settings.bPauseAtEnd = true;
	Settings.FinishCompletionStateOverride = EMovieSceneCompletionModeOverride::ForceRestoreState;

	ALevelSequenceActor* NewActor = nullptr;
	ULevelSequencePlayer* Player = ULevelSequencePlayer::CreateLevelSequencePlayer(
		this, Definition.Sequence, Settings, NewActor);
	if (!IsCurrent(Generation))
	{
		if (IsValid(NewActor))
		{
			NewActor->Destroy();
		}

		return false;
	}

	SequenceActor = NewActor;
	if (!IsValid(Player) || !IsValid(NewActor) || Player->GetDuration().Time <= FFrameTime(0))
	{
		return false;
	}

	UDefaultLevelSequenceInstanceData* InstanceData = NewObject<UDefaultLevelSequenceInstanceData>(NewActor);
	InstanceData->TransformOrigin = Origin;
	NewActor->DefaultInstanceData = InstanceData;
	NewActor->bOverrideInstanceData = true;

	NewActor->SetBindingByTag(Definition.SpawnedActorBindingTag, { this });
	const FString SummonPrefix = Definition.SummonBindingTagPrefix.ToString();
	for (int32 Index = 0; Index < SpawnedSummons.Num(); ++Index)
	{
		const FName BindingTag(*FString::Printf(TEXT("%s%d"), *SummonPrefix, Index));
		if (APawn* Enemy = SpawnedSummons[Index].Get())
		{
			NewActor->SetBindingByTag(BindingTag, { Enemy });
		}
	}

	Player->OnFinished.AddUniqueDynamic(this, &ThisClass::HandleSequenceFinished);
	return IsCurrent(Generation);
}

void ATerDropPod::HandleSequenceFinished()
{
	if (Phase != EAppearancePhase::Playing || IsActorBeingDestroyed())
	{
		return;
	}

	const uint64 Generation = AppearanceGeneration;
	Phase = EAppearancePhase::Readying;
	FinishSequence(false, Generation);
	if (IsCurrent(Generation))
	{
		StartReadyMontages(Generation);
	}
}

void ATerDropPod::HandleAppearanceTimeout()
{
	const uint64 Generation = AppearanceGeneration;
	if (Phase == EAppearancePhase::Playing)
	{
		Phase = EAppearancePhase::Readying;
		FinishSequence(true, Generation);
	}

	if (Phase != EAppearancePhase::Readying || !IsCurrent(Generation))
	{
		return;
	}

	for (int32 Index = 0; Index < SpawnedSummons.Num(); ++Index)
	{
		StopReadyMontage(Index);
		if (!IsCurrent(Generation))
		{
			return;
		}
	}

	ReleaseSummons(false, Generation);
}

void ATerDropPod::FinishSequence(bool bJump, uint64 Generation)
{
	GetWorldTimerManager().ClearTimer(DoorCheckTimer);
	GetWorldTimerManager().ClearTimer(StartDelayTimer);

	ULevelSequencePlayer* Player = IsValid(SequenceActor) ? SequenceActor->GetSequencePlayer() : nullptr;
	if (!IsValid(Player))
	{
		FailAppearance(TEXT("The Level Sequence player was lost during appearance."));
		return;
	}

	Player->OnFinished.RemoveDynamic(this, &ThisClass::HandleSequenceFinished);
	if (bJump)
	{
		// Match GetLastValidTime in the player's input rate, using the exclusive duration.
		const FFrameTime Duration = Player->GetDuration().Time;
		FFrameTime LastValidTime = Player->GetStartTime().Time;
		if (Duration.GetFrame().Value > 0)
		{
			if (Duration.GetSubFrame() > 0.0f)
			{
				LastValidTime += Duration;
			}
			else
			{
				LastValidTime += FFrameTime(Duration.GetFrame() - 1, 0.99999994f);
			}
		}

		// A stopped player has not enabled global capture through PlayInternal.
		if (!Player->IsPlaying() && !Player->IsPaused())
		{
			Player->GetEvaluationTemplate().EnableGlobalPreAnimatedStateCapture();
		}

		// The forward jump still evaluates event keys at the destination frame.
		UE::MovieScene::FEventTriggerControlPlaybackCapability& EventControl = Player->GetSharedPlaybackState()
			->SetOrAddCapability<UE::MovieScene::FEventTriggerControlPlaybackCapability>();
		EventControl.DisableEventTriggersUntilTime = FFrameTime(MAX_int32);
		Player->SetPlaybackPosition(FMovieSceneSequencePlaybackParams(LastValidTime, EUpdatePositionMethod::Jump));
		if (!IsCurrent(Generation))
		{
			return;
		}

		Player->Pause();
	}

	const FTransform PodTransform = GetActorTransform();
	struct FComponentSnapshot
	{
		TWeakObjectPtr<USceneComponent> Component;
		FTransform RelativeTransform;
		bool bHiddenInGame;
		bool bVisible;
	};

	TInlineComponentArray<USceneComponent*> PodComponents(this);
	TArray<FComponentSnapshot> ComponentSnapshots;
	ComponentSnapshots.Reserve(PodComponents.Num());
	for (USceneComponent* Component : PodComponents)
	{
		if (IsValid(Component) && Component != GetRootComponent())
		{
			ComponentSnapshots.Add(
			{
				Component,
				Component->GetRelativeTransform(),
				Component->bHiddenInGame != 0,
				Component->GetVisibleFlag()
			});
		}
	}

	TArray<FTransform> SummonTransforms;
	SummonTransforms.SetNum(SpawnedSummons.Num());
	for (int32 Index = 0; Index < SpawnedSummons.Num(); ++Index)
	{
		if (const APawn* Enemy = SpawnedSummons[Index].Get())
		{
			SummonTransforms[Index] = Enemy->GetActorTransform();
		}
	}

	// External VFX finish their own fade instead of being destroyed with the sequence player.
	static const FName PersistentVFXTag(TEXT("PersistentVFX"));
	for (const FMovieSceneObjectBindingID& Binding : SequenceActor->GetSequence()->FindBindingsByTag(PersistentVFXTag))
	{
		for (UObject* Object : Player->GetBoundObjects(Binding))
		{
			if (IsValid(Object))
			{
				Player->PreAnimatedState.DiscardAndRemoveEntityTokensForObject(*Object);
				if (AActor* VFXActor = Cast<AActor>(Object))
				{
					TInlineComponentArray<UActorComponent*> Components(VFXActor);
					for (UActorComponent* Component : Components)
					{
						Player->PreAnimatedState.DiscardAndRemoveEntityTokensForObject(*Component);
					}
				}
			}
		}
	}
	static_cast<IMovieScenePlayer*>(Player)->GetSpawnRegister().ForgetExternallyOwnedSpawnedObjects(Player->GetSharedPlaybackState());
	StopSequence();
	if (Phase != EAppearancePhase::Readying || !IsCurrent(Generation))
	{
		return;
	}

	SetActorTransform(PodTransform, false, nullptr, ETeleportType::TeleportPhysics);
	if (Phase != EAppearancePhase::Readying || !IsCurrent(Generation))
	{
		return;
	}

	for (const FComponentSnapshot& Snapshot : ComponentSnapshots)
	{
		if (USceneComponent* Component = Snapshot.Component.Get())
		{
			Component->SetRelativeTransform(Snapshot.RelativeTransform, false, nullptr, ETeleportType::TeleportPhysics);
			if (Phase != EAppearancePhase::Readying || !IsCurrent(Generation))
			{
				return;
			}

			if (Snapshot.Component.IsValid())
			{
				Component->SetHiddenInGame(Snapshot.bHiddenInGame, false);
				Component->SetVisibility(Snapshot.bVisible, false);
			}
		}
	}

	if (!AttachedDoor.IsValid())
	{
		CreateDetachedDoor(false);
	}
	HideAttachedDoor();
	SetActorHiddenInGame(false);
	SetActorEnableCollision(true);
	if (Phase != EAppearancePhase::Readying || !IsCurrent(Generation) ||
		!ResolvePlacementOverlaps(*this, Generation, false))
	{
		return;
	}

	for (int32 Index = 0; Index < SpawnedSummons.Num(); ++Index)
	{
		APawn* Enemy = SpawnedSummons[Index].Get();
		if (!IsValid(Enemy))
		{
			continue;
		}

		Enemy->SetActorTransform(SummonTransforms[Index], false, nullptr, ETeleportType::TeleportPhysics);
		if (Phase != EAppearancePhase::Readying)
		{
			return;
		}

		if (!IsCurrentSummon(Generation, Index, Enemy))
		{
			if (!IsCurrent(Generation))
			{
				return;
			}

			continue;
		}

		Enemy->SetActorHiddenInGame(false);
		if (!IsCurrentSummon(Generation, Index, Enemy))
		{
			if (!IsCurrent(Generation))
			{
				return;
			}

			continue;
		}

		if (!DeadSummons.Contains(Index))
		{
			Enemy->SetActorEnableCollision(true);
			if (Phase != EAppearancePhase::Readying || !IsCurrentSummon(Generation, Index, Enemy) ||
				!ResolvePlacementOverlaps(*Enemy, Generation, false))
			{
				return;
			}

			if (ACharacter* Character = Cast<ACharacter>(Enemy))
			{
				Character->GetCharacterMovement()->SetMovementMode(MOVE_Walking);
			}
		}

		if (Phase != EAppearancePhase::Readying || !IsCurrent(Generation))
		{
			return;
		}
	}
}

void ATerDropPod::StopSequence()
{
	ALevelSequenceActor* Actor = SequenceActor;
	SequenceActor = nullptr;
	if (!IsValid(Actor))
	{
		return;
	}

	if (ULevelSequencePlayer* Player = Actor->GetSequencePlayer())
	{
		Player->OnFinished.RemoveDynamic(this, &ThisClass::HandleSequenceFinished);
		Player->Stop();
	}

	if (IsValid(Actor))
	{
		Actor->Destroy();
	}
}
