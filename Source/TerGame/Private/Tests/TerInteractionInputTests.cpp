#if WITH_DEV_AUTOMATION_TESTS

#include "AbilitySystem/TerPlayerAbilitySystemComponent.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "Misc/AutomationTest.h"
#include "Misc/ScopeExit.h"
#include "Player/Abilities/TerGameplayAbility_Dash.h"
#include "Player/TerPlayerTags.h"
#include "UObject/Package.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTerInteractionInputTest, "Ter.Interaction.ActionInputLock",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FTerInteractionInputTest::RunTest(const FString& Parameters)
{
	UWorld* World = UWorld::CreateWorld(EWorldType::Game, false);
	ON_SCOPE_EXIT
	{
		UPackage* Package = World->GetPackage();
		World->DestroyWorld(false);
		Package->SetDirtyFlag(false);
	};
	AActor* Owner = World->SpawnActor<AActor>();
	UTerPlayerAbilitySystemComponent* ASC = NewObject<UTerPlayerAbilitySystemComponent>(Owner);
	Owner->AddInstanceComponent(ASC);
	ASC->RegisterComponent();
	ASC->InitAbilityActorInfo(Owner, Owner);
	// Dash cannot execute on this plain actor; InputPressed still proves delivery to the spec.
	const FGameplayTag Inputs[] = { TerPlayerTags::Input_Dash, TerPlayerTags::Input_Katana,
		TerPlayerTags::Input_Guard, TerPlayerTags::Input_Jump };
	TArray<FGameplayAbilitySpecHandle> Handles;
	for (const FGameplayTag Input : Inputs)
	{
		FGameplayAbilitySpec Spec(UTerGameplayAbility_Dash::StaticClass(), 1);
		Spec.GetDynamicSpecSourceTags().AddTag(Input);
		Handles.Add(ASC->GiveAbility(Spec));
	}
	ASC->AddLooseGameplayTag(TerPlayerTags::State_Action_Interact);
	for (int32 Repeat = 0; Repeat < 3; ++Repeat)
	{
		for (const FGameplayTag Input : Inputs) ASC->AbilityInputTagPressed(Input);
	}
	for (const FGameplayAbilitySpecHandle Handle : Handles)
	{
		const FGameplayAbilitySpec* Spec = ASC->FindAbilitySpecFromHandle(Handle);
		if (!TestNotNull(TEXT("Input ability exists"), Spec)) return false;
		TestFalse(TEXT("Interaction does not deliver or latch the press"), Spec->InputPressed);
		TestFalse(TEXT("Interaction does not activate another action"), Spec->IsActive());
	}
	TestFalse(TEXT("Guard pressed during interaction is not held for later"), ASC->IsGuardInputHeld());
	ASC->RemoveLooseGameplayTag(TerPlayerTags::State_Action_Interact);
	for (int32 Index = 0; Index < UE_ARRAY_COUNT(Inputs); ++Index)
	{
		FGameplayAbilitySpec* Spec = ASC->FindAbilitySpecFromHandle(Handles[Index]);
		TestFalse(TEXT("Unlock does not replay ignored presses"), Spec->InputPressed);
		ASC->AbilityInputTagPressed(Inputs[Index]);
		TestTrue(TEXT("Fresh press is delivered after unlock"), Spec->InputPressed);
		ASC->AbilityInputTagReleased(Inputs[Index]);
		TestFalse(TEXT("Release clears input normally"), Spec->InputPressed);
	}
	TestFalse(TEXT("Guard release is still handled"), ASC->IsGuardInputHeld());
	return true;
}

#endif
