#include "Boss/TerBossBaseCharacter.h"

#include "AbilitySystem/TerAbilitySystemComponent.h"
#include "Suget/Scan/TerScannableComponent.h"
#include "VFX/Hit/TerHitVFXComponent.h"
#include "AbilitySystem/TerAbilitySet.h"
#include "Boss/TerBossArmorComponent.h"
#include "Boss/TerBossAttributeSet.h"
#include "Boss/TerBossAIController.h"
#include "Boss/TerBossGameplayTags.h"
#include "Boss/TerBossGunComponent.h"
#include "Boss/TerBossPatternData.h"
#include "Boss/TerBossPatternSelectorComponent.h"
#include "Boss/Data/TerBossBalanceData.h"
#include "Combat/Component/TerCombatComponent.h"
#include "Combat/Component/TerMonsterDamageReceiverComponent.h"
#include "Combat/Component/TerPoiseComponent.h"
#include "Combat/TerCombatGameplayTags.h"
#include "Combat/Message/TerEnemyDeathMessage.h"
#include "GameFramework/GameplayMessageSubsystem.h"
#include "Character/Movement/TerGroundingCharacterMovementComponent.h"
#include "Physics/TerPhysics.h"
#include "UI/Viewmodel/TerTargetInfoViewModel.h"
#include "UI/TargetInfo/TerTargetInfoMessages.h"
#include "UI/TargetInfo/TerTargetInfoTags.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "MotionWarpingComponent.h"
#include "AI/Combat/TerAIAttackTraceComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/MeshComponent.h"
#include "Animation/AnimInstance.h"
#include "Animation/AnimMontage.h"
#include "TimerManager.h"
#include "Sound/TerSoundCatalogComponent.h"
#include "AI/Combat/TerAIHurtboxComponent.h"
#include "Combat/GAS/TerGameplayEffectContext.h"
#include "VFX/TerDamageVFXComponent.h"
#include "Combat/Data/TerHitEffectProfile.h"
#include "Player/Event/TerPlayerEventLibrary.h"
#include "Player/Event/TerPlayerEventTags.h"
#include "Abilities/GameplayAbilityTargetTypes.h"

ABossBaseCharacter::ABossBaseCharacter(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer.SetDefaultSubobjectClass<UTerGroundingCharacterMovementComponent>(
		ACharacter::CharacterMovementComponentName))
{
	PrimaryActorTick.bCanEverTick = false;
	TargetRankTag = TerCombatGameplayTags::Character_Type_Enemy_Boss;
	AbilitySystemComponent = CreateDefaultSubobject<UTerAbilitySystemComponent>(TEXT("AbilitySystemComponent"));
	Attributes = CreateDefaultSubobject<UBossAttributeSet>(TEXT("Attributes"));
	PatternSelector = CreateDefaultSubobject<UBossPatternSelectorComponent>(TEXT("PatternSelector"));
	MotionWarping = CreateDefaultSubobject<UMotionWarpingComponent>(TEXT("MotionWarping"));
	AttackTrace = CreateDefaultSubobject<UAIAttackTraceComponent>(TEXT("AIAttackTrace"));
	AttackTrace->bUseNotifyDebug = false;
	Armor = CreateDefaultSubobject<UBossArmorComponent>(TEXT("Armor"));
	DamageReceiverComponent = CreateDefaultSubobject<UTerMonsterDamageReceiverComponent>(TEXT("DamageReceiverComponent"));
	AttackHitVFX = CreateDefaultSubobject<UTerHitVFXComponent>(TEXT("AttackHitVFX"));
	PoiseComponent = CreateDefaultSubobject<UTerPoiseComponent>(TEXT("PoiseComponent"));
	CombatComponent = CreateDefaultSubobject<UTerCombatComponent>(TEXT("CombatComponent"));
	ScannableComponent = CreateDefaultSubobject<UTerScannableComponent>(TEXT("ScannableComponent"));
	ScannableComponent->SetMaxScanDistance(5000.0f);
	ScannableComponent->SetMarkerColor(FLinearColor(1.0f, 0.08f, 0.05f));
	ScannableComponent->SetOutlineColor(ScannableComponent->GetMarkerColor());
	SoundCatalogComponent = CreateDefaultSubobject<UTerSoundCatalogComponent>(TEXT("SoundCatalogComponent"));
	DamageVFX = CreateDefaultSubobject<UTerDamageVFXComponent>(TEXT("DamageVFX"));
	// 리액션 Montage가 없으면 Stagger Ability가 FinishStagger로 리액션을 끝낸다.
	CombatComponent->SetFinishReactionWithoutMontage(false);
	// 이동은 캡슐, 피격은 파생 AI에 배치한 단순 Hurtbox만 사용한다.
	GetCapsuleComponent()->SetCollisionProfileName(TEXT("Enemy"));
	GetCapsuleComponent()->SetCollisionObjectType(TerObjectType::Enemy);
	GetCapsuleComponent()->SetCollisionResponseToChannel(TerTraceChannel::Combat, ECR_Ignore);
	GetCapsuleComponent()->SetCollisionResponseToChannel(ECC_Visibility, ECR_Ignore);
	GetCapsuleComponent()->SetCollisionResponseToChannel(ECC_Camera, ECR_Ignore);
	GetMesh()->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	AIControllerClass = ABossAIController::StaticClass();
	AutoPossessAI = EAutoPossessAI::PlacedInWorldOrSpawned;
	bUseControllerRotationYaw = false;
	GetCharacterMovement()->bOrientRotationToMovement = true;
}

