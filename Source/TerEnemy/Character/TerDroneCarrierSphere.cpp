#include "TerDroneCarrierSphere.h"

#include "AbilitySystem/TerAbilitySystemComponent.h"
#include "AbilitySystemGlobals.h"
#include "AI/Combat/TerAIHurtboxComponent.h"
#include "Combat/Component/TerAdaptivePoiseComponent.h"
#include "Combat/Component/TerMonsterDamageReceiverComponent.h"
#include "Combat/TerCombatGameplayTags.h"
#include "Combat/Damage/TerCombatHitDispatcher.h"
#include "Combat/GAS/TerGameplayEffectContext.h"
#include "Combat/Message/TerEnemyDeathMessage.h"
#include "Combat/Message/TerEnemyPlayerDetectedMessage.h"
#include "Combat/Message/TerEnemyPlayerLostMessage.h"
#include "Common/TerDroneSquadComponent.h"
#include "Common/TerDroneCarrierDeathComponent.h"
#include "Common/TerEnemyHitSound.h"
#include "Combat/Damage/TerDamageTypes.h"
#include "Data/TerEnemyAttributeSet.h"
#include "Data/TerEnemyStatusTableRow.h"
#include "UI/Viewmodel/TerTargetInfoViewModel.h"
#include "Character/TerCharacter.h"
#include "Physics/TerPhysics.h"
#include "Suget/Scan/TerScannableComponent.h"
#include "TerLogChannels.h"
#include "NiagaraComponent.h"
#include "Components/BoxComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/ChildActorComponent.h"
#include "Components/LightComponent.h"
#include "Components/TextRenderComponent.h"
#include "Engine/BlueprintGeneratedClass.h"
#include "Components/MeshComponent.h"
#include "Engine/World.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "GameFramework/GameplayMessageSubsystem.h"
#include "GameFramework/PlayerController.h"
#include "TimerManager.h"
#include "Components/AudioComponent.h"
#include "Kismet/GameplayStatics.h"
#include "Sound/SoundBase.h"
#include "UObject/ConstructorHelpers.h"

ATerDroneCarrierSphere::ATerDroneCarrierSphere()
{
	PrimaryActorTick.bCanEverTick = true;
	AutoPossessAI = EAutoPossessAI::Disabled;
	TargetRankTag = TerCombatGameplayTags::Character_Type_Enemy_Elite;
	DisplayName = NSLOCTEXT("TerEnemy", "DroneCarrierName", "Drone Carrier");

	SceneRoot = CreateDefaultSubobject<USceneComponent>(TEXT("SceneRoot"));
	SetRootComponent(SceneRoot);

	HoverPivot = CreateDefaultSubobject<USceneComponent>(TEXT("HoverPivot"));
	HoverPivot->SetupAttachment(SceneRoot);

	GroundAnchor = CreateDefaultSubobject<USceneComponent>(TEXT("GroundAnchor"));
	GroundAnchor->SetupAttachment(SceneRoot);

	// 본체 구체(SM 반경 50 * 5.12)를 감싸는 크기
	Hurtbox = CreateDefaultSubobject<UAIHurtboxComponent>(TEXT("HurtBox"));
	Hurtbox->SetupAttachment(HoverPivot);
	Hurtbox->InitBoxExtent(FVector(256.0));

	// 플레이어 상호작용 탐색(OverlapMultiByObjectType, Interactable)에 걸리도록 본체보다 약간 크게
	InteractionBounds = CreateDefaultSubobject<UBoxComponent>(TEXT("InteractionBounds"));
	InteractionBounds->SetupAttachment(HoverPivot);
	InteractionBounds->InitBoxExtent(FVector(320.0));
	InteractionBounds->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	InteractionBounds->SetCollisionObjectType(TerObjectType::Interactable);
	InteractionBounds->SetCollisionResponseToAllChannels(ECR_Ignore);
	InteractionBounds->SetCollisionResponseToChannel(ECC_Pawn, ECR_Overlap);
	PowerUpPromptText = NSLOCTEXT("TerEnemy", "DroneCarrierPowerUp", "Power On");

	ScannableComponent = CreateDefaultSubobject<UTerScannableComponent>(TEXT("ScannableComponent"));
	ScannableComponent->SetMaxScanDistance(5000.0f);
	DormantScanDescription = NSLOCTEXT("TerEnemy", "DroneCarrierDormantScan", "Dormant. Can be powered on.");

	AbilitySystemComponent = CreateDefaultSubobject<UTerAbilitySystemComponent>(TEXT("AbilitySystemComponent"));
	AttributeSet = CreateDefaultSubobject<UTerEnemyAttributeSet>(TEXT("Attributes"));
	DamageReceiverComponent = CreateDefaultSubobject<UTerMonsterDamageReceiverComponent>(TEXT("DamageReceiverComponent"));
	SoundCatalogComponent = TerEnemyHitSound::CreateSoundCatalog(this);
	static ConstructorHelpers::FObjectFinder<USoundBase> PowerUpWave(TEXT("/Game/Ter/Enemy/DroneCarrier/Audio/SW_DC_PowerUp"));
	PowerUpSound = PowerUpWave.Object;
	static ConstructorHelpers::FObjectFinder<USoundBase> HoverWave(TEXT("/Game/Ter/Enemy/DroneCarrier/Audio/SW_DC_HoverLoop"));
	HoverLoopSound = HoverWave.Object;
	static ConstructorHelpers::FObjectFinder<USoundBase> LiftOffWave(TEXT("/Game/Ter/Enemy/DroneCarrier/Audio/SW_DC_LiftOff"));
	LiftOffSound = LiftOffWave.Object;
	static ConstructorHelpers::FObjectFinder<USoundBase> AlertWave(TEXT("/Game/Ter/Enemy/DroneCarrier/Audio/SW_DC_Alert"));
	AlertSound = AlertWave.Object;
	CombatComponent = CreateDefaultSubobject<UTerCombatComponent>(TEXT("CombatComponent"));
	PoiseComponent = CreateDefaultSubobject<UTerAdaptivePoiseComponent>(TEXT("PoiseComponent"));
	DroneSquad = CreateDefaultSubobject<UTerDroneSquadComponent>(TEXT("DroneSquad"));
	DeathComponent = CreateDefaultSubobject<UTerDroneCarrierDeathComponent>(TEXT("DeathComponent"));
}

UAbilitySystemComponent* ATerDroneCarrierSphere::GetAbilitySystemComponent() const
{
	return AbilitySystemComponent;
}

