#if WITH_DEV_AUTOMATION_TESTS

#include "Misc/AutomationTest.h"
#include "Boss/Ability/TerBossMissileBurstAbility.h"
#include "Boss/Projectile/TerBossMissileActor.h"
#include "Boss/TerBossAIController.h"
#include "Boss/TerBossAnimNotify.h"
#include "Boss/TerBossGameplayTags.h"
#include "Boss/TerBossPatternData.h"
#include "Boss/Crunch/TerCrunchBossCharacter.h"
#include "AbilitySystemComponent.h"
#include "Animation/AnimInstance.h"
#include "Animation/AnimMontage.h"
#include "Animation/AnimSequence.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/BoxComponent.h"
#include "Components/StaticMeshComponent.h"
#include "EngineUtils.h"
#include "Engine/Engine.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/TargetPoint.h"
#include "Engine/World.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Kismet2/KismetEditorUtilities.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBossMissileBurstTest, "Ter.Boss.MissileBurst",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

class FRunMissileBurst : public IAutomationLatentCommand
{
public:
	FRunMissileBurst(FAutomationTestBase* InTest, UWorld* InWorld, ACrunchBossCharacter* InBoss,
		UBossPatternData* InPattern, FGameplayAbilitySpecHandle InHandle)
		: Test(InTest), World(InWorld), Boss(InBoss), Pattern(InPattern), Handle(InHandle) {}

