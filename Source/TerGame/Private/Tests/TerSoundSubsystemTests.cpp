#if WITH_DEV_AUTOMATION_TESTS

#include "Sound/TerSoundCatalog.h"
#include "Sound/TerSoundSubsystem.h"
#include "Engine/GameInstance.h"
#include "Misc/AutomationTest.h"
#include "NativeGameplayTags.h"
#include "Sound/SoundWave.h"
#include "UObject/GarbageCollection.h"
#include "UObject/StrongObjectPtr.h"

namespace TerSoundSubsystemTests
{
	UE_DEFINE_GAMEPLAY_TAG_STATIC(ParentTag, "Ter.Sound.Tests.Catalog");
	UE_DEFINE_GAMEPLAY_TAG_STATIC(ChildTag, "Ter.Sound.Tests.Catalog.Child");
	UE_DEFINE_GAMEPLAY_TAG_STATIC(OtherTag, "Ter.Sound.Tests.Other");

	struct FFixture
	{
		TStrongObjectPtr<UGameInstance> Instance{NewObject<UGameInstance>()};
		TStrongObjectPtr<UTerSoundSubsystem> Subsystem{NewObject<UTerSoundSubsystem>(Instance.Get())};
	};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FTerSoundCatalogScopesTest,
	"Ter.Sound.Catalog.ExactTagsAndBalancedScopes",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FTerSoundCatalogScopesTest::RunTest(const FString& Parameters)
{
	using namespace TerSoundSubsystemTests;
	FFixture Fixture;
	TStrongObjectPtr<UTerSoundCatalog> Catalog(NewObject<UTerSoundCatalog>());
	TStrongObjectPtr<USoundWave> Sound(NewObject<USoundWave>());
	Catalog->Sounds.Add(ParentTag, Sound.Get());

	TestTrue(TEXT("Loaded catalog registers"), Fixture.Subsystem->RegisterCatalog(Catalog.Get()));
	TestTrue(TEXT("Exact tag is registered"), Fixture.Subsystem->IsSoundRegistered(ParentTag));
	TestFalse(TEXT("Parent registration does not register a child tag"), Fixture.Subsystem->IsSoundRegistered(ChildTag));
	TestFalse(TEXT("Invalid tag is not registered"), Fixture.Subsystem->IsSoundRegistered(FGameplayTag()));
	TestTrue(TEXT("Second scope can register the same catalog"), Fixture.Subsystem->RegisterCatalog(Catalog.Get()));

	Fixture.Subsystem->UnregisterCatalog(Catalog.Get());
	TestTrue(TEXT("One remaining scope retains the mapping"), Fixture.Subsystem->IsSoundRegistered(ParentTag));
	Fixture.Subsystem->UnregisterCatalog(Catalog.Get());
	TestFalse(TEXT("Final scope removes the mapping"), Fixture.Subsystem->IsSoundRegistered(ParentTag));
	Fixture.Subsystem->UnregisterCatalog(Catalog.Get());
	TestFalse(TEXT("An extra unregister is harmless"), Fixture.Subsystem->IsSoundRegistered(ParentTag));
	TestTrue(TEXT("Released catalog can be registered again"), Fixture.Subsystem->RegisterCatalog(Catalog.Get()));
	Fixture.Subsystem->UnregisterCatalog(Catalog.Get());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FTerSoundCatalogAtomicRegistrationTest,
	"Ter.Sound.Catalog.AtomicRegistration",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FTerSoundCatalogAtomicRegistrationTest::RunTest(const FString& Parameters)
{
	using namespace TerSoundSubsystemTests;
	FFixture Fixture;
	TStrongObjectPtr<USoundWave> Sound(NewObject<USoundWave>());
	TStrongObjectPtr<UTerSoundCatalog> Original(NewObject<UTerSoundCatalog>());
	Original->Sounds.Add(ParentTag, Sound.Get());
	if (!TestTrue(TEXT("Original catalog registers"), Fixture.Subsystem->RegisterCatalog(Original.Get())))
	{
		return false;
	}

	TStrongObjectPtr<UTerSoundCatalog> Incoming(NewObject<UTerSoundCatalog>());
	Incoming->Sounds.Add(ChildTag, Sound.Get());
	Incoming->Sounds.Add(ParentTag, Sound.Get());
	AddExpectedError(TEXT("Cannot register sound catalog"), EAutomationExpectedErrorFlags::Contains, 4);
	TestFalse(TEXT("Duplicate tag in another catalog rejects the whole registration"), Fixture.Subsystem->RegisterCatalog(Incoming.Get()));
	TestFalse(TEXT("Duplicate failure publishes no unrelated tag"), Fixture.Subsystem->IsSoundRegistered(ChildTag));
	Fixture.Subsystem->UnregisterCatalog(Incoming.Get());
	TestTrue(TEXT("Rejected catalog cannot unregister the original mapping"), Fixture.Subsystem->IsSoundRegistered(ParentTag));

	Incoming->Sounds.Reset();
	Incoming->Sounds.Add(OtherTag, Sound.Get());
	Incoming->Sounds.Add(ChildTag, nullptr);
	TestFalse(TEXT("Null sound rejects the whole registration"), Fixture.Subsystem->RegisterCatalog(Incoming.Get()));
	TestFalse(TEXT("Null sound failure publishes no valid sibling"), Fixture.Subsystem->IsSoundRegistered(OtherTag));

	Incoming->Sounds.Remove(ChildTag);
	Incoming->Sounds.Add(FGameplayTag(), Sound.Get());
	TestFalse(TEXT("Invalid tag rejects the whole registration"), Fixture.Subsystem->RegisterCatalog(Incoming.Get()));
	TestFalse(TEXT("Invalid tag failure publishes no valid sibling"), Fixture.Subsystem->IsSoundRegistered(OtherTag));

	Incoming->Sounds.Reset();
	TestFalse(TEXT("Empty catalog is rejected"), Fixture.Subsystem->RegisterCatalog(Incoming.Get()));
	TestFalse(TEXT("Empty catalog failure publishes no tag"), Fixture.Subsystem->IsSoundRegistered(OtherTag));

	Incoming->Sounds.Add(OtherTag, Sound.Get());
	TestTrue(TEXT("Correcting a rejected catalog permits registration"), Fixture.Subsystem->RegisterCatalog(Incoming.Get()));
	Fixture.Subsystem->UnregisterCatalog(Incoming.Get());
	TestTrue(TEXT("Unregistering the second catalog preserves the first"), Fixture.Subsystem->IsSoundRegistered(ParentTag));
	Fixture.Subsystem->UnregisterCatalog(Original.Get());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FTerSoundCatalogLifetimeTest,
	"Ter.Sound.Catalog.LoadedSoundLifetime",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FTerSoundCatalogLifetimeTest::RunTest(const FString& Parameters)
{
	using namespace TerSoundSubsystemTests;
	FFixture Fixture;
	TStrongObjectPtr<UTerSoundCatalog> Catalog(NewObject<UTerSoundCatalog>());
	TStrongObjectPtr<USoundWave> Sound(NewObject<USoundWave>());
	TWeakObjectPtr<USoundWave> WeakSound(Sound.Get());
	Catalog->Sounds.Add(ParentTag, Sound.Get());
	if (!TestTrue(TEXT("First lifetime scope registers"), Fixture.Subsystem->RegisterCatalog(Catalog.Get()))
		|| !TestTrue(TEXT("Second lifetime scope registers"), Fixture.Subsystem->RegisterCatalog(Catalog.Get())))
	{
		return false;
	}

	TWeakObjectPtr<UTerSoundCatalog> WeakCatalog(Catalog.Get());
	Sound.Reset();
	Catalog.Reset();
	CollectGarbage(RF_NoFlags);
	TestTrue(TEXT("Registry retains the catalog after external ownership ends"), WeakCatalog.IsValid());
	TestTrue(TEXT("Registered catalog retains its hard-referenced sound"), WeakSound.IsValid());
	Fixture.Subsystem->UnregisterCatalog(WeakCatalog.Get());
	CollectGarbage(RF_NoFlags);
	TestTrue(TEXT("Remaining scope retains the loaded sound"), WeakSound.IsValid());
	Fixture.Subsystem->UnregisterCatalog(WeakCatalog.Get());
	CollectGarbage(RF_NoFlags);
	TestFalse(TEXT("Last scope releases the catalog without another owner"), WeakCatalog.IsValid());
	TestFalse(TEXT("Last scope releases the sound without another owner"), WeakSound.IsValid());
	TestFalse(TEXT("Released sound tag is no longer registered"), Fixture.Subsystem->IsSoundRegistered(ParentTag));
	return true;
}

#endif