bool ATerDroneCarrierSphere::ReceiveCombatHit(const FTerCombatHitRequest& Request)
{
	if (AbilitySystemComponent && AbilitySystemComponent->HasMatchingGameplayTag(TerCombatGameplayTags::State_Appearing))
	{
		return false;
	}

	if (PowerState != ETerDroneCarrierPowerState::Active || !DamageReceiverComponent
		|| (DeathComponent && DeathComponent->IsDying())) return false;
	if (Request.DamageSpec.IsValid())
	{
		const FGameplayEffectContextHandle& Handle = Request.DamageSpec.Data->GetContext();
		const FTerGameplayEffectContext* Context = FTerGameplayEffectContext::Extract(Handle);
		const FTerCombatHitData* Data = Context ? Context->GetCombatHitData() : nullptr;
		const FHitResult* Hit = Handle.GetHitResult();
		if (Data && Data->GetHitId() == TEXT("DroneRideMinigun"))
		{
			if (DeathComponent && Hit) DeathComponent->ReceiveRideMinigunHit(Hit->ImpactPoint, Data->GetAttackDirection());
			return true; // 미니건은 장갑만 깎는다. HP·포이즈 피해 경로에는 전달하지 않는다.
		}
		if (Data && Data->GetHitId() == TEXT("DroneThrowArmorBreak"))
		{
			if (DeathComponent && Hit) DeathComponent->BreakArmorAt(Hit->ImpactPoint, Data->GetAttackDirection());
			return true; // 장갑만 벗겨낸다. 구체 HP·포이즈에는 피해가 없어 부서지지 않는다.
		}
		if (Data && Data->GetHitId() == TEXT("DroneThrowExplosion")) return true;
	}
	return DamageReceiverComponent->ReceiveCombatHit(Request);
}

bool ATerDroneCarrierSphere::TraceThrownDroneImpact(const FVector& Start, const FVector& End,
	FHitResult& OutHit, bool& bOutCoreHit) const
{
	return DeathComponent && DeathComponent->TraceThrownDroneImpact(Start, End, OutHit, bOutCoreHit);
}

bool ATerDroneCarrierSphere::CanTakeFinisher() const
{
	return PowerState == ETerDroneCarrierPowerState::Active && DeathComponent && !DeathComponent->IsDying();
}

FVector ATerDroneCarrierSphere::GetDefaultLockOnPivotLocation() const
{
	return HoverPivot->GetComponentTransform().TransformPosition(LockOnOffset);
}

bool ATerDroneCarrierSphere::TryGetLockOnLocation(FVector& OutLocation) const
{
	if (PowerState != ETerDroneCarrierPowerState::Active || (CombatComponent && CombatComponent->IsDead())) return false;
	OutLocation = GetDefaultLockOnPivotLocation();
	return true;
}

UTerTargetInfoViewModel* ATerDroneCarrierSphere::CreateTargetInfoViewModel(UObject* Outer)
{
	return UTerTargetInfoViewModel::CreateFromActor(Outer, this, DisplayName, TargetInfoMeshes);
}

bool ATerDroneCarrierSphere::CanInteract_Implementation(const ATerCharacter* Interactor) const
{
	return PowerState == ETerDroneCarrierPowerState::Dormant && IsValid(Interactor);
}

void ATerDroneCarrierSphere::GetInteractionOptions_Implementation(const ATerCharacter* Interactor, TArray<FTerInteractionOption>& OutOptions) const
{
	OutOptions.Reset();
	if (!ITerInteractable::Execute_CanInteract(const_cast<ThisClass*>(this), Interactor)) return;

	FTerInteractionOption& Option = OutOptions.AddDefaulted_GetRef();
	Option.Target = const_cast<ThisClass*>(this);
	Option.Prompt = PowerUpPromptText;
	Option.StableId = PowerUpOptionId;
}

bool ATerDroneCarrierSphere::TryGetInteractionApproachPlan_Implementation(const ATerCharacter* Interactor,
	const FTerInteractionOption& Option, FTerInteractionApproachPlan& OutPlan) const
{
	OutPlan = FTerInteractionApproachPlan();
	if (!PowerUpInteractionMontage)
	{
		return true;
	}
	if (!CanInteract_Implementation(Interactor) || Option.Target != this || !Hurtbox)
	{
		return false;
	}
	const FVector Center = Hurtbox->GetComponentLocation();
	FVector Away = (Interactor->GetActorLocation() - Center).GetSafeNormal2D();
	if (Away.IsNearlyZero())
	{
		Away = -Interactor->GetActorForwardVector().GetSafeNormal2D();
	}
	// 손바닥이 표면에 닿는 거리. 구체 어느 쪽에서 상호작용해도 가까운 표면을 향한다.
	FVector Goal = Center + Away * (Hurtbox->GetScaledBoxExtent().GetMax() + 45.0f);
	Goal.Z = Interactor->GetActorLocation().Z;
	FCollisionQueryParams Params(SCENE_QUERY_STAT(DroneCarrierInteractionFloor), false, this);
	Params.AddIgnoredActor(Interactor);
	FHitResult Floor;
	if (!GetWorld()->LineTraceSingleByChannel(Floor, Goal + FVector(0.0, 0.0, 100.0),
		Goal - FVector(0.0, 0.0, 500.0), ECC_Visibility, Params))
	{
		return false;
	}
	// 본체와 연기 셸의 실제 충돌보다 안쪽을 목표로 잡으면 접근이 막혀 몽타주를 시작하지 못한다.
	const UCapsuleComponent* Capsule = Interactor->GetCapsuleComponent();
	const float HalfHeight = Capsule->GetScaledCapsuleHalfHeight();
	const FVector StandCenter = Floor.ImpactPoint + FVector(0.0, 0.0, HalfHeight);
	FCollisionQueryParams ClearanceParams(SCENE_QUERY_STAT(DroneCarrierInteractionClearance), false, Interactor);
	FHitResult Clearance;
	const FCollisionShape Shape = FCollisionShape::MakeCapsule(Capsule->GetScaledCapsuleRadius(),
		FMath::Max(Capsule->GetScaledCapsuleRadius(), HalfHeight - 2.0f));
	if (GetWorld()->SweepSingleByChannel(Clearance, StandCenter + Away * 100.0f, StandCenter, FQuat::Identity,
		Capsule->GetCollisionObjectType(), Shape, ClearanceParams,
		FCollisionResponseParams(Capsule->GetCollisionResponseToChannels())))
	{
		if (Clearance.GetActor() != this)
		{
			return false;
		}
		Floor.ImpactPoint.X = Clearance.Location.X + Away.X * 2.0;
		Floor.ImpactPoint.Y = Clearance.Location.Y + Away.Y * 2.0;
	}
	OutPlan.Mode = ETerInteractionApproachMode::Points;
	OutPlan.ApproachFloor = FTransform((-Away).Rotation(), Floor.ImpactPoint);
	OutPlan.AcceptanceRadius = 5.0f;
	OutPlan.YawAcceptanceDegrees = 2.0f;
	OutPlan.Montage = PowerUpInteractionMontage;
	return true;
}

