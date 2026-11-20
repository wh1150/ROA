#include "TerWalkerSquadSubsystem.h"
#include "Character/TerWalkerCharacter.h"
#include "Character/TerCharacter.h"
#include "GameFramework/GameplayMessageSubsystem.h"
#include "Combat/TerCombatGameplayTags.h"
#include "Combat/Message/TerEnemyPlayerDetectedMessage.h"
#include "Engine/GameViewportClient.h"
#include "Engine/LocalPlayer.h"
#include "GameFramework/PlayerController.h"
#include "SceneView.h"
#include "Character/TerMeleeWalkerCharacter.h"
#include "Data/TerEnemyAttributeSet.h"
#include "Common/TerWalkerSquadConfig.h"
#include "Common/TerWalkerSquadSettings.h"

void UTerWalkerSquadSubsystem::OnWorldBeginPlay(UWorld& InWorld)
{
	Super::OnWorldBeginPlay(InWorld);

	const UTerWalkerSquadSettings* Settings = GetDefault<UTerWalkerSquadSettings>();
	SquadConfig = Settings->SquadConfig.LoadSynchronous();

	if (!IsValid(SquadConfig))
	{
		UE_LOG(LogTemp, Warning, TEXT("Walker Squad Config is not assigned or could not be loaded. Using the default attack permission limit."));
	}
}

void UTerWalkerSquadSubsystem::JoinSquad(ATerWalkerCharacter* Walker, ATerCharacter* Player)
{
	// Melee walker만 스쿼드 등록.
	if (!IsValid(Walker) || !IsValid(Player)) return;
	
	// 중복 검사
	for (auto& Member : Squad)
	{
		if (Member.Walker == Walker) return;
	}
	
	if (Walker->OnSquadJoined(Player))
	{
		// Melee walker 만 스쿼드에 추가.
		if (Cast<ATerMeleeWalkerCharacter>(Walker))
		{
			Squad.Add({false, Walker});
			QueueAttackPermissionGrant();		
		}
		
		// 플레이어 발견 이벤트 브로드캐스트
		FTerEnemyPlayerDetectedMessage Message;
		Message.DiscovererCharacter = Walker;
		Message.TargetPlayer = Player;
		UGameplayMessageSubsystem::Get(GetWorld()).BroadcastMessage(TerCombatGameplayTags::Event_PlayerDetected, Message);
	}
}

void UTerWalkerSquadSubsystem::LeaveSquad(ATerWalkerCharacter* Walker)
{
	if (!IsValid(Walker)) return;
	
	const int32 Index = Squad.IndexOfByPredicate([Walker](const FSqaud& Member)
	{
		return Member.Walker == Walker;
	});
	if (Index == INDEX_NONE) return;
	
	const bool bHadAttackPermission = Squad[Index].bHasAttackPermission;
	Squad.RemoveAtSwap(Index, EAllowShrinking::No);

	if (bHadAttackPermission)
	{
		--ActiveAttackPermissionCount;
	}

	QueueAttackPermissionGrant();
}

void UTerWalkerSquadSubsystem::GrantAvailableAttackPermissions()
{
	// 무효 멤버 제거
	TArray<int32> NeedRemoveIndexArray;
	int32 SquadNum = Squad.Num();
	for (int32 Index = SquadNum - 1; Index >= 0; --Index)
	{
		FSqaud& CurrentMember = Squad[Index];
		if (!IsValid(CurrentMember.Walker) || !IsValid(CurrentMember.Walker->AttributeSet))
		{
			if (CurrentMember.bHasAttackPermission == true)
			{
				--ActiveAttackPermissionCount;
			}
			NeedRemoveIndexArray.Add(Index);
		}
	}
	for (auto& Index : NeedRemoveIndexArray)
	{
		Squad.RemoveAtSwap(Index, EAllowShrinking::No);
	}
	
	// 최대 공격권 수 업데이트
	UpdateMaxAttackPermissionCount();
	
	if (ActiveAttackPermissionCount >= MaxAttackPermissionCount) return;
	
	// 유효한 walker에 대해서만 저장, 카메라 투영 데이터 저장. 아래 반복문에서 여러 번 사용을 위함.
	TArray<bool> IsWalkerOnPlayerScreenArray;
	SquadNum = Squad.Num();
	IsWalkerOnPlayerScreenArray.SetNum(SquadNum);
	for (int32 Index = 0; Index < SquadNum; ++Index)
	{
		FSqaud& CurrentMember = Squad[Index];
		IsWalkerOnPlayerScreenArray[Index] = IsWalkerOnPlayerScreen(CurrentMember.Walker);
	}

	const double Now = GetWorld()->GetTimeSeconds();
	while (ActiveAttackPermissionCount < MaxAttackPermissionCount)
	{
		double PriorityScoreOnScreen = -1.f;
		double PriorityScoreOutScreen = -1.f;
		int32 HighestPriorityIndexOnScreen = -1;
		int32 HighestPriorityIndexOutScreen = -1;
		for (int32 Index = 0; Index < SquadNum; ++Index)
		{
			FSqaud& CurrentMember = Squad[Index];
			if (CurrentMember.bHasAttackPermission == true) continue;
			
			UTerEnemyAttributeSet* WalkerAttributeSet = CurrentMember.Walker->AttributeSet;
			const float Health = WalkerAttributeSet->GetHealth();
			const float MaxHealth = WalkerAttributeSet->GetMaxHealth();
			if (Health <= 0.f || MaxHealth <= 0.f) continue;
			
			// 남은 체력이 낮을 수록, 공격 마치고 대기한 시간이 길 수록 우선순위 높음. 체력에 가중치 85% 설정됨.
			const double HealthRatio = FMath::Clamp(Health / MaxHealth, 0.0, 1.0);
			const double WaitScore = FMath::Clamp((Now - CurrentMember.Walker->LastAttackEndTime) / 8.0, 0.0, 1.0);
			const double CurrentPriorityScore = 0.85 * (1.0 - HealthRatio) + 0.15 * WaitScore;
			if (IsWalkerOnPlayerScreenArray[Index])
			{
				if (PriorityScoreOnScreen < CurrentPriorityScore)
				{
					PriorityScoreOnScreen = CurrentPriorityScore;
					HighestPriorityIndexOnScreen = Index;
				}
			}
			else
			{
				if (PriorityScoreOutScreen < CurrentPriorityScore)
				{
					PriorityScoreOutScreen = CurrentPriorityScore;
					HighestPriorityIndexOutScreen = Index;
				}
			}
		}
		
		if (HighestPriorityIndexOnScreen != -1)
		{
			Squad[HighestPriorityIndexOnScreen].bHasAttackPermission = true;
			++ActiveAttackPermissionCount;	
		}
		else if (HighestPriorityIndexOutScreen != -1)
		{
			Squad[HighestPriorityIndexOutScreen].bHasAttackPermission = true;
			++ActiveAttackPermissionCount;	
		}
		else return;
	}
}

