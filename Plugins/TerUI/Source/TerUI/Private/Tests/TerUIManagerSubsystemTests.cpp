#if WITH_DEV_AUTOMATION_TESTS

#include "Misc/AutomationTest.h"

#include "Engine/GameInstance.h"
#include "UI/TerUIExtensionData.h"
#include "UI/Subsystem/TerUIAssetResidencySubsystem.h"
#include "UI/Subsystem/TerUIManagerSubsystem.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FTerUIManagerSubsystemContractTest,
	"TerUI.Manager.Contracts",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FTerUIManagerSubsystemContractTest::RunTest(const FString& Parameters)
{
	UGameInstance* GameInstance = NewObject<UGameInstance>();
	UTerUIManagerSubsystem* Manager = NewObject<UTerUIManagerSubsystem>(GameInstance);
	TestNotNull(TEXT("Manager can be constructed for contract testing"), Manager);
	if (!Manager)
	{
		return false;
	}

	TestTrue(
		TEXT("Leaf manager creates when no more concrete subclass exists"),
		Manager->ShouldCreateSubsystem(GameInstance));

	UTerUIAssetResidencySubsystem* Residency =
		NewObject<UTerUIAssetResidencySubsystem>(GameInstance);
	TestNotNull(TEXT("Asset residency subsystem can be constructed"), Residency);
	if (!Residency)
	{
		return false;
	}

	bool bInvalidLeaseCompleted = false;
	ETerUIAssetLoadResult InvalidLeaseResult = ETerUIAssetLoadResult::Succeeded;
	UTerUIAssetLease* InvalidLease = Residency->AcquireAssetsAsync(
		TArray<TSoftObjectPtr<UObject>>(),
		FTerUIAssetLeaseCompletedNative::CreateLambda(
			[&bInvalidLeaseCompleted, &InvalidLeaseResult](
				ETerUIAssetLoadResult Result,
				UTerUIAssetLease*)
			{
				bInvalidLeaseCompleted = true;
				InvalidLeaseResult = Result;
			}));
	TestNotNull(TEXT("Invalid residency request still returns a releasable lease"), InvalidLease);
	TestTrue(TEXT("Invalid residency request completes synchronously"), bInvalidLeaseCompleted);
	TestEqual(
		TEXT("Invalid residency request reports InvalidRequest"),
		InvalidLeaseResult,
		ETerUIAssetLoadResult::InvalidRequest);
	TestEqual(
		TEXT("Invalid residency lease records failure"),
		InvalidLease->GetState(),
		ETerUIAssetLeaseState::Failed);
	InvalidLease->Release();
	TestEqual(
		TEXT("Released residency lease records release"),
		InvalidLease->GetState(),
		ETerUIAssetLeaseState::Released);

	bool bInvalidRequestCompleted = false;
	ETerUIAsyncResult InvalidRequestResult = ETerUIAsyncResult::Succeeded;
	Manager->RegisterExtensionsFromData(
		TSoftObjectPtr<UTerUIExtensionData>(),
		FTerUIExtensionRegistrationCompleted::CreateLambda(
			[&bInvalidRequestCompleted, &InvalidRequestResult](ETerUIAsyncResult Result)
			{
				bInvalidRequestCompleted = true;
				InvalidRequestResult = Result;
			}));
	TestTrue(TEXT("Invalid extension request completes synchronously"), bInvalidRequestCompleted);
	TestEqual(
		TEXT("Invalid extension request reports InvalidRequest"),
		InvalidRequestResult,
		ETerUIAsyncResult::InvalidRequest);
	TestEqual(
		TEXT("Invalid extension unregister reports InvalidRequest"),
		Manager->UnregisterExtensionsFromData(TSoftObjectPtr<UTerUIExtensionData>(), true),
		ETerUIAsyncResult::InvalidRequest);

	bool bInvalidExperienceCompleted = false;
	ETerUIAsyncResult InvalidExperienceResult = ETerUIAsyncResult::Succeeded;
	const int32 InvalidExperienceHandle = Manager->ActivateExperienceUI(
		nullptr,
		TSoftClassPtr<UTerUIPolicy>(),
		TArray<TSoftObjectPtr<UTerUIExtensionData>>(),
		FTerUIExperienceActivationCompleted::CreateLambda(
			[&bInvalidExperienceCompleted, &InvalidExperienceResult](
				const ETerUIAsyncResult Result,
				const int32)
			{
				bInvalidExperienceCompleted = true;
				InvalidExperienceResult = Result;
			}));
	TestEqual(TEXT("Invalid experience activation returns no handle"), InvalidExperienceHandle, INDEX_NONE);
	TestTrue(TEXT("Invalid experience activation completes synchronously"), bInvalidExperienceCompleted);
	TestEqual(
		TEXT("Invalid experience activation reports InvalidRequest"),
		InvalidExperienceResult,
		ETerUIAsyncResult::InvalidRequest);
	Manager->DeactivateExperienceUI(INDEX_NONE);

	bool bVisibilityChanged = false;
	bool bReceivedVisibility = true;
	Manager->OnGameplayHUDVisibilityChanged().AddLambda(
		[&bVisibilityChanged, &bReceivedVisibility](bool bVisible)
		{
			bVisibilityChanged = true;
			bReceivedVisibility = bVisible;
		});
	Manager->SetGameplayHUDVisible(false);
	TestTrue(TEXT("HUD visibility change is broadcast"), bVisibilityChanged);
	TestFalse(TEXT("HUD visibility broadcast carries the new value"), bReceivedVisibility);
	TestFalse(TEXT("HUD visibility state is retained for late layouts"), Manager->IsGameplayHUDVisible());

	UTerUIExtensionData* ReleasedExtensionData = NewObject<UTerUIExtensionData>(Manager);
	bool bReleasedRequestCompleted = false;
	ETerUIAsyncResult ReleasedRequestResult = ETerUIAsyncResult::Succeeded;
	Manager->RegisterExtensionsFromData(
		TSoftObjectPtr<UTerUIExtensionData>(ReleasedExtensionData),
		FTerUIExtensionRegistrationCompleted::CreateLambda(
			[&bReleasedRequestCompleted, &ReleasedRequestResult](ETerUIAsyncResult Result)
			{
				bReleasedRequestCompleted = true;
				ReleasedRequestResult = Result;
			}));
	TestFalse(
		TEXT("Loaded extension remains pending until a policy can register it"),
		bReleasedRequestCompleted);
	TestEqual(
		TEXT("Explicit extension release succeeds"),
		Manager->UnregisterExtensionsFromData(
			TSoftObjectPtr<UTerUIExtensionData>(ReleasedExtensionData),
			true),
		ETerUIAsyncResult::Succeeded);
	TestTrue(TEXT("Explicit extension release completes its pending request"), bReleasedRequestCompleted);
	TestEqual(
		TEXT("Explicit extension release reports cancellation"),
		ReleasedRequestResult,
		ETerUIAsyncResult::Cancelled);

	UTerUIExtensionData* SharedExtensionData = NewObject<UTerUIExtensionData>(Manager);
	int32 SharedCompletionCount = 0;
	Manager->AcquireExtensionsFromData(
		TSoftObjectPtr<UTerUIExtensionData>(SharedExtensionData),
		FTerUIExtensionRegistrationCompleted::CreateLambda(
			[&SharedCompletionCount](ETerUIAsyncResult)
			{
				++SharedCompletionCount;
			}));
	Manager->AcquireExtensionsFromData(
		TSoftObjectPtr<UTerUIExtensionData>(SharedExtensionData),
		FTerUIExtensionRegistrationCompleted::CreateLambda(
			[&SharedCompletionCount](ETerUIAsyncResult)
			{
				++SharedCompletionCount;
			}));
	TestEqual(
		TEXT("Shared extension remains pending before policy initialization"),
		SharedCompletionCount,
		0);
	TestEqual(
		TEXT("First shared owner release preserves registration"),
		Manager->ReleaseExtensionsFromData(SharedExtensionData),
		ETerUIAsyncResult::Succeeded);
	TestEqual(
		TEXT("First shared owner release does not cancel waiters"),
		SharedCompletionCount,
		0);
	TestEqual(
		TEXT("Last shared owner release unregisters the extension"),
		Manager->ReleaseExtensionsFromData(SharedExtensionData),
		ETerUIAsyncResult::Succeeded);
	TestEqual(
		TEXT("Last shared owner release completes all waiters"),
		SharedCompletionCount,
		2);

	UTerUIExtensionData* ExtensionData = NewObject<UTerUIExtensionData>(Manager);
	bool bPendingRequestCompleted = false;
	ETerUIAsyncResult PendingRequestResult = ETerUIAsyncResult::Succeeded;
	Manager->RegisterExtensionsFromData(
		TSoftObjectPtr<UTerUIExtensionData>(ExtensionData),
		FTerUIExtensionRegistrationCompleted::CreateLambda(
			[&bPendingRequestCompleted, &PendingRequestResult](ETerUIAsyncResult Result)
			{
				bPendingRequestCompleted = true;
				PendingRequestResult = Result;
			}));
	TestFalse(
		TEXT("Loaded extension waits until a policy can register it"),
		bPendingRequestCompleted);

	Manager->ResetPolicy();
	TestTrue(TEXT("Reset completes pending extension requests"), bPendingRequestCompleted);
	TestEqual(
		TEXT("Reset reports cancellation"),
		PendingRequestResult,
		ETerUIAsyncResult::Cancelled);

	return true;
}

#endif
