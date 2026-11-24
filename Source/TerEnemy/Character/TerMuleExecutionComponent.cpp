#include "Character/TerMuleExecutionComponent.h"

#include "Character/TerMuleCarrier.h"
#include "Character/SilkTrap/TerSilkTrap.h"
#include "Character/TerCharacter.h"
#include "Suget/TerSuget.h"
#include "Suget/TerCompanionMovementComponent.h"
#include "Suget/StateTree/TerSugetStateTreeComponent.h"
#include "Suget/Scan/TerScanComponent.h"
#include "Animation/AnimSequence.h"
#include "Animation/AnimMontage.h"
#include "Animation/AnimInstance.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "ControlRigComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerController.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "NiagaraFunctionLibrary.h"
#include "Player/Component/TerWeaponPresentationComponent.h"

namespace
{
	// Player mesh space: right, left, rear, front.
	const FVector DefenseContact[] = { FVector(-100, 38, 125), FVector(110, 14, 94), FVector(30, -98, 79), FVector(-24, 154, 105) };
	const FVector DefenseInbound[] = { FVector(-0.97, 0.24, 0), FVector(0.97, 0.24, 0), FVector(0, -1, 0), FVector(0, 1, 0) };
	const FVector DefenseExitVelocity[] = { FVector(-740, -125, -90), FVector(740, -115, -65), FVector(120, -780, 45), FVector(55, 790, 110) };
	constexpr float DefenseEntry[] = { 0.18f, 0.68f, 1.68f, 2.67f };
	constexpr float SwarmHeatDelay = 0.95f;
	constexpr float SwarmHeatDuration = 0.36f;
	constexpr float PanelFadeDuration = 0.32f;
	constexpr float SugetTurnDuration = 0.28f;
	constexpr float SugetReturnDelay = 0.35f;
	constexpr float SugetReturnDuration = 0.65f;
	constexpr double SugetClearance = 900.0;
	const FName PanelOpacity(TEXT("PanelOpacity"));
	static_assert(UE_ARRAY_COUNT(DefenseContact) == UE_ARRAY_COUNT(TerExecutionHack::DeflectTimes));
	static_assert(UE_ARRAY_COUNT(DefenseEntry) == UE_ARRAY_COUNT(TerExecutionHack::DeflectTimes));
	static_assert(UE_ARRAY_COUNT(DefenseInbound) == UE_ARRAY_COUNT(TerExecutionHack::DeflectTimes));
	static_assert(UE_ARRAY_COUNT(DefenseExitVelocity) == UE_ARRAY_COUNT(TerExecutionHack::DeflectTimes));
}

UTerMuleExecutionComponent::UTerMuleExecutionComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.bStartWithTickEnabled = false;
	PrimaryComponentTick.TickGroup = TG_PostUpdateWork;
}

void UTerMuleExecutionComponent::Begin(AActor* Executor)
{
	Finish();
	Mule = Cast<ATerMuleCarrier>(GetOwner());
	Character = Executor;
	Elapsed = 0;
	SwarmTime = HeatTime = RipTime = -1;
	BodyBlast = 0;
	CoverPull = FVector::ZeroVector;
	bHeating = false;
	CallTime = SugetArrivalTime = SugetRetreatTime = SugetReturnTime = -1;
	bSugetRetreatMoving = false;
	if (const ATerCharacter* Player = Cast<ATerCharacter>(Executor))
	{
		Player->GetMesh()->AddTickPrerequisiteComponent(Mule->GetMesh());
		Player->GetMesh()->AddTickPrerequisiteComponent(Mule->ProceduralRig);
	}
	SetComponentTickEnabled(true);
}

