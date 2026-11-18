#include "Character/TerMuleCarrier.h"

#include "AbilitySystem/TerAbilitySystemComponent.h"
#include "AIController.h"
#include "AI/Combat/TerAIHurtboxComponent.h"
#include "Boss/TerBossArmorComponent.h"
#include "Character/SilkTrap/TerSilkTrap.h"
#include "Character/SilkTrap/TerSilkTrapSpider.h"
#include "Combat/Component/TerAdaptivePoiseComponent.h"
#include "Combat/Component/TerCombatComponent.h"
#include "Combat/Component/TerMonsterDamageReceiverComponent.h"
#include "Combat/Damage/TerCombatHitDispatcher.h"
#include "Combat/GAS/TerGameplayEffectContext.h"
#include "Combat/TerCombatGameplayTags.h"
#include "Common/TerSilkTrapAttackGroup.h"
#include "Components/CapsuleComponent.h"
#include "Components/BoxComponent.h"
#include "Character/TerCharacter.h"
#include "Components/SkeletalMeshComponent.h"
#include "ControlRig.h"
#include "ControlRigComponent.h"
#include "Data/TerEnemyAttributeSet.h"
#include "Engine/World.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Kismet/GameplayStatics.h"
#include "NiagaraFunctionLibrary.h"
#include "NiagaraSystem.h"
#include "Physics/TerPhysics.h"
#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshActor.h"
#include "Components/StaticMeshComponent.h"
#include "Player/Abilities/TerGameplayAbility_Execution.h"
#include "Camera/CameraShakeBase.h"
#include "Camera/Mode/TerCameraMode.h"
#include "UI/Viewmodel/TerTargetInfoViewModel.h"
#include "VFX/TerArmorPresentationSubsystem.h"
#include "EngineUtils.h"
#include "HAL/IConsoleManager.h"

namespace TerMulePrivate
{
	const FName LegIds[] = {TEXT("Leg_FL"), TEXT("Leg_FR"), TEXT("Leg_BL"), TEXT("Leg_BR")};
	const FName LegBones[] = {TEXT("Leg_FL_Lower05"), TEXT("Leg_FR_Lower05"), TEXT("Leg_BL_Lower05"), TEXT("Leg_BR_Lower05")};
	const FName HurtboxNames[] = {TEXT("LegHurtbox_FL"), TEXT("LegHurtbox_FR"), TEXT("LegHurtbox_BL"), TEXT("LegHurtbox_BR")};
	// Ankle, knee hinge, and the large hip hinge, in the same FL/FR/BL/BR order as damage bits.
	const FName SteamBones[4][3] = {
		{TEXT("Leg_FL_Lower09"), TEXT("Leg_FL_Lower08"), TEXT("Leg_FL_Lower00")},
		{TEXT("Leg_FR_Lower09"), TEXT("Leg_FR_Lower08"), TEXT("Leg_FR_Lower00")},
		{TEXT("Leg_BL_Lower09"), TEXT("Leg_BL_Lower08"), TEXT("Leg_BL_Lower00")},
		{TEXT("Leg_BR_Lower09"), TEXT("Leg_BR_Lower08"), TEXT("Leg_BR_Lower00")}};
}

ATerMuleCarrier::ATerMuleCarrier()
{
	PrimaryActorTick.bCanEverTick = true;
	AutoPossessAI = EAutoPossessAI::PlacedInWorldOrSpawned;
	AIControllerClass = AAIController::StaticClass();
	bUseControllerRotationYaw = false;
	GetCapsuleComponent()->InitCapsuleSize(100, 180);
	GetCapsuleComponent()->SetCollisionResponseToChannel(TerObjectType::Attack, ECR_Ignore);
	GetCapsuleComponent()->SetCollisionResponseToChannel(TerObjectType::Enemy, ECR_Ignore);
	GetMesh()->SetRelativeLocationAndRotation(FVector(0, 0, -180), FRotator(0, -90, 0));
	GetMesh()->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	GetMesh()->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones;
	GetCharacterMovement()->bRunPhysicsWithNoController = true;
	GetCharacterMovement()->bOrientRotationToMovement = false;
	GetCharacterMovement()->MaxWalkSpeed = FollowSpeed;
	AbilitySystem = CreateDefaultSubobject<UTerAbilitySystemComponent>(TEXT("AbilitySystem"));
	Attributes = CreateDefaultSubobject<UTerEnemyAttributeSet>(TEXT("Attributes"));
	DamageReceiver = CreateDefaultSubobject<UTerMonsterDamageReceiverComponent>(TEXT("DamageReceiver"));
	Combat = CreateDefaultSubobject<UTerCombatComponent>(TEXT("Combat"));
	Poise = CreateDefaultSubobject<UTerAdaptivePoiseComponent>(TEXT("Poise"));
	Armor = CreateDefaultSubobject<UBossArmorComponent>(TEXT("Armor"));
	SpiderGroup = CreateDefaultSubobject<UTerSilkTrapAttackGroup>(TEXT("SpiderGroup"));
	BodyHurtbox = CreateDefaultSubobject<UAIHurtboxComponent>(TEXT("BodyHurtbox"));
	BodyHurtbox->SetupAttachment(GetMesh(), BodyLockOnBone);
	BodyHurtbox->InitBoxExtent(FVector(100, 100, 65));
	ExecutionBounds = CreateDefaultSubobject<UBoxComponent>(TEXT("ExecutionBounds"));
	ExecutionBounds->SetupAttachment(GetCapsuleComponent());
	ExecutionBounds->SetRelativeLocation(FVector(250, 0, -100));
	ExecutionBounds->InitBoxExtent(FVector(150, 150, 140));
	ExecutionBounds->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	ExecutionBounds->SetCollisionObjectType(TerObjectType::Interactable);
	ExecutionBounds->SetCollisionResponseToAllChannels(ECR_Ignore);
	ExecutionBounds->SetCollisionResponseToChannel(ECC_Pawn, ECR_Overlap);
	ProceduralRig = CreateDefaultSubobject<UControlRigComponent>(TEXT("ProceduralRig"));
	ProceduralRig->SetupAttachment(GetCapsuleComponent());
	ProceduralRig->SetRelativeTransform(GetMesh()->GetRelativeTransform());
	ProceduralRig->bDrawBones = false;
	ProceduralRig->bShowDebugDrawing = false;
	ProceduralRig->PrimaryComponentTick.bTickEvenWhenPaused = false;
	ProceduralRig->OnPreInitializeDelegate.AddUniqueDynamic(this, &ThisClass::MapRig);
	ProceduralRig->OnPreForwardsSolveDelegate.AddUniqueDynamic(this, &ThisClass::UpdateRigPresentation);
	ProceduralRig->AddTickPrerequisiteComponent(GetCharacterMovement());
	for (int32 Index = 0; Index < 4; ++Index)
	{
		UAIHurtboxComponent* Leg = CreateDefaultSubobject<UAIHurtboxComponent>(TerMulePrivate::HurtboxNames[Index]);
		Leg->SetupAttachment(GetMesh(), TerMulePrivate::LegBones[Index]);
		Leg->InitBoxExtent(FVector(48, 48, 55));
		LegHurtboxes.Add(Leg);
		if (Index >= 2) continue; // Rear legs support the disabled body; they have no breakable armor.
		FBossArmorEntryDefinition& Entry = Armor->ArmorEntries.AddDefaulted_GetRef();
		Entry.EntryId = TerMulePrivate::LegIds[Index];
		Entry.DisplayName = FText::FromName(Entry.EntryId);
		Entry.MaxArmor = 1000;
		Entry.MaxDamageReduction = 0.7f;
		Entry.HurtBoxes.Add(Leg->GetFName());
		Entry.HUDLeaderSocketName = TerMulePrivate::LegBones[Index];
		FTerLockOnPointDefinition& Point = LockOnPoints.AddDefaulted_GetRef();
		Point.PointId = Entry.EntryId;
		Point.ArmorEntryId = Entry.EntryId;
		Point.SocketOrBoneName = TerMulePrivate::LegBones[Index];
	}
}

UAbilitySystemComponent* ATerMuleCarrier::GetAbilitySystemComponent() const { return AbilitySystem; }

void ATerMuleCarrier::MapRig(UControlRigComponent* Component)
{
	Component->ClearMappedElements();
	Component->AddMappedCompleteSkeletalMesh(GetMesh());
}

void ATerMuleCarrier::BeginPlay()
{
	Super::BeginPlay();
	// 공격 그룹은 모체 사망 후에도 남은 거미들이 소유한다. 파괴되는 액터의 서브오브젝트 수명에 묶지 않는다.
	SpiderGroup = DuplicateObject<UTerSilkTrapAttackGroup>(SpiderGroup, GetWorld());
	AbilitySystem->InitAbilityActorInfo(this, this);
	AbilitySystem->SetLooseGameplayTagCount(TerCombatGameplayTags::Character_Type_Enemy_Elite, 1);
	AbilitySystem->SetNumericAttributeBase(UTerEnemyAttributeSet::GetMaxHealthAttribute(), FMath::Max(InitialHealth, 1.0f));
	AbilitySystem->SetNumericAttributeBase(UTerEnemyAttributeSet::GetHealthAttribute(), FMath::Max(InitialHealth, 1.0f));
	AbilitySystem->SetNumericAttributeBase(UTerEnemyAttributeSet::GetMaxPoiseAttribute(), 1000);
	AbilitySystem->SetNumericAttributeBase(UTerEnemyAttributeSet::GetPoiseAttribute(), 1000);
	Poise->InitializeWithAbilitySystem(AbilitySystem);
	Combat->SetFinishReactionWithoutMontage(true);
	Combat->InitializeWithAbilitySystem(AbilitySystem);
	DamageReceiver->InitializeWithAbilitySystem(AbilitySystem);
	GetCharacterMovement()->MaxWalkSpeed = FollowSpeed;
	if (ProceduralRigClass)
	{
		ProceduralRig->SetControlRigAssetReference(FControlRigAssetStrongReference(ProceduralRigClass));
		ProceduralRig->Initialize();
		UpdateRigBrokenLegs();
	}
}

void ATerMuleCarrier::UpdateRigBrokenLegs()
{
	if (UControlRig* Rig = ProceduralRig->GetControlRig())
	{
		static const FName MaskVariable(TEXT("CarrierBrokenLegMask"));
		Rig->SetPublicVariableValue<int32>(MaskVariable, BrokenLegMask);
	}
}

