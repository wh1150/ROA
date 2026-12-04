#include "Player/Abilities/TerGameplayAbility_RideDrone.h"

#include "AbilitySystem/TerPlayerAbilitySystemComponent.h"
#include "Character/TerCharacter.h"
#include "Combat/Ride/TerRideWall.h"
#include "CollisionShape.h"
#include "Combat/TerCombatGameplayTags.h"
#include "Animation/AnimInstance.h"
#include "Animation/AnimMontage.h"
#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/World.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/Controller.h"
#include "Abilities/Tasks/AbilityTask_WaitGameplayEvent.h"
#include "Camera/PlayerCameraManager.h"
#include "GameFramework/PlayerController.h"
#include "Player/Abilities/TerAbilityTask_RideAimTick.h"
#include "Player/Component/TerLockOnComponent.h"
#include "Player/Component/TerRideAimComponent.h"
#include "Player/Component/TerDroneKickRecoveryComponent.h"
#include "Player/Component/TerWeaponPresentationComponent.h"
#include "Camera/Mode/TerCameraMode_RideShot.h"
#include "Camera/TerCameraTags.h"
#include "Curves/CurveFloat.h"
#include "Containers/Ticker.h"
#include "Kismet/GameplayStatics.h"
#include "Items/Equipment/TerEquipmentTypes.h"
#include "Player/TerPlayerTags.h"
#include "TerLogChannels.h"
#include "TimerManager.h"

UTerGameplayAbility_RideDrone::UTerGameplayAbility_RideDrone()
{
	NetExecutionPolicy = EGameplayAbilityNetExecutionPolicy::ServerOnly;
	// RequestThrow가 GetPrimaryInstance로 활성 인스턴스를 찾으므로 액터당 인스턴스를 명시한다.
	InstancingPolicy = EGameplayAbilityInstancingPolicy::InstancedPerActor;
	SetAssetTags(FGameplayTagContainer(TerPlayerTags::State_Action_Ride));
	ActivationOwnedTags.AddTag(TerPlayerTags::State_Action_Ride);
	ActivationBlockedTags.AddTag(TerPlayerTags::State_Action_Ride);
	ActivationBlockedTags.AddTag(TerPlayerTags::State_Action_Rest);
	ActivationBlockedTags.AddTag(TerPlayerTags::State_Action_Portal);
	ActivationBlockedTags.AddTag(TerCombatGameplayTags::State_Dead);
	ActivationBlockedTags.AddTag(TerCombatGameplayTags::State_Reacting);
	ActivationBlockedTags.AddTag(TerCombatGameplayTags::State_GuardStun);

	// 시작될 때 진행 중이던 점프 공격(과 가드·아이템 사용)을 끊고, 탑승 중에는 새 행동을 막는다.
	const FGameplayTag Actions[] =
	{
		TerPlayerTags::State_Action_Attack, TerPlayerTags::State_Action_ChargeInput,
		TerPlayerTags::State_Action_Charge, TerPlayerTags::State_Action_Guard,
		TerPlayerTags::State_Action_UseItem
	};
	for (const FGameplayTag Tag : Actions)
	{
		CancelAbilitiesWithTag.AddTag(Tag);
		BlockAbilitiesWithTag.AddTag(Tag);
	}
	BlockAbilitiesWithTag.AddTag(TerPlayerTags::State_Action_Dash);
	BlockAbilitiesWithTag.AddTag(TerPlayerTags::State_Action_Interact);
	BlockAbilitiesWithTag.AddTag(TerPlayerTags::State_Action_Rest);
}

bool UTerGameplayAbility_RideDrone::Start(ATerCharacter* Character, AActor* Target)
{
	UTerPlayerAbilitySystemComponent* ASC = IsValid(Character) ? Character->GetTerAbilitySystemComponent() : nullptr;
	const ITerRideable* Rideable = IsValid(Target) ? Cast<ITerRideable>(Target) : nullptr;
	if (!ASC || !Rideable || !Rideable->CanBeRidden(Character))
	{
		return false;
	}

	const TSubclassOf<UTerGameplayAbility_RideDrone> AbilityClass = Rideable->GetRideAbilityClass();
	if (!AbilityClass)
	{
		return false;
	}

	FGameplayEventData Request;
	Request.Instigator = Character;
	Request.Target = Target;
	FGameplayAbilitySpec Spec(AbilityClass, 1, INDEX_NONE, Character);
	return ASC->GiveAbilityAndActivateOnce(Spec, &Request).IsValid();
}

bool UTerGameplayAbility_RideDrone::IsSessionCurrent() const
{
	const ATerCharacter* Character = RideCharacter.Get();
	const UAbilitySystemComponent* ASC = RideASC.Get();
	const UWorld* World = RideWorld.Get();
	return IsActive() && !bEnding && IsValid(Character) && World && !World->bIsTearingDown
		&& RideTarget.IsValid() && ASC && ASC->GetAvatarActor() == Character;
}

void UTerGameplayAbility_RideDrone::ActivateAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo,
	const FGameplayAbilityActivationInfo ActivationInfo, const FGameplayEventData* TriggerEventData)
{
	RideCharacter = Cast<ATerCharacter>(GetAvatarActorFromActorInfo());
	RideASC = GetAbilitySystemComponentFromActorInfo();
	RideWorld = RideCharacter.IsValid() ? RideCharacter->GetWorld() : nullptr;
	RideController = RideCharacter.IsValid() ? RideCharacter->GetController() : nullptr;
	RideTarget = TriggerEventData ? const_cast<AActor*>(TriggerEventData->Target.Get()) : nullptr;
	ITerRideable* Rideable = RideTarget.IsValid() ? Cast<ITerRideable>(RideTarget.Get()) : nullptr;
	if (!IsSessionCurrent() || !Rideable || !RideController.IsValid() || !Rideable->CanBeRidden(RideCharacter.Get())
		|| !CommitAbility(Handle, ActorInfo, ActivationInfo) || !IsSessionCurrent())
	{
		Abort();
		return;
	}

	ATerCharacter* Character = RideCharacter.Get();
	AActor* Target = RideTarget.Get();
	Character->OnEndPlay.AddUniqueDynamic(this, &ThisClass::HandleActorEndPlay);
	Target->OnEndPlay.AddUniqueDynamic(this, &ThisClass::HandleActorEndPlay);
	UAbilitySystemComponent* ASC = RideASC.Get();
	DeadHandle = ASC->RegisterGameplayTagEvent(TerCombatGameplayTags::State_Dead).AddUObject(this, &ThisClass::HandleInvalidState);
	ReactingHandle = ASC->RegisterGameplayTagEvent(TerCombatGameplayTags::State_Reacting).AddUObject(this, &ThisClass::HandleInvalidState);
	GuardStunHandle = ASC->RegisterGameplayTagEvent(TerCombatGameplayTags::State_GuardStun).AddUObject(this, &ThisClass::HandleInvalidState);
	RideEndedHandle = Rideable->GetOnRideEnded().AddUObject(this, &ThisClass::HandleRideEnded);

	Character->GetTerAbilitySystemComponent()->ResetActionInput();
	if (UTerLockOnComponent* LockOn = Character->FindComponentByClass<UTerLockOnComponent>())
	{
		LockOn->EndLockOn();
	}

	// 탑승물이 거부하면 아직 아무것도 바꾸지 않았으므로 그대로 끝낸다.
	if (!Rideable->BeginRide(Character))
	{
		Abort();
		return;
	}
	bRideBegun = true;

	// 애님 BP가 조준 상태를 읽을 수 있게 한다. 캐릭터에 미리 붙여 둔 것이 있으면 그것을 쓴다.
	UTerRideAimComponent* AimComp = Character->FindComponentByClass<UTerRideAimComponent>();
	if (!AimComp)
	{
		AimComp = NewObject<UTerRideAimComponent>(Character);
		AimComp->RegisterComponent();
		bCreatedAimComponent = true;
	}
	AimComp->Reset();
	AimComp->bRiding = true;
	AimComp->AimRotation = RideController->GetControlRotation();
	AimComponent = AimComp;

	// 이동·충돌을 잠그고 탑승물에 붙인다. 캡슐이 드론의 이동이나 탄 판정에 걸리지 않게 충돌을 끈다.
	UCharacterMovementComponent* Movement = Character->GetCharacterMovement();
	PreviousMovementMode = Movement->MovementMode;
	PreviousCustomMode = Movement->CustomMovementMode;
	bPreviousControllerYaw = Character->bUseControllerRotationYaw;
	bMovementLocked = true;
	Character->bUseControllerRotationYaw = false;
	Character->ConsumeMovementInputVector();
	Movement->StopMovementImmediately();
	Movement->DisableMovement();
	PreviousCapsuleCollision = Character->GetCapsuleComponent()->GetCollisionEnabled();
	Character->GetCapsuleComponent()->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	RideController->SetIgnoreMoveInput(true);
	bInputLocked = true;

	BeginMount();
}

