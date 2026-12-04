#include "Character/BodyPart/TerWingVfxNotify.h"

#include "Animation/AnimMontage.h"
#include "Character/BodyPart/TerWingActor.h"
#include "Components/SkeletalMeshComponent.h"
#include "NiagaraComponent.h"
#if WITH_EDITOR
#include "AssetRegistry/AssetRegistryModule.h"
#include "Character/BodyPart/TerWingFxPointComponent.h"
#include "Character/BodyPart/TerWingMotionData.h"
#include "Character/BodyPart/TerWingMurielAnimInstance.h"
#include "Engine/BlueprintGeneratedClass.h"
#include "Engine/SCS_Node.h"
#include "Engine/SimpleConstructionScript.h"
#include "Engine/World.h"
#include "NiagaraFunctionLibrary.h"
#include "NiagaraSystem.h"
#include "TimerManager.h"
#endif

namespace TerWingVfxNotify
{
	// the editor track shows the VFX name: "Wing VFX: Once.Burst"
	FString Name(const TCHAR* Kind, const FGameplayTag& VfxTag)
	{
		const FString Tag = VfxTag.GetTagName().ToString();
		const FString Prefix = TEXT("Ter.BodyParts.Wing.VFX.");
		return FString::Printf(TEXT("%s: %s"), Kind, VfxTag.IsValid() ? *(Tag.StartsWith(Prefix) ? Tag.RightChop(Prefix.Len()) : Tag) : TEXT("(none)"));
	}

	ATerWingActor* Wing(const USkeletalMeshComponent* MeshComp)
	{
		return Cast<ATerWingActor>(MeshComp ? MeshComp->GetOwner() : nullptr);
	}

#if WITH_EDITOR
	bool IsPreview(const USkeletalMeshComponent* MeshComp)
	{
		const UWorld* World = MeshComp ? MeshComp->GetWorld() : nullptr;
		return World && World->WorldType == EWorldType::EditorPreview;
	}

	// the wing motion data: the preview mesh's own wing AnimInstance, else the first wing motion data asset with a preview wing
	const UTerWingMotionData* FindData(const USkeletalMeshComponent* MeshComp)
	{
		if (const UTerWingMurielAnimInstance* Anim = Cast<UTerWingMurielAnimInstance>(MeshComp->GetAnimInstance()))
		{
			return &Anim->GetMotionData();
		}
		TArray<FAssetData> Assets;
		FAssetRegistryModule::GetRegistry().GetAssetsByClass(UTerWingMotionData::StaticClass()->GetClassPathName(), Assets);
		for (const FAssetData& Asset : Assets)
		{
			const UTerWingMotionData* Data = Cast<UTerWingMotionData>(Asset.GetAsset());
			if (Data && !Data->PreviewWingActor.IsNull())
			{
				return Data;
			}
		}
		return nullptr;
	}

