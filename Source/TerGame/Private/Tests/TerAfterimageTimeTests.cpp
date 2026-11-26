#if WITH_DEV_AUTOMATION_TESTS

#include "VFX/TerPlayerAfterimageComponent.h"
#include "VFX/TerAfterimagePreset.h"
#include "Player/Combat/Combo/Notify/State/TerAnimNotifyState_PlayerAfterimage.h"
#include "Player/Data/TerCharacterMovementProfile.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "Misc/AutomationTest.h"
#include "Misc/ScopeExit.h"
#include "NiagaraComponent.h"
#include "UObject/Package.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTerAfterimageTimeSettingsTest,
	"Ter.VFX.Afterimage.TimeSettings",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FTerAfterimageTimeSettingsTest::RunTest(const FString& Parameters)
{
	TestTrue(TEXT("New timing values default to world time"),
		FTerAfterimageSettings().SpawnTiming.Basis == ETerTimeBasis::World
		&& FTerAfterimageSettings().LifetimeTiming.Basis == ETerTimeBasis::World);
	auto* Notify = NewObject<UTerAnimNotifyState_PlayerAfterimage>();
	Notify->TimeBasis = ETerTimeBasis::Real;
	Notify->SpawnInterval = 9.0f;
	Notify->Lifetime = 8.0f;
	Notify->SpawnTiming = {0.125f, ETerTimeBasis::Player};
	Notify->LifetimeTiming = {0.75f, ETerTimeBasis::World};
	const FTerAfterimageSettings Settings = Notify->GetSettings();
	TestEqual(TEXT("Notify forwards the new interval instead of the legacy float"), Settings.SpawnTiming.Seconds, 0.125f);
	TestEqual(TEXT("Notify forwards the new lifetime instead of the legacy float"), Settings.LifetimeTiming.Seconds, 0.75f);
	TestTrue(TEXT("Notify retains independent clocks"),
		Settings.SpawnTiming.Basis == ETerTimeBasis::Player && Settings.LifetimeTiming.Basis == ETerTimeBasis::World);
	auto* Preset = NewObject<UTerAfterimagePreset>();
	Preset->Settings.SpawnTiming = {0.25f, ETerTimeBasis::Real};
	Preset->Settings.LifetimeTiming = {1.0f, ETerTimeBasis::Player};
	Notify->Preset = Preset;
	TestTrue(TEXT("Preset supplies both clocks when assigned"),
		Notify->GetSettings().SpawnTiming.Basis == ETerTimeBasis::Real
		&& Notify->GetSettings().LifetimeTiming.Basis == ETerTimeBasis::Player);
	auto* Profile = NewObject<UTerCharacterMovementProfile>();
	Profile->DashAfterimageSpawnInterval = 9.0f;
	Profile->DashAfterimageLifetime = 8.0f;
	Profile->DashAfterimageSpawnTiming = {0.125f, ETerTimeBasis::Real};
	Profile->DashAfterimageLifetimeTiming = {0.75f, ETerTimeBasis::Real};
	TestEqual(TEXT("Dash profile reads the new interval"), Profile->GetDashAfterimageSettings().SpawnTiming.Seconds, 0.125f);
	TestEqual(TEXT("Dash profile reads the new lifetime"), Profile->GetDashAfterimageSettings().LifetimeTiming.Seconds, 0.75f);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTerAfterimageTimeTest,
	"Ter.VFX.Afterimage.PlayerTime",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FTerAfterimageTimeTest::RunTest(const FString& Parameters)
{
	UWorld* World = UWorld::CreateWorld(EWorldType::Game, false);
	if (!TestNotNull(TEXT("Test world"), World)) return false;
	ON_SCOPE_EXIT
	{
		UPackage* Package = World->GetPackage();
		World->DestroyWorld(false);
		Package->SetDirtyFlag(false);
	};
	AActor* Owner = World->SpawnActor<AActor>();
	if (!TestNotNull(TEXT("Afterimage owner"), Owner)) return false;
	auto* Component = NewObject<UTerPlayerAfterimageComponent>(Owner);
	Owner->AddInstanceComponent(Component);
	Component->RegisterComponent();
	Component->SetComponentTickEnabled(true);
	Owner->CustomTimeDilation = 4.0f;
	auto* Time = World->GetSubsystem<UTerTimeControlSubsystem>();
	if (!TestNotNull(TEXT("Shared time subsystem"), Time)) return false;
	World->TimeSeconds = 100.0;
	World->RealTimeSeconds = 200.0;
	Time->SetTimePlayer(Owner);
	World->TimeSeconds = 100.25;
	World->RealTimeSeconds = 201.0;
	TestEqual(TEXT("Afterimage player time compensates for global slow motion"),
		Component->GetAfterimageTime(ETerTimeBasis::Player), 1.0);
	Owner->CustomTimeDilation = 2.0f;
	World->TimeSeconds = 100.5;
	World->RealTimeSeconds = 202.0;
	TestEqual(TEXT("Active snapshots follow changing player dilation"),
		Component->GetAfterimageTime(ETerTimeBasis::Player), 1.5);
	World->RealTimeSeconds = 204.0;
	TestEqual(TEXT("Paused world does not age player snapshots"),
		Component->GetAfterimageTime(ETerTimeBasis::Player), 1.5);

	auto* Mesh = NewObject<UStaticMeshComponent>(Owner);
	Mesh->RegisterComponent();
	FTerAfterimagePart Part;
	Part.Mesh = Mesh;
	Part.bActive = true;
	FTerAfterimageSlot Slot;
	Slot.TimeBasis = ETerTimeBasis::Player;
	Slot.SpawnTime = 0.5;
	TestTrue(TEXT("A player-time mesh snapshot remains active"), Component->UpdatePart(Part, Slot, 100.5));
	const auto& Data = Mesh->GetCustomPrimitiveData().Data;
	if (!TestTrue(TEXT("Material clock offset was written"), Data.IsValidIndex(0))) return false;
	TestEqual(TEXT("World material Time sees the same age as the player clock"), Data[0], 99.5f);
	Slot.TimeBasis = ETerTimeBasis::World;
	Mesh->SetCustomPrimitiveDataFloat(0, 100.0f);
	Component->UpdatePart(Part, Slot, 100.5);
	TestEqual(TEXT("World-time snapshots retain their authored material start"),
		Mesh->GetCustomPrimitiveData().Data[0], 100.0f);

	World->DeltaTimeSeconds = 0.25f;
	World->DeltaRealTimeSeconds = 1.0f;
	AActor* EffectOwner = World->SpawnActor<AActor>();
	if (!TestNotNull(TEXT("Detached effect owner"), EffectOwner)) return false;
	EffectOwner->CustomTimeDilation = 1.0f;
	auto* Niagara = NewObject<UNiagaraComponent>(EffectOwner);
	TestEqual(TEXT("Niagara follows the source player's clock across different owners"),
		Component->GetNiagaraTimeDilation(Niagara, ETerTimeBasis::Player), 2.0f);
	TestEqual(TEXT("Real-time Niagara retains its world-dilation compensation"),
		Component->GetNiagaraTimeDilation(Niagara, ETerTimeBasis::Real), 4.0f);
	EffectOwner->CustomTimeDilation = 2.0f;
	TestEqual(TEXT("Niagara owner dilation is accounted for once"),
		Component->GetNiagaraTimeDilation(Niagara, ETerTimeBasis::Player), 1.0f);

	// Afterimage owners share the designated player's clock.
	auto* OtherComponent = NewObject<UTerPlayerAfterimageComponent>(EffectOwner);
	EffectOwner->AddInstanceComponent(OtherComponent);
	OtherComponent->RegisterComponent();
	EffectOwner->CustomTimeDilation = 8.0f;
	TestEqual(TEXT("Different owners share designated player time"),
		OtherComponent->GetAfterimageTime(ETerTimeBasis::Player), 1.5);
	TestEqual(TEXT("Niagara uses designated player across afterimage owners"),
		OtherComponent->GetNiagaraTimeDilation(Niagara, ETerTimeBasis::Player), 0.25f);
	Component->SetComponentTickEnabled(false);
	World->TimeSeconds = 100.75;
	Time->Tick(0.25f);
	TestEqual(TEXT("Shared time advances while afterimages are idle"),
		Component->GetAfterimageTime(ETerTimeBasis::Player), 2.0);
	Component->ResetAfterimages();
	TestEqual(TEXT("Reset preserves shared time"), Component->GetAfterimageTime(ETerTimeBasis::Player), 2.0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTerAfterimageSplitTimeTest,
	"Ter.VFX.Afterimage.SplitTiming",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FTerAfterimageSplitTimeTest::RunTest(const FString& Parameters)
{
	UWorld* World = UWorld::CreateWorld(EWorldType::EditorPreview, false);
	if (!TestNotNull(TEXT("Test world"), World)) return false;
	ON_SCOPE_EXIT
	{
		UPackage* Package = World->GetPackage();
		World->DestroyWorld(false);
		Package->SetDirtyFlag(false);
	};
	AActor* Owner = World->SpawnActor<AActor>();
	if (!TestNotNull(TEXT("Afterimage owner"), Owner)) return false;
	auto* Mesh = NewObject<USkeletalMeshComponent>(Owner);
	Owner->AddInstanceComponent(Mesh);
	Mesh->RegisterComponent();
	auto* Component = NewObject<UTerPlayerAfterimageComponent>(Owner);
	Owner->AddInstanceComponent(Component);
	Component->RegisterComponent();
	Component->SourceMesh = Mesh;
	FTerAfterimageSettings Settings;
	Settings.SpawnInterval = -1.0f;
	Settings.Lifetime = -1.0f;
	Settings.TimeBasis = ETerTimeBasis::Real;
	Settings.SpawnTiming = {0.125f, ETerTimeBasis::Player};
	Settings.LifetimeTiming = {0.75f, ETerTimeBasis::World};
	if (!TestTrue(TEXT("New values work even when legacy values are invalid"),
		Component->PlayAfterimagesWithSettings(0.5f, false, Settings))) return false;
	const FTerAfterimageWindow& Window = Component->Windows.Last();
	TestTrue(TEXT("Emission and lifetime retain their separate clocks"),
		Window.SpawnTimeBasis == ETerTimeBasis::Player && Window.LifetimeTimeBasis == ETerTimeBasis::World);
	TestEqual(TEXT("Window uses the new interval"), Window.SpawnInterval, 0.125f);
	TestEqual(TEXT("Window uses the new lifetime"), Window.Lifetime, 0.75f);
	TestEqual(TEXT("Request duration uses the emission clock"), Window.EndTime - Window.NextSpawnTime, 0.5);
	if (!TestTrue(TEXT("Explicit real-time calls are still supported"),
		Component->PlayAfterimagesWithSettings(0.5f, true, Settings))) return false;
	TestTrue(TEXT("Explicit real-time calls override both clocks"),
		Component->Windows.Last().SpawnTimeBasis == ETerTimeBasis::Real
		&& Component->Windows.Last().LifetimeTimeBasis == ETerTimeBasis::Real);
	Settings.SpawnTiming.Seconds = 0.0f;
	TestFalse(TEXT("Zero new interval is rejected"), Component->BeginSettingsWindow(Owner, Settings));
	Settings.SpawnTiming.Seconds = 0.125f;
	Settings.LifetimeTiming.Seconds = -1.0f;
	TestFalse(TEXT("Negative new lifetime is rejected"), Component->BeginSettingsWindow(Owner, Settings));
	return true;
}

#endif