void UTerGameplayAbility_RideDrone::BeginMount()
{
	ATerCharacter* Character = RideCharacter.Get();
	const ITerRideable* Rideable = Cast<ITerRideable>(RideTarget.Get());
	FName Socket;
	USceneComponent* Anchor = Rideable ? Rideable->GetRideAnchor(Socket, MountRelative) : nullptr;
	if (!Character || !Anchor)
	{
		UE_LOG(LogTer, Warning, TEXT("RideDrone: '%s' has no ride anchor."), *GetNameSafe(RideTarget.Get()));
		Abort();
		return;
	}
	MountAnchor = Anchor;
	MountStartLocation = Character->GetActorLocation();
	MountStartRotation = Character->GetActorQuat();
	MountStartTime = RideWorld->GetTimeSeconds();

	// 올라타는 몽타주가 있으면 같이 재생한다(없으면 포물선 이동만).
	// 타이밍은 기본값으로 시작하고, 몽타주에 타이밍 섹션이 있을 때만 그 시각을 따른다.
	ActiveTakeoffDelay = 0.0f;
	ActiveMountDuration = MountDuration;
	ActiveGrabTime = 0.0f;
	ActiveSwordPlantDelay = SwordPlantDelay;
	ActiveSwordDrawDelay = -1.0f;
	bMountTimedByMontage = false;
	bSwordDrawn = false;
	MountMontage = Rideable->GetRideMountMontage();
	if (UAnimMontage* Montage = MountMontage.Get())
	{
		UAnimInstance* Anim = Character->GetMesh() ? Character->GetMesh()->GetAnimInstance() : nullptr;
		constexpr float PlayRate = 1.0f;
		if (Anim && Anim->Montage_Play(Montage, PlayRate) > 0.0f)
		{
			ApplyMountMontageTiming(*Montage, PlayRate * Montage->RateScale);
		}
	}
	if (ActiveSwordDrawDelay >= 0.0f)
	{
		RideWorld->GetTimerManager().SetTimer(SwordDrawTimer, this, &ThisClass::HandleSwordDraw, FMath::Max(ActiveSwordDrawDelay, UE_KINDA_SMALL_NUMBER));
	}

	// 연출(카메라·슬로우모션)은 탑승물이 정한 것을 쓴다. 슬로우는 착지까지, 카메라는 검이 꽂힐 때까지.
	MountTimeDilationCurve = Rideable->GetRideMountTimeDilationCurve();
	MountCameraRequest = PushRideCamera(TerCameraTags::Profile_Ride_Mount);

	if (ActiveTakeoffDelay + ActiveMountDuration <= 0.0f)
	{
		FinishMount();
		return;
	}
	// 슬로우모션에서도 끊기지 않게 고정 주기 타이머가 아니라 매 프레임 움직인다.
	UTerAbilityTask_RideAimTick* Task = UTerAbilityTask_RideAimTick::Create(this);
	Task->Ticked.AddDynamic(this, &ThisClass::TickMount);
	Task->ReadyForActivation();
	MountTickTask = Task;
	TickMount();
}

FTerCameraRequestHandle UTerGameplayAbility_RideDrone::PushRideCamera(const FGameplayTag ProfileTag)
{
	const ITerRideable* Rideable = Cast<ITerRideable>(RideTarget.Get());
	const TSubclassOf<UTerCameraMode> ModeClass = Rideable ? Rideable->GetRideCameraMode() : nullptr;
	UTerCameraComponent* Camera = UTerCameraComponent::FindCameraComponent(RideCharacter.Get());
	if (!ModeClass || !Camera)
	{
		return FTerCameraRequestHandle();
	}
	RideCamera = Camera;
	return Camera->PushCameraRequest(ModeClass, TerCameraTags::Request_Ride, ProfileTag, RideTarget.Get());
}

bool UTerGameplayAbility_RideDrone::IsRideCameraDirected() const
{
	const UWorld* World = RideWorld.Get();
	return MountCameraRequest.IsValid() || KickCameraRequest.IsValid()
		|| (World && World->GetTimeSeconds() < CameraInputBlockUntil);
}

void UTerGameplayAbility_RideDrone::ApplyRideTimeDilation(const UCurveFloat* Curve, const float Time)
{
	UWorld* World = RideWorld.Get();
	if (!Curve || !World)
	{
		return;
	}
	UGameplayStatics::SetGlobalTimeDilation(World, FMath::Clamp(Curve->GetFloatValue(Time), 0.01f, 20.0f));
	bTimeDilated = true;
}

void UTerGameplayAbility_RideDrone::ResetRideTimeDilation()
{
	if (!bTimeDilated)
	{
		return;
	}
	bTimeDilated = false;
	if (UWorld* World = RideWorld.Get())
	{
		UGameplayStatics::SetGlobalTimeDilation(World, 1.0f);
	}
}