void ATerMuleCarrier::UpdateRigPresentation(UControlRigComponent* Component)
{
	if (UControlRig* Rig = Component->GetControlRig())
	{
		static const FName PoseVariable(TEXT("CarrierBodyPresentation"));
		Rig->SetPublicVariableValue<FTransform>(PoseVariable, BodyPresentation);
		static const FName WakeVariable(TEXT("CarrierWakeProgress"));
		Rig->SetPublicVariableValue<double>(WakeVariable, WakeProgress);
		static const FName DownedVariable(TEXT("CarrierDownedTime"));
		Rig->SetPublicVariableValue<double>(DownedVariable, RigDownedTime);
	}
}

void ATerMuleCarrier::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	bEndingPlay = true;
	DamageReceiver->UninitializeFromAbilitySystem();
	Combat->UninitializeFromAbilitySystem();
	Poise->UninitializeFromAbilitySystem();
	Super::EndPlay(EndPlayReason);
}

FVector ATerMuleCarrier::GetDefaultLockOnPivotLocation() const
{
	return GetMesh()->GetSocketLocation(BodyLockOnBone);
}

bool ATerMuleCarrier::TryGetLockOnLocation(FVector& OutLocation) const
{
	if (bDestroyed) return false;
	OutLocation = GetDefaultLockOnPivotLocation();
	return true;
}

bool ATerMuleCarrier::TryGetLockOnPointLocation(const FName PointId, FVector& OutLocation) const
{
	if (bDestroyed || PointId.IsNone()) return false;
	for (const FTerLockOnPointDefinition& Point : LockOnPoints)
	{
		if (Point.PointId != PointId) continue;
		FBossArmorEntryState State;
		if (!Armor->GetArmorEntryState(Point.ArmorEntryId, State) || !State.bValid || State.CurrentArmor <= 0
			|| !GetMesh()->DoesSocketExist(Point.SocketOrBoneName)) return false;
		OutLocation = GetMesh()->GetSocketLocation(Point.SocketOrBoneName);
		return true;
	}
	return false;
}

UTerTargetInfoViewModel* ATerMuleCarrier::CreateTargetInfoViewModel(UObject* Outer)
{
	UTerTargetInfoViewModel* VM = NewObject<UTerTargetInfoViewModel>(Outer);
	VM->Initialize(this, Armor, NSLOCTEXT("TerEnemy", "MuleCarrier", "MULE"), {GetMesh()});
	return VM;
}

bool ATerMuleCarrier::ReceiveCombatHit(const FTerCombatHitRequest& Request)
{
	// 처형 연출 중에는 다른 피해로 죽어 연출이 끊기지 않는다.
	if (bDestroyed || bExecutionActive) return false;
	const bool bHandled = DamageReceiver->ReceiveCombatHit(Request);
	if (bHandled)
	{
		const FHitResult* Hit = Request.DamageSpec.IsValid() ? Request.DamageSpec.Data->GetContext().GetHitResult()
			: Request.ArmorHitContext.GetHitResult();
		BeginEngagement();
		CheckBrokenLegs(Hit);
		if (Attributes->GetHealth() <= 0) DestroyMule();
	}
	return bHandled;
}

void ATerMuleCarrier::ReceiveTrapExplosion(const FVector& Location, const float Radius, const float Damage,
	UAbilitySystemComponent* SourceASC, ATerSilkTrap* SourceTrap)
{
	if (bDestroyed || bExecutionActive || !HasAuthority() || !SourceASC || !SourceTrap) return;
	int32 NearestLeg = INDEX_NONE;
	FVector NearestPoint = FVector::ZeroVector;
	double NearestDistance = FMath::Square(FMath::Min(FMath::Max(Radius, 0.0f), 90.0f));
	for (int32 Index = 0; Index < 2; ++Index)
	{
		UAIHurtboxComponent* Leg = LegHurtboxes[Index];
		if (BrokenLegs.Contains(TerMulePrivate::LegIds[Index])) continue;
		// Box collision is an overlap shape; use its oriented box rather than GetClosestPointOnCollision's physics-body fallback.
		const FVector Local = Leg->GetComponentTransform().InverseTransformPosition(Location);
		const FVector ClosestLocal = Local.BoundToBox(-Leg->GetUnscaledBoxExtent(), Leg->GetUnscaledBoxExtent());
		const FVector Closest = Leg->GetComponentTransform().TransformPosition(ClosestLocal);
		const double Distance = FVector::DistSquared(Closest, Location);
		if (Distance > NearestDistance || (Distance == NearestDistance && NearestLeg != INDEX_NONE)) continue;
		NearestLeg = Index;
		NearestPoint = Closest;
		NearestDistance = Distance;
	}
	if (NearestLeg == INDEX_NONE) return;
	// Armor damage is fixed independently of the trap's HP damage and is applied to exactly one entry.
	Armor->ResolveArmorHit(LegHurtboxes[NearestLeg], 1000.0f);
	FTerCombatHitDispatchParams Hit;
	Hit.SourceAbilitySystem = SourceASC;
	Hit.SourceObject = SourceTrap;
	Hit.Target = this;
	Hit.FixedDamage = FMath::Max(Damage, 0.0f);
	Hit.HitId = TEXT("SilkTrapReflectedExplosion");
	Hit.AttackSource = TerCombatGameplayTags::AttackSource_Player;
	Hit.AttackDirection = (NearestPoint - Location).GetSafeNormal();
	Hit.HitResult.HitObjectHandle = FActorInstanceHandle(this);
	Hit.HitResult.Component = LegHurtboxes[NearestLeg];
	Hit.HitResult.Location = Hit.HitResult.ImpactPoint = NearestPoint;
	Hit.HitResult.TraceStart = Location;
	Hit.HitResult.TraceEnd = NearestPoint;
	FTerCombatHitDispatcher::Dispatch(Hit);
	// Armor depletion is independent of HP damage (including a zero-damage blast).
	CheckBrokenLegs(&Hit.HitResult);
}

void ATerMuleCarrier::BreakFrontLegArmorForCheat()
{
	if (bDestroyed || !HasAuthority()) return;
	for (int32 Index = 0; Index < 2; ++Index)
		if (!BrokenLegs.Contains(TerMulePrivate::LegIds[Index])) Armor->ResolveArmorHit(LegHurtboxes[Index], 1000.0f);
	CheckBrokenLegs(nullptr);
}

void ATerMuleCarrier::KillForCheat()
{
	// 처형 중에는 처형 어빌리티가 끝을 맡는다(여기서 죽이면 피날레에 닿지 못한다).
	if (bDestroyed || bExecutionActive || !HasAuthority()) return;
	DestroyMule();
}

void ATerMuleCarrier::CheckBrokenLegs(const FHitResult* Hit)
{
	bool bChanged = false;
	for (int32 Index = 0; Index < 2; ++Index)
	{
		const FName Id = TerMulePrivate::LegIds[Index];
		FBossArmorEntryState State;
		if (BrokenLegs.Contains(Id) || !Armor->GetArmorEntryState(Id, State) || !State.bValid || State.CurrentArmor > 0) continue;
		BrokenLegs.Add(Id);
		bChanged = true;
		BrokenLegMask |= 1 << Index;
		PresentLegBreak(Index, Hit);
		// 부서진 다리는 남은 윗부분(그루터기)으로 판정을 옮긴다. 장갑은 이미 0이라 이후로는 HP만 깎인다.
		const FName Stump = Index == 0 ? StumpBoneFL : StumpBoneFR;
		if (GetMesh()->DoesSocketExist(Stump))
			LegHurtboxes[Index]->AttachToComponent(GetMesh(), FAttachmentTransformRules::SnapToTargetNotIncludingScale, Stump);
		else LegHurtboxes[Index]->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		// This is class-authored data; old placed actors may still serialize a previous bake.
		const auto& ConfiguredDebris = GetClass()->GetDefaultObject<ThisClass>()->LegDebris;
		const FTerMuleLegDebris* Part = ConfiguredDebris.FindByPredicate([Id](const FTerMuleLegDebris& Entry) { return Entry.EntryId == Id; });
		if (Part && Part->HiddenMaterialSlot != INDEX_NONE)
			GetMesh()->ShowMaterialSection(Part->HiddenMaterialSlot, 0, false, 0);
		else GetMesh()->HideBoneByName(TerMulePrivate::LegBones[Index], PBO_None);
		OnLegArmorBroken(Id);
	}
	if (bChanged) UpdateRigBrokenLegs();
	if ((BrokenLegMask & 3) == 3) EnterDownedState();
}

void ATerMuleCarrier::EnterDownedState()
{
	if (bCollapsedOnce || bDowned || bDestroyed) return;
	bCollapsedOnce = true;
	bDowned = true;
	DownedElapsed = 0.0f;
	RigDownedTime = 0.0;
	WakeProgress = 1.0f;
	WakeElapsed = FMath::Max(WakeElapsed, RiseDuration);
	BodyAimYaw = 0.0f;
	LegBreakReactionElapsed = 1.2f;
	bTurningWithLegs = false;
	DeploymentPhase = ETerMuleDeploymentPhase::Idle;
	PendingMineLandings.Reset();
	bQueueSpiders = false;
	GetCharacterMovement()->StopMovementImmediately();
	GetCharacterMovement()->DisableMovement();
	ExecutionBounds->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	OnMuleDowned();
}

bool ATerMuleCarrier::CanInteract_Implementation(const ATerCharacter* Interactor) const
{
	// 처형은 그로기 동안만: 쓰러진 뒤 1.1초부터 다시 일어나기 시작하기 전까지.
	if (!bDowned || bDestroyed || bExecutionActive || bRecovering || DownedElapsed < 1.1f || !IsValid(Interactor)) return false;
	const FVector Local = GetActorTransform().InverseTransformPosition(Interactor->GetActorLocation());
	return Local.X >= 150.0 && Local.X <= 480.0 && FMath::Abs(Local.Y) <= 160.0 && FMath::Abs(Local.Z) <= 220.0;
}

void ATerMuleCarrier::GetInteractionOptions_Implementation(const ATerCharacter* Interactor, TArray<FTerInteractionOption>& OutOptions) const
{
	OutOptions.Reset();
	if (!ITerInteractable::Execute_CanInteract(const_cast<ThisClass*>(this), Interactor)) return;
	FTerInteractionOption& Option = OutOptions.AddDefaulted_GetRef();
	Option.Target = const_cast<ThisClass*>(this);
	Option.StableId = TEXT("MuleExecute");
	Option.Prompt = NSLOCTEXT("TerEnemy", "MuleExecute", "처형");
}

bool ATerMuleCarrier::ExecuteInteractionOption_Implementation(ATerCharacter* Interactor, const FTerInteractionOption& Option)
{
	if (!HasAuthority() || Option.Target != this || Option.StableId != TEXT("MuleExecute")
		|| !ITerInteractable::Execute_CanInteract(this, Interactor)) return false;
	return UTerGameplayAbility_Execution::Start(Interactor, this);
}