void UTerWalkerSquadSubsystem::ReleaseAttackPermission(ATerWalkerCharacter* Walker)
{
	if (!IsValid(Walker)) return;
	
	for (auto& Member : Squad)
	{
		if (Member.Walker == Walker)
		{
			if (Member.bHasAttackPermission == true)
			{
				Member.bHasAttackPermission = false;
				--ActiveAttackPermissionCount;
				QueueAttackPermissionGrant();
			}
			return;
		}
	}
}

bool UTerWalkerSquadSubsystem::HasAttackPermission(ATerWalkerCharacter* Walker)
{
	if (!IsValid(Walker)) return false;
	
	for (auto& Member : Squad)
	{
		if (Member.Walker == Walker)
		{
			return Member.bHasAttackPermission;
		}
	}
	
	return false;
}

// 최대 공격권 수 업데이트
void UTerWalkerSquadSubsystem::UpdateMaxAttackPermissionCount()
{
	if (!IsValid(SquadConfig)) return;

	const int32 MemberCount = Squad.Num();
	int32 SelectedThreshold = 0;
	int32 SelectedLimit = 0;

	for (const TPair<int32, int32>& Rule : SquadConfig->MaxAttackPermissionsBySquadSize)
	{
		if (Rule.Key < 1 || Rule.Value < 0) continue;
		if (Rule.Key > MemberCount || Rule.Key <= SelectedThreshold) continue;

		SelectedThreshold = Rule.Key;
		SelectedLimit = Rule.Value;
	}

	MaxAttackPermissionCount = FMath::Min(SelectedLimit, MemberCount);
}

// Walker가 플레이어 화면 내에 있는지 검사
bool UTerWalkerSquadSubsystem::IsWalkerOnPlayerScreen(const ATerWalkerCharacter* Walker) const
{
	const APlayerController* PlayerController = GetWorld()->GetFirstPlayerController();
	const ULocalPlayer* LocalPlayer = PlayerController ? PlayerController->GetLocalPlayer() : nullptr;
	FViewport* Viewport = LocalPlayer && LocalPlayer->ViewportClient ? LocalPlayer->ViewportClient->Viewport : nullptr;

	FSceneViewProjectionData ProjectionData;
	const bool bHasView = Viewport && LocalPlayer->GetProjectionData(Viewport, ProjectionData);
	const FIntRect ViewRect = bHasView ? ProjectionData.GetConstrainedViewRect() : FIntRect(0, 0, 0, 0);
	const FMatrix ViewProjection = bHasView ? ProjectionData.ComputeViewProjectionMatrix() : FMatrix::Identity;

	if (!bHasView) return false;

	FVector2D ScreenPosition;
	if (!FSceneView::ProjectWorldToScreen(Walker->GetActorLocation(), ViewRect, ViewProjection, ScreenPosition)) return false;

	return ScreenPosition.X >= ViewRect.Min.X && ScreenPosition.X < ViewRect.Max.X 
		&& ScreenPosition.Y >= ViewRect.Min.Y && ScreenPosition.Y < ViewRect.Max.Y;
}

// 공격권 부여 예약
void UTerWalkerSquadSubsystem::QueueAttackPermissionGrant()
{
	if (bAttackPermissionGrantQueued) return;

	bAttackPermissionGrantQueued = true;
	GetWorld()->GetTimerManager().SetTimerForNextTick(this, &ThisClass::FlushAttackPermissionGrant);
}

void UTerWalkerSquadSubsystem::FlushAttackPermissionGrant()
{
	bAttackPermissionGrantQueued = false;
	GrantAvailableAttackPermissions();
}