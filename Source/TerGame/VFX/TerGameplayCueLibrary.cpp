#include "VFX/TerGameplayCueLibrary.h"

#include "AbilitySystemBlueprintLibrary.h"
#include "Components/SkeletalMeshComponent.h"
#include "GameplayCueNotify_Static.h"

FGameplayEffectContext* FTerPunchExplosionCueContext::Duplicate() const
{
	FTerPunchExplosionCueContext* Copy = new FTerPunchExplosionCueContext();
	*Copy = *this;
	if (const FHitResult* Hit = GetHitResult()) { Copy->AddHitResult(*Hit, true); }
	return Copy;
}

bool FTerPunchExplosionCueContext::NetSerialize(FArchive& Ar, UPackageMap* Map, bool& bOutSuccess)
{
	bool bParentSuccess = false;
	FGameplayEffectContext::NetSerialize(Ar, Map, bParentSuccess);
	bool bBoxSuccess = false;
	BoxSize.NetSerialize(Ar, Map, bBoxSuccess);
	bOutSuccess = bParentSuccess && bBoxSuccess;
	return true;
}

bool UTerGameplayCueLibrary::GetExplosionBoxSize(const FGameplayCueParameters& Parameters, FVector& BoxSize)
{
	BoxSize = FVector::ZeroVector;
	const FGameplayEffectContext* Context = Parameters.EffectContext.Get();
	if (!Context || !Context->GetScriptStruct()->IsChildOf(FTerPunchExplosionCueContext::StaticStruct())) { return false; }
	BoxSize = static_cast<const FTerPunchExplosionCueContext*>(Context)->BoxSize;
	return !BoxSize.ContainsNaN() && BoxSize.GetMin() > 0.0;
}

USkeletalMeshComponent* UTerGameplayCueLibrary::ResolveCueMesh(AActor* Target, const FGameplayCueParameters& Parameters)
{
	if (USkeletalMeshComponent* Mesh = Cast<USkeletalMeshComponent>(Parameters.TargetAttachComponent.Get())) { return Mesh; }
	return Target ? Target->FindComponentByClass<USkeletalMeshComponent>() : nullptr;
}

void UTerAnimNotify_GameplayCuePreview::Notify(USkeletalMeshComponent* MeshComp, UAnimSequenceBase* Animation,
	const FAnimNotifyEventReference& EventReference)
{
	Super::Notify(MeshComp, Animation, EventReference);
	if (!MeshComp || !MeshComp->GetOwner() || !CueClass
		|| UAbilitySystemBlueprintLibrary::GetAbilitySystemComponent(MeshComp->GetOwner())) { return; }
	FGameplayCueParameters Parameters;
	Parameters.Location = MeshComp->GetComponentLocation();
	Parameters.Normal = MeshComp->GetForwardVector();
	Parameters.TargetAttachComponent = MeshComp;
	CueClass->GetDefaultObject<UGameplayCueNotify_Static>()->HandleGameplayCue(
		MeshComp->GetOwner(), EGameplayCueEvent::Executed, Parameters);
}