bool ATerMuleCarrier::CanBeExecuted(const AActor* Executor) const
{
	const ATerCharacter* Character = Cast<ATerCharacter>(Executor);
	return HasAuthority() && Character && ITerInteractable::Execute_CanInteract(const_cast<ThisClass*>(this), Character);
}

void ATerMuleCarrier::BeginExecution(AActor* Executor)
{
	bExecutionActive = true;
	ExecutionBeat = ETerExecutionBeat::Climb;
	ExecutionBeatElapsed = 0.0f;
	ExecutionJolt = 0.0f;
	ExecutionBounds->SetCollisionEnabled(ECollisionEnabled::NoCollision);
}

UAnimMontage* ATerMuleCarrier::GetExecutionMontage(const ETerExecutionBeat Beat) const
{
	switch (Beat)
	{
	case ETerExecutionBeat::Climb: return ExecutionClimbMontage;
	case ETerExecutionBeat::Buck: return ExecutionClingMontage;
	case ETerExecutionBeat::Slash: return ExecutionSlashMontage;
	case ETerExecutionBeat::Leap: return ExecutionBackflipMontage;
	default: return nullptr;
	}
}

USceneComponent* ATerMuleCarrier::GetExecutionAnchor(const ETerExecutionBeat Beat, FName& OutSocket, FTransform& OutRelative) const
{
	// 오르기~고꾸라짐은 몸체 위, 베기부터는 머리 위. 앵커는 뼈에 붙으므로 날뛰는 몸을 그대로 따라간다.
	bool bHead = false;
	switch (Beat)
	{
	case ETerExecutionBeat::Slash: case ETerExecutionBeat::SlashHit: case ETerExecutionBeat::Leap: case ETerExecutionBeat::Finale:
		bHead = true;
		break;
	default:
		break;
	}
	const FName Bone = bHead ? ExecutionSlashBone : ExecutionMountBone;
	if (bDestroyed || !GetMesh()->DoesSocketExist(Bone)) return nullptr;
	const FTransform BoneWorld = GetMesh()->GetSocketTransform(Bone);
	const FRotator Facing(0.0, GetActorRotation().Yaw + (bHead ? 180.0 : 0.0), 0.0);
	const FVector Offset = GetActorRotation().RotateVector(bHead ? ExecutionSlashOffset : ExecutionMountOffset);
	OutSocket = Bone;
	OutRelative = FTransform(Facing, BoneWorld.GetLocation() + Offset).GetRelativeTransform(BoneWorld);
	return GetMesh();
}

void ATerMuleCarrier::NotifyExecutionBeat(const ETerExecutionBeat Beat)
{
	if (!bExecutionActive || bDestroyed) return;
	const FVector Head = GetMesh()->DoesSocketExist(ExecutionSlashBone) ? GetMesh()->GetSocketLocation(ExecutionSlashBone) : GetActorLocation();
	switch (Beat)
	{
	case ETerExecutionBeat::SlamImpact:
		SpawnExecutionFX(LegBreakFX, GetActorLocation() + GetActorForwardVector() * 300.0f - FVector(0, 0, 150), 2.0f);
		break;
	case ETerExecutionBeat::SlashHit:
	{
		// 베일 때마다 머릿속에서 폭발이 일어나 머리가 튄다. 튀는 방향과 폭발 자리는 매번 조금씩 다르다.
		ExecutionJolt = 1.0f;
		ExecutionJoltAxis = FVector2D(FMath::FRandRange(-1.0f, -0.4f), FMath::FRandRange(-1.0f, 1.0f));
		SpawnExecutionFX(LegBreakFX, Head + FMath::VRand() * FMath::FRandRange(10.0f, 45.0f), 0.9f);
		break;
	}
	case ETerExecutionBeat::Finale:
		DestroyMule(true);
		return;
	default:
		break;
	}
	// 연속 곡선(Buck -> Slam -> SlamImpact)은 비트가 바뀐 순간의 자세에서 출발한다.
	if (Beat == ETerExecutionBeat::Buck || Beat == ETerExecutionBeat::Slam || Beat == ETerExecutionBeat::SlamImpact
		|| Beat == ETerExecutionBeat::Slash)
	{
		ExecutionBeat = Beat;
		ExecutionBeatElapsed = 0.0f;
		ExecutionFromPitch = LastExecutionPitch;
		ExecutionFromOffset = LastExecutionOffset;
	}
}

void ATerMuleCarrier::NotifyExecutionEnded(const bool bCompleted)
{
	bExecutionActive = false;
	// 이미 터졌거나 레벨에서 빠지는 중이면 아무것도 하지 않는다. 중단이면 처형 연출 없이 바로 전원이 꺼지며 죽는다.
	if (bDestroyed || bEndingPlay || IsActorBeingDestroyed() || !HasAuthority() || GetWorld()->bIsTearingDown) return;
	DestroyMule();
}

void ATerMuleCarrier::SpawnExecutionFX(UNiagaraSystem* System, const FVector& Location, const float Scale) const
{
	if (System) UNiagaraFunctionLibrary::SpawnSystemAtLocation(GetWorld(), System, Location, FRotator::ZeroRotator,
		FVector(Scale), true, true, ENCPoolMethod::AutoRelease);
}

void ATerMuleCarrier::ApplyExecutionPose(double& Pitch, double& Roll, FVector& Offset, const float DeltaSeconds)
{
	ExecutionBeatElapsed += DeltaSeconds;
	ExecutionJolt = FMath::Max(0.0f, ExecutionJolt - DeltaSeconds * 3.0f);
	const double T = ExecutionBeatElapsed;
	const double BasePitch = Pitch;
	const FVector BaseOffset = Offset;
	switch (ExecutionBeat)
	{
	case ETerExecutionBeat::Buck:
	{
		// 놀란 말처럼 앞을 들어 올려 흔든다: 들어 올린 높이에서 크게 출렁이고 옆으로도 비튼다.
		const double Rise = FMath::SmoothStep(0.0, 0.55, T);
		Pitch = FMath::Lerp(ExecutionFromPitch, static_cast<double>(ExecutionBuckPitch), Rise) + 7.0 * Rise * FMath::Sin(T * 8.5);
		Roll = 6.0 * Rise * FMath::Sin(T * 5.3);
		Offset = FMath::Lerp(ExecutionFromOffset, FVector(0, -10, -35), Rise) + FVector(0, 0, 10.0 * Rise * FMath::Sin(T * 8.5));
		break;
	}
	case ETerExecutionBeat::Slam:
	{
		// 중심을 잃고 가속하며 앞으로 고꾸라진다. 바닥에 닿는 순간은 SlamImpact 비트가 정한다.
		const double Fall = FMath::Square(FMath::Clamp(T / 0.35, 0.0, 1.0));
		Pitch = FMath::Lerp(ExecutionFromPitch, static_cast<double>(ExecutionSlamPitch), Fall);
		Offset = FMath::Lerp(ExecutionFromOffset, BaseOffset - FVector(0, 0, 15), Fall);
		break;
	}
	case ETerExecutionBeat::SlamImpact:
	{
		// 바닥에 부딪혀 튕긴 뒤 원래 엎드린 자세로 가라앉는다.
		const double Decay = FMath::Exp(-T * 5.0) * FMath::Cos(T * 14.0);
		Pitch = BasePitch + (ExecutionFromPitch - BasePitch) * Decay;
		Offset = BaseOffset + (ExecutionFromOffset - BaseOffset) * Decay;
		break;
	}
	default:
		break;
	}
	// 검 꽂힘과 머릿속 폭발: 짧게 튀었다가 감쇠한다.
	Pitch += 5.0 * ExecutionJolt * ExecutionJoltAxis.X;
	Roll += 4.0 * ExecutionJolt * ExecutionJoltAxis.Y;
	LastExecutionPitch = Pitch;
	LastExecutionOffset = Offset;
}

void ATerMuleCarrier::FinishExecution()
{
	if (HasAuthority() && bDowned && !bDestroyed) DestroyMule();
}

void ATerMuleCarrier::PresentLegBreak(const int32 LegIndex, const FHitResult* Hit)
{
	const FVector Origin = LegHurtboxes[LegIndex]->GetComponentLocation();
	FVector Away = (GetActorLocation() - Origin).GetSafeNormal2D();
	if (Hit && !Hit->TraceStart.Equals(Hit->TraceEnd))
		Away = (GetActorLocation() - Hit->TraceStart).GetSafeNormal2D();
	if (Away.IsNearlyZero()) Away = -GetActorForwardVector();
	LegBreakPushWorld = Away;
	LegBreakReactionElapsed = 0.0f;
	GetCharacterMovement()->StopMovementImmediately();
	if (LegBreakFX) UNiagaraFunctionLibrary::SpawnSystemAtLocation(GetWorld(), LegBreakFX,
		Origin, Away.Rotation(), FVector::OneVector, true, true, ENCPoolMethod::AutoRelease);
	if (UTerArmorPresentationSubsystem* Presentation = GetWorld()->GetSubsystem<UTerArmorPresentationSubsystem>())
	{
		const auto& ConfiguredDebris = GetClass()->GetDefaultObject<ThisClass>()->LegDebris;
		const FTerMuleLegDebris* Part = ConfiguredDebris.FindByPredicate([LegIndex](const FTerMuleLegDebris& Entry)
		{ return Entry.EntryId == TerMulePrivate::LegIds[LegIndex]; });
		if (Part) SpawnPartDebris(*Part, Origin, Away, GetVelocity() + Away * 100.0f);
	}
}

void ATerMuleCarrier::SpawnPartDebris(const FTerMuleLegDebris& Part, const FVector& Origin, const FVector& Away, const FVector& Velocity) const
{
	UTerArmorPresentationSubsystem* Presentation = GetWorld()->GetSubsystem<UTerArmorPresentationSubsystem>();
	if (!Presentation || Part.Pieces.IsEmpty()) return;
	TArray<FTerArmorDebrisPiece> Pieces = Part.Pieces;
	const FName Root = GetMesh()->GetBoneName(0);
	const FTransform RootWorld = GetMesh()->GetSocketTransform(Root);
	for (FTerArmorDebrisPiece& Piece : Pieces)
	{
		// Snapshot before HideBoneByName zeroes this subtree; queued pieces use the visible root.
		const FTransform World = Piece.BoneLocalTransform * GetMesh()->GetSocketTransform(Piece.Bone);
		Piece.BoneLocalTransform = World.GetRelativeTransform(RootWorld);
		Piece.Bone = Root;
		Piece.LaunchDirection = RootWorld.InverseTransformVectorNoScale(Away);
	}
	Presentation->SpawnDebris(Pieces, GetMesh(), Origin, Velocity, true);
}

