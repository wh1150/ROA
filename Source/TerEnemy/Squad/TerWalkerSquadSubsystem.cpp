#include "TerWalkerSquadSubsystem.h"
#include "Character/TerWalkerCharacter.h"
#include "Character/TerCharacter.h"
#include "GameFramework/GameplayMessageSubsystem.h"
#include "Combat/TerCombatGameplayTags.h"
#include "Combat/Message/TerEnemyPlayerDetectedMessage.h"
#include "Engine/GameViewportClient.h"
#include "Engine/LocalPlayer.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "SceneView.h"
#include "TimerManager.h"
#include "Data/TerEnemyAttributeSet.h"
#include "TerWalkerSquadConfig.h"
#include "TerWalkerSquadSettings.h"
#include "Patrol/TerWalkerPatrolZone.h"

void UTerWalkerSquadSubsystem::JoinSquad(ATerWalkerCharacter* Walker, ATerCharacter* Player)
{
	if (!IsValid(Walker) || !IsValid(Player)) return;
	UWorld* World = Walker->GetWorld();
	if (!World) return;

	const TArray<UTerWalkerSquadSubsystem*> Squads = World->GetSubsystemArrayCopy<UTerWalkerSquadSubsystem>();

	// 중복 검사
	for (const UTerWalkerSquadSubsystem* Squad : Squads)
	{
		if (Squad->IsMember(Walker)) return;
	}

	if (Walker->OnSquadJoined(Player))
	{
		// walker 종류를 받는 스쿼드에만 추가.
		for (UTerWalkerSquadSubsystem* Squad : Squads)
		{
			if (Squad->CanAccept(Walker)) Squad->AddMember(Walker);
		}

		// 플레이어 발견 이벤트 브로드캐스트
		FTerEnemyPlayerDetectedMessage Message;
		Message.DiscovererCharacter = Walker;
		Message.TargetPlayer = Player;
		UGameplayMessageSubsystem::Get(World).BroadcastMessage(TerCombatGameplayTags::Event_PlayerDetected, Message);

		// 순찰 스쿼드는 한 명이 발견하면 전원이 인식한다.
		if (ATerWalkerPatrolZone* Zone = Walker->GetPatrolZone())
		{
			Zone->NotifyMemberDetectedPlayer(Walker, Player);
		}
	}
}

void UTerWalkerSquadSubsystem::LeaveSquad(ATerWalkerCharacter* Walker)
{
	if (!IsValid(Walker)) return;
	UWorld* World = Walker->GetWorld();
	if (!World) return;

	for (UTerWalkerSquadSubsystem* Squad : World->GetSubsystemArrayCopy<UTerWalkerSquadSubsystem>())
	{
		Squad->RemoveMember(Walker);
	}
}

void UTerWalkerSquadSubsystem::OnWorldBeginPlay(UWorld& InWorld)
{
	Super::OnWorldBeginPlay(InWorld);

	const UTerWalkerSquadSettings* Settings = GetDefault<UTerWalkerSquadSettings>();
	SquadConfig = Settings->SquadConfig.LoadSynchronous();

	if (!IsValid(SquadConfig))
	{
		UE_LOG(LogTemp, Warning, TEXT("%s: Walker Squad Config is not assigned or could not be loaded. Using default squad values."), *GetClass()->GetName());
	}
}

void UTerWalkerSquadSubsystem::Deinitialize()
{
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearAllTimersForObject(this);
	}
	bReevaluateQueued = false;

	if (!Members.IsEmpty())
	{
		Members.Reset();
		OnSquadEnd();
	}

	Super::Deinitialize();
}

bool UTerWalkerSquadSubsystem::IsMember(const ATerWalkerCharacter* Walker) const
{
	return Walker && Members.Contains(Walker);
}

void UTerWalkerSquadSubsystem::AddMember(ATerWalkerCharacter* Walker)
{
	if (!IsValid(Walker) || Members.Contains(Walker)) return;

	const bool bSquadBegin = Members.IsEmpty();
	Members.Add(Walker);
	if (bSquadBegin) OnSquadBegin(Walker);
	OnMemberAdded(Walker);
}

void UTerWalkerSquadSubsystem::RemoveMember(ATerWalkerCharacter* Walker)
{
	const int32 Index = Members.IndexOfByKey(Walker);
	if (Index != INDEX_NONE) RemoveMemberAt(Index);
}

void UTerWalkerSquadSubsystem::RemoveMemberAt(int32 Index)
{
	ATerWalkerCharacter* Walker = Members[Index];
	Members.RemoveAtSwap(Index, EAllowShrinking::No);
	OnMemberRemoved(Walker);
	if (Members.IsEmpty()) OnSquadEnd();
}

// 무효 멤버 제거
void UTerWalkerSquadSubsystem::RemoveInvalidMembers()
{
	for (int32 Index = Members.Num() - 1; Index >= 0; --Index)
	{
		const ATerWalkerCharacter* Walker = Members[Index];
		if (!IsValid(Walker) || !IsValid(Walker->AttributeSet))
		{
			RemoveMemberAt(Index);
		}
	}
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

// 재평가 예약. 같은 틱의 여러 요청은 한 번으로 합친다.
void UTerWalkerSquadSubsystem::QueueReevaluate()
{
	if (bReevaluateQueued) return;

	bReevaluateQueued = true;
	GetWorld()->GetTimerManager().SetTimerForNextTick(this, &ThisClass::FlushReevaluate);
}

void UTerWalkerSquadSubsystem::FlushReevaluate()
{
	// Reevaluate 안에서 무효 멤버 정리로 들어오는 재예약은 무시한다. 이번 Reevaluate가 이미 반영한다.
	Reevaluate();
	bReevaluateQueued = false;
}