bool ATerDroneCarrierSphere::ExecuteInteractionOption_Implementation(ATerCharacter* Interactor, const FTerInteractionOption& Option)
{
	if (Option.Target != this || !ITerInteractable::Execute_CanInteract(this, Interactor)) return false;
	PowerUp();
	return true;
}

void ATerDroneCarrierSphere::PowerUp()
{
	if (PowerState != ETerDroneCarrierPowerState::Dormant) return;

	PowerState = ETerDroneCarrierPowerState::PoweringUp;
	PowerUpElapsed = 0.0f;
	NextFlickerTime = 0.0f;
	HoverTime = 0.0f;
	FlickerStream.Initialize(GetTypeHash(GetFName()));
	InteractionBounds->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	ApplyDormantBounds(false);
	SetActorTickEnabled(true);
	UGameplayStatics::PlaySoundAtLocation(this, PowerUpSound, HoverPivot->GetComponentLocation());
}

void ATerDroneCarrierSphere::ApplyDormantBounds(const bool bDormant)
{
	if (bDormant)
	{
		if (!DormantBoundsMeshes.IsEmpty() || DormantBoundsScale >= 1.0f) return;
		for (UActorComponent* Component : GetComponents())
		{
			if (UMeshComponent* Mesh = Cast<UMeshComponent>(Component))
			{
				DormantBoundsMeshes.Add(Mesh);
				DormantBoundsOriginalScales.Add(Mesh->BoundsScale);
				Mesh->SetBoundsScale(Mesh->BoundsScale * DormantBoundsScale);
			}
		}
		return;
	}

	for (int32 Index = 0; Index < DormantBoundsMeshes.Num(); ++Index)
	{
		if (UMeshComponent* Mesh = DormantBoundsMeshes[Index].Get())
		{
			Mesh->SetBoundsScale(DormantBoundsOriginalScales[Index]);
		}
	}
	DormantBoundsMeshes.Reset();
	DormantBoundsOriginalScales.Reset();
}

void ATerDroneCarrierSphere::UpdatePowerUp(const float DeltaSeconds)
{
	PowerUpElapsed += DeltaSeconds;

	if (PowerUpElapsed < PowerUpFlickerDuration)
	{
		// 발차기 직후 작게 흔들리고 원래 잠든 자세로 돌아온 뒤 떠오른다.
		const float ImpactAlpha = FMath::Clamp(PowerUpElapsed / 0.65f, 0.0f, 1.0f);
		const float ImpactShake = 1.2f * FMath::Sin(ImpactAlpha * PI) * FMath::Sin(ImpactAlpha * 2.0f * PI);
		HoverPivot->SetRelativeRotation(DormantPivotRotation + FRotator(ImpactShake, 0.0f, ImpactShake * 0.35f));
		if (PowerUpElapsed >= NextFlickerTime)
		{
			// 처음엔 드물게 켜지고 갈수록 켜져 있는 비율이 높아진다.
			const float Alpha = PowerUpElapsed / PowerUpFlickerDuration;
			SetFlickerLightsOn(FlickerStream.FRand() < FMath::Lerp(0.15f, 0.95f, Alpha * Alpha));
			NextFlickerTime = PowerUpElapsed + FlickerStream.FRandRange(0.04f, 0.16f);
		}
		return;
	}

	if (!bOutputsPowered)
	{
		SetOutputsPowered(true);
		// 떠오르기 시작하는 순간 한 번. 본체와 함께 올라가도록 HoverPivot에 붙인다.
		if (LiftOffSound) UGameplayStatics::SpawnSoundAttached(LiftOffSound, HoverPivot);
	}

	const float RiseElapsed = PowerUpElapsed - PowerUpFlickerDuration;
	SetShellFade(ShellFadeInDuration > 0.0f ? FMath::Clamp(RiseElapsed / ShellFadeInDuration, 0.0f, 1.0f) : 1.0f);

	HoverTime += DeltaSeconds;
	const float RiseAlpha = PowerUpRiseDuration > 0.0f
		? FMath::Clamp((PowerUpElapsed - PowerUpFlickerDuration) / PowerUpRiseDuration, 0.0f, 1.0f) : 1.0f;
	const float Eased = FMath::SmoothStep(0.0f, 1.0f, RiseAlpha);

	FVector HoverLocation;
	FRotator HoverRotation;
	GetHoverPose(HoverLocation, HoverRotation);
	HoverPivot->SetRelativeLocationAndRotation(
		FMath::Lerp(DormantPivotOffset, HoverLocation, static_cast<double>(Eased)),
		FQuat::Slerp(DormantPivotRotation.Quaternion(), HoverRotation.Quaternion(), Eased));

	if (RiseAlpha >= 1.0f)
	{
		FinishPowerUp();
	}
}

void ATerDroneCarrierSphere::FinishPowerUp()
{
	PowerState = ETerDroneCarrierPowerState::Active;
	if (!bOutputsPowered)
	{
		SetOutputsPowered(true);
	}
	SetShellFade(1.0f);
	Hurtbox->SetCollisionEnabled(HurtboxCollision);
	InteractionBounds->SetCollisionEnabled(ECollisionEnabled::NoCollision);

	if (ScannableComponent)
	{
		ScannableComponent->SetScannableInfo(DisplayName, FText::GetEmpty());
		ScannableComponent->SetMarkerColor(FLinearColor(1.0f, 0.08f, 0.05f));
		ScannableComponent->SetOutlineColor(ScannableComponent->GetMarkerColor());
	}

	SetActorTickEnabled(bHoverEnabled);
	if (!HoverVoice.IsValid() && HoverLoopSound)
	{
		HoverVoice = UGameplayStatics::SpawnSoundAttached(HoverLoopSound, HoverPivot);
	}

	if (!bInCombat && !bAlerting && PerceptionRadius > 0.0f)
	{
		GetWorldTimerManager().SetTimer(PerceptionTimer, this, &ThisClass::CheckPerception, 0.25f, true);
	}
}