void ATerMuleCarrier::DestroyMule(const bool bExecutionFinale)
{
	if (bDestroyed) return;
	bDestroyed = true;
	AbilitySystem->SetNumericAttributeBase(UTerEnemyAttributeSet::GetHealthAttribute(), 0);
	AbilitySystem->SetLooseGameplayTagCount(TerCombatGameplayTags::State_Dead, 1);
	FTerDamageResolution Resolution;
	Resolution.bKilled = true;
	Combat->HandleDamageResolved(FTerGameplayEffectContext(), FTerCombatHitData(), Resolution);
	GetCharacterMovement()->DisableMovement();
	if (bExecutionFinale)
	{
		SetActorTickEnabled(false);
		SetActorEnableCollision(false);
		// 큰 폭발과 함께 머리가 목에서, 네 다리가 골반에서 떨어져 나가고 남은 몸체가 무너진다.
		// 덩어리들이 지금 자세를 넘겨받으므로 메시는 숨기고 리그·포즈 갱신도 멈춘다.
		SpawnExecutionFX(ExplosionFX, GetDefaultLockOnPivotLocation(), 5.0f);
		SpawnWreckChunks();
		GetMesh()->SetVisibility(false, true);
		GetMesh()->SetComponentTickEnabled(false);
		ProceduralRig->SetComponentTickEnabled(false);
		OnMuleDestroyed();
		SetLifeSpan(FMath::Max(DeathLifeSpan, 0.1f));
		return;
	}
	BeginPowerDown();
}

void ATerMuleCarrier::BeginPowerDown()
{
	// 맞을 판정은 모두 끄고, 캡슐은 폰만 막는 시체로 남긴다.
	BodyHurtbox->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	for (UAIHurtboxComponent* Leg : LegHurtboxes) Leg->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	ExecutionBounds->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	GetCapsuleComponent()->SetCollisionResponseToAllChannels(ECR_Ignore);
	GetCapsuleComponent()->SetCollisionResponseToChannel(ECC_Pawn, ECR_Block);
	// 자기가 깐 지뢰는(멀리 걸어간 뒤라도) 그 자리에서 아무도 다치지 않게 터진다. 거미와 남이 깐 지뢰는 그대로 둔다.
	for (const TWeakObjectPtr<ATerSilkTrap>& Trap : LiveTraps)
		if (Trap.IsValid() && !Trap->IsA<ATerSilkTrapSpider>() && Trap->GetTrapState() != ETerSilkTrapState::Dead) Trap->DetonateForCheat();
	PendingMineLandings.Reset();
	DeploymentPhase = ETerMuleDeploymentPhase::Idle;
	bQueueSpiders = false;
	// 엎드렸거나 일어나던 중이면 리그 엎드림 시각을 그 자리에 고정하고 다리 힘이 빠지며 바닥에 내려앉는다.
	bDiedWhileDown = bDowned;
	bRecovering = false;
	PowerDownFromPose = BodyPresentation;
	DeathWakeProgress = WakeProgress;
	bCorpseImpactDone = false;
	bCorpseHeadBroken = false;
	bPoweringDown = true;
	CorpseElapsed = 0.0f;
	PowerDownBursts = 0;
	CorpseSpidersSpawned = 0;
	OnMuleDestroyed();
	SetActorTickEnabled(true);
}

void ATerMuleCarrier::UpdateCorpse(const float DeltaSeconds)
{
	CorpseElapsed += DeltaSeconds;
	// 바닥에 닿는 순간과 머리 파괴는 자세가 굳기 전에 일어난다.
	const float Settle = FMath::Max(PowerDownDuration - 0.2f, 0.3f);
	const float ImpactTime = FMath::Min(bDiedWhileDown ? GroggyImpactTime : StandingImpactTime, Settle);
	if (bPoweringDown)
	{
		// 몸체 곳곳이 연달아 터지며 동력이 빠진다(가장 큰 폭발은 바닥에 닿을 때).
		static constexpr float BurstTimes[] = {0.0f, 0.3f, 0.6f, 0.9f};
		constexpr int32 BurstCount = UE_ARRAY_COUNT(BurstTimes);
		while (PowerDownBursts < BurstCount && CorpseElapsed >= BurstTimes[PowerDownBursts])
		{
			SpawnExecutionFX(LegBreakFX, GetDefaultLockOnPivotLocation() + FMath::VRand() * FMath::FRandRange(20.0f, 90.0f), 1.1f);
			++PowerDownBursts;
		}
		FTransform Pose = PowerDownFromPose;
		double Fall;
		if (bDiedWhileDown)
		{
			// 다리 실린더 힘이 빠진다: 리그가 다리를 벌려 펴고(WakeProgress 1→0) 받쳐 주지 못한 몸체가 앞을 내린 채 바닥에 내려앉는다.
			Fall = FMath::Square(FMath::Clamp(CorpseElapsed / ImpactTime, 0.0f, 1.0f));
			WakeProgress = static_cast<float>(1.0 - Fall);
			const FTransform Target(FQuat(FVector::ForwardVector, FMath::DegreesToRadians(-4.0)),
				FVector(0.0, PowerDownFromPose.GetTranslation().Y, -DownedDeathDrop));
			Pose.Blend(PowerDownFromPose, Target, static_cast<float>(Fall));
		}
		else
		{
			// 오른쪽 다리는 디딘 채 몸체가 왼쪽(+X)으로 점점 빠르게 넘어가고, 쿵 닿으면 살짝 튀었다가 바닥에 박힌다.
			// 깨어나던 중이면(리그가 이미 몸을 낮춤) 그때의 기상 정도만큼만 넘어간다.
			Fall = FMath::Square(FMath::Clamp((CorpseElapsed - 0.3f) / FMath::Max(ImpactTime - 0.3f, 0.1f), 0.0f, 1.0f));
			const double After = FMath::Max(CorpseElapsed - ImpactTime, 0.0f);
			const double Bounce = After > 0.0 ? 6.0 * FMath::Sin(FMath::Min(After / 0.3, 1.0) * UE_DOUBLE_PI) : 0.0;
			const double Embed = SlumpEmbed * FMath::SmoothStep(0.0, 0.4, After);
			const double Weight = DeathWakeProgress;
			const FQuat Tilt = FQuat(FVector::RightVector, FMath::DegreesToRadians(SlumpRoll * Weight * Fall))
				* FQuat(FVector::ForwardVector, FMath::DegreesToRadians(SlumpPitch * Weight * Fall));
			Pose.SetRotation((Tilt * PowerDownFromPose.GetRotation()).GetNormalized());
			Pose.AddToTranslation(FVector(SlumpShift * Fall, 0.0, Bounce - SlumpDrop * Fall - Embed) * Weight);
		}
		const double Twitch = (1.0 - Fall) * FMath::Sin(CorpseElapsed * 23.0) * (FMath::Sin(CorpseElapsed * 5.0) > 0.3 ? 1.0 : 0.0);
		Pose.AddToTranslation(FVector(0, 0, 4.0 * Twitch));
		Pose.SetRotation((FQuat(FVector::RightVector, FMath::DegreesToRadians(1.5 * Twitch)) * Pose.GetRotation()).GetNormalized());
		BodyPresentation = Pose;
		if (CorpseElapsed >= PowerDownDuration)
		{
			// 시체로 굳힌다: 리그와 포즈 갱신을 멈춰 마지막 자세를 남기고, 이후로는 프레임 비용이 없다.
			bPoweringDown = false;
			ProceduralRig->SetComponentTickEnabled(false);
			GetMesh()->SetComponentTickEnabled(false);
		}
	}
	if (!bCorpseImpactDone && CorpseElapsed >= ImpactTime)
	{
		bCorpseImpactDone = true;
		// 무거운 몸체가 닿은 자리(서서 사망은 왼쪽 옆구리 아래, 그로기 사망은 머리 아래)에서 흙이 터진다.
		const FVector Ground = GetActorLocation() - FVector(0, 0, GetCapsuleComponent()->GetScaledCapsuleHalfHeight())
			+ (bDiedWhileDown ? GetActorForwardVector() * 150.0f : GetActorRightVector() * -130.0f);
		SpawnExecutionFX(GroundImpactFX, Ground, 1.6f);
		if (!bDiedWhileDown) SpawnExecutionFX(ExplosionFX, GetDefaultLockOnPivotLocation(), 2.0f);
	}
	if (bDiedWhileDown && !bCorpseHeadBroken && CorpseElapsed >= FMath::Min(GroggyHeadBreakTime, Settle))
	{
		// 머리가 터져 날아가고, 그 속에 있던 거미들이 드러난다.
		bCorpseHeadBroken = true;
		CorpseSpiderOrigin = GetMesh()->DoesSocketExist(ExecutionSlashBone)
			? GetMesh()->GetSocketLocation(ExecutionSlashBone) : GetDefaultLockOnPivotLocation();
		SpawnWreckChunks(TEXT("Head"));
		GetMesh()->HideBoneByName(ExecutionSlashBone, PBO_None);
	}
	const float SpiderDelay = bDiedWhileDown ? GroggySpiderDelay : CorpseSpiderDelay;
	while (CorpseSpidersSpawned < CorpseSpiderCount && (!bDiedWhileDown || bCorpseHeadBroken)
		&& CorpseElapsed >= SpiderDelay + CorpseSpidersSpawned * CorpseSpiderInterval)
		SpawnCorpseSpider(CorpseSpidersSpawned++);
	if (!bPoweringDown && CorpseSpidersSpawned >= CorpseSpiderCount) SetActorTickEnabled(false);
}

