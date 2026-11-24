#include "World/DropPod/TerDropPod.h"

#include "AbilitySystemComponent.h"
#include "Animation/AnimInstance.h"
#include "Animation/AnimMontage.h"
#include "Components/SkeletalMeshComponent.h"
#include "GameFramework/Character.h"

void ATerDropPod::StartReadyMontages(uint64 Generation)
{
	bStartingReadyMontages = true;
	for (int32 Index = 0; Index < SpawnedSummons.Num(); ++Index)
	{
		ACharacter* Enemy = Cast<ACharacter>(SpawnedSummons[Index].Get());
		UAnimMontage* Montage = Summons[Index].ReadyMontage;
		if (!Enemy || !Montage || DeadSummons.Contains(Index))
		{
			continue;
		}

		const float PlayedDuration = Enemy->PlayAnimMontage(Montage);
		if (!IsCurrent(Generation) || Phase != EAppearancePhase::Readying)
		{
			return;
		}

		if (PlayedDuration <= 0.0f || !IsCurrentSummon(Generation, Index, Enemy))
		{
			continue;
		}

		UAnimInstance* AnimInstance = Enemy->GetMesh()->GetAnimInstance();
		FAnimMontageInstance* Instance = AnimInstance ? AnimInstance->GetActiveInstanceForMontage(Montage) : nullptr;
		if (Instance)
		{
			ReadyMontages.Emplace(Index,
				TPair<TWeakObjectPtr<UAnimInstance>, int32>(AnimInstance, Instance->GetInstanceID()));
			Instance->OnMontageEnded.BindUObject(this, &ThisClass::HandleReadyMontageEnded, Index, Generation);
		}
	}

	bStartingReadyMontages = false;
	TryFinishReadying(Generation);
}

void ATerDropPod::StopReadyMontage(int32 Index)
{
	TPair<TWeakObjectPtr<UAnimInstance>, int32> ReadyMontage;
	if (!ReadyMontages.RemoveAndCopyValue(Index, ReadyMontage))
	{
		return;
	}

	if (UAnimInstance* AnimInstance = ReadyMontage.Key.Get())
	{
		if (FAnimMontageInstance* Instance = AnimInstance->GetMontageInstanceForID(ReadyMontage.Value))
		{
			Instance->OnMontageEnded.Unbind();
			Instance->Stop(FAlphaBlend(0.0f));
		}
	}
}

void ATerDropPod::HandleReadyMontageEnded(UAnimMontage* Montage, bool bInterrupted, int32 Index, uint64 Generation)
{
	if (IsCurrent(Generation) && Phase == EAppearancePhase::Readying)
	{
		ReadyMontages.Remove(Index);
		TryFinishReadying(Generation);
	}
}

void ATerDropPod::TryFinishReadying(uint64 Generation)
{
	if (!bStartingReadyMontages && ReadyMontages.IsEmpty() && Phase == EAppearancePhase::Readying && IsCurrent(Generation))
	{
		ReleaseSummons(true, Generation);
	}
}

void ATerDropPod::ReleaseSummons(bool bNotifySpawner, uint64 Generation)
{
	if (Phase != EAppearancePhase::Readying || !IsCurrent(Generation))
	{
		return;
	}

	Phase = EAppearancePhase::Finished;
	for (int32 Index = 0; Index < SummonLocks.Num(); ++Index)
	{
		APawn* Enemy = SpawnedSummons[Index].Get();
		if (!Enemy)
		{
			SummonLocks[Index].Reset();
			continue;
		}

		const auto IsCurrentEnemy = [this, Generation, Index, Enemy]()
		{
			return IsCurrentSummon(Generation, Index, Enemy);
		};
		SummonLocks[Index].End(SummonAbilitySystems[Index].Get(), IsCurrentEnemy);
		if (!IsCurrent(Generation))
		{
			return;
		}
	}

	FSimpleDelegate Finished = MoveTemp(AppearanceFinished);
	if (bNotifySpawner)
	{
		Finished.ExecuteIfBound();
	}
}