void ATerDroneCarrierSphere::InitHologram()
{
	if (!HologramMaterial) return;

	// 라벨 전체가 MID 하나를 공유해 색/투명도를 한 번에 바꾼다. TextRender가 폰트 파라미터를 이 MID에 채운다.
	HologramMID = UMaterialInstanceDynamic::Create(HologramMaterial, this);
	for (UActorComponent* Component : GetComponents())
	{
		if (UTextRenderComponent* Text = Cast<UTextRenderComponent>(Component))
		{
			Text->SetTextMaterial(HologramMID);
		}
	}
	SetHologram(HologramIdleColor, 1.0f);
}

void ATerDroneCarrierSphere::SetHologram(const FLinearColor& Color, const float Opacity) const
{
	static const FName ColorName(TEXT("Color"));
	static const FName OpacityName(TEXT("Opacity"));
	static const FName StatusColorName(TEXT("StatusColor"));
	static const FName StatusOpacityName(TEXT("StatusOpacity"));
	if (HologramMID)
	{
		HologramMID->SetVectorParameterValue(ColorName, Color);
		HologramMID->SetScalarParameterValue(OpacityName, Opacity);
	}
	// 본체 LED도 홀로그램과 같은 상태색·펄스를 따른다.
	for (UMaterialInstanceDynamic* MID : StatusMIDs)
	{
		MID->SetVectorParameterValue(StatusColorName, Color);
		MID->SetScalarParameterValue(StatusOpacityName, Opacity);
	}
}

void ATerDroneCarrierSphere::InitStatusMaterials()
{
	static const FName PowerName(TEXT("Power"));
	auto Collect = [this](const AActor* Source)
	{
		for (UActorComponent* Component : Source->GetComponents())
		{
			UMeshComponent* Mesh = Cast<UMeshComponent>(Component);
			if (!Mesh) continue;
			for (int32 Index = 0; Index < Mesh->GetNumMaterials(); ++Index)
			{
				const UMaterialInterface* Material = Mesh->GetMaterial(Index);
				float Unused = 0.0f;
				if (Material && Material->GetScalarParameterValue(FHashedMaterialParameterInfo(PowerName), Unused))
				{
					StatusMIDs.Add(Mesh->CreateDynamicMaterialInstance(Index));
				}
			}
		}
	};

	Collect(this);
	for (UActorComponent* Component : GetComponents())
	{
		const UChildActorComponent* ChildComponent = Cast<UChildActorComponent>(Component);
		if (const AActor* Child = ChildComponent ? ChildComponent->GetChildActor() : nullptr)
		{
			Collect(Child);
		}
	}
}

void ATerDroneCarrierSphere::SetShellFade(const float Alpha) const
{
	static const FName AlphaMultName(TEXT("AlphaMult"));
	if (UMaterialInstanceDynamic* MID = ShellMID.Get())
	{
		MID->SetScalarParameterValue(AlphaMultName, ShellBaseAlpha * Alpha);
	}
}

void ATerDroneCarrierSphere::SetStatusPower(const float Power) const
{
	static const FName PowerName(TEXT("Power"));
	for (UMaterialInstanceDynamic* MID : StatusMIDs)
	{
		MID->SetScalarParameterValue(PowerName, Power);
	}
}

void ATerDroneCarrierSphere::CheckPerception()
{
	if (AbilitySystemComponent->HasMatchingGameplayTag(TerCombatGameplayTags::State_Appearing))
	{
		return;
	}

	const double RadiusSquared = FMath::Square(static_cast<double>(PerceptionRadius));
	const FVector Origin = HoverPivot->GetComponentLocation();
	for (FConstPlayerControllerIterator It = GetWorld()->GetPlayerControllerIterator(); It; ++It)
	{
		const APlayerController* Player = It->Get();
		APawn* Pawn = Player ? Player->GetPawn() : nullptr;
		if (IsValid(Pawn) && FVector::DistSquared(Pawn->GetActorLocation(), Origin) <= RadiusSquared)
		{
			const UAbilitySystemComponent* ASC = UAbilitySystemGlobals::GetAbilitySystemComponentFromActor(Pawn, true);
			if (ASC && ASC->HasMatchingGameplayTag(TerCombatGameplayTags::State_Dead)) continue;
			BeginAlert(Pawn);
			return;
		}
	}
}

void ATerDroneCarrierSphere::BeginAlert(AActor* Target)
{
	if (bAlerting || bInCombat || !IsValid(Target)) return;
	UAbilitySystemComponent* ASC = UAbilitySystemGlobals::GetAbilitySystemComponentFromActor(Target, true);
	if (ASC && ASC->HasMatchingGameplayTag(TerCombatGameplayTags::State_Dead)) return;

	GetWorldTimerManager().ClearTimer(PerceptionTimer);
	ClearPerceivedTarget();
	PerceivedTarget = Target;
	PerceivedTargetASC = ASC;
	Target->OnEndPlay.AddUniqueDynamic(this, &ThisClass::HandleTargetEndPlay);
	if (ASC)
	{
		TargetDeathHandle = ASC->RegisterGameplayTagEvent(TerCombatGameplayTags::State_Dead, EGameplayTagEventType::NewOrRemoved)
			.AddUObject(this, &ThisClass::HandleTargetDeathTag);
	}
	bAlerting = true;
	AlertElapsed = 0.0f;
	SetActorTickEnabled(true);

	if (UGameplayMessageSubsystem::HasInstance(this))
	{
		const FTerEnemyPlayerDetectedMessage Message = {this, Target};
		UGameplayMessageSubsystem::Get(this).BroadcastMessage(TerCombatGameplayTags::Event_PlayerDetected, Message);
	}
}

void ATerDroneCarrierSphere::ClearPerceivedTarget()
{
	AActor* PreviousTarget = PerceivedTarget.Get();
	if (PreviousTarget)
	{
		PreviousTarget->OnEndPlay.RemoveDynamic(this, &ThisClass::HandleTargetEndPlay);
	}

	if (UAbilitySystemComponent* ASC = PerceivedTargetASC.Get())
	{
		ASC->RegisterGameplayTagEvent(TerCombatGameplayTags::State_Dead, EGameplayTagEventType::NewOrRemoved).Remove(TargetDeathHandle);
	}

	TargetDeathHandle.Reset();
	PerceivedTargetASC.Reset();
	PerceivedTarget.Reset();

	if (PreviousTarget && UGameplayMessageSubsystem::HasInstance(this))
	{
		const FTerEnemyPlayerLostMessage Message = {this, PreviousTarget};
		UGameplayMessageSubsystem::Get(this).BroadcastMessage(TerCombatGameplayTags::Event_PlayerLost, Message);
	}
}

