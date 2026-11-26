#if WITH_DEV_AUTOMATION_TESTS

#include "Misc/AutomationTest.h"
#include "Boss/Crunch/TerCrunchBossCharacter.h"
#include "Engine/Engine.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/World.h"
#include "Engine/SkeletalMesh.h"
#include "NiagaraComponent.h"
#include "UObject/UnrealType.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTerBossGroggyEffectsTest, "Ter.Boss.GroggyEffects",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FTerBossGroggyEffectsTest::RunTest(const FString& Parameters)
{
	USkeletalMesh* Mesh = LoadObject<USkeletalMesh>(nullptr,
		TEXT("/Game/ParagonCrunch/Characters/Heroes/Crunch/Meshes/Crunch.Crunch"));
	if (!TestNotNull(TEXT("Crunch mesh exists"), Mesh)) { return false; }
	UWorld* World = UWorld::CreateWorld(EWorldType::Game, false);
	GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(World);
	World->InitializeActorsForPlay(FURL());
	World->BeginPlay();
	FActorSpawnParameters Spawn;
	Spawn.bDeferConstruction = true;
	Spawn.CustomPreSpawnInitialization = [Mesh](AActor* Actor)
	{
		CastChecked<ACrunchBossCharacter>(Actor)->GetMesh()->SetSkeletalMesh(Mesh);
	};
	ACrunchBossCharacter* Boss = World->SpawnActor<ACrunchBossCharacter>(ACrunchBossCharacter::StaticClass(), FTransform::Identity, Spawn);
	Boss->FinishSpawning(FTransform::Identity);
	TestEqual(TEXT("Six persistent attachments without oil"), Boss->GroggyEffects.Num(), 6);
	for (UNiagaraComponent* Effect : Boss->GroggyEffects)
	{
		TestNotNull(TEXT("Effect asset is assigned"), Effect->GetAsset());
		TestFalse(TEXT("Effect starts inactive"), Effect->IsActive());
		TestEqual(TEXT("Attachment belongs to the boss mesh"), Effect->GetAttachParent(), static_cast<USceneComponent*>(Boss->GetMesh()));
		TestFalse(TEXT("No oil attachments restored"), Effect->GetName().Contains(TEXT("Oil")));
		if (Effect->GetFName() == TEXT("Groggy_Chest")) { TestTrue(TEXT("Current chest tuning preserved"), Effect->GetRelativeLocation().Equals(FVector(32.5, -18.8, 16.4))); }
	}
	FBoolProperty* State = FindFProperty<FBoolProperty>(Boss->GetClass(), TEXT("bGroggyGlowSuppressed"));
	UFunction* Notify = Boss->FindFunctionChecked(TEXT("OnRep_GroggyGlowSuppressed"));
	auto SetState = [&](bool bValue)
	{
		State->SetPropertyValue_InContainer(Boss, bValue);
		Boss->ProcessEvent(Notify, nullptr);
	};
	SetState(true);
	for (UNiagaraComponent* Effect : Boss->GroggyEffects) { TestTrue(TEXT("Groggy activates attachments directly"), Effect->IsActive()); }
	const auto Components = Boss->GroggyEffects;
	SetState(true);
	TestTrue(TEXT("Repeated notification reuses the same components"), Components == Boss->GroggyEffects);
	SetState(false);
	for (UNiagaraComponent* Effect : Boss->GroggyEffects) { TestTrue(TEXT("Recovery stops emission while existing particles may finish"), Effect->GetRequestedExecutionState() != ENiagaraExecutionState::Active); }
	SetState(true);
	for (UNiagaraComponent* Effect : Boss->GroggyEffects) { TestTrue(TEXT("Reentry restarts emission during the previous particle tail"), Effect->GetRequestedExecutionState() == ENiagaraExecutionState::Active); }
	FTerCombatReactionResult Death;
	Death.Reaction = ETerCombatReaction::Death;
	struct { FTerCombatReactionResult Result; FVector Direction; } DeathParams { Death, FVector::ZeroVector };
	Boss->ProcessEvent(Boss->FindFunctionChecked(TEXT("HandleGlowReaction")), &DeathParams);
	for (UNiagaraComponent* Effect : Boss->GroggyEffects) { TestTrue(TEXT("Death stops emission"), Effect->GetRequestedExecutionState() != ENiagaraExecutionState::Active); }
	World->EndPlay(EEndPlayReason::Quit);
	GEngine->DestroyWorldContext(World);
	World->DestroyWorld(false);
	return true;
}
#endif
