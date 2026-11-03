#if WITH_DEV_AUTOMATION_TESTS

#include "Combat/TerCombatGameplayTags.h"
#include "Misc/AutomationTest.h"
#include "Player/Combat/AttackArea/TerAnimNotifyState_AttackArea.h"
#include "Player/Combat/Data/TerAttackDataVersion.h"
#include "Player/Combat/Data/TerAttackMotionData.h"
#include "Serialization/MemoryReader.h"
#include "Serialization/MemoryWriter.h"
#include "Serialization/CustomVersion.h"
#include "Serialization/ObjectAndNameAsStringProxyArchive.h"
#include "UObject/UnrealType.h"

namespace TerAttackSettingsTests
{
	void RoundTrip(UObject& Source, UObject& Target, int32 Version)
	{
		TArray<uint8> Bytes;
		FMemoryWriter Writer(Bytes, true);
		FObjectAndNameAsStringProxyArchive Save(Writer, false);
		Save.SetShouldSkipUpdateCustomVersion(true);
		Save.SetCustomVersion(FTerAttackDataVersion::GUID, FMath::Max(0, Version), TEXT("TerAttackDataVersion"));
		Source.Serialize(Save);

		FMemoryReader Reader(Bytes, true);
		FObjectAndNameAsStringProxyArchive Load(Reader, false);
		Load.SetCustomVersions(Version < 0 ? FCustomVersionContainer() : Save.GetCustomVersions());
		Target.Serialize(Load);
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTerAttackDamageSettingsMigrationTest,
	"Ter.Combat.AttackSettings.DamageMigration",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FTerAttackDamageSettingsMigrationTest::RunTest(const FString& Parameters)
{
	UTerAttackMotionData* Source = NewObject<UTerAttackMotionData>();
	FFloatProperty* Damage = FindFProperty<FFloatProperty>(Source->GetClass(), TEXT("DamageMultiplier"));
	FFloatProperty* PoiseDamage = FindFProperty<FFloatProperty>(Source->GetClass(), TEXT("PoiseDamageMultiplier"));
	FStructProperty* Reaction = FindFProperty<FStructProperty>(Source->GetClass(), TEXT("ReactionStage"));
	if (!TestNotNull(TEXT("Legacy damage property exists"), Damage) ||
		!TestNotNull(TEXT("Legacy Poise damage property exists"), PoiseDamage) ||
		!TestNotNull(TEXT("Legacy reaction property exists"), Reaction))
	{
		return false;
	}
	Damage->SetPropertyValue_InContainer(Source, 2.75f);
	PoiseDamage->SetPropertyValue_InContainer(Source, 0.65f);
	*Reaction->ContainerPtrToValuePtr<FGameplayTag>(Source) = TerCombatGameplayTags::Reaction_Falldown;
	Source->PoiseMultiplier = 0.3f;

	UTerAttackMotionData* Loaded = NewObject<UTerAttackMotionData>();
	TerAttackSettingsTests::RoundTrip(*Source, *Loaded, -1);
	TestEqual(TEXT("Legacy health multiplier migrates"), Loaded->DamageSettings.DamageMultiplier, 2.75f);
	TestEqual(TEXT("Legacy outgoing Poise multiplier migrates"), Loaded->DamageSettings.PoiseDamageMultiplier, 0.65f);
	TestTrue(TEXT("Legacy reaction migrates"), Loaded->DamageSettings.ReactionStage == TerCombatGameplayTags::Reaction_Falldown);
	TestEqual(TEXT("Incoming Poise multiplier stays separate"), Loaded->PoiseMultiplier, 0.3f);

	Loaded->DamageSettings.DamageMultiplier = 4.0f;
	Loaded->DamageSettings.PoiseDamageMultiplier = 0.8f;
	Loaded->DamageSettings.ReactionStage = TerCombatGameplayTags::Reaction_None;
	UTerAttackMotionData* Reloaded = NewObject<UTerAttackMotionData>();
	TerAttackSettingsTests::RoundTrip(*Loaded, *Reloaded, FTerAttackDataVersion::LatestVersion);
	TestEqual(TEXT("Resave preserves edited damage"), Reloaded->DamageSettings.DamageMultiplier, 4.0f);
	TestEqual(TEXT("Resave preserves edited Poise damage"), Reloaded->DamageSettings.PoiseDamageMultiplier, 0.8f);
	TestTrue(TEXT("Resave preserves explicit no reaction"), Reloaded->DamageSettings.ReactionStage == TerCombatGameplayTags::Reaction_None);
	const UTerAttackMotionData* RuntimeCopy = Loaded->CreateRuntimeCopy(GetTransientPackage());
	TestEqual(TEXT("Runtime duplication keeps new settings"), RuntimeCopy->DamageSettings.DamageMultiplier, 4.0f);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTerAttackAreaSettingsMigrationTest,
	"Ter.Combat.AttackSettings.AreaMigration",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FTerAttackAreaSettingsMigrationTest::RunTest(const FString& Parameters)
{
	UTerAnimNotifyState_AttackArea* Source = NewObject<UTerAnimNotifyState_AttackArea>();
	FEnumProperty* Shape = FindFProperty<FEnumProperty>(Source->GetClass(), TEXT("Shape"));
	FFloatProperty* Radius = FindFProperty<FFloatProperty>(Source->GetClass(), TEXT("Radius"));
	FStructProperty* Size = FindFProperty<FStructProperty>(Source->GetClass(), TEXT("BoxSize"));
	FStructProperty* Rotation = FindFProperty<FStructProperty>(Source->GetClass(), TEXT("LocalRotation"));
	if (!TestNotNull(TEXT("Legacy shape property exists"), Shape) ||
		!TestNotNull(TEXT("Legacy radius property exists"), Radius) ||
		!TestNotNull(TEXT("Legacy size property exists"), Size) ||
		!TestNotNull(TEXT("Legacy rotation property exists"), Rotation))
	{
		return false;
	}
	Shape->GetUnderlyingProperty()->SetIntPropertyValue(Shape->ContainerPtrToValuePtr<void>(Source),
		static_cast<uint64>(ETerAttackAreaShape::Box));
	Radius->SetPropertyValue_InContainer(Source, 157.0f);
	*Size->ContainerPtrToValuePtr<FVector>(Source) = FVector(80.0, 260.0, 140.0);
	Source->LocalOffset = FVector(25.0, 10.0, 45.0);
	*Rotation->ContainerPtrToValuePtr<FRotator>(Source) = FRotator(0.0, 35.0, 0.0);
	Source->bFollowSocket = true;
	Source->bRepeatHits = true;
	Source->RehitInterval = 0.4f;
	Source->CollisionProfile.Name = TEXT("PlayerAttack");

	UTerAnimNotifyState_AttackArea* Loaded = NewObject<UTerAnimNotifyState_AttackArea>();
	TerAttackSettingsTests::RoundTrip(*Source, *Loaded, -1);
	TestTrue(TEXT("Legacy shape migrates"), Loaded->AreaShape.Shape == ETerAttackAreaShape::Box);
	TestEqual(TEXT("Legacy radius migrates"), Loaded->AreaShape.Radius, 157.0f);
	TestTrue(TEXT("Full box dimensions migrate"), Loaded->AreaShape.BoxSize.Equals(FVector(80.0, 260.0, 140.0)));
	TestTrue(TEXT("Placement is preserved"), Loaded->LocalOffset.Equals(Source->LocalOffset));
	TestTrue(TEXT("Rotation migrates"), Loaded->AreaShape.LocalRotation.Equals(FRotator(0.0, 35.0, 0.0)));
	TestTrue(TEXT("Socket following is preserved"), Loaded->bFollowSocket);
	TestTrue(TEXT("Repeat hits are preserved"), Loaded->bRepeatHits);
	TestEqual(TEXT("Rehit interval is preserved"), Loaded->RehitInterval, 0.4f);
	TestTrue(TEXT("Collision profile is preserved"), Loaded->CollisionProfile.Name == TEXT("PlayerAttack"));

	Loaded->AreaShape.Shape = ETerAttackAreaShape::Sphere;
	Loaded->AreaShape.Radius = 220.0f;
	Loaded->AreaShape.BoxSize = FVector(50.0, 70.0, 90.0);
	UTerAnimNotifyState_AttackArea* Reloaded = NewObject<UTerAnimNotifyState_AttackArea>();
	TerAttackSettingsTests::RoundTrip(*Loaded, *Reloaded, FTerAttackDataVersion::LatestVersion);
	TestTrue(TEXT("Resave preserves edited shape"), Reloaded->AreaShape.Shape == ETerAttackAreaShape::Sphere);
	TestEqual(TEXT("Resave preserves edited radius"), Reloaded->AreaShape.Radius, 220.0f);
	TestTrue(TEXT("Resave preserves edited size"), Reloaded->AreaShape.BoxSize.Equals(FVector(50.0, 70.0, 90.0)));
	const UTerAnimNotifyState_AttackArea* Copy = DuplicateObject(Loaded, GetTransientPackage());
	TestEqual(TEXT("Notify duplication keeps new settings"), Copy->AreaShape.Radius, 220.0f);
	return true;
}

#endif
