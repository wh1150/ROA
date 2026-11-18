#if WITH_DEV_AUTOMATION_TESTS

#include "Character/TerMuleCarrier.h"
#include "Character/TerCharacter.h"
#include "Character/SilkTrap/TerSilkTrapSpider.h"
#include "AbilitySystem/TerAbilitySystemComponent.h"
#include "AI/Combat/TerAIHurtboxComponent.h"
#include "Boss/TerBossArmorComponent.h"
#include "Camera/CameraActor.h"
#include "Combat/Component/TerCombatComponent.h"
#include "Combat/Component/TerMonsterDamageReceiverComponent.h"
#include "Combat/Damage/TerCombatHitDispatcher.h"
#include "Combat/TerCombatGameplayTags.h"
#include "Common/TerSilkTrapAttackGroup.h"
#include "Components/BoxComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "ControlRig.h"
#include "ControlRigComponent.h"
#include "Data/TerEnemyAttributeSet.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "TimerManager.h"
#include "Misc/AutomationTest.h"
#include "Misc/ScopeExit.h"
#include "UObject/Package.h"
#include "UObject/Script.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTerMuleCarrierTest, "Ter.SilkTrap.MuleCarrier",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FTerMuleCarrierTest::RunTest(const FString& Parameters)
{
	FEditorScriptExecutionGuard ScriptGuard;
	UClass* MuleBP = LoadClass<ATerMuleCarrier>(nullptr, TEXT("/Game/Ter/Enemy/MULE/Blueprint/BP_MuleCarrier.BP_MuleCarrier_C"));
	UClass* SpiderBP = LoadClass<ATerSilkTrapSpider>(nullptr, TEXT("/Game/Ter/Enemy/SilkTrap/Blueprint/BP_SilkTrap_Spider.BP_SilkTrap_Spider_C"));
	if (!TestNotNull(TEXT("Placeable MULE Blueprint"), MuleBP) || !TestNotNull(TEXT("Existing spider Blueprint"), SpiderBP)) return false;
	UWorld* World = UWorld::CreateWorld(EWorldType::Game, false);
	GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(World);
	World->InitializeActorsForPlay(FURL());
	ON_SCOPE_EXIT
	{
		UPackage* Package = World->GetPackage();
		World->DestroyWorld(false);
		GEngine->DestroyWorldContext(World);
		Package->SetDirtyFlag(false);
	};
	ATerMuleCarrier* Mule = World->SpawnActor<ATerMuleCarrier>(MuleBP);
	Mule->GetAbilitySystemComponent()->AddAttributeSetSubobject(Mule->Attributes.Get());
	Mule->AbilitySystem->InitAbilityActorInfo(Mule, Mule);
	Mule->AbilitySystem->SetNumericAttributeBase(UTerEnemyAttributeSet::GetMaxHealthAttribute(), 10000);
	Mule->AbilitySystem->SetNumericAttributeBase(UTerEnemyAttributeSet::GetHealthAttribute(), 10000);
	Mule->Combat->InitializeWithAbilitySystem(Mule->AbilitySystem);
	Mule->DamageReceiver->InitializeWithAbilitySystem(Mule->AbilitySystem);
	Mule->Armor->RestoreArmor();
	TestEqual(TEXT("Default scatter count"), Mule->MineCount, 20);
	TestEqual(TEXT("Outer radius matches the scale-30 sphere"), Mule->MineScatterOuterRadius, 1500.0f);
	TestEqual(TEXT("The central hole leaves room for MULE and its legs"), Mule->MineScatterInnerRadius, 650.0f);
	TestEqual(TEXT("Frontal spider summoning is disabled by default"), Mule->SpiderCount, 0);
	TestNotNull(TEXT("Mine class reference"), Mule->SpiderMineClass.Get());
	TestNotNull(TEXT("Betty class reference"), Mule->BouncingBettyClass.Get());
	TestNotNull(TEXT("Procedural rig class reference"), Mule->ProceduralRigClass.Get());
	TestEqual(TEXT("Only the two breakable front legs plus the implicit body pivot"), Mule->GetLockOnPoints().Num(), 2);
	FVector Location;
	TestTrue(TEXT("Body is initially eligible"), Mule->TryGetLockOnLocation(Location));
	for (const FTerLockOnPointDefinition& Point : Mule->GetLockOnPoints())
		TestTrue(TEXT("Every leg resolves a real bone and valid armor gauge"), Mule->TryGetLockOnPointLocation(Point.PointId, Location));
	ATerSilkTrapSpider* Source = World->SpawnActor<ATerSilkTrapSpider>(SpiderBP);
	Source->GetAbilitySystemComponent()->InitAbilityActorInfo(Source, Source);
	ATerSilkTrapSpider* Other = World->SpawnActor<ATerSilkTrapSpider>(SpiderBP);
	Source->SetAttackGroup(Mule->SpiderGroup);
	Other->SetAttackGroup(Mule->SpiderGroup);
	UTerSilkTrapAttackGroup* Group = Mule->SpiderGroup;
	TestTrue(TEXT("First robot gets the attack token"), Group->TryBeginAttack(Source));
	TestFalse(TEXT("A second robot cannot attack simultaneously"), Group->TryBeginAttack(Other));
	Group->FinishAttack(Other);
	TestFalse(TEXT("Non-owner cannot release the token"), Group->TryBeginAttack(Other));
	Group->FinishAttack(Source);
	TestFalse(TEXT("Shared cooldown starts when attack finishes"), Group->TryBeginAttack(Other));
	for (int32 Step = 0; Step < 15; ++Step) World->Tick(LEVELTICK_All, 0.1f);
	TestTrue(TEXT("Another robot can attack after the shared cooldown"), Group->TryBeginAttack(Other));
	Group->FinishAttack(Other);

	// Actual attack state and interruption must honor the shared token, not only the group API.
	for (int32 Step = 0; Step < 15; ++Step) World->Tick(LEVELTICK_All, 0.1f);
	Source->StartAttack();
	Other->StartAttack();
	TestTrue(TEXT("First robot starts its authored attack animation"), Source->bAttacking);
	TestFalse(TEXT("Second robot waits while the first attacks"), Other->bAttacking);
	Source->HandleCombatHit(FVector::ForwardVector, Other);
	TestFalse(TEXT("A hit interrupts the active attack"), Source->bAttacking);
	Other->StartAttack();
	TestFalse(TEXT("Interrupting an attack still enforces group cooldown"), Other->bAttacking);
	World->GetTimerManager().ClearAllTimersForObject(Source);
	Source->bDying = false;

	Source->SetActorLocation(FVector(0, 0, 600));
	const FVector Landing(1000, 0, 100);
	Source->LaunchFromCarrier(Landing, 1, 300);
	Source->Tick(0.5f);
	TestTrue(TEXT("Carrier launch rises above the straight start-end line"), Source->GetActorLocation().Z > 350);
	TestTrue(TEXT("AI stays suspended throughout the launch"), Source->IsDeployingFromCarrier());
	FHitResult Ground;
	Ground.ImpactNormal = FVector::UpVector;
	Source->Landed(Ground);
	TestFalse(TEXT("Ground contact ends deployment"), Source->IsDeployingFromCarrier());
	TestTrue(TEXT("Ground contact re-enables the spider hurtbox"), Source->Hurtbox->GetCollisionEnabled() == ECollisionEnabled::QueryOnly);
	FTerCombatHitDispatchParams Counter;
	Counter.SourceAbilitySystem = Source->GetAbilitySystemComponent();
	Counter.Target = Other;
	Counter.FixedDamage = 1;
	Counter.HitId = TerCombatGameplayTags::Attack_PerfectGuardCounter.GetTag().GetTagName();
	Counter.AttackDirection = FVector::ForwardVector;
	TestTrue(TEXT("A standalone robot accepts a perfect guard counter"), FTerCombatHitDispatcher::Dispatch(Counter));
	TestTrue(TEXT("A parried robot falls backward before its harmless-to-player explosion"),
		World->GetTimerManager().IsTimerActive(Other->KnockTimer) && !World->GetTimerManager().IsTimerActive(Other->KnockFuseTimer));
	World->GetTimerManager().ClearAllTimersForObject(Other);
	// Spread the test boxes apart so blast geometry cannot accidentally touch an adjacent leg.
	for (int32 Index = 0; Index < 4; ++Index)
	{
		Mule->LegHurtboxes[Index]->DetachFromComponent(FDetachmentTransformRules::KeepWorldTransform);
		Mule->LegHurtboxes[Index]->SetWorldLocation(FVector(Index * 1000, 0, 500));
	}
	const FVector First = Mule->LegHurtboxes[0]->GetComponentLocation();
	Mule->ReceiveTrapExplosion(First + FVector(0, 1000, 0), 100, 300, Source->GetAbilitySystemComponent(), Source);
	TestEqual(TEXT("A blast outside the leg bounds does nothing"), Mule->GetBrokenLegCount(), 0);
	Source->ExplosionRadius = 100;
	Source->LastAttacker.Reset();
	Source->Explode(false, true, &First);
	TestTrue(TEXT("Reflected explosion consumes the trap"), Source->GetTrapState() == ETerSilkTrapState::Dead);
	TestEqual(TEXT("One reflected mine breaks one full leg armor gauge"), Mule->GetBrokenLegCount(), 1);
	TestEqual(TEXT("A broken leg switches the corresponding procedural contact bit"), Mule->BrokenLegMask, 1);
	TestEqual(TEXT("MULE has baked debris for all four leg entries"), Mule->LegDebris.Num(), 4);
	for (int32 Index = 0; Index < Mule->LegDebris.Num(); ++Index)
	{
		const FTerMuleLegDebris& Part = Mule->LegDebris[Index];
		if (Index < 2)
			TestTrue(TEXT("Each front leg has reviewed fragments and its own hide slot"),
				!Part.Pieces.IsEmpty() && Part.Pieces[0].Mesh != nullptr && Part.HiddenMaterialSlot != INDEX_NONE);
		else TestTrue(TEXT("Unedited rear legs have no detachable pieces"), Part.Pieces.IsEmpty() && Part.HiddenMaterialSlot == INDEX_NONE);
	}
	TestFalse(TEXT("Only the deleted FL polygons are hidden"), Mule->GetMesh()->IsMaterialSectionShown(Mule->LegDebris[0].HiddenMaterialSlot, 0));
	TestTrue(TEXT("The other leg's deleted polygons stay visible until that leg breaks"), Mule->GetMesh()->IsMaterialSectionShown(Mule->LegDebris[1].HiddenMaterialSlot, 0));
	TestFalse(TEXT("Retained link bones are never hidden with the deleted polygons"), Mule->GetMesh()->IsBoneHiddenByName(TEXT("Leg_FL_Lower05")));
	Mule->UpdateBodyPresentation(0.12f);
	const FVector Push = Mule->GetMesh()->GetComponentTransform().InverseTransformVectorNoScale(Mule->LegBreakPushWorld);
	TestTrue(TEXT("A broken leg pushes the torso away from the blast"),
		FVector::DotProduct(Mule->BodyPresentation.GetTranslation(), Push) > 30.0);
	TestTrue(TEXT("A broken leg leans the torso along its recoil direction"),
		FVector::DotProduct(Mule->BodyPresentation.GetRotation().RotateVector(FVector::UpVector), Push) > 0.1);
	Mule->UpdateBodyPresentation(1.2f);
	TestTrue(TEXT("The short break reaction fully recovers"), Mule->LegBreakReactionElapsed >= 1.2f
		&& Mule->BodyPresentation.GetTranslation().Size2D() < 0.1);
	TestTrue(TEXT("An idle damaged carrier keeps its normal body height; the gait owns support failure"),
		FMath::Abs(Mule->BodyPresentation.GetTranslation().Z) < 10.0);
	TestFalse(TEXT("One broken leg does not kill MULE"), Mule->IsDestroyed());
	TestTrue(TEXT("Reflected blast also deals health damage"), Mule->Attributes->GetHealth() < 10000);
	TestFalse(TEXT("Broken leg stops being a lock-on point"), Mule->TryGetLockOnPointLocation(TEXT("Leg_FL"), Location));
	Mule->ReceiveTrapExplosion(First, 100, 300, Source->GetAbilitySystemComponent(), Source);
	TestEqual(TEXT("Repeated explosions on one leg cannot count as two legs"), Mule->GetBrokenLegCount(), 1);
	Mule->ReceiveTrapExplosion(Mule->LegHurtboxes[1]->GetComponentLocation(), 100, 300, Source->GetAbilitySystemComponent(), Source);
	TestEqual(TEXT("Two distinct legs destroyed"), Mule->GetBrokenLegCount(), 2);
	TestTrue(TEXT("Both front legs cause collapse while the body is still alive"), Mule->IsDowned() && !Mule->IsDestroyed());
	TestTrue(TEXT("Collapse leaves health for normal attacks"), Mule->Attributes->GetHealth() > 0);
	const FVector DownedAt = Mule->GetActorLocation();
	Mule->Tick(2.0f);
	TestTrue(TEXT("A collapsed carrier cannot translate"), Mule->GetActorLocation().Equals(DownedAt));
	TestTrue(TEXT("The body falls forward and down"), Mule->BodyPresentation.GetTranslation().Z < -95);
	Mule->DeployMines();
	TestTrue(TEXT("Collapse prevents further deployment"), Mule->DeploymentPhase == ETerMuleDeploymentPhase::Idle);
	// The groggy window ends: the carrier rewinds its collapse and stands again on the stumps.
	Mule->UpdateBodyPresentation(Mule->GroggyDuration - Mule->DownedElapsed + 0.01f);
	TestTrue(TEXT("The groggy window ends in a recovery"), Mule->bRecovering && Mule->RigDownedTime < 1.6);
	Mule->UpdateBodyPresentation(Mule->RecoverDuration);
	TestTrue(TEXT("The carrier stands again on its broken front legs"), !Mule->IsDowned() && !Mule->bRecovering && Mule->RigDownedTime < 0.0);
	TestTrue(TEXT("Standing up does not move the carrier"), Mule->GetActorLocation().Equals(DownedAt));
	TestTrue(TEXT("The stumps lean the standing body forward and down"), Mule->BodyPresentation.GetTranslation().Z < -20);
	Mule->CheckBrokenLegs(nullptr);
	TestFalse(TEXT("Broken front legs never collapse it a second time"), Mule->IsDowned());
	ATerSilkTrap* CarrierMine = Mule->SpawnTrap(Mule->SpiderMineClass, Mule->GetActorLocation() + FVector(900, 0, 0));
	ATerSilkTrap* CarrierSpider = Mule->SpawnTrap(Mule->SpiderClass, Mule->GetActorLocation() + FVector(0, 900, 0));
	// A mine the carrier did not lay, embedded right next to it.
	ATerSilkTrap* ForeignMine = Mule->SpiderMineClass ? World->SpawnActor<ATerSilkTrap>(Mule->SpiderMineClass,
		Mule->GetActorLocation() + FVector(0, -700, 0), FRotator::ZeroRotator) : nullptr;
	TestNotNull(TEXT("The carrier deploys its own mine"), CarrierMine);
	TestNotNull(TEXT("A foreign mine is placed next to the carrier"), ForeignMine);
	FTerCombatHitDispatchParams FinishHit;
	FinishHit.SourceAbilitySystem = Source->GetAbilitySystemComponent();
	FinishHit.Target = Mule;
	FinishHit.FixedDamage = 20000;
	FinishHit.HitResult.Component = Mule->BodyHurtbox;
	TestTrue(TEXT("Ordinary combat damage can kill the exposed body"), FTerCombatHitDispatcher::Dispatch(FinishHit));
	TestTrue(TEXT("HP depletion, rather than the second leg, destroys the carrier"), Mule->IsDestroyed());
	TestTrue(TEXT("Carrier enters shared combat death state"), Mule->Combat->IsDead());
	TestEqual(TEXT("Death clears health"), Mule->Attributes->GetHealth(), 0.0f);
	TestFalse(TEXT("Dead MULE cannot be locked on"), Mule->TryGetLockOnLocation(Location));
	if (CarrierMine) TestTrue(TEXT("The carrier's mines detonate harmlessly when it dies"), CarrierMine->GetTrapState() == ETerSilkTrapState::Dead);
	if (CarrierSpider) TestTrue(TEXT("Its spiders are not detonated with the mines"), CarrierSpider->GetTrapState() != ETerSilkTrapState::Dead);
	if (ForeignMine) TestTrue(TEXT("Mines the carrier did not lay are left alone, even nearby"), ForeignMine->GetTrapState() != ETerSilkTrapState::Dead);
	TestTrue(TEXT("The dead carrier stays as a visible corpse"), Mule->GetMesh()->IsVisible() && Mule->GetLifeSpan() == 0.0f);
	Mule->UpdateCorpse(Mule->PowerDownDuration + 0.01f);
	TestFalse(TEXT("The corpse freezes its slumped pose"), Mule->ProceduralRig->IsComponentTickEnabled() || Mule->GetMesh()->IsComponentTickEnabled());
	TestTrue(TEXT("A carrier killed standing topples onto its left side"), Mule->BodyPresentation.GetRotation().GetUpVector().X > 0.1);
	Mule->UpdateCorpse(Mule->CorpseSpiderDelay + Mule->CorpseSpiderInterval * Mule->CorpseSpiderCount);
	TArray<ATerSilkTrapSpider*> CorpseSpiders;
	for (TActorIterator<ATerSilkTrapSpider> It(World); It; ++It)
		if (It->IsCrawlingDownCarrier()) CorpseSpiders.Add(*It);
	TestEqual(TEXT("Spider robots crawl out of the corpse's head"), CorpseSpiders.Num(), Mule->SpiderClass ? Mule->CorpseSpiderCount : 0);
	for (ATerSilkTrapSpider* Spider : CorpseSpiders) Spider->TickTrap(30.0f, nullptr);
	bool bStillCrawling = false;
	for (const ATerSilkTrapSpider* Spider : CorpseSpiders) bStillCrawling |= Spider->IsCrawlingDownCarrier();
	TestFalse(TEXT("Corpse spiders reach the ground and start fighting"), bStillCrawling);
	TestFalse(TEXT("A finished corpse stops frame work"), Mule->IsActorTickEnabled());
	Source->SetActorLocation(FVector(5000, 0, 500));
	Other->SetActorLocation(FVector(6000, 0, 500));

	ATerMuleCarrier* WeakPointProbe = World->SpawnActor<ATerMuleCarrier>(MuleBP);
	WeakPointProbe->AbilitySystem->AddAttributeSetSubobject(WeakPointProbe->Attributes.Get());
	WeakPointProbe->AbilitySystem->InitAbilityActorInfo(WeakPointProbe, WeakPointProbe);
	WeakPointProbe->AbilitySystem->SetNumericAttributeBase(UTerEnemyAttributeSet::GetMaxHealthAttribute(), 10000);
	WeakPointProbe->AbilitySystem->SetNumericAttributeBase(UTerEnemyAttributeSet::GetHealthAttribute(), 10000);
	WeakPointProbe->Combat->InitializeWithAbilitySystem(WeakPointProbe->AbilitySystem);
	WeakPointProbe->DamageReceiver->InitializeWithAbilitySystem(WeakPointProbe->AbilitySystem);
	WeakPointProbe->Armor->RestoreArmor();
	TestEqual(TEXT("Authored body health"), WeakPointProbe->InitialHealth, 10000.0f);
	TestEqual(TEXT("Only front legs have armor"), WeakPointProbe->Armor->ArmorEntries.Num(), 2);
	for (int32 Index = 0; Index < 2; ++Index)
	{
		WeakPointProbe->LegHurtboxes[Index]->DetachFromComponent(FDetachmentTransformRules::KeepWorldTransform);
		WeakPointProbe->LegHurtboxes[Index]->SetWorldRotation(FRotator::ZeroRotator);
		WeakPointProbe->LegHurtboxes[Index]->SetWorldScale3D(FVector::OneVector);
		WeakPointProbe->LegHurtboxes[Index]->SetBoxExtent(FVector(48, 48, 55));
		WeakPointProbe->LegHurtboxes[Index]->SetWorldLocation(FVector(Index == 0 ? -60 : 60, 0, 500));
	}
	// Both oriented boxes intersect the same blast; even this artificial worst case must consume only one leg.
	// A saved instance can still contain the old subtree bake; presentation must use the current class selection.
	WeakPointProbe->LegDebris[0].HiddenMaterialSlot = INDEX_NONE;
	WeakPointProbe->LegDebris[0].Pieces.Reset();
	WeakPointProbe->ReceiveTrapExplosion(FVector(0, 0, 500), 250, 1, Other->GetAbilitySystemComponent(), Other);
	TestEqual(TEXT("An overlapping blast never breaks both legs"), WeakPointProbe->GetBrokenLegCount(), 1);
	TestFalse(TEXT("Stale placed-actor data cannot hide the retained bone chain"), WeakPointProbe->GetMesh()->IsBoneHiddenByName(TEXT("Leg_FL_Lower05")));
	TestFalse(TEXT("Stale placed-actor data still hides the current class's deleted polygons"), WeakPointProbe->GetMesh()->IsMaterialSectionShown(Mule->LegDebris[0].HiddenMaterialSlot, 0));
	FBossArmorEntryState FrontState;
	WeakPointProbe->Armor->GetArmorEntryState(TEXT("Leg_FR"), FrontState);
	TestEqual(TEXT("The unselected front leg keeps its full 1000 armor"), FrontState.CurrentArmor, 1000.0f);
	TestTrue(TEXT("A one-damage blast still strips exactly 1000 armor from the selected leg"), WeakPointProbe->BrokenLegMask == 1);
	FTerCombatHitDispatchParams SwordHit;
	SwordHit.SourceAbilitySystem = Other->GetAbilitySystemComponent();
	SwordHit.Target = WeakPointProbe;
	SwordHit.FixedDamage = 250;
	SwordHit.HitResult.Component = WeakPointProbe->LegHurtboxes[1];
	for (int32 Index = 0; Index < 4; ++Index)
	{
		FTerCombatHitDispatcher::Dispatch(SwordHit);
		WeakPointProbe->Armor->GetArmorEntryState(TEXT("Leg_FR"), FrontState);
		TestEqual(TEXT("Normal hits consume the front armor gauge"), FrontState.CurrentArmor, 1000.0f - 250.0f * (Index + 1));
	}
	TestTrue(TEXT("Normal attacks on both front legs also cause collapse"), WeakPointProbe->IsDowned() && !WeakPointProbe->IsDestroyed());
	ATerCharacter* Executor = World->SpawnActor<ATerCharacter>();
	Executor->SetActorLocation(WeakPointProbe->GetActorLocation() + FVector(250, 0, 0));
	TestFalse(TEXT("Execution waits for the fall to finish"), WeakPointProbe->CanInteract_Implementation(Executor));
	WeakPointProbe->UpdateBodyPresentation(1.2f);
	Executor->SetActorLocation(WeakPointProbe->GetActorLocation() - FVector(250, 0, 0));
	TestFalse(TEXT("Rear execution is rejected"), WeakPointProbe->CanInteract_Implementation(Executor));
	Executor->SetActorLocation(WeakPointProbe->GetActorLocation() + FVector(250, 0, 0));
	TArray<FTerInteractionOption> ExecutionOptions;
	WeakPointProbe->GetInteractionOptions_Implementation(Executor, ExecutionOptions);
	TestEqual(TEXT("The exposed front supplies one execution interaction"), ExecutionOptions.Num(), 1);
	if (ExecutionOptions.Num() == 1)
		TestFalse(TEXT("The execution presentation needs the player's ability system to start"),
			WeakPointProbe->ExecuteInteractionOption_Implementation(Executor, ExecutionOptions[0]));
	TestFalse(TEXT("A rejected execution leaves the carrier downed"), WeakPointProbe->IsDestroyed());
	TestTrue(TEXT("The downed carrier can still be executed"), WeakPointProbe->CanBeExecuted(Executor));
	WeakPointProbe->BeginExecution(Executor);
	TestFalse(TEXT("An executing carrier offers no second interaction"), WeakPointProbe->CanInteract_Implementation(Executor));
	FTerCombatHitDispatchParams StrayHit = SwordHit;
	StrayHit.FixedDamage = 20000;
	StrayHit.HitResult.Component = WeakPointProbe->BodyHurtbox;
	FTerCombatHitDispatcher::Dispatch(StrayHit);
	TestFalse(TEXT("Other damage cannot kill the carrier during its execution"), WeakPointProbe->IsDestroyed());
	WeakPointProbe->NotifyExecutionBeat(ETerExecutionBeat::Buck);
	WeakPointProbe->UpdateBodyPresentation(0.8f);
	const FVector BuckUp = WeakPointProbe->BodyPresentation.GetRotation().RotateVector(FVector::UpVector);
	TestTrue(TEXT("Bucking pitches the body away from the prone lean"), BuckUp.Y < 0.0);
	FName AnchorBone;
	FTransform AnchorRelative;
	TestNotNull(TEXT("The body supplies a climbing anchor"), WeakPointProbe->GetExecutionAnchor(ETerExecutionBeat::Climb, AnchorBone, AnchorRelative));
	WeakPointProbe->GetExecutionAnchor(ETerExecutionBeat::Slash, AnchorBone, AnchorRelative);
	TestEqual(TEXT("The slash anchor is the head"), AnchorBone, FName(TEXT("Head")));
	WeakPointProbe->NotifyExecutionEnded(false);
	TestTrue(TEXT("An interrupted execution kills the carrier without the finale and leaves its corpse"), WeakPointProbe->IsDestroyed()
		&& WeakPointProbe->GetMesh()->IsVisible());
	WeakPointProbe->UpdateCorpse(WeakPointProbe->PowerDownDuration + 0.01f);
	TestTrue(TEXT("A carrier killed while groggy loses its head"), WeakPointProbe->GetMesh()->IsBoneHiddenByName(WeakPointProbe->ExecutionSlashBone));
	TestTrue(TEXT("Its legs go limp as it collapses"), WeakPointProbe->WakeProgress < 0.01f);
	Executor->Destroy();

	AActor* Floor = World->SpawnActor<AActor>();
	UBoxComponent* FloorBox = NewObject<UBoxComponent>(Floor);
	Floor->SetRootComponent(FloorBox);
	FloorBox->SetBoxExtent(FVector(10000, 10000, 50));
	FloorBox->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
	FloorBox->SetCollisionObjectType(ECC_WorldStatic);
	FloorBox->SetCollisionResponseToAllChannels(ECR_Block);
	FloorBox->RegisterComponent();
	FloorBox->SetWorldLocation(FVector(0, 0, -50));
	ATerSilkTrap* ArcProbe = World->SpawnActor<ATerSilkTrap>(Mule->SpiderMineClass);
	ArcProbe->SetActorLocation(FVector(0, -2000, 600));
	ArcProbe->LaunchFromCarrier(FVector(1200, -2000, 300), 1.0f, 300.0f, true);
	ArcProbe->Tick(1.0f);
	TestTrue(TEXT("An airborne endpoint does not switch to gravity-only falling"), ArcProbe->bFollowingDeploymentArc);
	ArcProbe->Tick(0.1f);
	TestTrue(TEXT("Past the endpoint the mine keeps travelling forward along the curve"), ArcProbe->GetActorLocation().X > 1300 && ArcProbe->GetActorLocation().Z > 35);
	TestTrue(TEXT("The mine remains folded until actual contact"), ArcProbe->bDeploymentFolded);
	ArcProbe->Tick(0.1f);
	TestFalse(TEXT("Actual floor contact completes deployment without a vertical falling phase"), ArcProbe->IsDeployingFromCarrier());
	const double FloorGap = ArcProbe->GetActorLocation().Z - ArcProbe->GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
	TestTrue(FString::Printf(TEXT("The landing capsule reaches the floor with CharacterMovement clearance (gap %.3f cm)"), FloorGap),
		FloorGap >= -0.1 && FloorGap <= UCharacterMovementComponent::MAX_FLOOR_DIST + 0.1);
	ArcProbe->Destroy();
	APlayerController* PC = World->SpawnActor<APlayerController>();
	ACharacter* Player = World->SpawnActor<ACharacter>();
	Player->SetActorLocation(FVector(1500, 0, 100));
	PC->Possess(Player);
	TestTrue(TEXT("Test controller possesses the target pawn"), PC->GetPawn() == Player);
	ATerMuleCarrier* Launcher = World->SpawnActor<ATerMuleCarrier>(MuleBP);
	Launcher->SetActorLocation(FVector(0, 0, 180));
	Launcher->UpdateFacing(FRotator(0, 12, 0).Vector(), 0.2f, false);
	TestTrue(TEXT("Small stationary aim keeps the leg frame unchanged"), FMath::IsNearlyZero(Launcher->GetActorRotation().Yaw));
	TestTrue(TEXT("Small stationary aim twists the body toward the player"), FMath::IsNearlyEqual(Launcher->BodyAimYaw, 12.0f, 0.01f));
	TestFalse(TEXT("Small stationary aim does not request leg rotation"), Launcher->bTurningWithLegs);
	Launcher->UpdateBodyPresentation(0.0f);
	TestTrue(TEXT("The body yaw reaches the additive pose used after planted foot targets"), FMath::IsNearlyEqual(Launcher->BodyPresentation.Rotator().Yaw, 12.0, 0.1));
	Launcher->UpdateFacing(FRotator(0, 19, 0).Vector(), 0.2f, false);
	TestTrue(TEXT("Staying inside the threshold does not shuffle the feet"), FMath::IsNearlyZero(Launcher->GetActorRotation().Yaw));
	Launcher->UpdateFacing(FRotator(0, 25, 0).Vector(), 0.1f, false);
	TestTrue(TEXT("Crossing the body threshold starts leg rotation"), Launcher->bTurningWithLegs && Launcher->GetActorRotation().Yaw > 0);
	const float TurningYaw = Launcher->GetActorRotation().Yaw;
	Launcher->UpdateFacing(FRotator(0, TurningYaw + 12, 0).Vector(), 0.1f, false);
	TestTrue(TEXT("Leg rotation continues below the entry threshold instead of chattering"), Launcher->bTurningWithLegs && Launcher->GetActorRotation().Yaw > TurningYaw);
	for (int32 Step = 0; Step < 20; ++Step) Launcher->UpdateFacing(FRotator(0, 18, 0).Vector(), 0.1f, false);
	TestFalse(TEXT("Leg rotation ends after alignment reaches the smaller stop angle"), Launcher->bTurningWithLegs);
	Launcher->SetActorRotation(FRotator(0, 179, 0));
	Launcher->UpdateFacing(FRotator(0, -175, 0).Vector(), 0.2f, false);
	TestTrue(TEXT("Crossing the signed yaw boundary is treated as a small aim change"), FMath::IsNearlyEqual(Launcher->GetActorRotation().Yaw, 179.0, 0.01) && !Launcher->bTurningWithLegs);
	Launcher->SetActorRotation(FRotator::ZeroRotator);
	Launcher->BodyAimYaw = 0;
	FVector FloorPoint;
	TestTrue(TEXT("Scatter destinations resolve the test floor"), Launcher->FindLandingLocation(FVector(700, 0, 180), FloorPoint));
	FloorBox->SetCollisionObjectType(ECC_WorldDynamic);
	TestTrue(TEXT("BlockAllDynamic test-map floors also accept mine and spider landings"), Launcher->FindLandingLocation(FVector(700, 0, 180), FloorPoint));
	AActor* Trigger = World->SpawnActor<AActor>();
	UBoxComponent* TriggerBox = NewObject<UBoxComponent>(Trigger);
	Trigger->SetRootComponent(TriggerBox);
	TriggerBox->SetBoxExtent(FVector(500, 500, 50));
	TriggerBox->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	TriggerBox->SetCollisionObjectType(ECC_WorldDynamic);
	TriggerBox->SetCollisionResponseToAllChannels(ECR_Overlap);
	TriggerBox->RegisterComponent();
	TriggerBox->SetWorldLocation(FVector(700, 0, 300));
	TestTrue(TEXT("An overlap detector above the field does not hide the actual floor"), Launcher->FindLandingLocation(FVector(700, 0, 180), FloorPoint));
	TestTrue(TEXT("Landing targets stay at floor height under detection volumes"), FMath::IsNearlyEqual(FloorPoint.Z, 37.0, 0.1));
	Trigger->Destroy();
	Launcher->UpdateBodyPresentation(0.75f);
	const FTransform QuietPose = Launcher->BodyPresentation;
	Launcher->UpdateBodyPresentation(0.75f);
	TestTrue(TEXT("Undetected lowered rest has no idle body motion"), QuietPose.Equals(FTransform::Identity)
		&& Launcher->BodyPresentation.Equals(QuietPose));
	TestEqual(TEXT("Before detection, the carrier rests with its body lowered"), Launcher->WakeProgress, 0.0f);
	TestEqual(TEXT("Resting machinery does not vent steam"), Launcher->RiseSteamMask, uint16(0));
	TestNotNull(TEXT("Single jet steam is assigned before combat"), Launcher->RiseSteamFX.Get());
	Launcher->Tick(0.1f);
	TestTrue(TEXT("Detection starts the rise and holds locomotion"), Launcher->bEngaged && Launcher->WakeProgress > 0.0f
		&& Launcher->WakeProgress < 1.0f && Launcher->ConsumeMovementInputVector().IsNearlyZero());
	Launcher->UpdateBodyPresentation(Launcher->RiseDuration);
	TestEqual(TEXT("The body rise reaches the standing state"), Launcher->WakeProgress, 1.0f);
	TestEqual(TEXT("The rise vent schedule ends at the standing pose"), Launcher->RiseSteamMask, uint16(0x0fff));
	Launcher->GetCharacterMovement()->Velocity = FVector(100, 0, 0);
	Launcher->UpdateSteam(0.1f);
	TestTrue(TEXT("Locomotion starts independent outlet timers"), Launcher->bSteamMotionActive);
	for (float& Delay : Launcher->MotionSteamDelays) Delay = 10.0f;
	Launcher->MotionSteamDelays[1] = -1.0f;
	Launcher->SteamPulseCooldown = 0.0f;
	Launcher->UpdateSteam(0.1f);
	TestTrue(TEXT("The due knee outlet resets its own random interval"), Launcher->MotionSteamDelays[1] >= 3.0f);
	TestTrue(TEXT("The same leg's ankle and hip do not fire with the knee"),
		Launcher->MotionSteamDelays[0] > 9.0f && Launcher->MotionSteamDelays[2] > 9.0f);
	Launcher->MotionSteamDelays[2] = -1.0f;
	Launcher->UpdateSteam(0.01f);
	TestTrue(TEXT("A minimum gap prevents simultaneous independent jets"), Launcher->MotionSteamDelays[2] < 0.0f);
	Launcher->GetCharacterMovement()->StopMovementImmediately();
	Launcher->UpdateSteam(0.1f);
	TestFalse(TEXT("Stopping movement stops new outlet bursts"), Launcher->bSteamMotionActive);
	Launcher->BodyAimYaw = 5.0f;
	Launcher->UpdateSteam(0.1f);
	TestFalse(TEXT("Planted body-only aiming does not vent locomotion steam"), Launcher->bSteamMotionActive);
	Launcher->BodyAimYaw = 0.0f;
	Launcher->SetActorRotation(Launcher->GetActorRotation() + FRotator(0, 30, 0));
	Launcher->UpdateSteam(0.1f);
	TestTrue(TEXT("An actual planted turn activates independent steam"), Launcher->bSteamMotionActive);
	Launcher->SetActorRotation(FRotator::ZeroRotator);
	Launcher->PreviousSteamYaw = 0.0f;
	Launcher->NextDeploymentTime = World->GetTimeSeconds() + 100;
	Launcher->Tick(0.1f);
	TestFalse(TEXT("An idle carrier supplies movement toward a distant player"), Launcher->GetPendingMovementInputVector().IsNearlyZero());
	Launcher->ConsumeMovementInputVector();
	Player->SetActorLocation(FVector(300, 0, 100));
	Launcher->Tick(0.1f);
	TestTrue(TEXT("A nearby player makes the carrier retreat"), Launcher->ConsumeMovementInputVector().X < 0);
	Player->SetActorLocation(FVector(650, 0, 100));
	Launcher->Tick(0.1f);
	TestTrue(TEXT("The carrier holds position inside the distance band"), Launcher->ConsumeMovementInputVector().IsNearlyZero());
	Player->SetActorLocation(FVector(0, 1500, 100));
	Launcher->Tick(0.1f);
	TestTrue(TEXT("A turn can cover six degrees in a tenth of a second"), FMath::IsNearlyEqual(Launcher->GetActorRotation().Yaw, 6.0, 0.01));
	Launcher->ConsumeMovementInputVector();
	Launcher->SetActorRotation(FRotator::ZeroRotator);
	Player->SetActorLocation(FVector(1500, 0, 100));
	Launcher->UpdateBodyPresentation(0.3f);
	TestFalse(TEXT("Idle supplies a living body pose"), Launcher->BodyPresentation.Equals(FTransform::Identity));
	Launcher->NextDeploymentTime = World->GetTimeSeconds();
	Launcher->Tick(0.1f);
	TestTrue(TEXT("Recognizing an aligned player automatically starts the first deployment"), Launcher->GetDeploymentPhase() == ETerMuleDeploymentPhase::MineWindup);
	TestEqual(TEXT("Windup does not spawn mines before the launch pose"), Launcher->LiveTraps.Num(), 0);
	Launcher->PhaseElapsed = Launcher->MineWindupTime * 0.9f;
	Launcher->UpdateBodyPresentation(0.1f);
	TestTrue(TEXT("Launch windup raises the body upright"), Launcher->BodyPresentation.GetTranslation().Z > 20);
	Launcher->PhaseElapsed = 0;
	Launcher->UpdateDeployment(Launcher->MineWindupTime + 0.01f);
	TestEqual(TEXT("A mine burst starts with one mine instead of all mines at once"), Launcher->LiveTraps.Num(), 1);
	Launcher->UpdateDeployment(0.2f);
	TestTrue(TEXT("The middle of the burst has a partial wave"), Launcher->LiveTraps.Num() > 1 && Launcher->LiveTraps.Num() < 20);
	Launcher->UpdateDeployment(0.21f);
	TestEqual(TEXT("The completed burst emits exactly 20 mines"), Launcher->LiveTraps.Num(), 20);
	Launcher->PhaseElapsed = 0.1f;
	Launcher->UpdateBodyPresentation(0.1f);
	TestTrue(TEXT("Launch recoil pushes the raised body down"), Launcher->BodyPresentation.GetTranslation().Z < 20);
	Launcher->PhaseElapsed = 0;
	double MinAcross = UE_BIG_NUMBER;
	double MaxAcross = -UE_BIG_NUMBER;
	float MinFlightTime = UE_BIG_NUMBER;
	float MaxFlightTime = 0;
	float MinArc = UE_BIG_NUMBER;
	float MaxArc = 0;
	for (const TWeakObjectPtr<ATerSilkTrap>& Trap : Launcher->LiveTraps)
	{
		TestTrue(TEXT("Mines launch folded"), Trap->bDeploymentFolded);
		TestNotNull(TEXT("A dedicated folded flight animation is authored"), Trap->FlightFoldAnim.Get());
		const FVector LaunchDelta = Trap->DeploymentEnd - Trap->DeploymentStart;
		TestTrue(TEXT("Flight times stay within the configured 20 percent variation"),
			Trap->DeploymentDuration >= Launcher->LaunchDuration * 0.8f - 0.001f
			&& Trap->DeploymentDuration <= Launcher->LaunchDuration * 1.2f + 0.001f);
		MinFlightTime = FMath::Min(MinFlightTime, Trap->DeploymentDuration);
		MaxFlightTime = FMath::Max(MaxFlightTime, Trap->DeploymentDuration);
		MinArc = FMath::Min(MinArc, Trap->DeploymentArcHeight);
		MaxArc = FMath::Max(MaxArc, Trap->DeploymentArcHeight);
		const double InitialRise = LaunchDelta.Z + 4.0 * Trap->DeploymentArcHeight;
		TestTrue(TEXT("Mines rise at least 25 degrees forward of vertical"), InitialRise > 0 && LaunchDelta.Size2D() >= InitialRise * FMath::Tan(FMath::DegreesToRadians(25.0)) - 0.01);
		const FVector ToLanding = Trap->DeploymentEnd - Launcher->GetActorLocation();
		TestTrue(TEXT("Mines land inside the annulus and outside the MULE exclusion radius"),
			ToLanding.Size2D() >= 649.99 && ToLanding.Size2D() <= 1500.01);
		MinAcross = FMath::Min(MinAcross, ToLanding.Y);
		MaxAcross = FMath::Max(MaxAcross, ToLanding.Y);
	}
	TestTrue(TEXT("The random wave has a broad lateral spread"), MaxAcross - MinAcross > 400);
	for (int32 Index = 0; Index < Launcher->PendingMineLandings.Num(); ++Index)
		for (int32 OtherIndex = 0; OtherIndex < Index; ++OtherIndex)
			TestTrue(TEXT("Mines in the default field keep at least two meters apart"),
				FVector::DistSquared2D(Launcher->PendingMineLandings[Index], Launcher->PendingMineLandings[OtherIndex]) >= FMath::Square(199.9));
	TestTrue(TEXT("Mines have varied flight speeds"), MaxFlightTime - MinFlightTime > 0.02f);
	TestTrue(TEXT("Mines have varied launch arcs"), MaxArc - MinArc > 1.0f);
	Launcher->SetActorRotation(FRotator(0, 90, 0));
	Player->SetActorLocation(FVector(0, -10000, 100));
	bool bReachedBehind = false;
	bool bReachedAhead = false;
	for (int32 Index = 0; Index < 64; ++Index)
	{
		const FVector Local = Launcher->GetActorTransform().InverseTransformPosition(Launcher->GetMineLandingCandidate());
		TestTrue(TEXT("The annulus remains centered on MULE regardless of heading and player position"), Local.Size2D() >= 649.99 && Local.Size2D() <= 1500.01);
		bReachedBehind |= Local.X < -100;
		bReachedAhead |= Local.X > 100;
	}
	TestTrue(TEXT("Mines scatter both ahead of and behind MULE"), bReachedBehind && bReachedAhead);
	Launcher->SetActorRotation(FRotator::ZeroRotator);
	Player->SetActorLocation(FVector(1500, 0, 100));
	Launcher->UpdateDeployment(Launcher->MineRecoveryTime + 0.01f);
	TestTrue(TEXT("A default mine wave ends without a melee spider windup"), Launcher->GetDeploymentPhase() == ETerMuleDeploymentPhase::Idle);
	TestEqual(TEXT("Only the twenty mines exist after the default deployment"), Launcher->LiveTraps.Num(), 20);
	Player->SetActorLocation(FVector(0, 1500, 100));
	Launcher->Tick(0.1f);
	TestTrue(TEXT("After deployment the carrier rotates toward the player"), Launcher->GetActorRotation().Yaw > 0);
	TestFalse(TEXT("After deployment the carrier continues following a distant player"), Launcher->ConsumeMovementInputVector().IsNearlyZero());
	Launcher->SetActorRotation(FRotator::ZeroRotator);
	Player->SetActorLocation(FVector(1500, 0, 100));
	Launcher->SpiderCount = 3;
	Launcher->DeploySpiders();
	TestTrue(TEXT("Spider summoning is a separate animation phase"), Launcher->GetDeploymentPhase() == ETerMuleDeploymentPhase::SpiderWindup);
	TestEqual(TEXT("No spiders appear during the intervening recovery"), Launcher->LiveTraps.Num(), 20);
	Launcher->UpdateDeployment(Launcher->SpiderWindupTime + 0.01f);
	TestEqual(TEXT("An explicitly enabled spider wave contains 20 mines and 3 spiders"), Launcher->LiveTraps.Num(), 23);
	int32 SpiderCount = 0;
	for (const TWeakObjectPtr<ATerSilkTrap>& Trap : Launcher->LiveTraps)
	{
		if (!TestTrue(TEXT("Every launch is alive and suspended during deployment"), Trap.IsValid() && Trap->IsDeployingFromCarrier())) continue;
		TestTrue(TEXT("Carrier collision is ignored independently of the robot's AI owner"), Trap->GetCapsuleComponent()->GetMoveIgnoreActors().Contains(Launcher));
		const FVector ExpectedOrigin = Launcher->GetMesh()->GetSocketLocation(Launcher->LaunchBone)
			+ Launcher->GetActorTransform().TransformVectorNoScale(Launcher->LaunchOffset);
		TestTrue(FString::Printf(TEXT("Head launch: actual %s expected %s"), *Trap->GetActorLocation().ToString(), *ExpectedOrigin.ToString()),
			Trap->GetActorLocation().Equals(ExpectedOrigin, 1));
		if (ATerSilkTrapSpider* Spider = Cast<ATerSilkTrapSpider>(Trap.Get()))
		{
			++SpiderCount;
			TestTrue(TEXT("All launched spiders share the same attack group"), Spider->AttackGroup == Launcher->SpiderGroup);
			TestTrue(TEXT("Frontal robots land ahead of the carrier"), Spider->DeploymentEnd.X > Launcher->GetActorLocation().X);
		}
	}
	TestEqual(TEXT("Exactly three frontal robots"), SpiderCount, 3);
	ATerSilkTrap* FlyingMine = Launcher->LiveTraps[0].Get();
	const FQuat BeforeSpin = FlyingMine->GetMesh()->GetRelativeRotation().Quaternion();
	FlyingMine->Tick(0.1f);
	TestFalse(TEXT("A folded mine spins like a thrown disc"), FlyingMine->GetMesh()->GetRelativeRotation().Quaternion().Equals(BeforeSpin));
	FlyingMine->Landed(Ground);
	TestTrue(TEXT("Landing restores the mine's mesh orientation"), FlyingMine->GetMesh()->GetRelativeRotation().Quaternion().Equals(BeforeSpin));
	Launcher->UpdateDeployment(Launcher->SpiderRecoveryTime + 0.01f);
	Launcher->MineCount = 5;
	Launcher->SpiderCount = 2;
	Launcher->DeployTraps();
	TestEqual(TEXT("A living wave prevents additional launches even through the BP function"), Launcher->LiveTraps.Num(), 23);
	for (const TWeakObjectPtr<ATerSilkTrap>& Trap : Launcher->LiveTraps) if (Trap.IsValid()) Trap->Destroy();
	Launcher->DeployTraps();
	Launcher->UpdateDeployment(Launcher->MineWindupTime + 0.01f);
	Launcher->UpdateDeployment(Launcher->MineRecoveryTime + 0.01f);
	Launcher->UpdateDeployment(Launcher->SpiderWindupTime + 0.01f);
	Launcher->UpdateDeployment(Launcher->SpiderRecoveryTime + 0.01f);
	TestEqual(TEXT("BP count edits change the number after the old wave is gone"), Launcher->LiveTraps.Num(), 7);
	for (const TWeakObjectPtr<ATerSilkTrap>& Trap : Launcher->LiveTraps) if (Trap.IsValid()) Trap->Destroy();
	Launcher->bEngaged = true;
	Launcher->Tick(0.1f);
	TestEqual(TEXT("After all traps are gone, the next wave waits for the configured cooldown"), Launcher->LiveTraps.Num(), 0);
	TestTrue(TEXT("The cooldown starts at wave depletion, not the previous launch"),
		FMath::IsNearlyEqual(Launcher->NextDeploymentTime - World->GetTimeSeconds(), static_cast<double>(Launcher->DeploymentCooldown), 0.01));
	Launcher->NextDeploymentTime = World->GetTimeSeconds();
	Launcher->Tick(0.1f);
	TestTrue(TEXT("The following wave winds up when its cooldown expires"), Launcher->GetDeploymentPhase() == ETerMuleDeploymentPhase::MineWindup);
	Launcher->UpdateDeployment(Launcher->MineWindupTime + 0.01f);
	Launcher->UpdateDeployment(Launcher->MineRecoveryTime + 0.01f);
	Launcher->UpdateDeployment(Launcher->SpiderWindupTime + 0.01f);
	TestEqual(TEXT("The following wave launches when its animations reach their release points"), Launcher->LiveTraps.Num(), 7);
	ATerMuleCarrier* Waking = World->SpawnActor<ATerMuleCarrier>(MuleBP, FVector(0, 500, 180), FRotator(0, 180, 0));
	Waking->FirstLaunchDelay = 0.0f;
	Waking->Tick(0.1f);
	TestTrue(TEXT("Detection can wind up the mine burst while the legs are still rising"),
		Waking->WakeProgress < 1.0f && Waking->DeploymentPhase == ETerMuleDeploymentPhase::MineWindup);
	Waking->UpdateDeployment(Waking->MineWindupTime + 0.01f);
	TestTrue(TEXT("Head emission begins before the rise completes"), Waking->WakeProgress < 1.0f && Waking->LiveTraps.Num() == 1);
	return true;
}

