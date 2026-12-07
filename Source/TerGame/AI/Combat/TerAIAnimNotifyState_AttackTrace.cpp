#include "AI/Combat/TerAIAnimNotifyState_AttackTrace.h"

#include "AI/Combat/TerAIAttackTraceComponent.h"
#include "AI/Combat/TerAIAttackTraceData.h"
#include "Components/SkeletalMeshComponent.h"
#include "DrawDebugHelpers.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"

UAIAnimNotifyState_AttackTrace::UAIAnimNotifyState_AttackTrace()
{
#if WITH_EDITORONLY_DATA
	bShouldFireInEditor = true;
#endif
}

FString UAIAnimNotifyState_AttackTrace::GetNotifyName_Implementation() const
{
	return AttackTag.IsValid()
		? FString::Printf(TEXT("AI Attack Trace (%s)"), *AttackTag.GetTagName().ToString())
		: FString(TEXT("AI Attack Trace"));
}

UAIAttackTraceComponent* UAIAnimNotifyState_AttackTrace::FindTraceComponent(USkeletalMeshComponent* MeshComp) const
{
	AActor* Owner = MeshComp ? MeshComp->GetOwner() : nullptr;
	return Owner ? Owner->FindComponentByClass<UAIAttackTraceComponent>() : nullptr;
}

void UAIAnimNotifyState_AttackTrace::NotifyBegin(USkeletalMeshComponent* MeshComp,
	UAnimSequenceBase* Animation, float TotalDuration, const FAnimNotifyEventReference& EventReference)
{
	UWorld* World = MeshComp ? MeshComp->GetWorld() : nullptr;
	if (!World || !World->IsGameWorld())
	{
		DrawPreview(MeshComp);
		return;
	}
	if (UAIAttackTraceComponent* Component = FindTraceComponent(MeshComp))
	{
		if (!Component->IsTracing())
		{
			if (Component->bUseNotifyDebug) { Component->bShowDebug = bShowDebug; }
			Component->StartTraceFromNotify(this, MeshComp, Animation, EventReference);
		}
	}
}

void UAIAnimNotifyState_AttackTrace::NotifyTick(USkeletalMeshComponent* MeshComp,
	UAnimSequenceBase* Animation, float FrameDeltaTime, const FAnimNotifyEventReference& EventReference)
{
	UWorld* World = MeshComp ? MeshComp->GetWorld() : nullptr;
	if (!World || !World->IsGameWorld())
	{
		DrawPreview(MeshComp);
		return;
	}
	if (UAIAttackTraceComponent* Component = FindTraceComponent(MeshComp))
	{
		Component->UpdateTraceFromNotify(this, MeshComp, Animation, EventReference);
	}
}

void UAIAnimNotifyState_AttackTrace::NotifyEnd(USkeletalMeshComponent* MeshComp,
	UAnimSequenceBase* Animation, const FAnimNotifyEventReference& EventReference)
{
	UWorld* World = MeshComp ? MeshComp->GetWorld() : nullptr;
	if (World && World->IsGameWorld())
	{
		if (UAIAttackTraceComponent* Component = FindTraceComponent(MeshComp))
		{
			Component->EndTraceFromNotify(this, EventReference);
		}
	}
}

void UAIAnimNotifyState_AttackTrace::DrawPreview(USkeletalMeshComponent* MeshComp) const
{
#if WITH_EDITOR && ENABLE_DRAW_DEBUG
	if (!bShowDebug || !MeshComp || !MeshComp->GetWorld() || !TraceData ||
		!TraceData->IsTraceConfigurationValid() || BaseOffset.ContainsNaN() || TipOffset.ContainsNaN())
	{
		return;
	}
	USceneComponent* Mesh = MeshComp;
	if (!TraceData->MeshComponentName.IsNone())
	{
		Mesh = nullptr;
		if (AActor* Owner = MeshComp->GetOwner())
		{
			TInlineComponentArray<USceneComponent*> Components(Owner);
			for (USceneComponent* Component : Components)
			{
				if (Component->GetFName() == TraceData->MeshComponentName)
				{
					Mesh = Component;
					break;
				}
			}
		}
	}
	if (!Mesh)
	{
		return;
	}
	Mesh->UpdateComponentToWorld();
	for (const FAIAttackTracePart& Part : TraceData->Parts)
	{
		if (!Mesh->DoesSocketExist(Part.BaseSocket)) { continue; }
		const FTransform BaseTransform = Mesh->GetSocketTransform(Part.BaseSocket, RTS_World);
		const FVector Base = BaseTransform.TransformPosition(Part.BaseOffset + BaseOffset);
		if (Base.ContainsNaN()) { continue; }
		if (Part.Shape == EAIAttackTraceShape::Box)
		{
			const FQuat Rotation = (BaseTransform.GetRotation() * Part.BoxRotation.Quaternion()).GetNormalized();
			if (!Rotation.ContainsNaN())
			{
				DrawDebugBox(MeshComp->GetWorld(), Base, Part.BoxHalfExtent, Rotation, FColor::Green, false, 0.1f);
			}
			continue;
		}
		if (Part.Shape == EAIAttackTraceShape::Sector)
		{
			const AActor* Owner = Mesh->GetOwner();
			const FQuat Rotation = FRotator(0.0, Owner ? Owner->GetActorRotation().Yaw : Mesh->GetComponentRotation().Yaw, 0.0).Quaternion();
			Part.DrawDebugSector(MeshComp->GetWorld(), Base, Rotation, FColor::Green, 0.1f);
			continue;
		}
		FVector Tip = Base;
		if (Part.SampleCount > 1)
		{
			if (!Mesh->DoesSocketExist(Part.TipSocket)) { continue; }
			const FTransform TipTransform = Part.BaseSocket == Part.TipSocket
				? BaseTransform : Mesh->GetSocketTransform(Part.TipSocket, RTS_World);
			Tip = TipTransform.TransformPosition(Part.TipOffset + TipOffset);
			if (Tip.ContainsNaN()) { continue; }
		}
		for (int32 Index = 0; Index < Part.SampleCount; ++Index)
		{
			const float Alpha = Part.SampleCount > 1 ? float(Index) / (Part.SampleCount - 1) : 0.0f;
			DrawDebugSphere(MeshComp->GetWorld(), FMath::Lerp(Base, Tip, Alpha), Part.TraceRadius,
				12, FColor::Green, false, 0.1f);
		}
	}
#endif
}

#if WITH_EDITOR
#include "Misc/DataValidation.h"

EDataValidationResult UAIAnimNotifyState_AttackTrace::IsDataValid(FDataValidationContext& Context) const
{
	const EDataValidationResult SuperResult = Super::IsDataValid(Context);
	if (!TraceData || !TraceData->IsTraceConfigurationValid())
	{
		Context.AddError(NSLOCTEXT("AIAttackTrace", "NotifyProfile", "Specify a valid AI attack trace profile."));
	}
	if (BaseOffset.ContainsNaN() || TipOffset.ContainsNaN())
	{
		Context.AddError(NSLOCTEXT("AIAttackTrace", "NotifyOffsets", "Trace offsets must be finite."));
	}
	return Context.GetNumErrors() > 0 || SuperResult == EDataValidationResult::Invalid
		? EDataValidationResult::Invalid : EDataValidationResult::Valid;
}
#endif
