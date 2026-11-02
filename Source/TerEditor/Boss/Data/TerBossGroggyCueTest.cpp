#if WITH_DEV_AUTOMATION_TESTS

#include "Misc/AutomationTest.h"
#include "Boss/Crunch/TerCrunchBossCharacter.h"
#include "Boss/TerBossGameplayTags.h"
#include "AbilitySystemGlobals.h"
#include "GameplayCueManager.h"
#include "Engine/Engine.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "NiagaraComponent.h"
#include "UObject/UnrealType.h"
#include "VFX/TerGameplayCueAttachedLoop.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTerBossGroggyCueTest, "Ter.Boss.GroggyCue",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FTerBossGroggyCueTest::RunTest(const FString& Parameters)
{
	// Editor fixtures need the same cue-library initialization as a gameplay world.
	UAbilitySystemGlobals::Get().GetGameplayCueManager()->InitializeRuntimeObjectLibrary();
	ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([this]()
	{
		UClass* BossClass = LoadClass<ACrunchBossCharacter>(nullptr,
			TEXT("/Game/Ter/Boss/Crunch/BP_BossCrunch.BP_BossCrunch_C"));
		if (!TestNotNull(TEXT("Crunch Blueprint exists"), BossClass)) { return true; }
		UWorld* World = UWorld::CreateWorld(EWorldType::Game, false);
		GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(World);
		World->InitializeActorsForPlay(FURL());
		World->BeginPlay();
		ACrunchBossCharacter* Boss = World->SpawnActorDeferred<ACrunchBossCharacter>(BossClass, FTransform::Identity);
		// This fixture checks state presentation, not the AnimBP's locomotion inputs.
		Boss->GetMesh()->SetAnimInstanceClass(nullptr);
		Boss->FinishSpawning(FTransform::Identity);
		if (!TestNotNull(TEXT("Boss owns a preloaded groggy cue"), Boss->GroggyCueClass.Get()))
		{
			World->EndPlay(EEndPlayReason::Quit);
			GEngine->DestroyWorldContext(World);
			World->DestroyWorld(false);
			return true;
		}
		const ATerGameplayCueAttachedLoop* Defaults = Boss->GroggyCueClass->GetDefaultObject<ATerGameplayCueAttachedLoop>();
		TestEqual(TEXT("Groggy uses six attachments without oil leaks"), Defaults->Effects.Num(), 6);
		TestEqual(TEXT("Cue tag is explicitly authored"), Defaults->GameplayCueTag, FGameplayTag(BossGameplayTags::Cue_Crunch_Groggy));
		FBoolProperty* State = FindFProperty<FBoolProperty>(BossClass, TEXT("bGroggyGlowSuppressed"));
		UFunction* Notify = Boss->FindFunctionChecked(TEXT("OnRep_GroggyGlowSuppressed"));
		auto SetState = [&](bool bValue)
		{
			State->SetPropertyValue_InContainer(Boss, bValue);
			Boss->ProcessEvent(Notify, nullptr);
		};
		auto FindActiveCue = [&]() -> ATerGameplayCueAttachedLoop*
		{
			for (TActorIterator<ATerGameplayCueAttachedLoop> It(World); It; ++It)
			{
				if (It->GetOwner() == Boss && !It->IsHidden()) { return *It; }
			}
			return nullptr;
		};
		SetState(true);
		ATerGameplayCueAttachedLoop* Cue = FindActiveCue();
		if (TestNotNull(TEXT("RepNotify starts the looping cue"), Cue))
		{
			FArrayProperty* Active = FindFProperty<FArrayProperty>(Cue->GetClass(), TEXT("ActiveEffects"));
			FScriptArrayHelper Effects(Active, Active->ContainerPtrToValuePtr<void>(Cue));
			TestEqual(TEXT("Cue spawns six attached effects"), Effects.Num(), 6);
			TArray<TWeakObjectPtr<UNiagaraComponent>> Started;
			FObjectPropertyBase* Element = CastFieldChecked<FObjectPropertyBase>(Active->Inner);
			for (int32 Index = 0; Index < Effects.Num(); ++Index)
			{
				UNiagaraComponent* Effect = CastChecked<UNiagaraComponent>(Element->GetObjectPropertyValue(Effects.GetRawPtr(Index)));
				const FTerCueAttachedEffect& Entry = Defaults->Effects[Index];
				TestEqual(TEXT("Effect attaches to Crunch mesh"), Effect->GetAttachParent(), static_cast<USceneComponent*>(Boss->GetMesh()));
				TestEqual(TEXT("Socket matches authored data"), Effect->GetAttachSocketName(), Entry.Socket);
				TestTrue(TEXT("Offset matches authored data"), Effect->GetRelativeLocation().Equals(Entry.Offset));
				TestTrue(TEXT("Scale matches authored data"), Effect->GetRelativeScale3D().Equals(Entry.Scale));
				Started.Add(Effect);
			}
			SetState(true);
			TestEqual(TEXT("Duplicate state does not respawn effects"), FindActiveCue(), Cue);
			TestEqual(TEXT("Duplicate state keeps exactly six effects"), Effects.Num(), 6);
			SetState(false);
			TestEqual(TEXT("Recovery clears the cue's tracked components"), Effects.Num(), 0);
			for (const TWeakObjectPtr<UNiagaraComponent>& Effect : Started)
			{
				if (Effect.IsValid())
				{
					TestTrue(TEXT("Removed effects clean up after their particles finish"),
						FindFProperty<FBoolProperty>(UNiagaraComponent::StaticClass(), TEXT("bAutoDestroy"))->GetPropertyValue_InContainer(Effect.Get()));
				}
			}
			SetState(true);
			Cue = FindActiveCue();
			TestNotNull(TEXT("Groggy can be applied again"), Cue);
			FTerCombatReactionResult Death;
			Death.Reaction = ETerCombatReaction::Death;
			struct { FTerCombatReactionResult Result; FVector Direction; } DeathParams { Death, FVector::ZeroVector };
			Boss->ProcessEvent(Boss->FindFunctionChecked(TEXT("HandleGlowReaction")), &DeathParams);
			if (Cue)
			{
				FScriptArrayHelper AfterDeath(Active, Active->ContainerPtrToValuePtr<void>(Cue));
				TestEqual(TEXT("Death stops groggy effects before the boss is destroyed"), AfterDeath.Num(), 0);
			}
			SetState(false);
			SetState(true);
			Cue = FindActiveCue();
			Boss->Destroy();
			if (IsValid(Cue))
			{
				FScriptArrayHelper AfterDestroy(Active, Active->ContainerPtrToValuePtr<void>(Cue));
				TestEqual(TEXT("Owner destruction releases attached effects"), AfterDestroy.Num(), 0);
			}
		}
		World->EndPlay(EEndPlayReason::Quit);
		GEngine->DestroyWorldContext(World);
		World->DestroyWorld(false);
		return true;
	}));
	return true;
}
#endif
