#if WITH_DEV_AUTOMATION_TESTS

#include "Misc/AutomationTest.h"
#include "AI/Combat/AIAttackTraceComponent.h"
#include "AI/Combat/AIAttackTraceData.h"
#include "AI/Combat/AIAnimNotifyState_AttackTrace.h"
#include "AI/Combat/AIHurtboxComponent.h"
#include "AI/Combat/AICombatTestDummy.h"
#include "Boss/Ability/GE/BossDamageEffect.h"
#include "Character/TerCharacter.h"
#include "Physics/TerPhysics.h"
#include "AI/Combat/Tests/AITraceTestReceiver.h"
#include "CollisionQueryParams.h"
#include "CollisionShape.h"
#include "Components/BoxComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/Engine.h"
#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshSocket.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include <limits>

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAIAttackTraceTest, "Ter.AI.AttackTrace",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FAIAttackTraceTest::RunTest(const FString& Parameters)
{
	UWorld* World = UWorld::CreateWorld(EWorldType::Game, false);
	if (!TestNotNull(TEXT("Transient game world exists"), World)) { return false; }
	GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(World);
	World->InitializeActorsForPlay(FURL());
	World->BeginPlay();

	AActor* Attacker = World->SpawnActor<AActor>();
	UStaticMesh* SocketMesh = NewObject<UStaticMesh>(Attacker);
	for (FName Name : {FName(TEXT("hand_r")), FName(TEXT("hand_l"))})
	{
		UStaticMeshSocket* Socket = NewObject<UStaticMeshSocket>(SocketMesh);
		Socket->SocketName = Name;
		Socket->RelativeLocation = Name == FName(TEXT("hand_r")) ? FVector::ZeroVector : FVector(0, 40, 0);
		SocketMesh->AddSocket(Socket);
	}
	UStaticMeshComponent* Mesh = NewObject<UStaticMeshComponent>(Attacker, TEXT("AttackMesh"));
	Attacker->SetRootComponent(Mesh);
	Mesh->SetStaticMesh(SocketMesh);
	Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Mesh->RegisterComponent();
	UAIAttackTraceComponent* Trace = NewObject<UAIAttackTraceComponent>(Attacker);
	Trace->RegisterComponent();
	Trace->SetTraceMesh(Mesh);
	UAIAttackTraceData* Data = NewObject<UAIAttackTraceData>(Attacker);
	Data->Parts.SetNum(1);
	Data->Parts[0].TraceRadius = 10.0f;
	UAIAnimNotifyState_AttackTrace* Source = NewObject<UAIAnimNotifyState_AttackTrace>(Attacker);
	UAIAnimNotifyState_AttackTrace* OtherSource = NewObject<UAIAnimNotifyState_AttackTrace>(Attacker);
	UAITraceTestReceiver* Receiver = NewObject<UAITraceTestReceiver>(Attacker);
	Receiver->Trace = Trace;
	Trace->OnTraceHit.AddDynamic(Receiver, &UAITraceTestReceiver::ReceiveHit);
	Trace->OnTraceWindowChanged.AddDynamic(Receiver, &UAITraceTestReceiver::ReceiveWindow);

	const auto AddTarget = [this, World, Data](const FVector& Location, EAIHitRegion Region)
	{
		AActor* Actor = World->SpawnActor<AActor>();
		UBoxComponent* Box = Region == EAIHitRegion::Unknown
			? NewObject<UBoxComponent>(Actor) : NewObject<UAIHurtboxComponent>(Actor);
		if (UAIHurtboxComponent* Hurtbox = Cast<UAIHurtboxComponent>(Box))
		{
			TestEqual(TEXT("AI hurtboxes use the Enemy object type"), Hurtbox->GetCollisionObjectType(), TerObjectType::Enemy);
			TestTrue(TEXT("AI hurtboxes only participate in queries"), Hurtbox->GetCollisionEnabled() == ECollisionEnabled::QueryOnly);
			TestTrue(TEXT("AI hurtboxes overlap attack queries"),
				Hurtbox->GetCollisionResponseToChannel(TerObjectType::Attack) == ECR_Overlap);
			Hurtbox->Region = Region;
		}
		Actor->SetRootComponent(Box);
		Box->SetBoxExtent(FVector(20.0f));
		Box->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
		Box->SetCollisionObjectType(TerObjectType::Player);
		Box->SetCollisionResponseToAllChannels(ECR_Ignore);
		Box->SetCollisionResponseToChannel(TerObjectType::Attack, ECR_Overlap);
		Box->RegisterComponent();
		Box->SetWorldLocation(Location);
		return Box;
	};
	UBoxComponent* FirstTarget = AddTarget(FVector::ZeroVector, EAIHitRegion::Head);
	UBoxComponent* SecondTarget = AddTarget(FVector(300, 0, 0), EAIHitRegion::Unknown);
	AActor* EnemyTargetActor = World->SpawnActor<AActor>();
	UBoxComponent* EnemyTarget = NewObject<UBoxComponent>(EnemyTargetActor);
	EnemyTargetActor->SetRootComponent(EnemyTarget);
	EnemyTarget->SetBoxExtent(FVector(20.0f));
	EnemyTarget->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	EnemyTarget->SetCollisionObjectType(TerObjectType::Enemy);
	EnemyTarget->SetCollisionResponseToAllChannels(ECR_Ignore);
	EnemyTarget->SetCollisionResponseToChannel(TerObjectType::Attack, ECR_Overlap);
	EnemyTarget->RegisterComponent();
	EnemyTarget->SetWorldLocation(FVector(1000, 0, 0));
	World->Tick(LEVELTICK_All, 0.01f);
	const auto ProfileHitsActor = [World, Attacker](FName ProfileName, const FVector& Location, const AActor* Target)
	{
		TArray<FHitResult> Hits;
		FCollisionQueryParams Params(SCENE_QUERY_STAT(AITraceProfileTest), false, Attacker);
		Params.bFindInitialOverlaps = true;
		World->SweepMultiByProfile(Hits, Location, Location, FQuat::Identity, ProfileName,
			FCollisionShape::MakeSphere(10.0f), Params);
		return Hits.ContainsByPredicate([Target](const FHitResult& Hit) { return Hit.GetActor() == Target; });
	};
	TestTrue(TEXT("PlayerAttack hits Enemy targets"),
		ProfileHitsActor(TEXT("PlayerAttack"), EnemyTarget->GetComponentLocation(), EnemyTargetActor));
	TestFalse(TEXT("PlayerAttack ignores Player targets"),
		ProfileHitsActor(TEXT("PlayerAttack"), FirstTarget->GetComponentLocation(), FirstTarget->GetOwner()));
	TestTrue(TEXT("EnemyAttack hits Player targets"),
		ProfileHitsActor(TEXT("EnemyAttack"), FirstTarget->GetComponentLocation(), FirstTarget->GetOwner()));
	TestFalse(TEXT("EnemyAttack ignores Enemy targets"),
		ProfileHitsActor(TEXT("EnemyAttack"), EnemyTarget->GetComponentLocation(), EnemyTargetActor));
	const ATerCharacter* PlayerCharacterCDO = GetDefault<ATerCharacter>();
	const UCapsuleComponent* PlayerCapsule = PlayerCharacterCDO ? PlayerCharacterCDO->GetCapsuleComponent() : nullptr;
	if (TestNotNull(TEXT("Player character CDO has a capsule"), PlayerCapsule))
	{
		TestEqual(TEXT("Player capsule uses the Player profile"), PlayerCapsule->GetCollisionProfileName(), FName(TEXT("Player")));
		TestEqual(TEXT("Player capsule uses the Player object type"), PlayerCapsule->GetCollisionObjectType(), TerObjectType::Player);
		TestTrue(TEXT("Player capsule accepts collision queries"), PlayerCapsule->IsQueryCollisionEnabled());
		TestTrue(TEXT("Player capsule ignores Visibility"), PlayerCapsule->GetCollisionResponseToChannel(ECC_Visibility) == ECR_Ignore);
		TestTrue(TEXT("Player capsule ignores Camera"), PlayerCapsule->GetCollisionResponseToChannel(ECC_Camera) == ECR_Ignore);
	}
	const auto Start = [Trace, Data, Source](FName HitId)
	{
		return Trace->StartTrace(Data, Source, HitId, FVector::ZeroVector, FVector::ZeroVector);
	};

	TestTrue(TEXT("One sample and equal sockets are valid for a fist"), Data->IsTraceConfigurationValid());
	TestFalse(TEXT("Notify cannot open a window before the Ability permits attacks"), Start(TEXT("Punch1")));
	Trace->BeginAttack();
	TestTrue(TEXT("First trace opens"), Start(TEXT("Punch1")));
	TestEqual(TEXT("Begin checks contact without needing NotifyTick"), Receiver->Hits.Num(), 1);
	if (Receiver->Hits.Num() == 1)
	{
		TestEqual(TEXT("Begin hit is the overlapped target"), Receiver->Hits[0].GetActor(), FirstTarget->GetOwner());
		TestEqual(TEXT("The sweep retains the actual hit component"), Receiver->Hits[0].GetComponent(),
			static_cast<UPrimitiveComponent*>(FirstTarget));
		TestTrue(TEXT("The query hit identifies the configured body region"),
			UAIHurtboxComponent::GetHitRegion(Receiver->Hits[0]) == EAIHitRegion::Head);
		TestEqual(TEXT("Hit carries its attack interval ID"), Receiver->HitIds[0], FName(TEXT("Punch1")));
		TestTrue(TEXT("Hit carries the guard policy"), Receiver->bLastCanBeGuarded);
	}
	Trace->UpdateTrace(Source);
	TestEqual(TEXT("Repeated overlap only hits an Actor once per interval"), Receiver->Hits.Num(), 1);

	TArray<FHitResult> Overlaps;
	FCollisionQueryParams QueryParams(SCENE_QUERY_STAT(AITraceTest), false, Attacker);
	QueryParams.bFindInitialOverlaps = true;
	const bool bBlockingHit = World->SweepMultiByProfile(Overlaps, FVector::ZeroVector, FVector::ZeroVector,
		FQuat::Identity, TEXT("EnemyAttack"), FCollisionShape::MakeSphere(Data->Parts[0].TraceRadius), QueryParams);
	TestFalse(TEXT("An overlap-only sweep returns false"), bBlockingHit);
	TestTrue(TEXT("Overlap-only sweep still supplies hit results"), Overlaps.Num() > 0);

	Mesh->SetWorldLocation(FVector(600, 0, 0));
	Trace->UpdateTrace(OtherSource);
	Trace->EndTrace(OtherSource);
	TestTrue(TEXT("An unrelated Notify cannot close the interval"), Trace->IsTracing());
	TestEqual(TEXT("An unrelated Notify cannot update the interval"), Receiver->Hits.Num(), 1);
	Trace->UpdateTrace(Source);
	TestEqual(TEXT("Movement sweep hits a target between frame endpoints"), Receiver->Hits.Num(), 2);
	if (Receiver->Hits.Num() == 2)
	{
		FHitResult OrdinaryHit = Receiver->Hits.Last();
		OrdinaryHit.BoneName = TEXT("head");
		TestTrue(TEXT("An ordinary box has no configured region even with a bone name"),
			UAIHurtboxComponent::GetHitRegion(OrdinaryHit) == EAIHitRegion::Unknown);
	}
	Trace->UpdateTrace(Source);
	TestEqual(TEXT("Repeated samples do not hit that target twice"), Receiver->Hits.Num(), 2);
	Trace->EndTrace(Source);
	TestFalse(TEXT("Notify End closes the trace"), Trace->IsTracing());
	TestTrue(TEXT("Window delegates open then close"), Receiver->WindowStates.Num() == 2
		&& Receiver->WindowStates[0] && !Receiver->WindowStates[1]);

	Mesh->SetWorldLocation(FVector::ZeroVector);
	Data->bCanBeGuarded = false;
	Data->Parts[0].SampleCount = 3;
	Data->Parts[0].TipSocket = TEXT("hand_l");
	TestTrue(TEXT("The next hit interval can open"), Start(TEXT("Punch2")));
	TestFalse(TEXT("An unguardable profile keeps the active trace unguardable"), Trace->IsCurrentTraceGuardable());
	TestEqual(TEXT("A later interval hits the same Actor once despite multiple samples"), Receiver->Hits.Num(), 3);
	if (Receiver->HitIds.Num() == 3)
	{
		TestEqual(TEXT("The second hit has its own ID"), Receiver->HitIds.Last(), FName(TEXT("Punch2")));
		TestFalse(TEXT("The next interval uses its own guard policy"), Receiver->bLastCanBeGuarded);
	}
	Trace->EndTrace(Source);
	Data->Parts[0].SampleCount = 1;
	Data->Parts[0].TipSocket = Data->Parts[0].BaseSocket;

	FirstTarget->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	TestTrue(TEXT("A trace without initial contact opens"), Start(TEXT("FinalFrame")));
	TestEqual(TEXT("No target at the interval start"), Receiver->Hits.Num(), 3);
	Mesh->SetWorldLocation(FVector(600, 0, 0));
	Trace->EndTrace(Source);
	TestEqual(TEXT("Notify End sweeps the final movement even without Tick"), Receiver->Hits.Num(), 4);
	TestFalse(TEXT("Final movement still ends with a closed window"), Trace->IsTracing());

	FirstTarget->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	FirstTarget->SetWorldLocation(FVector(100, 0, 0));
	SecondTarget->SetWorldLocation(FVector(200, 0, 0));
	Mesh->SetWorldLocation(FVector::ZeroVector);
	Receiver->Hits.Reset();
	Receiver->HitIds.Reset();
	Receiver->bEndAttackOnHit = true;
	TestTrue(TEXT("A cancellable sweep starts without contact"), Start(TEXT("Interrupted")));
	Mesh->SetWorldLocation(FVector(300, 0, 0));
	Trace->UpdateTrace(Source);
	TestEqual(TEXT("Ending the attack in the first callback suppresses pending targets"), Receiver->Hits.Num(), 1);
	TestFalse(TEXT("A callback can synchronously close the window"), Trace->IsTracing());
	TestTrue(TEXT("The interrupted window publishes its closed state"), Receiver->WindowStates.Num() > 0
		&& !Receiver->WindowStates.Last());
	TestFalse(TEXT("EndAttack blocks a late Notify from reopening the window"), Start(TEXT("LateNotify")));

	Receiver->bEndAttackOnHit = false;
	Trace->BeginAttack();
	FirstTarget->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	SecondTarget->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Data->Parts[0].SampleCount = 0;
	TestFalse(TEXT("Zero samples are rejected"), Start(TEXT("Invalid")));
	Data->Parts[0].SampleCount = 33;
	TestFalse(TEXT("Too many samples are rejected"), Start(TEXT("Invalid")));
	Data->Parts[0].SampleCount = 1;
	Data->Parts[0].TraceRadius = 0.0f;
	TestFalse(TEXT("A nonpositive radius is rejected"), Start(TEXT("Invalid")));
	Data->Parts[0].TraceRadius = 10.0f;
	Data->Parts[0].BaseSocket = TEXT("MissingSocket");
	TestFalse(TEXT("A missing socket does not fall back to the Actor origin"), Start(TEXT("Invalid")));
	Data->Parts[0].BaseSocket = TEXT("hand_r");
	Data->MeshComponentName = TEXT("MissingMesh");
	TestFalse(TEXT("A missing named mesh is rejected"), Start(TEXT("Invalid")));
	Data->MeshComponentName = Mesh->GetFName();
	TestTrue(TEXT("An explicit owned mesh name resolves"), Start(TEXT("NamedMesh")));
	Trace->EndTrace(Source);
	const FVector InvalidOffset(std::numeric_limits<double>::quiet_NaN(), 0, 0);
	TestFalse(TEXT("Nonfinite socket offsets are rejected"), Trace->StartTrace(Data, Source, TEXT("Invalid"),
		InvalidOffset, FVector::ZeroVector));
	TestFalse(TEXT("Rejected data leaves the window closed"), Trace->IsTracing());

	Data->MeshComponentName = NAME_None;
	Data->bCanBeGuarded = true;
	Data->Parts.SetNum(2);
	Data->Parts[0] = FAIAttackTracePart();
	Data->Parts[1] = FAIAttackTracePart();
	Data->Parts[1].BaseSocket = TEXT("hand_l");
	Data->Parts[1].TipSocket = TEXT("hand_l");
	SocketMesh->FindSocket(TEXT("hand_r"))->RelativeLocation = FVector(0, -60, 0);
	SocketMesh->FindSocket(TEXT("hand_l"))->RelativeLocation = FVector(0, 60, 0);
	Mesh->SetWorldLocation(FVector::ZeroVector);
	UBoxComponent* CenterTarget = AddTarget(FVector::ZeroVector, EAIHitRegion::Unknown);
	Receiver->Hits.Reset();
	TestTrue(TEXT("Two independently anchored fist parts open together"), Start(TEXT("DualArms")));
	TestTrue(TEXT("A guardable active trace exposes its guard state"), Trace->IsCurrentTraceGuardable());
	Mesh->SetWorldLocation(FVector(300, 0, 0));
	Trace->EndTrace(Source);
	TestEqual(TEXT("Separate fists do not fill the empty space between the arms"), Receiver->Hits.Num(), 0);
	TestFalse(TEXT("A closed trace has no guardable window"), Trace->IsCurrentTraceGuardable());
	CenterTarget->SetCollisionEnabled(ECollisionEnabled::NoCollision);

	Mesh->SetWorldLocation(FVector::ZeroVector);
	FirstTarget->SetWorldLocation(FVector(0, -60, 0));
	FirstTarget->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	UBoxComponent* OtherArmBox = NewObject<UBoxComponent>(FirstTarget->GetOwner());
	OtherArmBox->SetupAttachment(FirstTarget);
	OtherArmBox->SetRelativeLocation(FVector(0, 120, 0));
	OtherArmBox->SetBoxExtent(FVector(20.0f));
	OtherArmBox->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	OtherArmBox->SetCollisionObjectType(TerObjectType::Player);
	OtherArmBox->SetCollisionResponseToAllChannels(ECR_Ignore);
	OtherArmBox->SetCollisionResponseToChannel(TerObjectType::Attack, ECR_Overlap);
	OtherArmBox->RegisterComponent();
	TestTrue(TEXT("Both arms may contact two boxes on the same target"), Start(TEXT("SharedTarget")));
	Trace->UpdateTrace(Source);
	TestEqual(TEXT("Two parts and two hurtboxes still report that Actor only once"), Receiver->Hits.Num(), 1);
	Trace->EndTrace(Source);
	OtherArmBox->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	SecondTarget->SetWorldLocation(FVector(0, 60, 0));
	SecondTarget->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	Receiver->Hits.Reset();
	Receiver->bEndAttackOnHit = true;
	TestFalse(TEXT("Initial contact may synchronously end a multipart trace"), Start(TEXT("InterruptedParts")));
	TestEqual(TEXT("Ending the first part callback suppresses the other part's candidate"), Receiver->Hits.Num(), 1);
	TestFalse(TEXT("Multipart callback cancellation closes the window"), Trace->IsTracing());
	TestFalse(TEXT("Multipart callback cancellation blocks a late reopen"), Start(TEXT("LateParts")));
	Receiver->bEndAttackOnHit = false;
	Trace->BeginAttack();
	SecondTarget->SetCollisionEnabled(ECollisionEnabled::NoCollision);

	SocketMesh->FindSocket(TEXT("hand_r"))->RelativeLocation = FVector::ZeroVector;
	Data->Parts.SetNum(1);
	Data->Parts[0] = FAIAttackTracePart();
	Data->Parts[0].Shape = EAIAttackTraceShape::Box;
	Data->Parts[0].BoxHalfExtent = FVector(40, 5, 5);
	FirstTarget->SetBoxExtent(FVector(2.0f));
	FirstTarget->SetWorldLocation(FVector(0, 30, 0));
	Receiver->Hits.Reset();
	TestTrue(TEXT("An unrotated narrow box opens"), Start(TEXT("BoxUnrotated")));
	Trace->EndTrace(Source);
	TestEqual(TEXT("The narrow box does not reach sideways"), Receiver->Hits.Num(), 0);
	Data->Parts[0].BoxRotation = FRotator(0, 90, 0);
	TestTrue(TEXT("A rotated box opens"), Start(TEXT("BoxRotated")));
	Trace->EndTrace(Source);
	TestEqual(TEXT("Box rotation turns the long axis toward the target"), Receiver->Hits.Num(), 1);
	Data->Parts[0].BoxHalfExtent = FVector(5.0f);
	Receiver->Hits.Reset();
	TestTrue(TEXT("A smaller box opens"), Start(TEXT("BoxSmall")));
	Trace->EndTrace(Source);
	TestEqual(TEXT("Box half extent changes the actual query size"), Receiver->Hits.Num(), 0);
	Data->Parts[0].BaseOffset = FVector(0, 30, 0);
	TestTrue(TEXT("A box can be offset relative to its socket"), Start(TEXT("BoxOffset")));
	Trace->EndTrace(Source);
	TestEqual(TEXT("The local box offset moves its actual query center"), Receiver->Hits.Num(), 1);
	Receiver->Hits.Reset();
	Data->Parts[0].BaseOffset = FVector::ZeroVector;
	Data->Parts[0].BoxHalfExtent = FVector(40, 5, 5);
	FirstTarget->SetWorldLocation(FVector(300, 30, 0));
	TestTrue(TEXT("A moving box opens without initial contact"), Start(TEXT("BoxMovement")));
	Mesh->SetWorldLocation(FVector(600, 0, 0));
	Trace->EndTrace(Source);
	TestEqual(TEXT("Final box translation sweeps the target between endpoints"), Receiver->Hits.Num(), 1);
	Data->Parts[0].BoxHalfExtent = FVector::ZeroVector;
	TestFalse(TEXT("A box with zero half extent is rejected"), Start(TEXT("InvalidBox")));

	Trace->EndAttack();
	AAICombatTestDummy* Dummy = World->SpawnActor<AAICombatTestDummy>();
	// A transient world without a GameMode may not dispatch actor BeginPlay.
	if (!Dummy->HasActorBegunPlay()) { Dummy->DispatchBeginPlay(); }
	FHitResult DamageHit;
	DamageHit.HitObjectHandle = FActorInstanceHandle(Dummy);
	const auto Apply = [&](float Damage, bool Guardable = true)
	{
		return UBossDamageLibrary::ApplyDamage(Dummy->GetAbilitySystemComponent(), Dummy, DamageHit,
			Damage, Guardable, UBossDamageEffect::StaticClass());
	};
	TestTrue(TEXT("SetByCaller GE applies damage"), Apply(20.0f));
	TestEqual(TEXT("First strike uses whole pattern damage"), Dummy->Health, 80.0f);
	TestTrue(TEXT("Second strike applies the same damage"), Apply(20.0f));
	TestEqual(TEXT("Two strikes each deal twenty"), Dummy->Health, 60.0f);
	Dummy->bPerfectGuardTestMode = true;
	Dummy->ResetTest();
	TestFalse(TEXT("Guardable hit is blocked by receiving ASC tag"), Apply(35.0f));
	TestEqual(TEXT("Perfect Guard preserves health"), Dummy->Health, 100.0f);
	TestTrue(TEXT("Unguardable hit ignores Perfect Guard tag"), Apply(35.0f, false));
	TestEqual(TEXT("Unguardable damage reaches health"), Dummy->Health, 65.0f);
	TestFalse(TEXT("Zero damage is not applied"), Apply(0.0f));
	TestFalse(TEXT("Negative damage cannot heal"), Apply(-10.0f));
	TestTrue(TEXT("Lethal damage applies"), Apply(1000.0f, false));
	TestEqual(TEXT("Health cannot become negative"), Dummy->Health, 0.0f);
	Dummy->ResetTest();
	TestEqual(TEXT("Reset restores test health"), Dummy->Health, 100.0f);
	World->EndPlay(EEndPlayReason::Quit);
	GEngine->DestroyWorldContext(World);
	World->DestroyWorld(false);
	return true;
}

#endif