UAbilitySystemComponent* ABossBaseCharacter::GetAbilitySystemComponent() const
{
	return AbilitySystemComponent;
}

bool ABossBaseCharacter::ReceiveCombatHit(const FTerCombatHitRequest& Request)
{
	const float HealthBefore = Attributes->GetHealth();
	const FTerGameplayEffectContext* Context = GetCombatHitContext(Request);
	const FHitResult* Hit = Context ? Context->GetHitResult() : nullptr;
	const float WeakPointMultiplier = GetWeakPointMultiplierFor(Hit);
	bool bResolved = DamageReceiverComponent && DamageReceiverComponent->ReceiveCombatHit(Request);
	if (Request.bArmorOnly)
	{
		// 장갑 전용 후속 접촉도 늦게 닿은 약점에서 체력을 깎을 수 있다.
		ApplyLateWeakPointDamage(Request, WeakPointMultiplier);
		bResolved |= Attributes->GetHealth() < HealthBefore;
	}
	else if (bResolved && Request.SwingTargetState.IsValid())
	{
		LateWeakPointSwings.RemoveAll([](const FLateWeakPointSwing& Entry) { return !Entry.Swing.IsValid(); });
		FLateWeakPointSwing& Entry = LateWeakPointSwings.AddDefaulted_GetRef();
		Entry.Swing = Request.SwingTargetState;
		Entry.HealthDamage = FMath::Max(0.0f, HealthBefore - Attributes->GetHealth());
		Entry.bWeakPointHit = WeakPointMultiplier > 1.0f;
	}
	if (bResolved && (!Request.bArmorOnly || Attributes->GetHealth() < HealthBefore))
	{
		DamageVFX->ProcessHealthDamage(HealthBefore, Attributes->GetHealth(), Attributes->GetMaxHealth(), Hit);
	}
	return bResolved;
}

float ABossBaseCharacter::GetWeakPointMultiplierFor(const FHitResult* Hit) const
{
	const UPrimitiveComponent* HitComponent = Hit ? Hit->GetComponent() : nullptr;
	const UBossGunComponent* Gun = HitComponent && HitComponent->GetOwner() == this
		? FindComponentByClass<UBossGunComponent>() : nullptr;
	return Gun && HitComponent->GetFName() == Gun->WeakPointHurtBox ? Gun->GetWeakPointMultiplier() : 1.0f;
}

