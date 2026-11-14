#include "Boss/TerBossGunFireNotifyState.h"

#include "Components/SkeletalMeshComponent.h"
#include "GameFramework/Actor.h"

namespace BossGunFireNotifyPrivate
{
	UBossGunComponent* FindGun(const USkeletalMeshComponent* MeshComp)
	{
		// 에디터 미리보기 액터에는 총 컴포넌트가 없어 아무것도 하지 않는다.
		const AActor* Owner = MeshComp ? MeshComp->GetOwner() : nullptr;
		return Owner ? Owner->FindComponentByClass<UBossGunComponent>() : nullptr;
	}
}

void UBossGunFireNotifyState::NotifyBegin(USkeletalMeshComponent* MeshComp, UAnimSequenceBase* Animation, float TotalDuration,
	const FAnimNotifyEventReference& EventReference)
{
	Super::NotifyBegin(MeshComp, Animation, TotalDuration, EventReference);
	if (UBossGunComponent* Gun = BossGunFireNotifyPrivate::FindGun(MeshComp)) { Gun->StartFiring(Settings, TotalDuration, this); }
}

void UBossGunFireNotifyState::NotifyEnd(USkeletalMeshComponent* MeshComp, UAnimSequenceBase* Animation,
	const FAnimNotifyEventReference& EventReference)
{
	Super::NotifyEnd(MeshComp, Animation, EventReference);
	if (UBossGunComponent* Gun = BossGunFireNotifyPrivate::FindGun(MeshComp)) { Gun->StopFiringFrom(this); }
}

void UBossGunOverheatNotifyState::NotifyBegin(USkeletalMeshComponent* MeshComp, UAnimSequenceBase* Animation, float TotalDuration,
	const FAnimNotifyEventReference& EventReference)
{
	Super::NotifyBegin(MeshComp, Animation, TotalDuration, EventReference);
	if (UBossGunComponent* Gun = BossGunFireNotifyPrivate::FindGun(MeshComp)) { Gun->SetOverheated(true); }
}

void UBossGunOverheatNotifyState::NotifyEnd(USkeletalMeshComponent* MeshComp, UAnimSequenceBase* Animation,
	const FAnimNotifyEventReference& EventReference)
{
	Super::NotifyEnd(MeshComp, Animation, EventReference);
	if (UBossGunComponent* Gun = BossGunFireNotifyPrivate::FindGun(MeshComp)) { Gun->SetOverheated(false); }
}