void ATerDroneCarrierSphere::HandleTargetDeathTag(FGameplayTag Tag, const int32 NewCount)
{
	if (NewCount > 0) ReturnToIdle();
}

void ATerDroneCarrierSphere::HandleTargetEndPlay(AActor* Actor, EEndPlayReason::Type EndPlayReason)
{
	if (!PerceivedTarget.IsValid() || PerceivedTarget.Get() == Actor) ReturnToIdle();
}

void ATerDroneCarrierSphere::ReturnToIdle()
{
	ClearPerceivedTarget();
	bAlerting = false;
	bInCombat = false;
	AlertElapsed = 0.0f;
	CombatVelocity = FVector::ZeroVector;
	if (PowerState != ETerDroneCarrierPowerState::Active || CombatComponent->IsDead()) return;
	SetHologram(HologramIdleColor, 1.0f);
	DroneSquad->RecallSquad();
	SetActorTickEnabled(bHoverEnabled);
	if (PerceptionRadius > 0.0f)
	{
		GetWorldTimerManager().SetTimer(PerceptionTimer, this, &ThisClass::CheckPerception, 0.25f, true);
	}
}

void ATerDroneCarrierSphere::UpdateCombatMove(const float DeltaSeconds)
{
	const AActor* Target = PerceivedTarget.Get();
	FVector DesiredVelocity = FVector::ZeroVector;
	if (IsValid(Target))
	{
		// 수평면에서 대상 주변 유지 거리 원 위의 가장 가까운 점으로 향한다. 높이는 지금 부유 고도를 유지한다.
		FVector Away = GetActorLocation() - Target->GetActorLocation();
		Away.Z = 0.0;
		const double Distance = Away.Size();
		const double Error = Distance - CombatKeepDistance;
		if (FMath::Abs(Error) > CombatDistanceTolerance && Distance > UE_KINDA_SMALL_NUMBER)
		{
			// 목표 근처에서는 감속해서 무겁게 멈춘다.
			const double Speed = CombatMoveSpeed * FMath::Clamp(FMath::Abs(Error) / 200.0, 0.2, 1.0);
			DesiredVelocity = Away / Distance * (Error > 0.0 ? -Speed : Speed);
		}
	}

	CombatVelocity = FMath::VInterpTo(CombatVelocity, DesiredVelocity, DeltaSeconds, CombatMoveResponsiveness);
	if (CombatVelocity.IsNearlyZero(1.0))
	{
		return;
	}
	AddActorWorldOffset(CombatVelocity * DeltaSeconds);
	// 바닥 배기 연출은 지면 높이를 따라간다.
	UpdateGroundPlacement(false);
}

void ATerDroneCarrierSphere::UpdateAlert(const float DeltaSeconds)
{
	AlertElapsed += DeltaSeconds;
	const float Alpha = HologramAlertDuration > 0.0f ? FMath::Clamp(AlertElapsed / HologramAlertDuration, 0.0f, 1.0f) : 1.0f;
	if (Alpha >= 1.0f)
	{
		bAlerting = false;
		bInCombat = true;
		SetHologram(HologramCombatColor, 1.0f);
		UGameplayStatics::PlaySoundAtLocation(this, AlertSound, HoverPivot->GetComponentLocation());
		// 전투 중에는 거리 유지 이동을 위해 항상 틱한다.
		SetActorTickEnabled(true);
		DroneSquad->StartSquad(PerceivedTarget.Get());
		OnDroneCarrierCombatStarted(PerceivedTarget.Get());
		return;
	}

	// 간격마다 페이드 아웃과 페이드 인을 번갈아 하며(한 주기 = 간격 * 2) 색은 전체 시간에 걸쳐 붉어진다.
	const float Pulse = HologramPulseInterval > 0.0f
		? 0.5f + 0.5f * FMath::Cos(UE_PI * AlertElapsed / HologramPulseInterval) : 1.0f;
	SetHologram(FMath::Lerp(HologramIdleColor, HologramCombatColor, Alpha), FMath::Lerp(HologramPulseMinOpacity, 1.0f, Pulse));
}

void ATerDroneCarrierSphere::SetOutputsPowered(const bool bPowered)
{
	bOutputsPowered = bPowered;
	SetStatusPower(bPowered ? 1.0f : 0.0f);

	for (UActorComponent* Component : GetComponents())
	{
		if (!Component) continue;

		if (UTextRenderComponent* Text = Cast<UTextRenderComponent>(Component))
		{
			Text->SetHiddenInGame(!bPowered);
			if (!bPowered) FlickerTexts.AddUnique(Text);
			continue;
		}
		if (Component->GetFName() == FluidShellMeshName)
		{
			if (USceneComponent* Shell = Cast<USceneComponent>(Component)) Shell->SetHiddenInGame(!bPowered);
			continue;
		}

		const UChildActorComponent* ChildComponent = Cast<UChildActorComponent>(Component);
		AActor* Child = ChildComponent ? ChildComponent->GetChildActor() : nullptr;
		if (!Child) continue;

		if (!bPowered && Child->IsActorTickEnabled())
		{
			Child->SetActorTickEnabled(false);
			DormantTickActors.AddUnique(Child);
		}
		for (UActorComponent* ChildPart : Child->GetComponents())
		{
			if (!ChildPart) continue;
			if (UNiagaraComponent* Niagara = Cast<UNiagaraComponent>(ChildPart))
			{
				Niagara->SetPaused(!bPowered);
				Niagara->SetHiddenInGame(!bPowered);
			}
			else if (ULightComponent* Light = Cast<ULightComponent>(ChildPart))
			{
				Light->SetVisibility(bPowered);
				if (!bPowered) FlickerLights.AddUnique(Light);
			}
			if (!bPowered && ChildPart->IsComponentTickEnabled())
			{
				ChildPart->SetComponentTickEnabled(false);
				DormantTickComponents.AddUnique(ChildPart);
			}
		}
	}

	if (bPowered)
	{
		for (const TWeakObjectPtr<AActor>& Actor : DormantTickActors)
		{
			if (Actor.IsValid()) Actor->SetActorTickEnabled(true);
		}
		for (const TWeakObjectPtr<UActorComponent>& Part : DormantTickComponents)
		{
			if (Part.IsValid()) Part->SetComponentTickEnabled(true);
		}
		DormantTickActors.Reset();
		DormantTickComponents.Reset();
	}
}