void ATerMuleCarrier::SpawnCorpseSpider(const int32 Index)
{
	if (!SpiderClass) return;
	USkeletalMeshComponent* Body = GetMesh();
	const FVector Up = FVector::UpVector;
	const FVector Pivot = GetDefaultLockOnPivotLocation();
	// 서서 죽은 시체는 머리 속에서, 그로기 사망은 머리가 날아간 자리에서 나타난다.
	const FVector Start = bCorpseHeadBroken ? CorpseSpiderOrigin
		: (Body->DoesSocketExist(ExecutionSlashBone) ? Body->GetSocketLocation(ExecutionSlashBone) : Pivot);
	// 몸 위를 지나 다리 하나를 타고 내려간다. 서서 죽으면 왼쪽이 깔리므로 오른쪽 둘과 왼쪽 뒷다리, 그로기 사망은 앞다리 둘과 오른쪽 뒷다리.
	static constexpr int32 StandingLegs[] = {3, 1, 2};
	static constexpr int32 GroggyLegs[] = {1, 0, 3};
	const int32 Leg = (bDiedWhileDown ? GroggyLegs : StandingLegs)[Index % 3];
	const FString Prefix = TerMulePrivate::LegIds[Leg].ToString();
	TArray<FName, TInlineAllocator<6>> Chain;
	Chain.Add(FName(*(Prefix + TEXT("_Upper"))));
	Chain.Add(FName(*(Prefix + TEXT("_Mid"))));
	// 온전한 다리는 무릎(Lower00)을 넘어 정강이(Lower08, Lower05)를 타고 발끝(Lower02)까지, 부서진 다리는 그루터기(Mid)까지.
	if ((BrokenLegMask & (1 << Leg)) == 0)
		for (const TCHAR* Suffix : {TEXT("_Lower00"), TEXT("_Lower08"), TEXT("_Lower05"), TEXT("_Lower02")}) Chain.Add(FName(*(Prefix + Suffix)));
	bool bHasChain = true;
	for (const FName Bone : Chain) bHasChain &= Body->DoesSocketExist(Bone);
	// 거미 액터 위치는 발보다 이만큼 위다(착지 오프셋과 같다).
	const float SpiderHalfHeight = SpiderClass->GetDefaultObject<ATerSilkTrapSpider>()->GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
	const double Lift = FMath::Max(SpiderHalfHeight - 37.0f, 0.0f) + 5.0;
	TArray<FVector> Path;
	Path.Add(Start);
	FVector Desired;
	if (bHasChain)
	{
		// 메시 표면은 베이크한 조각 메시들의 박스로 잡는다(시체 메시는 충돌이 없다). 숨긴 뼈(날아간 머리)와 부서진 앞다리 조각은 뺀다.
		struct FPieceBox { FTransform World; FBox Local; };
		TArray<FPieceBox> Boxes;
		const ThisClass* Defaults = GetClass()->GetDefaultObject<ThisClass>();
		auto AddPart = [&](const FTerMuleLegDebris& Part)
		{
			for (const FTerArmorDebrisPiece& Piece : Part.Pieces)
				if (Piece.Mesh && Body->DoesSocketExist(Piece.Bone) && !Body->IsBoneHiddenByName(Piece.Bone))
					Boxes.Add({Piece.BoneLocalTransform * Body->GetSocketTransform(Piece.Bone), Piece.Mesh->GetBoundingBox()});
		};
		for (const FTerMuleLegDebris& Part : Defaults->ExecutionDebris) AddPart(Part);
		for (const FTerMuleLegDebris& Part : Defaults->LegDebris)
		{
			// 앞다리 파괴 조각은 EntryId(Leg_FL..)로 다리를 찾고, 이미 부서진 다리 것은 뺀다.
			int32 LegIndex = INDEX_NONE;
			for (int32 Candidate = 0; Candidate < UE_ARRAY_COUNT(TerMulePrivate::LegIds); ++Candidate)
				if (TerMulePrivate::LegIds[Candidate] == Part.EntryId) LegIndex = Candidate;
			if (LegIndex != INDEX_NONE && (BrokenLegMask & (1 << LegIndex)) == 0) AddPart(Part);
		}
		// Origin에서 Dir로 나가며 이어진 형상(12cm 틈까지)을 다 빠져나간 거리. 박스는 실제 표면보다 조금 바깥이라 겹치지 않는다.
		auto Exit = [&Boxes](const FVector& Origin, const FVector& Dir)
		{
			double T = 0.0;
			for (int32 Pass = 0; Pass < 8; ++Pass)
			{
				double Next = T;
				for (const FPieceBox& Box : Boxes)
				{
					const FVector O = Box.World.InverseTransformPosition(Origin);
					const FVector D = Box.World.InverseTransformVector(Dir);
					double T0 = -UE_BIG_NUMBER, T1 = UE_BIG_NUMBER;
					bool bHit = true;
					for (int32 Axis = 0; Axis < 3 && bHit; ++Axis)
					{
						if (FMath::Abs(D[Axis]) < UE_KINDA_SMALL_NUMBER)
						{
							bHit = O[Axis] >= Box.Local.Min[Axis] && O[Axis] <= Box.Local.Max[Axis];
							continue;
						}
						double A = (Box.Local.Min[Axis] - O[Axis]) / D[Axis];
						double B = (Box.Local.Max[Axis] - O[Axis]) / D[Axis];
						if (A > B) Swap(A, B);
						T0 = FMath::Max(T0, A);
						T1 = FMath::Min(T1, B);
					}
					if (bHit && T0 <= T1 && T0 <= T + 12.0 && T1 > Next) Next = T1;
				}
				if (Next <= T) break;
				T = FMath::Min(Next, 200.0);
			}
			return T;
		};
		// 머리 속에서 윗면으로 솟아 나와 몸 윗면을 따라 그 다리의 골반 위까지 간다.
		const FVector Hip = Body->GetSocketLocation(Chain[0]);
		for (int32 Step = 0; Step <= 4; ++Step)
		{
			const FVector Inside = FMath::Lerp(Start, Hip, Step / 4.0);
			Path.Add(Inside + Up * (Exit(Inside, Up) + Lift));
		}
		// 다리 뼈마다 다리 방향에 수직인 위·바깥쪽 표면을 밟는다.
		FVector Out = (Body->GetSocketLocation(Chain.Last()) - Pivot).GetSafeNormal2D();
		if (Out.IsNearlyZero()) Out = GetActorRightVector();
		for (int32 Bone = 1; Bone < Chain.Num(); ++Bone)
		{
			const FVector At = Body->GetSocketLocation(Chain[Bone]);
			const FVector Along = (Body->GetSocketLocation(Chain[FMath::Min(Bone + 1, Chain.Num() - 1)])
				- Body->GetSocketLocation(Chain[Bone - 1])).GetSafeNormal();
			FVector Normal = (Up - Along * (Up | Along)).GetSafeNormal();
			Normal = Normal.IsNearlyZero() ? Out : (Normal + (Out - Along * (Out | Along)) * 0.35).GetSafeNormal();
			Path.Add(At + Normal * (Exit(At, Normal) + Lift));
		}
		Desired = Body->GetSocketLocation(Chain.Last()) + Out * 40.0f;
	}
	else
	{
		// 뼈가 없으면 머리 옆과 몸체 옆을 타고 내려간다(오른쪽, 왼쪽, 앞).
		const float Side = Index % 3 == 0 ? 1.0f : (Index % 3 == 1 ? -1.0f : 0.0f);
		const FVector Right = GetActorRightVector();
		const FVector Forward = GetActorForwardVector();
		Path.Add(Start + Up * 50.0f);
		Path.Add(Start + Right * (Side * 90.0f) + Forward * (Side == 0.0f ? 70.0f : 0.0f) + Up * 30.0f);
		Path.Add(Pivot + Right * (Side * 160.0f) + Forward * (Side == 0.0f ? 200.0f : 40.0f));
		Desired = GetActorLocation() + Right * (Side * 300.0f) + Forward * (Side == 0.0f ? 380.0f : 140.0f);
	}
	FVector Landing;
	if (!FindLandingLocation(Desired, Landing))
		Landing = FVector(Desired.X, Desired.Y, GetActorLocation().Z - GetCapsuleComponent()->GetScaledCapsuleHalfHeight());
	Path.Add(Landing + Up * Lift);
	FActorSpawnParameters Params;
	Params.Owner = this;
	Params.Instigator = this;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	ATerSilkTrapSpider* Spider = GetWorld()->SpawnActor<ATerSilkTrapSpider>(SpiderClass, Start,
		FRotator(0.0, (Landing - Start).GetSafeNormal2D().Rotation().Yaw, 0.0), Params);
	if (!Spider) return;
	Spider->SetActorLocation(Start, false, nullptr, ETeleportType::TeleportPhysics);
	Spider->GetCapsuleComponent()->IgnoreActorWhenMoving(this, true);
	SpiderGroup->SetTarget(UGameplayStatics::GetPlayerPawn(this, 0));
	Spider->SetAttackGroup(SpiderGroup);
	Spider->CrawlDownCarrier(Path, CorpseSpiderCrawlSpeed);
}

void ATerMuleCarrier::SpawnWreckChunks(const FName OnlyEntry)
{
	const FVector Body = GetDefaultLockOnPivotLocation();
	const auto& Configured = GetClass()->GetDefaultObject<ThisClass>()->ExecutionDebris;
	struct FChunk
	{
		const FTerMuleLegDebris* Part = nullptr;
		TArray<FTransform, TInlineAllocator<48>> World;
		FVector Center = FVector::ZeroVector;
	};
	TArray<FChunk, TInlineAllocator<6>> Chunks;
	// 모든 조각의 자리를 같은 프레임의 현재 자세에서 먼저 잡아 둔다(메시를 숨기기 전).
	for (const FTerMuleLegDebris& Part : Configured)
	{
		if (!OnlyEntry.IsNone() && Part.EntryId != OnlyEntry) continue;
		FChunk& Chunk = Chunks.AddDefaulted_GetRef();
		Chunk.Part = &Part;
		for (const FTerArmorDebrisPiece& Piece : Part.Pieces)
		{
			const FTransform World = GetMesh()->DoesSocketExist(Piece.Bone)
				? Piece.BoneLocalTransform * GetMesh()->GetSocketTransform(Piece.Bone) : GetMesh()->GetComponentTransform();
			Chunk.World.Add(World);
			Chunk.Center += World.GetLocation();
		}
		if (!Chunk.World.IsEmpty()) Chunk.Center /= Chunk.World.Num();
	}
	FActorSpawnParameters Params;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	auto Configure = [](UStaticMeshComponent* Component)
	{
		Component->SetMobility(EComponentMobility::Movable);
		Component->SetCanEverAffectNavigation(false);
		Component->SetGenerateOverlapEvents(false);
		Component->SetCollisionObjectType(ECC_PhysicsBody);
		Component->SetCollisionResponseToAllChannels(ECR_Ignore);
		Component->SetCollisionResponseToChannel(ECC_WorldStatic, ECR_Block);
		Component->SetCollisionResponseToChannel(ECC_WorldDynamic, ECR_Block);
		Component->SetCollisionResponseToChannel(TerObjectType::Obstacle, ECR_Block);
		Component->SetCollisionEnabled(ECollisionEnabled::PhysicsOnly);
	};
	for (const FChunk& Chunk : Chunks)
	{
		const TArray<FTerArmorDebrisPiece>& Pieces = Chunk.Part->Pieces;
		if (Pieces.IsEmpty()) continue;
		// 가장 큰 조각을 물리 몸체로 삼고 나머지를 같은 자리에 용접해 한 덩어리로 날린다.
		int32 RootIndex = 0;
		for (int32 Index = 1; Index < Pieces.Num(); ++Index)
			if (Pieces[Index].Mesh && (!Pieces[RootIndex].Mesh
				|| Pieces[Index].Mesh->GetBounds().SphereRadius > Pieces[RootIndex].Mesh->GetBounds().SphereRadius)) RootIndex = Index;
		if (!Pieces[RootIndex].Mesh) continue;
		AStaticMeshActor* Actor = GetWorld()->SpawnActor<AStaticMeshActor>(AStaticMeshActor::StaticClass(), Chunk.World[RootIndex], Params);
		if (!Actor) continue;
		Actor->SetActorTickEnabled(false);
		UStaticMeshComponent* Root = Actor->GetStaticMeshComponent();
		Configure(Root);
		Root->SetStaticMesh(Pieces[RootIndex].Mesh);
		Actor->SetActorTransform(Chunk.World[RootIndex]);
		for (int32 Index = 0; Index < Pieces.Num(); ++Index)
		{
			if (Index == RootIndex || !Pieces[Index].Mesh) continue;
			UStaticMeshComponent* Piece = NewObject<UStaticMeshComponent>(Actor);
			Configure(Piece);
			Piece->SetStaticMesh(Pieces[Index].Mesh);
			Piece->SetWorldTransform(Chunk.World[Index]);
			Piece->RegisterComponent();
			Piece->AttachToComponent(Root, FAttachmentTransformRules(EAttachmentRule::KeepWorld, true));
		}
		const FName Id = Chunk.Part->EntryId;
		FVector Away = (Chunk.Center - Body).GetSafeNormal2D();
		if (Away.IsNearlyZero()) Away = GetActorForwardVector();
		FVector Velocity = Away * 350.0f + FVector(0, 0, 300);
		if (Id == TEXT("Head")) Velocity = GetActorForwardVector() * 350.0f + FVector(0, 0, 750);
		else if (Id == TEXT("Body")) Velocity = FVector(0, 0, 150);
		Root->SetSimulatePhysics(true);
		Root->SetPhysicsLinearVelocity(Velocity);
		Root->SetPhysicsAngularVelocityInDegrees(FMath::VRand() * (Id == TEXT("Body") ? 40.0f : 220.0f));
		Actor->SetLifeSpan(FMath::Max(ExecutionWreckLifeSpan, 0.1f));
		if (Id != TEXT("Body")) SpawnExecutionFX(Id == TEXT("Head") ? ExplosionFX : LegBreakFX, Chunk.Center, Id == TEXT("Head") ? 2.5f : 1.5f);
	}
}