void UTerMuleExecutionComponent::Beat(const ETerExecutionBeat InBeat)
{
	if (!Mule.IsValid()) return;
	if (InBeat == ETerExecutionBeat::CallCompanion)
	{
		CallTime = Elapsed;
		const auto MontageDuration = [Carrier = Mule.Get()](const ETerExecutionBeat Beat)
		{
			const UAnimMontage* Montage = Carrier->GetExecutionMontage(Beat);
			return Montage ? Montage->GetPlayLength() / FMath::Max(Montage->RateScale, UE_KINDA_SMALL_NUMBER) : 0.0f;
		};
		SugetArrivalTime = CallTime + MontageDuration(ETerExecutionBeat::CallCompanion) + MontageDuration(ETerExecutionBeat::RipCover);
		for (TActorIterator<ATerSuget> It(GetWorld()); It; ++It)
		{
			if (It->GetCompanionLeader() != Character.Get()) continue;
			Suget = *It;
			SugetHome = It->GetActorTransform();
			SugetVisualRotation = It->GetVisualRoot()->GetRelativeRotation().Quaternion();
			bSugetTick = It->IsActorTickEnabled();
			bSugetMovementTick = It->GetCompanionMovement()->IsComponentTickEnabled();
			SugetMovementMaxSpeed = It->GetCompanionMovement()->GetMaxSpeed();
			bSugetBehaviorTick = It->GetBehaviorStateTree()->IsComponentTickEnabled();
			bSugetCollision = It->GetActorEnableCollision();
			It->SetActorTickEnabled(false);
			It->GetCompanionMovement()->StopMovementImmediately();
			It->GetCompanionMovement()->SetComponentTickEnabled(false);
			It->GetBehaviorStateTree()->SetComponentTickEnabled(false);
			It->SetActorEnableCollision(false);
			const APlayerController* PC = GetWorld()->GetFirstPlayerController();
			const APlayerCameraManager* Camera = PC ? PC->PlayerCameraManager : nullptr;
			if (Camera)
			{
				const FRotator View = Camera->GetCameraRotation();
				SugetStart = Camera->GetCameraLocation() - View.Vector() * 220 + FRotationMatrix(View).GetUnitAxis(EAxis::Y) * 220;
			}
			else SugetStart = SugetHome.GetLocation();
			It->SetActorLocation(SugetStart, false, nullptr, ETeleportType::TeleportPhysics);
			break;
		}
	}
	else if (InBeat == ETerExecutionBeat::RipCover) RipTime = Elapsed;
	else if (InBeat == ETerExecutionBeat::Hack)
	{
		// Resolve the dock before starting the scan, even when several beats land on the same frame.
		SugetArrivalTime = Elapsed;
		if (RipTime >= 0.0f) RipCover();
		UpdateSugetPosition(1.0f);
		StartHack();
	}
	else if (InBeat == ETerExecutionBeat::HackComplete) StartSugetRetreat();
	else if (InBeat == ETerExecutionBeat::Swarm) StartSwarm();
	else if (InBeat == ETerExecutionBeat::DetonateRear) HeatTime = Elapsed;
	else if (InBeat == ETerExecutionBeat::LeapPrepare)
	{
		bDefenseOpen = false;
		for (int32 Index = 0; Index < DefendingBetties.Num(); ++Index)
		{
			if (bDefenseHit[Index] || !DefendingBetties[Index]) continue;
			DefendingBetties[Index]->DestroyComponent();
			DefendingBetties[Index] = nullptr;
		}
	}
	else if (InBeat == ETerExecutionBeat::Finale)
	{
		for (USkeletalMeshComponent* Mine : Mines) Mine->SetVisibility(false);
		SwarmTime = -1;
		if (Circuit) Circuit->SetVisibility(false);
		ClearHack();
		ClearDefense();
		if (Suget.IsValid())
		{
			SugetReturnFrom = Suget->GetActorTransform();
			UTerCompanionMovementComponent* Movement = Suget->GetCompanionMovement();
			Movement->StopMovementImmediately();
			Movement->SetComponentTickEnabled(false);
		}
		SugetReturnTime = Elapsed + SugetReturnDelay;
	}
	const auto Blast = [this](const FName Bone, const float Scale)
	{
		ATerMuleCarrier* Carrier = Mule.Get();
		const FVector At = Carrier->GetMesh()->GetSocketLocation(Bone);
		UNiagaraFunctionLibrary::SpawnSystemAtLocation(GetWorld(), Carrier->ExplosionFX, At,
			FRotator::ZeroRotator, FVector(Scale), true, true, ENCPoolMethod::AutoRelease);
	};
	if (InBeat == ETerExecutionBeat::DetonateRear) Blast(TEXT("Leg_BR_Lower00"), 1.3f);
	if (InBeat == ETerExecutionBeat::DetonateDiagonal)
	{
		Blast(TEXT("Leg_FL_Lower00"), 1.6f);
		Blast(TEXT("Leg_FL_Lower08"), 1.1f);
	}
	if (InBeat == ETerExecutionBeat::DetonateBody)
	{
		static const FName Bones[] = {TEXT("Leg_BL_Lower00"), TEXT("Leg_FR_Lower00"), TEXT("Body_008"), TEXT("Head")};
		Blast(Bones[FMath::Min(BodyBlast++, 3)], 1.5f);
	}
}

void UTerMuleExecutionComponent::StartHack()
{
	if (!Suget.IsValid()) return;
	bDefenseOpen = true;
	DefendingBetties.SetNum(UE_ARRAY_COUNT(DefenseContact));
	if (const APawn* Pawn = Cast<APawn>(Character.Get()))
		Suget->GetScanComponent()->BeginExecutionOrbit(Cast<APlayerController>(Pawn->GetController()));
	if (!HackingPanelMesh || !HackingPanelMaterial) return;
	Panel = NewObject<UStaticMeshComponent>(GetOwner());
	Panel->SetStaticMesh(HackingPanelMesh);
	Panel->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Panel->SetCastShadow(false);
	PanelMID = UMaterialInstanceDynamic::Create(HackingPanelMaterial, this);
	PanelMID->SetScalarParameterValue(PanelOpacity, 1.0f);
	Panel->SetMaterial(0, PanelMID);
	Panel->RegisterComponent();
}

