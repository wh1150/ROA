#if WITH_DEV_AUTOMATION_TESTS
#include "Character/TerMuleCarrier.h"
#include "Camera/TerCameraTags.h"
#include "Character/TerMuleExecutionComponent.h"
#include "Character/SilkTrap/TerSilkTrap.h"
#include "Algo/AllOf.h"
#include "Algo/Count.h"
#include "Animation/AnimMontage.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "Engine/SkeletalMesh.h"
#include "EngineUtils.h"
#include "Misc/AutomationTest.h"
#include "Misc/ScopeExit.h"
#include "UObject/Package.h"
#include "Player/Abilities/TerGameplayAbility_Execution.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTerMuleHackingExecutionTest, "Ter.SilkTrap.MuleHackingExecution",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FTerMuleHackingExecutionTest::RunTest(const FString& Parameters)
{
	UClass* Class = LoadClass<ATerMuleCarrier>(nullptr, TEXT("/Game/Ter/Enemy/MULE/Blueprint/BP_MuleCarrier.BP_MuleCarrier_C"));
	if (!TestNotNull(TEXT("MULE Blueprint"), Class)) return false;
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
	ATerMuleCarrier* Mule = World->SpawnActor<ATerMuleCarrier>(Class);
	AActor* Executor = World->SpawnActor<AActor>();
	UTerMuleExecutionComponent* Presentation = Mule->ExecutionPresentation;
	UTerGameplayAbility_Execution* Ability = NewObject<UTerGameplayAbility_Execution>();
	Ability->ExecTarget = Mule;
	Ability->BuildTimeline();
	auto BeatTime = [Ability](const ETerExecutionBeat Beat)
	{
		for (const auto& Event : Ability->Timeline)
			if (Event.Kind == UTerGameplayAbility_Execution::EEvent::Beat && Event.Beat == Beat) return Event.Time;
		return -1.0;
	};
	TestTrue(TEXT("Diagonal detonations follow the rear blast by 0.3 seconds"),
		FMath::IsNearlyEqual(BeatTime(ETerExecutionBeat::DetonateDiagonal) - BeatTime(ETerExecutionBeat::DetonateRear), 0.3, 0.001));
	const double Hack = BeatTime(ETerExecutionBeat::Hack);
	const double HackComplete = BeatTime(ETerExecutionBeat::HackComplete);
	const double Swarm = BeatTime(ETerExecutionBeat::Swarm);
	TestTrue(TEXT("The swarm enters half a second after hacking completes"),
		Hack < HackComplete && FMath::IsNearlyEqual(Swarm - HackComplete, 0.5, 0.001));
	TArray<double> Deflections;
	for (const auto& Event : Ability->Timeline)
		if (Event.Kind == UTerGameplayAbility_Execution::EEvent::Beat && Event.Beat == ETerExecutionBeat::DeflectBetty) Deflections.Add(Event.Time);
	if (TestEqual(TEXT("Four Bettys are deflected"), Deflections.Num(), 4))
	{
		TestTrue(TEXT("The side cuts are half a second apart, followed by two one-second beats"),
			FMath::IsNearlyEqual(Deflections[1] - Deflections[0], 0.5, 0.001)
			&& FMath::IsNearlyEqual(Deflections[2] - Deflections[1], 1.0, 0.001)
			&& FMath::IsNearlyEqual(Deflections[3] - Deflections[2], 1.0, 0.001));
		TestTrue(TEXT("The swarm starts after the rear cut and during the thrust windup"),
			Hack < Deflections[0] && Deflections[2] < Swarm && Swarm < Deflections[3]);
		const double Prepare = BeatTime(ETerExecutionBeat::LeapPrepare);
		const double Takeoff = BeatTime(ETerExecutionBeat::Leap);
		TestTrue(TEXT("Ellie recovers from the thrust then prepares before taking off"),
			Prepare > Deflections.Last() && Takeoff - Prepare > 0.5);
		TestTrue(TEXT("The backflip leaves time for the thrust recovery and takeoff preparation"),
			FMath::IsNearlyEqual(Takeoff - Deflections.Last(), 37.0 / 30.0, 0.001));
	}
	{
		// 카메라 큐: 컷 8번(Mount는 Call에 합침, 지뢰 1~3은 컷 없는 한 샷), 컷 사이 0.1초 이상, 지뢰 샷은 첫 충돌 0.18초 전, 착지 순간 평소 카메라로 복귀.
		TMap<FGameplayTag, double> Cuts;
		TArray<double> CutTimes;
		int32 Shakes = 0;
		TArray<double> Returns;
		for (const auto& Event : Ability->Timeline)
		{
			if (Event.Kind != UTerGameplayAbility_Execution::EEvent::Camera) continue;
			const FTerExecutionCameraCue& Cue = Ability->CameraCues[Event.Cue];
			if (Cue.ProfileTag.IsValid())
			{
				Cuts.Add(Cue.ProfileTag, Event.Time);
				CutTimes.Add(Event.Time);
			}
			Shakes += Cue.Shake != ETerExecutionCueShake::None && Cue.ShakeScale > 0.0f;
			if (Cue.bReturnToPlayerCamera) Returns.Add(Event.Time);
		}
		TestEqual(TEXT("Eight camera cuts cover the execution"), CutTimes.Num(), 8);
		bool bSpaced = true;
		for (int32 Index = 1; Index < CutTimes.Num(); ++Index) bSpaced &= CutTimes[Index] - CutTimes[Index - 1] >= 0.1;
		TestTrue(TEXT("Cuts are at least 0.1 seconds apart"), bSpaced);
		const double Leap = BeatTime(ETerExecutionBeat::Leap);
		if (Deflections.Num() == 4)
		{
			TestTrue(TEXT("The deflect shot starts 0.18 seconds before the first impact"),
				FMath::IsNearlyEqual(Cuts.FindRef(TerCameraTags::Profile_Execution_Deflect), Deflections[0] - 0.18, 0.001));
			bool bNoCutBetweenSlashes = true;
			for (const double Time : CutTimes) bNoCutBetweenSlashes &= !(Time > Deflections[0] && Time < Deflections[2]);
			TestTrue(TEXT("The side and rear slashes stay in one continuous shot"), bNoCutBetweenSlashes);
			TestTrue(TEXT("The fourth mine is handled inside the swarm wide"),
				Cuts.FindRef(TerCameraTags::Profile_Execution_Swarm) < Deflections[3]
				&& Deflections[3] < Cuts.FindRef(TerCameraTags::Profile_Execution_LeapPrepare));
		}
		TestTrue(TEXT("The hero shot starts with the leap"), FMath::IsNearlyEqual(Cuts.FindRef(TerCameraTags::Profile_Execution_Finale), Leap, 0.001));
		TestTrue(TEXT("The camera returns to gameplay exactly at the backflip landing"),
			Returns.Num() == 1 && FMath::IsNearlyEqual(Returns[0], Leap + Ability->ActiveLeapAirTime, 0.001));
		TestTrue(TEXT("No cut follows the return"), Returns.Num() == 1 && CutTimes.Last() < Returns[0]);
		TestEqual(TEXT("Light shakes for four deflects, one leg blast, one finale"), Shakes, 6);
		bool bLeapFirst = false;
		for (const auto& Event : Ability->Timeline)
		{
			if (Event.Kind == UTerGameplayAbility_Execution::EEvent::Beat && Event.Beat == ETerExecutionBeat::Leap) bLeapFirst = true;
			if (Event.Kind == UTerGameplayAbility_Execution::EEvent::Camera && Ability->CameraCues[Event.Cue].ProfileTag == TerCameraTags::Profile_Execution_Finale) break;
		}
		TestTrue(TEXT("The hero cut runs after the leap starts on the same frame"), bLeapFirst);
	}
	TestTrue(TEXT("Final explosion aligns with the backflip midpoint"),
		FMath::IsNearlyEqual(BeatTime(ETerExecutionBeat::Finale) - BeatTime(ETerExecutionBeat::Leap), Ability->ActiveLeapAirTime * 0.5, 0.001));
	TestTrue(TEXT("MULE uses the hacking performance"), Mule->UsesHackingExecution());
	const UAnimMontage* CallMontage = Mule->GetExecutionMontage(ETerExecutionBeat::CallCompanion);
	const UAnimMontage* RipMontage = Mule->GetExecutionMontage(ETerExecutionBeat::RipCover);
	const UAnimMontage* MountMontage = Mule->GetExecutionMontage(ETerExecutionBeat::Climb);
	if (!TestNotNull(TEXT("The single jump has an authored montage"), MountMontage)) return false;
	const double MountedCall = BeatTime(ETerExecutionBeat::CallCompanion);
	TestTrue(TEXT("Ellie starts the call when the landing animation settles"),
		FMath::IsNearlyEqual(MountedCall, static_cast<double>(MountMontage->GetPlayLength() / MountMontage->RateScale), 0.001)
		&& Ability->ActiveClimbPathTime < MountedCall && MountedCall < Ability->ClimbDuration);
	if (!TestNotNull(TEXT("The call has an authored montage"), CallMontage)
		|| !TestNotNull(TEXT("The cover rip has an authored montage"), RipMontage)) return false;
	TestTrue(TEXT("The call leads directly into the cover rip"),
		FMath::IsNearlyEqual(BeatTime(ETerExecutionBeat::RipCover) - BeatTime(ETerExecutionBeat::CallCompanion),
			static_cast<double>(CallMontage->GetPlayLength() / CallMontage->RateScale), 0.001));
	TestTrue(TEXT("Hacking starts as soon as the cover rip finishes"),
		FMath::IsNearlyEqual(BeatTime(ETerExecutionBeat::Hack) - BeatTime(ETerExecutionBeat::RipCover),
			static_cast<double>(RipMontage->GetPlayLength() / RipMontage->RateScale), 0.001));
	TestNotNull(TEXT("Authored poses bypass locomotion IK only during execution"), Mule->GetExecutionAnimClass().Get());
	for (const ETerExecutionBeat Beat : {ETerExecutionBeat::CallCompanion, ETerExecutionBeat::RipCover,
		ETerExecutionBeat::Hack, ETerExecutionBeat::Swarm, ETerExecutionBeat::Leap})
		TestNotNull(TEXT("Every authored performance has a montage"), Mule->GetExecutionMontage(Beat));
	const UAnimMontage* DefenseMontage = Mule->GetExecutionMontage(ETerExecutionBeat::Hack);
	if (DefenseMontage)
	{
		TestTrue(TEXT("The defense has a dedicated montage"), DefenseMontage != Mule->GetExecutionMontage(ETerExecutionBeat::Swarm));
		TestTrue(TEXT("The mounted performance continues into the swarm and up to the leap"),
			DefenseMontage->GetPlayLength() / DefenseMontage->RateScale + 0.001f >= BeatTime(ETerExecutionBeat::Leap) - Hack);
	}
	TestNotNull(TEXT("Cinematic mine walking animation"), Presentation->MineWalkAnimation.Get());
	TestNotNull(TEXT("Existing mine heat overlay"), Presentation->HeatMaterial.Get());
	TestNotNull(TEXT("Dedicated hacking display"), Presentation->HackingPanelMaterial.Get());
	Presentation->Begin(Executor);
	Presentation->Beat(ETerExecutionBeat::CallCompanion);
	TestTrue(TEXT("Suget's approach ends at the hack beat"),
		FMath::IsNearlyEqual(static_cast<double>(Presentation->SugetArrivalTime - Presentation->CallTime),
			BeatTime(ETerExecutionBeat::Hack) - BeatTime(ETerExecutionBeat::CallCompanion), 0.001));
	Presentation->Beat(ETerExecutionBeat::Swarm);
	TestEqual(TEXT("The denser execution fills the requested sixty mounts"), Presentation->Mines.Num(), 60);
	TSet<FString> CoveredLegs;
	bool bCoveredBody = false;
	for (const int32 Index : Presentation->ActiveMountIndices)
	{
		const FString Bone = Presentation->SurfaceMounts[Index].Bone.ToString();
		for (const TCHAR* Leg : {TEXT("Leg_FL"), TEXT("Leg_FR"), TEXT("Leg_BL"), TEXT("Leg_BR")})
			if (Bone.Contains(Leg)) CoveredLegs.Add(Leg);
		bCoveredBody |= Bone.StartsWith(TEXT("Body_"));
	}
	TestEqual(TEXT("The spread reaches all four legs"), CoveredLegs.Num(), 4);
	TestTrue(TEXT("The spread covers the body as well as the legs"), bCoveredBody);
	TestEqual(TEXT("Exactly the three reviewed head plates tear away"), Presentation->CoverParts.Num(), 3);
	TestNotNull(TEXT("The exposed core contains a physical circuit mesh"), Presentation->CircuitMesh.Get());
	TestNotNull(TEXT("Plate separation has a Blueprint-referenced spark effect"), Presentation->CoverSparkFX.Get());
	FName Seat;
	FTransform Relative;
	TestNotNull(TEXT("All entry poses use the authored mesh socket"), Mule->GetExecutionAnchor(ETerExecutionBeat::Climb, Seat, Relative));
	TestEqual(TEXT("Execution seat socket"), Seat, FName(TEXT("MuleExecutionSeat")));
	TestTrue(TEXT("No pose-dependent offset or rotation is captured"), Relative.Equals(FTransform::Identity));
	TestTrue(TEXT("The authored seat is upright in the reference pose"), Mule->GetMesh()->GetSocketQuaternion(Seat).GetUpVector().Z > 0.95);
	int32 CombatMines = 0;
	for (TActorIterator<ATerSilkTrap> It(World); It; ++It) ++CombatMines;
	TestEqual(TEXT("Cinematic robots cannot attack or damage anything"), CombatMines, 0);
	for (USkeletalMeshComponent* Mine : Presentation->Mines)
		TestTrue(TEXT("Every cinematic mine ignores collision"), Mine->GetCollisionEnabled() == ECollisionEnabled::NoCollision);
	const float ApproachTime = BeatTime(ETerExecutionBeat::DetonateRear) - Swarm;
	Presentation->TickComponent(ApproachTime, LEVELTICK_All, &Presentation->PrimaryComponentTick);
	const int32 MountedLegs = static_cast<int32>(Algo::CountIf(Presentation->Mines,
		[](const USkeletalMeshComponent* Mine) { return !Mine->IsPlaying(); }));
	TestTrue(TEXT("The first blast has mounted Bettys while the upper hull is still clear"),
		MountedLegs > 0 && MountedLegs < Presentation->Mines.Num());
	const float FinaleApproachTime = BeatTime(ETerExecutionBeat::Finale) - Swarm;
	Presentation->TickComponent(FinaleApproachTime - ApproachTime, LEVELTICK_All, &Presentation->PrimaryComponentTick);
	TestTrue(TEXT("The whole swarm arrives before the final explosion"),
		Algo::AllOf(Presentation->Mines, [](const USkeletalMeshComponent* Mine) { return !Mine->IsPlaying(); }));
	if (!Presentation->Mines.IsEmpty())
	{
		const FBoxSphereBounds Bounds = Presentation->Mines[0]->GetSkeletalMeshAsset()->GetBounds();
		TArray<FOrientedBox> AttachedBoxes;
		for (const USkeletalMeshComponent* Mine : Presentation->Mines)
			AttachedBoxes.Add(Presentation->MakeBettyMountBox(Bounds, Mine->GetComponentTransform(), 0.0));
		double Closest = TNumericLimits<double>::Max();
		for (int32 A = 0; A < AttachedBoxes.Num(); ++A)
			for (int32 B = A + 1; B < AttachedBoxes.Num(); ++B)
			{
				Closest = FMath::Min(Closest, FVector::Dist(AttachedBoxes[A].Center, AttachedBoxes[B].Center));
			}
		TestTrue(TEXT("Gap filling does not stack Betty centers on top of each other"), Closest > Bounds.SphereRadius * 0.65);
	}
	TestTrue(TEXT("The swarm heats before the first explosion"), Presentation->bHeating);
	Presentation->RipCover();
	TestEqual(TEXT("Only the selected plates are instantiated"), Presentation->Covers.Num(), 3);
	TestNotNull(TEXT("Circuit is revealed under the detached plates"), Presentation->Circuit.Get());
	Presentation->Finish();
	TestTrue(TEXT("Cancellation releases the cinematic meshes"), Presentation->Mines.IsEmpty());
	TestTrue(TEXT("Cleanup releases the head plates and circuit"), Presentation->Covers.IsEmpty() && !Presentation->Circuit);
	TestFalse(TEXT("No idle presentation tick after cleanup"), Presentation->IsComponentTickEnabled());
	return true;
}
#endif
