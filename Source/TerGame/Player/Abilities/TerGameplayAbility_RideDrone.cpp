#include "Player/Abilities/TerGameplayAbility_RideDrone.h"

#include "AbilitySystem/TerPlayerAbilitySystemComponent.h"
#include "Character/TerCharacter.h"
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
#include "Player/Component/TerWeaponPresentationComponent.h"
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

	FGameplayEventData Request;
	Request.Instigator = Character;
	Request.Target = Target;
	FGameplayAbilitySpec Spec(StaticClass(), 1, INDEX_NONE, Character);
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

	if (ActiveTakeoffDelay + ActiveMountDuration <= 0.0f)
	{
		FinishMount();
		return;
	}
	RideWorld->GetTimerManager().SetTimer(MountTimer, this, &ThisClass::TickMount, 1.0f / 60.0f, true);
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

void UTerGameplayAbility_RideDrone::TickMount()
{
	ATerCharacter* Character = RideCharacter.Get();
	const USceneComponent* Anchor = MountAnchor.Get();
	if (!IsSessionCurrent() || !Character || !Anchor)
	{
		Abort();
		return;
	}
	// 타이머는 프레임이 길면 한 프레임에 여러 번 불리므로 누적 델타가 아니라 시작 시각 기준으로 계산한다.
	const double Elapsed = RideWorld->GetTimeSeconds() - MountStartTime - ActiveTakeoffDelay;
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
		Character->SetActorLocationAndRotation(Location, Target.GetRotation());
		return;
	}
	const float Eased = FMath::InterpEaseInOut(0.0f, 1.0f, Alpha, 2.0f);
	FVector Location = FMath::Lerp(MountStartLocation, Target.GetLocation(), Eased);
	Location.Z += FMath::Sin(UE_PI * Alpha) * MountArcHeight;
	Character->SetActorLocationAndRotation(Location, FQuat::Slerp(MountStartRotation, Target.GetRotation(), Eased));
}

void UTerGameplayAbility_RideDrone::FinishMount()
{
	ATerCharacter* Character = RideCharacter.Get();
	USceneComponent* Anchor = MountAnchor.Get();
	if (UWorld* World = RideWorld.Get())
	{
		World->GetTimerManager().ClearTimer(MountTimer);
	}
	if (!IsSessionCurrent() || !Character || !Anchor)
	{
		Abort();
		return;
	}
	Character->AttachToComponent(Anchor, FAttachmentTransformRules::SnapToTargetNotIncludingScale);
	Character->SetActorRelativeTransform(MountRelative);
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

FVector UTerGameplayAbility_RideDrone::ComputeThrowDirection() const
{
	const ATerCharacter* Character = RideCharacter.Get();
	const AActor* Target = RideTarget.Get();
	const AController* Controller = RideController.Get();
	UWorld* World = RideWorld.Get();
	if (!Character || !Target || !Controller || !World)
	{
		return Character ? Character->GetActorForwardVector() : FVector::ForwardVector;
	}
	// 카메라 중앙이 가리키는 지점을 찾고, 드론에서 그 지점으로 날린다(시차 때문에 시선 방향 그대로는 빗나간다).
	FVector ViewLocation;
	FRotator ViewRotation;
	Controller->GetPlayerViewPoint(ViewLocation, ViewRotation);
	const FVector ViewDirection = ViewRotation.Vector();
	const FVector End = ViewLocation + ViewDirection * ThrowAimRange;
	FCollisionQueryParams Params(SCENE_QUERY_STAT(TerRideThrowAim), false, Character);
	Params.AddIgnoredActor(Target);
	FHitResult Hit;
	const FVector AimPoint = World->LineTraceSingleByChannel(Hit, ViewLocation, End, ECC_Visibility, Params) ? Hit.ImpactPoint : End;
	const FVector ToAim = AimPoint - Target->GetActorLocation();
	return ToAim.SizeSquared() > FMath::Square(300.0) ? ToAim.GetSafeNormal() : ViewDirection;
}

void UTerGameplayAbility_RideDrone::BeginThrow()
{
	const ITerRideable* Rideable = Cast<ITerRideable>(RideTarget.Get());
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

	// 던지는 몽타주(뛰어내리며 검을 휘두름). 없으면 타이머만으로 진행한다.
	ThrowMontage = Rideable->GetRideThrowMontage();
	if (UAnimMontage* Montage = ThrowMontage.Get())
	{
		if (UAnimInstance* Anim = Character->GetMesh() ? Character->GetMesh()->GetAnimInstance() : nullptr)
		{
			Anim->Montage_Play(Montage);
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
	// 놓는 순간의 조준 방향으로 던진다. 성공하면 드론이 EndRide(Thrown)를 방송해 이 어빌리티가 끝난다.
	const FVector Direction = ComputeThrowDirection();
	LeapDirection = Direction.GetSafeNormal2D();
	bLeapOff = true;
	if (!Rideable->ThrowFromRide(Direction))
	{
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
	// 이 순간부터 마우스는 카메라가 아니라 드론을 움직인다.
	bSteering = true;
	if (UTerRideAimComponent* Comp = AimComponent.Get())
	{
		Comp->bSteering = true;
	}
	if (ITerRideable* Rideable = Cast<ITerRideable>(RideTarget.Get()))
	{
		Rideable->NotifySwordPlanted();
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
	if (UWorld* World = RideWorld.Get())
	{
		World->GetTimerManager().ClearTimer(SwordPlantTimer);
		World->GetTimerManager().ClearTimer(SwordDrawTimer);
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
		if (bSwordDrawn)
		{
			bSwordDrawn = false;
			if (UTerWeaponPresentationComponent* Presentation = Character->FindComponentByClass<UTerWeaponPresentationComponent>())
			{
				Presentation->SetWeaponPresentationState(TerEquipmentSlots::Katana, ETerWeaponPresentationState::Stowed);
			}
		}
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
