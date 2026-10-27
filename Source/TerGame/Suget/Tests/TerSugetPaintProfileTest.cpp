#if WITH_DEV_AUTOMATION_TESTS && WITH_EDITOR
#include "Suget/Customization/TerSugetPaintComponent.h"
#include "Suget/Customization/TerSugetPaintProfileSubsystem.h"
#include "Engine/GameInstance.h"
#include "Misc/AutomationTest.h"

struct FTerSugetPaintProfileTestAccess
{
	static void Complete(UTerSugetPaintProfileSubsystem& Profile, USaveGame* Saved)
	{
		Profile.HandleLoadCompleted(UTerSugetPaintProfileSubsystem::GetSlotName(), 0, Saved);
	}
};

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTerSugetPaintProfileTest, "Ter.Suget.PaintProfile.CacheAndLifetime",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FTerSugetPaintProfileTest::RunTest(const FString& Parameters)
{
	// Do not initialize these subsystems: simulate completion without touching the user's save file.
	UGameInstance* GameInstance = NewObject<UGameInstance>();
	auto* Profile = NewObject<UTerSugetPaintProfileSubsystem>(GameInstance);
	const int32 PixelCount = UTerSugetPaintComponent::TextureSize * UTerSugetPaintComponent::TextureSize;
	auto* VersionOne = NewObject<UTerSugetPaintSaveGame>();
	VersionOne->Version = 1;
	VersionOne->PositivePixels.Init(FColor::Red, PixelCount);
	VersionOne->NegativePixels.Init(FColor::Blue, PixelCount);
	int32 Notifications = 0;
	const UTerSugetPaintSaveGame* FirstConsumer = nullptr;
	const UTerSugetPaintSaveGame* SecondConsumer = nullptr;
	Profile->OnReady.AddLambda([&](const UTerSugetPaintSaveGame* Saved) { ++Notifications; FirstConsumer = Saved; });
	Profile->OnReady.AddLambda([&](const UTerSugetPaintSaveGame* Saved) { ++Notifications; SecondConsumer = Saved; });
	TestFalse(TEXT("Not ready before completion"), Profile->IsReady());
	FTerSugetPaintProfileTestAccess::Complete(*Profile, VersionOne);
	TestTrue(TEXT("Ready after completion"), Profile->IsReady());
	TestEqual(TEXT("Both waiting consumers notified"), Notifications, 2);
	TestTrue(TEXT("Consumers share the loaded profile"), FirstConsumer == VersionOne && SecondConsumer == VersionOne);
	TestTrue(TEXT("Later consumers reuse cache"), Profile->GetProfile() == VersionOne);
	TestEqual(TEXT("Version-one visor normalized"), VersionOne->VisorPixels.Num(), PixelCount);
	TestEqual(TEXT("Version-one visor remains blank"), VersionOne->VisorPixels[0], FColor(0, 0, 0, 0));
	TestEqual(TEXT("Body data preserved"), VersionOne->PositivePixels[0], FColor::Red);
	FTerSugetPaintProfileTestAccess::Complete(*Profile, nullptr);
	TestTrue(TEXT("Duplicate completion cannot replace cache"), Profile->GetProfile() == VersionOne);
	TestEqual(TEXT("No duplicate notification"), Notifications, 2);

	auto* VersionTwo = NewObject<UTerSugetPaintSaveGame>();
	VersionTwo->PositivePixels = VersionOne->PositivePixels;
	VersionTwo->NegativePixels = VersionOne->NegativePixels;
	VersionTwo->VisorPixels.Init(FColor::Green, PixelCount);
	Profile->CacheSavedProfile(VersionTwo);
	TestTrue(TEXT("Successful-save snapshot replaces cache"), Profile->GetProfile() == VersionTwo);
	TestEqual(TEXT("Version-two visor preserved"), Profile->GetProfile()->VisorPixels[0], FColor::Green);
	TestEqual(TEXT("Saving does not overwrite existing consumers through an event"), Notifications, 2);
	Profile->Deinitialize();
	TestFalse(TEXT("Shutdown clears readiness"), Profile->IsReady());
	TestTrue(TEXT("Shutdown releases snapshot"), Profile->GetProfile() == nullptr);

	auto* PendingShutdown = NewObject<UTerSugetPaintProfileSubsystem>(GameInstance);
	PendingShutdown->OnReady.AddLambda([&](const UTerSugetPaintSaveGame*) { ++Notifications; });
	PendingShutdown->Deinitialize();
	FTerSugetPaintProfileTestAccess::Complete(*PendingShutdown, VersionTwo);
	TestFalse(TEXT("Completion after shutdown ignored"), PendingShutdown->IsReady());
	TestTrue(TEXT("Late callback retains no snapshot"), PendingShutdown->GetProfile() == nullptr);
	TestEqual(TEXT("Late callback not delivered"), Notifications, 2);

	auto* Missing = NewObject<UTerSugetPaintProfileSubsystem>(GameInstance);
	FTerSugetPaintProfileTestAccess::Complete(*Missing, nullptr);
	TestTrue(TEXT("Missing/failed file resolves readiness"), Missing->IsReady());
	TestTrue(TEXT("Missing/failed file uses defaults"), Missing->GetProfile() == nullptr);
	auto* Unsupported = NewObject<UTerSugetPaintSaveGame>();
	Unsupported->Version = 99;
	auto* Invalid = NewObject<UTerSugetPaintProfileSubsystem>(GameInstance);
	FTerSugetPaintProfileTestAccess::Complete(*Invalid, Unsupported);
	TestTrue(TEXT("Unsupported version resolves readiness"), Invalid->IsReady());
	TestTrue(TEXT("Unsupported version rejected"), Invalid->GetProfile() == nullptr);
	auto* InvalidSize = NewObject<UTerSugetPaintProfileSubsystem>(GameInstance);
	Unsupported->Version = 2;
	FTerSugetPaintProfileTestAccess::Complete(*InvalidSize, Unsupported);
	TestTrue(TEXT("Wrong body dimensions rejected"), InvalidSize->GetProfile() == nullptr);
	VersionTwo->VisorPixels.Reset();
	auto* InvalidVisor = NewObject<UTerSugetPaintProfileSubsystem>(GameInstance);
	FTerSugetPaintProfileTestAccess::Complete(*InvalidVisor, VersionTwo);
	TestTrue(TEXT("Version-two body survives invalid visor"), InvalidVisor->GetProfile() == VersionTwo);
	TestEqual(TEXT("Invalid version-two visor normalized"), VersionTwo->VisorPixels.Num(), PixelCount);
	TestEqual(TEXT("Invalid version-two visor blank"), VersionTwo->VisorPixels[0], FColor(0, 0, 0, 0));
	return true;
}
#endif