// Development-only PIE fixture. The Automation controller ends PIE before running Editor tests.
static FAutoConsoleCommandWithWorldAndArgs GPrepareMuleStumpPIE(
	TEXT("Ter.Test.BreakMuleLeg"), TEXT("Break one front MULE leg through a reflected mine in PIE: FL/FR."),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
{
	if (!World || World->WorldType != EWorldType::PIE || Args.Num() != 1) return;
	const FString Parameters = Args[0].ToUpper();
	if (Parameters != TEXT("FL") && Parameters != TEXT("FR")) return;
	ATerMuleCarrier* Mule = nullptr;
	for (TActorIterator<ATerMuleCarrier> It(World); It; ++It)
		if (!It->IsDestroyed()) { Mule = *It; break; }
	if (!Mule || Mule->IsDowned()) return;
	UClass* MineClass = LoadClass<ATerSilkTrap>(nullptr,
		TEXT("/Game/Ter/Enemy/SilkTrap/Blueprint/BP_SilkTrap_SpiderMine.BP_SilkTrap_SpiderMine_C"));
	ATerSilkTrap* Source = MineClass ? World->SpawnActor<ATerSilkTrap>(MineClass, FVector(0, 3000, 500), FRotator::ZeroRotator) : nullptr;
	if (!Source) return;
	const FName Bone(*FString::Printf(TEXT("Leg_%s_Lower05"), *Parameters));
	Mule->ReceiveTrapExplosion(Mule->GetMesh()->GetSocketLocation(Bone), 1, 1000, Source->GetAbilitySystemComponent(), Source);
	Source->Destroy();
	UE_LOG(LogTemp, Display, TEXT("MULE stump PIE fixture %s: broken legs=%d"), *Parameters, Mule->GetBrokenLegCount());
	const FVector CameraLocation = Mule->GetActorLocation() + FVector(800, -1100, 450);
	if (ACameraActor* Camera = World->SpawnActor<ACameraActor>(CameraLocation,
		(Mule->GetActorLocation() + FVector(0, 0, 100) - CameraLocation).Rotation()))
		if (APlayerController* PlayerController = World->GetFirstPlayerController()) PlayerController->SetViewTarget(Camera);
}));

static FAutoConsoleCommandWithWorld GBreakMuleFrontLegsPIE(
	TEXT("Ter.Test.BreakMuleLegs"), TEXT("Break both front-leg armors of every living MULE in PIE (no mines, no camera change)."),
	FConsoleCommandWithWorldDelegate::CreateLambda([](UWorld* World)
{
	if (!World || World->WorldType != EWorldType::PIE) return;
	int32 Broken = 0;
	for (TActorIterator<ATerMuleCarrier> It(World); It; ++It)
		if (!It->IsDestroyed() && !It->IsDowned()) { It->BreakFrontLegArmorForCheat(); ++Broken; }
	UE_LOG(LogTemp, Display, TEXT("Ter.Test.BreakMuleLegs: broke front legs of %d MULE."), Broken);
}));

#endif
