#if WITH_DEV_AUTOMATION_TESTS

#include "Misc/AutomationTest.h"
#include "Boss/Ability/TerBossInchPunchAbility.h"
#include "Boss/TerBossAttributeSet.h"
#include "Boss/TerBossAIController.h"
#include "Boss/TerBossGameplayTags.h"
#include "Boss/TerBossPatternData.h"
#include "Boss/Crunch/TerCrunchBossCharacter.h"
#include "GameplayCueNotify_Static.h"
#include "VFX/TerGameplayCueLibrary.h"
#include "UObject/UnrealType.h"
#include "VFX/TerPunchExplosionChain.h"
#include "AbilitySystemComponent.h"
#include "Animation/AnimInstance.h"
#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/SphereComponent.h"
#include "Engine/Engine.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/TargetPoint.h"
#include "Engine/World.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Physics/TerPhysics.h"
#include "Serialization/BitReader.h"
#include "Serialization/BitWriter.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBossInchPunchTest, "Ter.Boss.InchPunch",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

class FRunBossInchPunch : public IAutomationLatentCommand
{
public:
	FRunBossInchPunch(FAutomationTestBase* InTest, UWorld* InWorld, ACrunchBossCharacter* InBoss,
		ACrunchBossCharacter* InTarget, ACrunchBossCharacter* InOutside, UBossPatternData* InPattern,
		FGameplayAbilitySpecHandle InHandle)
		: Test(InTest), World(InWorld), Boss(InBoss), Target(InTarget), Outside(InOutside),
		Pattern(InPattern), Handle(InHandle)
	{
		SpawnHandle = World->AddOnActorSpawnedHandler(FOnActorSpawned::FDelegate::CreateLambda([this](AActor* Actor)
		{
			if (Actor->IsA<ATerPunchExplosionChain>() && Actor->GetOwner() == Boss) { ++ExplosionChains; }
		}));
	}

	virtual bool Update() override
	{
		World->Tick(LEVELTICK_All, 0.01f);
		++Frame;
		UBossInchPunchAbility* Ability = Cast<UBossInchPunchAbility>(
			Boss->GetAbilitySystemComponent()->FindAbilitySpecFromHandle(Handle)->GetPrimaryInstance());
		if (Frame >= 260 && Frame <= 310 && Stage == 0)
		{
			const FTransform Box = Ability->GetExplosionTransform(Boss->GetMesh());
			Target->SetActorLocation(Box.GetLocation());
			Outside->SetActorLocation(Box.TransformPosition(FVector(0, Ability->ExplosionBoxSize.Y * 0.5 + 300, 0)));
		}
		if (Frame == 260)
		{
			const FTransform Box = Ability->GetExplosionTransform(Boss->GetMesh());
			Origin = Box.GetLocation();
			Target->SetActorLocation(Origin);
			Outside->SetActorLocation(Box.TransformPosition(FVector(0, Ability->ExplosionBoxSize.Y * 0.5 + 300, 0)));
			HealthBefore = Target->Attributes->GetHealth();
			Test->TestTrue(TEXT("GA stays active during the two-second wait"), Ability->IsActive());
		}
		if (Frame == 265)
		{
			Test->TestEqual(TEXT("No cosmetic explosion before its montage notify"), ExplosionChains, Stage);
			Test->TestEqual(TEXT("No explosion before its montage notify"), Target->Attributes->GetHealth(), HealthBefore);
		}
		if (Frame == 325)
		{
			if (Stage == 0)
			{
				Test->TestTrue(TEXT("Explosion deals exactly one hit across multiple hurtboxes"),
					FMath::IsNearlyEqual(Target->Attributes->GetHealth(), HealthBefore - Ability->ExplosionDamage));
				Test->TestEqual(TEXT("Outside the box is unharmed"), Outside->Attributes->GetHealth(), 1000.0f);
				Test->TestEqual(TEXT("Explosion excludes its owner"), Boss->Attributes->GetHealth(), 1000.0f);
				const float After = Target->Attributes->GetHealth();
				FGameplayEventData Event;
				Event.EventTag = BossGameplayTags::Event_Explosion;
				Boss->GetAbilitySystemComponent()->HandleGameplayEvent(Event.EventTag, &Event);
				Test->TestEqual(TEXT("Duplicate explosion event cannot hit twice"), Target->Attributes->GetHealth(), After);
				Test->TestEqual(TEXT("Cue starts one chain, including after a duplicate event"), ExplosionChains, 1);
			}
			else
			{
				Test->TestEqual(TEXT("Cancellation prevents the pending explosion"), Target->Attributes->GetHealth(), HealthBefore);
				Test->TestEqual(TEXT("Cancellation cannot start another cosmetic chain"), ExplosionChains, 1);
			}
		}
		if (Stage == 1 && Frame == 266)
		{
			Boss->GetAbilitySystemComponent()->CancelAbilityHandle(Handle);
			FGameplayEventData Event;
			Event.EventTag = BossGameplayTags::Event_Explosion;
			Boss->GetAbilitySystemComponent()->HandleGameplayEvent(Event.EventTag, &Event);
		}
		if (Frame < 440) { return false; }
		Test->TestFalse(TEXT("Montage completion or cancellation ends the pattern"), Boss->IsPatternActive());
		if (Stage == 0)
		{
			Test->TestFalse(TEXT("Normal montage completion is not cancellation"), Boss->WasLastPatternCancelled());
			Stage = 1;
			Frame = 0;
			Target->SetActorLocation(FVector(10000, 0, 0));
			if (Test->TestTrue(TEXT("The same GA can activate again"), Boss->ActivatePattern(Pattern, Handle))) { return false; }
		}
		World->RemoveOnActorSpawnedHandler(SpawnHandle);
		World->EndPlay(EEndPlayReason::Quit);
		GEngine->DestroyWorldContext(World);
		World->DestroyWorld(false);
		return true;
	}

private:
	FAutomationTestBase* Test;
	FDelegateHandle SpawnHandle;
	int32 ExplosionChains = 0;
	UWorld* World;
	ACrunchBossCharacter* Boss;
	ACrunchBossCharacter* Target;
	ACrunchBossCharacter* Outside;
	UBossPatternData* Pattern;
	FGameplayAbilitySpecHandle Handle;
	FVector Origin;
	float HealthBefore = 0.0f;
	int32 Frame = 0;
	int32 Stage = 0;
};