	virtual bool Update() override
	{
		UAbilitySystemComponent* ASC = Boss->GetAbilitySystemComponent();
		UBossMissileBurstAbility* Ability = CastChecked<UBossMissileBurstAbility>(ASC->FindAbilitySpecFromHandle(Handle)->GetPrimaryInstance());
		AActor* Target = CastChecked<ABossAIController>(Boss->GetController())->TargetActor;
		if (Frames == 0)
		{
			Ability->MissileCount = Counts[Trial];
			Ability->bTrackTargetPerVolley = Trial % 2 == 1;
			Target->SetActorLocation(FVector(250, 0, 0));
			if (!Test->TestTrue(TEXT("Valid missile montage activates"), Boss->ActivatePattern(Pattern, Handle))) { return Finish(); }
			Test->TestEqual(TEXT("Reactivation resets the fired count"), Ability->FiredMissileCount, 0);
		}
		if (PreviousCount > 0) { Target->SetActorLocation(FVector(250, Frames * 5.0f, 0)); }
		World->Tick(LEVELTICK_All, 0.025f);
		++Frames;
		const int32 Delta = Ability->FiredMissileCount - PreviousCount;
		if (Delta > 0)
		{
			Test->TestEqual(TEXT("Each notify requests two missiles or the final remainder"), Delta,
				FMath::Min(2, Counts[Trial] - PreviousCount));
			++VolleyCount;
			PreviousCount = Ability->FiredMissileCount;
			const FVector ExpectedCenter = Ability->bTrackTargetPerVolley ? Target->GetActorLocation() : FVector(250, 0, 0);
			Test->TestTrue(TEXT("Tracking refreshes at each volley; fixed mode preserves Commit"), Ability->ImpactCenter.Equals(ExpectedCenter, 1.0f));
			int32 SpawnedCount = 0;
			for (TActorIterator<ABossMissileActor> It(World); It; ++It)
			{
				ABossMissileActor* Missile = *It;
				++SpawnedCount;
				Test->TestTrue(TEXT("Spawned missiles fly and ignore their source boss"), Missile->bIsFlying && Missile->GetOwner() == Boss);
				Test->TestTrue(TEXT("The projectile BP supplies its cylinder mesh"), Missile->MissileMesh->GetStaticMesh() != nullptr);
				const FName Socket = VolleyCount % 2 == 1 ? Ability->LeftLaunchSocket : Ability->RightLaunchSocket;
				Test->TestTrue(TEXT("Missiles launch at the correct shoulder"), Missile->GetActorLocation().Equals(Boss->GetMesh()->GetSocketLocation(Socket), 5.0f));
				Missile->Tick(Missile->FlightDuration);
				const FVector LocalImpact = Ability->ImpactRotation.UnrotateVector(Missile->GetActorLocation() - Ability->ImpactCenter);
				Test->TestTrue(TEXT("Impact stays inside the configured rectangle"),
					FMath::Abs(LocalImpact.X) <= Ability->ImpactAreaSize.Y * 0.5f + 1.0f
					&& FMath::Abs(LocalImpact.Y) <= Ability->ImpactAreaSize.X * 0.5f + 1.0f);
				Test->TestTrue(TEXT("Missiles impact the traced floor"), Missile->bHasImpacted && Missile->GetActorLocation().Z < 10.0f);
			}
			Test->TestEqual(TEXT("Each volley creates exactly its requested missiles"), SpawnedCount, Delta);
		}
		Test->TestTrue(TEXT("The missile budget is never exceeded"), Ability->FiredMissileCount <= Counts[Trial]);
		if (Boss->IsPatternActive() && Frames < 240) { return false; }
		Test->TestFalse(TEXT("Fire loops exit through End and complete"), Boss->IsPatternActive());
		Test->TestFalse(TEXT("Normal completion is not cancellation"), Boss->WasLastPatternCancelled());
		Test->TestEqual(TEXT("Requested count is exact, including a partial final set"), Ability->FiredMissileCount, Counts[Trial]);
		Test->TestEqual(TEXT("The requested volleys cross the Fire loops"), VolleyCount, FMath::DivideAndRoundUp(Counts[Trial], 2));
		if (!Ability->bTrackTargetPerVolley)
		{
			Test->TestTrue(TEXT("Fixed mode keeps the committed position despite target movement"), Ability->ImpactCenter.Equals(FVector(250, 0, 0), 1.0f));
		}
		if (++Trial < UE_ARRAY_COUNT(Counts))
		{
			Frames = 0;
			PreviousCount = 0;
			VolleyCount = 0;
			return false;
		}
		Ability->MissileCount = 12;
		if (Test->TestTrue(TEXT("Cancellation trial activates"), Boss->ActivatePattern(Pattern, Handle)))
		{
			ASC->CancelAbilityHandle(Handle);
			FGameplayEventData Event;
			Event.EventTag = BossGameplayTags::Event_Missile_Left;
			ASC->HandleGameplayEvent(Event.EventTag, &Event);
			Test->TestEqual(TEXT("Cancelled GA ignores later missile events"), Ability->FiredMissileCount, 0);
		}
		return Finish();
	}

private:
	bool Finish()
	{
		World->EndPlay(EEndPlayReason::Quit);
		GEngine->DestroyWorldContext(World);
		World->DestroyWorld(false);
		return true;
	}
	FAutomationTestBase* Test;
	UWorld* World;
	ACrunchBossCharacter* Boss;
	UBossPatternData* Pattern;
	FGameplayAbilitySpecHandle Handle;
	int32 Counts[4] = { 1, 6, 8, 12 };
	int32 Trial = 0;
	int32 Frames = 0;
	int32 PreviousCount = 0;
	int32 VolleyCount = 0;
};

