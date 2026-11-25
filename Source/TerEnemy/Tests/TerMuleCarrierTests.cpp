#if WITH_DEV_AUTOMATION_TESTS

#include "Character/TerMuleCarrier.h"
#include "Character/TerMuleBodyBlockComponent.h"
#include "Physics/TerPhysics.h"
#include "AIController.h"
#include "Character/TerCharacter.h"
#include "Character/SilkTrap/TerSilkTrapBouncingBetty.h"
#include "Character/SilkTrap/TerSilkTrapSpider.h"
#include "AbilitySystem/TerAbilitySystemComponent.h"
#include "AbilitySystemGlobals.h"
#include "AI/Combat/TerAIHurtboxComponent.h"
#include "Boss/TerBossArmorComponent.h"
#include "Camera/CameraActor.h"
#include "Combat/Component/TerCombatComponent.h"
#include "Combat/Component/TerMonsterDamageReceiverComponent.h"
#include "Combat/Damage/TerCombatHitDispatcher.h"
#include "Combat/Damage/TerDamageTypes.h"
#include "Combat/TerCombatGameplayTags.h"
#include "Common/TerSilkTrapAttackGroup.h"
#include "Components/BoxComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "ControlRig.h"
#include "ControlRigComponent.h"
#include "Data/TerEnemyAttributeSet.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "Items/TerItemTags.h"
#include "AbilitySystem/TerPlayerAbilitySystemComponent.h"
#include "Player/TerPlayerTags.h"
#include "NiagaraComponent.h"
#include "NiagaraSystem.h"
#include "NiagaraEmitterHandle.h"
#include "NiagaraEmitter.h"
#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshActor.h"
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
	{
		// The whole body (physics-asset bodies) blocks only the player, and pushes an overlapping player out sideways.
		USkeletalMeshComponent* Body = Mule->GetMesh();
		// This test world never calls BeginPlay (where the component turns blocking on in game); do it here.
		if (TestNotNull(TEXT("MULE has the body-block component"), Mule->BodyBlock.Get())) Mule->BodyBlock->SetBlocking(true);
		TestTrue(TEXT("The MULE body blocks with query-only physics-asset collision"), Mule->BodyBlock && Mule->BodyBlock->IsBlocking()
			&& Body->GetCollisionEnabled() == ECollisionEnabled::QueryOnly && Body->GetCollisionObjectType() == ECC_Vehicle);
		TestTrue(TEXT("Only the player channel is blocked"), Body->GetCollisionResponseToChannel(TerObjectType::Player) == ECR_Block
			&& Body->GetCollisionResponseToChannel(TerObjectType::Attack) == ECR_Ignore && Body->GetCollisionResponseToChannel(TerObjectType::Enemy) == ECR_Ignore
			&& Body->GetCollisionResponseToChannel(ECC_Pawn) == ECR_Ignore && Body->GetCollisionResponseToChannel(ECC_Camera) == ECR_Ignore
			&& Body->GetCollisionResponseToChannel(ECC_Visibility) == ECR_Ignore);
		TestTrue(TEXT("The player cannot stand on the MULE"), Body->CanCharacterStepUpOn == ECB_No
			&& Body->GetWalkableSlopeOverride().GetWalkableSlopeBehavior() == WalkableSlope_Unwalkable);
		TestTrue(TEXT("The push runs after the pose and kinematic bodies update"), Mule->BodyBlock->PrimaryComponentTick.TickGroup == TG_PostPhysics);
		Body->TickAnimation(0.0f, false);
		Body->RefreshBoneTransforms();
		Body->UpdateKinematicBonesToAnim(Body->GetComponentSpaceTransforms(), ETeleportType::TeleportPhysics, true);
		FActorSpawnParameters AlwaysSpawn; AlwaysSpawn.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		const FVector Knee = Body->GetSocketLocation(TEXT("Leg_FL_Lower08"));
		ACharacter* Walker = World->SpawnActor<ACharacter>(ACharacter::StaticClass(), Knee, FRotator::ZeroRotator, AlwaysSpawn);
		const FVector Before = Walker->GetActorLocation();
		const bool bPushed = Mule->BodyBlock->PushOut(Walker);
		const FVector After = Walker->GetActorLocation();
		TestTrue(TEXT("A character inside a leg is pushed out"), bPushed && FVector::Dist2D(Before, After) > 1.0);
		TestTrue(TEXT("The push is horizontal and capped"), FMath::IsNearlyEqual(Before.Z, After.Z, 0.01)
			&& FVector::Dist2D(Before, After) <= Mule->BodyBlock->MaxPushStep + 0.01);
		TestFalse(TEXT("The push does not leave the MULE ignored by the character"), Walker->GetCapsuleComponent()->GetMoveIgnoreActors().Contains(Mule));
		Walker->Destroy();
	}
	TestEqual(TEXT("Default scatter count"), Mule->MineCount, 10);
	TestEqual(TEXT("Default outer scatter radius"), Mule->MineScatterOuterRadius, 3000.0f);
	TestEqual(TEXT("The central hole leaves room for MULE and its legs"), Mule->MineScatterInnerRadius, 650.0f);
	TestEqual(TEXT("Frontal spider summoning is disabled by default"), Mule->SpiderCount, 0);
	TestNotNull(TEXT("Mine class reference"), Mule->SpiderMineClass.Get());
	TestNotNull(TEXT("Betty class reference"), Mule->BouncingBettyClass.Get());
	TestNotNull(TEXT("Procedural rig class reference"), Mule->ProceduralRigClass.Get());
	TestEqual(TEXT("MULE uses only its body pivot, with no individual leg lock-ons"), Mule->GetLockOnPoints().Num(), 0);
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

	// Jump slam: holds still while crouching, arcs above the start-end line, lands in front of the target, then recovers.
	const FVector SlamFrom = Mule->GetActorLocation();
	const FRotator SlamFromRotation = Mule->GetActorRotation();
	ACameraActor* SlamDummy = World->SpawnActor<ACameraActor>(SlamFrom + Mule->GetActorForwardVector() * 900.0, FRotator::ZeroRotator);
	Mule->BeginSlam(SlamDummy);
	Mule->UpdateSlam(Mule->SlamCrouchTime * 0.5f);
	TestTrue(TEXT("The slam crouches in place first"), Mule->SlamPhase == ETerMuleSlamPhase::Crouch && Mule->GetActorLocation().Equals(SlamFrom));
	Mule->UpdateSlam(Mule->SlamCrouchTime);
	TestTrue(TEXT("The crouch springs into the air with the feet hanging from the body"),
		Mule->SlamPhase == ETerMuleSlamPhase::Air && Mule->RigLeapTuck >= 0.0);
	Mule->UpdateSlam(Mule->SlamAirTime * 0.5f);
	TestTrue(TEXT("The leap rises above its start and landing"), Mule->GetActorLocation().Z > FMath::Max(SlamFrom.Z, Mule->SlamEnd.Z) + 100.0);
	Mule->UpdateSlam(Mule->SlamAirTime);
	TestTrue(TEXT("The slam lands closer to the target with the feet back on the ground"),
		Mule->SlamPhase == ETerMuleSlamPhase::Recover && Mule->GetActorLocation().Equals(Mule->SlamEnd)
		&& FVector::Dist2D(Mule->SlamEnd, SlamDummy->GetActorLocation()) < FVector::Dist2D(SlamFrom, SlamDummy->GetActorLocation())
		&& Mule->RigLeapTuck < 0.0);
	const float LandedYaw = Mule->GetActorRotation().Yaw;
	TestTrue(TEXT("Landing opens the slow settle-turn window"), Mule->SlamSettleEndTime > World->GetTimeSeconds() + Mule->SlamRecoverTime);
	Mule->UpdateSlam(Mule->SlamRecoverTime);
	TestTrue(TEXT("The slam ends and starts its cooldown"),
		Mule->SlamPhase == ETerMuleSlamPhase::None && Mule->NextSlamTime > World->GetTimeSeconds());
	TestTrue(TEXT("The body keeps its jump heading while recovering"), FMath::IsNearlyEqual(Mule->GetActorRotation().Yaw, LandedYaw, 0.01f));
	SlamDummy->Destroy();

	// Right after a slam the MULE turns toward a side-stepped player slowly with its legs, without pre-twisting the body.
	const FVector SideTarget = FRotator(0.0, LandedYaw + 70.0, 0.0).Vector();
	Mule->BodyAimYaw = 0.0f;
	Mule->bTurningWithLegs = false;
	Mule->UpdateFacing(SideTarget, 0.5f, false);
	TestTrue(FString::Printf(TEXT("Settling turns at SlamSettleTurnSpeed (turned %.2f)"), FMath::FindDeltaAngleDegrees(LandedYaw, Mule->GetActorRotation().Yaw)),
		FMath::IsNearlyEqual(FMath::FindDeltaAngleDegrees(LandedYaw, Mule->GetActorRotation().Yaw), Mule->SlamSettleTurnSpeed * 0.5f, 0.5f)
		&& Mule->BodyAimYaw == 0.0f);
	// Once the window has passed, the normal turn speed and body aim return.
	Mule->SlamSettleEndTime = World->GetTimeSeconds() - 1.0;
	const float SettledYaw = Mule->GetActorRotation().Yaw;
	Mule->UpdateFacing(SideTarget, 0.5f, false);
	TestTrue(FString::Printf(TEXT("After settling the MULE turns at TurnSpeed (turned %.2f) and aims its body again"), FMath::FindDeltaAngleDegrees(SettledYaw, Mule->GetActorRotation().Yaw)),
		FMath::IsNearlyEqual(FMath::FindDeltaAngleDegrees(SettledYaw, Mule->GetActorRotation().Yaw), Mule->TurnSpeed * 0.5f, 0.5f)
		&& Mule->BodyAimYaw != 0.0f);
	Mule->BodyAimYaw = 0.0f;
	Mule->bTurningWithLegs = false;
	Mule->SetActorLocationAndRotation(SlamFrom, SlamFromRotation);

	// The default height curve follows the hang-eased parabola of SlamHangStrength, including between keys, and never passes the apex.
	const FRichCurve* HeightCurve = GetDefault<ATerMuleCarrier>()->SlamHeightCurve.GetRichCurveConst();
	const auto OldHeight = [Hang = GetDefault<ATerMuleCarrier>()->SlamHangStrength](const float Alpha)
	{
		const float Progress = Alpha + Hang * FMath::Sin(2.0f * UE_PI * Alpha) / (2.0f * UE_PI);
		return 4.0f * Progress * (1.0f - Progress);
	};
	TestTrue(TEXT("The height curve starts and ends on the ground and peaks at 1"),
		FMath::IsNearlyZero(HeightCurve->Eval(0.0f), 0.001f) && FMath::IsNearlyZero(HeightCurve->Eval(1.0f), 0.001f)
		&& FMath::IsNearlyEqual(HeightCurve->Eval(0.5f), 1.0f, 0.001f));
	for (const float Alpha : {0.125f, 0.375f, 0.475f, 0.525f, 0.625f, 0.875f})
		TestTrue(FString::Printf(TEXT("The height curve matches the old jump between keys at %.3f"), Alpha),
			FMath::IsNearlyEqual(HeightCurve->Eval(Alpha), OldHeight(Alpha), 0.02f));
	float MinHeight = 1.0f, MaxHeight = 0.0f;
	for (int32 Sample = 0; Sample <= 200; ++Sample)
	{
		const float Height = HeightCurve->Eval(Sample / 200.0f);
		MinHeight = FMath::Min(MinHeight, Height);
		MaxHeight = FMath::Max(MaxHeight, Height);
	}
	AddInfo(FString::Printf(TEXT("Height curve range: %.4f..%.4f"), MinHeight, MaxHeight));
	TestTrue(TEXT("The height curve stays between the ground and the apex"), MinHeight >= -0.01f && MaxHeight <= 1.01f);

	// The two stomp contacts narrow before the strike, then return to the ordinary stance.
	{
		FVector Feet[4];
		TestTrue(TEXT("The jump has a wide landing footprint"), Mule->GetLandingFootprint(Feet));
		FVector StompFeet[2];
		Mule->GetStompFootprint(StompFeet);
		TestTrue(TEXT("The stomp brings the two front feet well inside the jump footprint"),
			FVector::Dist2D(StompFeet[0], StompFeet[1]) < FVector::Dist2D(Feet[0], Feet[1]) * 0.5);
		const FVector Forward = Mule->GetActorForwardVector().GetSafeNormal2D();
		const FVector Origin = Mule->GetActorLocation();
		const double GroundZ = Origin.Z - Mule->GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
		const double ToeAhead = FVector::DotProduct((StompFeet[0] + StompFeet[1]) * 0.5 - Origin, Forward);
		auto Ahead = [&](const double Distance) { const FVector At = Origin + Forward * Distance; return FVector(At.X, At.Y, GroundZ + 90.0); };
		TestTrue(TEXT("A target at the follow distance is within stomp reach"), Mule->IsInStompReach(Ahead(Mule->FollowStopDistance)));
		const double Approach = Mule->GetStompApproachDistance();
		TestTrue(TEXT("Even the outer follow stop band is below the jump threshold and within melee reach"),
			Approach + 75.0 < Mule->SlamMinDistance && Mule->IsInStompReach(Ahead(Approach + 75.0)));
		TestTrue(TEXT("The center is hit where the two closed foot impacts overlap"), Mule->IsInStompReach(Ahead(ToeAhead)));
		TestFalse(TEXT("Standing at the old wide front foot misses the closed impact"), Mule->IsInStompReach(Feet[0]));
		TestFalse(TEXT("A target past the front feet's reach is missed"), Mule->IsInStompReach(Ahead(ToeAhead + Mule->StompRadius + 30.0)));
		TestFalse(TEXT("A target right under the chest is out of the front feet's reach"), Mule->IsInStompReach(Ahead(50.0)));
		ACameraActor* StompDummy = World->SpawnActor<ACameraActor>(Ahead(Mule->FollowStopDistance), FRotator::ZeroRotator);
		const FTerCombatHitDispatchParams StompHit = Mule->MakeStompHit(StompDummy, Ahead(ToeAhead));
		TestTrue(TEXT("The stomp allows regular guard with the same knockback reaction as the jump landing"),
			StompHit.bCanBeGuarded && !StompHit.bPerfectGuardOnly && StompHit.ReactionStage == TerCombatGameplayTags::Reaction_Falldown_GuardKnockback
			&& StompHit.AttackDirection.Equals(Forward, 0.01) && StompHit.HitId == Mule->StompHitId);
		TestTrue(TEXT("The stomp retains its damage and has at least the jump landing's poise damage"),
			StompHit.FixedDamage == Mule->StompDamage && StompHit.PoiseDamage >= Mule->SlamPoiseDamage);
		TestNotNull(TEXT("The MULE has a pre-attack warning effect"), Mule->AttackWarningFX.Get());
		TestEqual(TEXT("Eight warning points across the head front"), Mule->AttackWarningPoints.Num(), 8);
		Mule->BeginStomp(StompDummy);
		Mule->UpdateSlam(Mule->AttackWarningDelay * 0.5f);
		{
			bool bAnyLitEarly = false;
			for (const UNiagaraComponent* Warning : Mule->AttackWarningComponents) bAnyLitEarly |= Warning && Warning->IsActive();
			TestTrue(TEXT("No warning lights before the warning delay has passed"), Mule->AttackWarningLit == 0 && !bAnyLitEarly);
		}
		// 첫 알림이 번쩍이고 꺼진 직후(아직 내려찍기 예비 동작 안)를 본다.
		const float FlashTime = 0.95f / Mule->AttackWarningPlayRate;
		const float SampleTime = Mule->AttackWarningDelay + FlashTime + 0.01f;
		TestTrue(TEXT("The whole warning cascade fits inside the stomp windup"),
			Mule->AttackWarningDelay + (Mule->AttackWarningPoints.Num() - 1) * Mule->AttackWarningInterval + FlashTime < Mule->StompRaiseTime);
		// 프레임처럼 나눠 진행한다: 1번이 켜진 직후, 그다음 확인 시점까지.
		Mule->UpdateSlam(Mule->AttackWarningDelay * 0.5f + 0.01f);
		Mule->UpdateSlam(SampleTime - Mule->AttackWarningDelay - 0.01f);
		Mule->UpdateBodyPresentation(0.0f);
		{
			// After the delay, points light one by one every AttackWarningInterval and keep flashing together.
			const int32 Expected = FMath::Min(FMath::FloorToInt((SampleTime - Mule->AttackWarningDelay) / Mule->AttackWarningInterval + KINDA_SMALL_NUMBER) + 1,
				Mule->AttackWarningPoints.Num());
			TestEqual(TEXT("Warnings light in order, one per interval, during the stomp windup"), Mule->AttackWarningLit, Expected);
			TestTrue(TEXT("Each warning flashes once and goes out instead of repeating"),
				Mule->AttackWarningComponents.Num() == 8 && !Mule->AttackWarningComponents[0]->IsActive());
			TestTrue(TEXT("Lit warnings play at the warning rate and size"), Mule->AttackWarningComponents.Num() == 8
				&& Mule->AttackWarningComponents[0]->GetCustomTimeDilation() == Mule->AttackWarningPlayRate
				&& Mule->AttackWarningComponents[0]->GetAsset() == Mule->AttackWarningFX
				&& Mule->AttackWarningComponents[0]->GetComponentScale().Equals(FVector(Mule->AttackWarningScale), 0.001));
		}
		TestTrue(TEXT("Raising lifts both front feet off the ground while the rear feet stay planted"),
			Mule->SlamPhase == ETerMuleSlamPhase::StompRaise && Mule->RigLeapTuck == 0.0 && Mule->RigFrontLift > 0.0 && Mule->RigFrontLift < 1.0);
		TestTrue(TEXT("Raising lifts the chest"), Mule->BodyPresentation.GetRotation().RotateVector(FVector::UpVector).Y < -0.05);
		Mule->UpdateSlam(Mule->StompRaiseTime);
		TestTrue(TEXT("The raised feet come down in a short strike"), Mule->SlamPhase == ETerMuleSlamPhase::StompStrike);
		TestEqual(TEXT("Both feet close before the downstroke"), Mule->RigStompClosure, 1.0);
		bool bAnyWarningActive = false;
		for (const UNiagaraComponent* Warning : Mule->AttackWarningComponents) bAnyWarningActive |= Warning && Warning->IsActive();
		TestTrue(TEXT("Every warning goes out when the windup ends"), Mule->AttackWarningLit == -1 && !bAnyWarningActive);
		Mule->UpdateSlam(Mule->StompStrikeTime);
		TestTrue(TEXT("The strike plants the front feet and recovers"),
			Mule->SlamPhase == ETerMuleSlamPhase::StompRecover && Mule->RigFrontLift == 0.0
			&& Mule->RigLeapTuck < 0.0 && Mule->RigStompClosure == 1.0);
		Mule->UpdateSlam(Mule->StompRecoverTime);
		TestTrue(TEXT("The stomp ends and waits for its cooldown"),
			Mule->SlamPhase == ETerMuleSlamPhase::None && Mule->RigStompClosure == 0.0 && Mule->NextStompTime > World->GetTimeSeconds());
		TestFalse(TEXT("A stomp without a guarded contact queues no follow-up"), Mule->bStompFollowUpPending);
		Mule->BeginStomp(StompDummy);
		Mule->UpdateSlam(Mule->StompRaiseTime);
		Mule->UpdateSlam(Mule->StompStrikeTime);
		Mule->bStompFollowUpPending = true;
		Mule->NextSlamTime = World->GetTimeSeconds() + 1000.0;
		Mule->UpdateSlam(Mule->StompRecoverTime);
		TestTrue(TEXT("A blocked stomp chains into jump windup despite the jump cooldown and close distance"),
			Mule->SlamPhase == ETerMuleSlamPhase::Crouch && Mule->SlamTarget.Get() == StompDummy && !Mule->bStompFollowUpPending);
		Mule->bStompFollowUpPending = true;
		Mule->CancelSlam();
		TestFalse(TEXT("An interrupted attack clears its pending jump follow-up"), Mule->bStompFollowUpPending);
		StompDummy->Destroy();
		Mule->UpdateBodyPresentation(0.0f);
	}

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
	const float HealthBeforeReflected = Mule->Attributes->GetHealth();
	Source->Explode(false, true, &First);
	TestTrue(TEXT("Reflected explosion consumes the trap"), Source->GetTrapState() == ETerSilkTrapState::Dead);
	TestEqual(TEXT("A reflected mine no longer breaks a leg"), Mule->GetBrokenLegCount(), 0);
	FBossArmorEntryState LegState;
	Mule->Armor->GetArmorEntryState(TEXT("MuleArmor"), LegState);
	TestEqual(TEXT("A reflected mine leaves the leg armor untouched"), LegState.CurrentArmor, LegState.MaxArmor);
	TestTrue(TEXT("Reflected blast still deals health damage"), Mule->Attributes->GetHealth() < HealthBeforeReflected);
	// First contact warns; the second contact sheds both armor meshes.
	Mule->ApplyMineLandingDamage();
	TestEqual(TEXT("The first mine landing breaks no leg"), Mule->GetBrokenLegCount(), 0);
	TestEqual(TEXT("The first hit warns on both legs without shedding armor"), Mule->WarningLegMask, 3);
	TestEqual(TEXT("Armor stays physically intact on the first hit"), Mule->DamagedLegMask, 0);
	TestTrue(TEXT("The first mine hit already starts the front-foot pain reaction"), Mule->IsFlinching());
	Mule->Armor->GetArmorEntryState(TEXT("MuleArmor"), LegState);
	TestTrue(TEXT("A mine takes 33.4 percent of the shared armor"), FMath::IsNearlyEqual(LegState.CurrentArmor, LegState.MaxArmor * 0.666f, 0.01f));
	Mule->ApplyMineLandingDamage();
	TestEqual(TEXT("The second hit sheds both armor plates"), Mule->DamagedLegMask, 3);
	TestEqual(TEXT("The second hit leaves both legs functional"), Mule->GetBrokenLegCount(), 0);
	TestEqual(TEXT("MULE has baked first-damage debris for both front legs"), Mule->LegDamageDebris.Num(), 2);
	for (const FTerMuleLegDebris& Part : Mule->LegDamageDebris)
	{
		TestTrue(TEXT("Each front leg has first-damage fragments and its own hide slot"),
			!Part.Pieces.IsEmpty() && Part.Pieces[0].Mesh != nullptr && Part.HiddenMaterialSlot != INDEX_NONE);
		TestFalse(TEXT("The first-damage parts are hidden"), Mule->GetMesh()->IsMaterialSectionShown(Part.HiddenMaterialSlot, 0));
	}
	TestTrue(TEXT("Damaged legs are still lock-on points"), Mule->TryGetLockOnLocation(Location));
	TestEqual(TEXT("MULE has baked debris for all four leg entries"), Mule->LegDebris.Num(), 4);
	for (int32 Index = 0; Index < Mule->LegDebris.Num(); ++Index)
	{
		const FTerMuleLegDebris& Part = Mule->LegDebris[Index];
		if (Index < 2)
			TestTrue(TEXT("Each front leg has reviewed fragments and its own hide slot"),
				!Part.Pieces.IsEmpty() && Part.Pieces[0].Mesh != nullptr && Part.HiddenMaterialSlot != INDEX_NONE);
		else TestTrue(TEXT("Unedited rear legs have no detachable pieces"), Part.Pieces.IsEmpty() && Part.HiddenMaterialSlot == INDEX_NONE);
	}
	TestTrue(TEXT("The final break polygons stay until the legs break"), Mule->GetMesh()->IsMaterialSectionShown(Mule->LegDebris[0].HiddenMaterialSlot, 0)
		&& Mule->GetMesh()->IsMaterialSectionShown(Mule->LegDebris[1].HiddenMaterialSlot, 0));
	TestFalse(TEXT("Retained link bones are never hidden with the deleted polygons"), Mule->GetMesh()->IsBoneHiddenByName(TEXT("Leg_FL_Lower05")));
	Mule->UpdateBodyPresentation(0.12f);
	const FVector Push = Mule->GetMesh()->GetComponentTransform().InverseTransformVectorNoScale(Mule->LegBreakPushWorld);
	TestTrue(TEXT("Damaged legs push the torso away"),
		FVector::DotProduct(Mule->BodyPresentation.GetTranslation(), Push) > 30.0);
	TestTrue(TEXT("Damaged legs lean the torso along the recoil direction"),
		FVector::DotProduct(Mule->BodyPresentation.GetRotation().RotateVector(FVector::UpVector), Push) > 0.1);
	// 첫 손상 착지의 앞발 들었다 내리기까지 끝난 뒤를 본다.
	Mule->UpdateBodyPresentation(FMath::Max(1.2f, Mule->LegDamageFlinchRaiseTime + Mule->LegDamageFlinchLowerTime));
	TestTrue(TEXT("The short break reaction fully recovers"), Mule->LegBreakReactionElapsed >= 1.2f && !Mule->IsFlinching()
		&& Mule->BodyPresentation.GetTranslation().Size2D() < 0.1);
	TestTrue(TEXT("An idle damaged carrier keeps its normal body height; the gait owns support failure"),
		FMath::Abs(Mule->BodyPresentation.GetTranslation().Z) < 10.0);
	TestFalse(TEXT("Leg damage does not kill MULE"), Mule->IsDestroyed());
	// Third mine landing: both front legs break, the carrier rears on its hind legs and then collapses.
	Mule->ApplyMineLandingDamage();
	TestEqual(TEXT("The third mine landing breaks both front legs"), Mule->GetBrokenLegCount(), 2);
	TestEqual(TEXT("Both broken legs switch their procedural contact bits"), Mule->BrokenLegMask, 3);
	TestFalse(TEXT("The final break polygons are hidden"), Mule->GetMesh()->IsMaterialSectionShown(Mule->LegDebris[0].HiddenMaterialSlot, 0)
		|| Mule->GetMesh()->IsMaterialSectionShown(Mule->LegDebris[1].HiddenMaterialSlot, 0));
	TestFalse(TEXT("Broken leg stops being a lock-on point"), Mule->TryGetLockOnPointLocation(TEXT("Leg_FL"), Location));
	TestTrue(TEXT("Both front legs cause collapse while the body is still alive"), Mule->IsDowned() && !Mule->IsDestroyed());
	TestTrue(TEXT("Collapse leaves health for normal attacks"), Mule->Attributes->GetHealth() > 0);
	Mule->UpdateBodyPresentation(Mule->RearDuration * 0.45f);
	TestTrue(TEXT("It first rears: front feet lifted, rig not yet collapsing"), Mule->RigDownedTime < 0.0 && Mule->RigFrontLift > 0.5
		&& Mule->RigLeapTuck >= 0.0);
	TestTrue(TEXT("Rearing lifts the chest and staggers back"), Mule->BodyPresentation.GetTranslation().Y < -30.0
		&& Mule->BodyPresentation.GetRotation().RotateVector(FVector::UpVector).Y < -0.2);
	Mule->UpdateBodyPresentation(Mule->RearDuration * 0.55f + 0.01f);
	TestTrue(TEXT("Then it collapses forward through the downed rig"), Mule->RigDownedTime >= 0.0 && Mule->RigLeapTuck < 0.0
		&& Mule->RigFrontLift == 0.0);
	const FVector DownedAt = Mule->GetActorLocation();
	Mule->Tick(2.0f);
	TestTrue(TEXT("A collapsed carrier cannot translate"), Mule->GetActorLocation().Equals(DownedAt));
	TestTrue(TEXT("The body falls forward and down"), Mule->BodyPresentation.GetTranslation().Z < -95);
	Mule->DeployMines();
	TestTrue(TEXT("Collapse prevents further deployment"), Mule->DeploymentPhase == ETerMuleDeploymentPhase::Idle);
	// The groggy window ends: the carrier rewinds its collapse and stands again on the stumps.
	Mule->UpdateBodyPresentation(Mule->GroggyDuration + Mule->RearDuration - Mule->DownedElapsed + 0.01f);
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
	TestEqual(TEXT("Both front legs share a single armor entry"), WeakPointProbe->Armor->ArmorEntries.Num(), 1);
	for (int32 Index = 0; Index < 2; ++Index)
	{
		WeakPointProbe->LegHurtboxes[Index]->DetachFromComponent(FDetachmentTransformRules::KeepWorldTransform);
		WeakPointProbe->LegHurtboxes[Index]->SetWorldRotation(FRotator::ZeroRotator);
		WeakPointProbe->LegHurtboxes[Index]->SetWorldScale3D(FVector::OneVector);
		WeakPointProbe->LegHurtboxes[Index]->SetBoxExtent(FVector(48, 48, 55));
		WeakPointProbe->LegHurtboxes[Index]->SetWorldLocation(FVector(Index == 0 ? -60 : 60, 0, 500));
	}
	// Only a reflected, landed Betty can be stepped on. Normal walking uses actual toes.
	{
		FVector Feet[4];
		TestTrue(TEXT("The landing footprint has four feet"), WeakPointProbe->GetLandingFootprint(Feet));
		FActorSpawnParameters Always; Always.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		auto SpawnAtToe = [&]()
		{
			auto* Betty = World->SpawnActor<ATerSilkTrapBouncingBetty>(WeakPointProbe->BouncingBettyClass, Feet[0], FRotator::ZeroRotator, Always);
			Betty->SetActorLocation(Feet[0] - (Betty->GetPrimedLocation() - Betty->GetActorLocation()));
			return Betty;
		};
		auto* Buried = SpawnAtToe();
		WeakPointProbe->TriggerMinesUnderFeet(true);
		TestTrue(TEXT("A normally buried Betty survives a landing even directly below the toe"), Buried->GetTrapState() != ETerSilkTrapState::Dead);
		TestFalse(TEXT("A buried Betty cannot damage the carrier"), WeakPointProbe->TryCrushPrimedBetty(Buried, true));
		Buried->Destroy();
		for (int32 Contact = 0; Contact < 3; ++Contact)
		{
			auto* Betty = SpawnAtToe();
			TestNotNull(TEXT("Betty has a Blueprint-referenced inverted struggle animation"), Betty->OverturnedStruggleAnim.Get());
			TestTrue(TEXT("The belly LED has a Blueprint-referenced lens mesh"), Betty->BellyWarningLED->GetStaticMesh() != nullptr);
			TestFalse(TEXT("The belly warning is hidden on ordinary buried mines"), Betty->BellyWarningLED->IsVisible());
			Betty->SetErrorBetty(true);
			TestTrue(TEXT("An error Betty glows with the frozen heat overlay from the start"),
				Betty->ErrorGlowMID && Betty->GetMesh()->GetOverlayMaterial() == Betty->ErrorGlowMID);
			Betty->bKnocked = true; Betty->bPrimedForCarrier = true; Betty->SetState(ETerSilkTrapState::Airborne);
			Betty->StartKnockFuse();
			TestTrue(TEXT("The heat effect is deferred to the final half second"), FMath::IsNearlyEqual(World->GetTimerManager().GetTimerRemaining(Betty->KnockHeatTimer), 9.5f, 0.01f));
			TestTrue(TEXT("A waiting error Betty keeps its steady glow instead of heating for ten seconds"), Betty->GetMesh()->GetOverlayMaterial() == Betty->ErrorGlowMID);
			TestTrue(TEXT("The reflected Betty has a full ten-second fuse"), FMath::IsNearlyEqual(World->GetTimerManager().GetTimerRemaining(Betty->KnockFuseTimer), 10.0f, 0.01f));
			WeakPointProbe->SlamPhase = ETerMuleSlamPhase::Air;
			TestFalse(TEXT("A flying carrier cannot trigger a grounded Betty"), WeakPointProbe->TryCrushPrimedBetty(Betty, true));
			WeakPointProbe->SlamPhase = ETerMuleSlamPhase::None;
			TestTrue(TEXT("A front toe consumes a primed Betty"), WeakPointProbe->TryCrushPrimedBetty(Betty, true));
			FBossArmorEntryState Shared; WeakPointProbe->Armor->GetArmorEntryState(TEXT("MuleArmor"), Shared);
			TestTrue(TEXT("Each Betty charges the shared gauge once"), FMath::IsNearlyEqual(Shared.CurrentArmor, FMath::Max(0.0f, Shared.MaxArmor * (1.0f - (Contact + 1) * 0.334f)), 0.01f));
			TestFalse(TEXT("A consumed Betty cannot apply the same damage a second time"), WeakPointProbe->TryCrushPrimedBetty(Betty, true));
			TestFalse(TEXT("Detonation cancels the outstanding fuse"), World->GetTimerManager().IsTimerActive(Betty->KnockFuseTimer));
			TestFalse(TEXT("An early stomp also cancels the deferred heat effect"), World->GetTimerManager().IsTimerActive(Betty->KnockHeatTimer));
			if (Contact == 0)
				TestTrue(TEXT("The first mine queues the leg explosion 0.2 seconds after Betty's detonation"),
					FMath::IsNearlyEqual(World->GetTimerManager().GetTimerRemaining(WeakPointProbe->FirstMineImpactTimer), 0.2f, 0.01f));
			if (Contact == 1)
			{
				TestEqual(TEXT("Both meshes shed together"), WeakPointProbe->DamagedLegMask, 3);
				WeakPointProbe->Tick(WeakPointProbe->LegDamageFlinchRaiseTime * 0.5f);
				TestTrue(TEXT("The front feet rise before any spiders leave the armor"),
					WeakPointProbe->RigFrontLift > 0.0 && WeakPointProbe->ArmorSpidersRemaining == 3
					&& WeakPointProbe->ArmorSpidersDescending.Num() == 3);
				for (int32 Index = 0; Index < WeakPointProbe->ArmorSpidersDescending.Num(); ++Index)
				{
					const ATerSilkTrapSpider* Spider = WeakPointProbe->ArmorSpidersDescending[Index].Get();
					TestTrue(TEXT("Folded spiders occupy the three captured PIE mounts"),
						Spider && Spider->GetAttachParentActor() == WeakPointProbe && Spider->CrawlPath.IsEmpty()
						&& Spider->GetRootComponent()->GetAttachSocketName() == (Index == 1 ? TEXT("Leg_FR_Lower00") : TEXT("Leg_FL_Lower00")));
				}
				WeakPointProbe->Tick(WeakPointProbe->LegDamageFlinchRaiseTime + WeakPointProbe->LegDamageFlinchLowerTime);
				TestTrue(TEXT("All three spiders are still queued when the front feet finish planting"),
					!WeakPointProbe->IsFlinching() && WeakPointProbe->RigFrontLift == 0.0
					&& WeakPointProbe->ArmorSpidersRemaining == 3);
				for (int32 SpiderIndex = 0; SpiderIndex < 3; ++SpiderIndex) WeakPointProbe->Tick(0.37f);
				TestEqual(TEXT("Exactly three spiders emerge and crawl down the legs"), WeakPointProbe->ArmorSpidersDescending.Num(), 3);
				for (const TWeakObjectPtr<ATerSilkTrapSpider>& Spider : WeakPointProbe->ArmorSpidersDescending)
					TestTrue(TEXT("The armor spiders are crawling with the shared attack group"),
						Spider.IsValid() && Spider->IsCrawlingDownCarrier() && !Spider->CrawlPath.IsEmpty()
						&& Spider->AttackGroup == WeakPointProbe->SpiderGroup);
				WeakPointProbe->StompForCheat(Source);
				TestTrue(TEXT("The carrier cannot start a stomp during the descent"), WeakPointProbe->SlamPhase == ETerMuleSlamPhase::None);
				for (const TWeakObjectPtr<ATerSilkTrapSpider>& Spider : WeakPointProbe->ArmorSpidersDescending)
					if (Spider.IsValid())
					{
						Spider->TickTrap(0.6f, nullptr);
						Spider->TickTrap(30.0f, nullptr);
					}
				WeakPointProbe->Tick(0.01f);
				WeakPointProbe->StompForCheat(Source);
				TestTrue(TEXT("The carrier can attack again after the last spider comes down"),
					WeakPointProbe->SlamPhase == ETerMuleSlamPhase::StompRaise);
				WeakPointProbe->CancelSlam();
			}
			Betty->Destroy();
		}
		TestTrue(TEXT("The third Betty breaks both shared front legs and causes groggy"), WeakPointProbe->GetBrokenLegCount() == 2 && WeakPointProbe->IsDowned());
		// Later independent hit tests use a fresh carrier.
		WeakPointProbe->Destroy();
		WeakPointProbe = World->SpawnActor<ATerMuleCarrier>(MuleBP, FVector(0, 5000, 180), FRotator::ZeroRotator);
		WeakPointProbe->AbilitySystem->AddAttributeSetSubobject(WeakPointProbe->Attributes.Get());
		WeakPointProbe->AbilitySystem->InitAbilityActorInfo(WeakPointProbe, WeakPointProbe);
		WeakPointProbe->AbilitySystem->SetNumericAttributeBase(UTerEnemyAttributeSet::GetMaxHealthAttribute(), 10000);
		WeakPointProbe->AbilitySystem->SetNumericAttributeBase(UTerEnemyAttributeSet::GetHealthAttribute(), 10000);
		WeakPointProbe->Combat->InitializeWithAbilitySystem(WeakPointProbe->AbilitySystem);
		WeakPointProbe->DamageReceiver->InitializeWithAbilitySystem(WeakPointProbe->AbilitySystem);
		WeakPointProbe->Armor->RestoreArmor();
	}
	// Close stomp onto a mine: only mines whose range touches the front-toe line are crushed. With the front legs already
	// damaged, that second mine breaks both legs; the MULE goes down and the stomp ends instead of continuing its recovery.
	{
		ATerMuleCarrier* Stomper = World->SpawnActor<ATerMuleCarrier>(MuleBP, FVector(0, 9000, 180), FRotator::ZeroRotator);
		Stomper->AbilitySystem->AddAttributeSetSubobject(Stomper->Attributes.Get());
		Stomper->AbilitySystem->InitAbilityActorInfo(Stomper, Stomper);
		Stomper->AbilitySystem->SetNumericAttributeBase(UTerEnemyAttributeSet::GetMaxHealthAttribute(), 10000);
		Stomper->AbilitySystem->SetNumericAttributeBase(UTerEnemyAttributeSet::GetHealthAttribute(), 10000);
		Stomper->Combat->InitializeWithAbilitySystem(Stomper->AbilitySystem);
		Stomper->DamageReceiver->InitializeWithAbilitySystem(Stomper->AbilitySystem);
		Stomper->Armor->RestoreArmor();
		// A fresh MULE is at its ref pose: every warning sits exactly on its authored actor-space point.
		Stomper->EnsureAttackWarningComponents();
		for (int32 Index = 0; Index < Stomper->AttackWarningComponents.Num(); ++Index)
		{
			const FVector Authored = Stomper->GetActorTransform().TransformPosition(Stomper->AttackWarningPoints[Index]);
			TestTrue(FString::Printf(TEXT("Warning %d sits on its point (off by %.1f)"), Index + 1,
				FVector::Dist(Stomper->AttackWarningComponents[Index]->GetComponentLocation(), Authored)),
				Stomper->AttackWarningComponents[Index]->GetComponentLocation().Equals(Authored, 1.0));
		}
		Stomper->BeginSlam(Stomper);
		TestTrue(TEXT("The jump windup starts the warning cascade too (first light after the delay)"), Stomper->AttackWarningLit == 0);
		Stomper->CancelSlam();
		TestTrue(TEXT("Cancelling the attack puts the warnings out"), Stomper->AttackWarningLit == -1 && !Stomper->AttackWarningComponents[0]->IsActive());
		FVector Feet[4];
		TestTrue(TEXT("The stomping MULE has a footprint"), Stomper->GetLandingFootprint(Feet));
		const FVector Front = (Feet[0] + Feet[1]) * 0.5, Rear = (Feet[2] + Feet[3]) * 0.5;
		const FVector Forward = (Front - Rear).GetSafeNormal2D();
		const double GroundZ = Stomper->GetActorLocation().Z - Stomper->GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
		FActorSpawnParameters Always;
		Always.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		auto SpawnScaledBetty = [&](const FVector& At)
		{
			ATerSilkTrapBouncingBetty* Betty = Stomper->BouncingBettyClass ? World->SpawnActor<ATerSilkTrapBouncingBetty>(
				Stomper->BouncingBettyClass, FVector(At.X, At.Y, GroundZ + 37.0), FRotator::ZeroRotator, Always) : nullptr;
			if (Betty) Betty->ApplyCarrierScale(Stomper->CarrierMineScale);
			return Betty;
		};
		ATerSilkTrapBouncingBetty* UnderFrontFeet = SpawnScaledBetty(Front + Forward * 100.0);
		ATerSilkTrapBouncingBetty* UnderRearFeet = SpawnScaledBetty(Rear);
		if (TestNotNull(TEXT("Mines placed under the stomping MULE"), UnderFrontFeet) && UnderRearFeet)
		{
			TestTrue(TEXT("The rear mine is out of the front-toe line's reach"),
				FVector::Dist2D(UnderRearFeet->GetActorLocation(), Front) > UnderRearFeet->GetCarrierCrushRadius() + 200.0);
			Stomper->ApplyMineLandingDamage();
			Stomper->ApplyMineLandingDamage();
			TestEqual(TEXT("The second mine sheds both front plates"), Stomper->DamagedLegMask, 3);
			{
				// The first damaging landing (no leg broken) snatches both front feet up and puts them down again, in place.
				TestTrue(TEXT("Parts blowing off starts the front-foot flinch"), Stomper->IsFlinching());
				const FVector FlinchFrom = Stomper->GetActorLocation();
				auto CountNiagara = [World]()
				{
					int32 Count = 0;
					for (TObjectIterator<UNiagaraComponent> It; It; ++It) Count += It->GetWorld() == World ? 1 : 0;
					return Count;
				};
				Stomper->UpdateBodyPresentation(Stomper->LegDamageFlinchRaiseTime * 0.5f);
				const double FullLift = Stomper->LegDamageFlinchLift;
				TestTrue(TEXT("The flinch lifts the front feet higher than the stomp"), FullLift > 1.0);
				TestTrue(TEXT("The front feet are still rising halfway through the raise time"),
					Stomper->RigLeapTuck == 0.0 && Stomper->RigFrontLift > 0.5 * FullLift && Stomper->RigFrontLift < FullLift);
				Stomper->UpdateBodyPresentation(Stomper->LegDamageFlinchRaiseTime * 0.5f);
				TestTrue(TEXT("The front feet are fully up when the raise time ends"),
					Stomper->RigLeapTuck == 0.0 && FMath::IsNearlyEqual(Stomper->RigFrontLift, FullLift, 0.01));
				const int32 NiagaraBeforePutDown = CountNiagara();
				Stomper->UpdateBodyPresentation(Stomper->LegDamageFlinchLowerTime * 0.5f);
				TestTrue(TEXT("Then they come back down"), Stomper->IsFlinching() && Stomper->RigFrontLift > 0.0 && Stomper->RigFrontLift < FullLift);
				Stomper->UpdateBodyPresentation(Stomper->LegDamageFlinchLowerTime * 0.6f);
				TestTrue(TEXT("The flinch ends with the front feet planted on the ground"),
					!Stomper->IsFlinching() && Stomper->RigLeapTuck < 0.0 && Stomper->RigFrontLift == 0.0);
				TestTrue(TEXT("Putting the feet down spawns no ground effect and sets off no mine"), CountNiagara() == NiagaraBeforePutDown
					&& UnderFrontFeet->GetTrapState() != ETerSilkTrapState::Dead && UnderRearFeet->GetTrapState() != ETerSilkTrapState::Dead);
				TestTrue(TEXT("The flinch does not move the MULE"), Stomper->GetActorLocation().Equals(FlinchFrom, 0.1));
			}
			Stomper->BeginStomp(nullptr);
			Stomper->UpdateSlam(Stomper->StompRaiseTime);
			Stomper->UpdateSlam(Stomper->StompStrikeTime);
			TestTrue(TEXT("The stomp leaves normally buried front mines untouched"), UnderFrontFeet->GetTrapState() != ETerSilkTrapState::Dead);
			TestTrue(TEXT("The stomp leaves the mine under the rear feet"), UnderRearFeet->GetTrapState() != ETerSilkTrapState::Dead);
			TestTrue(TEXT("A normal buried mine cannot down the stomping carrier"), !Stomper->IsDowned() && Stomper->GetBrokenLegCount() == 0);
			TestFalse(TEXT("Going down stops the front-foot flinch"), Stomper->IsFlinching());
			// Reflected mines between the front feet must be hit by the strike, even away from either toe.
			for (auto* Betty : {UnderFrontFeet, UnderRearFeet})
			{
				Betty->bKnocked = true; Betty->bPrimedForCarrier = true; Betty->SetState(ETerSilkTrapState::Airborne);
			}
			UnderFrontFeet->SetActorLocation(UnderFrontFeet->GetActorLocation() + FVector(Front.X, Front.Y, GroundZ + 10.0) - UnderFrontFeet->GetPrimedLocation());
			UnderRearFeet->SetActorLocation(UnderRearFeet->GetActorLocation() + FVector(Rear.X, Rear.Y, GroundZ + 10.0) - UnderRearFeet->GetPrimedLocation());
			Stomper->BeginStomp(nullptr);
			Stomper->UpdateSlam(Stomper->StompRaiseTime);
			Stomper->UpdateSlam(Stomper->StompStrikeTime);
			TestTrue(TEXT("The actual stomp consumes a reflected Betty between the front toes"), UnderFrontFeet->GetTrapState() == ETerSilkTrapState::Dead);
			TestTrue(TEXT("The front-only stomp leaves the primed rear Betty untouched"), UnderRearFeet->GetTrapState() != ETerSilkTrapState::Dead);
			TestTrue(TEXT("The third mine from a stomp downs the MULE"), Stomper->IsDowned());
		}
		for (AActor* Spawned : TArray<AActor*>{UnderFrontFeet, UnderRearFeet, Stomper}) if (IsValid(Spawned)) Spawned->Destroy();
	}
	// Jump impact covers the interior of all four feet, with a ground-height guard rather than an airborne render pose.
	{
		AActor* LandingFloor = World->SpawnActor<AActor>();
		UBoxComponent* FloorBox = NewObject<UBoxComponent>(LandingFloor);
		LandingFloor->SetRootComponent(FloorBox);
		FloorBox->SetBoxExtent(FVector(1200, 1200, 10));
		FloorBox->SetCollisionProfileName(TEXT("BlockAll"));
		FloorBox->SetCollisionObjectType(ECC_WorldStatic);
		FloorBox->RegisterComponent();
		LandingFloor->SetActorLocation(FVector(0, 11000, -10));
		ATerMuleCarrier* LandingProbe = World->SpawnActor<ATerMuleCarrier>(MuleBP, FVector(0, 11000, 180), FRotator::ZeroRotator);
		LandingProbe->AbilitySystem->AddAttributeSetSubobject(LandingProbe->Attributes.Get());
		LandingProbe->AbilitySystem->InitAbilityActorInfo(LandingProbe, LandingProbe);
		LandingProbe->Armor->RestoreArmor();
		// Match PIE's already-grounded movement mode before capturing the landing frame.
		LandingProbe->GetCharacterMovement()->SetMovementMode(MOVE_Walking);
		FVector Feet[4];
		TestTrue(TEXT("Landing regression has four feet"), LandingProbe->GetLandingFootprint(Feet));
		const double GroundZ = LandingProbe->GetActorLocation().Z - LandingProbe->GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
		FVector Center = (Feet[0] + Feet[1] + Feet[2] + Feet[3]) * 0.25;
		Center.Z = GroundZ + 10.0;
		FActorSpawnParameters Always; Always.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		auto SpawnPrimed = [&](const FVector& At)
		{
			auto* Betty = World->SpawnActor<ATerSilkTrapBouncingBetty>(LandingProbe->BouncingBettyClass, At, FRotator::ZeroRotator, Always);
			Betty->bKnocked = true; Betty->bPrimedForCarrier = true; Betty->SetState(ETerSilkTrapState::Airborne);
			Betty->SetActorLocation(At - (Betty->GetPrimedLocation() - Betty->GetActorLocation()));
			return Betty;
		};
		auto* UnderBody = SpawnPrimed(Center);
		auto* Outside = SpawnPrimed(Center + FVector(2000, 0, 0));
		auto* Above = SpawnPrimed(Center + FVector(0, 0, 500));
		LandingProbe->SlamEnd = LandingProbe->GetActorLocation();
		LandingProbe->LandSlam();
		TestTrue(TEXT("Actual jump landing consumes a primed Betty inside the four-foot footprint"), UnderBody->GetTrapState() == ETerSilkTrapState::Dead);
		TestTrue(TEXT("The first real landing starts the front-foot pain reaction"), LandingProbe->IsFlinching());
		LandingProbe->UpdateBodyPresentation(LandingProbe->LegDamageFlinchRaiseTime * 0.5f);
		TestTrue(TEXT("Landing recovery does not suppress the raised front legs"), LandingProbe->RigFrontLift > 0.5 && LandingProbe->RigLeapTuck == 0.0);
		TestTrue(TEXT("Landing misses a primed Betty outside the footprint"), Outside->GetTrapState() != ETerSilkTrapState::Dead);
		TestTrue(TEXT("Landing misses a primed Betty above the ground"), Above->GetTrapState() != ETerSilkTrapState::Dead);
		FBossArmorEntryState Shared; LandingProbe->Armor->GetArmorEntryState(TEXT("MuleArmor"), Shared);
		TestTrue(TEXT("One landing applies exactly one 33.4 percent armor hit"), FMath::IsNearlyEqual(Shared.CurrentArmor, Shared.MaxArmor * 0.666f, 0.01f));
		for (auto* Betty : {UnderBody, Outside, Above}) Betty->Destroy();
		// A ground hit goes through the shared combat dispatcher, then joins the overturned slide sequence on landing.
		auto* Sliding = World->SpawnActor<ATerSilkTrapBouncingBetty>(LandingProbe->BouncingBettyClass, FVector(30000, 30000, 35), FRotator::ZeroRotator, Always);
		Sliding->SetErrorBetty(true);
		Sliding->EnterBuried();
		TestTrue(TEXT("The buried Betty has an active attack hurtbox"), Sliding->Hurtbox->GetCollisionEnabled() == ECollisionEnabled::QueryOnly);
		FTerCombatHitDispatchParams GroundHit;
		GroundHit.SourceAbilitySystem = LandingProbe->GetAbilitySystemComponent();
		GroundHit.Target = Sliding;
		GroundHit.HitResult.Component = Sliding->Hurtbox;
		GroundHit.AttackDirection = FVector::ForwardVector;
		GroundHit.AttackSource = TerCombatGameplayTags::AttackSource_Player;
		GroundHit.FixedDamage = 1.0f;
		TestTrue(TEXT("A combat hit on a buried Betty starts its flip"), FTerCombatHitDispatcher::Dispatch(GroundHit)
			&& Sliding->GetTrapState() == ETerSilkTrapState::Airborne && Sliding->bKnocked
			&& Sliding->GetCharacterMovement()->IsFalling());
		TestFalse(TEXT("The fuse starts on landing, not at the buried hit"), World->GetTimerManager().TimerExists(Sliding->KnockFuseTimer));
		Sliding->Landed(FHitResult());
		TestTrue(TEXT("The inverted Betty starts the full fuse on landing"), FMath::IsNearlyEqual(World->GetTimerManager().GetTimerRemaining(Sliding->KnockFuseTimer), 10.0f, 0.01f));
		TestTrue(TEXT("An inverted Betty retains a targetable body hurtbox"), Sliding->Hurtbox->GetCollisionEnabled() == ECollisionEnabled::QueryOnly
			&& Sliding->Hurtbox->GetAttachParent() == Sliding->GetMesh() && Sliding->Hurtbox->GetAttachSocketName() == TEXT("body"));
		const float FuseRemaining = World->GetTimerManager().GetTimerRemaining(Sliding->KnockFuseTimer);
		TestTrue(TEXT("A second hit starts sliding instead of rejecting an inverted Betty"), Sliding->HandleCombatHit(FVector::ForwardVector, nullptr) && Sliding->IsSliding());
		const FVector SlideStart = Sliding->GetActorLocation();
		Sliding->TickPrimedSlide(Sliding->PrimedSlideDuration * 0.25f);
		const FVector SlideQuarter = Sliding->GetActorLocation();
		Sliding->TickPrimedSlide(Sliding->PrimedSlideDuration * 0.25f);
		const FVector SlideHalf = Sliding->GetActorLocation();
		TestTrue(TEXT("The Float Curve makes the first quarter travel farther than the next quarter"),
			SlideQuarter.X - SlideStart.X > SlideHalf.X - SlideQuarter.X && SlideHalf.X > SlideQuarter.X);
		TestTrue(TEXT("A repeated hit can redirect the slide"), Sliding->HandleCombatHit(FVector::RightVector, nullptr));
		TestEqual(TEXT("Re-hitting never restarts the existing explosion fuse"), World->GetTimerManager().GetTimerRemaining(Sliding->KnockFuseTimer), FuseRemaining);
		const FVector RedirectStart = Sliding->GetActorLocation();
		Sliding->TickPrimedSlide(Sliding->PrimedSlideDuration);
		TestTrue(TEXT("A completed redirected slide travels the configured distance and stops"), !Sliding->IsSliding()
			&& FMath::IsNearlyEqual(Sliding->GetActorLocation().Y - RedirectStart.Y, static_cast<double>(Sliding->PrimedSlideDistance), 0.1));
		const double SlideGround = LandingProbe->GetActorLocation().Z - LandingProbe->GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
		FVector Rear = LandingProbe->GetMesh()->GetSocketLocation(TEXT("Leg_BR_Lower02")); Rear.Z = SlideGround + 10;
		TestFalse(TEXT("Sliding near only a rear foot does not trigger the front-leg proximity counter"),
			LandingProbe->TryHitSlidingBetty(Sliding, Rear - FVector(200, 0, 0), Rear + FVector(200, 0, 0)));
		FVector Left, Right;
		TestTrue(TEXT("An intact MULE has a front-leg slide target"), LandingProbe->GetBettySlideTarget(Left, Right));
		FVector Front = (Left + Right) * 0.5; Front.Z = SlideGround + 10;
		TestTrue(TEXT("Sweeping through the gap between both toes reaches the carrier"), LandingProbe->IsBettySlideInReach(*Sliding, Front - FVector(200, 0, 0), Front + FVector(200, 0, 0)));
		Sliding->BeginSlideHeat();
		TestNotNull(TEXT("The approaching Betty uses the existing red warning overlay"), Sliding->GetMesh()->GetOverlayMaterial());
		Sliding->SlideHeatStartTime -= 0.2;
		TestTrue(TEXT("A warmed slide through the gap detonates even when both endpoints miss"),
			LandingProbe->TryHitSlidingBetty(Sliding, Front - FVector(200, 0, 0), Front + FVector(200, 0, 0)));
		LandingProbe->Armor->GetArmorEntryState(TEXT("MuleArmor"), Shared);
		TestTrue(TEXT("Sliding gives exactly the same 33.4 percent damage as landing on a Betty"), FMath::IsNearlyEqual(Shared.CurrentArmor, Shared.MaxArmor * 0.332f, 0.01f));
		TestFalse(TEXT("A detonated sliding Betty cannot damage the carrier twice"), LandingProbe->TryHitSlidingBetty(Sliding, Front, Front));
		TestFalse(TEXT("Contact detonation cancels the fuse"), World->GetTimerManager().IsTimerActive(Sliding->KnockFuseTimer));
		Sliding->Destroy();
		// Normal Bettys keep the old rule: only a popped Betty can be hit, and it blows up right after flipping onto the floor.
		{
			auto* Normal = World->SpawnActor<ATerSilkTrapBouncingBetty>(LandingProbe->BouncingBettyClass, FVector(32000, 30000, 35), FRotator::ZeroRotator, Always);
			Normal->EnterBuried();
			TestFalse(TEXT("A buried normal Betty has no hurtbox"), Normal->Hurtbox->GetCollisionEnabled() == ECollisionEnabled::QueryOnly);
			TestNull(TEXT("A normal Betty does not glow"), Normal->GetMesh()->GetOverlayMaterial());
			Normal->LeaveBuried(ETerSilkTrapState::Airborne);
			TestTrue(TEXT("A popped normal Betty can be knocked away"), Normal->HandleCombatHit(FVector::ForwardVector, nullptr));
			Normal->Landed(FHitResult());
			TestFalse(TEXT("A normal Betty never waits upside down"), Normal->IsPrimedForCarrier());
			TestTrue(TEXT("A normal Betty explodes half a second after flipping"),
				FMath::IsNearlyEqual(World->GetTimerManager().GetTimerRemaining(Normal->KnockFuseTimer), 0.5f, 0.01f));
			Normal->Destroy();
		}
		// The snagged error Betty tumbles end over end from the first frame and lands exactly on its inverted pose.
		{
			auto* Tumbler = World->SpawnActor<ATerSilkTrapBouncingBetty>(LandingProbe->BouncingBettyClass, FVector(34000, 30000, 300), FRotator(0, 37, 0), Always);
			Tumbler->SetErrorBetty(true);
			Tumbler->LaunchFromCarrier(FVector(34800, 30000, 37), 1.0f, 300.0f, true);
			Tumbler->SetTumbleFlight(540.0f, 2.0f, 0.06f, 0.7f, 0.9f);
			if (TestTrue(TEXT("The snagged Betty tumbles"), Tumbler->IsTumbling()))
			{
				const FVector TravelLocal = Tumbler->GetActorQuat().UnrotateVector(FVector::ForwardVector);
				TestTrue(TEXT("Positive tumble lifts the leading edge first (pitch up into the travel direction)"),
					FQuat(Tumbler->TumbleAxis, FMath::DegreesToRadians(10.0f)).RotateVector(TravelLocal).Z > 0.1);
				const float Scale = Tumbler->TumbleTotal / Tumbler->TumbleRawTotal;
				const float FirstFrame = (ATerSilkTrap::TumbleRawAngle(1.0f / 60.0f, 540.0f, 2.0f, 0.06f) * Scale) * 60.0f;
				TestTrue(TEXT("The snag spins faster on the first frame than the steady tumble"), FirstFrame > 540.0f * Scale * 1.5f);
				TestTrue(TEXT("The tumble flight is shortened"), FMath::IsNearlyEqual(Tumbler->DeploymentDuration, 0.9f, 0.001f));
				TestTrue(TEXT("At least half a turn"), Tumbler->TumbleTotal >= 180.0f && FMath::IsNearlyEqual(FMath::Fmod(Tumbler->TumbleTotal, 360.0f), 180.0f, 0.01f));
				const FTransform AtLanding = Tumbler->EvaluateTumbleMesh(Tumbler->DeploymentDuration);
				const FTransform Late = Tumbler->EvaluateTumbleMesh(Tumbler->DeploymentDuration + 0.5f);
				TestTrue(TEXT("The scripted landing frame is the inverted pose"),
					AtLanding.GetRotation().AngularDistance(Tumbler->TumbleFinalMesh.GetRotation()) < FMath::DegreesToRadians(2.0f)
					&& AtLanding.GetLocation().Equals(Tumbler->TumbleFinalMesh.GetLocation(), 0.5));
				TestTrue(TEXT("A late landing does not over-rotate"), Late.Equals(AtLanding, 0.01));
				TestTrue(TEXT("Launch starts half a turn away from the inverted pose"),
					Tumbler->EvaluateTumbleMesh(0.0f).GetRotation().AngularDistance(Tumbler->TumbleFinalMesh.GetRotation()) > FMath::DegreesToRadians(170.0f));
				Tumbler->DeploymentElapsed = Tumbler->DeploymentDuration;
				Tumbler->GetMesh()->SetRelativeTransform(AtLanding);
				const FVector BodyBefore = Tumbler->GetPrimedLocation();
				Tumbler->Landed(FHitResult());
				TestTrue(TEXT("Touching down only changes state: the body does not jump"), Tumbler->GetPrimedLocation().Equals(BodyBefore, 1.0));
				TestTrue(TEXT("It lands upside down, waiting to be pushed"), Tumbler->IsPrimedForCarrier() && !Tumbler->bOverturnedFuseStarted);
				TestTrue(TEXT("The first push starts its fuse"), Tumbler->HandleCombatHit(FVector::ForwardVector, nullptr) && Tumbler->bOverturnedFuseStarted
					&& FMath::IsNearlyEqual(World->GetTimerManager().GetTimerRemaining(Tumbler->KnockFuseTimer), 10.0f, 0.01f));
			}
			Tumbler->Destroy();
		}
		// The first scatter turns three far-apart landings into error Bettys and deflects the snagged one's path.
		{
			LandingProbe->PendingMineLandings.Reset();
			const FVector ScatterCenter = LandingProbe->GetActorLocation();
			for (int32 Index = 0; Index < 10; ++Index)
				LandingProbe->PendingMineLandings.Add(ScatterCenter + FVector(900, 0, 0).RotateAngleAxis(Index * 36.0f, FVector::UpVector) - FVector(0, 0, 140));
			const TArray<FVector> Original = LandingProbe->PendingMineLandings;
			LandingProbe->ErrorBettyCount = 3;
			LandingProbe->ErrorBettyIndices.Reset();
			LandingProbe->TumblingErrorBetty = 0;
			LandingProbe->SelectErrorBetties();
			TestEqual(TEXT("Exactly three error Bettys"), LandingProbe->PendingErrorBetties.Num(), 3);
			double MinGap = UE_PI;
			for (int32 A = 0; A < LandingProbe->PendingErrorBetties.Num(); ++A)
				for (int32 B = A + 1; B < LandingProbe->PendingErrorBetties.Num(); ++B)
				{
					const FVector PA = LandingProbe->PendingMineLandings[LandingProbe->PendingErrorBetties[A]] - ScatterCenter;
					const FVector PB = LandingProbe->PendingMineLandings[LandingProbe->PendingErrorBetties[B]] - ScatterCenter;
					MinGap = FMath::Min(MinGap, FMath::Abs(FMath::FindDeltaAngleRadians(FMath::Atan2(PA.Y, PA.X), FMath::Atan2(PB.Y, PB.X))));
				}
			TestTrue(FString::Printf(TEXT("The error Bettys fly out in clearly different directions (%.0f deg)"), FMath::RadiansToDegrees(MinGap)), MinGap > FMath::DegreesToRadians(60.0));
			TestTrue(TEXT("One of them is the snagged tumbler"), LandingProbe->PendingErrorBetties.Contains(LandingProbe->PendingTumbleBetty));
			if (LandingProbe->PendingMineLandings.IsValidIndex(LandingProbe->PendingTumbleBetty))
				TestFalse(TEXT("The snagged Betty's landing is deflected from its scheduled point"),
					LandingProbe->PendingMineLandings[LandingProbe->PendingTumbleBetty].Equals(Original[LandingProbe->PendingTumbleBetty], 10.0));
			LandingProbe->ErrorBettyIndices = {7, 7, 42};
			LandingProbe->ErrorBettyCount = 20;
			LandingProbe->SelectErrorBetties();
			TestTrue(TEXT("Manual picks skip duplicates and out-of-range entries, and the count is clamped"),
				LandingProbe->PendingErrorBetties.Num() == 10 && LandingProbe->PendingErrorBetties[0] == 7);
		}
		LandingProbe->Destroy();
		LandingFloor->Destroy();
	}
	// Armor shedding starts the lift regardless of damage source. A full break interrupts it for the groggy reaction.
	{
		ATerMuleCarrier* Predamaged = World->SpawnActor<ATerMuleCarrier>(MuleBP, FVector(0, 12000, 180), FRotator::ZeroRotator);
		Predamaged->AbilitySystem->AddAttributeSetSubobject(Predamaged->Attributes.Get());
		Predamaged->AbilitySystem->InitAbilityActorInfo(Predamaged, Predamaged);
		Predamaged->AbilitySystem->SetNumericAttributeBase(UTerEnemyAttributeSet::GetMaxHealthAttribute(), 10000);
		Predamaged->AbilitySystem->SetNumericAttributeBase(UTerEnemyAttributeSet::GetHealthAttribute(), 10000);
		Predamaged->Combat->InitializeWithAbilitySystem(Predamaged->AbilitySystem);
		Predamaged->DamageReceiver->InitializeWithAbilitySystem(Predamaged->AbilitySystem);
		Predamaged->Armor->RestoreArmor();
		FBossArmorEntryState LeftState;
		Predamaged->Armor->GetArmorEntryState(TEXT("MuleArmor"), LeftState);
		Predamaged->Armor->ResolveArmorHit(Predamaged->LegHurtboxes[0], LeftState.MaxArmor * 0.668f);
		Predamaged->CheckBrokenLegs(nullptr);
		TestTrue(TEXT("Crossing the armor-shed threshold starts the lift and queues the spiders"),
			Predamaged->DamagedLegMask == 3 && Predamaged->IsFlinching() && Predamaged->IsDeployingArmorSpiders());
		Predamaged->ApplyMineLandingDamage();
		TestTrue(TEXT("A mine landing that breaks a leg does not flinch"),
			Predamaged->GetBrokenLegCount() == 2 && Predamaged->DamagedLegMask == 3 && !Predamaged->IsFlinching()
			&& !Predamaged->IsDeployingArmorSpiders());
		Predamaged->Destroy();
	}
	// Execution windows: a jump attack can start it from the collapse on, F from the front once fully down; both keep working
	// while it stands back up and after it stands again on its stumps. Executing a rising/standing carrier lays it back down.
	{
		TestTrue(TEXT("The three player jump attacks are recognised"),
			ATerMuleCarrier::IsJumpAttackHitId(TerItemTags::Equipment_Katana_JumpAttack.GetTag().GetTagName())
			&& ATerMuleCarrier::IsJumpAttackHitId(TerItemTags::Equipment_Katana_JumpAttack2.GetTag().GetTagName())
			&& ATerMuleCarrier::IsJumpAttackHitId(TerItemTags::Equipment_GreatSword_JumpStrongAttack.GetTag().GetTagName()));
		TestFalse(TEXT("A normal attack is not a jump attack"),
			ATerMuleCarrier::IsJumpAttackHitId(TerItemTags::Equipment_Katana_Attack1.GetTag().GetTagName()));
		auto SpawnGroggy = [&](const FVector& At)
		{
			ATerMuleCarrier* Carrier = World->SpawnActor<ATerMuleCarrier>(MuleBP, At, FRotator::ZeroRotator);
			Carrier->AbilitySystem->AddAttributeSetSubobject(Carrier->Attributes.Get());
			Carrier->AbilitySystem->InitAbilityActorInfo(Carrier, Carrier);
			Carrier->AbilitySystem->SetNumericAttributeBase(UTerEnemyAttributeSet::GetMaxHealthAttribute(), 10000);
			Carrier->AbilitySystem->SetNumericAttributeBase(UTerEnemyAttributeSet::GetHealthAttribute(), 10000);
			Carrier->Combat->InitializeWithAbilitySystem(Carrier->AbilitySystem);
			Carrier->DamageReceiver->InitializeWithAbilitySystem(Carrier->AbilitySystem);
			Carrier->Armor->RestoreArmor();
			Carrier->BreakFrontLegForCheat(0);
			Carrier->BreakFrontLegForCheat(1);
			return Carrier;
		};
		ATerCharacter* Executor = World->SpawnActor<ATerCharacter>();
		ATerMuleCarrier* Rising = SpawnGroggy(FVector(0, 16000, 180));
		TestTrue(TEXT("Both broken legs down the carrier"), Rising->IsDowned());
		Rising->UpdateBodyPresentation(Rising->RearDuration + 0.2f);
		TestTrue(TEXT("A jump attack can execute as soon as it starts to collapse"), Rising->IsInExecutionWindow(true));
		TestFalse(TEXT("F still waits for the collapse to finish"), Rising->IsInExecutionWindow(false));
		const float ToRecovery = Rising->GroggyDuration - 0.2f + 0.05f;
		for (float Step = 0.0f; Step < ToRecovery; Step += 0.1f) Rising->UpdateBodyPresentation(FMath::Min(0.1f, ToRecovery - Step));
		Rising->UpdateBodyPresentation(Rising->RecoverDuration * 0.5f);
		TestTrue(TEXT("Halfway up it is recovering"), Rising->bRecovering && Rising->IsDowned());
		Executor->SetActorLocation(Rising->GetActorLocation() + FVector(250, 0, 0));
		TestTrue(TEXT("F from the front works while it stands back up"), Rising->CanInteract_Implementation(Executor));
		Executor->SetActorLocation(Rising->GetActorLocation() - FVector(250, 0, 0));
		TestFalse(TEXT("but not from behind"), Rising->CanInteract_Implementation(Executor));
		TestTrue(TEXT("The execution prompt stays on while it rises"),
			Rising->ExecutionBounds->GetCollisionEnabled() == ECollisionEnabled::QueryOnly);
		Rising->BeginExecution(Executor);
		Rising->UpdateBodyPresentation(0.01f);
		TestTrue(TEXT("Executing a rising carrier stabilizes the shared mounting pose"), Rising->IsDowned() && !Rising->bRecovering
			&& Rising->bExecutionActive && FMath::IsNearlyEqual(Rising->RigDownedTime, 1.61, 0.01));
		Rising->Destroy();

		ATerMuleCarrier* Standing = SpawnGroggy(FVector(0, 20000, 180));
		const float ToStanding = Standing->RearDuration + Standing->GroggyDuration + Standing->RecoverDuration + 0.2f;
		for (float Step = 0.0f; Step < ToStanding; Step += 0.1f) Standing->UpdateBodyPresentation(FMath::Min(0.1f, ToStanding - Step));
		TestTrue(TEXT("The carrier stands again on its stumps"), !Standing->IsDowned() && !Standing->bRecovering);
		Executor->SetActorLocation(Standing->GetActorLocation() + FVector(250, 0, 0));
		TestTrue(TEXT("F from the front still executes it after the groggy wears off"), Standing->CanInteract_Implementation(Executor)
			&& Standing->ExecutionBounds->GetCollisionEnabled() == ECollisionEnabled::QueryOnly);
		TestTrue(TEXT("So does a jump attack"), Standing->IsInExecutionWindow(true));
		// A jump hit whose instigator is not a player character is just a hit.
		FTerCombatHitDispatchParams JumpHit;
		JumpHit.SourceAbilitySystem = Other->GetAbilitySystemComponent();
		JumpHit.Target = Standing;
		JumpHit.FixedDamage = 100;
		JumpHit.HitId = TerItemTags::Equipment_GreatSword_JumpStrongAttack.GetTag().GetTagName();
		JumpHit.HitResult.Component = Standing->BodyHurtbox;
		const float HealthBeforeJump = Standing->Attributes->GetHealth();
		FTerCombatHitDispatcher::Dispatch(JumpHit);
		TestTrue(TEXT("A jump hit from a non-player does damage instead of executing"),
			Standing->Attributes->GetHealth() < HealthBeforeJump && !Standing->PendingJumpExecutor.IsValid());
		// A pending jump execution that can't start (no player ability system) leaves the carrier as it was.
		Standing->PendingJumpExecutor = Executor;
		Standing->StartPendingJumpExecution();
		TestTrue(TEXT("A jump execution that fails to start changes nothing"), !Standing->PendingJumpExecutor.IsValid()
			&& !Standing->bExecutionActive && !Standing->IsDowned() && !Standing->JumpExecutionCharacter.IsValid());
		Standing->BeginExecution(Executor);
		TestTrue(TEXT("Executing a standing carrier lays it back down and holds it still"), Standing->IsDowned() && !Standing->bRecovering
			&& Standing->GetCharacterMovement()->MovementMode == MOVE_None && Standing->ExecutionBlendElapsed >= 0.0f);
		Standing->UpdateBodyPresentation(0.5f);
		TestTrue(TEXT("It blends from its standing pose into the downed pose"), Standing->ExecutionBlendElapsed < 0.0f);
		Standing->Destroy();
		Executor->Destroy();
	}
	// Blowing up: no camera shake on the finale, and a distortion ring that first pulls the air in, then shoves it out.
	{
		ATerMuleCarrier* Blaster = World->SpawnActor<ATerMuleCarrier>(MuleBP, FVector(0, 24000, 180), FRotator::ZeroRotator);
		TestTrue(TEXT("The MULE blowing up does not shake the camera"), Blaster->GetExecutionFinaleCameraShake() == nullptr);
		TestNotNull(TEXT("The MULE has a blast shockwave material"), Blaster->BlastShockwaveMaterial.Get());
		const FTerMuleShockwaveSettings& Wave = Blaster->BlastShockwave;
		if (UTerMuleShockwaveComponent* Ring = Blaster->SpawnBlastShockwave(Blaster->GetActorLocation(), 1.0f))
		{
			const float Start = Ring->GetRingRadius();
			Ring->Advance(Wave.CompressTime / Wave.PlayRate * 0.8f);
			TestTrue(TEXT("The air is pulled in first: the ring tightens and bends inward"),
				Ring->GetRingRadius() < Start && Ring->GetBend() < 0.0f && Ring->GetStrengthAlpha() > 0.0f);
			const float Compressed = Ring->GetRingRadius();
			Ring->Advance((Wave.CompressTime * 0.2f + Wave.ExpandTime * 0.4f) / Wave.PlayRate);
			TestTrue(TEXT("Then it is shoved out: the ring races outward, bends outward and fades"),
				Ring->GetRingRadius() > Compressed * 2.0f && Ring->GetBend() > 0.0f && Ring->GetStrengthAlpha() < 1.0f);
			Ring->Advance(Wave.ExpandTime / Wave.PlayRate);
			TestFalse(TEXT("The ring removes itself when the wave is over"), Ring->IsRunning());
		}
		// Play rate is the BP's speed knob: twice as fast finishes in half the time.
		Blaster->BlastShockwave.PlayRate = 2.0f;
		if (UTerMuleShockwaveComponent* Fast = Blaster->SpawnBlastShockwave(Blaster->GetActorLocation(), 1.0f))
		{
			const float Half = (Wave.CompressTime + Wave.ExpandTime) * 0.5f;
			Fast->Advance(Half * 0.9f);
			TestTrue(TEXT("At double speed it is still running just before half the time"), Fast->IsRunning());
			Fast->Advance(Half * 0.2f);
			TestFalse(TEXT("At double speed it is over just after half the time"), Fast->IsRunning());
		}
		Blaster->Destroy();
	}
	// The finale blast also flings a few small parts far out, each trailing smoke sized to the part.
	{
		ATerMuleCarrier* Flinger = World->SpawnActor<ATerMuleCarrier>(MuleBP, FVector(0, 27000, 180), FRotator::ZeroRotator);
		const FTerMuleFlyingPartSettings& Settings = Flinger->FlyingParts;
		TestNotNull(TEXT("The flying parts have a smoke trail"), Settings.SmokeTrailFX.Get());
		if (Settings.SmokeTrailFX)
			for (const FNiagaraEmitterHandle& Handle : Settings.SmokeTrailFX->GetEmitterHandles())
				if (const FVersionedNiagaraEmitterData* Data = Handle.GetEmitterData())
					TestFalse(TEXT("The smoke is left behind in world space, so it draws a trail"), Data->bLocalSpace);
		Flinger->SpawnWreckChunks(NAME_None, true);
		TestEqual(TEXT("The finale flings the configured number of small parts"), Flinger->LaunchedFlyingParts.Num(), Settings.Count);
		TArray<FVector> Directions;
		for (const TWeakObjectPtr<AStaticMeshActor>& Weak : Flinger->LaunchedFlyingParts)
		{
			AStaticMeshActor* Part = Weak.Get();
			if (!TestNotNull(TEXT("A flung part exists"), Part)) continue;
			UStaticMeshComponent* Root = Part->GetStaticMeshComponent();
			const FVector Velocity = Root->GetPhysicsLinearVelocity();
			TestTrue(TEXT("A flung part flies far faster than the wreck chunks"), Root->IsSimulatingPhysics() && Velocity.Size() > 350.0f * 3.0f);
			TestTrue(TEXT("A flung part never heads into the floor"), Velocity.Z > 0.0f);
			TestEqual(TEXT("Flung parts ignore the other wreck chunks"), Root->GetCollisionResponseToChannel(ECC_PhysicsBody), ECR_Ignore);
			TestTrue(TEXT("A flung part is small"), Root->GetStaticMesh() && Root->GetStaticMesh()->GetBounds().SphereRadius <= 35.0f);
			Directions.Add(Velocity.GetSafeNormal2D());
			TArray<UNiagaraComponent*> Smokes;
			Part->GetComponents<UNiagaraComponent>(Smokes);
			TestTrue(TEXT("A flung part trails smoke sized within the limits"), Smokes.Num() == 1
				&& Smokes[0]->GetComponentScale().X >= Settings.SmokeScaleMin - KINDA_SMALL_NUMBER
				&& Smokes[0]->GetComponentScale().X <= Settings.SmokeScaleMax + KINDA_SMALL_NUMBER);
		}
		bool bSpread = false;
		for (int32 A = 0; A < Directions.Num(); ++A)
			for (int32 B = A + 1; B < Directions.Num(); ++B)
				bSpread |= FVector::DotProduct(Directions[A], Directions[B]) < 0.0f;
		TestTrue(TEXT("The flung parts scatter in different directions"), bSpread);
		for (const TWeakObjectPtr<AStaticMeshActor>& Weak : Flinger->LaunchedFlyingParts)
			if (Weak.IsValid()) Weak->Destroy();
		for (TActorIterator<AStaticMeshActor> It(World); It; ++It)
			if (It->GetLifeSpan() > 0.0f && FVector::Dist(It->GetActorLocation(), Flinger->GetActorLocation()) < 3000.0f) It->Destroy();
		Flinger->Destroy();
	}
	// A saved instance can still contain the old subtree bake; presentation must use the current class selection.
	WeakPointProbe->LegDebris[0].HiddenMaterialSlot = INDEX_NONE;
	WeakPointProbe->LegDebris[0].Pieces.Reset();
	FBossArmorEntryState FrontState;
	WeakPointProbe->Armor->GetArmorEntryState(TEXT("MuleArmor"), FrontState);
	TestEqual(TEXT("The shared gauge is deliberately durable"), FrontState.MaxArmor, 5000.0f);
	FTerCombatHitDispatchParams SwordHit;
	SwordHit.SourceAbilitySystem = Other->GetAbilitySystemComponent(); SwordHit.Target = WeakPointProbe; SwordHit.FixedDamage = 250;
	const float HealthBeforeSword = WeakPointProbe->Attributes->GetHealth();
	for (int32 Index = 0; Index < 4; ++Index)
	{
		SwordHit.HitResult.Component = Index % 2 == 0 ? WeakPointProbe->BodyHurtbox.Get() : WeakPointProbe->LegHurtboxes[1].Get();
		FTerCombatHitDispatcher::Dispatch(SwordHit);
	}
	WeakPointProbe->Armor->GetArmorEntryState(TEXT("MuleArmor"), FrontState);
	TestTrue(TEXT("Body and leg attacks consume the same whole-body armor gauge"), FMath::IsNearlyEqual(FrontState.CurrentArmor, 4000.0f, 0.01f));
	TestTrue(TEXT("Normal attacks still damage health"), WeakPointProbe->Attributes->GetHealth() < HealthBeforeSword);
	{
		FTerCombatHitDispatchParams FollowUp = SwordHit;
		FollowUp.bArmorOnly = true; FollowUp.SwingTargetState = MakeShared<FTerCombatSwingTargetState>();
		FollowUp.SwingTargetState->ArmorDamage = 500.0f; FollowUp.SwingTargetState->bHasArmorDamage = true;
		FTerCombatHitDispatcher::Dispatch(FollowUp);
		FollowUp.HitResult.Component = WeakPointProbe->LegHurtboxes[0];
		FTerCombatHitDispatcher::Dispatch(FollowUp);
		WeakPointProbe->Armor->GetArmorEntryState(TEXT("MuleArmor"), FrontState);
		TestTrue(TEXT("One swing spanning both legs consumes shared armor only once"), FMath::IsNearlyEqual(FrontState.CurrentArmor, 4000.0f, 0.01f));
	}
	WeakPointProbe->BreakFrontLegForCheat(1);
	TestTrue(TEXT("Both broken front legs cause collapse"), WeakPointProbe->IsDowned() && !WeakPointProbe->IsDestroyed());
	ATerCharacter* Executor = World->SpawnActor<ATerCharacter>();
	Executor->SetActorLocation(WeakPointProbe->GetActorLocation() + FVector(250, 0, 0));
	TestFalse(TEXT("Execution waits for the fall to finish"), WeakPointProbe->CanInteract_Implementation(Executor));
	WeakPointProbe->UpdateBodyPresentation(WeakPointProbe->RearDuration + 1.2f);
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
	TestTrue(TEXT("Struggling keeps the front feet planted and the body near level"), WeakPointProbe->RigFrontLift == 0.0 && FMath::Abs(BuckUp.Y) < 0.25);
	FName AnchorBone;
	FTransform AnchorRelative;
	TestNotNull(TEXT("The body supplies a climbing anchor"), WeakPointProbe->GetExecutionAnchor(ETerExecutionBeat::Climb, AnchorBone, AnchorRelative));
	WeakPointProbe->GetExecutionAnchor(ETerExecutionBeat::Slash, AnchorBone, AnchorRelative);
	TestEqual(TEXT("The hacking performance keeps its fixed seat socket"), AnchorBone, FName(TEXT("MuleExecutionSeat")));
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
	// The follow checks below stand the player inside the stomp range; hold the stomp until its own check.
	Launcher->NextStompTime = World->GetTimeSeconds() + 100;
	if (!Launcher->GetController())
		World->SpawnActor<AAIController>()->Possess(Launcher);
	Launcher->Tick(0.1f);
	TestTrue(TEXT("A carrier without a navmesh never supplies direct chase input"), Launcher->GetPendingMovementInputVector().IsNearlyZero());
	TestFalse(TEXT("Without navigation the carrier cannot start a follow path"), Launcher->UpdateNavigationFollow(Player, FVector::Dist2D(Player->GetActorLocation(), Launcher->GetActorLocation())));
	const double FollowRetryTime = Launcher->NextNavigationFollowTime;
	TestTrue(TEXT("Failed navigation waits before searching again"), FollowRetryTime > World->GetTimeSeconds());
	Launcher->UpdateNavigationFollow(Player, FVector::Dist2D(Player->GetActorLocation(), Launcher->GetActorLocation()));
	TestEqual(TEXT("Follow path retries are throttled within a frame"), Launcher->NextNavigationFollowTime, FollowRetryTime);
	Launcher->ConsumeMovementInputVector();
	Player->SetActorLocation(FVector(Launcher->FollowStopDistance - 150.0f, 0, 100));
	Launcher->Tick(0.1f);
	TestTrue(TEXT("A nearby player cannot cause direct retreat outside navigation"), Launcher->ConsumeMovementInputVector().IsNearlyZero());
	Player->SetActorLocation(FVector(Launcher->FollowStopDistance, 0, 100));
	Launcher->Tick(0.1f);
	TestTrue(TEXT("The carrier holds position inside the distance band"), Launcher->ConsumeMovementInputVector().IsNearlyZero());
	Launcher->NextStompTime = World->GetTimeSeconds();
	Launcher->Tick(0.1f);
	TestTrue(TEXT("A facing player too close to jump at gets the front-leg stomp"), Launcher->SlamPhase == ETerMuleSlamPhase::StompRaise);
	Launcher->CancelSlam();
	Launcher->ConsumeMovementInputVector();
	Launcher->NextStompTime = World->GetTimeSeconds() + 100;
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
	TestTrue(TEXT("The middle of the burst has a partial wave"), Launcher->LiveTraps.Num() > 1 && Launcher->LiveTraps.Num() < Launcher->MineCount);
	Launcher->UpdateDeployment(0.21f);
	TestEqual(TEXT("The completed burst emits exactly MineCount mines"), Launcher->LiveTraps.Num(), Launcher->MineCount);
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
	int32 ErrorBettys = 0;
	int32 Tumblers = 0;
	for (const TWeakObjectPtr<ATerSilkTrap>& Trap : Launcher->LiveTraps)
	{
		const ATerSilkTrapBouncingBetty* Betty = Cast<ATerSilkTrapBouncingBetty>(Trap.Get());
		ErrorBettys += Betty && Betty->IsErrorBetty();
		if (Trap->IsTumbling())
		{
			// The snagged error Betty has its own shorter, deflected tumbling flight (covered by the Betty tests).
			++Tumblers;
			TestTrue(TEXT("Only an error Betty tumbles"), Betty && Betty->IsErrorBetty());
			continue;
		}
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
			ToLanding.Size2D() >= Launcher->MineScatterInnerRadius - 0.01 && ToLanding.Size2D() <= Launcher->MineScatterOuterRadius + 0.01);
		MinAcross = FMath::Min(MinAcross, ToLanding.Y);
		MaxAcross = FMath::Max(MaxAcross, ToLanding.Y);
	}
	TestTrue(TEXT("The random wave has a broad lateral spread"), MaxAcross - MinAcross > 400);
	TestEqual(TEXT("The first scatter makes three error Bettys"), ErrorBettys, FMath::Min(Launcher->ErrorBettyCount, Launcher->MineCount));
	TestEqual(TEXT("Exactly one of them is snagged and tumbles"), Tumblers, 1);
	for (int32 Index = 0; Index < Launcher->PendingMineLandings.Num(); ++Index)
		for (int32 OtherIndex = 0; OtherIndex < Index; ++OtherIndex)
			if (Index != Launcher->PendingTumbleBetty && OtherIndex != Launcher->PendingTumbleBetty)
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
		TestTrue(TEXT("The annulus remains centered on MULE regardless of heading and player position"),
			Local.Size2D() >= Launcher->MineScatterInnerRadius - 0.01 && Local.Size2D() <= Launcher->MineScatterOuterRadius + 0.01);
		bReachedBehind |= Local.X < -100;
		bReachedAhead |= Local.X > 100;
	}
	TestTrue(TEXT("Mines scatter both ahead of and behind MULE"), bReachedBehind && bReachedAhead);
	{
		// Distance-uniform radius: as many mines fall inside the middle radius as outside it (area-uniform puts about a third inside).
		const TArray<FVector> SavedLandings = Launcher->PendingMineLandings;
		Launcher->PendingMineLandings.Reset();
		const double MidRadius = (Launcher->MineScatterInnerRadius + Launcher->MineScatterOuterRadius) * 0.5;
		double RadiusSum = 0.0;
		int32 Inside = 0;
		constexpr int32 Samples = 400;
		for (int32 Index = 0; Index < Samples; ++Index)
		{
			const double Radius = FVector::Dist2D(Launcher->GetMineLandingCandidate(), Launcher->GetActorLocation());
			RadiusSum += Radius;
			Inside += Radius < MidRadius ? 1 : 0;
		}
		const double MeanRadius = RadiusSum / Samples;
		const double InsideShare = static_cast<double>(Inside) / Samples;
		TestTrue(FString::Printf(TEXT("Mine distances spread evenly by distance (mean %.0f vs %.0f, %.2f inside the middle radius)"), MeanRadius, MidRadius, InsideShare),
			FMath::Abs(MeanRadius - MidRadius) <= MidRadius * 0.08 && InsideShare >= 0.4 && InsideShare <= 0.6);
		Launcher->PendingMineLandings = SavedLandings;
	}
	Launcher->SetActorRotation(FRotator::ZeroRotator);
	Player->SetActorLocation(FVector(1500, 0, 100));
	Launcher->UpdateDeployment(Launcher->MineRecoveryTime + 0.01f);
	TestTrue(TEXT("A default mine wave ends without a melee spider windup"), Launcher->GetDeploymentPhase() == ETerMuleDeploymentPhase::Idle);
	const int32 DefaultMines = Launcher->MineCount;
	TestEqual(TEXT("Only the default MineCount mines exist after the default deployment"), Launcher->LiveTraps.Num(), DefaultMines);
	{
		// The carrier lays Bouncing Betties only, each with a doubled blast, effect and detection range but the same knock distance.
		const ATerSilkTrapBouncingBetty* BettyDefaults = Launcher->BouncingBettyClass
			? Launcher->BouncingBettyClass->GetDefaultObject<ATerSilkTrapBouncingBetty>() : nullptr;
		if (TestNotNull(TEXT("The carrier's mine class is a Bouncing Betty"), BettyDefaults))
			for (const TWeakObjectPtr<ATerSilkTrap>& Trap : Launcher->LiveTraps)
			{
				const ATerSilkTrapBouncingBetty* Betty = Cast<ATerSilkTrapBouncingBetty>(Trap.Get());
				if (!TestNotNull(TEXT("Every laid mine is a Bouncing Betty"), Betty)) continue;
				const float Scale = Launcher->CarrierMineScale;
				TestEqual(TEXT("Laid Betty blast radius is scaled"), Betty->ExplosionRadius, BettyDefaults->ExplosionRadius * Scale);
				TestEqual(TEXT("Laid Betty reflected blast radius is scaled"), Betty->ReflectedExplosionRadius, BettyDefaults->ReflectedExplosionRadius * Scale);
				TestEqual(TEXT("Laid Betty keeps its original player detection radius"), Betty->TriggerRadius, BettyDefaults->TriggerRadius);
				TestEqual(TEXT("Laid Betty keeps its scaled primed contact radius"), Betty->PrimedContactRadius, BettyDefaults->PrimedContactRadius * Scale);
				TestEqual(TEXT("Laid Betty explosion effect is scaled"), Betty->ExplosionFXScale, BettyDefaults->ExplosionFXScale * Scale);
				TestTrue(TEXT("Laid Betty keeps its knock distance"), FMath::IsNearlyEqual(Betty->ExplosionRadius * Betty->KnockDistanceScale,
					BettyDefaults->ExplosionRadius * BettyDefaults->KnockDistanceScale, 0.01f));
			}
	}
	Player->SetActorLocation(FVector(0, 1500, 100));
	Launcher->Tick(0.1f);
	TestTrue(TEXT("After deployment the carrier rotates toward the player"), Launcher->GetActorRotation().Yaw > 0);
	TestTrue(TEXT("After deployment a distant player still cannot bypass navigation"), Launcher->ConsumeMovementInputVector().IsNearlyZero());
	Launcher->SetActorRotation(FRotator::ZeroRotator);
	Player->SetActorLocation(FVector(1500, 0, 100));
	Launcher->SpiderCount = 3;
	Launcher->DeploySpiders();
	TestTrue(TEXT("Spider summoning is a separate animation phase"), Launcher->GetDeploymentPhase() == ETerMuleDeploymentPhase::SpiderWindup);
	TestEqual(TEXT("No spiders appear during the intervening recovery"), Launcher->LiveTraps.Num(), DefaultMines);
	Launcher->UpdateDeployment(Launcher->SpiderWindupTime + 0.01f);
	TestEqual(TEXT("An explicitly enabled spider wave contains the default mines and 3 spiders"), Launcher->LiveTraps.Num(), DefaultMines + 3);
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
	TestEqual(TEXT("A living wave prevents additional launches even through the BP function"), Launcher->LiveTraps.Num(), DefaultMines + 3);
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
	TEXT("Ter.Test.BreakMuleLeg"), TEXT("Break one front MULE leg's whole armor in PIE: FL/FR."),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
{
	if (!World || World->WorldType != EWorldType::PIE || Args.Num() != 1) return;
	const FString Parameters = Args[0].ToUpper();
	if (Parameters != TEXT("FL") && Parameters != TEXT("FR")) return;
	ATerMuleCarrier* Mule = nullptr;
	for (TActorIterator<ATerMuleCarrier> It(World); It; ++It)
		if (!It->IsDestroyed()) { Mule = *It; break; }
	if (!Mule || Mule->IsDowned()) return;
	Mule->BreakFrontLegForCheat(Parameters == TEXT("FL") ? 0 : 1);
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

static FAutoConsoleCommandWithWorld GMuleMineHitPIE(
	TEXT("Ter.Test.MuleMineHit"), TEXT("Apply one mine landing to every living, standing MULE in PIE (first: sparks, second: armor sheds and three spiders, third: both legs break)."),
	FConsoleCommandWithWorldDelegate::CreateLambda([](UWorld* World)
{
	if (!World || World->WorldType != EWorldType::PIE) return;
	for (TActorIterator<ATerMuleCarrier> It(World); It; ++It)
		if (!It->IsDestroyed() && !It->IsDowned()) It->ApplyMineLandingDamage();
}));

static FAutoConsoleCommandWithWorld GHitAirborneBettyPIE(
	TEXT("Ter.Test.BettyHit"), TEXT("Dispatch a real player combat hit to the nearest airborne or inverted Betty in PIE."),
	FConsoleCommandWithWorldDelegate::CreateLambda([](UWorld* World)
{
	if (!World || World->WorldType != EWorldType::PIE) return;
	APlayerController* PC = World->GetFirstPlayerController();
	ATerCharacter* Player = PC ? Cast<ATerCharacter>(PC->GetPawn()) : nullptr;
	if (!Player || !Player->GetAbilitySystemComponent()) return;
	ATerSilkTrapBouncingBetty* Target = nullptr;
	double Distance = FMath::Square(600.0);
	for (TActorIterator<ATerSilkTrapBouncingBetty> It(World); It; ++It)
	{
		if (It->GetTrapState() != ETerSilkTrapState::Airborne || It->IsDeployingFromCarrier()) continue;
		const double Candidate = FVector::DistSquared(Player->GetActorLocation(), It->IsPrimedForCarrier() ? It->GetPrimedLocation() : It->GetActorLocation());
		if (Candidate < Distance) { Distance = Candidate; Target = *It; }
	}
	if (!Target) return;
	FTerCombatHitDispatchParams Hit;
	Hit.SourceAbilitySystem = Player->GetAbilitySystemComponent(); Hit.SourceObject = Player;
	Hit.Target = Target; Hit.FixedDamage = 1; Hit.HitId = TEXT("TestBettyNormalHit");
	Hit.AttackSource = TerCombatGameplayTags::AttackSource_Player;
	Hit.AttackDirection = Player->GetActorForwardVector();
	Hit.HitResult.HitObjectHandle = FActorInstanceHandle(Target);
	Hit.HitResult.Component = Target->FindComponentByClass<UAIHurtboxComponent>();
	Hit.HitResult.Location = Hit.HitResult.ImpactPoint = Target->GetActorLocation();
	FTerCombatHitDispatcher::Dispatch(Hit);
}));

static FAutoConsoleCommandWithWorld GErrorBettyIntoWalkerPIE(
	TEXT("Ter.Test.ErrorBettyIntoWalker"), TEXT("PIE: stand a Sword Walker 4 m beyond the nearest overturned error Betty, push the Betty at it with a real player hit, and log the Walker's health 1.5 s later."),
	FConsoleCommandWithWorldDelegate::CreateLambda([](UWorld* World)
{
	if (!World || World->WorldType != EWorldType::PIE) return;
	APlayerController* PC = World->GetFirstPlayerController();
	ATerCharacter* Player = PC ? Cast<ATerCharacter>(PC->GetPawn()) : nullptr;
	UClass* WalkerClass = LoadClass<ACharacter>(nullptr, TEXT("/Game/Ter/Enemy/SwordWalker/Blueprint/BP_SwordWalker.BP_SwordWalker_C"));
	if (!Player || !WalkerClass) return;
	ATerSilkTrapBouncingBetty* Betty = nullptr;
	double Best = TNumericLimits<double>::Max();
	for (TActorIterator<ATerSilkTrapBouncingBetty> It(World); It; ++It)
		if (It->IsErrorBetty() && It->IsPrimedForCarrier() && !It->IsSliding())
			if (const double D = FVector::DistSquared(Player->GetActorLocation(), It->GetPrimedLocation()); D < Best) { Best = D; Betty = *It; }
	if (!Betty) { UE_LOG(LogTemp, Display, TEXT("ErrorBettyIntoWalker: no waiting error Betty")); return; }
	const FVector Body = Betty->GetPrimedLocation();
	FVector Direction = (Body - Player->GetActorLocation()).GetSafeNormal2D();
	if (Direction.IsNearlyZero()) Direction = FVector::ForwardVector;
	FActorSpawnParameters Params; Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AdjustIfPossibleButAlwaysSpawn;
	ACharacter* Walker = World->SpawnActor<ACharacter>(WalkerClass, Body + Direction * 400.0 + FVector(0, 0, 100), (-Direction).Rotation(), Params);
	UAbilitySystemComponent* WalkerASC = Walker ? UAbilitySystemGlobals::GetAbilitySystemComponentFromActor(Walker) : nullptr;
	if (!WalkerASC) return;
	if (AController* AI = Walker->GetController()) AI->UnPossess();  // stand still as a target
	const float Before = WalkerASC->GetNumericAttribute(UTerEnemyAttributeSet::GetHealthAttribute());
	FTerCombatHitDispatchParams Hit;
	Hit.SourceAbilitySystem = Player->GetAbilitySystemComponent(); Hit.SourceObject = Player;
	Hit.Target = Betty; Hit.FixedDamage = 1; Hit.HitId = TEXT("TestErrorBettyPush");
	Hit.AttackSource = TerCombatGameplayTags::AttackSource_Player;
	Hit.AttackDirection = Direction;
	Hit.HitResult.HitObjectHandle = FActorInstanceHandle(Betty);
	Hit.HitResult.Component = Betty->FindComponentByClass<UAIHurtboxComponent>();
	Hit.HitResult.Location = Hit.HitResult.ImpactPoint = Body;
	FTerCombatHitDispatcher::Dispatch(Hit);
	UE_LOG(LogTemp, Display, TEXT("ErrorBettyIntoWalker: pushed %s toward %s, health before %.1f"), *Betty->GetName(), *Walker->GetName(), Before);
	FTimerHandle Report;
	World->GetTimerManager().SetTimer(Report, FTimerDelegate::CreateLambda([WeakWalker = TWeakObjectPtr<ACharacter>(Walker), WeakBetty = TWeakObjectPtr<ATerSilkTrapBouncingBetty>(Betty), Before]()
	{
		const UAbilitySystemComponent* ASC = WeakWalker.IsValid() ? UAbilitySystemGlobals::GetAbilitySystemComponentFromActor(WeakWalker.Get()) : nullptr;
		const float After = ASC ? ASC->GetNumericAttribute(UTerEnemyAttributeSet::GetHealthAttribute()) : -1.0f;
		UE_LOG(LogTemp, Display, TEXT("ErrorBettyIntoWalker: health after %.1f (damage %.1f), betty exploded=%d"), After, Before - After,
			!WeakBetty.IsValid() || WeakBetty->GetTrapState() == ETerSilkTrapState::Dead);
	}), 1.5f, false);
}));

static FAutoConsoleCommandWithWorld GMuleSlamPIE(
	TEXT("Ter.Test.MuleSlam"), TEXT("Make every living, standing MULE in PIE start its jump slam at the player right away."),
	FConsoleCommandWithWorldDelegate::CreateLambda([](UWorld* World)
{
	if (!World || World->WorldType != EWorldType::PIE) return;
	const APlayerController* PlayerController = World->GetFirstPlayerController();
	APawn* Player = PlayerController ? PlayerController->GetPawn() : nullptr;
	for (TActorIterator<ATerMuleCarrier> It(World); It; ++It) It->SlamForCheat(Player);
}));

static FAutoConsoleCommandWithWorld GMuleStompPIE(
	TEXT("Ter.Test.MuleStomp"), TEXT("Make every living, standing MULE in PIE start its close front-leg stomp at the player right away."),
	FConsoleCommandWithWorldDelegate::CreateLambda([](UWorld* World)
{
	if (!World || World->WorldType != EWorldType::PIE) return;
	const APlayerController* PlayerController = World->GetFirstPlayerController();
	APawn* Player = PlayerController ? PlayerController->GetPawn() : nullptr;
	for (TActorIterator<ATerMuleCarrier> It(World); It; ++It) It->StompForCheat(Player);
}));

static FAutoConsoleCommandWithWorld GPlayerJumpAttackPIE(
	TEXT("Ter.Test.PlayerJumpAttack"), TEXT("Make the PIE player jump and swing the katana in the air (a real jump attack)."),
	FConsoleCommandWithWorldDelegate::CreateLambda([](UWorld* World)
{
	if (!World || World->WorldType != EWorldType::PIE) return;
	const APlayerController* PlayerController = World->GetFirstPlayerController();
	ATerCharacter* Player = PlayerController ? Cast<ATerCharacter>(PlayerController->GetPawn()) : nullptr;
	UTerPlayerAbilitySystemComponent* ASC = Player ? Player->GetTerAbilitySystemComponent() : nullptr;
	if (!ASC) return;
	ASC->AbilityInputTagPressed(TerPlayerTags::Input_Jump);
	ASC->AbilityInputTagReleased(TerPlayerTags::Input_Jump);
	FTimerHandle Swing;
	World->GetTimerManager().SetTimer(Swing, FTimerDelegate::CreateWeakLambda(ASC, [ASC]()
	{
		ASC->AbilityInputTagPressed(TerPlayerTags::Input_Katana);
		ASC->AbilityInputTagReleased(TerPlayerTags::Input_Katana);
	}), 0.3f, false);
}));

static FAutoConsoleCommandWithWorldAndArgs GPlayerGuardPIE(
	TEXT("Ter.Test.PlayerGuard"), TEXT("Hold/release the PIE player's real guard input (1/0)."),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
{
	if (!World || World->WorldType != EWorldType::PIE) return;
	const APlayerController* Controller = World->GetFirstPlayerController();
	ATerCharacter* Player = Controller ? Cast<ATerCharacter>(Controller->GetPawn()) : nullptr;
	UTerPlayerAbilitySystemComponent* ASC = Player ? Player->GetTerAbilitySystemComponent() : nullptr;
	if (!ASC) return;
	if (Args.IsEmpty() || Args[0] != TEXT("0")) ASC->AbilityInputTagPressed(TerPlayerTags::Input_Guard);
	else ASC->AbilityInputTagReleased(TerPlayerTags::Input_Guard);
}));

