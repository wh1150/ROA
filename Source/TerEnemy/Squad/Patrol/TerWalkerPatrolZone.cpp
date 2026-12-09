#include "TerWalkerPatrolZone.h"
#include "Character/TerWalkerCharacter.h"
#include "Character/TerCharacter.h"
#include "Controller/TerWalkerAIController.h"
#include "Combat/TerEnemyCombatComponent.h"
#include "Common/TerEnemyNativeGameplayTags.h"
#include "Common/TerWalkerOptimization.h"
#include "Kismet/GameplayStatics.h"
#include "World/Spawn/TerEnemySpawner.h"
#include "World/Dropship/TerDropshipComponent.h"

ATerWalkerPatrolZone::ATerWalkerPatrolZone()
{
	PrimaryActorTick.bCanEverTick = false;
	SetCanBeDamaged(false);
}

void ATerWalkerPatrolZone::BeginPlay()
{
	Super::BeginPlay();

	if (!Dropships.IsEmpty())
	{
		DropshipSquadIndex = Squads.AddDefaulted();
	}

	// 에디터에서 지정한 멤버를 검사하며 다시 등록한다.
	for (int32 SquadIndex = 0; SquadIndex < Squads.Num(); ++SquadIndex)
	{
		TArray<TObjectPtr<ATerWalkerCharacter>> Configured = MoveTemp(Squads[SquadIndex].Members);
		Squads[SquadIndex].Members.Reset();
		for (ATerWalkerCharacter* Walker : Configured)
		{
			if (!IsValid(Walker)) continue;
			if (Walker->GetPatrolZone())
			{
				UE_LOG(LogTemp, Warning, TEXT("%s: %s 는 이미 %s 순찰 스쿼드에 있어 건너뜁니다."),
					*GetName(), *Walker->GetName(), *Walker->GetPatrolZone()->GetName());
				continue;
			}
			if (!RegisterMember(Walker, SquadIndex))
			{
				UE_LOG(LogTemp, Warning, TEXT("%s: %s 는 순찰 스쿼드에 넣을 수 없는 walker 입니다."), *GetName(), *Walker->GetName());
			}
		}
		OnSquadMembersChanged(SquadIndex);
	}

	// 스포너가 만든 적이 전투 준비를 마치면 스쿼드에 넣는다. 이미 준비된 적은 바로 넣는다.
	for (const FTerWalkerPatrolSquad& Squad : Squads)
	{
		for (ATerEnemySpawner* Spawner : Squad.Spawners)
		{
			if (!IsValid(Spawner) || Spawner->OnSpawnStateChanged.IsBoundToObject(this)) continue;
			Spawner->OnSpawnStateChanged.AddUObject(this, &ThisClass::HandleSpawnerStateChanged);
			HandleSpawnerStateChanged(Spawner);
		}
	}

	for (AActor* DropshipActor : Dropships)
	{
		UTerDropshipComponent* Dropship = IsValid(DropshipActor) ? DropshipActor->FindComponentByClass<UTerDropshipComponent>() : nullptr;
		if (!IsValid(Dropship) || Dropship->OnCargoDroppedNative.IsBoundToObject(this)) continue;
		Dropship->OnCargoDroppedNative.AddUObject(this, &ThisClass::HandleCargoDropped);
		HandleCargoDropped(Dropship);
	}
	
	if (SleepDistance > 0.f)
	{
		GetWorldTimerManager().SetTimer(SleepCheckTimerHandle, this, &ThisClass::UpdateSquadSleep,
			SleepCheckInterval, true, FMath::FRandRange(0.f, SleepCheckInterval));
	}
}

void ATerWalkerPatrolZone::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	GetWorldTimerManager().ClearTimer(SleepCheckTimerHandle);
	GetWorldTimerManager().ClearTimer(PendingDetectionTimerHandle);
	PendingDetections.Reset();
	for (int32 SquadIndex = 0; SquadIndex < Squads.Num(); ++SquadIndex) SetSquadSleeping(SquadIndex, false);
	
	for (AActor* DropshipActor : Dropships)
	{
		UTerDropshipComponent* Dropship = IsValid(DropshipActor) ? DropshipActor->FindComponentByClass<UTerDropshipComponent>() : nullptr;
		if (IsValid(Dropship)) Dropship->OnCargoDroppedNative.RemoveAll(this);
	}

	for (FTerWalkerPatrolSquad& Squad : Squads)
	{
		for (ATerEnemySpawner* Spawner : Squad.Spawners)
		{
			if (IsValid(Spawner)) Spawner->OnSpawnStateChanged.RemoveAll(this);
		}
		for (ATerWalkerCharacter* Walker : Squad.Members)
		{
			if (IsValid(Walker) && Walker->GetPatrolZone() == this) Walker->PatrolZone.Reset();
		}
		Squad.Members.Reset();
	}
	Super::EndPlay(EndPlayReason);
}

