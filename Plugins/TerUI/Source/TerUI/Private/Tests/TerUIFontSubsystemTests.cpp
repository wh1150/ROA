#if WITH_DEV_AUTOMATION_TESTS

#include "Misc/AutomationTest.h"

#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "UI/Fonts/TerUIFontPreloadSet.h"
#include "UI/Subsystem/TerUIFontSubsystem.h"
#include "UObject/StrongObjectPtr.h"

namespace
{
struct FTerUIFontTestState
{
	TStrongObjectPtr<UGameInstance> GameInstance;
	TStrongObjectPtr<UTerUIFontLease> Lease;
	ETerUIFontLoadResult Result = ETerUIFontLoadResult::InvalidRequest;
	int32 CompletionCount = 0;
	double StartTimeSeconds = 0.0;

	void ShutdownGameInstance()
	{
		if (!GameInstance.IsValid())
		{
			return;
		}

		UWorld* World = GameInstance->GetWorld();
		GameInstance->Shutdown();
		if (GEngine && World)
		{
			GEngine->DestroyWorldContext(World);
			World->DestroyWorld(false);
		}
		GameInstance.Reset();
	}
};
}

DEFINE_LATENT_AUTOMATION_COMMAND_TWO_PARAMETER(
	FTerUIWaitForFontLease,
	TSharedPtr<FTerUIFontTestState>, State,
	FAutomationTestBase*, Test);

bool FTerUIWaitForFontLease::Update()
{
	if (State->CompletionCount == 0)
	{
		if (FPlatformTime::Seconds() - State->StartTimeSeconds < 10.0)
		{
			return false;
		}

		Test->AddError(TEXT("Timed out while waiting for the UI font lease"));
		State->Lease->Release();
		State->ShutdownGameInstance();
		return true;
	}

	Test->TestEqual(TEXT("Font lease completes exactly once"), State->CompletionCount, 1);
	Test->TestEqual(
		TEXT("Font preload succeeds"),
		State->Result,
		ETerUIFontLoadResult::Succeeded);
	Test->TestEqual(
		TEXT("Successful font lease is ready"),
		State->Lease->GetState(),
		ETerUIFontLeaseState::Ready);
	Test->TestTrue(TEXT("Successful font lease reports ready"), State->Lease->IsReady());

	State->Lease->Release();
	Test->TestEqual(
		TEXT("Released font lease changes state"),
		State->Lease->GetState(),
		ETerUIFontLeaseState::Released);
	State->ShutdownGameInstance();
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FTerUIFontSubsystemContractTest,
	"TerUI.Fonts.AsyncPreload",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FTerUIFontSubsystemContractTest::RunTest(const FString& Parameters)
{
	TSharedPtr<FTerUIFontTestState> State = MakeShared<FTerUIFontTestState>();
	State->GameInstance.Reset(NewObject<UGameInstance>(GEngine));
	State->GameInstance->InitializeStandalone();

	UTerUIFontSubsystem* FontSubsystem =
		State->GameInstance->GetSubsystem<UTerUIFontSubsystem>();
	if (!TestNotNull(TEXT("Font subsystem is created for a GameInstance"), FontSubsystem))
	{
		State->ShutdownGameInstance();
		return false;
	}

	const TSoftObjectPtr<UTerUIFontPreloadSet> DisplayFontSet(
		FSoftObjectPath(TEXT(
			"/Game/Ter/UI/Fonts/Preload/DA_FontPreload_Display."
			"DA_FontPreload_Display")));
	State->StartTimeSeconds = FPlatformTime::Seconds();
	State->Lease.Reset(FontSubsystem->AcquireFontSetsAsync(
		{ DisplayFontSet },
		FTerUIFontLeaseCompleted::CreateLambda(
			[State](ETerUIFontLoadResult Result, UTerUIFontLease*)
			{
				State->Result = Result;
				++State->CompletionCount;
			})));
	if (!TestNotNull(TEXT("Font subsystem returns a lease"), State->Lease.Get()))
	{
		State->ShutdownGameInstance();
		return false;
	}

	ADD_LATENT_AUTOMATION_COMMAND(FTerUIWaitForFontLease(State, this));
	return true;
}

#endif