void ABossBaseCharacter::ApplyLateWeakPointDamage(const FTerCombatHitRequest& Request, const float WeakPointMultiplier)
{
	const FTerCombatSwingTargetState* Swing = Request.SwingTargetState.Get();
	FLateWeakPointSwing* Entry = Swing ? LateWeakPointSwings.FindByPredicate(
		[Swing](const FLateWeakPointSwing& E) { return E.Swing.Pin().Get() == Swing; }) : nullptr;
	if (!Entry || Entry->bWeakPointHit || WeakPointMultiplier <= 1.0f || !Swing->bHasArmorDamage || !HasAuthority()
		|| AbilitySystemComponent->HasMatchingGameplayTag(TerCombatGameplayTags::State_DodgeInvulnerable))
	{
		return;
	}
	Entry->bWeakPointHit = true;
	// ArmorDamage는 먼저 맞은 부위의 (가드 반영) 피해다. 약점에 맞았을 때의 체력 피해에서 이미 준 만큼을 뺀다.
	const float Base = FMath::IsFinite(Swing->ArmorDamage) ? FMath::Max(0.0f, Swing->ArmorDamage) : 0.0f;
	const float Bonus = Base * WeakPointMultiplier - Entry->HealthDamage;
	if (Bonus <= 0.0f)
	{
		return;
	}
	const float HealthBefore = Attributes->GetHealth();
	AbilitySystemComponent->ApplyModToAttribute(UTerCharacterAttributeSet::GetHealthAttribute(), EGameplayModOp::Additive, -Bonus);
	const float Dealt = FMath::Max(0.0f, HealthBefore - Attributes->GetHealth());
	Entry->HealthDamage += Dealt;
	const FTerGameplayEffectContext* Context = GetCombatHitContext(Request);
	const FTerCombatHitData* HitData = Context ? Context->GetCombatHitData() : nullptr;
	const FHitResult* Hit = Context ? Context->GetHitResult() : nullptr;
	if (Dealt <= 0.0f || !HitData || !Hit)
	{
		return;
	}

	// 정상 피격과 같은 마무리(공용 리시버의 PlayHitVFX/NotifyCombatResolved와 같은 순서, 공개 API만 사용).
	UAbilitySystemComponent* SourceASC = Context->GetOriginalInstigatorAbilitySystemComponent();
	AActor* Source = SourceASC && SourceASC->GetAvatarActor() ? SourceASC->GetAvatarActor() : Context->GetOriginalInstigator();
	FTerDamageResolution Resolution;
	Resolution.HealthDamage = Dealt;
	Resolution.bKilled = Attributes->GetHealth() <= 0.0f;

	// 포탑 피격 스파크.
	const UTerHitEffectProfile* Profile = DamageReceiverComponent ? DamageReceiverComponent->HitVFXProfile.Get() : nullptr;
	const FGameplayTag EffectTag = Request.HitVFX.EffectTag.IsValid() ? Request.HitVFX.EffectTag : TerCombatGameplayTags::VFX_Hit_Default.GetTag();
	if (const FTerHitVFXSettings* Effect = Profile ? Profile->FindEffect(EffectTag) : nullptr)
	{
		const FVector Direction = HitData->GetAttackDirection().GetSafeNormal(UE_SMALL_NUMBER, -Hit->ImpactNormal);
		UTerHitVFXComponent::PlayEffect(*Effect, Source, *Hit, FTransform(Direction.Rotation(), Hit->ImpactPoint));
	}
	if (!Resolution.bKilled)
	{
		return;
	}

	// 처치: 보스 사망 반응(→ Die), 공격자 킬 연출, 플레이어 Kill 이벤트.
	DamageReceiverComponent->OnCombatResolved.Broadcast(*Context, *HitData, Resolution);
	if (CombatComponent)
	{
		CombatComponent->HandleDamageResolved(*Context, *HitData, Resolution);
	}
	FGameplayEventData Event;
	Event.Instigator = Source;
	Event.Target = this;
	Event.ContextHandle = FGameplayEffectContextHandle(Context->Duplicate());
	Event.TargetData.Add(new FGameplayAbilityTargetData_SingleTargetHit(*Hit));
	if (SourceASC)
	{
		SourceASC->GetOwnedGameplayTags(Event.InstigatorTags);
	}
	AbilitySystemComponent->GetOwnedGameplayTags(Event.TargetTags);
	Event.EventMagnitude = Dealt;
	Event.OptionalObject = Context->GetSourceObject();
	UTerPlayerEventLibrary::SendPlayerGameplayEvent(SourceASC ? SourceASC->GetOwnerActor() : nullptr, TerPlayerEventTags::Kill, Event);
	if (IsValid(Source) && !Source->IsActorBeingDestroyed())
	{
		if (UTerCombatComponent* SourceCombat = Source->FindComponentByClass<UTerCombatComponent>())
		{
			SourceCombat->HandleAttackResolved(*Context, *HitData, Resolution);
		}
	}
}

const FTerGameplayEffectContext* ABossBaseCharacter::GetCombatHitContext(const FTerCombatHitRequest& Request)
{
	const FGameplayEffectSpecHandle& HitSpec = Request.DamageSpec.IsValid() ? Request.DamageSpec
		: Request.PoiseDamageSpec;
	return Request.bArmorOnly
		? FTerGameplayEffectContext::Extract(Request.ArmorHitContext)
		: (HitSpec.IsValid() ? FTerGameplayEffectContext::Extract(HitSpec.Data->GetContext()) : nullptr);
}

