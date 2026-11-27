#include "VFX/TerGameplayCueAttachedLoop.h"

#include "VFX/TerGameplayCueLibrary.h"
#include "Components/SkeletalMeshComponent.h"
#include "NiagaraComponent.h"
#include "NiagaraFunctionLibrary.h"

ATerGameplayCueAttachedLoop::ATerGameplayCueAttachedLoop()
{
	PrimaryActorTick.bCanEverTick = false;
	bAutoDestroyOnRemove = true;
}

bool ATerGameplayCueAttachedLoop::WhileActive_Implementation(AActor* Target, const FGameplayCueParameters& Parameters)
{
	if (!Target || Target->GetNetMode() == NM_DedicatedServer) { return false; }
	Super::WhileActive_Implementation(Target, Parameters);
	if (!ActiveEffects.IsEmpty()) { return true; }
	USkeletalMeshComponent* Mesh = UTerGameplayCueLibrary::ResolveCueMesh(Target, Parameters);
	if (!Mesh) { return false; }
	for (const FTerCueAttachedEffect& Entry : Effects)
	{
		if (!Entry.System || (!Entry.Socket.IsNone() && !Mesh->DoesSocketExist(Entry.Socket))) { continue; }
		UNiagaraComponent* Effect = UNiagaraFunctionLibrary::SpawnSystemAttached(Entry.System, Mesh, Entry.Socket,
			Entry.Offset, Entry.Rotation, Entry.Scale, EAttachLocation::KeepRelativeOffset,
			false, ENCPoolMethod::None, false, false);
		if (!Effect) { continue; }
		Effect->Activate(true);
		for (FName Emitter : Entry.DisabledEmitters) { Effect->SetEmitterEnable(Emitter, false); }
		ActiveEffects.Add(Effect);
	}
	return true;
}

void ATerGameplayCueAttachedLoop::StopEffects()
{
	for (UNiagaraComponent* Effect : ActiveEffects)
	{
		if (IsValid(Effect))
		{
			// Keep existing particles alive, then release the component when they finish.
			Effect->SetAutoDestroy(true);
			Effect->Deactivate();
		}
	}
	ActiveEffects.Reset();
}

bool ATerGameplayCueAttachedLoop::OnRemove_Implementation(AActor* Target, const FGameplayCueParameters& Parameters)
{
	StopEffects();
	return true;
}

bool ATerGameplayCueAttachedLoop::Recycle()
{
	StopEffects();
	return Super::Recycle();
}

void ATerGameplayCueAttachedLoop::EndPlay(const EEndPlayReason::Type Reason)
{
	StopEffects();
	Super::EndPlay(Reason);
}