void UTerGameplayAbility_RideDrone::ApplyMountMontageTiming(const UAnimMontage& Montage, float Rate)
{
	// 섹션 시작 시각이 연출 타이밍이다: Air(땅을 박참) → Grab(드론을 짚음) → Land(드론에 착지)
	// → Draw(선택, 검을 꺼냄) → Plant(검이 꽂힘).
	static const FName AirSection(TEXT("Air"));
	static const FName GrabSection(TEXT("Grab"));
	static const FName LandSection(TEXT("Land"));
	static const FName DrawSection(TEXT("Draw"));
	static const FName PlantSection(TEXT("Plant"));
	const int32 Air = Montage.GetSectionIndex(AirSection);
	const int32 Grab = Montage.GetSectionIndex(GrabSection);
	const int32 Land = Montage.GetSectionIndex(LandSection);
	const int32 Plant = Montage.GetSectionIndex(PlantSection);
	if (Air == INDEX_NONE || Grab == INDEX_NONE || Land == INDEX_NONE || Plant == INDEX_NONE || Rate <= UE_KINDA_SMALL_NUMBER)
	{
		return;
	}
	float AirStart, GrabStart, LandStart, PlantStart, SectionEnd;
	Montage.GetSectionStartAndEndTime(Air, AirStart, SectionEnd);
	Montage.GetSectionStartAndEndTime(Grab, GrabStart, SectionEnd);
	Montage.GetSectionStartAndEndTime(Land, LandStart, SectionEnd);
	Montage.GetSectionStartAndEndTime(Plant, PlantStart, SectionEnd);
	if (GrabStart <= AirStart || LandStart < GrabStart || PlantStart < LandStart)
	{
		return;
	}
	ActiveTakeoffDelay = AirStart / Rate;
	ActiveMountDuration = (LandStart - AirStart) / Rate;
	ActiveGrabTime = (GrabStart - AirStart) / Rate;
	ActiveSwordPlantDelay = (PlantStart - LandStart) / Rate;
	const int32 Draw = Montage.GetSectionIndex(DrawSection);
	if (Draw != INDEX_NONE)
	{
		float DrawStart;
		Montage.GetSectionStartAndEndTime(Draw, DrawStart, SectionEnd);
		ActiveSwordDrawDelay = DrawStart / Rate;
	}
	bMountTimedByMontage = true;
}

void UTerGameplayAbility_RideDrone::MoveRider(ATerCharacter& Character, const FVector& Location, const FQuat& Rotation)
{
	FHitResult Hit;
	FVector Destination = Location;
	if (TerRideWall::SweepRider(Character, Location, Hit))
	{
		const FVector Contact = Hit.Location;
		const FVector Slide = FVector::VectorPlaneProject(Location - Contact, Hit.Normal);
		Destination = Contact;
		if (!Slide.IsNearlyZero())
		{
			const UCapsuleComponent* Capsule = Character.GetCapsuleComponent();
			const FCollisionShape Shape = FCollisionShape::MakeCapsule(Capsule->GetScaledCapsuleRadius(), Capsule->GetScaledCapsuleHalfHeight());
			Destination += Slide;
			if (TerRideWall::Sweep(*Character.GetWorld(), Contact, Destination, Shape, Hit))
			{
				Destination = Hit.Location;
			}
		}
	}
	Character.SetActorLocationAndRotation(Destination, Rotation);
}

void UTerGameplayAbility_RideDrone::TickMount()
{
	ATerCharacter* Character = RideCharacter.Get();
	const USceneComponent* Anchor = MountAnchor.Get();
	if (!IsSessionCurrent() || !Character || !Anchor)
	{
		Abort();
		return;
	}
	// 누적 델타가 아니라 시작 시각 기준으로 계산한다(게임 시간이라 몽타주 시간과 같다).
	const double MontageTime = RideWorld->GetTimeSeconds() - MountStartTime;
	ApplyRideTimeDilation(MountTimeDilationCurve.Get(), static_cast<float>(MontageTime));
	const double Elapsed = MontageTime - ActiveTakeoffDelay;
	// 드론은 그 사이에도 움직이므로 매 틱 앵커의 현재 위치를 목표로 삼는다.
	const FTransform Target = MountRelative * Anchor->GetComponentTransform();
	if (Elapsed < 0.0)
	{
		// 도약 준비(몽타주 타이밍일 때만): 제자리에서 다가오는 드론을 마주 보도록 돈다.
		// 몽타주는 드론 진행 방향 기준으로 몸이 뒤(180도)를 보는 자세로 시작하므로 액터는 그만큼 돌려 둔 회전에서 출발한다.
		const float TurnAlpha = FMath::Clamp(1.0f + static_cast<float>(Elapsed / ActiveTakeoffDelay), 0.0f, 1.0f);
		const FQuat Facing = MountStartRotation * FQuat(FVector::UpVector, UE_PI);
		Character->SetActorLocationAndRotation(MountStartLocation, FQuat::Slerp(Facing, Target.GetRotation(), TurnAlpha));
		return;
	}
	const float Alpha = ActiveMountDuration > 0.0f ? FMath::Clamp(static_cast<float>(Elapsed / ActiveMountDuration), 0.0f, 1.0f) : 1.0f;
	if (Alpha >= 1.0f)
	{
		FinishMount();
		return;
	}
	if (bMountTimedByMontage)
	{
		// 몸이 도는 것은 애니메이션이 맡으므로 액터는 드론 방향을 그대로 따른다.
		// 박차고 오르는 동안 높이를 먼저 따라잡아(빠르게 오르고 감속) 손을 짚을 때는 이미 드론 위에 있고,
		// 그 뒤로는 짚은 손을 축으로 넘어가는 동안 앵커에 붙어 간다.
		FVector Location = Target.GetLocation();
		if (Elapsed < ActiveGrabTime)
		{
			const float GrabAlpha = FMath::Clamp(static_cast<float>(Elapsed / ActiveGrabTime), 0.0f, 1.0f);
			const float HorizontalAlpha = 1.0f - FMath::Square(1.0f - GrabAlpha);
			const float VerticalAlpha = 1.0f - FMath::Pow(1.0f - GrabAlpha, 3.0f);
			Location.X = FMath::Lerp(MountStartLocation.X, Location.X, HorizontalAlpha);
			Location.Y = FMath::Lerp(MountStartLocation.Y, Location.Y, HorizontalAlpha);
			Location.Z = FMath::Lerp(MountStartLocation.Z, Location.Z, VerticalAlpha);
		}
		MoveRider(*Character, Location, Target.GetRotation());
		return;
	}
	const float Eased = FMath::InterpEaseInOut(0.0f, 1.0f, Alpha, 2.0f);
	FVector Location = FMath::Lerp(MountStartLocation, Target.GetLocation(), Eased);
	Location.Z += FMath::Sin(UE_PI * Alpha) * MountArcHeight;
	MoveRider(*Character, Location, FQuat::Slerp(MountStartRotation, Target.GetRotation(), Eased));
}

void UTerGameplayAbility_RideDrone::FinishMount()
{
	ATerCharacter* Character = RideCharacter.Get();
	USceneComponent* Anchor = MountAnchor.Get();
	if (UWorld* World = RideWorld.Get())
	{
		World->GetTimerManager().ClearTimer(MountTimer);
	}
	if (UTerAbilityTask_RideAimTick* Task = MountTickTask.Get())
	{
		Task->EndTask();
	}
	// 슬로우모션은 착지까지다.
	ResetRideTimeDilation();
	if (!IsSessionCurrent() || !Character || !Anchor)
	{
		Abort();
		return;
	}
	const FTransform Target = MountRelative * Anchor->GetComponentTransform();
	MoveRider(*Character, Target.GetLocation(), Target.GetRotation());
	Character->AttachToComponent(Anchor, FAttachmentTransformRules::KeepWorldTransform);
	Character->SetActorRelativeScale3D(MountRelative.GetScale3D());
	bAttached = true;
	if (ITerRideable* Rideable = Cast<ITerRideable>(RideTarget.Get()))
	{
		Rideable->NotifyRiderMounted();
	}

	// 붙은 순간부터 마우스 조준을 드론에 전달한다(드론은 동력을 잃은 뒤에 따라 돈다).
	// 카메라를 드론 방향에 프레임마다 맞춰야 하므로 고정 주기 타이머가 아니라 매 프레임 도는 태스크를 쓴다.
	UTerAbilityTask_RideAimTick* AimTask = UTerAbilityTask_RideAimTick::Create(this);
	AimTask->Ticked.AddDynamic(this, &ThisClass::TickAim);
	AimTask->ReadyForActivation();

	// 붙은 뒤 검이 꽂히기까지의 시간.
	if (ActiveSwordPlantDelay > 0.0f)
	{
		RideWorld->GetTimerManager().SetTimer(SwordPlantTimer, this, &ThisClass::HandleSwordPlanted, ActiveSwordPlantDelay);
	}
	else
	{
		HandleSwordPlanted();
	}
}

