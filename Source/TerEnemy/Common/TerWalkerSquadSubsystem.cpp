#include "TerWalkerSquadSubsystem.h"
#include "EngineUtils.h"
#include "Character/TerWalkerCharacter.h"
#include "Character/TerCharacter.h"
#include "GameFramework/GameplayMessageSubsystem.h"
#include "Combat/TerCombatGameplayTags.h"
#include "Combat/TerEnemyCombatComponent.h"
#include "Combat/Message/TerEnemyPlayerDetectedMessage.h"
#include "AbilitySystemComponent.h"

void UTerWalkerSquadSubsystem::OnWorldBeginPlay(UWorld& InWorld)
{
	Super::OnWorldBeginPlay(InWorld);
	
	InitSquad();
}

void UTerWalkerSquadSubsystem::InitSquad()
{
	TArray<TObjectPtr<ATerWalkerCharacter>> Enemies;
	for (TActorIterator<ATerWalkerCharacter> It(GetWorld()); It; ++It)
	{
		if (IsValid(*It) && It->ShouldJoinSquad()) Enemies.Add(*It);
	}
	
	TArray<bool> bAssigned;
	bAssigned.Init(false, Enemies.Num());
	
	constexpr float SquadRadiusSq = FMath::Square(500.f);
	int32 sz = Enemies.Num();
	for (int32 i = 0; i < sz; ++i)
	{
		if (bAssigned[i]) continue;
		
		ATerWalkerCharacter* iEnemy = Enemies[i];
		FEnemySqaud NewSqard;
		NewSqard.Members.Add(iEnemy);
		int32 SquadIndex = Squads.Num();
		EnemyToSquadIndex.Add(iEnemy, SquadIndex);
		bAssigned[i] = true;
		
		for (int32 k = 0; k < sz; ++k)
		{
			if (i == k || bAssigned[k]) continue;
			
			ATerWalkerCharacter* kEnemy = Enemies[k];
			const float DistSq = FVector::DistSquared(iEnemy->GetActorLocation(), kEnemy->GetActorLocation());
			if (DistSq <= SquadRadiusSq)
			{
				NewSqard.Members.Add(kEnemy);
				EnemyToSquadIndex.Add(kEnemy, SquadIndex);
				bAssigned[k] = true;
			}
		}
		
		Squads.Add(MoveTemp(NewSqard));
	}
}

void UTerWalkerSquadSubsystem::ReportPlayerDetected(ATerWalkerCharacter* Reporter, ATerCharacter* Player)
{
	if (!IsValid(Reporter) || !Reporter->HasAuthority() || !IsValid(Player) || !Reporter->CombatComponent || Reporter->CombatComponent->IsDead()) return;
	const auto* PlayerASC = Player->GetAbilitySystemComponent();
	if (PlayerASC && PlayerASC->HasMatchingGameplayTag(TerCombatGameplayTags::State_Dead)) return;
	
	const int32* SquadIndex = EnemyToSquadIndex.Find(Reporter);
	if (!SquadIndex || !Squads.IsValidIndex(*SquadIndex))
	{
		if (Reporter->TargetPlayer == Player) return;
		Reporter->OnSquadEngaged(Player);
	}
	else
	{
		FEnemySqaud& Squad = Squads[*SquadIndex];
		if (Squad.bPlayerDiscovered)
		{
			// 스쿼드 발견 알림과 개별 Walker의 재교전을 분리한다.
			// 이미 플레이어를 발견한 스쿼드에서도 타깃을 잃은 개체는 복구하기 위함.
			if (Reporter->TargetPlayer != Player) Reporter->OnSquadEngaged(Player);
			return;
		}
		Squad.bPlayerDiscovered = true;
		for (ATerWalkerCharacter* Enemy : Squad.Members)
		{
			if (!IsValid(Player) || (PlayerASC && PlayerASC->HasMatchingGameplayTag(TerCombatGameplayTags::State_Dead))) break;
			if (IsValid(Enemy) && Enemy->CombatComponent && !Enemy->CombatComponent->IsDead()) Enemy->OnSquadEngaged(Player);
		}
	}
	
	if (!IsValid(Reporter)) return;
	const FTerEnemyPlayerDetectedMessage Message = {Reporter};
	
	UGameplayMessageSubsystem::Get(GetWorld()).BroadcastMessage(TerCombatGameplayTags::Event_PlayerDetected, Message);
}

