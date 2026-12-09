#if WITH_DEV_AUTOMATION_TESTS

#include "Character/TerMuleCarrier.h"
#include "Animation/RigUnits/TerRigUnit_MuleGait.h"
#include "Animation/RigUnits/TerRigUnit_MuleBulldozer.h"
#include "Animation/RigUnits/TerRigUnit_MuleMechanism.h"
#include "Animation/RigUnits/TerRigUnit_MuleComboStomp.h"
#include "Animation/RigUnits/TerMuleSweep.h"
#include "Animation/RigUnits/TerMuleHeavyPlant.h"
#include "Character/TerMuleBodyBlockComponent.h"
#include "Private/TerMuleDiveCollider.h"
#include "Private/TerMuleNuxDrop.h"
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
#include "Components/PointLightComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "ControlRig.h"
#include "ControlRigComponent.h"
#include "Animation/AnimSequence.h"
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
#include "Player/Component/TerCharacterMovementComponent.h"
#include "Player/Data/TerCharacterMovementProfile.h"
#include "NiagaraComponent.h"
#include "NiagaraSystem.h"
#include "NiagaraEmitterHandle.h"
#include "NiagaraEmitter.h"
#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshActor.h"
#include "TimerManager.h"
#include "Misc/AutomationTest.h"
#include "Misc/ScopeExit.h"
#include "Misc/ScopedCVar.h"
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
	{
		// Melee spiders pass through the MULE, while its four current contacts remain soft path preferences.
		FActorSpawnParameters Spawn; Spawn.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		const FVector ProbeOrigin(10000, 10000, 0);
		ATerMuleCarrier* Probe = World->SpawnActor<ATerMuleCarrier>(MuleBP, ProbeOrigin + FVector(0, 0, 180), FRotator::ZeroRotator, Spawn);
		ATerSilkTrapSpider* Spider = World->SpawnActor<ATerSilkTrapSpider>(SpiderBP, ProbeOrigin + FVector(0, 0, 35), FRotator::ZeroRotator, Spawn);
		Probe->BodyBlock->SetBlocking(true);
		Spider->AddMuleToAvoid(Probe);
		Spider->AddMuleToAvoid(Probe);
		TestTrue(TEXT("Spider/MULE movement ignores are mutual and registration is unique"),
			Probe->GetCapsuleComponent()->GetMoveIgnoreActors().Contains(Spider)
			&& Spider->GetCapsuleComponent()->GetMoveIgnoreActors().Contains(Probe) && Spider->MulesToAvoid.Num() == 1);
		TestTrue(TEXT("MULE leg bodies allow spiders through and still block the player"),
			Probe->GetMesh()->GetCollisionResponseToChannel(ECC_Pawn) == ECR_Ignore
			&& Probe->GetMesh()->GetCollisionResponseToChannel(TerObjectType::Player) == ECR_Block);
		AStaticMeshActor* Floor = World->SpawnActor<AStaticMeshActor>(ProbeOrigin - FVector(0, 0, 5), FRotator::ZeroRotator, Spawn);
		Floor->GetStaticMeshComponent()->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube")));
		Floor->SetActorScale3D(FVector(8, 8, 0.1));
		Floor->GetStaticMeshComponent()->SetCollisionProfileName(TEXT("BlockAll"));
		FFindFloorResult FoundFloor;
		Probe->GetCharacterMovement()->FindFloor(Probe->GetActorLocation(), FoundFloor, false);
		TestTrue(TEXT("A spider under the MULE capsule is not treated as its floor"), FoundFloor.HitResult.GetActor() == Floor);
		Probe->ProceduralRig->SetControlRigAssetReference(FControlRigAssetStrongReference(Probe->ProceduralRigClass));
		Probe->ProceduralRig->Initialize();
		TArray<FVector, TInlineAllocator<4>> Contacts;
		Probe->GetSpiderAvoidanceContacts(Contacts);
		if (TestEqual(TEXT("Four current MULE contacts are available for spider path preferences"), Contacts.Num(), 4))
		{
			const FVector Foot = Contacts[0];
			Spider->SetActorLocation(Foot + FVector(-200, 0, Spider->GetCapsuleComponent()->GetScaledCapsuleHalfHeight()));
			const FVector Goal = Foot + FVector(200, 0, 0);
			const FVector Detour = Spider->GetMuleFootAvoidanceGoal(Goal, Goal);
			TestTrue(TEXT("An approach through a MULE foot gets an outside waypoint"),
				FMath::Abs(Detour.Y - Foot.Y) > 50 && FVector::Dist2D(Detour, Foot) > 100);
			TestTrue(TEXT("A target at the foot remains reachable rather than becoming a hard exclusion zone"),
				Spider->GetMuleFootAvoidanceGoal(Foot, Foot).Equals(Foot, 0.001));
			TestFalse(TEXT("An intermediate path goal on a foot still detours when the actual target is beyond it"),
				Spider->GetMuleFootAvoidanceGoal(Foot, Goal).Equals(Foot, 0.001));
		}
		Probe->Destroy();
		Spider->Destroy();
		Floor->Destroy();
	}
	TestEqual(TEXT("Default scatter count (3 error + 11 normal Bettys)"), Mule->MineCount, 14);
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
	TestTrue(TEXT("Spider volleys open every second with up to three spiders 0.2-0.4s apart"),
		Group->MaxAttackers == 3 && FMath::IsNearlyEqual(Group->VolleyInterval, 1.0f)
		&& FMath::IsNearlyEqual(Group->JoinDelayMin, 0.2f) && FMath::IsNearlyEqual(Group->JoinDelayMax, 0.4f));
	{
		// Volley: one spider opens it, then every 0.2-0.4s the spider farthest from those already in the volley (with the
		// target in range) joins, up to three. The next volley opens one second after this one started, even mid-attack.
		const FVector TargetAt(0, -40000, 200);
		FActorSpawnParameters Always;
		Always.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		APawn* Target = World->SpawnActor<ACharacter>(ACharacter::StaticClass(), TargetAt, FRotator::ZeroRotator, Always);
		TestTrue(TEXT("The volley target stands where it was placed"), Target && Target->GetActorLocation().Equals(TargetAt, 1.0));
		ATerSilkTrapSpider* Near = World->SpawnActor<ATerSilkTrapSpider>(SpiderBP, TargetAt + FVector(60, 120, 0), FRotator::ZeroRotator, Always);
		ATerSilkTrapSpider* Fourth = World->SpawnActor<ATerSilkTrapSpider>(SpiderBP, TargetAt + FVector(0, -150, 0), FRotator::ZeroRotator, Always);
		Source->SetActorLocation(TargetAt + FVector(150, 0, 0));
		Other->SetActorLocation(TargetAt + FVector(-150, 0, 0));
		Near->SetAttackGroup(Group);
		Fourth->SetAttackGroup(Group);
		// Only the clock advances here; the spiders must not take turns on their own while the world ticks.
		for (ATerSilkTrapSpider* Spider : {Source, Other, Near, Fourth}) Spider->SetActorTickEnabled(false);
		Group->SetTarget(Target);
		auto Advance = [&](const int32 Steps) { for (int32 Step = 0; Step < Steps; ++Step) World->Tick(LEVELTICK_All, 0.15f); };
		auto GapInRange = [&]()
		{
			const double Gap = Group->NextJoinTime - World->GetTimeSeconds();
			return Gap >= 0.2 - 1e-3 && Gap <= 0.4 + 1e-3;
		};
		TestTrue(TEXT("All four spiders can attack the target"), Source->CanJoinGroupAttack(Target) && Other->CanJoinGroupAttack(Target)
			&& Near->CanJoinGroupAttack(Target) && Fourth->CanJoinGroupAttack(Target));
		TestTrue(TEXT("The first robot opens a volley"), Group->TryBeginAttack(Source) && GapInRange());
		TestFalse(TEXT("The next robot waits for the short gap"), Group->TryBeginAttack(Other));
		Advance(3);
		TestFalse(TEXT("A closer robot does not take the second turn"), Group->TryBeginAttack(Near) || Group->TryBeginAttack(Fourth));
		TestTrue(TEXT("The robot on the far side takes the second turn"), Group->TryBeginAttack(Other) && GapInRange());
		Advance(3);
		TestFalse(TEXT("The third turn does not go to a robot close to the others"), Group->TryBeginAttack(Near));
		TestTrue(TEXT("The robot farthest from both takes the third turn"), Group->TryBeginAttack(Fourth));
		TestFalse(TEXT("At most three robots attack in one volley"), Group->TryBeginAttack(Near));
		Advance(1);
		TestTrue(TEXT("One second after the volley opened the next one opens, even while the last volley still attacks"),
			Group->TryBeginAttack(Near));
		Group->FinishAttack(Near);
		{
			// Surround: the group spreads its spiders evenly around the target, keeping the order they stand in
			// (Fourth at -90, Source at 0, Near at ~63, Other at 180 degrees -> -90, 0, 90, 180).
			const float FourthAngle = FMath::RadiansToDegrees(Group->GetSurroundAngle(Fourth));
			const float SourceAngle = FMath::RadiansToDegrees(Group->GetSurroundAngle(Source));
			const float NearAngle = FMath::RadiansToDegrees(Group->GetSurroundAngle(Near));
			const float OtherAngle = FMath::RadiansToDegrees(Group->GetSurroundAngle(Other));
			TestTrue(FString::Printf(TEXT("Spiders split the circle around the target in order (%.0f, %.0f, %.0f, %.0f)"), FourthAngle, SourceAngle, NearAngle, OtherAngle),
				FMath::Abs(FMath::FindDeltaAngleDegrees(FourthAngle, -90.0f)) < 1.0f && FMath::Abs(FMath::FindDeltaAngleDegrees(SourceAngle, 0.0f)) < 1.0f
				&& FMath::Abs(FMath::FindDeltaAngleDegrees(NearAngle, 90.0f)) < 1.0f && FMath::Abs(FMath::FindDeltaAngleDegrees(OtherAngle, 180.0f)) < 1.0f);
			// A far-side slot is reached by circling round, not by cutting through the target.
			const FVector Far = ATerSilkTrapSpider::ComputeSurroundGoal(FVector(500, 0, 0), FVector::ZeroVector, UE_PI, 170.0f, 60.0f);
			const FVector Close = ATerSilkTrapSpider::ComputeSurroundGoal(FVector(100, 0, 0), FVector::ZeroVector, UE_PI, 170.0f, 60.0f);
			TestTrue(FString::Printf(TEXT("A far spider swings at most 60 degrees toward its slot and closes in (%s)"), *Far.ToString()),
				FMath::IsNearlyEqual(FMath::RadiansToDegrees(FMath::Atan2(Far.Y, Far.X)), 60.0, 0.5) && FMath::IsNearlyEqual(Far.Size2D(), 425.0, 0.5));
			TestTrue(FString::Printf(TEXT("A spider inside the ring moves out to the surround radius (%s)"), *Close.ToString()),
				FMath::IsNearlyEqual(FMath::RadiansToDegrees(FMath::Atan2(Close.Y, Close.X)), 60.0, 0.5) && FMath::IsNearlyEqual(Close.Size2D(), 170.0, 0.5));
			// Without a navmesh (this test world) a spider out of range still comes straight at the target.
			Near->SetActorLocation(TargetAt + FVector(800, 0, 0));
			Near->ConsumeMovementInputVector();
			Near->TickTrap(0.1f, nullptr);
			const FVector Input = Near->GetPendingMovementInputVector().GetSafeNormal2D();
			TestTrue(FString::Printf(TEXT("Without a navmesh the spider falls back to approaching directly (%s)"), *Input.ToString()),
				(Input | FVector(-1, 0, 0)) > 0.7);
			Near->ConsumeMovementInputVector();
		}
		Near->Destroy();
		Fourth->Destroy();
		Target->Destroy();
		Group->SetTarget(nullptr);
		Source->SetActorTickEnabled(true);
		Other->SetActorTickEnabled(true);
	}

	// Jump slam: holds still while crouching, arcs above the start-end line, lands in front of the target, then recovers.
	const FVector SlamFrom = Mule->GetActorLocation();
	const FRotator SlamFromRotation = Mule->GetActorRotation();
	ACameraActor* SlamDummy = World->SpawnActor<ACameraActor>(SlamFrom + Mule->GetActorForwardVector() * 900.0, FRotator::ZeroRotator);
	const ATerMuleCarrier* JumpDefaults = MuleBP->GetDefaultObject<ATerMuleCarrier>();
	if (TestNotNull(TEXT("The playable MULE has its Blender jump clip"), Mule->JumpAttackAnimation.Get()))
	{
		Mule->BeginSlam(SlamDummy);
		Mule->UpdateSlam(Mule->SlamCrouchTime + Mule->SlamAirTime * (26.0f / 51.0f));
		TestTrue(TEXT("The clip reaches frame 61 with a single capsule lift at its apex"),
			Mule->SlamPhase == ETerMuleSlamPhase::Air && Mule->bShowingJumpPose
			&& FMath::IsNearlyEqual(Mule->GetMesh()->GetPosition(), 61.0f / 60.0f, 0.001f)
			&& FMath::IsNearlyEqual(Mule->GetActorLocation().Z - SlamFrom.Z, Mule->SlamApexHeight, 2.0));
		Mule->UpdateSlam(Mule->SlamAirTime - Mule->SlamElapsed + 0.0001f);
		TestTrue(TEXT("Authored ground contact starts gameplay recovery at frame 86"),
			Mule->SlamPhase == ETerMuleSlamPhase::Recover
			&& FMath::IsNearlyEqual(Mule->GetMesh()->GetPosition(), 86.0f / 60.0f, 0.001f));
		const FVector Front = Mule->GetActorForwardVector();
		const FVector Right = Mule->GetActorRightVector();
		FVector FeetAtContact[4];
		TestTrue(TEXT("At touchdown the two baked forefeet bracket the takeoff target"),
			Mule->GetLandingFootprint(FeetAtContact)
			&& FVector::Dist2D(0.5 * (FeetAtContact[0] + FeetAtContact[1]), SlamDummy->GetActorLocation()) < 1.0
			&& FVector::DotProduct(SlamDummy->GetActorLocation() - Mule->GetActorLocation(), Front) > 400.0);
		for (double Side : {-153.0, 0.0, 215.0})
			TestTrue(TEXT("The landing reaches past both extended forefeet and between them"),
				Mule->IsInJumpImpactReach(Mule->SlamEnd + 480.0 * Front + Side * Right));
		TestFalse(TEXT("The front extension does not add reach behind the chassis"),
			Mule->IsInJumpImpactReach(Mule->SlamEnd - (Mule->SlamRadius + 1.0) * Front));
		TestFalse(TEXT("Targets above the landing still clear the shock"),
			Mule->IsInJumpImpactReach(Mule->SlamEnd + 440.0 * Front + 251.0 * FVector::UpVector));
		Mule->UpdateSlam(Mule->SlamRecoverTime);
		TestTrue(TEXT("The walking rig resumes after the authored jump"),
			!Mule->bShowingJumpPose && Mule->ProceduralRig->IsComponentTickEnabled());
		Mule->SetActorLocationAndRotation(SlamFrom, SlamFromRotation);
	}
	// Exercise the procedural jump on a carrier without an authored clip.
	const ATerMuleCarrier* Native = GetDefault<ATerMuleCarrier>();
	Mule->JumpAttackAnimation = nullptr;
	Mule->SlamCrouchTime = Native->SlamCrouchTime;
	Mule->SlamAirTime = Native->SlamAirTime;
	Mule->SlamRecoverTime = Native->SlamRecoverTime;
	Mule->BeginSlam(SlamDummy);
	Mule->UpdateSlam(Mule->SlamCrouchTime * 0.5f);
	TestTrue(TEXT("The slam crouches in place first"), Mule->SlamPhase == ETerMuleSlamPhase::Crouch && Mule->GetActorLocation().Equals(SlamFrom));
	const auto AdvanceHull = [&](float Seconds)
	{
		Mule->UpdateSlam(Seconds);
		Mule->UpdateBodyPresentation(0.0f);
		return Mule->GetActorLocation().Z + Mule->BodyPresentation.GetTranslation().Z;
	};
	constexpr float GroundPushTime = 0.16f;
	const double BeforeCompression = AdvanceHull(Mule->SlamCrouchTime * 0.5f - GroundPushTime - 0.05f);
	const double LoadedHull = AdvanceHull(0.05f);
	TestTrue(TEXT("Compression continues into the four-leg push 0.16 seconds before release"),
		BeforeCompression > LoadedHull + 0.5 &&
		FMath::IsNearlyEqual(LoadedHull - SlamFrom.Z, -1.40 * Mule->SlamCrouchDrop, 0.2));
	const double FirstPush = AdvanceHull(0.05f);
	TestTrue(TEXT("The chassis gains at least sixty-five centimeters in the first fifty milliseconds of the push"), FirstPush - LoadedHull > 65.0);
	const double BeforeRelease = AdvanceHull(GroundPushTime - 0.05f - 0.001f);
	const FVector AimAt = SlamDummy->GetActorLocation();
	const FVector RestMidpoint = 0.5 * (Ter::MuleRig::GetToeTipRest(0) + Ter::MuleRig::GetToeTipRest(1));
	const double StandOff = FVector::DotProduct(Mule->GetMesh()->GetComponentTransform().TransformPosition(RestMidpoint) - SlamFrom,
		SlamFromRotation.Vector());
	const auto SamplePush = [&](double TravelCm)
	{
		SlamDummy->SetActorLocation(SlamFrom + SlamFromRotation.Vector() * (StandOff + TravelCm));
		AdvanceHull(0.0f);
		const FTransform& Pose = Mule->BodyPresentation;
		return FVector2D(Pose.GetTranslation().Y, FMath::Asin(Pose.GetRotation().GetAxisY().Z));
	};
	const FVector2D Vertical = SamplePush(0.0);
	const FVector2D Midrange = SamplePush(650.0);
	const FVector2D FullRange = SamplePush(1300.0);
	TestTrue(TEXT("A 13 m jump uses the full planted push and a 6.5 m jump uses half"),
		Mule->SlamMaxDistance == 1300.0f && Vertical.IsNearlyZero() && Midrange.Equals(0.5 * FullRange, 0.01)
		&& FMath::IsNearlyEqual(FullRange.X, 78.0, 1.0) && FMath::IsNearlyEqual(FullRange.Y, FMath::DegreesToRadians(-8.0), 0.001)
		&& SamplePush(1600.0).Equals(FullRange, 0.01));
	SlamDummy->SetActorLocation(AimAt);
	AdvanceHull(0.0f);
	const auto HullForward = [&]
	{
		return FVector::DotProduct(Mule->GetActorLocation() - SlamFrom, SlamFromRotation.Vector())
			+ Mule->BodyPresentation.GetTranslation().Y;
	};
	const double ForwardBefore = HullForward();
	const double Released = AdvanceHull(0.001f);
	const double ForwardRelease = HullForward();
	const double AfterRelease = AdvanceHull(0.001f);
	const double Travel = FVector::Dist2D(SlamFrom, Mule->SlamEnd);
	const auto CheckAirTravel = [&]()
	{
		const double Alpha = Mule->SlamElapsed / Mule->SlamAirTime;
		TestTrue(TEXT("Both the capsule and the visible hull cover equal horizontal distances in equal flight times"),
			FMath::IsNearlyEqual(FVector::Dist2D(SlamFrom, Mule->GetActorLocation()), Travel * Alpha, 0.01)
			&& FMath::IsNearlyEqual(HullForward(), FMath::Lerp(ForwardRelease, Travel, Alpha), 0.01));
	};
	CheckAirTravel();
	TestTrue(TEXT("The push carries the hull forward through toe-off without a pause"),
		ForwardRelease > ForwardBefore + 0.05 && FMath::IsNearlyEqual(ForwardRelease - ForwardBefore, HullForward() - ForwardRelease, 0.025));
	TestTrue(TEXT("The planted drive carries its upward velocity through toe-off"),
		FMath::IsNearlyEqual(AfterRelease - Released, 0.001 * Mule->SlamTakeoffSpeed, 0.02)
		&& FMath::IsNearlyEqual(Released - BeforeRelease, AfterRelease - Released, 0.03));
	constexpr float AirborneRemainder = 1.0f / 60.0f;
	Mule->UpdateSlam(AirborneRemainder - 0.001f);
	TestTrue(TEXT("The crouch keeps the airborne remainder of the release frame"),
		Mule->SlamPhase == ETerMuleSlamPhase::Air
		&& FMath::IsNearlyEqual(Mule->SlamElapsed, AirborneRemainder, UE_KINDA_SMALL_NUMBER));
	TestTrue(TEXT("The hull rises before the feet spread"),
		Mule->GetActorLocation().Z > SlamFrom.Z && Mule->RigLeapTuck == 0.0);
	const float PlantedStanceEnd = 0.42f * Mule->SlamAirApexAlpha * Mule->SlamAirTime;
	AdvanceHull(PlantedStanceEnd - Mule->SlamElapsed);
	TestTrue(TEXT("The released feet keep their launch stance through early ascent"), Mule->RigLeapTuck == 0.0);
	AdvanceHull(AirborneRemainder + Mule->SlamAirTime * 0.23f - Mule->SlamElapsed);
	CheckAirTravel();
	TestTrue(TEXT("The feet are only beginning to gather while the hull is still rising quickly"),
		Mule->SlamRiseFraction > 0.65f && Mule->SlamRiseFraction < 0.90f && Mule->RigLeapTuck > 0.05 && Mule->RigLeapTuck < 0.28);
	constexpr float FlightSampleTime = 0.025f;
	double LastHull = AdvanceHull(0.0f);
	double LastRise = AdvanceHull(FlightSampleTime) - LastHull;
	LastHull += LastRise;
	double PeakHull = LastHull;
	for (int32 Sample = 0; Sample < 9; ++Sample)
	{
		const double PreviousSpread = Mule->RigLeapTuck;
		const double Hull = AdvanceHull(FlightSampleTime);
		PeakHull = FMath::Max(PeakHull, Hull);
		CheckAirTravel();
		TestTrue(TEXT("The legs gather progressively as the body approaches the crest"),
			Mule->RigLeapTuck >= PreviousSpread && Mule->RigLeapTuck - PreviousSpread < 0.20);
		const double Rise = Hull - LastHull;
		TestTrue(TEXT("Upward velocity decreases continuously through the crest and into the fall"), Rise < LastRise);
		LastHull = Hull;
		LastRise = Rise;
	}
	TestTrue(TEXT("The legs finish gathering at the crest"), Mule->RigLeapTuck > 0.999);
	TestTrue(TEXT("Moving the last part of the extension into the air preserves total crest height"),
		FMath::IsNearlyEqual(PeakHull - SlamFrom.Z, Mule->SlamApexHeight + FRigUnit_MuleGait::JumpCrestBodyLift, 1.0));
	const auto SpreadBeforeImpact = [&](float SecondsLeft)
	{
		AdvanceHull(Mule->SlamAirTime - SecondsLeft - Mule->SlamElapsed);
		CheckAirTravel();
		return Mule->RigLeapTuck;
	};
	const double FullSpread = SpreadBeforeImpact(0.30f);
	const double EarlyStroke = SpreadBeforeImpact(0.08f);
	const double LateStroke = SpreadBeforeImpact(0.04f);
	const double AtGround = SpreadBeforeImpact(0.001f);
	TestTrue(TEXT("The legs stay open on descent then drive faster into touchdown"),
		FullSpread > 0.999 && EarlyStroke > LateStroke && LateStroke > 0.20 && AtGround < 0.025
		&& (LateStroke - AtGround) > (EarlyStroke - LateStroke));
	Mule->UpdateSlam(Mule->SlamAirTime);
	TestTrue(TEXT("The slam lands closer to the target with the feet back on the ground"),
		Mule->SlamPhase == ETerMuleSlamPhase::Recover && Mule->GetActorLocation().Equals(Mule->SlamEnd)
		&& FVector::Dist2D(Mule->SlamEnd, SlamDummy->GetActorLocation()) < FVector::Dist2D(SlamFrom, SlamDummy->GetActorLocation())
		&& Mule->RigLeapTuck < 0.0);
	const float LandedYaw = Mule->GetActorRotation().Yaw;
	TestTrue(TEXT("Landing opens the slow settle-turn window"), Mule->SlamSettleEndTime > World->GetTimeSeconds() + Mule->SlamRecoverTime);
	Mule->UpdateSlam(Mule->SlamRecoverTime);
	TestTrue(TEXT("Jump recovery ends with a one-second idle before either attack range is eligible"),
		Mule->SlamPhase == ETerMuleSlamPhase::None && FMath::IsNearlyEqual(Mule->AttackIdleUntil - World->GetTimeSeconds(), 1.0)
		&& Mule->NextSlamTime == Mule->AttackIdleUntil && Mule->NextStompTime == Mule->AttackIdleUntil);
	TestTrue(TEXT("The body keeps its jump heading while recovering"), FMath::IsNearlyEqual(Mule->GetActorRotation().Yaw, LandedYaw, 0.01f));
	SlamDummy->Destroy();
	Mule->JumpAttackAnimation = JumpDefaults->JumpAttackAnimation;
	Mule->SlamCrouchTime = JumpDefaults->SlamCrouchTime;
	Mule->SlamAirTime = JumpDefaults->SlamAirTime;
	Mule->SlamRecoverTime = JumpDefaults->SlamRecoverTime;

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

	// Check equal time windows at takeoff, the crest and impact on the authored height curve.
	const FRichCurve* HeightCurve = GetDefault<ATerMuleCarrier>()->SlamHeightCurve.GetRichCurveConst();
	TestTrue(TEXT("The height curve starts and ends on the ground and peaks at 1"),
		FMath::IsNearlyZero(HeightCurve->Eval(0.0f), 0.001f) && FMath::IsNearlyZero(HeightCurve->Eval(1.0f), 0.001f)
		&& FMath::IsNearlyEqual(HeightCurve->Eval(0.5f), 1.0f, 0.001f));
	TestTrue(TEXT("The hull covers over 42 percent of its rise and fall in the outer tenth of the curve"),
		HeightCurve->Eval(0.10f) > 0.42f && HeightCurve->Eval(0.90f) > 0.42f);
	for (const float Alpha : {0.40f, 0.60f})
		TestTrue(TEXT("The crest stays within two percent of peak height without a flat hold"),
			HeightCurve->Eval(Alpha) > 0.98f && HeightCurve->Eval(Alpha) < 1.0f);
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
		FVector HeavyFeet[2];
		Mule->GetStompFootprint(HeavyFeet, true);
		for (int32 Side = 0; Side < 2; ++Side)
		{
			const FVector NewOuterEdge = HeavyFeet[Side] + Forward * (Mule->StompRadius - 1.0);
			TestTrue(TEXT("The heavy plant reaches beyond the legacy strike on each side"),
				(HeavyFeet[Side] - StompFeet[Side]).Equals(Forward * 25.0, 0.1)
				&& Mule->IsInStompReach(NewOuterEdge, true) && !Mule->IsInStompReach(NewOuterEdge));
		}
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
		// Inside the MULE's 100cm collision capsule: unreachable in play, so the body extension stops short of it.
		TestFalse(TEXT("A target right under the chest is out of the front feet's reach"), Mule->IsInStompReach(Ahead(50.0)));
		TestTrue(TEXT("A target hugging the chest is hit"), Mule->IsInStompReach(Ahead(Mule->GetCapsuleComponent()->GetScaledCapsuleRadius() + 50.0)));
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
		const float BraceTime = FMath::Min(Mule->StompRaiseTime * 0.16f, Mule->AttackWarningDelay * 0.5f);
		Mule->UpdateSlam(BraceTime);
		Mule->UpdateBodyPresentation(0.0f);
		TestTrue(TEXT("The chassis loads the rear legs before either front foot lifts or moves inward"),
			Mule->RigFrontLift == 0.0 && Mule->RigStompClosure > 0.0 && Mule->RigStompClosure <= UE_KINDA_SMALL_NUMBER
			&& Mule->BodyPresentation.GetLocation().Y < 0.0 && Mule->BodyPresentation.GetLocation().Z < 0.0);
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
		Mule->UpdateSlam(Mule->AttackWarningDelay + 0.01f - BraceTime);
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
		Mule->UpdateBodyPresentation(0.0f);
		const double ContactHeight = Mule->BodyPresentation.GetLocation().Z;
		Mule->UpdateSlam(Mule->StompRecoverTime * 0.14f);
		Mule->UpdateBodyPresentation(0.0f);
		const double LoadedHeight = Mule->BodyPresentation.GetLocation().Z;
		TestTrue(TEXT("The chassis compresses after the feet contact the ground"),
			LoadedHeight < ContactHeight - 10.0 && Mule->RigFrontLift == 0.0 && Mule->RigStompClosure == 1.0);
		Mule->UpdateSlam(Mule->StompRecoverTime * 0.24f);
		Mule->UpdateBodyPresentation(0.0f);
		TestTrue(TEXT("The chassis rebounds while the front feet still hold the impact footprint"),
			Mule->BodyPresentation.GetLocation().Z > LoadedHeight + 10.0 && Mule->RigFrontLift == 0.0 && Mule->RigStompClosure == 1.0);
		Mule->UpdateSlam(Mule->StompRecoverTime);
		TestTrue(TEXT("The stomp ends and waits for its cooldown"),
			Mule->SlamPhase == ETerMuleSlamPhase::None && Mule->RigStompClosure == 0.0 && Mule->NextStompTime > World->GetTimeSeconds());
		TestTrue(TEXT("The stationary stomp finishes at its starting position"), Mule->GetActorLocation().Equals(Origin, 0.01));
		TestFalse(TEXT("A stomp without a guarded contact queues no follow-up"), Mule->bStompFollowUpPending);
		Mule->BeginStomp(StompDummy);
		Mule->UpdateSlam(Mule->StompRaiseTime);
		Mule->UpdateSlam(Mule->StompStrikeTime);
		Mule->bStompFollowUpPending = true;
		Mule->NextSlamTime = World->GetTimeSeconds() + 1000.0;
		Mule->UpdateSlam(Mule->StompRecoverTime);
		Mule->Tick(0.01f);
		TestTrue(TEXT("A guarded stomp holds its queued jump through the idle second"),
			Mule->SlamPhase == ETerMuleSlamPhase::None && Mule->bStompFollowUpPending
			&& FMath::IsNearlyEqual(Mule->AttackIdleUntil - World->GetTimeSeconds(), 1.0));
		Mule->AttackIdleUntil = World->GetTimeSeconds();
		Mule->NextSlamTime = World->GetTimeSeconds() + 1000.0;
		Mule->Tick(0.01f);
		TestTrue(TEXT("After the idle the guarded stomp still chains into its close-range jump"),
			Mule->SlamPhase == ETerMuleSlamPhase::Crouch && Mule->SlamTarget.Get() == StompDummy && !Mule->bStompFollowUpPending);
		Mule->bStompFollowUpPending = true;
		Mule->CancelSlam();
		TestFalse(TEXT("An interrupted attack clears its pending jump follow-up"), Mule->bStompFollowUpPending);
		// The independent bulldozer owns its poses, timing, footprint and two hit identities.
		const FVector SavedLocation = Mule->GetActorLocation();
		Mule->SetActorLocation(FVector(20000, 20000, 180));
		Mule->GetBulldozerFootprint(StompFeet);
		const FVector BarCenter = (StompFeet[0] + StompFeet[1]) * 0.5;
		const FVector Facing = Mule->GetActorForwardVector();
		TestTrue(TEXT("The slam catches a target beyond the front of the grounded arms"),
			Mule->IsInBulldozerReach(BarCenter + Facing * (Mule->BulldozerRadius + 50.0)));
		TestFalse(TEXT("The slam shock stops past its forward edge"),
			Mule->IsInBulldozerReach(BarCenter + Facing * (Mule->BulldozerRadius + 70.0)));
		TestFalse(TEXT("The slam shock does not extend behind the bar"),
			Mule->IsInBulldozerReach(BarCenter - Facing * (Mule->BulldozerRadius + 20.0)));
		TestFalse(TEXT("The slam shock does not widen the outer side of the bar"),
			Mule->IsInBulldozerReach(StompFeet[1] + (StompFeet[1] - StompFeet[0]).GetSafeNormal2D() * (Mule->BulldozerRadius + 20.0)));
		StompDummy->SetActorLocation((StompFeet[0] + StompFeet[1]) * 0.5 + FVector(0, 0, 90));
		Mule->BeginBulldozer(StompDummy);
		TestTrue(TEXT("Bulldozer begins with a planted loading pose"), Mule->SlamPhase == ETerMuleSlamPhase::BulldozerWindup && Mule->RigBulldozerPose.X == 0.0 && Mule->RigBulldozerPose.Y == 0.0);
		const auto SlamHit = Mule->MakeBulldozerHit(StompDummy, StompFeet[0], false);
		const auto DashHit = Mule->MakeBulldozerHit(StompDummy, StompFeet[0], true);
		TestTrue(TEXT("Both bulldozer hits request the strongest fall-down stage with independent hit identities"),
			SlamHit.ReactionStage == TerCombatGameplayTags::Reaction_Falldown_GuardKnockback
			&& DashHit.ReactionStage == SlamHit.ReactionStage && DashHit.HitId != SlamHit.HitId
			&& SlamHit.AttackType == ETerAttackType::Strong && DashHit.AttackType == ETerAttackType::Strong
			&& SlamHit.FixedDamage == Mule->BulldozerDamage && DashHit.FixedDamage == Mule->BulldozerDamage);
		Mule->UpdateSlam(Mule->BulldozerWindupTime);
		TestTrue(TEXT("Loading transitions directly into the rebound"), Mule->SlamPhase == ETerMuleSlamPhase::BulldozerPush);
		const double RiseTime = Mule->BulldozerPushTime;
		const double FallTime = Mule->BulldozerGatherTime + Mule->BulldozerStrikeTime;
		const auto PlaybackPose = [RiseTime, FallTime](double Seconds)
		{
			using namespace Ter::MuleRig;
			return GetBulldozerReboundPose(GetBulldozerPlaybackProgress(Seconds, RiseTime, FallTime), 0.0, RiseTime);
		};
		const auto ChassisHeight = [&](double Seconds)
		{
			return Ter::MuleRig::GetBulldozerBodyPose(PlaybackPose(Seconds)).GetLocation().Z;
		};
		TestTrue(TEXT("The default rise and fall take equal time"), FMath::IsNearlyEqual(RiseTime, FallTime, 1.e-6));
		const double Top = ChassisHeight(RiseTime);
		const double Stroke = Top - ChassisHeight(RiseTime + FallTime);
		for (double Time : {0.25, 0.5, 0.75, 0.9})
		{
			const double Down = (Top - ChassisHeight(RiseTime + FallTime * Time)) / Stroke;
			TestTrue(TEXT("The chassis accelerates through contact on the gameplay clock"), FMath::IsNearlyEqual(Down, Time * Time, 1.e-5));
		}
		const double RigFrame = 1.0 / 60.0;
		const double GatherStart = RiseTime - 6.0 * RigFrame;
		const double LockTime = RiseTime + 0.5 * FallTime;
		TestTrue(TEXT("The cross starts six frames before the crest and reaches full closure at the original time"),
			PlaybackPose(GatherStart).X <= UE_SMALL_NUMBER && PlaybackPose(GatherStart + RigFrame).X > UE_SMALL_NUMBER
			&& PlaybackPose(LockTime - RigFrame).X < 1.0 && FMath::IsNearlyEqual(PlaybackPose(LockTime).X, 1.0, 1.e-6));
		Mule->UpdateSlam(Mule->BulldozerPushTime * 0.25f);
		TestTrue(TEXT("The front feet brace while the chest starts rising"), Mule->RigBulldozerPose.Y == 0.0
			&& Mule->RigBulldozerPose.Z < -2.0);
		Mule->UpdateSlam(Mule->BulldozerPushTime * 0.75f);
		TestTrue(TEXT("The arms are gathering as the chassis reaches its original transition to descent"),
			FMath::IsNearlyEqual(Mule->RigBulldozerPose.X, PlaybackPose(RiseTime).X, 1.e-5)
			&& Mule->RigBulldozerPose.X > 0.0 && Mule->RigBulldozerPose.X < 1.0
			&& Mule->SlamPhase == ETerMuleSlamPhase::BulldozerGather && Mule->SlamElapsed > 0.0f);
		Mule->UpdateSlam(Mule->BulldozerGatherTime);
		TestTrue(TEXT("The slam perimeter opens during descent"), Mule->DiveCollider->IsQueryCollisionEnabled());
		Mule->UpdateSlam(Mule->BulldozerStrikeTime + 0.001f);
		TestTrue(TEXT("The bulldozer holds its closed feet down after the first impact instead of recovering or jumping"),
			Mule->SlamPhase == ETerMuleSlamPhase::BulldozerHold && Mule->RigBulldozerPose.X == 1.0 && Mule->RigStompClosure == 0.0
			&& Mule->RigFrontLift == 0.0 && Mule->RigLeapTuck < 0.0 && !Mule->bStompFollowUpPending);
		const FVector PullbackOrigin = Mule->GetActorLocation();
		Mule->UpdateSlam(26.0f / 60.0f);
		TestTrue(TEXT("At the old dash frame the chassis is still loading over stationary contacts"),
			Mule->SlamPhase == ETerMuleSlamPhase::BulldozerHold && Mule->RigBulldozerPose.Y < 0.0
			&& Mule->GetActorLocation().Equals(PullbackOrigin) && !Mule->bBulldozerDashHit);
		Mule->UpdateSlam(Mule->BulldozerHoldTime - Mule->SlamElapsed);
		TestTrue(TEXT("The grounded arms keep their blocking surface as the dash begins"), Mule->DiveCollider->IsQueryCollisionEnabled());
		const FVector DashFrom = Mule->GetActorLocation();
		const FRotator DashFacing = Mule->GetActorRotation();
		Mule->GetBulldozerFootprint(StompFeet);
		StompDummy->SetActorLocation((StompFeet[0] + StompFeet[1]) * 0.5 + FVector(0, 0, 90));
		for (int32 Frame = 1; Frame <= 5; ++Frame)
		{
			Mule->UpdateSlam(1.0f / 60.0f);
			TestFalse(TEXT("A target touching the bar takes no dash hit during the first five moving frames"), Mule->bBulldozerDashHit);
		}
		Mule->UpdateSlam(1.0f / 60.0f);
		TestTrue(TEXT("The nearby target takes the dash hit on frame six, after the arms advance"),
			Mule->bBulldozerDashHit && FVector::Dist2D(DashFrom, Mule->GetActorLocation()) >= 48.75);
		Mule->UpdateSlam(Mule->BulldozerDashTime - Mule->SlamElapsed);
		TestFalse(TEXT("The bar releases its perimeter when recovery begins"), Mule->DiveCollider->IsQueryCollisionEnabled());
		TestTrue(TEXT("The one-shot dash keeps its facing, travels the requested distance and finishes in recovery"),
			Mule->GetActorRotation().Equals(DashFacing, 0.01)
			&& FMath::IsNearlyEqual(FVector::Dist2D(DashFrom, Mule->GetActorLocation()), static_cast<double>(Mule->BulldozerDashDistance), 1.0)
			&& Mule->SlamPhase == ETerMuleSlamPhase::BulldozerRecover && Mule->RigBulldozerPose.X == 1.0 && Mule->RigStompClosure == 0.0);
		Mule->UpdateSlam(Mule->BulldozerRecoverTime);
		TestTrue(TEXT("Bulldozer recovery returns to ordinary locomotion"),
			Mule->SlamPhase == ETerMuleSlamPhase::None && Mule->RigBulldozerPose.X == 0.0 && Mule->RigStompClosure == 0.0);
		Mule->BeginBulldozer(StompDummy);
		Mule->UpdateSlam(Mule->BulldozerWindupTime);
		Mule->UpdateSlam(Mule->BulldozerPushTime);
		Mule->UpdateSlam(Mule->BulldozerGatherTime);
		Mule->UpdateSlam(Mule->BulldozerStrikeTime);
		Mule->CancelSlam();
		TestTrue(TEXT("Interrupting the bulldozer removes its held pose and pending dash"),
			Mule->SlamPhase == ETerMuleSlamPhase::None && Mule->RigBulldozerPose.X == 0.0
			&& !Mule->bBulldozerDashHit && Mule->RigStompClosure == 0.0);
		Mule->BeginBulldozer(StompDummy);
		Mule->UpdateSlam(Mule->BulldozerWindupTime + Mule->BulldozerPushTime + Mule->BulldozerGatherTime + Mule->BulldozerStrikeTime + 0.001f);
		Mule->UpdateSlam(Mule->BulldozerHoldTime);
		Mule->GetBulldozerFootprint(StompFeet);
		const FVector DashCenter = (StompFeet[0] + StompFeet[1]) * 0.5 + FVector(0, 0, 90);
		const double DashRadius = Mule->BulldozerRadius + 0.5 * FVector::Dist2D(StompFeet[0], StompFeet[1]);
		StompDummy->SetActorLocation(DashCenter - Mule->BulldozerDirection * (DashRadius - 10.0));
		Mule->UpdateSlam(0.12f);
		TestFalse(TEXT("A tick crossing activation cannot hit a target left behind during the harmless part of the sweep"), Mule->bBulldozerDashHit);
		StompDummy->SetActorLocation(DashCenter + Mule->BulldozerDirection * (Mule->BulldozerDashDistance * 0.5));
		Mule->UpdateSlam(Mule->BulldozerDashTime - Mule->SlamElapsed);
		TestTrue(TEXT("A fast dash still sweeps its active path across a target even in one long frame"), Mule->bBulldozerDashHit);
		Mule->UpdateSlam(Mule->BulldozerRecoverTime);
		{
			// A target far to one side: a small twist while the front feet push off, then an eased turn up to the cap that
			// settles at impact, about the planted hind feet the slam travel leaves behind. The dash follows the new heading.
			using namespace Ter::MuleRig;
			const FTransform TurnStart = Mule->GetActorTransform();
			const FVector DummyStart = StompDummy->GetActorLocation();
			StompDummy->SetActorLocation(Mule->GetActorLocation()
				+ Mule->GetActorForwardVector().GetSafeNormal2D().RotateAngleAxis(120.0, FVector::UpVector) * 900.0 + FVector(0, 0, 90));
			const double StartYaw = Mule->GetActorRotation().Yaw;
			auto Turned = [&] { return FMath::FindDeltaAngleDegrees(StartYaw, Mule->GetActorRotation().Yaw); };
			const FVector RestMid = (GetToeTipRest(2) + GetToeTipRest(3)) * 0.5;
			const auto Progress = [&] { return GetBulldozerPlaybackProgress(Mule->SlamElapsed, RiseTime, FallTime); };
			const auto PlantedPivot = [&](double Travel)
			{
				return Mule->ProceduralRig->GetComponentTransform().TransformPosition(RestMid) - Mule->GetActorForwardVector().GetSafeNormal2D() * Travel;
			};
			Mule->BeginBulldozer(StompDummy);
			const FVector Pivot = PlantedPivot(0.0);
			Mule->UpdateSlam(Mule->BulldozerWindupTime * 0.5f);
			TestEqual(TEXT("The bulldozer does not turn while it loads"), Mule->GetActorRotation().Yaw, StartYaw, 0.001);
			Mule->UpdateSlam(Mule->BulldozerWindupTime * 0.5f);
			int32 Frames = 0;
			while (Progress() < BulldozerToeOff && Frames++ < 240) Mule->UpdateSlam(1.0f / 60.0f);
			TestTrue(FString::Printf(TEXT("The bulldozer push-off starts a small twist toward the target (%.2f deg)"), Turned()),
				Turned() > 0.5 && Turned() <= Mule->BulldozerPushTurn + 0.01);
			while (Mule->SlamPhase != ETerMuleSlamPhase::BulldozerHold && Frames++ < 240) Mule->UpdateSlam(1.0f / 60.0f);
			TestTrue(FString::Printf(TEXT("The lifted bulldozer turns most of the way to its cap and no further (%.2f deg)"), Turned()),
				Mule->SlamPhase == ETerMuleSlamPhase::BulldozerHold && Turned() >= 45.0 && Turned() <= Mule->BulldozerMaxTurn + 0.01);
			TestTrue(FString::Printf(TEXT("The bulldozer turns about its planted hind feet (%.2fcm)"), FVector::Dist2D(PlantedPivot(BulldozerSlamTravel), Pivot)),
				FVector::Dist2D(PlantedPivot(BulldozerSlamTravel), Pivot) < 5.0);
			TestTrue(TEXT("The slam and dash follow the turned heading"),
				Mule->BulldozerDirection.Equals(Mule->GetActorForwardVector().GetSafeNormal2D(), 0.001));
			const double ImpactYaw = Mule->GetActorRotation().Yaw;
			Mule->UpdateSlam(Mule->BulldozerHoldTime * 0.5f);
			TestEqual(TEXT("The bulldozer stops turning once the bar lands"), Mule->GetActorRotation().Yaw, ImpactYaw, 0.001);
			Mule->CancelSlam();
			Mule->SetActorTransform(TurnStart);
			StompDummy->SetActorLocation(DummyStart);
		}
		for (const double Bearing : {75.0, -75.0})
		{
			// The combo's first two strikes step toward the target like the sweep's flurry. The right-footed finisher steps too,
			// turning less counter-clockwise.
			namespace Combo = Ter::MuleRig::ComboStomp;
			const FTransform TurnStart = Mule->GetActorTransform();
			const FVector DummyStart = StompDummy->GetActorLocation();
			StompDummy->SetActorLocation(Mule->GetActorLocation()
				+ Mule->GetActorForwardVector().GetSafeNormal2D().RotateAngleAxis(Bearing, FVector::UpVector) * 3000.0 + FVector(0, 0, 90));
			const double StartYaw = Mule->GetActorRotation().Yaw;
			auto Turned = [&] { return FMath::FindDeltaAngleDegrees(StartYaw, Mule->GetActorRotation().Yaw); };
			int32 Frames = 0;
			const auto RunTo = [&](double Time) { while (Mule->SlamElapsed < Time && Frames++ < 600) Mule->UpdateSlam(1.0f / 60.0f); };
			Mule->BeginComboStomp(StompDummy);
			const FString Dir = Bearing > 0.0 ? TEXT("clockwise") : TEXT("counter-clockwise");
			const double Sign = Bearing > 0.0 ? 1.0 : -1.0;
			// A strike turning away from the planted forefoot pivots about the hind legs, one turning toward it just behind
			// that foot; either pivot keeps its place across the body while the advance carries it back.
			const auto PivotOf = [&](int32 Planted, bool bOutside) { return bOutside ? Mule->GetRestHindMidpoint()
				: Mule->ComboContacts[Planted] - Mule->GetActorForwardVector().GetSafeNormal2D() * Mule->StrikeStepPivotBack; };
			const bool bClockwise = Bearing > 0.0;
			const double Outside = Mule->StrikeStepTurnOutside;
			const double Inside = Mule->StrikeStepTurnInside;
			const auto Local = [&](const FVector& Point) { return Mule->GetActorTransform().InverseTransformPosition(Point); };
			const auto CheckStep = [&](const TCHAR* Strike, const FVector& Pivot, const FVector& Before)
			{
				const FVector After = Local(Pivot);
				TestEqual(*FString::Printf(TEXT("The %s %s steps toward the target"), *Dir, Strike), Before.X - After.X, 100.0, 1.0);
				TestEqual(*FString::Printf(TEXT("The %s %s turns about its pivot behind the planted forefoot"), *Dir, Strike), After.Y, Before.Y, 1.0);
			};
			const FVector Opener = Mule->ComboContacts[0];
			FVector Pivot = PivotOf(0, bClockwise);
			FVector PivotBefore = Local(Pivot);
			RunTo(Combo::ImpactTimes[0]);
			CheckStep(TEXT("first strike"), Pivot, PivotBefore);
			const double FirstTurn = bClockwise ? Outside : Inside;
			TestEqual(*FString::Printf(TEXT("The %s first strike turns toward the target"), *Dir), Turned(), Sign * FirstTurn, 0.5);
			TestTrue(TEXT("The planted left forefoot stays put through the first strike"), Mule->ComboContacts[0].Equals(Opener, 0.01));
			const FVector RightPlanted = Mule->ComboContacts[1];
			Pivot = PivotOf(1, !bClockwise);
			PivotBefore = Local(Pivot);
			RunTo(Combo::ImpactTimes[1]);
			CheckStep(TEXT("second strike"), Pivot, PivotBefore);
			TestEqual(*FString::Printf(TEXT("The %s second strike turns toward the target"), *Dir), Turned(), Sign * (Outside + Inside), 0.5);
			TestTrue(TEXT("The planted right forefoot stays put through the second strike"), Mule->ComboContacts[1].Equals(RightPlanted, 0.01));
			TestTrue(TEXT("The second strike lands at its spot under the stepped body"), FVector::Dist2D(
				Mule->GetActorTransform().InverseTransformPosition(Mule->ComboContacts[0]), Mule->ComboContactLocal[0]) < 1.0);
			const FVector Left = Mule->ComboContacts[0];
			const double FinisherYaw = Mule->GetActorRotation().Yaw;
			Pivot = PivotOf(0, bClockwise);
			PivotBefore = Local(Pivot);
			RunTo(Combo::HeavyImpact);
			const double FinisherTurn = FMath::FindDeltaAngleDegrees(FinisherYaw, Mule->GetActorRotation().Yaw);
			CheckStep(TEXT("finisher"), Pivot, PivotBefore);
			TestTrue(TEXT("The planted left forefoot stays put through the finisher"), Mule->ComboContacts[0].Equals(Left, 0.01));
			TestTrue(TEXT("The finisher lands at its spot under the stepped body"), FVector::Dist2D(
				Mule->GetActorTransform().InverseTransformPosition(Mule->ComboContacts[1]), Mule->ComboContactLocal[1]) < 1.0);
			TestEqual(*FString::Printf(TEXT("The %s finisher turns to its cap"), *Dir), FinisherTurn, Sign * (bClockwise ? Outside : Inside), 0.5);
			const FTransform Struck = Mule->GetActorTransform();
			Mule->UpdateSlam(0.5f);
			TestTrue(TEXT("The finisher stops stepping once it lands"), Mule->GetActorTransform().Equals(Struck, 0.01));
			Mule->CancelSlam();
			Mule->SetActorTransform(TurnStart);
			StompDummy->SetActorLocation(DummyStart);
		}
		{
			// A target ahead and to the right: each flurry beat steps toward it and turns, the striking foot landing at its own
			// spot under the stepped body. The left-sweep windup then turns about the planted right forefoot until the lunge.
			namespace Sweep = Ter::MuleRig::Sweep;
			const FTransform TurnStart = Mule->GetActorTransform();
			const FVector DummyStart = StompDummy->GetActorLocation();
			StompDummy->SetActorLocation(Mule->GetActorLocation()
				+ Mule->GetActorForwardVector().GetSafeNormal2D().RotateAngleAxis(45.0, FVector::UpVector) * 1200.0 + FVector(0, 0, 90));
			const double StartYaw = Mule->GetActorRotation().Yaw;
			auto Turned = [&] { return FMath::FindDeltaAngleDegrees(StartYaw, Mule->GetActorRotation().Yaw); };
			int32 Frames = 0;
			const auto RunTo = [&](double Time) { while (Mule->SlamElapsed < Time && Frames++ < 600) Mule->UpdateSlam(1.0f / 60.0f); };
			const auto LocalContact = [&](int32 Side) { return Mule->GetActorTransform().InverseTransformPosition(Mule->ComboContacts[Side]); };
			Mule->BeginStompSweep(StompDummy);
			const FVector Opener = Mule->ComboContacts[1];
			RunTo(Sweep::StampTimes[0] + 0.01);
			TestEqual(TEXT("The sweep opener does not step"), FVector::Dist2D(Mule->GetActorLocation(), TurnStart.GetLocation()), 0.0, 0.01);
			// The left strike turns toward the planted right forefoot and pivots just behind it; the right strike turns away
			// from the planted left forefoot and pivots about the hind legs. Either pivot keeps its place across the body
			// while the advance carries it back.
			const auto PivotOf = [&](int32 Planted, bool bOutside) { return bOutside ? Mule->GetRestHindMidpoint()
				: Mule->ComboContacts[Planted] - Mule->GetActorForwardVector().GetSafeNormal2D() * Mule->StrikeStepPivotBack; };
			const auto Local = [&](const FVector& Point) { return Mule->GetActorTransform().InverseTransformPosition(Point); };
			const auto CheckStep = [&](const TCHAR* Beat, const FVector& Pivot, const FVector& Before)
			{
				const FVector After = Local(Pivot);
				TestEqual(*FString::Printf(TEXT("The %s flurry beat steps toward the target"), Beat), Before.X - After.X, 100.0, 1.0);
				TestEqual(*FString::Printf(TEXT("The %s flurry beat turns about its pivot behind the planted forefoot"), Beat), After.Y, Before.Y, 1.0);
			};
			FVector StepPivot = PivotOf(1, false);
			FVector PivotBefore = Local(StepPivot);
			RunTo(Sweep::StampTimes[1]);
			CheckStep(TEXT("first"), StepPivot, PivotBefore);
			TestEqual(TEXT("The first flurry beat turns toward the target"), Turned(), static_cast<double>(Mule->StrikeStepTurnInside), 0.5);
			TestTrue(TEXT("The planted right forefoot stays put while the left strikes"), Mule->ComboContacts[1].Equals(Opener, 0.01));
			TestTrue(TEXT("The left strike lands at its spot under the stepped body"),
				FVector::Dist2D(LocalContact(0), Mule->ComboContactLocal[0]) < 1.0);
			StepPivot = PivotOf(0, true);
			PivotBefore = Local(StepPivot);
			RunTo(Sweep::StampTimes[2]);
			CheckStep(TEXT("second"), StepPivot, PivotBefore);
			TestEqual(TEXT("The second flurry beat turns toward the target"), Turned(),
				static_cast<double>(Mule->StrikeStepTurnInside + Mule->StrikeStepTurnOutside), 0.5);
			TestTrue(FString::Printf(TEXT("The right strike catches up to its spot under the stepped body (%.2fcm)"),
				FVector::Dist2D(LocalContact(1), Mule->ComboContactLocal[1])), FVector::Dist2D(LocalContact(1), Mule->ComboContactLocal[1]) < 1.0);
			if (UControlRig* Rig = Mule->ProceduralRig->GetControlRig())
				TestTrue(TEXT("The rig reads the right strike contact in its own frame"),
					Rig->GetPublicVariableValue<FVector>(TEXT("CarrierComboContactFR")).Equals(
						Mule->ProceduralRig->GetComponentTransform().InverseTransformPosition(Mule->ComboContacts[1]), 0.1));
			RunTo(Sweep::RaiseLeft);
			const FVector Pivot = Mule->ComboContacts[1];
			const double Reach = FVector::Dist2D(Mule->GetActorLocation(), Pivot);
			const double WindupYaw = Mule->GetActorRotation().Yaw;
			while (Mule->SlamElapsed + 1.0f / 60.0f < Sweep::Launch && Frames++ < 600) Mule->UpdateSlam(1.0f / 60.0f);
			const double WindupTurn = FMath::FindDeltaAngleDegrees(WindupYaw, Mule->GetActorRotation().Yaw);
			TestTrue(FString::Printf(TEXT("The sweep windup turns toward the target within its cap (%.2f deg)"), WindupTurn),
				WindupTurn > 1.0 && WindupTurn <= Mule->SweepMaxTurn + 0.01);
			TestTrue(TEXT("The sweep windup turns about the planted right forefoot"),
				Mule->ComboContacts[1].Equals(Pivot, 0.01) && FMath::IsNearlyEqual(FVector::Dist2D(Mule->GetActorLocation(), Pivot), Reach, 1.0));
			const FVector PreLaunch = Mule->GetActorLocation();
			Mule->UpdateSlam(1.0f / 60.0f);
			TestEqual(TEXT("The lunge sets off along the heading the windup ended on"), Mule->SweepStartRotation.Yaw, Mule->GetActorRotation().Yaw, 0.01);
			TestTrue(FString::Printf(TEXT("The lunge starts where the windup left the body (%.2fcm)"), FVector::Dist2D(Mule->GetActorLocation(), PreLaunch)),
				FVector::Dist2D(Mule->GetActorLocation(), PreLaunch) < 20.0);
			const FVector LungeFrom = Mule->GetActorLocation();
			for (int32 Frame = 0; Frame < 5; ++Frame) Mule->UpdateSlam(1.0f / 60.0f);
			const FVector Lunge = (Mule->GetActorLocation() - LungeFrom).GetSafeNormal2D();
			TestTrue(TEXT("The lunge travels along the turned heading"),
				!Lunge.IsNearlyZero() && Lunge.Dot(Mule->SweepStartRotation.Vector().GetSafeNormal2D()) > 0.99);
			Mule->CancelSlam();
			Mule->SetActorTransform(TurnStart);
			StompDummy->SetActorLocation(DummyStart);
		}
		const float SavedWake = Mule->WakeProgress;
		const float SavedWakeElapsed = Mule->WakeElapsed;
		const bool bSavedEngaged = Mule->bEngaged;
		Mule->WakeProgress = 1.0f;
		Mule->WakeElapsed = Mule->RiseDuration;
		Mule->SetBulldozerLoopForCheat(StompDummy, true);
		const FTransform LoopStart = Mule->GetActorTransform();
		Mule->NextDeploymentTime = 0.0;
		Mule->Tick(0.01f);
		TestTrue(TEXT("Loop preview starts the bulldozer and suppresses regular deployment"),
			Mule->SlamPhase == ETerMuleSlamPhase::BulldozerWindup && Mule->DeploymentPhase == ETerMuleDeploymentPhase::Idle);
		const EWorldType::Type SavedWorldType = World->WorldType;
		World->WorldType = EWorldType::PIE;
		World->bDebugPauseExecution = true;
		const float PausedElapsed = Mule->SlamElapsed;
		Mule->Tick(0.25f);
		TestEqual(TEXT("Loop preview does not advance while the editor is paused"), Mule->SlamElapsed, PausedElapsed);
		World->bDebugPauseExecution = false;
		World->WorldType = SavedWorldType;
		Mule->SlamPhase = ETerMuleSlamPhase::BulldozerRecover;
		Mule->SlamElapsed = 0.0f;
		Mule->SetActorLocation(LoopStart.GetLocation() + FVector(650, 0, 0));
		Mule->Tick(Mule->BulldozerRecoverTime);
		Mule->Tick(0.01f);
		TestTrue(TEXT("The loop leaves an idle inspection interval after recovery"), Mule->SlamPhase == ETerMuleSlamPhase::None);
		Mule->AttackIdleUntil = 0.0;
		Mule->Tick(0.01f);
		TestTrue(TEXT("The next preview take restores the same position/facing and restarts loading"),
			Mule->GetActorTransform().Equals(LoopStart, 0.01) && Mule->SlamPhase == ETerMuleSlamPhase::BulldozerWindup);
		Mule->SetBulldozerLoopForCheat(StompDummy, false);
		TestFalse(TEXT("Loop preview can be disabled independently of attack tuning"), Mule->bMeleeLoopForCheat);