void ATerMuleCarrier::Tick(const float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (!HasAuthority()) return;
	if (bDestroyed)
	{
		UpdateCorpse(DeltaSeconds);
		return;
	}
	if (bDowned)
	{
		UpdateBodyPresentation(DeltaSeconds);
		return;
	}
	UpdateDeployment(DeltaSeconds);
	if (LegBreakReactionElapsed < 1.2f)
	{
		GetCharacterMovement()->StopMovementImmediately();
		UpdateBodyPresentation(DeltaSeconds);
		return;
	}
	APawn* Player = UGameplayStatics::GetPlayerPawn(this, 0);
	const double Distance = IsValid(Player) ? FVector::Dist2D(Player->GetActorLocation(), GetActorLocation()) : UE_BIG_NUMBER;
	if (Distance > AggroRadius)
	{
		UpdateBodyPresentation(DeltaSeconds);
		if (!GetVelocity().IsNearlyZero()) GetCharacterMovement()->StopMovementImmediately();
		return;
	}
	BeginEngagement();
	SpiderGroup->SetTarget(Player);
	const FVector Direction = (Player->GetActorLocation() - GetActorLocation()).GetSafeNormal2D();
	if (WakeProgress >= 1.0f && DeploymentPhase == ETerMuleDeploymentPhase::Idle)
	{
		// 목표 거리 주변 75cm에서는 정지해 전후 이동이 반복되지 않게 한다.
		const double DistanceError = Distance - FollowStopDistance;
		const bool bTranslating = FMath::Abs(DistanceError) > 75.0;
		UpdateFacing(Direction, DeltaSeconds, bTranslating);
		if (bTranslating)
			AddMovementInput(Direction * FMath::Sign(DistanceError));
		else if (!GetVelocity().IsNearlyZero()) GetCharacterMovement()->StopMovementImmediately();
	}
	UpdateBodyPresentation(DeltaSeconds);
	if (DeploymentPhase != ETerMuleDeploymentPhase::Idle) return;
	const double Now = GetWorld()->GetTimeSeconds();
	HasLiveTraps();
	if (bWaitingForWaveEnd && LiveTraps.IsEmpty())
	{
		bWaitingForWaveEnd = false;
		NextDeploymentTime = Now + FMath::Max(DeploymentCooldown, 0.0f);
	}
	if (Now >= NextDeploymentTime && LiveTraps.IsEmpty()
		&& (WakeProgress < 1.0f || FVector::DotProduct(GetActorForwardVector(), Direction) > 0.9)) DeployTraps();
}

bool ATerMuleCarrier::HasLiveTraps()
{
	LiveTraps.RemoveAllSwap([](const TWeakObjectPtr<ATerSilkTrap>& Trap)
	{
		return !Trap.IsValid() || Trap->GetTrapState() == ETerSilkTrapState::Dead;
	});
	return !LiveTraps.IsEmpty();
}

void ATerMuleCarrier::BeginEngagement()
{
	if (bEngaged) return;
	bEngaged = true;
	for (float& Progress : RiseSteamProgress) Progress = FMath::FRandRange(0.12f, 0.8f);
	NextDeploymentTime = GetWorld()->GetTimeSeconds() + FMath::Max(FirstLaunchDelay, 0.0f);
}

void ATerMuleCarrier::UpdateFacing(const FVector& Direction, const float DeltaSeconds, const bool bTranslating)
{
	if (Direction.IsNearlyZero()) return;
	const float TargetYaw = Direction.Rotation().Yaw;
	const float Threshold = FMath::Clamp(BodyTurnThreshold, 1.0f, 45.0f);
	const float StopAngle = FMath::Clamp(BodyTurnStopAngle, 0.0f, Threshold * 0.5f);
	const float Error = FMath::FindDeltaAngleDegrees(GetActorRotation().Yaw, TargetYaw);
	if (bTranslating) bTurningWithLegs = false;
	else if (FMath::Abs(Error) > Threshold) bTurningWithLegs = true;
	else if (FMath::Abs(Error) <= StopAngle) bTurningWithLegs = false;
	if (bTranslating || bTurningWithLegs)
		SetActorRotation(FMath::RInterpConstantTo(GetActorRotation(), FRotator(0, TargetYaw, 0), DeltaSeconds, TurnSpeed));
	const float RemainingYaw = FMath::FindDeltaAngleDegrees(GetActorRotation().Yaw, TargetYaw);
	const float Aim = bTranslating ? 0.0f : FMath::Clamp(RemainingYaw, -Threshold, Threshold);
	BodyAimYaw = FMath::FInterpConstantTo(BodyAimYaw, Aim, DeltaSeconds, 90.0f);
}