UAIHurtboxComponent* ABossBaseCharacter::AddHurtbox(FName Name, EAIHitRegion Region, FName Socket,
	const FVector& Extent, const FVector& Offset)
{
	UAIHurtboxComponent* Box = CreateDefaultSubobject<UAIHurtboxComponent>(Name);
	Box->Region = Region;
	Box->SetupAttachment(GetMesh(), Socket);
	Box->SetBoxExtent(Extent, false);
	Box->SetRelativeLocation(Offset);
	Hurtboxes.Add(Box);
	return Box;
}

FVector ABossBaseCharacter::GetDefaultLockOnPivotLocation() const
{
	if (!LockOnSocketName.IsNone() && GetMesh()->DoesSocketExist(LockOnSocketName))
	{
		return GetMesh()->GetSocketLocation(LockOnSocketName);
	}
	return GetCapsuleComponent()->GetComponentLocation()
		+ FVector::UpVector * GetCapsuleComponent()->GetScaledCapsuleHalfHeight() * LockOnHeightRatio;
}

bool ABossBaseCharacter::TryGetLockOnLocation(FVector& OutLocation) const
{
	if (IsDead())
	{
		return false;
	}
	OutLocation = GetDefaultLockOnPivotLocation();
	return true;
}

bool ABossBaseCharacter::TryGetLockOnPointLocation(FName PointId, FVector& OutLocation) const
{
	if (IsDead() || PointId.IsNone() || !GetMesh()) return false;
	const FTerLockOnPointDefinition* FoundPoint = nullptr;
	for (const FTerLockOnPointDefinition& Point : LockOnPoints)
	{
		if (Point.PointId != PointId) continue;
		// Ambiguous identities cannot be selected.
		if (FoundPoint) return false;
		FoundPoint = &Point;
	}
	if (!FoundPoint || FoundPoint->SocketOrBoneName.IsNone()
		|| !GetMesh()->DoesSocketExist(FoundPoint->SocketOrBoneName)) return false;
	if (!FoundPoint->ArmorEntryId.IsNone())
	{
		FBossArmorEntryState ArmorState;
		if (!Armor || !Armor->GetArmorEntryState(FoundPoint->ArmorEntryId, ArmorState)
			|| !ArmorState.bValid || ArmorState.CurrentArmor <= 0.0f) return false;
	}
	OutLocation = GetMesh()->GetSocketLocation(FoundPoint->SocketOrBoneName);
	return true;
}

TArray<FName> ABossBaseCharacter::GetLockOnSocketNameOptions() const
{
	TArray<FName> Options;
	Options.Add(NAME_None);
	if (GetMesh())
	{
		for (const FName Name : GetMesh()->GetAllSocketNames()) Options.AddUnique(Name);
	}
	Options.Sort([](FName Left, FName Right) { return Left.LexicalLess(Right); });
	return Options;
}

UTerTargetInfoViewModel* ABossBaseCharacter::CreateTargetInfoViewModel(UObject* Outer)
{
	return UTerTargetInfoViewModel::CreateFromActor(
		Outer, this, DisplayName, TargetInfoMeshes);
}

bool ABossBaseCharacter::IsDead() const
{
	return CombatComponent && CombatComponent->IsDead();
}

bool ABossBaseCharacter::IsStaggered() const
{
	return CombatComponent && CombatComponent->IsStaggered();
}

const FBossBalanceTableRow* ABossBaseCharacter::GetBalanceValues() const
{
	return BalanceRow.IsNull() ? nullptr : BalanceRow.GetRow<FBossBalanceTableRow>(TEXT("BossBalance"));
}

void ABossBaseCharacter::ConfigureAttackTracking(float TurnSpeed, float MaxAngle)
{
	TrackingTurnSpeed = TurnSpeed;
	TrackingMaxAngle = FMath::Clamp(MaxAngle, 0.0f, 180.0f);
}

void ABossBaseCharacter::SetAttackTracking(bool bEnabled)
{
	if (bEnabled && !bTrackingAttackTarget) { TrackingAngleUsed = 0.0f; }
	bTrackingAttackTarget = bEnabled;
}