void ATerDroneCarrierSphere::SetFlickerLightsOn(const bool bOn)
{
	SetStatusPower(bOn ? 1.0f : 0.0f);
	for (const TWeakObjectPtr<ULightComponent>& Light : FlickerLights)
	{
		if (Light.IsValid()) Light->SetVisibility(bOn);
	}
	for (const TWeakObjectPtr<UTextRenderComponent>& Text : FlickerTexts)
	{
		if (Text.IsValid()) Text->SetHiddenInGame(!bOn);
	}
}

namespace TerDroneCarrierPrivate
{
	/** Config가 Base와 다르게 둔 BP 변수만 Dest로 복사한다. 템플릿 소유 서브오브젝트와 컴포넌트/액터 참조는 건너뛴다. */
	void CopyOverriddenBlueprintProperties(UObject* Dest, const UObject* Config, const UObject* Base)
	{
		for (TFieldIterator<FProperty> It(Dest->GetClass()); It; ++It)
		{
			FProperty* Property = *It;
			const UClass* OwnerClass = Property->GetOwnerClass();
			if (!Cast<UBlueprintGeneratedClass>(OwnerClass)) continue;
			if (!Config->GetClass()->IsChildOf(OwnerClass) || !Base->GetClass()->IsChildOf(OwnerClass)) continue;
			if (Property->HasAnyPropertyFlags(CPF_Transient | CPF_DuplicateTransient)) continue;
			if (CastField<FMulticastDelegateProperty>(Property) || CastField<FDelegateProperty>(Property)) continue;

			const void* ConfigValue = Property->ContainerPtrToValuePtr<void>(Config);
			if (Property->Identical(ConfigValue, Property->ContainerPtrToValuePtr<void>(Base))) continue;
			if (const FObjectPropertyBase* ObjectProperty = CastField<FObjectPropertyBase>(Property))
			{
				const UObject* Value = ObjectProperty->GetObjectPropertyValue(ConfigValue);
				if (Value && (Value->IsIn(Config) || Value->IsA<UActorComponent>() || Value->IsA<AActor>())) continue;
			}
			Property->CopyCompleteValue(Property->ContainerPtrToValuePtr<void>(Dest), ConfigValue);
		}
	}
}

void ATerDroneCarrierSphere::ApplyFluidChildConfigs()
{
	using namespace TerDroneCarrierPrivate;
	TInlineComponentArray<UChildActorComponent*> ChildComponents(this);
	for (UChildActorComponent* ChildComponent : ChildComponents)
	{
		const TSubclassOf<AActor>* ConfigClass = FluidChildConfigs.Find(ChildComponent->GetFName());
		AActor* Child = ChildComponent->GetChildActor();
		if (!ConfigClass || !*ConfigClass || !Child || !(*ConfigClass)->IsChildOf(Child->GetClass())) continue;

		CopyOverriddenBlueprintProperties(Child, (*ConfigClass)->GetDefaultObject(), Child->GetClass()->GetDefaultObject());
		for (UActorComponent* Component : Child->GetComponents())
		{
			if (!Component) continue;
			const UActorComponent* Config = AActor::GetActorClassDefaultComponentByName(*ConfigClass, UActorComponent::StaticClass(), Component->GetFName());
			const UActorComponent* Base = AActor::GetActorClassDefaultComponentByName(Child->GetClass(), UActorComponent::StaticClass(), Component->GetFName());
			if (!Config || !Base) continue;

			CopyOverriddenBlueprintProperties(Component, Config, Base);
			if (Config->PrimaryComponentTick.TickInterval != Base->PrimaryComponentTick.TickInterval)
			{
				Component->SetComponentTickInterval(Config->PrimaryComponentTick.TickInterval);
			}
			USceneComponent* Scene = Cast<USceneComponent>(Component);
			const USceneComponent* ConfigScene = Cast<USceneComponent>(Config);
			const USceneComponent* BaseScene = Cast<USceneComponent>(Base);
			if (Scene && ConfigScene && BaseScene)
			{
				if (ConfigScene->IsUsingAbsoluteScale() != BaseScene->IsUsingAbsoluteScale()) Scene->SetUsingAbsoluteScale(ConfigScene->IsUsingAbsoluteScale());
				if (Scene != Child->GetRootComponent() && !ConfigScene->GetRelativeTransform().Equals(BaseScene->GetRelativeTransform()))
				{
					Scene->SetRelativeTransform(ConfigScene->GetRelativeTransform());
				}
			}
			UBoxComponent* Box = Cast<UBoxComponent>(Component);
			const UBoxComponent* ConfigBox = Cast<UBoxComponent>(Config);
			if (Box && ConfigBox && !ConfigBox->GetUnscaledBoxExtent().Equals(Cast<UBoxComponent>(Base)->GetUnscaledBoxExtent()))
			{
				Box->SetBoxExtent(ConfigBox->GetUnscaledBoxExtent());
			}
		}
	}
}

void ATerDroneCarrierSphere::PostInitializeComponents()
{
	Super::PostInitializeComponents();
	// 레벨 로드 시 자식 액터가 부모보다 먼저 BeginPlay 할 수 있으므로, 모든 BeginPlay 이전 단계에서 설정을 넣는다.
	if (GetWorld() && GetWorld()->IsGameWorld())
	{
		ApplyFluidChildConfigs();
	}
}