bool FBossInchPunchTest::RunTest(const FString& Parameters)
{
	UBossPatternData* Asset = LoadObject<UBossPatternData>(nullptr,
		TEXT("/Game/Ter/Boss/Crunch/Data/DA_Crunch_ExplodePunch.DA_Crunch_ExplodePunch"));
	USkeletalMesh* Mesh = LoadObject<USkeletalMesh>(nullptr,
		TEXT("/Game/ParagonCrunch/Characters/Heroes/Crunch/Meshes/Crunch.Crunch"));
	if (!TestNotNull(TEXT("Registered inch punch pattern exists"), Asset)
		|| !TestNotNull(TEXT("Crunch mesh exists"), Mesh) || !TestNotNull(TEXT("Pattern has a GA"), Asset->AbilityClass.Get())) { return false; }
	UBossInchPunchAbility* Defaults = Cast<UBossInchPunchAbility>(Asset->AbilityClass->GetDefaultObject());
	if (!TestNotNull(TEXT("GA uses the dedicated native class"), Defaults)) { return false; }
	if (!TestNotNull(TEXT("GA preloads its explosion cue"), Defaults->ExplosionCueClass.Get())) { return false; }
	const UGameplayCueNotify_Static* Cue = Defaults->ExplosionCueClass->GetDefaultObject<UGameplayCueNotify_Static>();
	const FClassProperty* ChainProperty = FindFProperty<FClassProperty>(Cue->GetClass(), TEXT("ExplosionChainClass"));
	if (!TestNotNull(TEXT("Cue exposes its chain class"), ChainProperty)
		|| !TestNotNull(TEXT("Cue owns the explosion chain class"), ChainProperty->GetObjectPropertyValue_InContainer(Cue))) { return false; }
	TestTrue(TEXT("Cue uses the Crunch explosion tag"), Cue->GameplayCueTag == BossGameplayTags::Cue_Crunch_PunchExplosion);
	UWorld* World = UWorld::CreateWorld(EWorldType::Game, false);
	GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(World);
	World->InitializeActorsForPlay(FURL());
	World->BeginPlay();
	ACrunchBossCharacter* Boss = World->SpawnActorDeferred<ACrunchBossCharacter>(
		ACrunchBossCharacter::StaticClass(), FTransform::Identity);
	Boss->GetMesh()->SetSkeletalMesh(Mesh);
	Boss->GetMesh()->SetAnimInstanceClass(UAnimInstance::StaticClass());
	Boss->GetMesh()->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones;
	Boss->FinishSpawning(FTransform::Identity);
	if (!Boss->HasActorBegunPlay()) { Boss->DispatchBeginPlay(); }
	Boss->GetAbilitySystemComponent()->InitAbilityActorInfo(Boss, Boss);
	// The attack now requires a grounded boss. Keep this isolated montage test stationary.
	Boss->GetCharacterMovement()->SetMovementMode(MOVE_Walking);
	Boss->GetCharacterMovement()->SetComponentTickEnabled(false);
	ATargetPoint* AimTarget = World->SpawnActor<ATargetPoint>(FVector(250, 0, 0), FRotator::ZeroRotator);
	CastChecked<ABossAIController>(Boss->GetController())->TargetActor = AimTarget;
	const auto SpawnTarget = [World, Mesh]()
	{
		const FTransform Transform(FVector(10000, 0, 0));
		ACrunchBossCharacter* Target = World->SpawnActorDeferred<ACrunchBossCharacter>(
			ACrunchBossCharacter::StaticClass(), Transform, nullptr, nullptr, ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
		Target->GetMesh()->SetSkeletalMesh(Mesh);
		Target->FinishSpawning(Transform);
		if (!Target->HasActorBegunPlay()) { Target->DispatchBeginPlay(); }
		Target->GetCharacterMovement()->DisableMovement();
		Target->GetCapsuleComponent()->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
		Target->GetCapsuleComponent()->SetCollisionObjectType(TerObjectType::Player);
		Target->GetCapsuleComponent()->SetCollisionResponseToAllChannels(ECR_Overlap);
		return Target;
	};
	ACrunchBossCharacter* Target = SpawnTarget();
	ACrunchBossCharacter* Outside = SpawnTarget();
	USphereComponent* ExtraHurtbox = NewObject<USphereComponent>(Target);
	ExtraHurtbox->InitSphereRadius(50);
	ExtraHurtbox->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	ExtraHurtbox->SetCollisionObjectType(TerObjectType::Player);
	ExtraHurtbox->SetCollisionResponseToAllChannels(ECR_Overlap);
	ExtraHurtbox->SetupAttachment(Target->GetRootComponent());
	ExtraHurtbox->RegisterComponent();
	UBossPatternData* Pattern = DuplicateObject<UBossPatternData>(Asset, Boss);
	Pattern->CooldownTime = 0;
	Boss->GetAbilitySystemComponent()->GiveAbility(FGameplayAbilitySpec(Pattern->AbilityClass, 1, INDEX_NONE, Pattern));
	FGameplayAbilitySpecHandle Handle;
	if (!TestTrue(TEXT("Authored montage ability activates"), Boss->ActivatePattern(Pattern, Handle)))
	{
		World->EndPlay(EEndPlayReason::Quit);
		GEngine->DestroyWorldContext(World);
		World->DestroyWorld(false);
		return false;
	}
	ADD_LATENT_AUTOMATION_COMMAND(FRunBossInchPunch(this, World, Boss, Target, Outside, Pattern, Handle));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBossInchPunchCuePayloadTest, "Ter.Boss.InchPunchCuePayload",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FBossInchPunchCuePayloadTest::RunTest(const FString& Parameters)
{
	FVector RuntimeBoxSize(1250.5, 350.2, 450.7);
	FTerPunchExplosionCueContext Sent;
	Sent.BoxSize = RuntimeBoxSize;
	RuntimeBoxSize = FVector(1.0);
	TestTrue(TEXT("Cue dimensions are a snapshot, independent of later ability changes"),
		FVector(Sent.BoxSize).Equals(FVector(1250.5, 350.2, 450.7), 0.01));

	TUniquePtr<FGameplayEffectContext> Copy(Sent.Duplicate());
	TestTrue(TEXT("Context copy preserves its payload type"), Copy->GetScriptStruct() == FTerPunchExplosionCueContext::StaticStruct());
	Sent.BoxSize = FVector(900.0, 250.0, 300.0);
	TestTrue(TEXT("Duplicated payload owns its dimensions"),
		FVector(static_cast<FTerPunchExplosionCueContext*>(Copy.Get())->BoxSize).Equals(FVector(1250.5, 350.2, 450.7), 0.01));

	FBitWriter Writer(1024, true);
	bool bWriteSuccess = false;
	Copy->NetSerialize(Writer, nullptr, bWriteSuccess);
	TestTrue(TEXT("Box context serializes successfully"), bWriteSuccess && !Writer.IsError());
	FBitReader Reader(Writer.GetData(), Writer.GetNumBits());
	FTerPunchExplosionCueContext Received;
	bool bReadSuccess = false;
	Received.NetSerialize(Reader, nullptr, bReadSuccess);
	TestTrue(TEXT("Box context deserializes successfully"), bReadSuccess && !Reader.IsError());
	TestTrue(TEXT("Replicated dimensions retain sub-centimeter precision"),
		FVector(Received.BoxSize).Equals(FVector(1250.5, 350.2, 450.7), 0.11));
	TestNull(TEXT("Cue payload does not carry a source ability or CDO"), Received.GetSourceObject());
	return true;
}

#endif