void ABossBaseCharacter::TrackAttackTarget(float TargetYaw, float TargetDistance, float DefaultTurnSpeed, float DeltaSeconds)
{
	if (!bTrackingAttackTarget || IsDead() || IsStaggered()) { return; }
	TrackingAimOffset = FMath::FInterpConstantTo(TrackingAimOffset, TrackingAimOffsetTarget, DeltaSeconds, TrackingAimOffsetRate);
	// 타겟을 정면선 오른쪽 Offset(cm)에 두려면 그만큼 왼쪽으로 돈다: asin(Offset / 거리).
	const float AimYaw = TargetDistance > 1.0f
		? -FMath::RadiansToDegrees(FMath::Asin(FMath::Clamp(TrackingAimOffset / TargetDistance, -0.9f, 0.9f))) : 0.0f;
	const float Speed = TrackingTurnSpeed >= 0.0f ? TrackingTurnSpeed : DefaultTurnSpeed;
	const float Limit = FMath::Min(FMath::Max(0.0f, Speed * DeltaSeconds), FMath::Max(0.0f, TrackingMaxAngle - TrackingAngleUsed));
	FRotator Rotation = GetActorRotation();
	const float Step = FMath::Clamp(FMath::FindDeltaAngleDegrees(Rotation.Yaw, TargetYaw + AimYaw), -Limit, Limit);
	Rotation.Yaw += Step;
	TrackingAngleUsed += FMath::Abs(Step);
	SetActorRotation(Rotation);
}

void ABossBaseCharacter::BeginPlay()
{
	Super::BeginPlay();

	if (!DisplayName.IsEmpty())
	{
		ScannableComponent->SetScannableInfo(DisplayName, ScannableComponent->GetScannableInfo().Description);
	}

	GetCapsuleComponent()->SetCollisionProfileName(TEXT("Enemy"));
	GetCapsuleComponent()->SetCollisionResponseToChannel(TerTraceChannel::Combat, ECR_Ignore);
	GetCapsuleComponent()->SetCollisionResponseToChannel(ECC_Visibility, ECR_Ignore);

	TInlineComponentArray<UMeshComponent*> Meshes(this);
	for (UMeshComponent* MeshComponent : Meshes)
	{
		MeshComponent->SetCollisionResponseToChannel(ECC_Camera, ECR_Ignore);
	}

	if (UGameplayMessageSubsystem::HasInstance(this))
	{
		EncounterRequestListener = UGameplayMessageSubsystem::Get(this).RegisterListener(
			TerTargetInfoTags::Message_BossEncounter_Request, this, &ThisClass::HandleEncounterRequest);
	}
	AttackTrace->SetTraceMesh(GetMesh());
	DamageVFX->Initialize(GetMesh());
	// 캐릭터와 겹쳐도 보스가 밀려나지 않게 한다. 지형 겹침 보정은 유지한다.
	GetCharacterMovement()->MaxDepenetrationWithPawn = 0.0f;
	GetCharacterMovement()->MaxDepenetrationWithPawnAsProxy = 0.0f;
	if (FindComponentByClass<UAIHurtboxComponent>())
	{
		// 이동 캡슐이 Hurtbox보다 먼저 공격 적중을 소비하지 않도록 한다.
		GetCapsuleComponent()->SetCollisionResponseToChannel(TerObjectType::Attack, ECR_Ignore);
		// 화면 밖에서도 Hurtbox가 현재 포즈를 따라가게 한다.
		GetMesh()->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones;
	}
	if (const FBossBalanceTableRow* Balance = GetBalanceValues())
	{
		const FBossBalanceTableRow& Values = *Balance;
		InitialHealth = Values.MaxHealth;
		InitialPoise = Values.MaxPoise;
		GetCharacterMovement()->MaxWalkSpeed = Values.MoveSpeed;
		GetCharacterMovement()->RotationRate.Yaw = Values.MoveRotationSpeed;
		PatternSelector->RecentHistorySize = Values.RecentHistorySize;
		PatternSelector->RecentPatternPenalty = Values.RecentPatternPenalty;
	}
	AbilitySystemComponent->InitAbilityActorInfo(this, this);
	if (TargetRankTag.IsValid())
	{
		AbilitySystemComponent->SetLooseGameplayTagCount(TargetRankTag, 1);
	}
	PoiseComponent->InitializeWithAbilitySystem(AbilitySystemComponent);
	CombatComponent->InitializeWithAbilitySystem(AbilitySystemComponent);
	DamageReceiverComponent->InitializeWithAbilitySystem(AbilitySystemComponent);
	CombatComponent->OnReactionRequested.AddDynamic(this, &ThisClass::HandleCombatReaction);
	CombatComponent->OnReactionFinished.AddDynamic(this, &ThisClass::HandleCombatReactionFinished);
	if (!HasAuthority())
	{
		return;
	}

	AbilitySystemComponent->SetNumericAttributeBase(UBossAttributeSet::GetMaxHealthAttribute(), FMath::Max(1.0f, InitialHealth));
	AbilitySystemComponent->SetNumericAttributeBase(UBossAttributeSet::GetHealthAttribute(), Attributes->GetMaxHealth());
	AbilitySystemComponent->SetNumericAttributeBase(UBossAttributeSet::GetMaxPoiseAttribute(), FMath::Max(1.0f, InitialPoise));
	AbilitySystemComponent->SetNumericAttributeBase(UBossAttributeSet::GetPoiseAttribute(), Attributes->GetMaxPoise());
	if (InitialAbilitySet)
	{
		InitialAbilitySet->GiveToAbilitySystem(AbilitySystemComponent, this);
	}
	// 패턴 Ability는 시작 시 부여한다. 실행할 때마다 GiveAbility하지 않는다.
	for (UBossPatternData* Pattern : PatternSelector->Patterns)
	{
		if (Pattern && Pattern->AbilityClass && !AbilitySystemComponent->FindAbilitySpecFromClass(Pattern->AbilityClass))
		{
			AbilitySystemComponent->GiveAbility(FGameplayAbilitySpec(Pattern->AbilityClass, 1, INDEX_NONE, Pattern));
		}
	}
	// 휴식 패턴은 Patterns 밖에 있으므로 따로 부여한다.
	if (UBossPatternData* Rest = PatternSelector->RestPattern;
		Rest && Rest->AbilityClass && !AbilitySystemComponent->FindAbilitySpecFromClass(Rest->AbilityClass))
	{
		AbilitySystemComponent->GiveAbility(FGameplayAbilitySpec(Rest->AbilityClass, 1, INDEX_NONE, Rest));
	}
	if (StaggerAbilityClass && !AbilitySystemComponent->FindAbilitySpecFromClass(StaggerAbilityClass))
	{
		AbilitySystemComponent->GiveAbility(FGameplayAbilitySpec(StaggerAbilityClass, 1, INDEX_NONE, this));
	}

	AbilityEndedHandle = AbilitySystemComponent->OnAbilityEnded.AddUObject(this, &ThisClass::OnAbilityEnded);
}