bool ATerWalkerPatrolZone::IsMemberAlive(const ATerWalkerCharacter* Walker)
{
	return IsValid(Walker) && Walker->CombatComponent && !Walker->CombatComponent->IsDead();
}

bool ATerWalkerPatrolZone::RegisterMember(ATerWalkerCharacter* Walker, const int32 SquadIndex)
{
	if (!Squads.IsValidIndex(SquadIndex) || !IsMemberAlive(Walker) || !Walker->SupportsIdleMovement()) return false;

	Squads[SquadIndex].Members.AddUnique(Walker);
	Walker->PatrolZone = this;
	RestartIdleMovement(Walker);

	// 이미 전투 중인 스쿼드에 들어오면 바로 같은 플레이어를 인식한다.
	if (ATerCharacter* Target = GetSquadTarget(SquadIndex))
	{
		Walker->ForceDetectPlayer(Target);
	}
	return true;
}

bool ATerWalkerPatrolZone::AddMember(ATerWalkerCharacter* Walker, const int32 SquadIndex)
{
	if (!IsValid(Walker) || !Squads.IsValidIndex(SquadIndex)) return false;
	if (Squads[SquadIndex].Members.Contains(Walker)) return true;

	if (ATerWalkerPatrolZone* PreviousZone = Walker->GetPatrolZone())
	{
		PreviousZone->RemoveMemberInternal(Walker, false);
	}
	if (!RegisterMember(Walker, SquadIndex)) return false;

	OnSquadMembersChanged(SquadIndex);
	return true;
}

void ATerWalkerPatrolZone::RemoveMember(ATerWalkerCharacter* Walker)
{
	RemoveMemberInternal(Walker, true);
}

void ATerWalkerPatrolZone::HandleMemberGone(ATerWalkerCharacter* Walker)
{
	RemoveMemberInternal(Walker, false);
}

void ATerWalkerPatrolZone::RemoveMemberInternal(ATerWalkerCharacter* Walker, const bool bRestartIdleMovement)
{
	const int32 SquadIndex = FindSquadIndex(Walker);
	if (SquadIndex == INDEX_NONE) return;

	Squads[SquadIndex].Members.Remove(Walker);
	if (Squads[SquadIndex].bSleeping)
	{
		if (ATerWalkerAIController* Controller = IsValid(Walker) ? Cast<ATerWalkerAIController>(Walker->GetController()) : nullptr)
		{
			Controller->SetIdleMovementPaused(false);
		}
	}
	if (IsValid(Walker) && Walker->GetPatrolZone() == this)
	{
		Walker->PatrolZone.Reset();
		if (bRestartIdleMovement)
		{
			Walker->HomeLocation = Walker->GetActorLocation();
			RestartIdleMovement(Walker);
		}
	}
	OnSquadMembersChanged(SquadIndex);
}

void ATerWalkerPatrolZone::HandleSpawnerStateChanged(ATerEnemySpawner* Spawner)
{
	if (!IsValid(Spawner) || Spawner->GetSpawnResult() != ETerEnemySpawnResult::CombatReady) return;

	// walker 가 아닌 적은 수집하지 않는다.
	ATerWalkerCharacter* Walker = Cast<ATerWalkerCharacter>(Spawner->GetSpawnedEnemy());
	if (!Walker) return;

	for (int32 SquadIndex = 0; SquadIndex < Squads.Num(); ++SquadIndex)
	{
		if (Squads[SquadIndex].Spawners.Contains(Spawner))
		{
			AddMember(Walker, SquadIndex);
			return;
		}
	}
}