void UTerMuleExecutionComponent::UpdateSugetPosition(const float Arrival)
{
	if (!Suget.IsValid() || !Mule.IsValid() || !Character.IsValid()) return;
	const AActor* Player = Character.Get();
	const FVector Destination = Player->GetActorLocation() + Player->GetActorForwardVector() * 210
		+ Player->GetActorRightVector() * 110 + FVector(0, 0, -10);
	const FVector Head = Circuit ? Circuit->Bounds.Origin : Mule->GetMesh()->GetSocketLocation(TEXT("Head"));
	const FVector At = FMath::Lerp(SugetStart, Destination, Arrival);
	const FVector Forward = (Head - At).GetSafeNormal();
	const FQuat Aim = Forward.Rotation().Quaternion();
	Suget->SetActorLocationAndRotation(At, Aim);
	// The disabled companion tick leaves its gameplay head turn on the visual root.
	// Unwind it during the approach and aim from the actual visual origin at the exposed board.
	USceneComponent* VisualRoot = Suget->GetVisualRoot();
	const FQuat CircuitAim = (Head - VisualRoot->GetComponentLocation()).Rotation().Quaternion();
	VisualRoot->SetRelativeRotation(FQuat::Slerp(SugetVisualRotation, Aim.Inverse() * CircuitAim,
		FMath::SmoothStep(0.25f, 1.0f, Arrival)));
	UpdateHackingPanel(At, Forward);
}

void UTerMuleExecutionComponent::StartSugetRetreat()
{
	if (!Suget.IsValid()) return;
	Suget->GetScanComponent()->EndExecutionOrbit();
	SugetRetreatTime = Elapsed;
	SugetRetreatFrom = Suget->GetActorTransform();
	SugetRetreatVisualRotation = Suget->GetVisualRoot()->GetRelativeRotation().Quaternion();
	const FVector FromMule = SugetRetreatFrom.GetLocation() - Mule->GetActorLocation();
	const FVector Outward = FromMule.GetSafeNormal2D(UE_SMALL_NUMBER, Mule->GetActorRightVector());
	SugetRetreatFacing = Outward.Rotation().Quaternion();
	SugetRetreatTo = SugetRetreatFrom.GetLocation()
		+ Outward * FMath::Max(SugetClearance - FromMule.Size2D(), 0.0) + FVector(0, 0, 75);
}

void UTerMuleExecutionComponent::UpdateSugetRetreat()
{
	if (SugetReturnTime >= 0.0f)
	{
		if (Elapsed < SugetReturnTime) return;
		const float Alpha = FMath::SmoothStep(0.0f, SugetReturnDuration, Elapsed - SugetReturnTime);
		Suget->SetActorLocationAndRotation(FMath::Lerp(SugetReturnFrom.GetLocation(), SugetHome.GetLocation(), Alpha),
			FQuat::Slerp(SugetReturnFrom.GetRotation(), SugetHome.GetRotation(), Alpha));
		Suget->GetVisualRoot()->SetRelativeRotation(FQuat::Slerp(FQuat::Identity, SugetVisualRotation, Alpha));
		return;
	}
	if (bSugetRetreatMoving) return;
	const float Time = Elapsed - SugetRetreatTime;
	if (Time < PanelFadeDuration)
	{
		if (PanelMID)
			PanelMID->SetScalarParameterValue(PanelOpacity, 1.0f - FMath::SmoothStep(0.0f, PanelFadeDuration, Time));
		return;
	}
	if (Panel) ClearHack();

	const float Turn = FMath::SmoothStep(0.0f, SugetTurnDuration, Time - PanelFadeDuration);
	Suget->SetActorRotation(FQuat::Slerp(SugetRetreatFrom.GetRotation(), SugetRetreatFacing, Turn));
	Suget->GetVisualRoot()->SetRelativeRotation(FQuat::Slerp(SugetRetreatVisualRotation, FQuat::Identity, Turn));
	if (Turn >= 1.0f)
	{
		UTerCompanionMovementComponent* Movement = Suget->GetCompanionMovement();
		Movement->MaxSpeed = Suget->GetFollowSpeed();
		Movement->SetPreciseMoveGoal(SugetRetreatTo, 1.0f);
		Movement->SetComponentTickEnabled(true);
		bSugetRetreatMoving = true;
	}
}

void UTerMuleExecutionComponent::UpdateHackingPanel(const FVector& Position, const FVector& Forward)
{
	if (Panel)
	{
		Panel->SetWorldLocationAndRotation(Position + Forward * 38, FRotationMatrix::MakeFromZ(Forward).Rotator());
		Panel->SetWorldScale3D(FVector(0.85f, 0.52f, 1));
	}
}