void ABossBaseCharacter::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	EncounterRequestListener.Unregister();
	EncounterPlayer.Reset();
	AttackTrace->EndAttack();
	ClearStaggerState();
	DamageReceiverComponent->UninitializeFromAbilitySystem();
	CombatComponent->OnReactionRequested.RemoveDynamic(this, &ThisClass::HandleCombatReaction);
	CombatComponent->OnReactionFinished.RemoveDynamic(this, &ThisClass::HandleCombatReactionFinished);
	CombatComponent->UninitializeFromAbilitySystem();
	PoiseComponent->UninitializeFromAbilitySystem();
	AbilitySystemComponent->OnAbilityEnded.Remove(AbilityEndedHandle);
	AbilitySystemComponent->CancelAllAbilities();
	Super::EndPlay(EndPlayReason);
}

bool ABossBaseCharacter::ActivatePattern(UBossPatternData* Pattern, FGameplayAbilitySpecHandle& OutHandle)
{
	if (!HasAuthority() || IsDead() || IsStaggered() || !Pattern || !Pattern->AbilityClass || ActivePatternHandle.IsValid()
		|| !PatternSelector->IsPatternCooldownReady(Pattern))
	{
		return false;
	}
	FGameplayAbilitySpec* Spec = AbilitySystemComponent->FindAbilitySpecFromClass(Pattern->AbilityClass);
	if (!Spec || Spec->IsActive())
	{
		return false;
	}
	OutHandle = Spec->Handle;
	Spec->SourceObject = Pattern;
	ActivePatternHandle = OutHandle;
	bLastPatternCancelled = false;
	if (!AbilitySystemComponent->TryActivateAbility(OutHandle))
	{
		ActivePatternHandle = FGameplayAbilitySpecHandle();
		OutHandle = FGameplayAbilitySpecHandle();
		return false;
	}
	// 몽타주 누락/시작 조건 실패로 즉시 취소되면 선택 이력과 DA 쿨다운을 소비하지 않는다.
	if (!ActivePatternHandle.IsValid() && bLastPatternCancelled)
	{
		OutHandle = FGameplayAbilitySpecHandle();
		return false;
	}
	PatternSelector->RecordPattern(Pattern);
	return true;
}