void ATerDroneCarrierSphere::BeginPlay()
{
	Super::BeginPlay();
	HitSoundDelegateHandle = DamageReceiverComponent->OnCombatResolved.AddWeakLambda(this,
		[this](const FTerGameplayEffectContext& Context, const FTerCombatHitData& HitData, const FTerDamageResolution& Resolution)
		{
			TerEnemyHitSound::PlayResolved(this, Context, HitData, Resolution);
		});

	TInlineComponentArray<UMeshComponent*> Meshes(this);
	for (UMeshComponent* Mesh : Meshes)
	{
		Mesh->SetCollisionResponseToChannel(ECC_Camera, ECR_Ignore);
	}

	if (const FTerEnemyStatusTableRow* Balance = BalanceRow.IsNull() ?
		nullptr : BalanceRow.GetRow<FTerEnemyStatusTableRow>(TEXT("EnemyStatus")))
	{
		InitialHealth = Balance->MaxHealth;
		InitialPoise = Balance->MaxPoise;
	}

	CombatComponent->SetFinishReactionWithoutMontage(true);
	CombatComponent->OnReactionRequested.AddUniqueDynamic(this, &ThisClass::HandleCombatReaction);
	InitAbilitySystemComponent();

	UpdateGroundPlacement(true);
	// 자식 NinjaLive 액터의 출력 머티리얼은 그 액터의 BeginPlay 이후 생성되므로 생길 때까지 재시도한다.
	GetWorldTimerManager().SetTimer(FluidShellBindTimer, this, &ThisClass::TryBindFluidShell, 0.1f, true, 0.0f);

	InitStatusMaterials();
	// 사망 조각은 자기 메시의 Hull 머티리얼로 LED MID를 만든다. 본체 LED와 같은 상태(전원·상태색)를 받도록
	// 첫 상태 갱신(InitHologram, 전원 켜기·끄기) 전에 만들어 상태 MID 목록에 넣는다.
	// 컴포넌트의 다음 틱 준비는 이미 만들어졌으면 그냥 끝난다.
	DeathComponent->PrepareArmorPieces();
	StatusMIDs.Append(DeathComponent->GetPieceHullMaterials());
	InitHologram();
	HurtboxCollision = Hurtbox->GetCollisionEnabled();
	if (!bStartDormant)
	{
		if (FlightHeightAboveGround >= 0.0f)
		{
			HoverPivot->SetRelativeLocation(FlightBaseOffset);
		}

		FinishPowerUp();
		return;
	}

	PowerState = ETerDroneCarrierPowerState::Dormant;
	if (ScannableComponent) ScannableComponent->SetScannableInfo(DisplayName, DormantScanDescription);
	ApplyDormantBounds(true);
	PowerUpOptionId = FName(*FString::Printf(TEXT("%s:PowerUp"), *GetPathName()));
	HoverPivot->SetRelativeLocationAndRotation(DormantPivotOffset, DormantPivotRotation);
	Hurtbox->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	SetActorTickEnabled(false);
	SetOutputsPowered(false);
	// 자식 NinjaLive가 이 BeginPlay 이후에 시작하며 출력을 다시 켤 수 있어 다음 틱에 한 번 더 끈다.
	GetWorldTimerManager().SetTimerForNextTick(FTimerDelegate::CreateWeakLambda(this, [this]()
	{
		if (PowerState == ETerDroneCarrierPowerState::Dormant) SetOutputsPowered(false);
	}));
}

void ATerDroneCarrierSphere::OnConstruction(const FTransform& Transform)
{
	Super::OnConstruction(Transform);
	UpdateGroundPlacement(true);
	// 배치 시 시작 상태의 자세를 미리 보여준다.
	HoverPivot->SetRelativeLocationAndRotation(
		bStartDormant ? DormantPivotOffset : FlightBaseOffset,
		bStartDormant ? DormantPivotRotation : FRotator::ZeroRotator);
}

void ATerDroneCarrierSphere::UpdateGroundPlacement(const bool bUseAsFlightReference)
{
	if (bUseAsFlightReference)
	{
		FlightBaseOffset = FVector::ZeroVector;
	}

	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}

	FCollisionQueryParams Params(SCENE_QUERY_STAT(DroneCarrierGroundAnchor), false, this);
	TArray<AActor*> AttachedActors;
	GetAttachedActors(AttachedActors, true, true);
	Params.AddIgnoredActors(AttachedActors);

	const bool bSetFlightHeight = bUseAsFlightReference && FlightHeightAboveGround >= 0.0f;
	const FVector Placement = GetActorLocation();
	// 원점이 바닥 표면과 맞닿은 배치도 감지할 수 있도록 표면 위에서 시작한다.
	const FVector Start = Placement + FVector::UpVector * (bSetFlightHeight ? 1.0 : 0.0);
	const FVector End = Placement - FVector::UpVector * GroundTraceDistance;
	FHitResult Hit;
	if (!World->LineTraceSingleByChannel(Hit, Start, End, ECC_Visibility, Params))
	{
		return;
	}

	GroundAnchor->SetWorldLocation(Hit.ImpactPoint + FVector::UpVector * GroundAnchorHeight);
	if (bSetFlightHeight)
	{
		const double HeightOffset = Hit.ImpactPoint.Z + FlightHeightAboveGround - Placement.Z;
		FlightBaseOffset = SceneRoot->GetComponentTransform().InverseTransformVector(FVector::UpVector * HeightOffset);
	}
}

void ATerDroneCarrierSphere::TryBindFluidShell()
{
	UChildActorComponent* Source = nullptr;
	UMeshComponent* Shell = nullptr;
	for (UActorComponent* Component : GetComponents())
	{
		if (!Component) continue;
		if (Component->GetFName() == FluidShellSourceName) Source = Cast<UChildActorComponent>(Component);
		else if (Component->GetFName() == FluidShellMeshName) Shell = Cast<UMeshComponent>(Component);
	}

	UMaterialInterface* Material = nullptr;
	if (const AActor* FluidActor = Source ? Source->GetChildActor() : nullptr)
	{
		for (UActorComponent* Component : FluidActor->GetComponents())
		{
			// NinjaLive는 BP 플러그인이라 MI_Output을 리플렉션으로 읽는다.
			const FObjectProperty* Property = Component ? FindFProperty<FObjectProperty>(Component->GetClass(), TEXT("MI_Output")) : nullptr;
			if (!Property) continue;
			Material = Cast<UMaterialInterface>(Property->GetObjectPropertyValue_InContainer(Component));
			break;
		}
	}

	constexpr int32 MaxAttempts = 50;
	if (Shell && Material)
	{
		Shell->SetMaterial(0, Material);
		if (UMaterialInstanceDynamic* MID = Cast<UMaterialInstanceDynamic>(Material))
		{
			ShellMID = MID;
			ShellBaseAlpha = MID->K2_GetScalarParameterValue(TEXT("AlphaMult"));
			// 기동 전이면 상승이 시작될 때까지 투명하게 둔다.
			if (PowerState != ETerDroneCarrierPowerState::Active) SetShellFade(0.0f);
		}
	}
	else if (++FluidShellBindAttempts < MaxAttempts)
	{
		return;
	}
	else
	{
		UE_LOG(LogTer, Warning, TEXT("%s: fluid shell material not bound (source '%s', mesh '%s')."),
			*GetName(), *FluidShellSourceName.ToString(), *FluidShellMeshName.ToString());
	}
	GetWorldTimerManager().ClearTimer(FluidShellBindTimer);
}

void ATerDroneCarrierSphere::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	ClearPerceivedTarget();
	GetWorldTimerManager().ClearTimer(FluidShellBindTimer);
	GetWorldTimerManager().ClearTimer(PerceptionTimer);
	if (UAudioComponent* Voice = HoverVoice.Get()) Voice->Stop();
	HoverVoice.Reset();
	DamageReceiverComponent->OnCombatResolved.Remove(HitSoundDelegateHandle);
	HitSoundDelegateHandle.Reset();
	DamageReceiverComponent->UninitializeFromAbilitySystem();
	CombatComponent->OnReactionRequested.RemoveDynamic(this, &ThisClass::HandleCombatReaction);
	CombatComponent->UninitializeFromAbilitySystem();
	PoiseComponent->UninitializeFromAbilitySystem();
	AbilitySystemComponent->CancelAllAbilities();
	Super::EndPlay(EndPlayReason);
}

