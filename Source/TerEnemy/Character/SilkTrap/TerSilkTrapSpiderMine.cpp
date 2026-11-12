#include "Character/SilkTrap/TerSilkTrapSpiderMine.h"

#include "Animation/AnimSequence.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "TimerManager.h"

ATerSilkTrapSpiderMine::ATerSilkTrapSpiderMine(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	ExplosionHitId = TEXT("SilkTrapSpiderMine");
}

void ATerSilkTrapSpiderMine::BeginPlay()
{
	Super::BeginPlay();
	EnterBuried();
}

void ATerSilkTrapSpiderMine::TickTrap(const float DeltaSeconds, APawn* Player)
{
	if (!Player) return;
	const float Distance = FVector::Dist(Player->GetActorLocation(), GetActorLocation());

	switch (GetTrapState())
	{
	case ETerSilkTrapState::Buried:
		if (Distance <= DetectRadius) Unburrow();
		break;

	case ETerSilkTrapState::Unburrowing:
		FaceTowards(Player->GetActorLocation(), DeltaSeconds, 8.0f);
		break;

	case ETerSilkTrapState::Active:
		if (Distance <= ExplodeDistance)
		{
			Explode(true, false);
			return;
		}
		AddMovementInput((Player->GetActorLocation() - GetActorLocation()).GetSafeNormal2D());
		break;

	default:
		break;
	}
}

void ATerSilkTrapSpiderMine::Unburrow()
{
	LeaveBuried(ETerSilkTrapState::Unburrowing);
	PlayAnim(UnburrowAnim, false, UnburrowPlayRate);
	const float Duration = UnburrowAnim && !FMath::IsNearlyZero(UnburrowPlayRate)
		? UnburrowAnim->GetPlayLength() / FMath::Abs(UnburrowPlayRate) : 0.0f;
	if (Duration > 0.0f)
	{
		GetWorldTimerManager().SetTimer(UnburrowTimer, this, &ThisClass::StartChase, Duration, false);
	}
	else
	{
		StartChase();
	}
}

void ATerSilkTrapSpiderMine::StartChase()
{
	SetState(ETerSilkTrapState::Active);
	SetBlocksCharacters(true);
	UCharacterMovementComponent* Movement = GetCharacterMovement();
	Movement->MaxWalkSpeed = ChaseSpeed;
	Movement->SetMovementMode(MOVE_Walking);
	PlayAnim(ChaseAnim, true);
}

bool ATerSilkTrapSpiderMine::HandleCombatHit(const FVector& HitDirection, AActor* Attacker)
{
	const ETerSilkTrapState TrapState = GetTrapState();
	if (TrapState != ETerSilkTrapState::Unburrowing && TrapState != ETerSilkTrapState::Active) return false;
	Kill();
	return true;
}