static FAutoConsoleCommandWithWorld GMuleShockwavePIE(
	TEXT("Ter.Test.MuleShockwave"), TEXT("Spawn only the MULE blast shockwave (no explosion) 9m in front of the PIE camera, to judge the distortion."),
	FConsoleCommandWithWorldDelegate::CreateLambda([](UWorld* World)
{
	if (!World || World->WorldType != EWorldType::PIE) return;
	const APlayerController* PlayerController = World->GetFirstPlayerController();
	if (!PlayerController || !PlayerController->PlayerCameraManager) return;
	for (TActorIterator<ATerMuleCarrier> It(World); It; ++It)
	{
		const FVector Camera = PlayerController->PlayerCameraManager->GetCameraLocation();
		const FVector Forward = PlayerController->PlayerCameraManager->GetCameraRotation().Vector();
		It->SpawnBlastShockwave(Camera + Forward * 900.0f, 0.35f);
		return;
	}
}));

static FAutoConsoleCommandWithWorld GPlayerInteractPIE(
	TEXT("Ter.Test.PlayerInteract"), TEXT("Press the PIE player's interact (F) input once."),
	FConsoleCommandWithWorldDelegate::CreateLambda([](UWorld* World)
{
	if (!World || World->WorldType != EWorldType::PIE) return;
	const APlayerController* PlayerController = World->GetFirstPlayerController();
	ATerCharacter* Player = PlayerController ? Cast<ATerCharacter>(PlayerController->GetPawn()) : nullptr;
	if (UTerPlayerAbilitySystemComponent* ASC = Player ? Player->GetTerAbilitySystemComponent() : nullptr)
	{
		ASC->AbilityInputTagPressed(TerPlayerTags::Input_Interact);
		ASC->AbilityInputTagReleased(TerPlayerTags::Input_Interact);
	}
}));

#endif
