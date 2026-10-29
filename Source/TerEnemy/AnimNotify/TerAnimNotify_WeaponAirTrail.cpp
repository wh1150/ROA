#include "AnimNotify/TerAnimNotify_WeaponAirTrail.h"
#include "Common/TerWeaponAirTrailComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "NiagaraSystem.h"
#include "Animation/AnimInstance.h"
#include "Animation/AnimMontage.h"
#include "Animation/AnimNotifyQueue.h"
#include "Animation/AnimTypes.h"

FString UTerAnimNotify_WeaponAirTrail::GetNotifyName_Implementation() const
{
	return TEXT("Weapon Air Trail");
}

UTerWeaponAirTrailComponent* UTerAnimNotify_WeaponAirTrail::FindTrailComponent(USkeletalMeshComponent* MeshComp, bool bCreateForPreview) const
{
	if (!IsValid(MeshComp)) return nullptr;

	UWorld* World = MeshComp->GetWorld();
	AActor* Owner = MeshComp->GetOwner();

	if (!World || !IsValid(Owner)) return nullptr;

	if (World->IsGameWorld())
	{
		return Owner->FindComponentByClass<UTerWeaponAirTrailComponent>();
	}

	// 몽타주 미리보기용 추가 코드.
#if WITH_EDITOR
	if (World->WorldType != EWorldType::EditorPreview) return nullptr;

	UTerWeaponAirTrailComponent* Component = Owner->FindComponentByClass<UTerWeaponAirTrailComponent>();

	// Tick과 End에서는 기존 컴포넌트만 찾는다.
	if (!bCreateForPreview) return Component;
	if (!IsValid(NiagaraSystem)) return nullptr;

	if (!Component)
	{
		Component = NewObject<UTerWeaponAirTrailComponent>(Owner, NAME_None, RF_Transient);
		Component->RegisterComponent();
	}
	
	Component->SourceMeshComponentName = NAME_None;
	Component->BaseSocketName = PreviewBaseSocketName;
	Component->TipSocketName = PreviewTipSocketName;
	Component->WidthScale = PreviewWidthScale;

	return Component;
#else
	return nullptr;
#endif
}

void UTerAnimNotify_WeaponAirTrail::NotifyBegin(USkeletalMeshComponent* MeshComp, UAnimSequenceBase* Animation, float TotalDuration, const FAnimNotifyEventReference& EventReference)
{
	Super::NotifyBegin(MeshComp, Animation, TotalDuration, EventReference);

	if (UTerWeaponAirTrailComponent* Component = FindTrailComponent(MeshComp, true))
	{
		Component->BeginTrail(MeshComp, this, NiagaraSystem);
	}
}

void UTerAnimNotify_WeaponAirTrail::NotifyTick(USkeletalMeshComponent* MeshComp, UAnimSequenceBase* Animation, float FrameDeltaTime, const FAnimNotifyEventReference& EventReference)
{
	Super::NotifyTick(MeshComp, Animation, FrameDeltaTime, EventReference);

	UTerWeaponAirTrailComponent* Component = FindTrailComponent(MeshComp);
	if (!Component) return;

	const UAnimMontage* Montage = Cast<UAnimMontage>(Animation);
	UAnimInstance* AnimInstance = MeshComp->GetAnimInstance();
	const FAnimNotifyEvent* NotifyEvent = EventReference.GetNotify();

	if (!Montage || !AnimInstance || !NotifyEvent) return;

	const float NotifyStartTime = NotifyEvent->GetTriggerTime();
	const float NotifyDuration = FMath::Max(NotifyEvent->GetDuration(), 0.0001f);
	const float MontagePosition = AnimInstance->Montage_GetPosition(Montage);
	const float TrailProgress = FMath::Clamp((MontagePosition - NotifyStartTime) / NotifyDuration, 0.0f, 1.0f);

	Component->UpdateTrail(this, TrailProgress);
}

void UTerAnimNotify_WeaponAirTrail::NotifyEnd(USkeletalMeshComponent* MeshComp, UAnimSequenceBase* Animation, const FAnimNotifyEventReference& EventReference)
{
	if (UTerWeaponAirTrailComponent* Component = FindTrailComponent(MeshComp))
	{
		Component->EndTrail(this);
	}

	Super::NotifyEnd(MeshComp, Animation, EventReference);
}