void ATerDroneCarrierSphere::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);

	if (PowerState == ETerDroneCarrierPowerState::PoweringUp)
	{
		UpdatePowerUp(DeltaSeconds);
		return;
	}

	if ((bAlerting || bInCombat) && !PerceivedTarget.IsValid()) ReturnToIdle();

	if (bAlerting)
	{
		UpdateAlert(DeltaSeconds);
	}
	if (bInCombat && !AbilitySystemComponent->HasMatchingGameplayTag(TerCombatGameplayTags::State_Appearing))
	{
		UpdateCombatMove(DeltaSeconds);
	}
	if (bHoverEnabled)
	{
		HoverTime += DeltaSeconds;
		UpdateHover();
	}
}

void ATerDroneCarrierSphere::UpdateHover()
{
	FVector Location;
	FRotator Rotation;
	GetHoverPose(Location, Rotation);
	HoverPivot->SetRelativeLocationAndRotation(Location, Rotation);
}

void ATerDroneCarrierSphere::GetHoverPose(FVector& OutLocation, FRotator& OutRotation) const
{
	OutLocation = FlightBaseOffset;
	if (!bHoverEnabled)
	{
		OutRotation = FRotator::ZeroRotator;
		return;
	}

	// MovingBall1: 위치 = 시작점 + (sin(t*Fx)*Rx, cos(t*Fy)*Ry, sin(t*Fz)*Rz) * Amplitude, t = 경과시간 * Speed
	const float PathTime = HoverTime * HoverSpeed;
	const FVector Offset(
		FMath::Sin(PathTime * HoverFrequency.X) * HoverRange.X,
		FMath::Cos(PathTime * HoverFrequency.Y) * HoverRange.Y,
		FMath::Sin(PathTime * HoverFrequency.Z) * HoverRange.Z);

	// 흔들림은 위치 궤적과 별도 배율을 쓴다(원본은 배율 1).
	const float Sway = FMath::Sin(HoverTime * HoverSwaySpeed);
	OutLocation += Offset * HoverAmplitude;
	OutRotation = FRotator(Sway * HoverSwayPitch, Sway * HoverSwayYaw, 0.0f);
}

void ATerDroneCarrierSphere::DebugKill()
{
#if !UE_BUILD_SHIPPING
	FTerCombatHitDispatchParams Params;
	Params.SourceAbilitySystem = AbilitySystemComponent;
	Params.Target = this;
	Params.SourceObject = this;
	Params.HitId = TEXT("DebugKill");
	Params.FixedDamage = 1.0e7f;
	Params.AttackDirection = -GetActorForwardVector();
	FTerCombatHitDispatcher::Dispatch(Params);
#endif
}

void ATerDroneCarrierSphere::HandleCombatReaction(FTerCombatReactionResult Result, FVector AttackDirection)
{
	if (Result.Reaction != ETerCombatReaction::Death)
	{
		return;
	}

	PendingDrop.DeathTransform = GetActorTransform();
	ClearPerceivedTarget();
	GetWorldTimerManager().ClearTimer(PerceptionTimer);
	bAlerting = false;
	SetActorTickEnabled(false);
	if (UAudioComponent* Voice = HoverVoice.Get()) Voice->FadeOut(0.5f, 0.0f);
	HoverVoice.Reset();
	DroneSquad->StopSquad();
	Hurtbox->SetCollisionEnabled(ECollisionEnabled::NoCollision);

	if (ScannableComponent)
	{
		ScannableComponent->DestroyComponent();
		ScannableComponent = nullptr;
	}

	if (UGameplayMessageSubsystem::HasInstance(this))
	{
		const FTerEnemyDeathMessage Message = {this, KillNuxReward};
		UGameplayMessageSubsystem::Get(this).BroadcastMessage(TerCombatGameplayTags::Event_EnemyDeath, Message);
	}

	OnDroneCarrierDied(AttackDirection);
	if (!IsValid(this) || IsActorBeingDestroyed())
	{
		return;
	}

	// 조각 메시가 준비돼 있으면 사망 연출이 끝난 뒤 스스로 정리한다.
	if (!DeathComponent->BeginDeath(AttackDirection) && DeathLifeSpan > 0.0f)
	{
		SetLifeSpan(DeathLifeSpan);
	}
}

void ATerDroneCarrierSphere::SetPendingDrop(const FTerPendingDrop& Drop)
{
	if (!bDeathDropConsumed)
	{
		PendingDrop = Drop;
	}
}

FTerPendingDrop ATerDroneCarrierSphere::ConsumePendingDrop()
{
	if (bDeathDropConsumed)
	{
		return {};
	}

	bDeathDropConsumed = true;
	return MoveTemp(PendingDrop);
}

void ATerDroneCarrierSphere::SetDeathDropFallbackLocation(const FVector& Location)
{
	PendingDrop.DeathTransform.SetLocation(Location);
}

void ATerDroneCarrierSphere::InitAbilitySystemComponent()
{
	AbilitySystemComponent->InitAbilityActorInfo(this, this);
	if (TargetRankTag.IsValid())
	{
		AbilitySystemComponent->SetLooseGameplayTagCount(TargetRankTag, 1);
	}
	PoiseComponent->InitializeWithAbilitySystem(AbilitySystemComponent);
	CombatComponent->InitializeWithAbilitySystem(AbilitySystemComponent);
	DamageReceiverComponent->InitializeWithAbilitySystem(AbilitySystemComponent);

	AbilitySystemComponent->SetNumericAttributeBase(UTerEnemyAttributeSet::GetMaxHealthAttribute(), FMath::Max(1.0f, InitialHealth));
	AbilitySystemComponent->SetNumericAttributeBase(UTerEnemyAttributeSet::GetHealthAttribute(), AttributeSet->GetMaxHealth());
	AbilitySystemComponent->SetNumericAttributeBase(UTerEnemyAttributeSet::GetMaxPoiseAttribute(), FMath::Max(1.0f, InitialPoise));
	AbilitySystemComponent->SetNumericAttributeBase(UTerEnemyAttributeSet::GetPoiseAttribute(), AttributeSet->GetMaxPoise());
}