#if WITH_EDITOR
		{
			// The homing preview loop starts only in its configured map, then plays the four homing attacks in turn.
			IConsoleVariable* AutoLoop = IConsoleManager::Get().FindConsoleVariable(TEXT("Ter.Mule.PIEAutoLoop"));
			IConsoleVariable* AutoLoopMap = IConsoleManager::Get().FindConsoleVariable(TEXT("Ter.Mule.PIEAutoLoopMap"));
			const FString SavedLoop = AutoLoop->GetString();
			const FString SavedMap = AutoLoopMap->GetString();
			const EWorldType::Type SavedType = World->WorldType;
			World->WorldType = EWorldType::PIE;
			AutoLoop->Set(TEXT("Homing"));
			AutoLoopMap->Set(TEXT("L_NotThisMap"));
			Mule->StartPIEAutoLoop();
			TestFalse(TEXT("The homing preview loop stays off outside its map"), Mule->bMeleeLoopForCheat);
			AutoLoopMap->Set(*UWorld::RemovePIEPrefix(World->GetMapName()));
			Mule->StartPIEAutoLoop();
			TestTrue(TEXT("The homing preview loop starts in its map"), Mule->bMeleeLoopForCheat);
			Mule->BulldozerLoopTarget = StompDummy;
			const ETerMuleSlamPhase Order[] = {ETerMuleSlamPhase::HeavyPlant, ETerMuleSlamPhase::ComboStomp, ETerMuleSlamPhase::StompSweep,
				ETerMuleSlamPhase::BulldozerWindup, ETerMuleSlamPhase::HeavyPlant};
			for (int32 Take = 0; Take < UE_ARRAY_COUNT(Order); ++Take)
			{
				Mule->AttackIdleUntil = 0.0;
				Mule->Tick(0.01f);
				TestTrue(*FString::Printf(TEXT("Homing preview take %d plays %s"), Take,
					*StaticEnum<ETerMuleSlamPhase>()->GetNameStringByValue(static_cast<int64>(Order[Take]))), Mule->SlamPhase == Order[Take]);
				Mule->CancelSlam();
			}
			Mule->SetMeleeLoopForCheat(nullptr, false, ETerMuleSlamPhase::BulldozerWindup);
			TestTrue(TEXT("Turning the loop off ends the homing cycle"), Mule->HomingLoopStep == INDEX_NONE);
			Mule->SetActorTransform(LoopStart);
			World->WorldType = SavedType;
			AutoLoop->Set(*SavedLoop);
			AutoLoopMap->Set(*SavedMap);
		}