void ATerWalkerPatrolZone::HandleCargoDropped(UTerDropshipComponent* Dropship)
{
	if (!IsValid(Dropship) || !Squads.IsValidIndex(DropshipSquadIndex)) return;

	for (APawn* Enemy : Dropship->GetSpawnedCargoEnemies())
	{
		if (ATerWalkerCharacter* Walker = Cast<ATerWalkerCharacter>(Enemy))
		{
			AddMember(Walker, DropshipSquadIndex);
		}
	}
}

void ATerWalkerPatrolZone::UpdateSquadSleep()
{
	const APawn* Player = UGameplayStatics::GetPlayerPawn(this, 0);
	for (int32 SquadIndex = 0; SquadIndex < Squads.Num(); ++SquadIndex)
	{
		bool bShouldSleep = false;
		if (IsValid(Player) && !GetSquadTarget(SquadIndex))
		{
			double MinDistSq = TNumericLimits<double>::Max();
			for (const ATerWalkerCharacter* Member : Squads[SquadIndex].Members)
			{
				if (IsMemberAlive(Member)) MinDistSq = FMath::Min(MinDistSq, FVector::DistSquared(Member->GetActorLocation(), Player->GetActorLocation()));
			}
			const float Threshold = Squads[SquadIndex].bSleeping ? WakeDistance : SleepDistance;
			bShouldSleep = MinDistSq > FMath::Square(static_cast<double>(Threshold));
		}
		SetSquadSleeping(SquadIndex, bShouldSleep);
	}
}

void ATerWalkerPatrolZone::SetSquadSleeping(const int32 SquadIndex, const bool bSleeping)
{
	if (!Squads.IsValidIndex(SquadIndex)) return;
	const bool bChanged = Squads[SquadIndex].bSleeping != bSleeping;
	if (!bChanged && !bSleeping) return;
	Squads[SquadIndex].bSleeping = bSleeping;
	for (ATerWalkerCharacter* Member : Squads[SquadIndex].Members)
	{
		ATerWalkerAIController* Controller = IsValid(Member) ? Cast<ATerWalkerAIController>(Member->GetController()) : nullptr;
		// 슬립이 이어지는 동안에는 잠든 뒤 합류했거나 Idle 로 돌아오며 깨어난 평시 이동 멤버만 다시 재운다.
		if (Controller && (bChanged || Controller->IsIdleMovementActive()))
		{
			Controller->SetIdleMovementPaused(bSleeping);
		}
	}
	if (bChanged) OnSquadSleepChanged(SquadIndex, bSleeping);
}

// 평시 이동 중이면 새 소속(순찰 지휘 / 각자 배회)에 맞게 다시 시작한다.
void ATerWalkerPatrolZone::RestartIdleMovement(ATerWalkerCharacter* Walker)
{
	ATerWalkerAIController* Controller = IsValid(Walker) ? Cast<ATerWalkerAIController>(Walker->GetController()) : nullptr;
	if (!Controller || !Controller->IsIdleMovementActive()) return;
	Controller->StopIdleMovement();
	Controller->StartIdleMovement();
}

int32 ATerWalkerPatrolZone::FindSquadIndex(const ATerWalkerCharacter* Walker) const
{
	if (!Walker) return INDEX_NONE;
	for (int32 SquadIndex = 0; SquadIndex < Squads.Num(); ++SquadIndex)
	{
		if (Squads[SquadIndex].Members.Contains(Walker)) return SquadIndex;
	}
	return INDEX_NONE;
}

ATerCharacter* ATerWalkerPatrolZone::GetSquadTarget(const int32 SquadIndex) const
{
	if (!Squads.IsValidIndex(SquadIndex)) return nullptr;
	for (const ATerWalkerCharacter* Member : Squads[SquadIndex].Members)
	{
		const ATerWalkerAIController* Controller = IsMemberAlive(Member) ? Cast<ATerWalkerAIController>(Member->GetController()) : nullptr;
		if (Controller && IsValid(Controller->TargetPlayer)) return Controller->TargetPlayer;
	}
	return nullptr;
}

