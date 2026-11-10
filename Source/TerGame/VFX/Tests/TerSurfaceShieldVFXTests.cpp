#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "VFX/TerPlayerShieldVFXComponent.h"
#include "AbilitySystemComponent.h"
#include "AbilitySystem/TerPlayerAttributeSet.h"
#include "Combat/Component/TerPlayerDamageReceiverComponent.h"
#include "Combat/GAS/TerGameplayEffectContext.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/World.h"
#include "GameFramework/Character.h"
#include "Materials/MaterialInstanceDynamic.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTerSurfaceShieldVFXTest, "Ter.VFX.SurfaceShieldOrigins",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FTerSurfaceShieldVFXTest::RunTest(const FString& Parameters)
{
	UWorld* World = UWorld::CreateWorld(EWorldType::Game, false);
	ACharacter* Owner = World->SpawnActor<ACharacter>();
	USkeletalMeshComponent* Mesh = Owner->GetMesh();
	Mesh->SetSkeletalMeshAsset(LoadObject<USkeletalMesh>(nullptr,
		TEXT("/Game/GASP/Characters/UEFN_Mannequin/Meshes/SKM_UEFN_Mannequin.SKM_UEFN_Mannequin")));
	UMaterialInterface* Parent = LoadObject<UMaterialInterface>(nullptr,
		TEXT("/Game/Ter/VFX/Combat/PlayerShield/Materials/MI_TerPlayerShield_WaveReveal.MI_TerPlayerShield_WaveReveal"));
	if (!TestNotNull(TEXT("Authored surface material exists"), Parent))
	{
		World->DestroyWorld(false);
		return false;
	}
	Mesh->SetOverlayMaterial(Parent);
	USkeletalMesh* BlouseAsset = LoadObject<USkeletalMesh>(nullptr,
		TEXT("/Game/CyberPunk_SchoolGirl/Meshes/SK_Top_2.SK_Top_2"));
	if (!TestNotNull(TEXT("Player blouse supplies shield-covered surface points"), BlouseAsset))
	{
		World->DestroyWorld(false);
		return false;
	}
	auto* Blouse = NewObject<USkeletalMeshComponent>(Owner);
	Blouse->SetupAttachment(Mesh);
	Blouse->SetSkeletalMeshAsset(BlouseAsset);
	Blouse->SetOverlayMaterial(Parent);
	Blouse->RegisterComponent();
	Blouse->SetLeaderPoseComponent(Mesh);
	auto* AbilitySystem = NewObject<UAbilitySystemComponent>(Owner);
	AbilitySystem->RegisterComponent();
	AbilitySystem->InitAbilityActorInfo(Owner, Owner);
	AbilitySystem->AddAttributeSetSubobject(NewObject<UTerPlayerAttributeSet>(Owner));
	AbilitySystem->SetNumericAttributeBase(UTerPlayerAttributeSet::GetMaxHealthAttribute(), 100.0f);
	AbilitySystem->SetNumericAttributeBase(UTerPlayerAttributeSet::GetHealthAttribute(), 100.0f);
	AbilitySystem->SetNumericAttributeBase(UTerPlayerAttributeSet::GetMaxRegenerativeArmorAttribute(), 100.0f);
	AbilitySystem->SetNumericAttributeBase(UTerPlayerAttributeSet::GetRegenerativeArmorAttribute(), 100.0f);
	auto* Receiver = NewObject<UTerPlayerDamageReceiverComponent>(Owner);
	Receiver->RegisterComponent();
	auto* VFX = NewObject<UTerPlayerShieldVFXComponent>(Owner);
	VFX->SurfaceOverlayMaterial = Parent;
	VFX->RegisterComponent();
	VFX->InitializeWithAbilitySystem(AbilitySystem);
	auto* Material = Cast<UMaterialInstanceDynamic>(Mesh->GetOverlayMaterial());
	if (!TestNotNull(TEXT("One reusable overlay MID is installed"), Material))
	{
		World->DestroyWorld(false);
		return false;
	}
	FTerGameplayEffectContext Context;
	FHitResult Contact;
	Contact.ImpactPoint = Mesh->GetSocketLocation(TEXT("spine_03")) + FVector(15, 0, 0);
	Context.AddHitResult(Contact, true);
	FTerCombatHitData Hit;
	FTerDamageResolution Result;
	Result.bHadRegenerativeArmor = true;
	Result.RegenerativeArmorDamage = 1.0f;
	Result.DefenseResult = ETerDamageDefenseResult::Dodged;
	Receiver->OnCombatResolved.Broadcast(Context, Hit, Result);
	TestFalse(TEXT("Dodge leaves surface idle"), VFX->IsComponentTickEnabled());
	Result.DefenseResult = ETerDamageDefenseResult::PerfectGuard;
	for (const float ArmorDamage : { 0.0f, 1.0f })
	{
		Result.RegenerativeArmorDamage = ArmorDamage;
		Receiver->OnCombatResolved.Broadcast(Context, Hit, Result);
		TestFalse(TEXT("Perfect guard never starts shield absorption"), VFX->IsComponentTickEnabled());
		TestEqual(TEXT("Perfect guard does not restart the material clock"),
			Material->K2_GetScalarParameterValue(TEXT("AbsorbStartTime")), -10000.0f);
	}
	Result.RegenerativeArmorDamage = 1.0f;
	Result.DefenseResult = ETerDamageDefenseResult::None;
	Receiver->OnCombatResolved.Broadcast(Context, Hit, Result);
	const FLinearColor ContactOrigin = Material->K2_GetVectorParameterValue(TEXT("AbsorbOrigin"));
	TestTrue(TEXT("Normal shield damage starts at actual contact"), FVector(ContactOrigin).Equals(Contact.ImpactPoint, 0.01f));
	FTerGameplayEffectContext HeadContext;
	FHitResult HeadContact;
	HeadContact.ImpactPoint = Mesh->GetSocketLocation(TEXT("head"));
	HeadContext.AddHitResult(HeadContact, true);
	Receiver->OnCombatResolved.Broadcast(HeadContext, Hit, Result);
	const FVector HeadOrigin(Material->K2_GetVectorParameterValue(TEXT("AbsorbOrigin")));
	TestTrue(TEXT("Head contact without a trace bone starts a wave below the head on the blouse"),
		HeadOrigin.Z < HeadContact.ImpactPoint.Z - 1.0f && FVector::Dist(HeadOrigin, HeadContact.ImpactPoint) < 30.0f);
	for (const ETerDamageDefenseResult Defense : { ETerDamageDefenseResult::Guarded,
		ETerDamageDefenseResult::GuardBroken })
	{
		Result.DefenseResult = Defense;
		const bool bBreakingHit = Defense == ETerDamageDefenseResult::GuardBroken;
		Result.RegenerativeArmorDamage = bBreakingHit ? 1.0f : 0.0f;
		if (bBreakingHit)
		{
			AbilitySystem->SetNumericAttributeBase(UTerPlayerAttributeSet::GetRegenerativeArmorAttribute(), 0.0f);
		}
		Material->SetScalarParameterValue(TEXT("AbsorbStartTime"), -10000.0f);
		Receiver->OnCombatResolved.Broadcast(Context, Hit, Result);
		TestEqual(TEXT("Guard contact starts a wave even when the hit breaks the shield"),
			Material->K2_GetScalarParameterValue(TEXT("AbsorbStartTime")), static_cast<float>(World->GetTimeSeconds()));
		const FVector ExpectedOrigin = bBreakingHit ? FVector(Contact.ImpactPoint) : Mesh->GetSocketLocation(VFX->GuardOriginBone);
		TestTrue(TEXT("The breaking hit uses the contact point and an ordinary guard uses the sword hand"),
			FVector(Material->K2_GetVectorParameterValue(TEXT("AbsorbOrigin"))).Equals(ExpectedOrigin, 0.01f));
		TestEqual(TEXT("Only a hit that takes the shield to zero starts the fracture"),
			Material->K2_GetScalarParameterValue(TEXT("IsShieldBreak")), bBreakingHit ? 1.0f : 0.0f);
		TestTrue(TEXT("Repeated hits reuse the same MID"), Mesh->GetOverlayMaterial() == Material);
	}
	Owner->SetActorLocation(FVector(100, 25, 0));
	VFX->TickComponent(0.016f, LEVELTICK_All, nullptr);
	TestTrue(TEXT("Origin follows the animated mesh instead of remaining at the old world position"),
		FVector(Material->K2_GetVectorParameterValue(TEXT("AbsorbOrigin"))).Equals(FVector(Contact.ImpactPoint) + Owner->GetActorLocation(), 0.01f));
	TestEqual(TEXT("Starting full does not play restoration"),
		Material->K2_GetScalarParameterValue(TEXT("RestoreStartTime")), -10000.0f);
	Material->SetScalarParameterValue(TEXT("AbsorbStartTime"), -10000.0f);
	Result.bHadRegenerativeArmor = false;
	Result.RegenerativeArmorDamage = 0.0f;
	Receiver->OnCombatResolved.Broadcast(Context, Hit, Result);
	TestEqual(TEXT("Guarding with an already broken shield does not start another wave"),
		Material->K2_GetScalarParameterValue(TEXT("AbsorbStartTime")), -10000.0f);
	AbilitySystem->SetNumericAttributeBase(UTerPlayerAttributeSet::GetRegenerativeArmorAttribute(), 50.0f);
	TestEqual(TEXT("First positive recovery after break starts restoration"),
		Material->K2_GetScalarParameterValue(TEXT("RestoreStartTime")), static_cast<float>(World->GetTimeSeconds()));
	const float Bottom = Material->K2_GetVectorParameterValue(TEXT("RestoreBounds")).R;
	Owner->AddActorWorldOffset(FVector(0, 0, 30));
	VFX->TickComponent(0.016f, LEVELTICK_All, nullptr);
	TestEqual(TEXT("Restore height follows the character across all modular parts"),
		Material->K2_GetVectorParameterValue(TEXT("RestoreBounds")).R, Bottom + 30.0f);
	TestTrue(TEXT("Restoration reuses the hit MID"), Mesh->GetOverlayMaterial() == Material);
	Material->SetScalarParameterValue(TEXT("RestoreStartTime"), -10000.0f);
	AbilitySystem->SetNumericAttributeBase(UTerPlayerAttributeSet::GetRegenerativeArmorAttribute(), 100.0f);
	TestEqual(TEXT("Further recovery does not restart restoration"),
		Material->K2_GetScalarParameterValue(TEXT("RestoreStartTime")), -10000.0f);
	Material->SetScalarParameterValue(TEXT("RestoreStartTime"), World->GetTimeSeconds());
	AbilitySystem->SetNumericAttributeBase(UTerPlayerAttributeSet::GetRegenerativeArmorAttribute(), 0.0f);
	TestEqual(TEXT("Another shield break cancels restoration"),
		Material->K2_GetScalarParameterValue(TEXT("RestoreStartTime")), -10000.0f);
	VFX->UninitializeFromAbilitySystem();
	TestTrue(TEXT("Cleanup restores the authored overlay"), Mesh->GetOverlayMaterial() == Parent);
	TestFalse(TEXT("Cleanup disables tick"), VFX->IsComponentTickEnabled());
	World->DestroyWorld(false);
	return true;
}
#endif