#endif
		Mule->CancelSlam();
		Mule->WakeProgress = SavedWake;
		Mule->WakeElapsed = SavedWakeElapsed;
		Mule->bEngaged = bSavedEngaged;
		Mule->SetActorLocation(SavedLocation);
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
	Source->bStaggered = false;
	Source->HitsTaken = 0;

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
	{
		// A melee spider survives its first hit (a perfect guard counter counts like a normal attack): it slides back
		// a quarter of the error Betty's slide, regains balance in place, then approaches again. The second hit kills.
		TestEqual(TEXT("The spider Blueprint slides 262.5cm on a surviving hit"), Other->GetClass()->GetDefaultObject<ATerSilkTrapSpider>()->HitSlideDistance, 262.5f);
		TestTrue(TEXT("The spider Blueprint's melee attack deals 10, with or without the player's shield"),
			Other->GetClass()->GetDefaultObject<ATerSilkTrapSpider>()->MeleeDamage == 10.0f
			&& Other->GetClass()->GetDefaultObject<ATerSilkTrapSpider>()->MeleeNoShieldDamage == 10.0f);
		{
			// Crowded spiders block each other, so the back row (about 145-180cm from the target) still starts attacking,
			// and the hit sphere covers both that distance and a target hugging the spider.
			const ATerSilkTrapSpider* SpiderDefaults = Other->GetClass()->GetDefaultObject<ATerSilkTrapSpider>();
			const float Near = SpiderDefaults->AttackReach - SpiderDefaults->AttackRadius;
			const float Far = SpiderDefaults->AttackReach + SpiderDefaults->AttackRadius;
			TestTrue(FString::Printf(TEXT("Spider attack range %.0f, hit sphere %.0f-%.0f cm"), SpiderDefaults->AttackRange, Near, Far),
				SpiderDefaults->AttackRange == 220.0f && Near <= 75.0f && Far >= SpiderDefaults->AttackRange);
		}
		const FVector BeforeHit = Other->GetActorLocation();
		TestTrue(TEXT("A standalone robot accepts a perfect guard counter"), FTerCombatHitDispatcher::Dispatch(Counter));
		TestTrue(TEXT("The first hit only pushes the spider back"), Other->bStaggered && !Other->bDying
			&& !World->GetTimerManager().IsTimerActive(Other->KnockTimer));
		Other->TickTrap(Other->HitSlideDuration, nullptr);
		const FVector Slid = Other->GetActorLocation() - BeforeHit;
		TestTrue(FString::Printf(TEXT("The hit slides the spider back along the attack (%.0f cm)"), Slid.Size2D()),
			FMath::IsNearlyEqual(Slid.Size2D(), static_cast<double>(Other->HitSlideDistance), 5.0) && Slid.X > 0.0);
		const FVector AfterSlide = Other->GetActorLocation();
		Other->TickTrap(Other->HitRecoverTime * 0.5f, nullptr);
		TestTrue(TEXT("It regains balance in place before approaching again"),
			Other->bStaggered && Other->GetActorLocation().Equals(AfterSlide, 0.1));
		Other->TickTrap(Other->HitRecoverTime, nullptr);
		TestFalse(TEXT("After regaining balance it can approach again"), Other->bStaggered);
		TestTrue(TEXT("A second hit kills it"), FTerCombatHitDispatcher::Dispatch(Counter));
		TestTrue(TEXT("A parried robot falls backward before its harmless-to-player explosion"),
			World->GetTimerManager().IsTimerActive(Other->KnockTimer) && !World->GetTimerManager().IsTimerActive(Other->KnockFuseTimer));
		World->GetTimerManager().ClearAllTimersForObject(Other);
		// A silk-trap explosion (e.g. a knocked Betty) kills a fresh spider at once.
		Other->bDying = false;
		Other->HitsTaken = 0;
		FTerCombatHitDispatchParams Blast = Counter;
		Blast.HitId = TEXT("SilkTrapBouncingBetty");
		Blast.SourceObject = Source;
		TestTrue(TEXT("A silk-trap blast is accepted"), FTerCombatHitDispatcher::Dispatch(Blast));
		TestTrue(TEXT("A silk-trap blast kills a melee spider in one hit"), Other->bDying && !Other->bStaggered && Other->HitsTaken == 0);
		World->GetTimerManager().ClearAllTimersForObject(Other);
	}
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
	// While MuleArmor is left the health damage is reduced by the MULE's flat armored rate.
	TestEqual(TEXT("A reflected blast is reduced by the flat armored rate"),
		HealthBeforeReflected - Mule->Attributes->GetHealth(), Source->EnemyExplosionDamage * Mule->ArmoredHealthDamageMultiplier, 0.5f);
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
	TestTrue(TEXT("Recovery ends with the torso lifted along the broken stance's local up"),
		Mule->BodyPresentation.GetTranslation().Equals(FVector(0, 0, -Mule->BrokenStanceDrop)
			+ Mule->BodyPresentation.GetRotation().RotateVector(FVector::UpVector) * Mule->EmergencyBodyLift, 1e-4));
	Mule->CheckBrokenLegs(nullptr);
	TestFalse(TEXT("Broken front legs never collapse it a second time"), Mule->IsDowned());
	ATerSilkTrap* CarrierMine = Mule->SpawnTrap(Mule->SpiderMineClass, Mule->GetActorLocation() + FVector(900, 0, 0));
	ATerSilkTrap* CarrierSpider = Mule->SpawnTrap(Mule->SpiderClass, Mule->GetActorLocation() + FVector(0, 900, 0));
	// A mine the carrier did not lay, embedded right next to it.
	ATerSilkTrap* ForeignMine = Mule->SpiderMineClass ? World->SpawnActor<ATerSilkTrap>(Mule->SpiderMineClass,
		Mule->GetActorLocation() + FVector(0, -700, 0), FRotator::ZeroRotator) : nullptr;
	TestNotNull(TEXT("The carrier deploys its own mine"), CarrierMine);
	TestNotNull(TEXT("A foreign mine is placed next to the carrier"), ForeignMine);
	auto GroundNux = [&](ATerMuleCarrier* Owner)
	{
		int32 Total = 0;
		for (TActorIterator<ATerMuleNuxDrop> It(World); It; ++It)
			if (It->GetOwner() == Owner) Total += It->GetAmount();
		return Total;
	};
	FTerCombatHitDispatchParams FinishHit;
	FinishHit.SourceAbilitySystem = Source->GetAbilitySystemComponent();
	FinishHit.Target = Mule;
	FinishHit.AttackSource = TerCombatGameplayTags::AttackSource_Player;
	FinishHit.FixedDamage = 20000;
	FinishHit.HitResult.Component = Mule->BodyHurtbox;
	TestTrue(TEXT("Ordinary combat damage can kill the exposed body"), FTerCombatHitDispatcher::Dispatch(FinishHit));
	TestTrue(TEXT("HP depletion, rather than the second leg, destroys the carrier"), Mule->IsDestroyed());
	TestEqual(TEXT("An ordinary player kill drops 300 NUX"), GroundNux(Mule), 300);
	TestTrue(TEXT("Carrier enters shared combat death state"), Mule->Combat->IsDead());
	TestEqual(TEXT("Death clears health"), Mule->Attributes->GetHealth(), 0.0f);
	TestFalse(TEXT("Dead MULE cannot be locked on"), Mule->TryGetLockOnLocation(Location));
	if (CarrierMine) TestTrue(TEXT("The carrier's mines detonate harmlessly when it dies"), CarrierMine->GetTrapState() == ETerSilkTrapState::Dead);
	for (int32 Guard = 0; Guard < 50 && !Mule->CorpseMinesToDetonate.IsEmpty(); ++Guard) Mule->DetonateNextCorpseMine();
	if (CarrierSpider) TestTrue(TEXT("Its melee spiders blow up in the same chain as the mines"), CarrierSpider->GetTrapState() == ETerSilkTrapState::Dead);
	if (ForeignMine) TestTrue(TEXT("Mines the carrier did not lay are left alone, even nearby"), ForeignMine->GetTrapState() != ETerSilkTrapState::Dead);
	TestTrue(TEXT("The dead carrier stays as a visible corpse"), Mule->GetMesh()->IsVisible() && Mule->GetLifeSpan() == 0.0f);
	Mule->UpdateCorpse(Mule->PowerDownDuration + 0.01f);
	TestFalse(TEXT("The corpse freezes its slumped pose"), Mule->ProceduralRig->IsComponentTickEnabled() || Mule->GetMesh()->IsComponentTickEnabled());
	TestTrue(TEXT("A carrier killed standing topples onto its left side"), Mule->BodyPresentation.GetRotation().GetUpVector().X > 0.1);
	Mule->UpdateCorpse(Mule->CorpseSpiderDelay + Mule->CorpseSpiderInterval * 8);
	int32 CorpseSpiders = 0;
	for (TActorIterator<ATerSilkTrapSpider> It(World); It; ++It) CorpseSpiders += It->IsCrawlingDownCarrier();
	TestEqual(TEXT("The dead MULE releases no corpse spiders by default"), Mule->CorpseSpiderCount, 0);
	TestEqual(TEXT("No spiders crawl out of the corpse"), CorpseSpiders, 0);
	TestFalse(TEXT("A finished corpse stops frame work"), Mule->IsActorTickEnabled());
	Source->SetActorLocation(FVector(5000, 0, 500));
	Other->SetActorLocation(FVector(6000, 0, 500));

	{
		// Melee auto-aim picks the closer front leg, with hysteresis, and falls back to the body when no front leg is left.
		ATerMuleCarrier* AimProbe = World->SpawnActor<ATerMuleCarrier>(MuleBP, FVector(0, -8000, 180), FRotator::ZeroRotator);
		AimProbe->AbilitySystem->AddAttributeSetSubobject(AimProbe->Attributes.Get());
		AimProbe->AbilitySystem->InitAbilityActorInfo(AimProbe, AimProbe);
		AimProbe->AbilitySystem->SetNumericAttributeBase(UTerEnemyAttributeSet::GetMaxHealthAttribute(), 10000);
		AimProbe->AbilitySystem->SetNumericAttributeBase(UTerEnemyAttributeSet::GetHealthAttribute(), 10000);
		AimProbe->Combat->InitializeWithAbilitySystem(AimProbe->AbilitySystem);
		AimProbe->DamageReceiver->InitializeWithAbilitySystem(AimProbe->AbilitySystem);
		AimProbe->Armor->RestoreArmor();
		ATerCharacter* Aimer = World->SpawnActor<ATerCharacter>();
		const FVector LeftLeg = AimProbe->GetMesh()->GetSocketLocation(AimProbe->AttackAimLeftLegSocket);
		const FVector RightLeg = AimProbe->GetMesh()->GetSocketLocation(AimProbe->AttackAimRightLegSocket);
		const FVector Across = (RightLeg - LeftLeg).GetSafeNormal2D();
		const FVector Out = ((LeftLeg + RightLeg) * 0.5 - AimProbe->GetActorLocation()).GetSafeNormal2D(); // toward the front
		TestTrue(TEXT("The authored left front leg is on the carrier's left"),
			FVector::DotProduct(Across, AimProbe->GetActorRightVector()) > 0.5);
		FVector Aim;
		auto AimFrom = [&](const FVector& At) -> int32
		{
			Aimer->SetActorLocation(At);
			if (!AimProbe->TryGetAttackAimLocation(Aimer, Aim)) return INDEX_NONE;
			return Aim.Equals(LeftLeg, 1.0) ? 0 : Aim.Equals(RightLeg, 1.0) ? 1 : 2;
		};
		const FVector Mid = (LeftLeg + RightLeg) * 0.5 + Out * 500.0;
		AimProbe->AttackAimLeg = INDEX_NONE;
		TestEqual(TEXT("Ellie on the left aims at the left front leg"), AimFrom(LeftLeg - Across * 400.0 + Out * 300.0), 0);
		AimProbe->AttackAimLeg = INDEX_NONE;
		TestEqual(TEXT("Ellie on the right aims at the right front leg"), AimFrom(RightLeg + Across * 400.0 + Out * 300.0), 1);
		TestFalse(TEXT("Evaluating the aim point does not change the committed leg"), AimProbe->AttackAimLeg != INDEX_NONE);
		AimProbe->CommitAttackAim(Aimer);
		TestEqual(TEXT("An attack commits the leg it aims at"), AimProbe->AttackAimLeg, 1);
		{
			const int32 Committed = AimProbe->AttackAimLeg;
			TestEqual(TEXT("From behind, where the body is nearer than the front legs, the body pivot is kept"),
				AimFrom(AimProbe->GetActorLocation() - Out * 260.0), INDEX_NONE);
			TestEqual(TEXT("Evaluating from behind keeps the committed leg"), AimProbe->AttackAimLeg, Committed);
		}
		AimProbe->AttackAimLeg = INDEX_NONE;
		TestTrue(TEXT("Ellie hugging the chest still aims at a front leg"),
			AimFrom(AimProbe->GetActorLocation() + Out * (AimProbe->GetCapsuleComponent()->GetScaledCapsuleRadius() + 40.0)) != INDEX_NONE);
		{
			// A front leg within Ellie's attack reach is aimed even where the body is far nearer (isolated from the body margin).
			const float SavedMargin = AimProbe->AttackAimLegBodyMargin;
			AimProbe->AttackAimLegBodyMargin = 0.0f;
			const double Reach = Aimer->GetTerCharacterMovement()->GetLocomotionData()->AttackAimAssistSearchDistance
				+ Aimer->GetCapsuleComponent()->GetScaledCapsuleRadius();
			const FVector ToBody = (AimProbe->GetActorLocation() - LeftLeg).GetSafeNormal2D();
			const FVector InReach = LeftLeg + ToBody * (Reach - 30.0);
			const double LegDistance = FVector::Dist2D(InReach, LeftLeg);
			const double BodyRule = FVector::Dist2D(InReach, AimProbe->GetActorLocation()) - AimProbe->GetCapsuleComponent()->GetScaledCapsuleRadius();
			TestTrue(TEXT("Precondition: the body-vs-leg rule alone would aim at the body here"), LegDistance > BodyRule);
			AimProbe->AttackAimLeg = INDEX_NONE;
			TestTrue(TEXT("A front leg within Ellie's attack reach is aimed even when the body is nearer"), AimFrom(InReach) != INDEX_NONE);
			AimProbe->AttackAimLegBodyMargin = SavedMargin;
		}
		AimProbe->AttackAimLeg = 0;
		TestEqual(TEXT("A barely closer right leg keeps the committed left leg"), AimFrom(Mid + Across * 10.0), 0);
		TestEqual(TEXT("A clearly closer right leg switches"), AimFrom(RightLeg + Across * 200.0 + Out * 300.0), 1);
		// Gameplay breaks both front legs together (shared armor); the single-leg mask only exercises the fallback.
		AimProbe->BrokenLegMask = 1;
		AimProbe->AttackAimLeg = INDEX_NONE;
		TestEqual(TEXT("With the left leg broken, the remaining right leg is aimed even from the left"),
			AimFrom(LeftLeg - Across * 100.0 + Out * 400.0), 1);
		AimProbe->BrokenLegMask = 0;
		AimProbe->ApplyMineLandingDamage();
		AimProbe->ApplyMineLandingDamage();
		AimProbe->AttackAimLeg = INDEX_NONE;
		TestEqual(TEXT("After the armor plates shed, the near front leg is still aimed"),
			AimFrom(LeftLeg - Across * 400.0 + Out * 300.0), 0);
		AimProbe->BreakFrontLegForCheat(1);
		TestTrue(TEXT("Breaking the front legs downs the carrier"), (AimProbe->BrokenLegMask & 3) == 3 && AimProbe->IsDowned());
		TestEqual(TEXT("With both front legs broken the body pivot is kept"), AimFrom(LeftLeg - Across * 400.0), INDEX_NONE);
		AimProbe->CommitAttackAim(Aimer);
		TestEqual(TEXT("Committing with no usable leg clears the committed leg"), AimProbe->AttackAimLeg, (int32)INDEX_NONE);
		Aimer->Destroy();
		AimProbe->Destroy();
	}
	{
		// A respawn reset replaces a living MULE through its spawner; the mines it laid go with it.
		ATerMuleCarrier* ResetProbe = World->SpawnActor<ATerMuleCarrier>(MuleBP, FVector(0, -14000, 180), FRotator::ZeroRotator);
		ATerSilkTrap* Owned = ResetProbe->SpawnTrap(ResetProbe->BouncingBettyClass, FVector(0, -13500, 0), false);
		ATerSilkTrapBouncingBetty* Unowned = World->SpawnActor<ATerSilkTrapBouncingBetty>(ResetProbe->BouncingBettyClass, FVector(500, -13500, 35), FRotator::ZeroRotator);
		TestTrue(TEXT("The reset probe laid a mine it owns"), IsValid(Owned) && Owned->GetInstigator() == ResetProbe && IsValid(Unowned));
		// Persistent armor remains are spawned with the broken actor as owner.
		FActorSpawnParameters DebrisParams;
		DebrisParams.Owner = ResetProbe;
		AStaticMeshActor* OwnedDebris = World->SpawnActor<AStaticMeshActor>(AStaticMeshActor::StaticClass(), FTransform(FVector(0, -13600, 0)), DebrisParams);
		AStaticMeshActor* OtherDebris = World->SpawnActor<AStaticMeshActor>(AStaticMeshActor::StaticClass(), FTransform(FVector(0, -13700, 0)));
		// The automation world does not route BeginPlay/EndPlay to these probes, so run the Destroyed end-play the spawner would trigger.
		AddInfo(FString::Printf(TEXT("Reset probe has begun play: %d"), ResetProbe->HasActorBegunPlay()));
		ResetProbe->EndPlay(EEndPlayReason::Destroyed);
		ResetProbe->Destroy();
		TestFalse(TEXT("Removing a living MULE removes the mines it laid"), IsValid(Owned));
		TestTrue(TEXT("Mines the MULE did not lay stay"), IsValid(Unowned));
		TestFalse(TEXT("Removing a living MULE removes its broken armor remains"), IsValid(OwnedDebris));
		TestTrue(TEXT("Other remains stay"), IsValid(OtherDebris));
		if (IsValid(Unowned)) Unowned->Destroy();
		if (IsValid(OtherDebris)) OtherDebris->Destroy();
	}
	ATerMuleCarrier* WeakPointProbe = World->SpawnActor<ATerMuleCarrier>(MuleBP);
	WeakPointProbe->AbilitySystem->AddAttributeSetSubobject(WeakPointProbe->Attributes.Get());
	WeakPointProbe->AbilitySystem->InitAbilityActorInfo(WeakPointProbe, WeakPointProbe);
	WeakPointProbe->AbilitySystem->SetNumericAttributeBase(UTerEnemyAttributeSet::GetMaxHealthAttribute(), 10000);
	WeakPointProbe->AbilitySystem->SetNumericAttributeBase(UTerEnemyAttributeSet::GetHealthAttribute(), 10000);
	WeakPointProbe->Combat->InitializeWithAbilitySystem(WeakPointProbe->AbilitySystem);
	WeakPointProbe->DamageReceiver->InitializeWithAbilitySystem(WeakPointProbe->AbilitySystem);
	WeakPointProbe->Armor->RestoreArmor();
	TestEqual(TEXT("Authored body health"), WeakPointProbe->InitialHealth, 18056.0f);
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
		// Use the authored health so three crushes leave the carrier at about 40%.
		WeakPointProbe->AbilitySystem->SetNumericAttributeBase(UTerEnemyAttributeSet::GetMaxHealthAttribute(), WeakPointProbe->InitialHealth);
		WeakPointProbe->AbilitySystem->SetNumericAttributeBase(UTerEnemyAttributeSet::GetHealthAttribute(), WeakPointProbe->InitialHealth);
		auto* Buried = SpawnAtToe();
		WeakPointProbe->TriggerImpactMines(Feet, 0.0);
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
		const float CrushedLeft = WeakPointProbe->Attributes->GetHealth() / WeakPointProbe->InitialHealth;
		TestTrue(FString::Printf(TEXT("Three crushed Bettys leave about 40 percent HP (%.3f)"), CrushedLeft),
			!WeakPointProbe->IsDestroyed() && FMath::IsNearlyEqual(CrushedLeft, 0.4f, 0.001f));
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
		TestTrue(TEXT("The first jump warning flashes on the initial grounded frame"),
			Stomper->SlamPhase == ETerMuleSlamPhase::Crouch && Stomper->SlamElapsed == 0.0f
			&& Stomper->AttackWarningLit == 1 && Stomper->AttackWarningComponents[0]->IsActive());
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
			{
				// An attack started just before the armor blows is dropped for the flinch (wind-up or mid-strike, stomp or slam),
				// and the cooldowns restart so it does not attack again right after the break motion.
				for (int32 Case = 0; Case < 3; ++Case)
				{
					if (Case < 2)
					{
						Stomper->BeginStomp(nullptr);
						if (Case == 1) Stomper->UpdateSlam(Stomper->StompRaiseTime);
					}
					else Stomper->BeginSlam(Stomper);
					const ETerMuleSlamPhase Started = Stomper->SlamPhase;
					Stomper->NextStompTime = 0.0;
					Stomper->NextSlamTime = 0.0;
					Stomper->LegDamageFlinchElapsed = 0.0f;
					const double Now = World->GetTimeSeconds();
					Stomper->Tick(0.01f);
					TestTrue(FString::Printf(TEXT("The armor-break flinch cancels the attack (phase %d) and restarts its cooldowns"), static_cast<int32>(Started)),
						Started != ETerMuleSlamPhase::None && Stomper->SlamPhase == ETerMuleSlamPhase::None && Stomper->IsFlinching()
						&& Stomper->NextStompTime >= Now + Stomper->StompCooldown - 0.01
						&& Stomper->NextSlamTime >= Now + Stomper->SlamCooldown * 0.5 - 0.01);
					Stomper->LegDamageFlinchElapsed = -1.0f;
					Stomper->RigFrontLift = 0.0;
					Stomper->RigLeapTuck = -1.0;
				}
				// Below 66% armor the sparks are bigger and also fly from the other front-leg joints.
				bool bJointsExist = true;
				for (const TCHAR* Joint : {TEXT("Leg_FL_Upper"), TEXT("Leg_FL_Mid"), TEXT("Leg_FL_Lower00"), TEXT("Leg_FL_Lower08"),
					TEXT("Leg_FR_Upper"), TEXT("Leg_FR_Mid"), TEXT("Leg_FR_Lower00"), TEXT("Leg_FR_Lower08")})
					bJointsExist &= Stomper->GetMesh()->DoesSocketExist(Joint);
				TestTrue(TEXT("Leg damage sparks are bigger and every extra spark joint exists on the MULE skeleton"),
					Stomper->LegDamageFXScale > 0.5f && bJointsExist);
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
		// Exercise the impact tick itself with Ellie outside the hitbox. Give each strike fresh armor.
		auto SpawnAttacker = [&]()
		{
			auto* Attacker = World->SpawnActor<ATerMuleCarrier>(MuleBP, FVector(5000, 11000, 180), FRotator(0, 38, 0), Always);
			Attacker->AbilitySystem->AddAttributeSetSubobject(Attacker->Attributes.Get());
			Attacker->AbilitySystem->InitAbilityActorInfo(Attacker, Attacker);
			Attacker->Armor->RestoreArmor();
			return Attacker;
		};
		auto CheckStrike = [&](const TCHAR* Label, ATerMuleCarrier* Attacker, FVector Where, double SecondsToContact)
		{
			Where.Z = Attacker->GetActorLocation().Z - Attacker->GetCapsuleComponent()->GetScaledCapsuleHalfHeight() + 10.0;
			auto* Mine = SpawnPrimed(Where);
			Mine->SetErrorBetty(true);
			Attacker->UpdateSlam(static_cast<float>(SecondsToContact - 0.01));
			TestTrue(FString::Printf(TEXT("%s: overturned mine waits through windup"), Label), Mine->IsPrimedForCarrier());
			Attacker->UpdateSlam(0.03f);
			TestTrue(FString::Printf(TEXT("%s: impact consumes the mine"), Label), Mine->GetTrapState() == ETerSilkTrapState::Dead);
			FBossArmorEntryState ArmorAfter;
			Attacker->Armor->GetArmorEntryState(TEXT("MuleArmor"), ArmorAfter);
			TestEqual(FString::Printf(TEXT("%s: one armor charge"), Label), ArmorAfter.CurrentArmor, ArmorAfter.MaxArmor * 0.666f, 0.01f);
			Mine->Destroy();
			Attacker->Destroy();
		};
		namespace Combo = Ter::MuleRig::ComboStomp;
		for (int32 Beat = 0; Beat <= Combo::Finisher; ++Beat)
		{
			auto* Attacker = SpawnAttacker();
			Attacker->BeginComboStomp(nullptr);
			const int32 Leg = Combo::IsRight(Beat) ? 1 : 0;
			const FVector Out = Attacker->GetActorRightVector() * (Leg == 1 ? 110.0 : -110.0);
			// Both right strikes share a footprint. Place the mine after the previous beat has landed.
			if (Beat > 0) Attacker->UpdateSlam(static_cast<float>(Combo::ImpactTimes[Beat - 1] + 0.01));
			CheckStrike(*FString::Printf(TEXT("Combo beat %d"), Beat + 1), Attacker, Attacker->ComboContacts[Leg] + Out,
				Combo::ImpactTimes[Beat] - Attacker->SlamElapsed);
		}
		namespace Sweep = Ter::MuleRig::Sweep;
		for (int32 Beat = 0; Beat < UE_ARRAY_COUNT(Sweep::StampTimes); ++Beat)
		{
			auto* Attacker = SpawnAttacker();
			Attacker->BeginStompSweep(nullptr);
			const int32 Side = Beat == 1 ? 0 : 1;
			if (Beat > 0) Attacker->UpdateSlam(static_cast<float>(Sweep::StampTimes[Beat - 1] + 0.01));
			const FVector Out = Attacker->GetActorRightVector() * (Side == 1 ? 110.0 : -110.0);
			CheckStrike(*FString::Printf(TEXT("Sweep stamp %d"), Beat + 1), Attacker, Attacker->ComboContacts[Side] + Out,
				Sweep::StampTimes[Beat] - Attacker->SlamElapsed);
		}
		{
			auto* Attacker = SpawnAttacker();
			Attacker->BeginBulldozer(nullptr);
			Attacker->UpdateSlam(Attacker->BulldozerWindupTime);
			const float ToImpact = Attacker->BulldozerPushTime + Attacker->BulldozerGatherTime + Attacker->BulldozerStrikeTime;
			Attacker->UpdateSlam(ToImpact - 0.04f);
			FVector Bar[2];
			Attacker->GetBulldozerFootprint(Bar);
			CheckStrike(TEXT("Crossed arm slam"), Attacker, (Bar[0] + Bar[1]) * 0.5, 0.04f);
		}
		{
			auto* Attacker = SpawnAttacker();
			Attacker->BeginSlam(Attacker);
			const FVector Forward = Attacker->GetActorForwardVector();
			const FVector Origin = Attacker->GetActorLocation();
			FVector Baked[4];
			TestTrue(TEXT("Sample the jump clip's landing toes while the displayed pose is still crouched"),
				Attacker->GetLandingFootprint(Baked) && FVector::DotProduct(Baked[0] - Origin, Forward) > 410.0);
			CheckStrike(TEXT("Baked jump front edge"), Attacker, Origin + Forward * 475.0,
				Attacker->SlamCrouchTime + Attacker->SlamAirTime);
		}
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
		const double StandingHurtboxCenter = Sliding->Hurtbox->GetComponentLocation().Z - Sliding->GetActorLocation().Z;
		Sliding->Landed(FHitResult());
		TestTrue(TEXT("The inverted Betty starts the full fuse on landing"), FMath::IsNearlyEqual(World->GetTimerManager().GetTimerRemaining(Sliding->KnockFuseTimer), 10.0f, 0.01f));
		TestTrue(TEXT("An inverted Betty retains a targetable body hurtbox"), Sliding->Hurtbox->GetCollisionEnabled() == ECollisionEnabled::QueryOnly
			&& Sliding->Hurtbox->GetAttachParent() == Sliding->GetMesh() && Sliding->Hurtbox->GetAttachSocketName() == TEXT("body"));
		// A slash from above must still reach it: the inverted Betty's hurtbox stands upright at the standing box's height.
		TestTrue(TEXT("The inverted Betty's hurtbox stands upright"), Sliding->Hurtbox->GetUpVector().Z > 0.99);
		TestTrue(TEXT("The inverted Betty's hurtbox keeps the standing box's height"), FMath::IsNearlyEqual(
			Sliding->Hurtbox->GetComponentLocation().Z - Sliding->GetActorLocation().Z, StandingHurtboxCenter, 1.0));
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
		{
			// The push follows the hitter's facing (not the hit direction), with a +-22.5 degree assist toward the MULE's front feet.
			const FVector SlideRestore = Sliding->GetActorLocation();
			FVector AimLeft, AimRight;
			TestTrue(TEXT("The aim probe has front feet to aim at"), LandingProbe->GetBettySlideTarget(AimLeft, AimRight));
			const FVector AimFeet = (AimLeft + AimRight) * 0.5;
			const FVector BodyOffset = Sliding->GetPrimedLocation() - Sliding->GetActorLocation();
			const FVector BettyAt = AimFeet + LandingProbe->GetActorForwardVector().GetSafeNormal2D() * 500.0 - BodyOffset;
			Sliding->SetActorLocation(FVector(BettyAt.X, BettyAt.Y, SlideRestore.Z));
			const FVector ToFeet = (AimFeet - Sliding->GetPrimedLocation()).GetSafeNormal2D();
			ATerCharacter* Pusher = World->SpawnActor<ATerCharacter>();
			auto PushAt = [&](const double YawOffset)
			{
				Pusher->SetActorRotation(FRotator(0.0, ToFeet.Rotation().Yaw + YawOffset, 0.0));
				return !Sliding->bSlideContactPending && Sliding->HandleCombatHit(-Pusher->GetActorForwardVector(), Pusher);
			};
			TestTrue(TEXT("Facing 15 degrees off the MULE's feet is assisted onto them, ignoring the hit direction"),
				PushAt(15.0) && Sliding->SlideDirection.Equals(ToFeet, 0.01));
			TestTrue(TEXT("Facing 30 degrees off the MULE's feet pushes straight along the facing"),
				PushAt(30.0) && Sliding->SlideDirection.Equals(Pusher->GetActorForwardVector().GetSafeNormal2D(), 0.01));
			Pusher->Destroy();
			Sliding->SetActorLocation(SlideRestore);
		}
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
		// Let this probe take HP damage (as AimProbe does), and clear the ground hit's self-sourced attacker (in play it is the player).
		LandingProbe->Combat->InitializeWithAbilitySystem(LandingProbe->AbilitySystem);
		LandingProbe->DamageReceiver->InitializeWithAbilitySystem(LandingProbe->AbilitySystem);
		LandingProbe->AbilitySystem->SetNumericAttributeBase(UTerEnemyAttributeSet::GetMaxHealthAttribute(), 10000);
		LandingProbe->AbilitySystem->SetNumericAttributeBase(UTerEnemyAttributeSet::GetHealthAttribute(), 10000);
		Sliding->LastAttacker.Reset();
		const float ArmorRatioBeforeSlide = Shared.CurrentArmor / Shared.MaxArmor;
		TestTrue(TEXT("A warmed slide through the gap detonates even when both endpoints miss"),
			LandingProbe->TryHitSlidingBetty(Sliding, Front - FVector(200, 0, 0), Front + FVector(200, 0, 0)));
		// While any armor is left the MULE takes a flat ArmoredHealthDamageMultiplier of the HP damage, however little armor remains.
		TestEqual(FString::Printf(TEXT("A sliding Betty deals its impact damage once, reduced by the flat armored rate (armor %.2f before)"), ArmorRatioBeforeSlide),
			10000.0f - LandingProbe->Attributes->GetHealth(), LandingProbe->BettyImpactDamage * LandingProbe->ArmoredHealthDamageMultiplier, 1.0f);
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
			LandingProbe->SelectErrorBetties(true);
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
			LandingProbe->SelectErrorBetties(true);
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
			// Execution is switched off by default; these probes exercise the execution flow itself.
			Carrier->bExecutionEnabled = true;
			return Carrier;
		};
		ATerCharacter* Executor = World->SpawnActor<ATerCharacter>();
		{
			// Off by default: neither F, a jump attack, nor the execution ability can start an execution.
			TestFalse(TEXT("Execution is off by default"), MuleBP->GetDefaultObject<ATerMuleCarrier>()->bExecutionEnabled);
			ATerMuleCarrier* Disabled = SpawnGroggy(FVector(0, 18000, 180));
			Disabled->bExecutionEnabled = false;
			Disabled->UpdateBodyPresentation(Disabled->RearDuration + 1.2f);
			Executor->SetActorLocation(Disabled->GetActorLocation() + Disabled->GetActorForwardVector() * 250.0);
			TestFalse(TEXT("With execution off, F does not offer an execution"), Disabled->CanInteract_Implementation(Executor));
			TestFalse(TEXT("With execution off, a jump attack does not enter an execution"), Disabled->IsInExecutionWindow(true));
			TestFalse(TEXT("With execution off, the execution ability is refused"), Disabled->CanBeExecuted(Executor));
			Disabled->Destroy();
		}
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
	{
		// Normal hits break only a fraction of the armor; that multiplier leaves their health damage unchanged.
		const float ArmorScale = WeakPointProbe->DamageReceiver->HitArmorDamageMultiplier;
		TestTrue(TEXT("Normal hits only chip the MULE armor"), ArmorScale > 0.0f && ArmorScale < 1.0f);
		SwordHit.HitResult.Component = WeakPointProbe->BodyHurtbox.Get();
		auto HitOnce = [&](float& OutArmorLoss, float& OutHealthLoss)
		{
			WeakPointProbe->Armor->RestoreArmorEntry(TEXT("MuleArmor"));
			WeakPointProbe->AbilitySystem->SetNumericAttributeBase(UTerEnemyAttributeSet::GetHealthAttribute(), 10000);
			FTerCombatHitDispatcher::Dispatch(SwordHit);
			WeakPointProbe->Armor->GetArmorEntryState(TEXT("MuleArmor"), FrontState);
			OutArmorLoss = FrontState.MaxArmor - FrontState.CurrentArmor;
			OutHealthLoss = 10000.0f - WeakPointProbe->Attributes->GetHealth();
		};
		float ScaledArmorLoss = 0, ScaledHealthLoss = 0, FullArmorLoss = 0, FullHealthLoss = 0;
		HitOnce(ScaledArmorLoss, ScaledHealthLoss);
		WeakPointProbe->DamageReceiver->HitArmorDamageMultiplier = 1.0f;
		HitOnce(FullArmorLoss, FullHealthLoss);
		WeakPointProbe->DamageReceiver->HitArmorDamageMultiplier = ArmorScale;
		AddInfo(FString::Printf(TEXT("One 250 hit: armor -%.2f (unscaled -%.2f), health -%.2f (unscaled -%.2f)"),
			ScaledArmorLoss, FullArmorLoss, ScaledHealthLoss, FullHealthLoss));
		TestTrue(TEXT("A normal hit breaks armor by its damage times the multiplier"), FullArmorLoss > 0.0f
			&& FMath::IsNearlyEqual(ScaledArmorLoss, FullArmorLoss * ArmorScale, 0.01f));
		TestTrue(TEXT("The armor multiplier leaves the health damage unchanged"), ScaledHealthLoss > 0.0f
			&& FMath::IsNearlyEqual(ScaledHealthLoss, FullHealthLoss, 0.01f));
		TestTrue(TEXT("Armor reduces the health damage by a flat 35 percent"), WeakPointProbe->ArmoredHealthDamageMultiplier == 0.65f
			&& FMath::IsNearlyEqual(ScaledHealthLoss, 250.0f * 0.65f, 0.01f) && FMath::IsNearlyEqual(ScaledArmorLoss, 250.0f * 0.3f, 0.01f));
		{
			// An armor-only follow-up of the same swing carries the damage the swing stored. Follow-ups skip whole-body armor in the
			// shared system, so as before they neither break the MULE armor nor deal HP damage.
			WeakPointProbe->Armor->RestoreArmorEntry(TEXT("MuleArmor"));
			WeakPointProbe->AbilitySystem->SetNumericAttributeBase(UTerEnemyAttributeSet::GetHealthAttribute(), 10000);
			FTerCombatHitDispatchParams Swung = SwordHit;
			Swung.SwingTargetState = MakeShared<FTerCombatSwingTargetState>();
			FTerCombatHitDispatcher::Dispatch(Swung);
			const float StoredArmorDamage = Swung.SwingTargetState->ArmorDamage;
			FTerCombatHitDispatchParams FollowUp = SwordHit;
			FollowUp.bArmorOnly = true;
			FollowUp.SwingTargetState = MakeShared<FTerCombatSwingTargetState>();
			FollowUp.SwingTargetState->ArmorDamage = StoredArmorDamage;
			FollowUp.SwingTargetState->bHasArmorDamage = true;
			WeakPointProbe->Armor->RestoreArmorEntry(TEXT("MuleArmor"));
			WeakPointProbe->AbilitySystem->SetNumericAttributeBase(UTerEnemyAttributeSet::GetHealthAttribute(), 10000);
			FTerCombatHitDispatcher::Dispatch(FollowUp);
			WeakPointProbe->Armor->GetArmorEntryState(TEXT("MuleArmor"), FrontState);
			TestTrue(FString::Printf(TEXT("An armor-only follow-up still leaves the whole-body armor and HP alone (stored %.2f, armor -%.2f)"),
				StoredArmorDamage, FrontState.MaxArmor - FrontState.CurrentArmor),
				FMath::IsNearlyEqual(StoredArmorDamage, 250.0f * 0.65f, 0.01f) && FrontState.CurrentArmor == FrontState.MaxArmor
				&& WeakPointProbe->Attributes->GetHealth() == 10000.0f);
			// A sliver of armor left still gets the full flat reduction; the hit that breaks it too. With no armor the hit is full.
			WeakPointProbe->Armor->RestoreArmorEntry(TEXT("MuleArmor"));
			WeakPointProbe->Armor->ResolveArmorHit(WeakPointProbe->LegHurtboxes[0], FrontState.MaxArmor * 0.99f);
			WeakPointProbe->AbilitySystem->SetNumericAttributeBase(UTerEnemyAttributeSet::GetHealthAttribute(), 10000);
			FTerCombatHitDispatcher::Dispatch(SwordHit);
			WeakPointProbe->Armor->GetArmorEntryState(TEXT("MuleArmor"), FrontState);
			TestTrue(FString::Printf(TEXT("With 1 percent armor left a hit takes the same 0.65 x D and breaks the armor (HP -%.2f)"),
				10000.0f - WeakPointProbe->Attributes->GetHealth()),
				FMath::IsNearlyEqual(10000.0f - WeakPointProbe->Attributes->GetHealth(), 250.0f * 0.65f, 0.01f) && FrontState.CurrentArmor <= 0.0f);
			WeakPointProbe->AbilitySystem->SetNumericAttributeBase(UTerEnemyAttributeSet::GetHealthAttribute(), 10000);
			FTerCombatHitDispatcher::Dispatch(SwordHit);
			TestEqual(TEXT("With the armor gone a hit takes its full damage"), 10000.0f - WeakPointProbe->Attributes->GetHealth(), 250.0f, 0.01f);
			TestTrue(TEXT("The MULE keeps its own armor definition outside the hit"),
				WeakPointProbe->Armor->ArmorEntries[0].MaxDamageReduction == 0.7f);
		}
		WeakPointProbe->Armor->RestoreArmorEntry(TEXT("MuleArmor"));
		WeakPointProbe->AbilitySystem->SetNumericAttributeBase(UTerEnemyAttributeSet::GetHealthAttribute(), 10000);
		// A Betty impact: HP damage reduced by the flat armored rate (armor left before the hit), then one 33.4 percent gauge hit.
		const FVector ImpactAt = WeakPointProbe->LegHurtboxes[0]->GetComponentLocation();
		WeakPointProbe->ApplyTrapImpact(ImpactAt, ImpactAt, 2000.0f, 0, Other->GetAbilitySystemComponent(), Other, true);
		WeakPointProbe->Armor->GetArmorEntryState(TEXT("MuleArmor"), FrontState);
		TestEqual(TEXT("A Betty impact uses the MULE's own Betty damage, reduced by the flat armored rate"),
			10000.0f - WeakPointProbe->Attributes->GetHealth(), WeakPointProbe->BettyImpactDamage * WeakPointProbe->ArmoredHealthDamageMultiplier, 0.5f);
		TestTrue(TEXT("A Betty impact also takes a third of the armor gauge"), FMath::IsNearlyEqual(FrontState.CurrentArmor, FrontState.MaxArmor * 0.666f, 0.01f));
		WeakPointProbe->Armor->RestoreArmorEntry(TEXT("MuleArmor"));
		WeakPointProbe->AbilitySystem->SetNumericAttributeBase(UTerEnemyAttributeSet::GetHealthAttribute(), 10000);
	}
	{
		// Check both combat routes and the cheats against the same armor-break health target.
		auto SpawnBalanceProbe = [&](const FVector& At)
		{
			ATerMuleCarrier* Probe = World->SpawnActor<ATerMuleCarrier>(MuleBP, At, FRotator::ZeroRotator);
			Probe->AbilitySystem->AddAttributeSetSubobject(Probe->Attributes.Get());
			Probe->AbilitySystem->InitAbilityActorInfo(Probe, Probe);
			Probe->AbilitySystem->SetNumericAttributeBase(UTerEnemyAttributeSet::GetMaxHealthAttribute(), Probe->InitialHealth);
			Probe->AbilitySystem->SetNumericAttributeBase(UTerEnemyAttributeSet::GetHealthAttribute(), Probe->InitialHealth);
			Probe->Combat->InitializeWithAbilitySystem(Probe->AbilitySystem);
			Probe->DamageReceiver->InitializeWithAbilitySystem(Probe->AbilitySystem);
			Probe->Armor->RestoreArmor();
			return Probe;
		};
		ATerMuleCarrier* BettyOnly = SpawnBalanceProbe(FVector(0, -20000, 180));
		for (int32 Impact = 0; Impact < 3; ++Impact)
		{
			const FVector At = BettyOnly->LegHurtboxes[0]->GetComponentLocation();
			BettyOnly->ApplyTrapImpact(At, At, 2000.0f, 0, Other->GetAbilitySystemComponent(), Other, true);
		}
		FBossArmorEntryState BalanceArmor;
		BettyOnly->Armor->GetArmorEntryState(TEXT("MuleArmor"), BalanceArmor);
		const float BettyLeft = BettyOnly->Attributes->GetHealth() / BettyOnly->InitialHealth;
		TestTrue(FString::Printf(TEXT("Three Betty impacts alone break the armor and leave about 40 percent HP (%.3f)"), BettyLeft),
			BalanceArmor.CurrentArmor <= 0.0f && FMath::IsNearlyEqual(BettyLeft, 0.4f, 0.001f));
		ATerMuleCarrier* SwordOnly = SpawnBalanceProbe(FVector(0, -22000, 180));
		FTerCombatHitDispatchParams Swing = SwordHit;
		Swing.Target = SwordOnly;
		Swing.HitResult.Component = SwordOnly->BodyHurtbox.Get();
		int32 Swings = 0;
		for (; Swings < 500; ++Swings)
		{
			SwordOnly->Armor->GetArmorEntryState(TEXT("MuleArmor"), BalanceArmor);
			if (BalanceArmor.CurrentArmor <= 0.0f) break;
			FTerCombatHitDispatcher::Dispatch(Swing);
		}
		const float SwordLeft = SwordOnly->Attributes->GetHealth() / SwordOnly->InitialHealth;
		TestTrue(FString::Printf(TEXT("Normal hits alone leave about 40 percent HP when the armor breaks (%.3f after %d hits)"), SwordLeft, Swings),
			BalanceArmor.CurrentArmor <= 0.0f && FMath::IsNearlyEqual(SwordLeft, 0.4f, 0.01f));
		for (const bool bFullHealth : {true, false})
		{
			for (const bool bBothLegsCheat : {true, false})
			{
				ATerMuleCarrier* Cheat = SpawnBalanceProbe(FVector(0, -26000, 180));
				if (!bFullHealth) Cheat->AbilitySystem->SetNumericAttributeBase(UTerEnemyAttributeSet::GetHealthAttribute(), 1000.f);
				if (bBothLegsCheat) Cheat->BreakFrontLegArmorForCheat();
				else Cheat->BreakFrontLegForCheat(1);
				TestTrue(TEXT("Both armor cheats collapse the MULE and cap health at 40 percent without healing"),
					Cheat->IsDowned() && FMath::IsNearlyEqual(Cheat->Attributes->GetHealth(),
						bFullHealth ? Cheat->InitialHealth * 0.4f : 1000.f, 0.01f));
				Cheat->Destroy();
			}
		}
		{
			// The MULE stepping on an overturned Betty itself takes the same impact: HP (reduced by the armor before the hit) and a third of the gauge.
			ATerMuleCarrier* Crusher = SpawnBalanceProbe(FVector(0, -24000, 180));
			const FVector Toe = Crusher->GetMesh()->GetSocketLocation(TEXT("Leg_FL_Lower02"));
			FActorSpawnParameters BettyParams;
			BettyParams.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
			ATerSilkTrapBouncingBetty* Crushed = World->SpawnActor<ATerSilkTrapBouncingBetty>(Crusher->BouncingBettyClass, Toe, FRotator::ZeroRotator, BettyParams);
			if (TestNotNull(TEXT("A Betty to crush"), Crushed))
			{
				Crushed->SetErrorBetty(true);
				Crushed->EnterOverturned(false);
				Crushed->SetActorLocation(Crushed->GetActorLocation() + (Toe - Crushed->GetPrimedLocation()));
				const float HealthBefore = Crusher->Attributes->GetHealth();
				TestTrue(TEXT("The MULE crushes the overturned Betty under its toe"), Crusher->TryCrushPrimedBetty(Crushed));
				Crusher->Armor->GetArmorEntryState(TEXT("MuleArmor"), BalanceArmor);
				TestEqual(TEXT("Stepping on a Betty deals the MULE's Betty impact damage reduced by the flat armored rate"),
					HealthBefore - Crusher->Attributes->GetHealth(), Crusher->BettyImpactDamage * Crusher->ArmoredHealthDamageMultiplier, 1.0f);
				TestTrue(TEXT("Stepping on a Betty also takes a third of the armor gauge"),
					FMath::IsNearlyEqual(BalanceArmor.CurrentArmor, BalanceArmor.MaxArmor * 0.666f, 0.01f));
				TestTrue(TEXT("The crushed Betty is spent"), Crushed->GetTrapState() == ETerSilkTrapState::Dead);
			}
			Crusher->Destroy();
		}
		BettyOnly->Destroy();
		SwordOnly->Destroy();
	}
	const float SwordArmorLoss = 1000.0f * WeakPointProbe->DamageReceiver->HitArmorDamageMultiplier;
	const float HealthBeforeSword = WeakPointProbe->Attributes->GetHealth();
	for (int32 Index = 0; Index < 4; ++Index)
	{
		SwordHit.HitResult.Component = Index % 2 == 0 ? WeakPointProbe->BodyHurtbox.Get() : WeakPointProbe->LegHurtboxes[1].Get();
		FTerCombatHitDispatcher::Dispatch(SwordHit);
	}
	WeakPointProbe->Armor->GetArmorEntryState(TEXT("MuleArmor"), FrontState);
	TestTrue(TEXT("Body and leg attacks consume the same whole-body armor gauge"), FMath::IsNearlyEqual(FrontState.CurrentArmor, 5000.0f - SwordArmorLoss, 0.01f));
	TestTrue(TEXT("Normal attacks still damage health"), WeakPointProbe->Attributes->GetHealth() < HealthBeforeSword);
	{
		FTerCombatHitDispatchParams FollowUp = SwordHit;
		FollowUp.bArmorOnly = true; FollowUp.SwingTargetState = MakeShared<FTerCombatSwingTargetState>();
		FollowUp.SwingTargetState->ArmorDamage = 500.0f; FollowUp.SwingTargetState->bHasArmorDamage = true;
		FTerCombatHitDispatcher::Dispatch(FollowUp);
		FollowUp.HitResult.Component = WeakPointProbe->LegHurtboxes[0];
		FTerCombatHitDispatcher::Dispatch(FollowUp);
		WeakPointProbe->Armor->GetArmorEntryState(TEXT("MuleArmor"), FrontState);
		TestTrue(TEXT("One swing spanning both legs consumes shared armor only once"), FMath::IsNearlyEqual(FrontState.CurrentArmor, 5000.0f - SwordArmorLoss, 0.01f));
	}
	WeakPointProbe->BreakFrontLegForCheat(1);
	TestTrue(TEXT("Both broken front legs cause collapse"), WeakPointProbe->IsDowned() && !WeakPointProbe->IsDestroyed());
	WeakPointProbe->bExecutionEnabled = true;  // exercises the (switched-off) execution flow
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
	Launcher->NextBulldozerTime = World->GetTimeSeconds() + 100;
	{
		FScopedCVar<int32> LegacyAttacks(TEXT("Ter.Mule.LegacyAttacks"), 1);
		Launcher->Tick(0.1f);
		TestTrue(TEXT("Enabling legacy attacks restores the stationary two-foot stomp"), Launcher->SlamPhase == ETerMuleSlamPhase::StompRaise);
	}
	Launcher->CancelSlam();
	FScopedCVar<int32> NoLegacyAttacks(TEXT("Ter.Mule.LegacyAttacks"), 0);
	Launcher->LastMeleeAttack = ETerMuleSlamPhase::None;
	Launcher->NextStompTime = World->GetTimeSeconds();
	Launcher->Tick(0.1f);
	TestTrue(TEXT("With the bulldozer cooling down the first close attack is the combo"), Launcher->SlamPhase == ETerMuleSlamPhase::ComboStomp);
	{
		FRigUnit_MuleComboStompFoot Arm;
		Arm.bRight = true;
		FControlRigExecuteContext Context;
		auto HeightAt = [&](double Time)
		{
			Arm.Time = Time;
			Arm.Execute(Context);
			return Arm.Result.GetLocation().Z;
		};
		TestEqual(TEXT("The opening right arm is halfway up in the windup"), HeightAt(0.380), 170.0, 0.01);
		TestEqual(TEXT("The right hand is high and drawn behind the shoulder"), HeightAt(0.655), 340.0, 0.01);
		TestTrue(TEXT("The opening backhand clears the attack line"), Arm.Result.GetLocation().X < -100.0 && Arm.Result.GetLocation().Y < -60.0);
		TestEqual(TEXT("The opening strike lands on its hit frame"), HeightAt(0.845), 0.0, 0.01);
		namespace Combo = Ter::MuleRig::ComboStomp;
		Arm.Contact = FVector(-82.0, 336.0, 0.0);
		HeightAt(Combo::ImpactTimes[1] - 0.155);
		TestTrue(TEXT("The right toe still carries the chassis at the left apex"), Arm.Result.GetLocation().Equals(Arm.Contact));
		Arm.bRight = false;
		TestEqual(TEXT("The left hand rises above three metres"), HeightAt(Combo::ImpactTimes[1] - 0.155), 310.0, 0.01);
		TestTrue(TEXT("The chassis catches the first hit then drives up into the second"),
			Combo::BodyPose(Combo::FirstImpact + 0.105).GetLocation().Z < -20.0
			&& Combo::BodyPose(Combo::ImpactTimes[1] - 0.22).GetLocation().Z > 15.0);
		Arm.bRight = true;
		const double Hang = Combo::HeavyImpact - 0.28;
		const double Drive = Combo::HeavyImpact - 0.22;
		const double RisingHeight = HeightAt(Hang);
		TestTrue(TEXT("The finishing wrist keeps climbing into the reversal"), HeightAt(Drive) > RisingHeight + 40.0);
		TestEqual(TEXT("The finishing wrist reaches its full extension"), HeightAt(Drive), 525.0, 0.01);
		TestEqual(TEXT("The buried toe holds under tension"), HeightAt(Combo::HeavyImpact + 1.55), -28.0, 0.01);
		TestTrue(TEXT("The released toe kicks high off the ground"), HeightAt(Combo::HeavyImpact + 1.81) > 165.0);
		TestTrue(TEXT("The chassis leads the finishing arm into the strike"),
			Combo::BodyPose(Drive).GetLocation().Y > Combo::BodyPose(Hang).GetLocation().Y + 3.0);
		for (int32 Beat = 0; Beat <= Combo::Finisher; ++Beat)
		{
			const int32 Free = Combo::IsRight(Beat) ? 2 : 3;
			const double Time = Combo::ImpactTimes[Beat] - 0.21;
			TestTrue(TEXT("One hind leg drives while the other folds back"), Combo::RearFootOffset(Free, Time).Z > 55.0
				&& Combo::RearFootOffset(5 - Free, Time).IsNearlyZero());
			TestTrue(TEXT("The hind toe replants before contact"), Combo::RearFootOffset(Free, Combo::ImpactTimes[Beat] - 0.02).IsNearlyZero());
		}
	}
	Launcher->CancelSlam();
	Launcher->NextStompTime = World->GetTimeSeconds();
	Launcher->Tick(0.1f);
	TestTrue(TEXT("The combo leads into the sweep"), Launcher->SlamPhase == ETerMuleSlamPhase::StompSweep);
	{
		namespace Sweep = Ter::MuleRig::Sweep;
		namespace Combo = Ter::MuleRig::ComboStomp;
		TestTrue(TEXT("The sweep pauses after the first stamp, then uses the combo's fast interval"),
			FMath::IsNearlyEqual(Sweep::StampTimes[1] - Sweep::StampTimes[0], 0.77) &&
			FMath::IsNearlyEqual(Sweep::LastStamp - Sweep::StampTimes[1], 0.50));
		const double Apex[] = {Combo::FirstImpact - 0.19, Sweep::StampTimes[1] - 0.155,
			Sweep::StampTimes[1] + 0.50 * (Combo::FirstImpact - 0.19) / Combo::FirstImpact};
		FControlRigExecuteContext Context;
		for (int32 Beat = 0; Beat < UE_ARRAY_COUNT(Apex); ++Beat)
		{
			FRigUnit_MuleComboStompFoot Arm;
			Arm.bRight = Beat != 1;
			Arm.Contact = FVector(Arm.bRight ? -82.0 : 82.0, 336.0, 4.0);
			Arm.SweepTime = Apex[Beat];
			Arm.Execute(Context);
			const FVector Raised = Arm.Result.GetLocation();
			Arm.SweepTime = -1.0;
			Arm.Time = Arm.bRight ? Combo::FirstImpact - 0.19 : Combo::ImpactTimes[1] - 0.155;
			Arm.Execute(Context);
			TestTrue(TEXT("The sweep borrows the regular hand arc at each apex"), Arm.Result.GetLocation().Equals(Raised, 0.001));
			Arm.Time = -1.0;
			Arm.SweepTime = Sweep::StampTimes[Beat];
			Arm.Execute(Context);
			TestTrue(TEXT("Each sweep stamp lands at the same contact used for damage"), Arm.Result.GetLocation().Equals(Arm.Contact, 0.001));
		}
		TestEqual(TEXT("All three stamps finish before the forward lunge"), Sweep::Travel(Sweep::LastStamp), 0.0);
	}
	Launcher->CancelSlam();
	Launcher->NextStompTime = World->GetTimeSeconds();
	Launcher->Tick(0.1f);
	TestTrue(TEXT("The next close attack uses the independent heavy plant"), Launcher->SlamPhase == ETerMuleSlamPhase::HeavyPlant);
	const FVector HeavyPlantOrigin = Launcher->GetActorLocation();
	namespace HeavyPlant = Ter::MuleRig::HeavyPlant;
	TestTrue(TEXT("The first head light is on when the heavy plant starts bracing"),
		Launcher->AttackWarningLit == 1 && Launcher->AttackWarningComponents.IsValidIndex(0)
		&& Launcher->AttackWarningComponents[0]->IsActive());
	const float BeforeLift = static_cast<float>(HeavyPlant::Loaded / HeavyPlant::PlayRate) - 0.01f;
	Launcher->UpdateSlam(BeforeLift);
	TestEqual(TEXT("The head lights have all flashed before the chassis starts rising"),
		Launcher->AttackWarningLit, Launcher->AttackWarningPoints.Num());
	Launcher->UpdateSlam(static_cast<float>(HeavyPlant::ApexPlayback / HeavyPlant::PlayRate) - BeforeLift);
	Launcher->UpdateBodyPresentation(0.0f);
	TestEqual(TEXT("The heavy plant reaches its authored apex at the scaled game time"),
		HeavyPlant::MotionTime(Launcher->SlamElapsed), HeavyPlant::Apex, 0.00001);
	TestTrue(TEXT("The heavy plant rears over its rear support without using the legacy foot lift"),
		Launcher->BodyPresentation.GetLocation().Y < -40.0 && Launcher->RigFrontLift == 0.0 && Launcher->RigStompClosure == 0.0);
	Launcher->UpdateSlam(static_cast<float>((HeavyPlant::End - HeavyPlant::Apex + HeavyPlant::ApexExtension) / HeavyPlant::PlayRate) + 0.01f);
	TestTrue(TEXT("The heavy plant ends in place even when a tick spans touchdown and recovery"),
		Launcher->SlamPhase == ETerMuleSlamPhase::None && Launcher->GetActorLocation().Equals(HeavyPlantOrigin));
	{
		// A target far off to one side: a small twist while the front toes push off, then an eased turn up to the cap
		// that settles just past the apex, about the planted hind feet and without walking or holding the apex.
		const FTransform ChaseStart = Launcher->GetActorTransform();
		const FVector HindRest = (Ter::MuleRig::GetToeTipRest(2) + Ter::MuleRig::GetToeTipRest(3)) * 0.5;
		const FVector HindPivot = Launcher->ProceduralRig->GetComponentTransform().TransformPosition(HindRest);
		const FVector PlayerStart = Player->GetActorLocation();
		Player->SetActorLocation(Launcher->GetActorLocation()
			+ Launcher->GetActorForwardVector().GetSafeNormal2D().RotateAngleAxis(120.0, FVector::UpVector) * 900.0 + FVector(0, 0, 100));
		const double StartYaw = Launcher->GetActorRotation().Yaw;
		auto Turned = [&] { return FMath::FindDeltaAngleDegrees(StartYaw, Launcher->GetActorRotation().Yaw); };
		Launcher->BeginHeavyPlant(Player);
		Launcher->UpdateSlam(BeforeLift);
		TestEqual(TEXT("The heavy plant does not turn while it loads its front legs"), Launcher->GetActorRotation().Yaw, StartYaw, 0.001);
		int32 Frames = 0;
		while (HeavyPlant::MotionTime(Launcher->SlamElapsed) < HeavyPlant::FrontPushEnd && Frames++ < 240) Launcher->UpdateSlam(1.0f / 60.0f);
		TestTrue(FString::Printf(TEXT("The push-off starts a small twist toward the target (%.2f deg)"), Turned()),
			Turned() > 0.5 && Turned() <= Launcher->HeavyPlantPushTurn + 0.01);
		const double FollowThroughEnd = HeavyPlant::ApexPlayback + HeavyPlant::AimFollowThrough * HeavyPlant::PlayRate;
		while (Launcher->SlamElapsed < FollowThroughEnd && Frames++ < 240) Launcher->UpdateSlam(1.0f / 60.0f);
		TestTrue(FString::Printf(TEXT("The reared MULE turns most of the way to its cap and no further (%.2f deg)"), Turned()),
			Turned() >= 45.0 && Turned() <= Launcher->HeavyPlantMaxTurn + 0.01);
		TestTrue(TEXT("The turn swings about the planted hind feet instead of walking forward"),
			FVector::Dist2D(Launcher->ProceduralRig->GetComponentTransform().TransformPosition(HindRest), HindPivot) < 5.0);
		TestTrue(TEXT("The turn settles on the authored schedule without holding the apex"),
			Frames <= FMath::CeilToInt(FollowThroughEnd / HeavyPlant::PlayRate * 60.0) + 1);
		const double AimedYaw = Launcher->GetActorRotation().Yaw;
		Launcher->UpdateSlam(static_cast<float>((HeavyPlant::End - HeavyPlant::Apex + HeavyPlant::ApexExtension) / HeavyPlant::PlayRate) + 0.01f);
		TestTrue(TEXT("The aimed heavy plant falls without turning further and finishes"),
			Launcher->SlamPhase == ETerMuleSlamPhase::None && FMath::IsNearlyEqual(Launcher->GetActorRotation().Yaw, AimedYaw, 0.001));
		Launcher->SetActorTransform(ChaseStart);
		Player->SetActorLocation(PlayerStart);
	}
	Launcher->AttackIdleUntil = Launcher->NextStompTime = Launcher->NextBulldozerTime = World->GetTimeSeconds();
	FVector BulldozerFeet[2];
	Launcher->GetBulldozerFootprint(BulldozerFeet);
	Player->SetActorLocation((BulldozerFeet[0] + BulldozerFeet[1]) * 0.5 + FVector(0, 0, 100));
	Launcher->Tick(0.1f);
	TestTrue(TEXT("An available bulldozer starts its own gather state rather than the existing stomp"),
		Launcher->SlamPhase == ETerMuleSlamPhase::BulldozerWindup && Launcher->RigStompClosure == 0.0);
	Launcher->CancelSlam();
	Launcher->ConsumeMovementInputVector();
	Launcher->NextStompTime = World->GetTimeSeconds() + 100;
	Player->SetActorLocation(FVector(0, 1500, 100));
	Launcher->Tick(0.1f);
	TestTrue(TEXT("A turn follows the configured speed over a tenth of a second"),
		FMath::IsNearlyEqual(Launcher->GetActorRotation().Yaw, Launcher->TurnSpeed * 0.1, 0.01));
	Launcher->ConsumeMovementInputVector();
	Launcher->SetActorRotation(FRotator::ZeroRotator);
	Launcher->NextSlamTime = World->GetTimeSeconds();
	Player->SetActorLocation(FVector(500, 0, 100));
	Launcher->Tick(0.1f);
	TestTrue(TEXT("Five metres is approach range even while melee is on cooldown"), Launcher->SlamPhase == ETerMuleSlamPhase::None);
	Player->SetActorLocation(FVector(1100, 0, 100));
	Launcher->Tick(0.1f);
	TestTrue(TEXT("A facing player at range triggers a jump with legacy attacks disabled"), Launcher->SlamPhase == ETerMuleSlamPhase::Crouch);
	Launcher->CancelSlam();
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
	{
		// First-wave sampling: with mines already laid, candidates would prefer the remaining gaps instead.
		const TArray<TWeakObjectPtr<ATerSilkTrap>> SavedTraps = Launcher->LiveTraps;
		Launcher->LiveTraps.Reset();
		for (int32 Index = 0; Index < 64; ++Index)
		{
			const FVector Local = Launcher->GetActorTransform().InverseTransformPosition(Launcher->GetMineLandingCandidate());
			TestTrue(TEXT("The annulus remains centered on MULE regardless of heading and player position"),
				Local.Size2D() >= Launcher->MineScatterInnerRadius - 0.01 && Local.Size2D() <= Launcher->MineScatterOuterRadius + 0.01);
			bReachedBehind |= Local.X < -100;
			bReachedAhead |= Local.X > 100;
		}
		Launcher->LiveTraps = SavedTraps;
	}
	TestTrue(TEXT("Mines scatter both ahead of and behind MULE"), bReachedBehind && bReachedAhead);
	{
		// Distance-uniform radius: as many mines fall inside the middle radius as outside it (area-uniform puts about a third inside).
		const TArray<FVector> SavedLandings = Launcher->PendingMineLandings;
		Launcher->PendingMineLandings.Reset();
		// Sample the first-wave distribution: with mines already laid, candidates prefer the empty gaps instead.
		const TArray<TWeakObjectPtr<ATerSilkTrap>> SavedTraps = Launcher->LiveTraps;
		Launcher->LiveTraps.Reset();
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
		Launcher->LiveTraps = SavedTraps;
	}
	Launcher->SetActorRotation(FRotator::ZeroRotator);
	Player->SetActorLocation(FVector(1500, 0, 100));
	Launcher->UpdateDeployment(Launcher->MineRecoveryTime + 0.01f);
	TestTrue(TEXT("A default mine wave ends without a melee spider windup"), Launcher->GetDeploymentPhase() == ETerMuleDeploymentPhase::Idle);
	const int32 DefaultMines = Launcher->MineCount;
	TestTrue(TEXT("The MULE Blueprint launches 14 mines: 3 error Bettys and 11 normal ones"),
		MuleBP->GetDefaultObject<ATerMuleCarrier>()->MineCount == 14 && MuleBP->GetDefaultObject<ATerMuleCarrier>()->ErrorBettyCount == 3);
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
	// The tumbling error Betty is picked at random and lands inverted by design; check a plain folded mine.
	ATerSilkTrap* FlyingMine = nullptr;
	for (const TWeakObjectPtr<ATerSilkTrap>& Trap : Launcher->LiveTraps)
		if (Trap.IsValid() && Trap->bDeploymentFolded && !Trap->bDeploymentTumble) { FlyingMine = Trap.Get(); break; }
	if (TestNotNull(TEXT("A folded, non-tumbling mine is in flight"), FlyingMine))
	{
		const FQuat BeforeSpin = FlyingMine->GetMesh()->GetRelativeRotation().Quaternion();
		FlyingMine->Tick(0.1f);
		TestFalse(TEXT("A folded mine spins like a thrown disc"), FlyingMine->GetMesh()->GetRelativeRotation().Quaternion().Equals(BeforeSpin));
		FlyingMine->Landed(Ground);
		TestTrue(TEXT("Landing restores the mine's mesh orientation"), FlyingMine->GetMesh()->GetRelativeRotation().Quaternion().Equals(BeforeSpin));
	}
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
	{
		// Refill: once every error Betty is spent while armor remains, mines are topped up toward empty ground,
		// again with three error Bettys but no tumbler after the first scatter.
		Launcher->UpdateDeployment(Launcher->SpiderRecoveryTime + 0.01f);
		for (const TWeakObjectPtr<ATerSilkTrap>& Trap : Launcher->LiveTraps) if (Trap.IsValid()) Trap->Destroy();
		Launcher->HasLiveTraps();
		Launcher->Armor->RestoreArmor();
		FBossArmorEntryState RefillArmor;
		TestTrue(TEXT("Refill probe has armor left"), Launcher->Armor->GetArmorEntryState(TEXT("MuleArmor"), RefillArmor)
			&& RefillArmor.bValid && RefillArmor.CurrentArmor > 0);
		Launcher->MineCount = 6;
		Launcher->SpiderCount = 0;
		auto RunMineWave = [&]()
		{
			// The first tick schedules the wave (and its cooldown); skip the cooldown, then the next tick winds up.
			Launcher->Tick(0.1f);
			Launcher->NextDeploymentTime = World->GetTimeSeconds();
			Launcher->Tick(0.1f);
			const bool bStarted = Launcher->GetDeploymentPhase() == ETerMuleDeploymentPhase::MineWindup;
			Launcher->UpdateDeployment(Launcher->MineWindupTime + 0.01f);
			TestFalse(TEXT("No second refill is pending while a refill wave is being launched"), Launcher->bMineRefillPending);
			Launcher->UpdateDeployment(Launcher->MineRecoveryTime + 0.01f);
			return bStarted;
		};
		auto CountMines = [&](int32& OutError, int32& OutTumbling)
		{
			OutError = OutTumbling = 0;
			for (const TWeakObjectPtr<ATerSilkTrap>& Trap : Launcher->LiveTraps)
			{
				const ATerSilkTrapBouncingBetty* Betty = Cast<ATerSilkTrapBouncingBetty>(Trap.Get());
				OutError += Betty && Betty->IsErrorBetty();
				OutTumbling += Trap.IsValid() && Trap->IsTumbling();
			}
		};
		TestTrue(TEXT("A wave starts once the field is empty"), RunMineWave());
		int32 Errors = 0, Tumbling = 0;
		CountMines(Errors, Tumbling);
		TestTrue(TEXT("A later full wave has six mines, three of them error Bettys, and no tumbler"),
			Launcher->LiveTraps.Num() == 6 && Errors == 3 && Tumbling == 0);
		TArray<FVector> NormalLandings;
		for (const TWeakObjectPtr<ATerSilkTrap>& Trap : Launcher->LiveTraps)
		{
			const ATerSilkTrapBouncingBetty* Betty = Cast<ATerSilkTrapBouncingBetty>(Trap.Get());
			if (Betty && Betty->IsErrorBetty()) Trap->Destroy();
			else if (Trap.IsValid()) NormalLandings.Add(Trap->GetDeploymentEnd());
		}
		TestEqual(TEXT("Three normal mines remain after the error Bettys are spent"), NormalLandings.Num(), 3);
		Launcher->HasLiveTraps();
		Launcher->Tick(0.1f);
		TestTrue(TEXT("Spending every error Betty with armor left schedules a refill after the cooldown"),
			Launcher->bMineRefillPending && Launcher->GetDeploymentPhase() == ETerMuleDeploymentPhase::Idle
			&& FMath::IsNearlyEqual(Launcher->NextDeploymentTime - World->GetTimeSeconds(), static_cast<double>(Launcher->DeploymentCooldown), 0.01));
		TestTrue(TEXT("The refill launches although normal mines remain"), RunMineWave());
		CountMines(Errors, Tumbling);
		TestTrue(TEXT("The refill tops the field back up to six with three new error Bettys and no tumbler"),
			Launcher->LiveTraps.Num() == 6 && Errors == 3 && Tumbling == 0);
		double ClosestToLaid = UE_BIG_NUMBER;
		for (const TWeakObjectPtr<ATerSilkTrap>& Trap : Launcher->LiveTraps)
		{
			const ATerSilkTrapBouncingBetty* Betty = Cast<ATerSilkTrapBouncingBetty>(Trap.Get());
			if (!Betty || !Betty->IsErrorBetty()) continue;
			for (const FVector& Laid : NormalLandings)
				ClosestToLaid = FMath::Min(ClosestToLaid, FVector::Dist2D(Trap->GetDeploymentEnd(), Laid));
		}
		TestTrue(FString::Printf(TEXT("Refilled mines land away from the remaining mines (closest %.0f cm)"), ClosestToLaid), ClosestToLaid >= 200.0);
		Launcher->Tick(0.1f);
		TestFalse(TEXT("No further refill while the new error Bettys are alive"), Launcher->bMineRefillPending);
		for (const TWeakObjectPtr<ATerSilkTrap>& Trap : Launcher->LiveTraps)
		{
			const ATerSilkTrapBouncingBetty* Betty = Cast<ATerSilkTrapBouncingBetty>(Trap.Get());
			if (Betty && Betty->IsErrorBetty()) Trap->Destroy();
		}
		Launcher->Armor->ResolveArmorHit(Launcher->LegHurtboxes[0], RefillArmor.MaxArmor);
		Launcher->Tick(0.1f);
		TestFalse(TEXT("With the armor gone, spent error Bettys are not refilled"), Launcher->bMineRefillPending);
		for (const TWeakObjectPtr<ATerSilkTrap>& Trap : Launcher->LiveTraps) if (Trap.IsValid()) Trap->Destroy();
		Launcher->Armor->RestoreArmor();
	}
	{
		// Emergency state: after the groggy, standing on the stumps, the MULE limps, blinks a red siren light and launches
		// melee spiders right around itself every interval (at most EmergencySpiderMaxAlive alive), with no regular mine waves.
		Launcher->HasLiveTraps();
		Launcher->BreakFrontLegForCheat(0);
		Launcher->BreakFrontLegForCheat(1);
		TestTrue(TEXT("Losing both front legs downs the launcher"), Launcher->IsDowned() && (Launcher->BrokenLegMask & 3) == 3);
		auto CountSpiders = [&]()
		{
			int32 Count = 0;
			for (const TWeakObjectPtr<ATerSilkTrapSpider>& Spider : Launcher->EmergencySpiders)
				Count += Spider.IsValid() && Spider->GetTrapState() != ETerSilkTrapState::Dead;
			return Count;
		};
		const int32 SpidersBefore = CountSpiders();
		Launcher->Tick(0.1f);
		Launcher->NextEmergencySpiderTime = World->GetTimeSeconds();
		Launcher->Tick(0.1f);
		TestTrue(TEXT("Nothing happens while still groggy"), !Launcher->IsInEmergency() && CountSpiders() == SpidersBefore
			&& !Launcher->EmergencyLight->IsVisible());
		Launcher->UpdateBodyPresentation(Launcher->GroggyDuration + Launcher->RearDuration - Launcher->DownedElapsed + 0.01f);
		Launcher->UpdateBodyPresentation(Launcher->RecoverDuration);
		TestTrue(TEXT("Standing back up on the stumps enters the emergency state"), Launcher->IsInEmergency());
		Launcher->Tick(0.1f);
		TestTrue(TEXT("The first emergency tick lights the siren and starts the spider interval"), Launcher->EmergencyLight->IsVisible()
			&& CountSpiders() == SpidersBefore
			&& FMath::IsNearlyEqual(Launcher->NextEmergencySpiderTime - World->GetTimeSeconds(), static_cast<double>(Launcher->EmergencySpiderInterval), 0.01));
		TestTrue(TEXT("Emergency spiders launch two at a time every second, at most six alive"),
			Launcher->EmergencySpiderCount == 2 && FMath::IsNearlyEqual(Launcher->EmergencySpiderInterval, 1.0f) && Launcher->EmergencySpiderMaxAlive == 6);
		auto CheckPort = [&](int32 Index, int32 Side)
		{
			if (!Launcher->EmergencySpiders.IsValidIndex(Index)) return false;
			const ATerSilkTrapSpider* Spider = Launcher->EmergencySpiders[Index].Get();
			if (!Spider || !Spider->IsDeployingFromCarrier()) return false;
			const FVector Local = Launcher->GetActorTransform().InverseTransformPositionNoScale(Spider->GetDeploymentEnd());
			return Local.Y * Side > 340.0 && Local.X < 0.0;
		};
		Launcher->NextEmergencySpiderTime = World->GetTimeSeconds();
		Launcher->Tick(0.1f);
		TestTrue(TEXT("Both side vents release spiders into the pursuer's view"), CountSpiders() == 2 && CheckPort(0, -1) && CheckPort(1, 1));
		Launcher->NextEmergencySpiderTime = World->GetTimeSeconds();
		Launcher->Tick(0.1f);
		TestTrue(TEXT("The other side leads the next wave"), CountSpiders() == 4 && CheckPort(2, 1) && CheckPort(3, -1));
		Launcher->NextEmergencySpiderTime = World->GetTimeSeconds();
		Launcher->Tick(0.1f);
		TestEqual(TEXT("Three waves fill up to six"), CountSpiders() - SpidersBefore, 6);
		Launcher->NextEmergencySpiderTime = World->GetTimeSeconds();
		Launcher->Tick(0.1f);
		TestEqual(TEXT("With six alive no more emergency spiders launch"), CountSpiders() - SpidersBefore, 6);
		Launcher->EmergencySpiders[0]->Destroy();
		Launcher->NextEmergencySpiderTime = World->GetTimeSeconds();
		Launcher->Tick(0.1f);
		TestTrue(TEXT("One empty slot refills from the next vent"), CountSpiders() == 6 && CheckPort(5, 1));
		const float LightBefore = Launcher->EmergencyLight->Intensity;
		Launcher->Tick(Launcher->EmergencyLightPeriod * 0.3f);
		TestTrue(TEXT("The siren light pulses"), !FMath::IsNearlyEqual(Launcher->EmergencyLight->Intensity, LightBefore, 1.0f));
		Launcher->NextDeploymentTime = World->GetTimeSeconds();
		Launcher->Tick(0.1f);
		TestTrue(TEXT("No regular mine waves during the emergency"), Launcher->GetDeploymentPhase() == ETerMuleDeploymentPhase::Idle);
		{
			UCharacterMovementComponent* Movement = Launcher->GetCharacterMovement();
			Movement->Velocity = FVector::ZeroVector;
			Launcher->UpdateBodyPresentation(0.2f);
			const double PhaseStill = Launcher->LimpPhase;
			Launcher->UpdateBodyPresentation(0.2f);
			TestTrue(TEXT("Standing still does not advance the limp"), FMath::IsNearlyEqual(Launcher->LimpPhase, PhaseStill, 1e-6));
			Movement->Velocity = Launcher->GetActorForwardVector() * Launcher->FollowSpeed;
			Launcher->UpdateBodyPresentation(0.2f);
			TestTrue(TEXT("Walking on the stumps advances the limp"),
				FMath::IsNearlyEqual(Launcher->LimpPhase, FMath::Fmod(PhaseStill + 0.2 * Launcher->LimpCycleRate, 1.0), 1e-4));
			// Same instant (no time passes): walking rocks the body, standing does not.
			const FQuat Walking = Launcher->BodyPresentation.GetRotation();
			const FTransform Lifted = Launcher->BodyPresentation;
			const float BodyLift = Launcher->EmergencyBodyLift;
			Launcher->EmergencyBodyLift = 0.0f;
			Launcher->UpdateBodyPresentation(0.0f);
			TestTrue(TEXT("Emergency walking lifts the torso along its tilted local up without changing the limp rotation"),
				(Lifted.GetTranslation() - Launcher->BodyPresentation.GetTranslation()).Equals(
					Walking.RotateVector(FVector::UpVector) * BodyLift, 1e-4)
				&& Walking.Equals(Launcher->BodyPresentation.GetRotation(), 1e-4));
			Launcher->EmergencyBodyLift = BodyLift;
			Movement->Velocity = FVector::ZeroVector;
			Launcher->UpdateBodyPresentation(0.0f);
			TestFalse(TEXT("It limps while walking on the stumps and stands steady otherwise"),
				Walking.Equals(Launcher->BodyPresentation.GetRotation(), 1e-4));
		}
		const double Now = World->GetTimeSeconds();
		TestEqual(TEXT("The escape starts with twenty seconds and no immediate drop"), Launcher->EscapeDeadline - Now, 20.0, 0.001);
		TestEqual(TEXT("No NUX is dropped at escape start"), GroundNux(Launcher), 0);
		Launcher->EscapeDeadline = Now + 19;
		Launcher->UpdateEmergency(0.0f);
		TestEqual(TEXT("The first second drops five NUX"), GroundNux(Launcher), 5);
		Launcher->EscapeDeadline = Now + 10;
		Launcher->UpdateEmergency(0.0f);
		TestTrue(TEXT("After ten seconds the MULE still flees with fifty NUX dropped"),
			!Launcher->IsDestroyed() && GroundNux(Launcher) == 50);
		Launcher->EscapeDeadline = Now + 0.01;
		Launcher->UpdateEmergency(0.0f);
		TestEqual(TEXT("Nineteen seconds leaves 95 NUX before the bounty"), GroundNux(Launcher), 95);
		FActorSpawnParameters Spawn;
		Spawn.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		ATerMuleCarrier* TimedOut = World->SpawnActor<ATerMuleCarrier>(MuleBP, FVector(1600, 200, 180), FRotator::ZeroRotator, Spawn);
		TimedOut->EscapeDeadline = Now;
		TimedOut->DestroyMule(false, true);
		TimedOut->KillForCheat();
		TestTrue(TEXT("A hit on the deadline shuts down once with twenty drops and no bounty"),
			TimedOut->bEscapeTimedOut && TimedOut->bPoweringDown && GroundNux(TimedOut) == 100);
		const int32 AfterSecond = Launcher->LiveTraps.Num();
		// Death: the mines go off one by one, alternating across the MULE, instead of vanishing together.
		TArray<TWeakObjectPtr<ATerSilkTrap>> Laid = Launcher->LiveTraps;
		// This isolated world does not call BeginPlay. Wire the receiver as the normal carrier does before dispatching a real hit.
		Launcher->AbilitySystem->AddAttributeSetSubobject(Launcher->Attributes.Get());
		Launcher->AbilitySystem->InitAbilityActorInfo(Launcher, Launcher);
		Launcher->AbilitySystem->SetNumericAttributeBase(UTerEnemyAttributeSet::GetMaxHealthAttribute(), 1000.f);
		Launcher->AbilitySystem->SetNumericAttributeBase(UTerEnemyAttributeSet::GetHealthAttribute(), 1000.f);
		Launcher->Combat->InitializeWithAbilitySystem(Launcher->AbilitySystem);
		Launcher->DamageReceiver->InitializeWithAbilitySystem(Launcher->AbilitySystem);
		FTerCombatHitDispatchParams PursuitHit = FinishHit;
		PursuitHit.Target = Launcher;
		PursuitHit.HitId = TEXT("PlayerPursuitFinisher");
		PursuitHit.HitResult.Component = Launcher->BodyHurtbox;
		TestTrue(TEXT("Player combat damage finishes the fleeing carrier"), FTerCombatHitDispatcher::Dispatch(PursuitHit) && Launcher->IsDestroyed());
		Launcher->KillForCheat();
		TestEqual(TEXT("A last-second kill drops its fixed bounty exactly once"), GroundNux(Launcher), 395);
		int32 StillAlive = 0;
		for (const TWeakObjectPtr<ATerSilkTrap>& Trap : Laid) StillAlive += Trap.IsValid() && Trap->GetTrapState() != ETerSilkTrapState::Dead;
		TestTrue(FString::Printf(TEXT("Death starts a staggered chain instead of clearing every mine and spider at once (%d still armed)"), StillAlive),
			StillAlive == AfterSecond - 1 && Launcher->CorpseMinesToDetonate.Num() == StillAlive
			&& World->GetTimerManager().IsTimerActive(Launcher->CorpseMineTimer));
		{
			const FVector Center = Launcher->GetActorLocation();
			auto Bearing = [&Center](const ATerSilkTrap* Mine)
			{
				const FVector At = Mine->IsDeployingFromCarrier() ? Mine->GetDeploymentEnd() : Mine->GetActorLocation();
				return FMath::Atan2(At.Y - Center.Y, At.X - Center.X);
			};
			TArray<double> Order;
			for (const TWeakObjectPtr<ATerSilkTrap>& Mine : Launcher->CorpseMinesToDetonate) if (Mine.IsValid()) Order.Add(Bearing(Mine.Get()));
			TArray<double> Sorted = Order;
			Sorted.Sort();
			// One side vent can refill a lone slot. Bearings may cluster; alternation is by angular rank.
			const int32 Half = Order.Num() / 2;
			for (int32 Index = 0; Index < Order.Num(); ++Index)
			{
				const int32 Rank = Index % 2 == 0 ? Half + Index / 2 : Index / 2;
				TestEqual(TEXT("The remaining fuses alternate between the two halves of the ring"), Order[Index], Sorted[Rank]);
			}
		}
		for (int32 Guard = 0; Guard < 200 && !Launcher->CorpseMinesToDetonate.IsEmpty(); ++Guard) Launcher->DetonateNextCorpseMine();
		int32 Remaining = 0;
		for (const TWeakObjectPtr<ATerSilkTrap>& Trap : Laid) Remaining += Trap.IsValid() && Trap->GetTrapState() != ETerSilkTrapState::Dead;
		TestEqual(TEXT("The chain finishes every mine and spider the MULE launched"), Remaining, 0);
	}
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

