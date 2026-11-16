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
		TEXT("/Game/Ter/VFX/Combat/PlayerShield/Materials/MI_TerPlayerShield.MI_TerPlayerShield"));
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
	Blouse->SetOverlayMaterial(Parent, true, 0);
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
	TestNull(TEXT("Mesh-wide overlay is detached at initialization"), Mesh->GetOverlayMaterial());
	TestNull(TEXT("Slot overlay is detached at initialization"), Blouse->GetOverlayMaterial(true, 0));
	TestFalse(TEXT("Idle surface does not tick"), VFX->IsComponentTickEnabled());
	const auto AdvanceSurfaceTime = [World, VFX](float Seconds)
	{
		World->TimeSeconds += Seconds;
		if (VFX->IsComponentTickEnabled()) VFX->TickComponent(Seconds, LEVELTICK_All, nullptr);
	};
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
		TestNull(TEXT("Perfect guard leaves the overlay detached"), Mesh->GetOverlayMaterial());
	}
	Result.RegenerativeArmorDamage = 1.0f;
	Result.DefenseResult = ETerDamageDefenseResult::None;
	Receiver->OnCombatResolved.Broadcast(Context, Hit, Result);
	auto* Material = Cast<UMaterialInstanceDynamic>(Mesh->GetOverlayMaterial());
	if (!TestNotNull(TEXT("Shield contact attaches the overlay MID"), Material))
	{
		World->DestroyWorld(false);
		return false;
	}
	TestTrue(TEXT("Mesh and slot overlays share the MID"), Blouse->GetOverlayMaterial(true, 0) == Material);
	TestEqual(TEXT("A full shield starts with a normalized gauge ratio of one"),
		Material->K2_GetScalarParameterValue(TEXT("ShieldGaugeRatio")), 1.0f);
	AbilitySystem->SetNumericAttributeBase(UTerPlayerAttributeSet::GetRegenerativeArmorAttribute(), 50.0f);
	TestEqual(TEXT("The shield material receives the remaining gauge ratio"),
		Material->K2_GetScalarParameterValue(TEXT("ShieldGaugeRatio")), 0.5f);
	AbilitySystem->SetNumericAttributeBase(UTerPlayerAttributeSet::GetMaxRegenerativeArmorAttribute(), 125.0f);
	TestEqual(TEXT("Changing the maximum gauge updates the ratio"),
		Material->K2_GetScalarParameterValue(TEXT("ShieldGaugeRatio")), 0.4f);
	AbilitySystem->SetNumericAttributeBase(UTerPlayerAttributeSet::GetMaxRegenerativeArmorAttribute(), 100.0f);
	AbilitySystem->SetNumericAttributeBase(UTerPlayerAttributeSet::GetRegenerativeArmorAttribute(), 100.0f);
	const FLinearColor ContactOrigin = Material->K2_GetVectorParameterValue(TEXT("AbsorbOrigin"));
	TestTrue(TEXT("Normal shield damage starts at actual contact"), FVector(ContactOrigin).Equals(Contact.ImpactPoint, 0.01f));
	FTerGameplayEffectContext HeadContext;
	FHitResult HeadContact;
	HeadContact.ImpactPoint = Mesh->GetSocketLocation(TEXT("head"));
	HeadContext.AddHitResult(HeadContact, true);
	Receiver->OnCombatResolved.Broadcast(HeadContext, Hit, Result);
	const FVector HeadOrigin(Material->K2_GetVectorParameterValue(TEXT("AbsorbOrigin_2")));
	TestTrue(TEXT("Head contact without a trace bone starts a wave below the head on the blouse"),
		HeadOrigin.Z < HeadContact.ImpactPoint.Z - 1.0f && FVector::Dist(HeadOrigin, HeadContact.ImpactPoint) < 30.0f);
	TestEqual(TEXT("A second contact keeps the first wave's origin"),
		Material->K2_GetVectorParameterValue(TEXT("AbsorbOrigin")), ContactOrigin);
	AdvanceSurfaceTime(10.0f);
	Material->SetScalarParameterValue(TEXT("AbsorbDuration"), 0.15f);
	Material->SetScalarParameterValue(TEXT("BreakDuration"), 0.15f);
	Material->SetScalarParameterValue(TEXT("RestoreDuration"), 0.50f);
	Material->SetScalarParameterValue(TEXT("RestoreFadeDuration"), 0.10f);
	VFX->PlaySurfaceShieldHit(Contact.ImpactPoint, false);
	AdvanceSurfaceTime(0.03f);
	VFX->PlaySurfaceShieldHit(Contact.ImpactPoint, true);
	const float GuardStart = Material->K2_GetScalarParameterValue(TEXT("AbsorbStartTime_2"));
	AdvanceSurfaceTime(0.03f);
	const FVector ThirdOrigin = Contact.ImpactPoint + FVector(0, 5, 0);
	VFX->PlaySurfaceShieldHit(ThirdOrigin, false);
	const float ThirdStart = Material->K2_GetScalarParameterValue(TEXT("AbsorbStartTime_3"));
	AdvanceSurfaceTime(0.03f);
	const FVector FourthOrigin = Contact.ImpactPoint + FVector(0, 0, 5);
	VFX->PlaySurfaceShieldHit(FourthOrigin, false);
	TestTrue(TEXT("A fourth wave replaces the oldest slot"),
		FVector(Material->K2_GetVectorParameterValue(TEXT("AbsorbOrigin"))).Equals(FourthOrigin, 0.01f));
	TestEqual(TEXT("A later normal hit preserves the earlier guard palette"),
		Material->K2_GetScalarParameterValue(TEXT("IsGuardImpact_2")), 1.0f);
	TestEqual(TEXT("Replacing the oldest wave preserves the guard start time"),
		Material->K2_GetScalarParameterValue(TEXT("AbsorbStartTime_2")), GuardStart);
	TestEqual(TEXT("Replacing the oldest wave preserves the third start time"),
		Material->K2_GetScalarParameterValue(TEXT("AbsorbStartTime_3")), ThirdStart);
	AdvanceSurfaceTime(0.10f);
	TestEqual(TEXT("The guard slot clears when its own wave expires"),
		Material->K2_GetScalarParameterValue(TEXT("AbsorbStartTime_2")), -10000.0f);
	TestTrue(TEXT("The remaining waves keep the same overlay attached"), Mesh->GetOverlayMaterial() == Material);
	AdvanceSurfaceTime(0.30f);
	TestNull(TEXT("Hit expiry detaches the mesh overlay"), Mesh->GetOverlayMaterial());
	TestNull(TEXT("Hit expiry detaches the slot overlay"), Blouse->GetOverlayMaterial(true, 0));
	TestFalse(TEXT("Hit expiry stops ticking"), VFX->IsComponentTickEnabled());
	VFX->RestoreOriginSocket = TEXT("hand_l");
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
	const FLinearColor ShutdownOriginAndRadius = Material->K2_GetVectorParameterValue(TEXT("RestoreOriginAndRadius"));
	TestTrue(TEXT("The shutdown tracks the configured restore socket independently of the fracture"),
		FVector(ShutdownOriginAndRadius).Equals(Mesh->GetSocketLocation(VFX->RestoreOriginSocket), 0.01f));
	TestTrue(TEXT("The shutdown starts outside the shielded mesh"),
		ShutdownOriginAndRadius.A >= FVector::Dist(Mesh->GetSocketLocation(TEXT("foot_r")), FVector(ShutdownOriginAndRadius)));
	TestEqual(TEXT("Starting full does not play restoration"),
		Material->K2_GetScalarParameterValue(TEXT("RestoreStartTime")), -10000.0f);
	Material->SetScalarParameterValue(TEXT("AbsorbStartTime"), -10000.0f);
	Result.bHadRegenerativeArmor = false;
	Result.RegenerativeArmorDamage = 0.0f;
	Receiver->OnCombatResolved.Broadcast(Context, Hit, Result);
	TestEqual(TEXT("Guarding with an already broken shield does not start another wave"),
		Material->K2_GetScalarParameterValue(TEXT("AbsorbStartTime")), -10000.0f);
	AdvanceSurfaceTime(0.30f);
	TestNull(TEXT("Break expiry detaches the mesh overlay"), Mesh->GetOverlayMaterial());
	TestNull(TEXT("Break expiry detaches the slot overlay"), Blouse->GetOverlayMaterial(true, 0));
	Receiver->OnCombatResolved.Broadcast(Context, Hit, Result);
	TestNull(TEXT("A guard after break expiry does not attach the overlay"), Mesh->GetOverlayMaterial());
	AbilitySystem->SetNumericAttributeBase(UTerPlayerAttributeSet::GetRegenerativeArmorAttribute(), 50.0f);
	TestEqual(TEXT("First positive recovery after break starts restoration"),
		Material->K2_GetScalarParameterValue(TEXT("RestoreStartTime")), static_cast<float>(World->GetTimeSeconds()));
	TestEqual(TEXT("The restore overlay uses the recovered shield ratio"),
		Material->K2_GetScalarParameterValue(TEXT("ShieldGaugeRatio")), 0.5f);
	const FLinearColor RestoreOriginAndRadius = Material->K2_GetVectorParameterValue(TEXT("RestoreOriginAndRadius"));
	TestTrue(TEXT("Restoration starts at the configured socket"),
		FVector(RestoreOriginAndRadius).Equals(Mesh->GetSocketLocation(VFX->RestoreOriginSocket), 0.01f));
	TestTrue(TEXT("The shared restore radius reaches from the socket to the opposite side of the mesh"),
		RestoreOriginAndRadius.A >= FVector::Dist(Mesh->GetSocketLocation(TEXT("foot_r")), FVector(RestoreOriginAndRadius)));
	Owner->AddActorWorldOffset(FVector(0, 0, 30));
	VFX->TickComponent(0.016f, LEVELTICK_All, nullptr);
	const FLinearColor MovedRestoreOriginAndRadius = Material->K2_GetVectorParameterValue(TEXT("RestoreOriginAndRadius"));
	TestTrue(TEXT("The shared restore origin follows the socket as the character moves"),
		FVector(MovedRestoreOriginAndRadius).Equals(FVector(RestoreOriginAndRadius) + FVector(0, 0, 30), 0.01f));
	TestEqual(TEXT("Moving the socket does not change the wave's authored travel speed"),
		MovedRestoreOriginAndRadius.A, RestoreOriginAndRadius.A);
	TestTrue(TEXT("Restoration reuses the hit MID"), Mesh->GetOverlayMaterial() == Material);
	Result.bHadRegenerativeArmor = true;
	Result.DefenseResult = ETerDamageDefenseResult::Guarded;
	Receiver->OnCombatResolved.Broadcast(Context, Hit, Result);
	AdvanceSurfaceTime(0.30f);
	TestTrue(TEXT("An expiring hit keeps an overlapping restoration attached"), Mesh->GetOverlayMaterial() == Material);
	TestEqual(TEXT("The expired wave is cleared during restoration"),
		Material->K2_GetScalarParameterValue(TEXT("AbsorbStartTime")), -10000.0f);
	Material->SetScalarParameterValue(TEXT("RestoreStartTime"), -10000.0f);
	AbilitySystem->SetNumericAttributeBase(UTerPlayerAttributeSet::GetRegenerativeArmorAttribute(), 100.0f);
	TestEqual(TEXT("Further recovery does not restart restoration"),
		Material->K2_GetScalarParameterValue(TEXT("RestoreStartTime")), -10000.0f);
	Material->SetScalarParameterValue(TEXT("RestoreStartTime"), World->GetTimeSeconds());
	AbilitySystem->SetNumericAttributeBase(UTerPlayerAttributeSet::GetRegenerativeArmorAttribute(), 0.0f);
	TestEqual(TEXT("Another shield break cancels restoration"),
		Material->K2_GetScalarParameterValue(TEXT("RestoreStartTime")), -10000.0f);
	AdvanceSurfaceTime(0.05f);
	TestNull(TEXT("Canceled restoration detaches the overlay"), Mesh->GetOverlayMaterial());
	AbilitySystem->SetNumericAttributeBase(UTerPlayerAttributeSet::GetRegenerativeArmorAttribute(), 50.0f);
	TestTrue(TEXT("A later recovery attaches the same MID"), Mesh->GetOverlayMaterial() == Material);
	AdvanceSurfaceTime(0.75f);
	TestNull(TEXT("Restore fade expiry detaches the mesh overlay"), Mesh->GetOverlayMaterial());
	TestNull(TEXT("Restore fade expiry detaches the slot overlay"), Blouse->GetOverlayMaterial(true, 0));
	TestFalse(TEXT("No tick remains after restore fade"), VFX->IsComponentTickEnabled());
	VFX->UninitializeFromAbilitySystem();
	TestTrue(TEXT("Cleanup restores the authored overlay"), Mesh->GetOverlayMaterial() == Parent);
	TestTrue(TEXT("Cleanup restores the authored slot overlay"), Blouse->GetOverlayMaterial(true, 0) == Parent);
	TestFalse(TEXT("Cleanup disables tick"), VFX->IsComponentTickEnabled());
	World->DestroyWorld(false);
	return true;
}
#endif