void UTerMuleExecutionComponent::UpdateDefense()
{
	if (DefendingBetties.IsEmpty()) return;
	const ATerCharacter* Player = Cast<ATerCharacter>(Character.Get());
	const USkeletalMeshComponent* PlayerMesh = bDefenseOpen && Player ? Player->GetMesh() : nullptr;
	const UAnimInstance* Anim = PlayerMesh ? PlayerMesh->GetAnimInstance() : nullptr;
	const UAnimMontage* Montage = Anim ? Mule->GetExecutionMontage(ETerExecutionBeat::Hack) : nullptr;
	const bool bPlayingDefense = Montage && Anim->Montage_IsActive(Montage);
	const float Time = bPlayingDefense ? Anim->Montage_GetPosition(Montage) : -1.0f;
	const FTransform PlayerSpace = bPlayingDefense ? PlayerMesh->GetComponentTransform() : FTransform::Identity;
	const UTerWeaponPresentationComponent* Presentation = bPlayingDefense ? Player->FindComponentByClass<UTerWeaponPresentationComponent>() : nullptr;
	UMeshComponent* Blade = Presentation ? Presentation->GetPresentedMesh(TerEquipmentSlots::Katana) : nullptr;
	static const FName BladeBase(TEXT("Blade_Base"));
	static const FName BladeTip(TEXT("Blade_Tip"));
	static const FName BodyBone(TEXT("body"));
	const bool bHasBlade = Blade && Blade->DoesSocketExist(BladeBase) && Blade->DoesSocketExist(BladeTip);
	const FVector Base = bHasBlade ? Blade->GetSocketLocation(BladeBase) : FVector::ZeroVector;
	const FVector Tip = bHasBlade ? Blade->GetSocketLocation(BladeTip) : FVector::ZeroVector;
	for (int32 Index = 0; Index < DefendingBetties.Num(); ++Index)
	{
		if (bDefenseHit[Index])
		{
			USkeletalMeshComponent* Betty = DefendingBetties[Index];
			if (!Betty) continue;
			// The recoil stays in world space through the next turn or backflip.
			const float Flight = FMath::Max(Elapsed - DefenseImpactTimes[Index], 0.0f);
			if (Flight > 0.53f)
			{
				Betty->DestroyComponent();
				DefendingBetties[Index] = nullptr;
				continue;
			}
			const FVector Exit = DefenseImpactVelocities[Index];
			const FVector At = DefenseImpactPoints[Index] + Exit * Flight - FVector::UpVector * (620 * Flight * Flight);
			const FQuat Rotation = FQuat(Exit.GetSafeNormal().Cross(FVector::UpVector).GetSafeNormal(),
				Flight * 13.0f) * DefenseImpactRotations[Index];
			Betty->SetWorldLocationAndRotation(At, Rotation);
			continue;
		}
		const float HitTime = TerExecutionHack::DeflectTimes[Index];
		const float EntryTime = DefenseEntry[Index];
		if (Time < EntryTime) continue;
		if (!DefendingBetties[Index])
		{
			const ATerSilkTrap* Defaults = Mule->BouncingBettyClass
				? Mule->BouncingBettyClass->GetDefaultObject<ATerSilkTrap>() : nullptr;
			const USkeletalMeshComponent* Source = Defaults ? Defaults->GetMesh() : nullptr;
			if (!Source || !Source->GetSkeletalMeshAsset()) return;
			USkeletalMeshComponent* Betty = NewObject<USkeletalMeshComponent>(GetOwner());
			Betty->SetSkeletalMeshAsset(Source->GetSkeletalMeshAsset());
			for (int32 Slot = 0; Slot < Source->GetNumMaterials(); ++Slot) Betty->SetMaterial(Slot, Source->GetMaterial(Slot));
			Betty->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			Betty->RegisterComponent();
			Betty->PlayAnimation(MineWalkAnimation, true);
			DefendingBetties[Index] = Betty;
			FVector& Start = DefenseStartPoints[Index];
			const FVector Contact = PlayerSpace.TransformPosition(DefenseContact[Index]);
			Start = Contact + PlayerSpace.TransformVectorNoScale(DefenseInbound[Index]).GetSafeNormal2D() * 340
				- FVector::UpVector * 270;
			FCollisionQueryParams Params(SCENE_QUERY_STAT(MuleExecutionDefense), false, Mule.Get());
			Params.AddIgnoredActor(Player);
			Params.AddIgnoredActor(Suget.Get());
			FHitResult Ground;
			if (GetWorld()->LineTraceSingleByChannel(Ground, Start + FVector(0, 0, 250),
				Start - FVector(0, 0, 600), ECC_Visibility, Params))
				Start.Z = Ground.ImpactPoint.Z + 3;
		}
		USkeletalMeshComponent* Betty = DefendingBetties[Index];
		const FVector Contact = PlayerSpace.TransformPosition(DefenseContact[Index]);
		const FVector Start = DefenseStartPoints[Index];
		const FVector Inbound = (Contact - Start).GetSafeNormal2D();
		const FRotator Facing(0, Inbound.Rotation().Yaw - 90, 0);
		const double Alpha = FMath::Clamp((Time - EntryTime) / (HitTime - EntryTime), 0.0f, 1.09f);
		const FVector Approach = FMath::Lerp(Start, Contact, Alpha);
		const double Jump = FMath::Clamp((Alpha - 0.24) / 0.76, 0.0, 1.0);
		const FVector Arc(Approach.X, Approach.Y, FMath::Lerp(Start.Z, Contact.Z, Jump) + 95 * Jump * (1 - Jump));
		const FRotator BettyRotation(30 * FMath::Sin(UE_PI * Jump), Facing.Yaw, 0);
		const FVector BodyOffset = BettyRotation.RotateVector(Betty->GetSocketTransform(BodyBone, RTS_Component).GetLocation());
		const FVector MeshPosition = Arc - BodyOffset * Jump;
		// The robot flies its own path. Only a swept intersection of the visible
		// cutting edge with the robot's body permits the reaction.
		if (bHasBlade && Time >= HitTime - 0.14f && Time <= HitTime + 0.20f)
		{
			const FVector PriorCenter = Betty->GetSocketLocation(BodyBone);
			double ClosestDistance = FMath::Square(39.0);
			FVector BladeHit = FVector::ZeroVector;
			FVector HitCenter = FVector::ZeroVector;
			bool bHit = false;
			for (int32 Sample = 0; Sample <= 6; ++Sample)
			{
				const double T = bHasPreviousBlade ? Sample / 6.0 : 1.0;
				const FVector Hilt = FMath::Lerp(PreviousBladeBase, Base, T);
				const FVector Edge = FMath::Lerp(PreviousBladeTip, Tip, T) - Hilt;
				const FVector Center = FMath::Lerp(PriorCenter, MeshPosition + BodyOffset, T);
				const FVector Point = FMath::ClosestPointOnSegment(Center, Hilt + Edge * 0.22, Hilt + Edge);
				const double Distance = FVector::DistSquared(Point, Center);
				if (Distance > ClosestDistance) continue;
				ClosestDistance = Distance;
				BladeHit = Point;
				HitCenter = Center;
				bHit = true;
			}
			if (bHit)
			{
				bDefenseHit[Index] = true;
				if (CoverSparkFX)
					UNiagaraFunctionLibrary::SpawnSystemAtLocation(GetWorld(), CoverSparkFX, BladeHit, (Tip - Base).Rotation(),
						FVector(0.38f), true, true, ENCPoolMethod::AutoRelease);
				Betty->Stop();
				Betty->SetComponentTickEnabled(false);
				DefenseImpactTimes[Index] = Elapsed;
				DefenseImpactPoints[Index] = HitCenter - BodyOffset;
				DefenseImpactVelocities[Index] = PlayerSpace.TransformVectorNoScale(DefenseExitVelocity[Index]);
				DefenseImpactRotations[Index] = BettyRotation.Quaternion();
				Betty->SetWorldLocationAndRotation(DefenseImpactPoints[Index], BettyRotation);
				continue;
			}
		}
		Betty->SetWorldLocationAndRotation(MeshPosition, BettyRotation);
	}
	PreviousBladeBase = Base;
	PreviousBladeTip = Tip;
	bHasPreviousBlade = bHasBlade;
}