static FAutoConsoleCommandWithWorld GMuleBulldozerPIE(
	TEXT("Ter.Test.MuleBulldozer"), TEXT("Start the MULE's closed-front-leg slam and single bulldozer dash at the player."),
	FConsoleCommandWithWorldDelegate::CreateLambda([](UWorld* World)
{
	if (!World || World->WorldType != EWorldType::PIE) return;
	const APlayerController* PC = World->GetFirstPlayerController();
	APawn* Player = PC ? PC->GetPawn() : nullptr;
	for (TActorIterator<ATerMuleCarrier> It(World); It; ++It) It->BulldozerForCheat(Player);
}));

static FAutoConsoleCommandWithWorldAndArgs GMuleBulldozerLoopPIE(
	TEXT("Ter.Test.MuleBulldozerLoop"), TEXT("1: repeat only the bulldozer in place, with a one-second inspection interval; 0: resume normal AI. PIE only."),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
{
	if (!World || World->WorldType != EWorldType::PIE) return;
	const APlayerController* PC = World->GetFirstPlayerController();
	APawn* Player = PC ? PC->GetPawn() : nullptr;
	const bool bEnable = Args.IsEmpty() || Args[0] != TEXT("0");
	for (TActorIterator<ATerMuleCarrier> It(World); It; ++It) It->SetBulldozerLoopForCheat(Player, bEnable);
}));

