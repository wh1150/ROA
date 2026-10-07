#include "Boss/BossBaseCharacter.h"

#include "AbilitySystem/TerAbilitySystemComponent.h"
#include "AbilitySystem/TerAbilitySet.h"
#include "Boss/BossArmorComponent.h"
#include "Boss/BossAttributeSet.h"
#include "Boss/BossAIController.h"
#include "Boss/BossGameplayTags.h"
#include "Boss/BossPatternData.h"
#include "Boss/BossPatternSelectorComponent.h"
#include "Boss/Data/BossBalanceData.h"
#include "Combat/Component/TerCombatComponent.h"
#include "Combat/Component/TerDamageReceiverComponent.h"
#include "Combat/Component/TerPoiseComponent.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "MotionWarpingComponent.h"
#include "AI/Combat/AIAttackTraceComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"

ABossBaseCharacter::ABossBaseCharacter()
{
	PrimaryActorTick.bCanEverTick = false;
	AbilitySystemComponent = CreateDefaultSubobject<UTerAbilitySystemComponent>(TEXT("AbilitySystemComponent"));
	Attributes = CreateDefaultSubobject<UBossAttributeSet>(TEXT("Attributes"));
	PatternSelector = CreateDefaultSubobject<UBossPatternSelectorComponent>(TEXT("PatternSelector"));
	MotionWarping = CreateDefaultSubobject<UMotionWarpingComponent>(TEXT("MotionWarping"));
	AttackTrace = CreateDefaultSubobject<UAIAttackTraceComponent>(TEXT("AIAttackTrace"));
	Armor = CreateDefaultSubobject<UBossArmorComponent>(TEXT("Armor"));
	DamageReceiverComponent = CreateDefaultSubobject<UTerDamageReceiverComponent>(TEXT("DamageReceiverComponent"));
	PoiseComponent = CreateDefaultSubobject<UTerPoiseComponent>(TEXT("PoiseComponent"));
	CombatComponent = CreateDefaultSubobject<UTerCombatComponent>(TEXT("CombatComponent"));
	// 이동은 캡슐, 피격은 파생 AI에 배치한 단순 Hurtbox만 사용한다.
	GetCapsuleComponent()->SetCollisionResponseToChannel(ECC_GameTraceChannel4, ECR_Ignore);
	GetCapsuleComponent()->SetCollisionResponseToChannel(ECC_Visibility, ECR_Ignore);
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

bool ABossBaseCharacter::ReceiveDamage(const FTerDamageContext& Context)
{
	return DamageReceiverComponent && DamageReceiverComponent->ReceiveDamage(Context);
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
	bTrackingAttackTarget = bEnabled;
	if (bEnabled) { TrackingAngleUsed = 0.0f; }
}

void ABossBaseCharacter::TrackAttackTarget(float TargetYaw, float DefaultTurnSpeed, float DeltaSeconds)
{
	if (!bTrackingAttackTarget || bDead || bStaggered) { return; }
	const float Speed = TrackingTurnSpeed >= 0.0f ? TrackingTurnSpeed : DefaultTurnSpeed;
	const float Limit = FMath::Min(FMath::Max(0.0f, Speed * DeltaSeconds), FMath::Max(0.0f, TrackingMaxAngle - TrackingAngleUsed));
	FRotator Rotation = GetActorRotation();
	const float Step = FMath::Clamp(FMath::FindDeltaAngleDegrees(Rotation.Yaw, TargetYaw), -Limit, Limit);
	Rotation.Yaw += Step;
	TrackingAngleUsed += FMath::Abs(Step);
	SetActorRotation(Rotation);
}

void ABossBaseCharacter::BeginPlay()
{
	Super::BeginPlay();
	AttackTrace->SetTraceMesh(GetMesh());
	if (const FBossBalanceTableRow* Balance = GetBalanceValues())
	{
		const FBossBalanceTableRow& Values = *Balance;
		InitialHealth = Values.MaxHealth;
		InitialPoise = Values.MaxPoise;
		GetCharacterMovement()->MaxWalkSpeed = Values.MoveSpeed;
		GetCharacterMovement()->RotationRate.Yaw = Values.MoveRotationSpeed;
		PatternSelector->RecentHistorySize = Values.RecentHistorySize;
		PatternSelector->RecentPatternPenalty = Values.RecentPatternPenalty;
		Armor->InitArmor(Values.WeakArmor, Values.StrongArmor, Values.SpecialArmor, Values.ArmorDamageReduction / 100.0f);
	}
	AbilitySystemComponent->InitAbilityActorInfo(this, this);
	PoiseComponent->InitializeWithAbilitySystem(AbilitySystemComponent);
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
	if (StaggerAbilityClass && !AbilitySystemComponent->FindAbilitySpecFromClass(StaggerAbilityClass))
	{
		AbilitySystemComponent->GiveAbility(FGameplayAbilitySpec(StaggerAbilityClass, 1, INDEX_NONE, this));
	}

	HealthChangedHandle = AbilitySystemComponent->GetGameplayAttributeValueChangeDelegate(UBossAttributeSet::GetHealthAttribute())
		.AddUObject(this, &ThisClass::OnHealthChanged);
	PoiseChangedHandle = AbilitySystemComponent->GetGameplayAttributeValueChangeDelegate(UBossAttributeSet::GetPoiseAttribute())
		.AddUObject(this, &ThisClass::OnPoiseChanged);
	AbilityEndedHandle = AbilitySystemComponent->OnAbilityEnded.AddUObject(this, &ThisClass::OnAbilityEnded);

	if (Attributes->GetHealth() <= 0.0f)
	{
		Die();
	}
	else if (Attributes->GetPoise() <= 0.0f)
	{
		BeginStagger();
	}
}

void ABossBaseCharacter::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	AttackTrace->EndAttack();
	PoiseComponent->UninitializeFromAbilitySystem();
	AbilitySystemComponent->GetGameplayAttributeValueChangeDelegate(UBossAttributeSet::GetHealthAttribute()).Remove(HealthChangedHandle);
	AbilitySystemComponent->GetGameplayAttributeValueChangeDelegate(UBossAttributeSet::GetPoiseAttribute()).Remove(PoiseChangedHandle);
	AbilitySystemComponent->OnAbilityEnded.Remove(AbilityEndedHandle);
	AbilitySystemComponent->CancelAllAbilities();
	Super::EndPlay(EndPlayReason);
}