void UTerGameplayAbility_RideDrone::HandleSwordDraw()
{
	ATerCharacter* Character = RideCharacter.Get();
	if (!IsSessionCurrent() || !Character)
	{
		return;
	}
	if (UTerWeaponPresentationComponent* Presentation = Character->FindComponentByClass<UTerWeaponPresentationComponent>())
	{
		bSwordDrawn = Presentation->SetWeaponPresentationStateWithAction(TerEquipmentSlots::Katana, ETerWeaponPresentationState::Action,
			SwordGripSocketName, FTransform(SwordGripRotation), FGameplayTag());
	}
}

void UTerGameplayAbility_RideDrone::TickAim()
{
	const AActor* Target = RideTarget.Get();
	ITerRideable* Rideable = Cast<ITerRideable>(RideTarget.Get());
	if (!IsSessionCurrent() || !Rideable || !Target || !RideController.IsValid())
	{
		return;
	}
	// 벽 때문에 안장 옆에 붙었다면, 통과 가능한 거리만큼만 원래 자리로 돌아온다.
	if (bAttached && MountAnchor.IsValid())
	{
		ATerCharacter* Rider = RideCharacter.Get();
		if (!Rider->GetRootComponent()->GetRelativeLocation().Equals(MountRelative.GetLocation(), 0.1))
		{
			const FTransform Seat = MountRelative * MountAnchor->GetComponentTransform();
			const FVector Next = FMath::VInterpTo(Rider->GetActorLocation(), Seat.GetLocation(), RideWorld->GetDeltaSeconds(), 10.0f);
			MoveRider(*Rider, Next, Seat.GetRotation());
		}
	}
	// 조종 중 WASD는 이동 대신 화면 기준으로 추락 방향을 고른다(차기 중이거나 검이 꽂히기 전에는 고르지 않는다).
	FVector FallSteer = FVector::ZeroVector;
	if (bSteering && !bThrowing)
	{
		const ATerCharacter* Character = RideCharacter.Get();
		const FVector2D Move = Character ? Character->GetRawMoveInput() : FVector2D::ZeroVector;
		if (!Move.IsNearlyZero())
		{
			FVector ViewLocation;
			FRotator ViewRotation;
			RideController->GetPlayerViewPoint(ViewLocation, ViewRotation);
			const FRotationMatrix Yaw(FRotator(0.0, ViewRotation.Yaw, 0.0));
			FallSteer = (Yaw.GetUnitAxis(EAxis::X) * Move.Y + Yaw.GetUnitAxis(EAxis::Y) * Move.X).GetSafeNormal2D();
		}
	}
	Rideable->SetRideFallSteer(FallSteer);
	if (SteerCameraRequest.IsValid() && !bThrowing)
	{
		// 조종 카메라가 드론이 바라보는 방향을 따라 시점을 잡는다. 마우스가 움직인 만큼(카메라가 덮어쓰기 전의 변화량)을
		// 드론의 목표 조준에 더한다.
		const UTerCameraComponent* Camera = RideCamera.Get();
		const FRotator Input = Camera ? Camera->GetExternalControlRotationDelta() : FRotator::ZeroRotator;
		DroneAim.Yaw = FRotator::NormalizeAxis(DroneAim.Yaw + Input.Yaw * AimInputScale);
		DroneAim.Pitch = FMath::Clamp(FRotator::NormalizeAxis(DroneAim.Pitch + Input.Pitch * AimInputScale),
			static_cast<double>(AimMinPitch), static_cast<double>(AimMaxPitch));
		DroneAim.Roll = 0.0;
		Rideable->SetRideAim(DroneAim);
		if (UTerRideAimComponent* Comp = AimComponent.Get())
		{
			Comp->AimRotation = DroneAim;
			const FRotator Delta = (DroneAim - Target->GetActorRotation()).GetNormalized();
			Comp->AimYawDelta = Delta.Yaw;
			Comp->AimPitchDelta = Delta.Pitch;
			Comp->UpdateSteeringPose(Delta, RideWorld->GetDeltaSeconds());
		}
		return;
	}
	if (IsRideCameraDirected())
	{
		// 연출 카메라가 시점을 잡고 있다(컨트롤 회전은 카메라가 매 프레임 쓴다). 그 변화를 마우스 입력으로 읽지 않고,
		// 드론의 목표 조준도 그대로 둔다(조종 전이라면 카메라를 따라 둔다).
		const FRotator Control = RideController->GetControlRotation();
		if (!bSteering)
		{
			DroneAim = Control;
		}
		LastControlRotation = Control;
		Rideable->SetRideAim(DroneAim);
		return;
	}
	if (bThrowing)
	{
		// 좌클릭 뒤에는 마우스를 무시하고 카메라가 클릭한 지점을 계속 본다(뛰어내리며 시점이 움직여도 같은 곳).
		FVector ViewLocation;
		FRotator ViewRotation;
		RideController->GetPlayerViewPoint(ViewLocation, ViewRotation);
		FRotator Look = (ThrowAimPoint - ViewLocation).Rotation();
		Look.Roll = 0.0;
		if (const APlayerController* PlayerController = Cast<APlayerController>(RideController.Get()))
		{
			if (const APlayerCameraManager* CameraManager = PlayerController->PlayerCameraManager)
			{
				Look.Pitch = FMath::Clamp(FRotator::NormalizeAxis(Look.Pitch),
					static_cast<double>(CameraManager->ViewPitchMin), static_cast<double>(CameraManager->ViewPitchMax));
			}
		}
		RideController->SetControlRotation(Look);
		LastControlRotation = Look;
		Rideable->SetRideAim(DroneAim);
		return;
	}
	const FRotator Control = RideController->GetControlRotation();
	if (!bSteering)
	{
		// 검이 꽂히기 전에는 평소처럼 카메라를 따라간다. 조종이 시작될 때의 시점이 목표 조준의 출발점이 된다.
		DroneAim = Control;
		LastControlRotation = Control;
	}
	else
	{
		// 마우스가 움직인 만큼(이번 틱의 컨트롤 회전 변화량)을 드론의 목표 조준에 더한다. 드론이 그쪽으로 돈다.
		const FRotator Input = (Control - LastControlRotation).GetNormalized();
		DroneAim.Yaw = FRotator::NormalizeAxis(DroneAim.Yaw + Input.Yaw * AimInputScale);
		DroneAim.Pitch = FMath::Clamp(FRotator::NormalizeAxis(DroneAim.Pitch + Input.Pitch * AimInputScale),
			static_cast<double>(AimMinPitch), static_cast<double>(AimMaxPitch));
		DroneAim.Roll = 0.0;
	}
	Rideable->SetRideAim(DroneAim);

	if (bSteering)
	{
		// 카메라는 마우스가 아니라 드론이 지금 실제로 바라보는 방향(회전 지연과 불안정한 흔들림이 반영된 값)을 강제로 따라 본다.
		// 다음 틱의 입력 변화량은 이 값 기준으로 계산한다.
		FRotator Look = Rideable->GetRideLookRotation();
		Look.Roll = 0.0;
		// 플레이어 컨트롤러가 시야 pitch 제한 밖의 회전을 매 틱 깎으면 그 차이가 마우스 입력으로 잡히므로, 먼저 제한 안으로 맞춘다.
		if (const APlayerController* PlayerController = Cast<APlayerController>(RideController.Get()))
		{
			if (const APlayerCameraManager* CameraManager = PlayerController->PlayerCameraManager)
			{
				Look.Pitch = FMath::Clamp(FRotator::NormalizeAxis(Look.Pitch),
					static_cast<double>(CameraManager->ViewPitchMin), static_cast<double>(CameraManager->ViewPitchMax));
			}
		}
		RideController->SetControlRotation(Look);
		LastControlRotation = Look;
	}
	if (UTerRideAimComponent* Comp = AimComponent.Get())
	{
		const FRotator Aim = DroneAim;
		Comp->AimRotation = Aim;
		const FRotator Delta = (Aim - Target->GetActorRotation()).GetNormalized();
		Comp->AimYawDelta = Delta.Yaw;
		Comp->AimPitchDelta = Delta.Pitch;
		Comp->UpdateSteeringPose(Delta, RideWorld->GetDeltaSeconds());
	}
}