void ATerMuleCarrier::UpdateBodyPresentation(const float DeltaSeconds)
{
	PresentationTime += DeltaSeconds;
	if (bDowned)
	{
		DownedElapsed += DeltaSeconds;
		// 그로기가 끝나면(처형 중이 아닐 때) 부서진 앞다리로 다시 일어나기 시작한다. 이때부터 처형할 수 없다.
		if (!bRecovering && !bExecutionActive && DownedElapsed >= GroggyDuration)
		{
			bRecovering = true;
			RecoverElapsed = 0.0f;
			RecoverFromPose = BodyPresentation;
			ExecutionBounds->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			if (RiseSteamFX) for (int32 Outlet = 0; Outlet < 12; Outlet += 3) EmitSteamOutlet(Outlet + 1);
		}
		const double Alpha = FMath::SmoothStep(0.0f, 1.1f, DownedElapsed);
		const double Struggle = FMath::SmoothStep(1.1f, 1.6f, DownedElapsed);
		double Pitch = -24.0 * Alpha + 1.2 * Struggle * FMath::Sin(DownedElapsed * 7.0);
		double Roll = 0.0;
		FVector Offset(0, 30.0 * Alpha, -100.0 * Alpha + 2.0 * Struggle * FMath::Sin(DownedElapsed * 8.0));
		if (bExecutionActive) ApplyExecutionPose(Pitch, Roll, Offset, DeltaSeconds);
		// 메시 공간: X축 회전이 몸의 앞뒤 기울기(피치), +Y(앞) 축 회전이 좌우 기울기.
		BodyPresentation = FTransform(FQuat(FVector::ForwardVector, FMath::DegreesToRadians(Pitch))
			* FQuat(FVector::RightVector, FMath::DegreesToRadians(Roll)), Offset);
		if (bRecovering)
		{
			RecoverElapsed += DeltaSeconds;
			const double A = FMath::SmoothStep(0.0f, 1.0f, FMath::Clamp(RecoverElapsed / FMath::Max(RecoverDuration, 0.2f), 0.0f, 1.0f));
			// 리그의 엎드림 시각을 거꾸로 감아 발을 엎드리기 전에 디딘 자리로 되돌린다(뒷다리 버둥거림도 함께 풀린다).
			RigDownedTime = 1.6 * (1.0 - A);
			// 엎드린 자세에서 그루터기로 선 자세로, 힘겹게 떨며 몸을 일으킨다.
			const FTransform Stand(FQuat(FVector::ForwardVector, FMath::DegreesToRadians(BrokenStancePitch)), FVector(0, 0, -BrokenStanceDrop));
			FTransform Pose;
			Pose.Blend(RecoverFromPose, Stand, A);
			const double Effort = FMath::Sin(UE_PI * A);
			Pose.AddToTranslation(FVector(0, 0, 6.0 * Effort * FMath::Sin(RecoverElapsed * 19.0)));
			Pose.SetRotation((FQuat(FVector::RightVector, FMath::DegreesToRadians(3.0 * Effort * FMath::Sin(RecoverElapsed * 11.0)))
				* Pose.GetRotation()).GetNormalized());
			BodyPresentation = Pose;
			if (RecoverElapsed >= RecoverDuration)
			{
				bRecovering = false;
				bDowned = false;
				RigDownedTime = -1.0;
				GetCharacterMovement()->SetMovementMode(MOVE_Walking);
			}
		}
		else RigDownedTime = DownedElapsed;
		UpdateSteam(DeltaSeconds);
		return;
	}
	if (bEngaged) WakeElapsed += DeltaSeconds;
	WakeProgress = FMath::Clamp(WakeElapsed / FMath::Max(RiseDuration, 1.0f), 0.0f, 1.0f);
	const double IdleWeight = bEngaged
		? FMath::Clamp(1.0 - GetVelocity().Size2D() / FMath::Max(FollowSpeed, 1.0f), 0.0, 1.0) : 0.0;
	double Height = IdleBobHeight * FMath::Sin(PresentationTime * 1.6) * IdleWeight;
	double Pitch = FMath::DegreesToRadians(0.65 * FMath::Sin(PresentationTime * 1.1) * IdleWeight);
	double Roll = FMath::DegreesToRadians(0.45 * FMath::Sin(PresentationTime * 0.83) * IdleWeight);
	if (DeploymentPhase != ETerMuleDeploymentPhase::Idle)
	{
		Pitch = Roll = 0;
		if (DeploymentPhase == ETerMuleDeploymentPhase::MineWindup)
			Height = LaunchBodyLift * FMath::SmoothStep(0.0f, 1.0f, FMath::Clamp(PhaseElapsed / FMath::Max(MineWindupTime, 0.05f), 0.0f, 1.0f));
		else if (DeploymentPhase == ETerMuleDeploymentPhase::MineRecovery)
		{
			const double Alpha = FMath::Clamp(PhaseElapsed / FMath::Max(MineRecoveryTime, 0.1f), 0.0f, 1.0f);
			const double Kick = FMath::Sin(UE_PI * FMath::Clamp(PhaseElapsed / 0.22f, 0.0f, 1.0f));
			Height = LaunchBodyLift * (1.0 - FMath::SmoothStep(0.0, 1.0, Alpha))
				- LaunchRecoilDepth * Kick * FMath::Exp(-PhaseElapsed * 2.0f);
		}
		else if (DeploymentPhase == ETerMuleDeploymentPhase::SpiderWindup)
		{
			const double Alpha = FMath::Clamp(PhaseElapsed / FMath::Max(SpiderWindupTime, 0.05f), 0.0f, 1.0f);
			Height = 8.0 * FMath::SmoothStep(0.0, 1.0, Alpha);
			Pitch = FMath::DegreesToRadians(2.0 * Alpha);
		}
		else
		{
			const double Alpha = FMath::Clamp(PhaseElapsed / FMath::Max(SpiderRecoveryTime, 0.1f), 0.0f, 1.0f);
			Height = 8.0 * (1.0 - Alpha) - 6.0 * FMath::Sin(UE_PI * Alpha);
			Pitch = FMath::DegreesToRadians(2.0 * (1.0 - Alpha));
		}
	}
	if (bEngaged && WakeProgress < 1.0f)
	{
		const double Weight = FMath::Sin(UE_PI * WakeProgress);
		Height += 1.5 * Weight * FMath::Sin(WakeElapsed * 48.0);
		Pitch += FMath::DegreesToRadians(0.8 * Weight * FMath::Sin(WakeElapsed * 43.0));
		Roll += FMath::DegreesToRadians(0.6 * Weight * FMath::Sin(WakeElapsed * 51.0));
	}
	UpdateSteam(DeltaSeconds);
	BodyPresentation = FTransform(FQuat(FVector::UpVector, FMath::DegreesToRadians(BodyAimYaw))
		* FQuat(FVector::ForwardVector, Pitch) * FQuat(FVector::RightVector, Roll), FVector(0, 0, Height));
	if ((BrokenLegMask & 3) == 3)
	{
		// 두 앞다리를 잃은 채 다시 섰다: 그루터기에 맞춰 앞으로 숙이고 몸을 낮춘다(일어서기의 끝 자세와 같다).
		BodyPresentation.SetRotation((FQuat(FVector::ForwardVector, FMath::DegreesToRadians(BrokenStancePitch))
			* BodyPresentation.GetRotation()).GetNormalized());
		BodyPresentation.AddToTranslation(FVector(0, 0, -BrokenStanceDrop));
	}
	if (LegBreakReactionElapsed < 1.2f)
	{
		LegBreakReactionElapsed = FMath::Min(LegBreakReactionElapsed + DeltaSeconds, 1.2f);
		const double Weight = FMath::SmoothStep(0.0f, 0.12f, LegBreakReactionElapsed)
			* (1.0 - FMath::SmoothStep(0.28f, 1.2f, LegBreakReactionElapsed));
		const FVector Push = GetMesh()->GetComponentTransform().InverseTransformVectorNoScale(LegBreakPushWorld);
		const FVector Axis = FVector::CrossProduct(FVector::UpVector, Push).GetSafeNormal();
		BodyPresentation.SetRotation((FQuat(Axis, FMath::DegreesToRadians(9.0) * Weight)
			* BodyPresentation.GetRotation()).GetNormalized());
		BodyPresentation.AddToTranslation((Push * 35.0 - FVector::UpVector * 8.0) * Weight);
	}

}

void ATerMuleCarrier::UpdateSteam(const float DeltaSeconds)
{
	const float Yaw = GetActorRotation().Yaw;
	const float TurnDelta = FMath::Abs(FMath::FindDeltaAngleDegrees(PreviousSteamYaw, Yaw));
	PreviousSteamYaw = Yaw;
	if (!bEngaged || bDestroyed || !RiseSteamFX || GetNetMode() == NM_DedicatedServer || DeltaSeconds <= 0.0f) return;
	SteamPulseCooldown = FMath::Max(0.0f, SteamPulseCooldown - DeltaSeconds);
	if (WakeProgress < 1.0f)
	{
		if (SteamPulseCooldown > 0.0f) return;
		for (int32 Index = 0; Index < 12; ++Index)
		{
			const uint16 Bit = 1 << Index;
			if ((RiseSteamMask & Bit) || WakeProgress < RiseSteamProgress[Index]) continue;
			RiseSteamMask |= Bit;
			EmitSteamOutlet(Index);
			SteamPulseCooldown = 0.18f;
			return;
		}
		return;
	}
	// Do not catch up overdue cosmetic rise jets after a hitch or after reaching the standing pose.
	RiseSteamMask = 0x0fff;
	if (!bDowned && GetVelocity().SizeSquared2D() < 25.0 && TurnDelta < 0.05f)
	{
		bSteamMotionActive = false;
		return;
	}
	if (!bSteamMotionActive)
	{
		for (float& Delay : MotionSteamDelays) Delay = FMath::FRandRange(0.05f, 1.8f);
		bSteamMotionActive = true;
	}
	const int32 FirstOutlet = bDowned ? 6 : 0;
	int32 NextOutlet = FirstOutlet;
	for (int32 Index = FirstOutlet; Index < 12; ++Index)
	{
		MotionSteamDelays[Index] -= DeltaSeconds;
		if (MotionSteamDelays[Index] < MotionSteamDelays[NextOutlet]) NextOutlet = Index;
	}
	if (SteamPulseCooldown > 0.0f || MotionSteamDelays[NextOutlet] > 0.0f) return;
	EmitSteamOutlet(NextOutlet);
	MotionSteamDelays[NextOutlet] = FMath::FRandRange(3.0f, 6.0f);
	SteamPulseCooldown = FMath::FRandRange(0.18f, 0.3f);
}

void ATerMuleCarrier::EmitSteamOutlet(const int32 OutletIndex)
{
	const int32 LegIndex = OutletIndex / 3;
	const int32 JointIndex = OutletIndex % 3;
	// The surviving knee/hip still carry an amputated leg; only the missing ankle is excluded.
	if (JointIndex == 0 && (BrokenLegMask & (1 << LegIndex))) return;
	const FName Bone = TerMulePrivate::SteamBones[LegIndex][JointIndex];
	if (!GetMesh()->DoesSocketExist(Bone)) return;
	const FTransform Outlet = GetMesh()->GetSocketTransform(Bone);
	FVector Direction = (Outlet.GetLocation() - GetActorLocation()).GetSafeNormal2D();
	Direction.Z = 0.35;
	const FQuat Rotation = FRotationMatrix::MakeFromZ(Direction).ToQuat();
	static constexpr double Scales[] = {1.0, 0.7, 0.65};
	UNiagaraFunctionLibrary::SpawnSystemAttached(RiseSteamFX, GetMesh(), Bone,
		FVector::ZeroVector, (Outlet.GetRotation().Inverse() * Rotation).Rotator(), FVector(Scales[JointIndex]),
		EAttachLocation::KeepRelativeOffset, true, ENCPoolMethod::AutoRelease, true);
}

void ATerMuleCarrier::UpdateDeployment(const float DeltaSeconds)
{
	if (DeploymentPhase == ETerMuleDeploymentPhase::Idle) return;
	PhaseElapsed += DeltaSeconds;
	if (DeploymentPhase == ETerMuleDeploymentPhase::MineRecovery) ReleasePendingMines(PhaseElapsed);
	if (DeploymentPhase == ETerMuleDeploymentPhase::MineWindup && PhaseElapsed >= FMath::Max(MineWindupTime, 0.05f))
	{
		LaunchMines();
		DeploymentPhase = ETerMuleDeploymentPhase::MineRecovery;
		PhaseElapsed = 0;
	}
	else if (DeploymentPhase == ETerMuleDeploymentPhase::MineRecovery && PhaseElapsed >= FMath::Max(MineRecoveryTime, 0.4f))
	{
		DeploymentPhase = bQueueSpiders ? ETerMuleDeploymentPhase::SpiderWindup : ETerMuleDeploymentPhase::Idle;
		PhaseElapsed = 0;
	}
	else if (DeploymentPhase == ETerMuleDeploymentPhase::SpiderWindup && PhaseElapsed >= FMath::Max(SpiderWindupTime, 0.05f))
	{
		LaunchSpiders();
		DeploymentPhase = ETerMuleDeploymentPhase::SpiderRecovery;
		PhaseElapsed = 0;
	}
	else if (DeploymentPhase == ETerMuleDeploymentPhase::SpiderRecovery && PhaseElapsed >= FMath::Max(SpiderRecoveryTime, 0.1f))
	{
		DeploymentPhase = ETerMuleDeploymentPhase::Idle;
		PhaseElapsed = 0;
	}
	if (DeploymentPhase == ETerMuleDeploymentPhase::Idle)
	{
		bQueueSpiders = false;
		bWaitingForWaveEnd = HasLiveTraps();
		NextDeploymentTime = GetWorld()->GetTimeSeconds() + FMath::Max(DeploymentCooldown, 0.1f);
	}
}

