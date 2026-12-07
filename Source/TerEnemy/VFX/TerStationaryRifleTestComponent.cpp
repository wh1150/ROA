#include "TerStationaryRifleTestComponent.h"
#include "AIController.h"
#include "BrainComponent.h"
#include "AbilitySystem/TerAbilitySystemComponent.h"
#include "Animation/AnimInstance.h"
#include "Character/TerAssaultRifleWalkerCharacter.h"
#include "Character/TerCharacter.h"
#include "Combat/Component/TerPlayerCombatComponent.h"
#include "Combat/Damage/TerCombatHitDispatcher.h"
#include "Combat/TerCombatGameplayTags.h"
#include "Combat/TerEnemyCombatComponent.h"
#include "Common/TerEnemyNativeGameplayTags.h"
#include "Components/SkeletalMeshComponent.h"
#include "Data/TerEnemyStatusTableRow.h"
#include "Engine/World.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Kismet/GameplayStatics.h"
#include "Sound/TerSoundSubsystem.h"
#include "TimerManager.h"

UTerStationaryRifleTestComponent::UTerStationaryRifleTestComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
}

void UTerStationaryRifleTestComponent::BeginPlay()
{
	Super::BeginPlay();
	if (!bEnabled || !Cast<ATerAssaultRifleWalkerCharacter>(GetOwner())) return;
	FTimerManagerTimerParameters Parameters;
	Parameters.bLoop = true;
	Parameters.bMaxOncePerFrame = true;
	Parameters.FirstDelay = 0.5f;
	GetWorld()->GetTimerManager().SetTimer(FireTimer, this, &ThisClass::Fire, FMath::Max(0.05f, ShotInterval), Parameters);
}

void UTerStationaryRifleTestComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	GetWorld()->GetTimerManager().ClearTimer(FireTimer);
	Super::EndPlay(EndPlayReason);
}

void UTerStationaryRifleTestComponent::Fire()
{
	auto* Rifle = Cast<ATerAssaultRifleWalkerCharacter>(GetOwner());
	if (!Rifle || (Rifle->CombatComponent && Rifle->CombatComponent->IsDead()))
	{
		GetWorld()->GetTimerManager().ClearTimer(FireTimer);
		return;
	}
	auto* Controller = Cast<AAIController>(Rifle->GetController());
	if (!Controller) return;
	if (!bPrepared)
	{
		if (Controller->GetBrainComponent()) Controller->GetBrainComponent()->StopLogic(TEXT("Stationary rifle VFX test"));
		Rifle->CancelCombatAbilities();
		Controller->StopMovement();
		Rifle->GetCharacterMovement()->StopMovementImmediately();
		Rifle->GetCharacterMovement()->DisableMovement();
		Rifle->bStanding = true;
		Rifle->bAimOffsetEnabled = true;
		bPrepared = true;
	}
	auto* Player = Cast<ATerCharacter>(UGameplayStatics::GetPlayerCharacter(this, 0));
	if (!Player || (Player->GetPlayerCombatComponent() && Player->GetPlayerCombatComponent()->IsDead())) return;
	Rifle->TargetPlayer = Player;
	FVector Aim;
	if (!Rifle->GetPlayerAimLocation(Aim)) return;
	Rifle->SetActorRotation(FRotator(0.f, (Aim - Rifle->GetActorLocation()).Rotation().Yaw, 0.f));
	Rifle->AimTargetWorldLocation = Aim;
	Rifle->AimWorldRotation = Rifle->GetAimPoseRotation(Aim, Rifle->GetActorRotation().Yaw);
	Rifle->UpdateAimOffset(ShotInterval);
	FVector Start, MuzzleDirection;
	if (!Rifle->GetMuzzleRay(Start, MuzzleDirection)) return;
	if (FVector::DistSquared(Start, Aim) > FMath::Square(Rifle->FireRange)) return;
	const FVector Direction = (Aim - Start).GetSafeNormal();
	const FVector End = Start + Direction * Rifle->FireRange;
	FHitResult Hit;
	Rifle->TraceCombatLine(Start, End, Hit);
	const bool bHitPlayer = Hit.GetActor() == Player;
	FHitResult VisualHit = Hit;
	if (bHitPlayer && Player->GetPlayerCombatComponent() && Player->GetPlayerCombatComponent()->IsDodgeInvulnerable())
	{
		Rifle->TraceCombatLine(Start, End, VisualHit, Player);
	}
	if (UAnimInstance* Anim = Rifle->GetMesh()->GetAnimInstance())
	{
		if (UAnimMontage* Montage = Rifle->GetFireMontage(); Montage && !Anim->Montage_IsPlaying(Montage))
			Anim->Montage_Play(Montage);
	}
	Rifle->PlayMuzzleFlash(Start, Direction);
	Rifle->PlayShotVFX(Start, End, Direction, VisualHit);
	Rifle->BreakBreakablesAlongShot(Start, VisualHit.bBlockingHit ? FVector(VisualHit.ImpactPoint) : End);
	if (auto* Sound = UTerSoundSubsystem::Get(Rifle))
		Sound->PlayAtLocation(TerEnemyNativeGameplayTags::Sound_Enemy_AssaultRifleWalker_Fire, Start, Rifle);
	if (!bHitPlayer) return;
	const auto* Balance = Rifle->BalanceRow.GetRow<FTerEnemyStatusTableRow>(TEXT("Stationary rifle test"));
	if (!Balance) return;
	FTerCombatHitDispatchParams Params;
	Params.SourceAbilitySystem = Rifle->AbilitySystemComponent;
	Params.SourceObject = this;
	Params.Target = Player;
	Params.HitResult = Hit;
	Params.HitId = TEXT("RifleShot");
	Params.AttackDirection = Direction;
	Params.FixedDamage = Balance->WeakDamage;
	Params.PoiseDamage = Balance->WeakPoiseDamage;
	Params.bCanBeGuarded = true;
	Params.ReactionStage = TerCombatGameplayTags::Reaction_Light;
	FTerCombatHitDispatcher::Dispatch(Params);
}