void UTerMuleExecutionComponent::ClearDefense()
{
	for (USkeletalMeshComponent* Betty : DefendingBetties) if (Betty) Betty->DestroyComponent();
	DefendingBetties.Reset();
	bDefenseOpen = false;
	for (bool& bHit : bDefenseHit) bHit = false;
	bHasPreviousBlade = false;
}

void UTerMuleExecutionComponent::ClearHack()
{
	if (Suget.IsValid()) Suget->GetScanComponent()->EndExecutionOrbit();
	if (Panel) Panel->DestroyComponent();
	Panel = nullptr;
	PanelMID = nullptr;
}

void UTerMuleExecutionComponent::RipCover()
{
	ATerMuleCarrier* Carrier = Mule.Get();
	if (!Carrier || !Covers.IsEmpty()) return;
	USkeletalMeshComponent* Body = Carrier->GetMesh();
	CoverGripStart = Body->GetSocketLocation(TEXT("MuleCoverGrip"));
	for (const FTerArmorDebrisPiece& Part : CoverParts)
	{
		if (!Part.Mesh) continue;
		UStaticMeshComponent* Piece = NewObject<UStaticMeshComponent>(GetOwner());
		Piece->SetStaticMesh(Part.Mesh);
		Piece->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Piece->RegisterComponent();
		const FTransform Start = Part.BoneLocalTransform * Body->GetSocketTransform(Part.Bone);
		Piece->SetWorldTransform(Start);
		Covers.Add(Piece);
		CoverStarts.Add(Start);
		if (CoverSparkFX) UNiagaraFunctionLibrary::SpawnSystemAtLocation(GetWorld(), CoverSparkFX,
			Start.GetLocation(), FRotator::ZeroRotator, FVector(0.6f), true, true, ENCPoolMethod::AutoRelease);
	}
	const int32 Slot = Body->GetMaterialIndex(CoverMaterialSlot);
	if (Slot != INDEX_NONE) Body->ShowMaterialSection(Slot, 0, false, 0);
	if (CircuitMesh)
	{
		Circuit = NewObject<UStaticMeshComponent>(GetOwner());
		Circuit->SetStaticMesh(CircuitMesh);
		Circuit->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Circuit->RegisterComponent();
		Circuit->AttachToComponent(Body, FAttachmentTransformRules::KeepRelativeTransform, TEXT("Head"));
		Circuit->SetRelativeTransform(CircuitRelative);
	}
}