	// spawns the tag's effects on the preview mesh where the preview wing BP's Fx Points sit (bone + offset, large/small)
	void SpawnPreview(USkeletalMeshComponent* MeshComp, const FGameplayTag& VfxTag, TArray<TWeakObjectPtr<UNiagaraComponent>>& Out)
	{
		const UTerWingMotionData* Data = FindData(MeshComp);
		const FTerWingVfx* Row = Data ? Data->Vfx.FindByPredicate([&VfxTag](const FTerWingVfx& V) { return V.Tag == VfxTag; }) : nullptr;
		const UBlueprintGeneratedClass* WingClass = Data ? Cast<UBlueprintGeneratedClass>(Data->PreviewWingActor.LoadSynchronous()) : nullptr;
		if (!Row || !WingClass)
		{
			return;
		}
		auto Load = [Row](const ETerWingVfxTarget Target) -> UNiagaraSystem*
		{
			const TSoftObjectPtr<UNiagaraSystem>* System = Row->Effects.Find(Target);
			return System && !System->IsNull() ? System->LoadSynchronous() : nullptr;
		};
		UNiagaraSystem* All = Load(ETerWingVfxTarget::All);
		UNiagaraSystem* Large = Load(ETerWingVfxTarget::LargeBlades);
		UNiagaraSystem* Small = Load(ETerWingVfxTarget::SmallBlades);
		for (const UBlueprintGeneratedClass* Class = WingClass; Class; Class = Cast<UBlueprintGeneratedClass>(Class->GetSuperClass()))
		{
			if (!Class->SimpleConstructionScript)
			{
				continue;
			}
			for (const USCS_Node* Node : Class->SimpleConstructionScript->GetAllNodes())
			{
				const UTerWingFxPointComponent* Point = Node ? Cast<UTerWingFxPointComponent>(Node->ComponentTemplate) : nullptr;
				if (!Point)
				{
					continue;
				}
				UNiagaraSystem* Specific = Point->bLargeBlade ? Large : Small;
				UNiagaraSystem* Template = Specific ? Specific : All;
				if (!Template)
				{
					continue;
				}
				const FTransform Offset = Point->GetRelativeTransform();
				if (UNiagaraComponent* P = UNiagaraFunctionLibrary::SpawnSystemAttached(Template, MeshComp, Node->AttachToName,
					Offset.GetLocation(), Offset.Rotator(), Offset.GetScale3D(), EAttachLocation::KeepRelativeOffset, /*bAutoDestroy*/ true,
					ENCPoolMethod::None))
				{
					Out.Add(P);
				}
			}
		}
	}
#endif
}

FString UTerWingVfxNotify::GetNotifyName_Implementation() const
{
	return TerWingVfxNotify::Name(TEXT("Wing VFX"), VfxTag);
}

void UTerWingVfxNotify::Notify(USkeletalMeshComponent* MeshComp, UAnimSequenceBase* Animation, const FAnimNotifyEventReference& EventReference)
{
	Super::Notify(MeshComp, Animation, EventReference);
	if (ATerWingActor* Wing = TerWingVfxNotify::Wing(MeshComp))
	{
		Wing->PlayNotifyVfx(VfxTag, Cast<UAnimMontage>(Animation), bStopWithMontage);
		return;
	}
#if WITH_EDITOR
	if (!TerWingVfxNotify::IsPreview(MeshComp))
	{
		return;
	}
	if (VfxTag == TerWingTags::VFX_Off)
	{
		// preview: clear every effect on the preview mesh at once
		TArray<USceneComponent*> Children;
		MeshComp->GetChildrenComponents(false, Children);
		for (USceneComponent* Child : Children)
		{
			if (UNiagaraComponent* P = Cast<UNiagaraComponent>(Child))
			{
				P->DeactivateImmediate();
			}
		}
		return;
	}
	TArray<TWeakObjectPtr<UNiagaraComponent>> Spawned;
	TerWingVfxNotify::SpawnPreview(MeshComp, VfxTag, Spawned);
	UWorld* World = MeshComp->GetWorld();
	if (!ATerWingActor::IsLoopVfx(VfxTag) || Spawned.IsEmpty() || !World)
	{
		return;  // one-shots end by themselves
	}
	// a Loop would stay in the preview scene: turn it off where the animation ends
	const FAnimNotifyEvent* Event = EventReference.GetNotify();
	const float Remaining = Animation ? Animation->GetPlayLength() - (Event ? Event->GetTriggerTime() : 0.f) : 0.f;
	FTimerHandle Handle;
	World->GetTimerManager().SetTimer(Handle, FTimerDelegate::CreateLambda([Spawned]()
	{
		for (const TWeakObjectPtr<UNiagaraComponent>& Weak : Spawned)
		{
			if (UNiagaraComponent* P = Weak.Get(); IsValid(P))
			{
				P->Deactivate();
			}
		}
	}), FMath::Max(Remaining, 0.1f), false);
#endif
}