void ABossBaseCharacter::CancelActivePattern()
{
	if (ActivePatternHandle.IsValid())
	{
		AbilitySystemComponent->CancelAbilityHandle(ActivePatternHandle);
	}
}

void ABossBaseCharacter::OnAbilityEnded(const FAbilityEndedData& Data)
{
	if (Data.AbilitySpecHandle == ActivePatternHandle)
	{
		bLastPatternCancelled = Data.bWasCancelled;
		ActivePatternHandle = FGameplayAbilitySpecHandle();
		bTrackingAttackTarget = false;
	}
	if (Data.AbilitySpecHandle == ActiveStaggerHandle)
	{
		ActiveStaggerHandle = FGameplayAbilitySpecHandle();
		FinishStagger();
	}
}

void ABossBaseCharacter::HandleCombatReaction(
	const FTerCombatReactionResult Result,
	const FVector AttackDirection)
{
	const ETerCombatReaction Reaction = Result.Reaction;
	(void)AttackDirection;
	if (Reaction == ETerCombatReaction::Death)
	{
		Die();
	}
	else if (UTerCombatComponent::IsStaggerReaction(Reaction))
	{
		BeginStagger();
	}
}

void ABossBaseCharacter::HandleCombatReactionFinished(const FTerCombatReactionResult Result)
{
	const ETerCombatReaction Reaction = Result.Reaction;
	if (UTerCombatComponent::IsStaggerReaction(Reaction))
	{
		ClearStaggerState();
	}
}

void ABossBaseCharacter::ClearStaggerState()
{
	++StaggerSerial;
	GetWorldTimerManager().ClearTimer(StaggerLoopTimer);
	AbilitySystemComponent->SetLooseGameplayTagCount(BossGameplayTags::State_Staggered, 0);
	// Detach before cancellation: OnAbilityEnded must not finish the replacement reaction.
	const FGameplayAbilitySpecHandle PreviousHandle = ActiveStaggerHandle;
	ActiveStaggerHandle = FGameplayAbilitySpecHandle();
	if (PreviousHandle.IsValid())
	{
		AbilitySystemComponent->CancelAbilityHandle(PreviousHandle);
	}
}

void ABossBaseCharacter::BeginStagger()
{
	if (IsDead() || !IsStaggered())
	{
		return;
	}
	AbilitySystemComponent->SetLooseGameplayTagCount(BossGameplayTags::State_Staggered, 1);
	bTrackingAttackTarget = false;
	if (ActivePatternHandle.IsValid())
	{
		AbilitySystemComponent->CancelAbilityHandle(ActivePatternHandle);
	}
	if (ABossAIController* AI = Cast<ABossAIController>(GetController()))
	{
		AI->StopMovement();
	}
	OnStaggerStarted();
	if (!IsStaggered() || IsDead())
	{
		return;
	}
	if (CombatComponent->IsPlayingReactionAnimation())
	{
		RepeatStaggerLoop();
		return;
	}
	if (StaggerAbilityClass)
	{
		if (FGameplayAbilitySpec* Spec = AbilitySystemComponent->FindAbilitySpecFromClass(StaggerAbilityClass))
		{
			ActiveStaggerHandle = Spec->Handle;
			if (!AbilitySystemComponent->TryActivateAbility(ActiveStaggerHandle))
			{
				ActiveStaggerHandle = FGameplayAbilitySpecHandle();
			}
		}
	}
}