bool ABossBaseCharacter::ActivatePattern(UBossPatternData* Pattern, FGameplayAbilitySpecHandle& OutHandle)
{
	if (!HasAuthority() || bDead || bStaggered || !Pattern || !Pattern->AbilityClass || ActivePatternHandle.IsValid()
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

void ABossBaseCharacter::OnHealthChanged(const FOnAttributeChangeData& Data)
{
	if (Data.NewValue <= 0.0f)
	{
		Die();
	}
}

void ABossBaseCharacter::OnPoiseChanged(const FOnAttributeChangeData& Data)
{
	// HP와 Poise가 같은 GE에서 감소한 경우 사망을 경직보다 우선한다.
	if (Attributes->GetHealth() <= 0.0f)
	{
		Die();
	}
	else if (Data.NewValue <= 0.0f)
	{
		BeginStagger();
	}
}

void ABossBaseCharacter::BeginStagger()
{
	if (bDead || bStaggered)
	{
		return;
	}
	bStaggered = true;
	AbilitySystemComponent->AddLooseGameplayTag(BossGameplayTags::State_Staggered);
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
	if (!bStaggered || bDead)
	{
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

void ABossBaseCharacter::FinishStagger()
{
	if (!HasAuthority() || bDead || !bStaggered || ActiveStaggerHandle.IsValid())
	{
		return;
	}
	AbilitySystemComponent->SetNumericAttributeBase(UBossAttributeSet::GetPoiseAttribute(), Attributes->GetMaxPoise());
	bStaggered = false;
	AbilitySystemComponent->RemoveLooseGameplayTag(BossGameplayTags::State_Staggered);
}

void ABossBaseCharacter::Die()
{
	if (bDead)
	{
		return;
	}
	bDead = true;
	AttackTrace->EndAttack();
	if (bStaggered)
	{
		bStaggered = false;
		AbilitySystemComponent->RemoveLooseGameplayTag(BossGameplayTags::State_Staggered);
	}
	bTrackingAttackTarget = false;
	AbilitySystemComponent->AddLooseGameplayTag(BossGameplayTags::State_Dead);
	AbilitySystemComponent->CancelAllAbilities();
	GetCharacterMovement()->DisableMovement();
	if (ABossAIController* AI = Cast<ABossAIController>(GetController()))
	{
		AI->EndCombat();
	}
	OnBossDied();
}