FOrientedBox UTerMuleExecutionComponent::MakeBettyMountBox(const FBoxSphereBounds& Bounds, const FTransform& Pose, const double Padding)
{
	FOrientedBox Box;
	Box.Center = Pose.TransformPosition(Bounds.Origin);
	Box.AxisX = Pose.GetRotation().GetAxisX();
	Box.AxisY = Pose.GetRotation().GetAxisY();
	Box.AxisZ = Pose.GetRotation().GetAxisZ();
	const FVector Extent = Bounds.BoxExtent * Pose.GetScale3D().GetAbs() + FVector(Padding);
	Box.ExtentX = Extent.X;
	Box.ExtentY = Extent.Y;
	Box.ExtentZ = Extent.Z;
	return Box;
}

bool UTerMuleExecutionComponent::DoBettyMountsOverlap(const FOrientedBox& A, const FOrientedBox& B)
{
	const FVector Delta = B.Center - A.Center;
	const FVector AxesA[] = {A.AxisX, A.AxisY, A.AxisZ};
	const FVector AxesB[] = {B.AxisX, B.AxisY, B.AxisZ};
	const auto Separates = [&](const FVector& Axis)
	{
		const double RadiusA = A.ExtentX * FMath::Abs(A.AxisX | Axis)
			+ A.ExtentY * FMath::Abs(A.AxisY | Axis) + A.ExtentZ * FMath::Abs(A.AxisZ | Axis);
		const double RadiusB = B.ExtentX * FMath::Abs(B.AxisX | Axis)
			+ B.ExtentY * FMath::Abs(B.AxisY | Axis) + B.ExtentZ * FMath::Abs(B.AxisZ | Axis);
		return FMath::Abs(Delta | Axis) > RadiusA + RadiusB;
	};
	for (int32 Axis = 0; Axis < 3; ++Axis)
		if (Separates(AxesA[Axis]) || Separates(AxesB[Axis])) return false;
	for (const FVector& AxisA : AxesA)
		for (const FVector& AxisB : AxesB)
		{
			const FVector Cross = AxisA ^ AxisB;
			if (!Cross.IsNearlyZero() && Separates(Cross)) return false;
		}
	return true;
}