void UTerGameplayAbility_RideDrone::RequestThrow(UAbilitySystemComponent* AbilitySystem)
{
	if (!AbilitySystem)
	{
		return;
	}
	for (const FGameplayAbilitySpec& Spec : AbilitySystem->GetActivatableAbilities())
	{
		if (Spec.IsActive() && Spec.Ability && Spec.Ability->IsA<UTerGameplayAbility_RideDrone>())
		{
			if (UTerGameplayAbility_RideDrone* Ride = Cast<UTerGameplayAbility_RideDrone>(Spec.GetPrimaryInstance()))
			{
				Ride->BeginThrow();
			}
		}
	}
}

FVector UTerGameplayAbility_RideDrone::ComputeAimPoint() const
{
	const ATerCharacter* Character = RideCharacter.Get();
	const AActor* Target = RideTarget.Get();
	FVector LaserPoint;
	if (const ITerRideable* Rideable = Cast<ITerRideable>(Target); Rideable && Rideable->TryGetRideAimPoint(LaserPoint))
	{
		return LaserPoint;
	}
	const AController* Controller = RideController.Get();
	UWorld* World = RideWorld.Get();
	if (!Character || !Target || !Controller || !World)
	{
		const AActor* Origin = Target ? Target : Character;
		return Origin ? Origin->GetActorLocation() + Origin->GetActorForwardVector() * ThrowAimRange : FVector::ZeroVector;
	}
	// 카메라 중앙이 가리키는 지점을 찾는다(드론에서 그 지점으로 날려야 시차 없이 조준점에 맞는다).
	FVector ViewLocation;
	FRotator ViewRotation;
	Controller->GetPlayerViewPoint(ViewLocation, ViewRotation);
	const FVector End = ViewLocation + ViewRotation.Vector() * ThrowAimRange;
	FCollisionQueryParams Params(SCENE_QUERY_STAT(TerRideThrowAim), false, Character);
	Params.AddIgnoredActor(Target);
	FHitResult Hit;
	return World->LineTraceSingleByChannel(Hit, ViewLocation, End, ECC_Visibility, Params) ? Hit.ImpactPoint : End;
}

FVector UTerGameplayAbility_RideDrone::DirectionToAimPoint(const FVector& AimPoint) const
{
	const AActor* Target = RideTarget.Get();
	const FVector ToAim = Target ? AimPoint - Target->GetActorLocation() : FVector::ZeroVector;
	if (!ToAim.IsNearlyZero())
	{
		return ToAim.GetSafeNormal();
	}
	return Target ? Target->GetActorForwardVector() : FVector::ForwardVector;
}

void UTerGameplayAbility_RideDrone::StowRideSword()
{
	if (!bSwordDrawn)
	{
		return;
	}
	bSwordDrawn = false;
	ATerCharacter* Character = RideCharacter.Get();
	if (UTerWeaponPresentationComponent* Presentation = Character ? Character->FindComponentByClass<UTerWeaponPresentationComponent>() : nullptr)
	{
		Presentation->SetWeaponPresentationState(TerEquipmentSlots::Katana, ETerWeaponPresentationState::Stowed);
	}
}

bool UTerGameplayAbility_RideDrone::BeginKickJump(const UAnimMontage& Montage, const float Rate)
{
	static const FName AirSection(TEXT("Air"));
	static const FName KickSection(TEXT("Kick"));
	const int32 Air = Montage.GetSectionIndex(AirSection);
	const int32 Kick = Montage.GetSectionIndex(KickSection);
	ATerCharacter* Character = RideCharacter.Get();
	const AActor* Target = RideTarget.Get();
	if (Air == INDEX_NONE || Kick == INDEX_NONE || Rate <= UE_KINDA_SMALL_NUMBER || !Character || !Target)
	{
		return false;
	}
	float AirStart, KickStart, SectionEnd;
	Montage.GetSectionStartAndEndTime(Air, AirStart, SectionEnd);
	Montage.GetSectionStartAndEndTime(Kick, KickStart, SectionEnd);
	if (KickStart <= AirStart)
	{
		return false;
	}
	ActiveKickAirTime = AirStart / Rate;
	ActiveKickTime = KickStart / Rate;

	// Kick 지점: 드론 위 출발 지점에서 찰 방향(조준점 쪽)의 반대편으로 KickBackDistance, 아래로 KickDropHeight.
	FVector KickDirection = (ThrowAimPoint - Target->GetActorLocation()).GetSafeNormal2D();
	if (KickDirection.IsNearlyZero())
	{
		KickDirection = Character->GetActorForwardVector().GetSafeNormal2D();
	}

	// 드론에서 떨어져 경로를 직접 움직인다. 액터는 찰 방향을 계속 보고, 몸이 도는 것은 애니메이션이 맡는다.
	Character->DetachFromActor(FDetachmentTransformRules::KeepWorldTransform);
	bAttached = false;
	Character->SetActorRotation(KickDirection.ToOrientationQuat());
	KickStartLocation = Character->GetActorLocation();
	KickLocation = KickStartLocation - KickDirection * KickBackDistance - FVector(0.0, 0.0, KickDropHeight);
	bKickJump = true;
	// 슬로우모션에서도 끊기지 않게 매 프레임 움직인다. 타격 순간은 게임 시간 타이머라 몽타주 시간과 맞는다.
	UTerAbilityTask_RideAimTick* Task = UTerAbilityTask_RideAimTick::Create(this);
	Task->Ticked.AddDynamic(this, &ThisClass::TickKick);
	Task->ReadyForActivation();
	KickTickTask = Task;
	RideWorld->GetTimerManager().SetTimer(ThrowTimer, this, &ThisClass::ReleaseThrow, FMath::Max(ActiveKickTime, UE_KINDA_SMALL_NUMBER));
	TickKick();
	return true;
}

