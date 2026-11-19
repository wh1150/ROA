#include "TerTrainingDummyCharacter.h"

#include "Ability/TerGA_TrainingDummyAttack.h"
#include "AbilitySystem/TerAbilitySystemComponent.h"
#include "AI/Combat/TerAIAttackTraceComponent.h"
#include "Animation/AnimMontage.h"
#include "Character/TerCharacter.h"
#include "Engine/World.h"
#include "World/Reset/TerWorldResetTags.h"
#include "World/Reset/TerWorldResetTypes.h"

ATerTrainingDummyCharacter::ATerTrainingDummyCharacter(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	// The dummy never runs Walker AI; every Walker AI path already tolerates a missing controller.
	AutoPossessAI = EAutoPossessAI::Disabled;
	AIControllerClass = nullptr;
	AttackTrace = CreateDefaultSubobject<UAIAttackTraceComponent>(TEXT("AIAttackTrace"));
}

void ATerTrainingDummyCharacter::BeginPlay()
{
	Super::BeginPlay();
	if (HasAuthority() && UGameplayMessageSubsystem::HasInstance(this))
	{
		ResetListener = UGameplayMessageSubsystem::Get(this).RegisterListener(
			TerWorldResetTags::Message_Reset, this, &ThisClass::HandleWorldReset);
	}
}

void ATerTrainingDummyCharacter::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	ResetListener.Unregister();
	StopTrainingAttack();
	AttackTrace->EndAttack();
	Super::EndPlay(EndPlayReason);
}

void ATerTrainingDummyCharacter::InitAbilitySystemComponent()
{
	AttackTrace->SetTraceMesh(GetMesh());
	Super::InitAbilitySystemComponent();
	AbilitySystemComponent->GiveAbility(FGameplayAbilitySpec(UTerGA_TrainingDummyAttack::StaticClass(), 1, INDEX_NONE, this));
}

bool ATerTrainingDummyCharacter::ReceiveCombatHit(const FTerCombatHitRequest& Request)
{
	return bAcceptPlayerHits && Super::ReceiveCombatHit(Request);
}

bool ATerTrainingDummyCharacter::StartTrainingAttack(FName AttackId, APawn* Target)
{
	UAnimMontage* Montage = TrainingAttacks.FindRef(AttackId);
	if (!HasAuthority() || IsTrainingAttackActive() || !IsValid(Montage) || !IsValid(Target)
		|| !IsValid(AbilitySystemComponent))
	{
		return false;
	}
	TargetPlayer = Cast<ATerCharacter>(Target);
	const FVector ToTarget = (Target->GetActorLocation() - GetActorLocation()).GetSafeNormal2D();
	if (!ToTarget.IsNearlyZero())
	{
		SetActorRotation(ToTarget.Rotation());
	}
	PendingTrainingMontage = Montage;
	// The ability may end synchronously (and broadcast) when it cannot play; report only a running attack.
	AbilitySystemComponent->TryActivateAbilityByClass(UTerGA_TrainingDummyAttack::StaticClass(), false);
	return IsTrainingAttackActive();
}

bool ATerTrainingDummyCharacter::HasTrainingAttack(FName AttackId) const
{
	return IsValid(TrainingAttacks.FindRef(AttackId));
}

void ATerTrainingDummyCharacter::StopTrainingAttack()
{
	const FGameplayAbilitySpec* Spec = AbilitySystemComponent
		? AbilitySystemComponent->FindAbilitySpecFromClass(UTerGA_TrainingDummyAttack::StaticClass()) : nullptr;
	if (UTerGA_TrainingDummyAttack* Ability = Spec ? Cast<UTerGA_TrainingDummyAttack>(Spec->GetPrimaryInstance()) : nullptr)
	{
		Ability->AbortTrainingAttack();
	}
}

bool ATerTrainingDummyCharacter::IsTrainingAttackActive() const
{
	const FGameplayAbilitySpec* Spec = AbilitySystemComponent
		? AbilitySystemComponent->FindAbilitySpecFromClass(UTerGA_TrainingDummyAttack::StaticClass()) : nullptr;
	return Spec && Spec->IsActive();
}

bool ATerTrainingDummyCharacter::IsAttackActive() const
{
	return IsTrainingAttackActive();
}

void ATerTrainingDummyCharacter::CancelCombatAbilities()
{
	StopTrainingAttack();
}

float ATerTrainingDummyCharacter::GetTrainingRetryDelay() const
{
	return RetryDelay;
}

FTerTrainingAttackEnded& ATerTrainingDummyCharacter::OnTrainingAttackEnded()
{
	return TrainingAttackEnded;
}

UAnimMontage* ATerTrainingDummyCharacter::GetPendingTrainingMontage() const
{
	return PendingTrainingMontage;
}

float ATerTrainingDummyCharacter::GetTrainingHealthDamage() const
{
	return bDealHealthDamage ? FMath::Max(0.0f, HealthDamage) : 0.0f;
}

float ATerTrainingDummyCharacter::GetTrainingPoiseDamage() const
{
	return FMath::Max(0.0f, PoiseDamage);
}

void ATerTrainingDummyCharacter::NotifyTrainingAttackEnded(bool bCancelled)
{
	PendingTrainingMontage = nullptr;
	TrainingAttackEnded.Broadcast(bCancelled);
}

void ATerTrainingDummyCharacter::HandleWorldReset(FGameplayTag Channel, const FTerWorldResetMessage& Message)
{
	if (Message.World != GetWorld())
	{
		return;
	}
	StopTrainingAttack();
	SetActorLocationAndRotation(HomeLocation, HomeRotation, false, nullptr, ETeleportType::TeleportPhysics);
}