void UTerMuleExecutionComponent::StartSwarm()
{
	ATerMuleCarrier* Carrier = Mule.Get();
	// Remove the real wave silently; the cinematic never damages the player or consumes real AI robots.
	for (TActorIterator<ATerSilkTrap> It(GetWorld()); It; ++It)
		if (FVector::DistSquared(It->GetActorLocation(), Carrier->GetActorLocation()) < FMath::Square(4000.0)) It->Destroy();
	if (!Carrier->BouncingBettyClass) return;
	const ATerSilkTrap* Defaults = Carrier->BouncingBettyClass->GetDefaultObject<ATerSilkTrap>();
	const USkeletalMeshComponent* Source = Defaults->GetMesh();
	USkeletalMesh* BettyMesh = Source->GetSkeletalMeshAsset();
	if (!BettyMesh) return;
	USkeletalMeshComponent* Body = Carrier->GetMesh();
	const int32 Limit = FMath::Min(FMath::Clamp(MineCount, 1, 192), SurfaceMounts.Num());
	const FBoxSphereBounds BettyBounds = BettyMesh->GetBounds();
	// Use the flat, oriented mesh bounds in the current pose. Spheres rule out usable space above and beside a Betty.
	constexpr double MountPadding = 5.0;
	TArray<FOrientedBox> MountBoxes;
	TArray<double> NearestDistances;
	TBitArray<> BlockedByBetty(false, SurfaceMounts.Num());
	MountBoxes.SetNum(SurfaceMounts.Num());
	NearestDistances.Init(-1.0, SurfaceMounts.Num());
	for (int32 Index = 0; Index < SurfaceMounts.Num(); ++Index)
	{
		const FTerMuleExecutionSurface& Mount = SurfaceMounts[Index];
		if (!Body->DoesSocketExist(Mount.Bone) || Body->IsBoneHiddenByName(Mount.Bone)) continue;
		const FTransform Pose = Mount.Relative * Body->GetSocketTransform(Mount.Bone);
		if (Pose.GetScale3D().GetAbsMin() <= UE_SMALL_NUMBER) continue;
		MountBoxes[Index] = MakeBettyMountBox(BettyBounds, Pose, MountPadding);
		NearestDistances[Index] = TNumericLimits<double>::Max();
	}
	ActiveMountIndices.Reserve(Limit);
	bool bFillGaps = false;
	while (ActiveMountIndices.Num() < Limit)
	{
		int32 Next = INDEX_NONE;
		double Best = -1.0;
		for (int32 Index = 0; Index < NearestDistances.Num(); ++Index)
		{
			if (NearestDistances[Index] <= Best || (!bFillGaps && BlockedByBetty[Index])) continue;
			Best = NearestDistances[Index];
			Next = Index;
		}
		if (Next == INDEX_NONE)
		{
			if (bFillGaps) break;
			// Spread the first wave without overlap, then fill the widest remaining gaps.
			bFillGaps = true;
			continue;
		}
		ActiveMountIndices.Add(Next);
		NearestDistances[Next] = -1.0;
		for (int32 Index = 0; Index < NearestDistances.Num(); ++Index)
		{
			if (NearestDistances[Index] < 0.0) continue;
			const FOrientedBox& Candidate = MountBoxes[Index];
			const FOrientedBox& Selected = MountBoxes[Next];
			const double DistanceSq = FVector::DistSquared(Candidate.Center, Selected.Center);
			NearestDistances[Index] = FMath::Min(NearestDistances[Index], DistanceSq);
			if (!bFillGaps && !BlockedByBetty[Index])
			{
				const double CombinedRadius = FVector(Candidate.ExtentX, Candidate.ExtentY, Candidate.ExtentZ).Size()
					+ FVector(Selected.ExtentX, Selected.ExtentY, Selected.ExtentZ).Size();
				BlockedByBetty[Index] = DistanceSq <= FMath::Square(CombinedRadius) && DoBettyMountsOverlap(Candidate, Selected);
			}
		}
	}
	const int32 Count = ActiveMountIndices.Num();
	Mines.Reserve(Count);
	SwarmApproaches.Reserve(Count);
	for (int32 Index = 0; Index < Count; ++Index)
	{
		const double Angle = Index * 2.399963229728653;
		FVector Start = Carrier->GetActorLocation() + FVector(FMath::Cos(Angle), FMath::Sin(Angle), 0) * (1300 + (Index % 4) * 120);
		FHitResult Hit;
		FCollisionQueryParams Params(SCENE_QUERY_STAT(MuleExecutionSwarm), false, Carrier);
		if (GetWorld()->LineTraceSingleByChannel(Hit, Start + FVector(0, 0, 500), Start - FVector(0, 0, 2000), ECC_Visibility, Params))
			Start.Z = Hit.ImpactPoint.Z + 3;
		USkeletalMeshComponent* Mine = NewObject<USkeletalMeshComponent>(GetOwner());
		Mine->SetSkeletalMeshAsset(BettyMesh);
		for (int32 Slot = 0; Slot < Source->GetNumMaterials(); ++Slot) Mine->SetMaterial(Slot, Source->GetMaterial(Slot));
		Mine->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Mine->SetCastShadow(true);
		Mine->SetAnimationMode(EAnimationMode::AnimationSingleNode);
		Mine->RegisterComponent();
		Mine->PlayAnimation(MineWalkAnimation, true);
		Mine->SetWorldLocation(Start);
		Mines.Add(Mine);
		// Legs get the first burst. The upper hull stays clear through the thrust.
		const FName Bone = SurfaceMounts[ActiveMountIndices[Index]].Bone;
		const bool bUpperHull = !Bone.ToString().StartsWith(TEXT("Leg_"));
		SwarmApproaches.Add({ Start, (bUpperHull ? 1.49f : 1.01f) + (Index % 3) * 0.07f, bUpperHull ? 0.88f : 0.65f });
	}
	SwarmTime = Elapsed;
}

void UTerMuleExecutionComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	Elapsed += DeltaTime;
	ATerMuleCarrier* Carrier = Mule.Get();
	if (!Carrier || !Character.IsValid()) { Finish(); return; }
	if (Suget.IsValid())
	{
		if (SugetRetreatTime >= 0.0f) UpdateSugetRetreat();
		else
		{
			const float Arrival = FMath::Clamp((Elapsed - CallTime) / FMath::Max(SugetArrivalTime - CallTime, UE_KINDA_SMALL_NUMBER), 0.0f, 1.0f);
			UpdateSugetPosition(Arrival);
		}
	}
	UpdateDefense();
	if (RipTime >= 0)
	{
		const float T = Elapsed - RipTime;
		if (T >= 0.45f && Covers.IsEmpty()) RipCover();
		if (!CoverStarts.IsEmpty() && T <= 0.75f)
		{
			if (const ATerCharacter* Player = Cast<ATerCharacter>(Character.Get()))
				CoverPull = Player->GetMesh()->GetSocketLocation(TEXT("hand_r")) - CoverGripStart;
		}
		const float Throw = FMath::Max(0.0f, T - 0.75f);
		for (int32 Index = 0; Index < Covers.Num(); ++Index)
		{
			FTransform Pose = CoverStarts[Index];
			Pose.AddToTranslation(-Carrier->GetActorRightVector() * (Throw * (300 + Index * 35))
				+ CoverPull + FVector(0, 0, 180 * Throw - 490 * Throw * Throw));
			Pose.SetRotation(FQuat(Carrier->GetActorForwardVector(), Throw * (4.5 + Index * 0.4)) * Pose.GetRotation());
			Covers[Index]->SetWorldTransform(Pose);
			if (Throw > 1.25f) Covers[Index]->SetVisibility(false);
		}
	}
	if (SwarmTime < 0) return;
	const float T = Elapsed - SwarmTime;
	for (int32 Index = 0; Index < Mines.Num(); ++Index)
	{
		USkeletalMeshComponent* Mine = Mines[Index];
		if (!Mine->IsVisible()) continue;
		const FTerMuleExecutionSurface& Mount = SurfaceMounts[ActiveMountIndices[Index]];
		const FTransform Attach = Mount.Relative * Carrier->GetMesh()->GetSocketTransform(Mount.Bone);
		const FVector End = Attach.GetLocation();
		const FSwarmApproach& Approach = SwarmApproaches[Index];
		const float Travel = T - (Index % 5) * 0.04f;
		const float A = FMath::Clamp(Travel / Approach.TravelTime, 0.0f, 1.0f);
		FVector At = FMath::Lerp(Approach.Start, End, A);
		const float Jump = FMath::SmoothStep(Approach.JumpStart, 1.0f, A);
		At.Z = FMath::Lerp(Approach.Start.Z, End.Z, Jump) + 45.0f * FMath::Sin(UE_PI * Jump);
		const FVector Direction = (End - Approach.Start).GetSafeNormal2D();
		const FQuat Facing = FRotator(0, Direction.Rotation().Yaw - 90, 0).Quaternion();
		Mine->SetWorldLocationAndRotation(At, FQuat::Slerp(Facing, Attach.GetRotation(), FMath::SmoothStep(0.8f, 1.0f, A)));
		if (A >= 1 && Mine->IsPlaying())
		{
			Mine->Stop();
			Mine->SetComponentTickEnabled(false);
		}
		if (!bHeating && T >= SwarmHeatDelay && HeatMaterial)
		{
			UMaterialInstanceDynamic* Heat = UMaterialInstanceDynamic::Create(HeatMaterial, this);
			Heat->SetScalarParameterValue(TEXT("HeatStartTime"), GetWorld()->GetTimeSeconds() + (Index % 4) * 0.045f);
			Heat->SetScalarParameterValue(TEXT("HeatDuration"), SwarmHeatDuration);
			Mine->SetOverlayMaterial(Heat);
		}
		if (HeatTime >= 0 && Elapsed - HeatTime >= (Index % 7) * 0.085f
			&& Travel >= Approach.TravelTime + 0.10f) Mine->SetVisibility(false);
	}
	if (T >= SwarmHeatDelay) bHeating = true;
}

void UTerMuleExecutionComponent::Finish()
{
	if (const ATerCharacter* Player = Cast<ATerCharacter>(Character.Get()); Player && Mule.IsValid())
	{
		Player->GetMesh()->RemoveTickPrerequisiteComponent(Mule->GetMesh());
		Player->GetMesh()->RemoveTickPrerequisiteComponent(Mule->ProceduralRig);
	}
	ClearHack();
	ClearDefense();
	if (Suget.IsValid())
	{
		UTerCompanionMovementComponent* Movement = Suget->GetCompanionMovement();
		if (bSugetRetreatMoving)
		{
			Movement->ClearMoveGoal();
			Movement->StopMovementImmediately();
			Movement->MaxSpeed = SugetMovementMaxSpeed;
		}
		Suget->SetActorLocationAndRotation(SugetHome.GetLocation(), SugetHome.GetRotation(), false, nullptr, ETeleportType::TeleportPhysics);
		Suget->GetVisualRoot()->SetRelativeRotation(SugetVisualRotation);
		Suget->SetActorEnableCollision(bSugetCollision);
		Suget->GetBehaviorStateTree()->SetComponentTickEnabled(bSugetBehaviorTick);
		Movement->SetComponentTickEnabled(bSugetMovementTick);
		Suget->SetActorTickEnabled(bSugetTick);
	}
	Suget.Reset();
	for (USkeletalMeshComponent* Mine : Mines) if (Mine) Mine->DestroyComponent();
	Mines.Reset(); SwarmApproaches.Reset(); ActiveMountIndices.Reset();
	for (UStaticMeshComponent* Piece : Covers) if (Piece) Piece->DestroyComponent();
	Covers.Reset(); CoverStarts.Reset();
	if (Circuit) Circuit->DestroyComponent();
	Circuit = nullptr;
	SetComponentTickEnabled(false);
}

void UTerMuleExecutionComponent::EndPlay(const EEndPlayReason::Type Reason)
{
	Finish();
	Super::EndPlay(Reason);
}