bool ATerMuleCarrier::FindLandingLocation(const FVector& Desired, FVector& OutLocation) const
{
	FCollisionQueryParams Params(SCENE_QUERY_STAT(MuleScatterFloor), false, this);
	TArray<FHitResult> Hits;
	FCollisionObjectQueryParams FloorObjects;
	FloorObjects.AddObjectTypesToQuery(ECC_WorldStatic);
	FloorObjects.AddObjectTypesToQuery(ECC_WorldDynamic);
	GetWorld()->LineTraceMultiByObjectType(Hits, Desired + FVector(0, 0, 600),
		Desired - FVector(0, 0, 2000), FloorObjects, Params);
	for (const FHitResult& Hit : Hits)
	{
		// 감지용 Overlap 구와 피격 판정은 실제로 밟을 수 있는 바닥이 아니다.
		if (Hit.bStartPenetrating || Hit.ImpactNormal.Z < 0.65 || !Hit.Component.IsValid()
			|| Hit.Component->GetCollisionResponseToChannel(ECC_Pawn) != ECR_Block
			|| (Hit.GetActor() && Hit.GetActor()->IsA<APawn>())) continue;
		OutLocation = Hit.ImpactPoint + FVector(0, 0, 37);
		return true;
	}
	return false;
}

ATerSilkTrap* ATerMuleCarrier::SpawnTrap(const TSubclassOf<ATerSilkTrap> Class, const FVector& LandingLocation, const bool bFoldAndSpin)
{
	if (!Class) return nullptr;
	const FVector Origin = GetMesh()->GetSocketLocation(LaunchBone) + GetActorTransform().TransformVectorNoScale(LaunchOffset);
	const FTransform Transform(GetActorRotation(), Origin);
	ATerSilkTrap* Trap = GetWorld()->SpawnActorDeferred<ATerSilkTrap>(Class, Transform, this, this,
		ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
	if (!Trap) return nullptr;
	UGameplayStatics::FinishSpawningActor(Trap, Transform);
	// CharacterMovement 초기화의 바닥 스냅이 사출점을 옮길 수 있어 머리 위치를 다시 확정한다.
	Trap->SetActorLocation(Origin, false, nullptr, ETeleportType::TeleportPhysics);
	// AI possession makes the controller the Pawn owner; ignore the actual carrier explicitly.
	Trap->GetCapsuleComponent()->IgnoreActorWhenMoving(this, true);
	// 가까운 지뢰도 수직으로 솟지 않게 초기 궤적을 위쪽 기준 최소 25도 전방으로 기울인다.
	const float ArcHeight = bFoldAndSpin ? FMath::Min(LaunchArcHeight * FMath::FRandRange(0.8f, 1.2f), static_cast<float>(
		(FVector::Dist2D(Origin, LandingLocation) / FMath::Tan(FMath::DegreesToRadians(25.0))
			- (LandingLocation.Z - Origin.Z)) * 0.25)) : LaunchArcHeight;
	const float Duration = bFoldAndSpin ? LaunchDuration * FMath::FRandRange(0.8f, 1.2f) : LaunchDuration;
	Trap->LaunchFromCarrier(LandingLocation, Duration, ArcHeight, bFoldAndSpin);
	LiveTraps.Add(Trap);
	return Trap;
}

void ATerMuleCarrier::DeployTraps()
{
	DeployMines();
	if (DeploymentPhase == ETerMuleDeploymentPhase::MineWindup) bQueueSpiders = SpiderCount > 0 && SpiderClass;
}

void ATerMuleCarrier::DeployMines()
{
	if (bDestroyed || bDowned || !HasAuthority() || DeploymentPhase != ETerMuleDeploymentPhase::Idle || HasLiveTraps()
		|| !UGameplayStatics::GetPlayerPawn(this, 0)) return;
	BeginEngagement();
	DeploymentPhase = ETerMuleDeploymentPhase::MineWindup;
	PhaseElapsed = 0;
	bQueueSpiders = false;
	GetCharacterMovement()->StopMovementImmediately();
	ConsumeMovementInputVector();
}

void ATerMuleCarrier::DeploySpiders()
{
	if (bDestroyed || bDowned || !HasAuthority() || DeploymentPhase != ETerMuleDeploymentPhase::Idle
		|| !UGameplayStatics::GetPlayerPawn(this, 0)) return;
	if (LiveTraps.ContainsByPredicate([](const TWeakObjectPtr<ATerSilkTrap>& Trap)
	{
		return Trap.IsValid() && Trap->IsA<ATerSilkTrapSpider>() && Trap->GetTrapState() != ETerSilkTrapState::Dead;
	})) return;
	DeploymentPhase = ETerMuleDeploymentPhase::SpiderWindup;
	PhaseElapsed = 0;
	bQueueSpiders = false;
	GetCharacterMovement()->StopMovementImmediately();
}

FVector ATerMuleCarrier::GetMineLandingCandidate() const
{
	const double OuterRadius = FMath::Max(MineScatterOuterRadius, 1.0f);
	const double InnerRadius = FMath::Clamp(static_cast<double>(MineScatterInnerRadius), 0.0, OuterRadius);
	FVector Best = GetActorLocation();
	double BestSeparation = -1.0;
	// 반경 제곱을 균등 추출해 도넛의 면적 전체에 고르게 퍼뜨린다.
	for (int32 Attempt = 0; Attempt < 32; ++Attempt)
	{
		const double Angle = FMath::FRandRange(0.0f, 2.0f * UE_PI);
		const double Radius = FMath::Sqrt(FMath::Lerp(FMath::Square(InnerRadius), FMath::Square(OuterRadius), static_cast<double>(FMath::FRand())));
		const FVector Candidate = GetActorLocation() + FVector(FMath::Cos(Angle), FMath::Sin(Angle), 0) * Radius;
		double Separation = UE_BIG_NUMBER;
		for (const FVector& Existing : PendingMineLandings)
			Separation = FMath::Min(Separation, FVector::DistSquared2D(Candidate, Existing));
		if (Separation >= FMath::Square(200.0)) return Candidate;
		if (Separation > BestSeparation)
		{
			Best = Candidate;
			BestSeparation = Separation;
		}
	}
	return Best;
}

void ATerMuleCarrier::LaunchMines()
{
	APawn* Player = UGameplayStatics::GetPlayerPawn(this, 0);
	if (!IsValid(Player)) return;
	const int32 Count = FMath::Clamp(MineCount, 0, 128);
	PendingMineLandings.Reset(Count);
	NextMineIndex = 0;
	// 맵 가장자리의 허공 후보는 다시 뽑되, 검사는 한 사출당 Count*8회로 제한한다.
	for (int32 Attempt = 0; Attempt < Count * 8 && PendingMineLandings.Num() < Count; ++Attempt)
	{
		FVector Landing;
		if (FindLandingLocation(GetMineLandingCandidate(), Landing))
			PendingMineLandings.Add(Landing);
	}
	ReleasePendingMines(0.0f);
}

void ATerMuleCarrier::ReleasePendingMines(const float Elapsed)
{
	// 0.4초의 짧은 연속 사출. 프레임이 길어져도 이미 도래한 슬롯은 빠짐없이 발사한다.
	const float Interval = 0.4f / FMath::Max(PendingMineLandings.Num() - 1, 1);
	while (!bDestroyed && !bDowned && NextMineIndex < PendingMineLandings.Num() && Elapsed >= NextMineIndex * Interval)
	{
		if (SpawnTrap(FMath::RandBool() ? SpiderMineClass : BouncingBettyClass, PendingMineLandings[NextMineIndex], true))
		{
			GetCharacterMovement()->StopMovementImmediately();
			ConsumeMovementInputVector();
		}
		++NextMineIndex;
	}
}

void ATerMuleCarrier::LaunchSpiders()
{
	APawn* Player = UGameplayStatics::GetPlayerPawn(this, 0);
	if (!IsValid(Player)) return;
	SpiderGroup->SetTarget(Player);
	FVector Forward = (Player->GetActorLocation() - GetActorLocation()).GetSafeNormal2D();
	if (Forward.IsNearlyZero()) Forward = GetActorForwardVector();
	const int32 Robots = FMath::Clamp(SpiderCount, 0, 32);
	for (int32 Index = 0; Index < Robots; ++Index)
	{
		const float Angle = Robots > 1 ? FMath::Lerp(-30.0f, 30.0f, static_cast<float>(Index) / (Robots - 1)) : 0;
		FVector Landing;
		if (!FindLandingLocation(GetActorLocation() + Forward.RotateAngleAxis(Angle, FVector::UpVector) * SpiderLaunchDistance, Landing)) continue;
		if (ATerSilkTrapSpider* Spider = Cast<ATerSilkTrapSpider>(SpawnTrap(SpiderClass, Landing))) Spider->SetAttackGroup(SpiderGroup);
	}
}

#if !UE_BUILD_SHIPPING
namespace TerMuleCarrierCheat
{
	// 처형 연출을 바로 시험할 수 있게 깔린 지뢰를 치우고 MULE을 쓰러뜨린다.
	static FAutoConsoleCommandWithWorld MuleDownCommand(
		TEXT("Ter.Cheat.MuleDown"),
		TEXT("Detonate every placed SilkTrap mine (SpiderMine/BouncingBetty, no damage) and break both front-leg armors of every MULE."),
		FConsoleCommandWithWorldDelegate::CreateLambda([](UWorld* World)
		{
			if (!World || World->GetNetMode() == NM_Client) return;
			TArray<ATerSilkTrap*> Mines;
			for (TActorIterator<ATerSilkTrap> It(World); It; ++It)
				if (!It->IsA<ATerSilkTrapSpider>() && It->GetTrapState() != ETerSilkTrapState::Dead) Mines.Add(*It);
			for (ATerSilkTrap* Mine : Mines) Mine->DetonateForCheat();
			int32 Mules = 0;
			for (TActorIterator<ATerMuleCarrier> It(World); It; ++It)
			{
				if (It->IsDestroyed() || It->IsDowned()) continue;
				It->BreakFrontLegArmorForCheat();
				if (It->IsDowned()) ++Mules;
			}
			UE_LOG(LogTemp, Display, TEXT("Ter.Cheat.MuleDown: detonated %d mines, downed %d MULE."), Mines.Num(), Mules);
		}), ECVF_Cheat);

	// 일반 사망을 바로 시험한다: 전원 꺼짐 연출, 자기 지뢰 폭파, 시체, 거미까지 그대로 이어진다.
	static FAutoConsoleCommandWithWorld MuleKillCommand(
		TEXT("Ter.Cheat.MuleKill"),
		TEXT("Kill every living MULE through its normal death (power-down, own mines, corpse, corpse spiders). MULEs mid-execution are skipped."),
		FConsoleCommandWithWorldDelegate::CreateLambda([](UWorld* World)
		{
			if (!World || World->GetNetMode() == NM_Client) return;
			int32 Killed = 0;
			for (TActorIterator<ATerMuleCarrier> It(World); It; ++It)
			{
				if (It->IsDestroyed()) continue;
				It->KillForCheat();
				if (It->IsDestroyed()) ++Killed;
			}
			UE_LOG(LogTemp, Display, TEXT("Ter.Cheat.MuleKill: killed %d MULE."), Killed);
		}), ECVF_Cheat);
}
#endif