void UTerGameplayAbility_RideDrone::TickKick()
{
	ATerCharacter* Character = RideCharacter.Get();
	if (!IsSessionCurrent() || !Character)
	{
		Abort();
		return;
	}
	// 박차기 전까지는 드론 위에 있고, 그 뒤로는 뒤로 뛰어올랐다가 타격 지점으로 내려온다(시작 시각 기준으로 계산).
	const double Elapsed = RideWorld->GetTimeSeconds() - KickStartTime;
	ApplyRideTimeDilation(ThrowTimeDilationCurve.Get(), static_cast<float>(Elapsed));
	if (Elapsed <= ActiveKickAirTime)
	{
		Character->SetActorLocation(KickStartLocation);
		return;
	}
	const float Alpha = FMath::Clamp(static_cast<float>((Elapsed - ActiveKickAirTime) / (ActiveKickTime - ActiveKickAirTime)), 0.0f, 1.0f);
	const float Eased = FMath::InterpEaseInOut(0.0f, 1.0f, Alpha, 1.6f);
	FVector Location = FMath::Lerp(KickStartLocation, KickLocation, Eased);
	Location.Z = FMath::Lerp(KickStartLocation.Z, KickLocation.Z, Alpha) + 4.0f * KickJumpHeight * Alpha * (1.0f - Alpha);
	MoveRider(*Character, Location, Character->GetActorQuat());
}

void UTerGameplayAbility_RideDrone::BeginThrow()
{
	ITerRideable* Rideable = Cast<ITerRideable>(RideTarget.Get());
	ATerCharacter* Character = RideCharacter.Get();
	if (bThrowing || !IsSessionCurrent() || !bAttached || !bRideBegun || !Rideable || !Character || !Rideable->CanBeThrown())
	{
		return;
	}
	bThrowing = true;
	bThrowReleased = false;
	if (UTerRideAimComponent* Comp = AimComponent.Get())
	{
		Comp->bThrowing = true;
	}
	// 클릭한 지점을 고정한다: 카메라는 여기를 보고, 드론은 여기로 날아간다.
	ThrowAimPoint = ComputeAimPoint();
	// 드론은 날아가기 전까지 제자리에서 흔들리며 기다린다(미니건도 여기서 멈춘다).
	Rideable->BeginThrowWindup();
	// 레이저가 모체의 벗겨진 장갑에 닿은 채로 찼다면 모체 폭발을 지금 확정한다. 슬로우모션과 차기 연출 카메라는 이 막타에만 쓴다.
	const bool bFinisher = Rideable->LockRideFinisher(ThrowAimPoint);
	// 좌클릭을 받아 차기를 시작한 순간이 커브의 0초다. 첫 프레임에도 시작값을 바로 적용한다.
	KickStartTime = RideWorld->GetTimeSeconds();
	ThrowTimeDilationCurve = bFinisher ? Rideable->GetRideThrowTimeDilationCurve() : nullptr;
	ApplyRideTimeDilation(ThrowTimeDilationCurve.Get(), 0.0f);
	// 꽂아 두었던 검은 뛰어내리며 다시 띄운다.
	StowRideSword();
	// 슬로우모션 커브와 카메라는 드론을 찬 뒤에도 이어진다.
	// 조종 카메라는 놓고(평소 차기는 평소 카메라로, 막타는 차기 카메라가 지금 시점에서 이어받는다).
	if (SteerCameraRequest.IsValid())
	{
		if (UTerCameraComponent* Camera = RideCamera.Get())
		{
			Camera->RemoveCameraRequest(SteerCameraRequest);
		}
		SteerCameraRequest.Reset();
	}
	if (bFinisher)
	{
		KickCameraRequest = PushRideCamera(TerCameraTags::Profile_Ride_Kick);
	}
	if (KickCameraRequest.IsValid())
	{
		const TSubclassOf<UTerCameraMode> ModeClass = Rideable->GetRideCameraMode();
		const UTerCameraMode_RideShot* Shot = ModeClass ? Cast<UTerCameraMode_RideShot>(ModeClass->GetDefaultObject()) : nullptr;
		float Duration = Shot ? Shot->GetShotDuration(TerCameraTags::Profile_Ride_Kick) : 0.0f;
		if (const UCurveFloat* Curve = ThrowTimeDilationCurve.Get())
		{
			const TArray<FRichCurveKey>& Keys = Curve->FloatCurve.GetConstRefOfKeys();
			int32 NormalStart = Keys.Num();
			while (NormalStart > 0 && FMath::IsNearlyEqual(Keys[NormalStart - 1].Value, 1.0f)) --NormalStart;
			if (Keys.IsValidIndex(NormalStart)) Duration = FMath::Min(Duration, Keys[NormalStart].Time);
		}
		TWeakObjectPtr<UTerCameraComponent> WeakCamera = RideCamera;
		TWeakObjectPtr<ATerCharacter> WeakCharacter = RideCharacter;
		TWeakObjectPtr<UWorld> WeakWorld = RideWorld;
		const double CameraStartTime = RideWorld->GetTimeSeconds();
		FTerCameraRequestHandle Handle = KickCameraRequest;
		// 발차기 타격 순간 어빌리티가 끝난 뒤에도, 커브 종료 또는 착지까지만 카메라 요청을 유지한다.
		FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda([WeakCamera, WeakCharacter, WeakWorld, CameraStartTime, Duration, Handle, ModeClass](float) mutable
		{
			UTerCameraComponent* Camera = WeakCamera.Get();
			UWorld* World = WeakWorld.Get();
			if (!Camera || !World || World->bIsTearingDown) return false;
			const ATerCharacter* Rider = WeakCharacter.Get();
			if (!Rider || Rider->GetCharacterMovement()->IsMovingOnGround() || World->GetTimeSeconds() - CameraStartTime >= Duration)
			{
				if (Rider && Camera->IsCameraRequestWinning(Handle))
				{
					const UTerCameraModeStack* Stack = Camera->GetCameraModeStack();
					if (UTerCameraMode_RideShot* Mode = Stack ? Cast<UTerCameraMode_RideShot>(Stack->FindCameraModeInstance(ModeClass)) : nullptr)
					{
						Mode->PrepareKickReturn();
					}
				}
				Camera->RemoveCameraRequest(Handle);
				return false;
			}
			return true;
		}));
	}

	// 날리는 몽타주(뒤로 뛰어 한 바퀴 돌며 돌려차기). Air/Kick 섹션이 있으면 그 시각으로 점프 경로와 타격 순간을 정한다.
	ThrowMontage = Rideable->GetRideThrowMontage();
	if (UAnimMontage* Montage = ThrowMontage.Get())
	{
		UAnimInstance* Anim = Character->GetMesh() ? Character->GetMesh()->GetAnimInstance() : nullptr;
		constexpr float PlayRate = 1.0f;
		if (Anim && Anim->Montage_Play(Montage, PlayRate) > 0.0f && BeginKickJump(*Montage, PlayRate * Montage->RateScale))
		{
			return;
		}
	}

	// 드론을 놓는 순간: 몽타주가 이벤트를 보내면 그때, 아니면 ThrowReleaseDelay 뒤에.
	UAbilityTask_WaitGameplayEvent* ReleaseTask = UAbilityTask_WaitGameplayEvent::WaitGameplayEvent(
		this, TerPlayerTags::Event_Ride_ThrowRelease, nullptr, true, true);
	ReleaseTask->EventReceived.AddDynamic(this, &ThisClass::HandleThrowReleaseEvent);
	ReleaseTask->ReadyForActivation();
	ThrowReleaseTask = ReleaseTask;
	if (ThrowReleaseDelay > 0.0f)
	{
		RideWorld->GetTimerManager().SetTimer(ThrowTimer, this, &ThisClass::ReleaseThrow, ThrowReleaseDelay);
	}
	else
	{
		ReleaseThrow();
	}
}