void ABossBaseCharacter::RepeatStaggerLoop()
{
	static const FName LoopSection(TEXT("Loop"));
	GetWorldTimerManager().ClearTimer(StaggerLoopTimer);
	UAnimInstance* AnimInstance = GetMesh()->GetAnimInstance();
	UAnimMontage* Montage = AnimInstance ? AnimInstance->GetCurrentActiveMontage() : nullptr;
	const int32 LoopIndex = Montage ? Montage->GetSectionIndex(LoopSection) : INDEX_NONE;
	const float PlayRate = Montage ? AnimInstance->Montage_GetPlayRate(Montage) * Montage->RateScale : 0.0f;
	if (LoopIndex == INDEX_NONE || StaggerLoopCount <= 1 || PlayRate <= 0.0f)
	{
		return;
	}
	// Loop를 자기 자신에 연결해 반복하고, 마지막 반복이 시작되면 몽타주에 지정된 다음 섹션으로 되돌린다.
	const FName ExitSection = Montage->CompositeSections[LoopIndex].NextSectionName;
	AnimInstance->Montage_SetNextSection(LoopSection, LoopSection, Montage);
	float LoopStart = 0.0f;
	float LoopEnd = 0.0f;
	Montage->GetSectionStartAndEndTime(LoopIndex, LoopStart, LoopEnd);
	const float LastLoopStart = LoopStart + (LoopEnd - LoopStart) * (StaggerLoopCount - 1);
	const float Delay = (LastLoopStart - AnimInstance->Montage_GetPosition(Montage)) / PlayRate + 0.1f;
	TWeakObjectPtr<UAnimInstance> WeakAnimInstance = AnimInstance;
	TWeakObjectPtr<UAnimMontage> WeakMontage = Montage;
	const uint64 CurrentSerial = StaggerSerial;
	GetWorldTimerManager().SetTimer(StaggerLoopTimer, FTimerDelegate::CreateWeakLambda(this, [this, WeakAnimInstance, WeakMontage, ExitSection, CurrentSerial]()
	{
		if (CurrentSerial == StaggerSerial && WeakAnimInstance.IsValid() && WeakMontage.IsValid() && WeakAnimInstance->Montage_IsPlaying(WeakMontage.Get()))
		{
			WeakAnimInstance->Montage_SetNextSection(LoopSection, ExitSection, WeakMontage.Get());
		}
	}), Delay, false);
}

void ABossBaseCharacter::FinishStagger()
{
	if (!HasAuthority() || IsDead() || !IsStaggered() || ActiveStaggerHandle.IsValid())
	{
		return;
	}
	CombatComponent->FinishReaction();
}

void ABossBaseCharacter::OnCombatStateChanged(bool bInCombat)
{
}

FGameplayTag ABossBaseCharacter::GetCombatMusicTag() const
{
	return CombatMusicTag;
}

void ABossBaseCharacter::NotifyEncounterStarted(AActor* Target)
{
    if (IsDead() || !AbilitySystemComponent->HasMatchingGameplayTag(
        TerCombatGameplayTags::Character_Type_Enemy_Boss))
    {
        return;
    }
	const APawn* Pawn = Cast<APawn>(Target);
	APlayerController* Player = Pawn ? Cast<APlayerController>(Pawn->GetController())
		: Cast<APlayerController>(Target);
    if (Player)
	{
		EncounterPlayer = Player;
		PublishEncounter();
	}
}

void ABossBaseCharacter::PublishEncounter()
{
    APlayerController* Player = EncounterPlayer.Get();
    if (!Player || IsDead() || !UGameplayMessageSubsystem::HasInstance(this)) return;
	FTerBossEncounterMessage Message;
    Message.PlayerController = Player;
	Message.BossActor = this;
	UGameplayMessageSubsystem::Get(this).BroadcastMessage(
		TerTargetInfoTags::Message_BossEncounter_Started, Message);
}

void ABossBaseCharacter::HandleEncounterRequest(FGameplayTag Channel, const FTerBossEncounterRequest& Request)
{
	if (Request.PlayerController && Request.PlayerController == EncounterPlayer.Get()) PublishEncounter();
}

void ABossBaseCharacter::Die()
{
	if (!IsDead() || AbilitySystemComponent->HasMatchingGameplayTag(BossGameplayTags::State_Dead))
	{
		return;
	}
	AttackTrace->EndAttack();
	ClearStaggerState();
	bTrackingAttackTarget = false;
	AbilitySystemComponent->AddLooseGameplayTag(BossGameplayTags::State_Dead);
	if (ABossAIController* AI = Cast<ABossAIController>(GetController()))
	{
		AI->EndCombat();
	}

	if (UGameplayMessageSubsystem::HasInstance(this))
	{
		FTerEnemyDeathMessage Message;
		Message.Instigator = this;
		Message.NUX = 0.0f;
		UGameplayMessageSubsystem::Get(this).BroadcastMessage(TerCombatGameplayTags::Event_EnemyDeath, Message);
	}
	OnBossDied();
}