static FAutoConsoleCommandWithWorldAndArgs GMuleComboStompLoopPIE(
	TEXT("Ter.Test.MuleComboStompLoop"), TEXT("1: repeat right and left stomps followed by the heavy right finisher in place, with a one-second inspection interval; 0: resume normal AI. PIE only."),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
{
	if (!World || World->WorldType != EWorldType::PIE) return;
	const APlayerController* PC = World->GetFirstPlayerController();
	APawn* Player = PC ? PC->GetPawn() : nullptr;
	const bool bEnable = Args.IsEmpty() || Args[0] != TEXT("0");
	for (TActorIterator<ATerMuleCarrier> It(World); It; ++It) It->SetMeleeLoopForCheat(Player, bEnable, ETerMuleSlamPhase::ComboStomp);
}));

static FAutoConsoleCommandWithWorldAndArgs GMuleHeavyPlantLoopPIE(
	TEXT("Ter.Test.MuleHeavyPlantLoop"), TEXT("1: loop the new stationary two-foot stomp. 0: resume AI. PIE only."),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
{
	if (!World || World->WorldType != EWorldType::PIE) return;
	const APlayerController* PC = World->GetFirstPlayerController();
	APawn* Player = PC ? PC->GetPawn() : nullptr;
	const bool bEnable = Args.IsEmpty() || Args[0] != TEXT("0");
	for (TActorIterator<ATerMuleCarrier> It(World); It; ++It) It->SetMeleeLoopForCheat(Player, bEnable, ETerMuleSlamPhase::HeavyPlant);
}));

static FAutoConsoleCommandWithWorldAndArgs GMuleStompSweepLoopPIE(
	TEXT("Ter.Test.MuleStompSweepLoop"), TEXT("1: loop the right-left-right stamps, lunging left sweep and hull landing. 0: resume AI. PIE only."),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
{
	if (!World || World->WorldType != EWorldType::PIE) return;
	const APlayerController* PC = World->GetFirstPlayerController();
	APawn* Player = PC ? PC->GetPawn() : nullptr;
	const bool bEnable = Args.IsEmpty() || Args[0] != TEXT("0");
	for (TActorIterator<ATerMuleCarrier> It(World); It; ++It) It->SetMeleeLoopForCheat(Player, bEnable, ETerMuleSlamPhase::StompSweep);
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
