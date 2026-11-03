#if WITH_DEV_AUTOMATION_TESTS

#include "Animation/AnimMontage.h"
#include "AnimNotify_PlayNiagaraEffect.h"
#include "Misc/AutomationTest.h"
#include "NiagaraSystem.h"
#include "Player/Combat/Notify/TerAnimNotify_BurstNiagara.h"
#include "../../Player/Animation/TerBurstNiagaraNotifyEditorLibrary.h"
#include "UObject/UnrealType.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTerBurstNiagaraNotifyConversionTest,
	"Ter.Combat.BurstNiagaraNotifyConversion",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FTerBurstNiagaraNotifyConversionTest::RunTest(const FString& Parameters)
{
	UAnimMontage* Montage = NewObject<UAnimMontage>();
	Montage->SlotAnimTracks.SetNum(1);
	Montage->AnimNotifyTracks.SetNum(2);
	UAnimNotify_PlayNiagaraEffect* Source = NewObject<UAnimNotify_PlayNiagaraEffect>(Montage);
	Source->Template = NewObject<UNiagaraSystem>();
	Source->SocketName = TEXT("weapon_socket");
	Source->LocationOffset = FVector(12.0, -7.0, 31.0);
	Source->RotationOffset = FRotator(25.0, 70.0, -15.0);
	Source->Scale = FVector(0.5, 2.0, 3.0);
	Source->Attached = false;
	Source->bAbsoluteScale = true;
	Source->bShouldFireInEditor = false;

	FAnimNotifyEvent& Event = Montage->Notifies.AddDefaulted_GetRef();
	Event.Notify = Source;
	Event.NotifyName = TEXT("OriginalEffect");
	Event.Link(Montage, 0.375f);
	Event.TrackIndex = 1;
	Event.TriggerTimeOffset = 0.001f;
	Event.TriggerWeightThreshold = 0.25f;
	Event.NotifyTriggerChance = 0.8f;
	Event.Guid = FGuid::NewGuid();
	const FAnimNotifyEvent OriginalEvent = Event;
	FString Error;
	if (!TestTrue(TEXT("Built-in Niagara notify can be converted"),
		UTerBurstNiagaraNotifyEditorLibrary::ReplaceWithBurstNiagaraNotify(Montage, 0, Error)))
	{
		AddError(Error);
		return false;
	}

	const FAnimNotifyEvent& ConvertedEvent = Montage->Notifies[0];
	UTerAnimNotify_BurstNiagara* Converted = Cast<UTerAnimNotify_BurstNiagara>(ConvertedEvent.Notify);
	if (!TestNotNull(TEXT("Conversion creates a Burst Niagara notify"), Converted))
	{
		return false;
	}
	for (TFieldIterator<FProperty> Property(UAnimNotify_PlayNiagaraEffect::StaticClass()); Property; ++Property)
	{
		TestTrue(FString::Printf(TEXT("Preserves %s"), *Property->GetName()),
			Property->Identical_InContainer(Source, Converted));
	}
	TestEqual(TEXT("Notify count is unchanged"), Montage->Notifies.Num(), 1);
	TestEqual(TEXT("Trigger time is unchanged"), ConvertedEvent.GetTime(), OriginalEvent.GetTime());
	TestEqual(TEXT("Trigger offset is unchanged"), ConvertedEvent.TriggerTimeOffset, OriginalEvent.TriggerTimeOffset);
	TestEqual(TEXT("Track is unchanged"), ConvertedEvent.TrackIndex, OriginalEvent.TrackIndex);
	TestEqual(TEXT("Notify name is unchanged"), ConvertedEvent.NotifyName, OriginalEvent.NotifyName);
	TestTrue(TEXT("Notify GUID is unchanged"), ConvertedEvent.Guid == OriginalEvent.Guid);
	TestEqual(TEXT("Trigger weight is unchanged"), ConvertedEvent.TriggerWeightThreshold, OriginalEvent.TriggerWeightThreshold);
	TestEqual(TEXT("Trigger chance is unchanged"), ConvertedEvent.NotifyTriggerChance, OriginalEvent.NotifyTriggerChance);
	TestFalse(TEXT("Custom notifies are not converted again"),
		UTerBurstNiagaraNotifyEditorLibrary::ReplaceWithBurstNiagaraNotify(Montage, 0, Error));
	TestTrue(TEXT("Rejected conversion preserves the notify"), Montage->Notifies[0].Notify == Converted);
	TestFalse(TEXT("An invalid index is rejected"),
		UTerBurstNiagaraNotifyEditorLibrary::ReplaceWithBurstNiagaraNotify(Montage, 5, Error));
	return true;
}

#endif