void UTerGameplayAbility_RideDrone::HandleThrowReleaseEvent(FGameplayEventData Payload)
{
	ReleaseThrow();
}

void UTerGameplayAbility_RideDrone::ReleaseThrow()
{
	ITerRideable* Rideable = Cast<ITerRideable>(RideTarget.Get());
	if (bThrowReleased || !bThrowing || !IsSessionCurrent() || !Rideable)
	{
		return;
	}
	bThrowReleased = true;
	if (UWorld* World = RideWorld.Get())
	{
		World->GetTimerManager().ClearTimer(KickTimer);
	}
	if (UTerAbilityTask_RideAimTick* Task = KickTickTask.Get())
	{
		Task->EndTask();
	}
	// ThrowFromRide가 동기적으로 어빌리티를 끝내므로, 이어 재생할 커브와 시각을 먼저 보관한다.
	const TWeakObjectPtr<UWorld> TailWorld = RideWorld;
	const TWeakObjectPtr<const UCurveFloat> TailCurve = ThrowTimeDilationCurve;
	const TWeakObjectPtr<ATerCharacter> RecoveryCharacter = RideCharacter;
	const TWeakObjectPtr<UAnimMontage> RecoveryMontage = ThrowMontage;
	const double ReleaseTime = RideWorld->GetTimeSeconds();
	const float CurveOffset = static_cast<float>(ReleaseTime - KickStartTime);
	// 클릭한 지점으로 날린다. 성공하면 드론이 EndRide(Thrown)를 방송해 이 어빌리티가 끝난다.
	const FVector Direction = DirectionToAimPoint(ThrowAimPoint);
	LeapDirection = Direction.GetSafeNormal2D();
	bLeapOff = true;
	if (Rideable->ThrowFromRide(Direction))
	{
		UTerDroneKickRecoveryComponent::Start(RecoveryCharacter.Get(), RecoveryMontage.Get());
		if (TailCurve.IsValid() && TailWorld.IsValid())
		{
			// 탑승 어빌리티 수명과 분리해, 같은 게임 시간 축으로 타격 후 2초까지 읽는다.
			UGameplayStatics::SetGlobalTimeDilation(TailWorld.Get(), FMath::Clamp(TailCurve->GetFloatValue(CurveOffset), 0.01f, 20.0f));
			FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda([TailWorld, TailCurve, ReleaseTime, CurveOffset](float)
			{
				UWorld* World = TailWorld.Get();
				if (!World || World->bIsTearingDown)
				{
					return false;
				}
				const float Elapsed = static_cast<float>(World->GetTimeSeconds() - ReleaseTime);
				const bool bFinished = Elapsed >= 2.0f || !TailCurve.IsValid();
				UGameplayStatics::SetGlobalTimeDilation(World, bFinished ? 1.0f
					: FMath::Clamp(TailCurve->GetFloatValue(CurveOffset + Elapsed), 0.01f, 20.0f));
				return !bFinished;
			}));
		}
	}
	else
	{
		ResetRideTimeDilation();
		if (bKickJump)
		{
			// 이미 드론에서 떨어져 뛰어내린 뒤라 조종으로 되돌릴 수 없다. 탑승을 끝내고 떨어진다.
			Abort();
			return;
		}
		// 던지지 못했다(그 사이 상태가 바뀜): 던지기 준비를 모두 되돌리고 계속 조종한다.
		bLeapOff = false;
		bThrowing = false;
		bThrowReleased = false;
		if (UWorld* World = RideWorld.Get())
		{
			World->GetTimerManager().ClearTimer(ThrowTimer);
		}
		if (UAbilityTask_WaitGameplayEvent* Task = ThrowReleaseTask.Get())
		{
			Task->EndTask();
		}
		if (UAnimMontage* Montage = ThrowMontage.Get())
		{
			ATerCharacter* Character = RideCharacter.Get();
			if (UAnimInstance* Anim = Character && Character->GetMesh() ? Character->GetMesh()->GetAnimInstance() : nullptr)
			{
				Anim->Montage_Stop(0.2f, Montage);
			}
		}
		if (UTerRideAimComponent* Comp = AimComponent.Get())
		{
			Comp->bThrowing = false;
		}
	}
}

void UTerGameplayAbility_RideDrone::HandleSwordPlanted()
{
	if (!IsSessionCurrent() || !bRideBegun)
	{
		return;
	}
	// 연출 카메라가 바라보던 방향 대신 드론의 현재 진행 방향에서 조종을 시작한다.
	if (const AActor* Target = RideTarget.Get())
	{
		const FVector Velocity = Target->GetVelocity();
		DroneAim = Velocity.IsNearlyZero(1.0f) ? Target->GetActorRotation() : Velocity.Rotation();
		DroneAim.Pitch = FMath::Clamp(FRotator::NormalizeAxis(DroneAim.Pitch),
			static_cast<double>(AimMinPitch), static_cast<double>(AimMaxPitch));
		DroneAim.Roll = 0.0;
		if (ITerRideable* Rideable = Cast<ITerRideable>(RideTarget.Get()))
		{
			Rideable->SetRideAim(DroneAim);
		}
	}
	// 올라타기 연출 카메라에서 조종 카메라(어깨 너머)로 넘어간다. 조종 카메라가 없으면 평소 카메라로 돌아가며,
	// 그동안의 시점 변화는 마우스 입력으로 읽지 않는다.
	SteerCameraRequest = PushRideCamera(TerCameraTags::Profile_Ride_Steer);
	if (MountCameraRequest.IsValid())
	{
		if (UTerCameraComponent* Camera = RideCamera.Get())
		{
			Camera->RemoveCameraRequest(MountCameraRequest);
		}
		MountCameraRequest.Reset();
		if (!SteerCameraRequest.IsValid())
		{
			CameraInputBlockUntil = RideWorld->GetTimeSeconds() + RideCameraReleaseInputBlock;
		}
	}
	// 이 순간부터 마우스는 카메라가 아니라 드론을 움직인다.
	bSteering = true;
	if (UTerRideAimComponent* Comp = AimComponent.Get())
	{
		Comp->bSteering = true;
	}
	if (ITerRideable* Rideable = Cast<ITerRideable>(RideTarget.Get()))
	{
		if (const ATerCharacter* Character = RideCharacter.Get())
		{
			Rideable->NotifySwordPlanted(Character->GetMesh()->GetSocketLocation(SwordGripSocketName));
		}
	}
}