bool FBossMissileBurstTest::RunTest(const FString& Parameters)
{
	USkeletalMesh* Mesh = LoadObject<USkeletalMesh>(nullptr, TEXT("/Game/ParagonCrunch/Characters/Heroes/Crunch/Meshes/Crunch.Crunch"));
	UAnimSequence* Original = LoadObject<UAnimSequence>(nullptr, TEXT("/Game/Ter/Boss/Crunch/Animation/AS_Crunch_Missile_Burst.AS_Crunch_Missile_Burst"));
	if (!TestNotNull(TEXT("Crunch mesh exists"), Mesh) || !TestNotNull(TEXT("Missile source sequence exists"), Original)) { return false; }
	UAnimSequence* Sequence = DuplicateObject<UAnimSequence>(Original, GetTransientPackage());
	Sequence->Notifies.Reset();
	Sequence->bEnableRootMotion = false;
	UAnimMontage* Montage = UAnimMontage::CreateSlotAnimationAsDynamicMontage(Sequence, TEXT("DefaultSlot"), 0.0f, 0.0f);
	Montage->AnimNotifyTracks.AddDefaulted();
	Montage->CompositeSections.Reset();
	const FName Sections[] = { TEXT("Charge"), TEXT("Fire"), TEXT("End") };
	const float Starts[] = { 0.0f, 0.1f, 0.5f };
	for (int32 Index = 0; Index < 3; ++Index)
	{
		FCompositeSection& Section = Montage->CompositeSections.AddDefaulted_GetRef();
		Section.SectionName = Sections[Index];
		Section.NextSectionName = Index < 2 ? Sections[Index + 1] : NAME_None;
		Section.Link(Montage, Starts[Index]);
	}
	const auto AddNotify = [Montage](float Time, FGameplayTag Tag)
	{
		FAnimNotifyEvent& Event = Montage->Notifies.AddDefaulted_GetRef();
		UBossAnimNotify* Notify = NewObject<UBossAnimNotify>(Montage);
		Notify->EventTag = Tag;
		Event.Notify = Notify;
		Event.MontageTickType = EMontageNotifyTickType::BranchingPoint;
		Event.Link(Montage, Time);
	};
	AddNotify(0.05f, BossGameplayTags::Event_Commit);
	AddNotify(0.15f, BossGameplayTags::Event_Missile_Left);
	AddNotify(0.35f, BossGameplayTags::Event_Missile_Right);
	Montage->RefreshCacheData();
	UBlueprint* Blueprint = FKismetEditorUtilities::CreateBlueprint(UBossMissileBurstAbility::StaticClass(), GetTransientPackage(),
		MakeUniqueObjectName(GetTransientPackage(), UBlueprint::StaticClass(), TEXT("MissileBurstTest")), BPTYPE_Normal);
	CastChecked<UBossMissileBurstAbility>(Blueprint->GeneratedClass->GetDefaultObject())->AttackMontage = Montage;
	UClass* MissileClass = LoadClass<ABossMissileActor>(nullptr, TEXT("/Game/Ter/Boss/Crunch/Projectile/BP_Crunch_Missile.BP_Crunch_Missile_C"));
	if (!TestNotNull(TEXT("Missile projectile BP exists"), MissileClass)) { return false; }
	CastChecked<UBossMissileBurstAbility>(Blueprint->GeneratedClass->GetDefaultObject())->MissileClass = MissileClass;
	FKismetEditorUtilities::CompileBlueprint(Blueprint);
	UWorld* World = UWorld::CreateWorld(EWorldType::Game, false);
	GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(World);
	World->InitializeActorsForPlay(FURL());
	World->BeginPlay();
	AActor* Floor = World->SpawnActor<AActor>();
	UBoxComponent* FloorBox = NewObject<UBoxComponent>(Floor);
	Floor->SetRootComponent(FloorBox);
	FloorBox->SetBoxExtent(FVector(3000, 3000, 10));
	FloorBox->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	FloorBox->SetCollisionObjectType(ECC_WorldStatic);
	FloorBox->SetCollisionResponseToAllChannels(ECR_Block);
	FloorBox->RegisterComponent();
	Floor->SetActorLocation(FVector(0, 0, -10));
	ACrunchBossCharacter* Boss = World->SpawnActor<ACrunchBossCharacter>();
	Boss->GetMesh()->SetSkeletalMesh(Mesh);
	Boss->GetMesh()->SetAnimInstanceClass(UAnimInstance::StaticClass());
	if (!Boss->HasActorBegunPlay()) { Boss->DispatchBeginPlay(); }
	Boss->GetCharacterMovement()->SetMovementMode(MOVE_Flying);
	ATargetPoint* Target = World->SpawnActor<ATargetPoint>(FVector(250, 0, 0), FRotator::ZeroRotator);
	CastChecked<ABossAIController>(Boss->GetController())->TargetActor = Target;
	UBossPatternData* Pattern = NewObject<UBossPatternData>(Boss);
	Pattern->AbilityClass = Blueprint->GeneratedClass;
	UAbilitySystemComponent* ASC = Boss->GetAbilitySystemComponent();
	const FGameplayAbilitySpecHandle Handle = ASC->GiveAbility(FGameplayAbilitySpec(Pattern->AbilityClass, 1, INDEX_NONE, Pattern));
	ADD_LATENT_AUTOMATION_COMMAND(FRunMissileBurst(this, World, Boss, Pattern, Handle));
	return true;
}

#endif