void ATerWalkerPatrolZone::NotifyMemberDetectedPlayer(ATerWalkerCharacter* Walker, ATerCharacter* Player)
{
	// 전파 중 다른 멤버가 합류하며 다시 불리는 것은 지금 반복이 처리한다.
	if (bPropagatingDetection || !IsValid(Player)) return;
	const int32 SquadIndex = FindSquadIndex(Walker);
	if (SquadIndex == INDEX_NONE) return;

	if (TerWalkerOptimization::IsEnabled())
	{
		for (ATerWalkerCharacter* Member : Squads[SquadIndex].Members)
		{
			if (Member != Walker && IsMemberAlive(Member)) PendingDetections.Emplace(Member, Player);
		}
		if (!PendingDetections.IsEmpty() && !GetWorldTimerManager().TimerExists(PendingDetectionTimerHandle))
		{
			PendingDetectionTimerHandle = GetWorldTimerManager().SetTimerForNextTick(this, &ThisClass::ProcessPendingDetection);
		}
		return;
	}

	TGuardValue<bool> Guard(bPropagatingDetection, true);
	const TArray<TObjectPtr<ATerWalkerCharacter>> Members = Squads[SquadIndex].Members;
	for (ATerWalkerCharacter* Member : Members)
	{
		if (Member != Walker && IsMemberAlive(Member)) Member->ForceDetectPlayer(Player);
	}
}

void ATerWalkerPatrolZone::ProcessPendingDetection()
{
	while (!PendingDetections.IsEmpty())
	{
		ATerWalkerCharacter* Member = PendingDetections[0].Key.Get();
		ATerCharacter* Player = PendingDetections[0].Value.Get();
		PendingDetections.RemoveAt(0);

		// 기다리는 동안 죽었거나, 스쿼드를 떠났거나, 스쿼드가 이미 놓쳤거나, 스스로 인식한 멤버는 건너뛴다.
		const int32 SquadIndex = FindSquadIndex(Member);
		if (!IsMemberAlive(Member) || !IsValid(Player) || SquadIndex == INDEX_NONE || GetSquadTarget(SquadIndex) != Player) continue;
		const ATerWalkerAIController* Controller = Cast<ATerWalkerAIController>(Member->GetController());
		if (Controller && Controller->TargetPlayer == Player) continue;

		TGuardValue<bool> Guard(bPropagatingDetection, true);
		Member->ForceDetectPlayer(Player);
		break;
	}
	if (!PendingDetections.IsEmpty())
	{
		PendingDetectionTimerHandle = GetWorldTimerManager().SetTimerForNextTick(this, &ThisClass::ProcessPendingDetection);
	}
}

bool ATerWalkerPatrolZone::IsSquadTrackingPlayer(const ATerWalkerCharacter* Walker, const ATerCharacter* Player) const
{
	const int32 SquadIndex = FindSquadIndex(Walker);
	if (SquadIndex == INDEX_NONE || !IsValid(Player)) return false;

	for (const ATerWalkerCharacter* Member : Squads[SquadIndex].Members)
	{
		if (Member == Walker || !IsMemberAlive(Member)) continue;
		const ATerWalkerAIController* Controller = Cast<ATerWalkerAIController>(Member->GetController());
		if (!Controller || Controller->TargetPlayer != Player) continue;

		const bool bInRange = FVector::DistSquared2D(Member->GetActorLocation(), Player->GetActorLocation()) <= FMath::Square(Member->GetPlayerLoseDistance());
		if (bInRange && Member->IsTargetWithinSightHeight(Player)) return true;
	}
	return false;
}

void ATerWalkerPatrolZone::NotifyMemberLostPlayer(ATerWalkerCharacter* Walker)
{
	const int32 SquadIndex = FindSquadIndex(Walker);
	if (SquadIndex == INDEX_NONE)
	{
		if (const ATerWalkerAIController* Controller = IsValid(Walker) ? Cast<ATerWalkerAIController>(Walker->GetController()) : nullptr)
		{
			Controller->SendAIEvent(TerEnemyNativeGameplayTags::Enemy_ReturnHomeRequested);
		}
		return;
	}

	for (ATerWalkerCharacter* Member : Squads[SquadIndex].Members)
	{
		const ATerWalkerAIController* Controller = IsMemberAlive(Member) ? Cast<ATerWalkerAIController>(Member->GetController()) : nullptr;
		if (Controller && (Member == Walker || IsValid(Controller->TargetPlayer)))
		{
			Controller->SendAIEvent(TerEnemyNativeGameplayTags::Enemy_ReturnHomeRequested);
		}
	}
}