void UTerGameplayAbility_RideDrone::HandleRideEnded(const ETerRideEndReason Reason)
{
	if (bEnding)
	{
		return;
	}
	// 탑승물이 끝냈으므로 EndAbility에서 다시 EndRide를 부르지 않는다.
	bRideBegun = false;
	if (IsActive())
	{
		EndAbility(CurrentSpecHandle, CurrentActorInfo, CurrentActivationInfo, true,
			Reason == ETerRideEndReason::Interrupted || Reason == ETerRideEndReason::Destroyed);
	}
}

void UTerGameplayAbility_RideDrone::HandleInvalidState(FGameplayTag Tag, int32 Count)
{
	if (Count > 0)
	{
		Abort();
	}
}

void UTerGameplayAbility_RideDrone::HandleActorEndPlay(AActor* Actor, EEndPlayReason::Type Reason)
{
	Abort();
}

void UTerGameplayAbility_RideDrone::Abort()
{
	if (IsActive() && !bEnding)
	{
		EndAbility(CurrentSpecHandle, CurrentActorInfo, CurrentActivationInfo, true, true);
	}
}

void UTerGameplayAbility_RideDrone::EndAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo,
	const FGameplayAbilityActivationInfo ActivationInfo, bool bReplicateEndAbility, bool bWasCancelled)
{
	if (bEnding || !IsEndAbilityValid(Handle, ActorInfo))
	{
		return;
	}
	if (ScopeLockCount > 0)
	{
		WaitingToExecute.Add(FPostLockDelegate::CreateUObject(this, &ThisClass::EndAbility,
			Handle, ActorInfo, ActivationInfo, bReplicateEndAbility, bWasCancelled));
		return;
	}
	bEnding = true;
	ResetRideTimeDilation();
	// 올라타기·조종 카메라는 탑승과 함께 놓는다. 성공한 차기 카메라는 커브 종료/착지 때 별도로 놓는다.
	if (UTerCameraComponent* Camera = RideCamera.Get())
	{
		if (MountCameraRequest.IsValid())
		{
			Camera->RemoveCameraRequest(MountCameraRequest);
		}
		if (SteerCameraRequest.IsValid())
		{
			Camera->RemoveCameraRequest(SteerCameraRequest);
		}
		if (!bLeapOff && KickCameraRequest.IsValid())
		{
			Camera->RemoveCameraRequest(KickCameraRequest);
		}
	}
	MountCameraRequest.Reset();
	SteerCameraRequest.Reset();
	KickCameraRequest.Reset();
	if (UWorld* World = RideWorld.Get())
	{
		World->GetTimerManager().ClearTimer(SwordPlantTimer);
		World->GetTimerManager().ClearTimer(SwordDrawTimer);
		World->GetTimerManager().ClearTimer(KickTimer);
		World->GetTimerManager().ClearTimer(MountTimer);
		World->GetTimerManager().ClearTimer(ThrowTimer);
	}
	if (UTerRideAimComponent* Comp = AimComponent.Get())
	{
		Comp->Reset();
		if (bCreatedAimComponent)
		{
			Comp->DestroyComponent();
		}
	}
	if (UAbilitySystemComponent* ASC = RideASC.Get())
	{
		ASC->RegisterGameplayTagEvent(TerCombatGameplayTags::State_Dead).Remove(DeadHandle);
		ASC->RegisterGameplayTagEvent(TerCombatGameplayTags::State_Reacting).Remove(ReactingHandle);
		ASC->RegisterGameplayTagEvent(TerCombatGameplayTags::State_GuardStun).Remove(GuardStunHandle);
	}

	// 탑승물에 끝을 알린다(탑승물이 먼저 끝낸 경우 bRideBegun은 이미 false).
	if (AActor* Target = RideTarget.Get())
	{
		Target->OnEndPlay.RemoveDynamic(this, &ThisClass::HandleActorEndPlay);
		if (ITerRideable* Rideable = Cast<ITerRideable>(Target))
		{
			Rideable->GetOnRideEnded().Remove(RideEndedHandle);
			if (bRideBegun)
			{
				bRideBegun = false;
				Rideable->EndRide(ETerRideEndReason::Interrupted);
			}
		}
	}

	if (ATerCharacter* Character = RideCharacter.Get())
	{
		Character->OnEndPlay.RemoveDynamic(this, &ThisClass::HandleActorEndPlay);
		// 탑승 중 꺼낸 검은 평소처럼 다시 띄워 둔다.
		StowRideSword();
		// 올라타기 몽타주는 정리하지만, 던지고 뛰어내리는 몽타주는 끝까지 재생되게 둔다.
		if (UAnimMontage* Montage = MountMontage.Get())
		{
			if (UAnimInstance* Anim = Character->GetMesh() ? Character->GetMesh()->GetAnimInstance() : nullptr)
			{
				Anim->Montage_Stop(0.2f, Montage);
			}
		}
		if (!bLeapOff)
		{
			if (UAnimMontage* Montage = ThrowMontage.Get())
			{
				if (UAnimInstance* Anim = Character->GetMesh() ? Character->GetMesh()->GetAnimInstance() : nullptr)
				{
					Anim->Montage_Stop(0.2f, Montage);
				}
			}
		}
		if (bAttached)
		{
			Character->DetachFromActor(FDetachmentTransformRules::KeepWorldTransform);
			FRotator Upright = Character->GetActorRotation();
			Upright.Pitch = 0.0;
			Upright.Roll = 0.0;
			// 던진 뒤에는 던진 방향을 보고 내려선다.
			if (bLeapOff && !LeapDirection.IsNearlyZero()) Upright.Yaw = LeapDirection.Rotation().Yaw;
			Character->SetActorRotation(Upright);
		}
		if (bMovementLocked)
		{
			Character->GetCapsuleComponent()->SetCollisionEnabled(PreviousCapsuleCollision);
			Character->bUseControllerRotationYaw = bPreviousControllerYaw;
			UCharacterMovementComponent* Movement = Character->GetCharacterMovement();
			const UAbilitySystemComponent* ASC = RideASC.Get();
			if (Movement->MovementMode == MOVE_None && ASC && !ASC->HasMatchingGameplayTag(TerCombatGameplayTags::State_Dead))
			{
				// 공중에서 풀려나므로 낙하로 복원한다(이전 모드는 점프 공격의 비행 상태일 수 있다).
				Movement->SetMovementMode(MOVE_Falling);
				// 드론을 던지고 뛰어내린다: 던진 반대쪽 위로 튕겨 나간다.
				if (bLeapOff)
				{
					Character->LaunchCharacter(-LeapDirection * LeapBackSpeed + FVector(0.0, 0.0, LeapUpSpeed), true, true);
				}
			}
		}
	}
	if (bInputLocked && RideController.IsValid())
	{
		RideController->SetIgnoreMoveInput(false);
	}
	Super::EndAbility(Handle, ActorInfo, ActivationInfo, bReplicateEndAbility, bWasCancelled);
	RideCharacter.Reset();
	RideTarget.Reset();
	RideController.Reset();
	RideASC.Reset();
	RideWorld.Reset();
}
