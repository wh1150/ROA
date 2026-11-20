#include "TerAnimNotifyState_AttackArea.h"

#include "Character/TerPresentationMesh.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "Player/Combat/Data/TerAttackDataVersion.h"
#include "Player/Component/TerCharacterMovementComponent.h"
#include "Serialization/Archive.h"
#include "TerAttackAreaComponent.h"
#include "UObject/PropertyPortFlags.h"

#if WITH_EDITOR
#include "Animation/AnimSingleNodeInstance.h"
#include "Animation/AnimTypes.h"
#include "PrimitiveDrawingUtils.h"
#endif

UTerAnimNotifyState_AttackArea::UTerAnimNotifyState_AttackArea()
{
#if WITH_EDITORONLY_DATA
	bShouldFireInEditor = true;
#endif
}

void UTerAnimNotifyState_AttackArea::Serialize(FArchive& Ar)
{
	Ar.UsingCustomVersion(FTerAttackDataVersion::GUID);
	Super::Serialize(Ar);
	if (Ar.IsLoading() && Ar.IsPersistent() && !Ar.IsTransacting() && !(Ar.GetPortFlags() & PPF_Duplicate) &&
		Ar.CustomVer(FTerAttackDataVersion::GUID) < FTerAttackDataVersion::StructSettings)
	{
		AreaShape.Shape = Shape;
		AreaShape.Radius = Radius;
		AreaShape.BoxSize = BoxSize;
		AreaShape.LocalRotation = LocalRotation;
	}
}

bool UTerAnimNotifyState_AttackArea::GetAreaTransform(USkeletalMeshComponent* MeshComp,
	FTransform& OutTransform) const
{
	if (!MeshComp)
	{
		return false;
	}
	// Socket areas follow the visible mesh when it carries the socket; otherwise the animated mesh.
	const USkeletalMeshComponent* SourceMesh = MeshComp;
	if (!SocketName.IsNone())
	{
		const USkeletalMeshComponent* PresentationMesh = TerPresentationMesh::Find(MeshComp->GetOwner());
		if (PresentationMesh && PresentationMesh->DoesSocketExist(SocketName))
		{
			SourceMesh = PresentationMesh;
		}
		else if (!MeshComp->DoesSocketExist(SocketName))
		{
			return false;
		}
	}
	const FTransform Transform = SocketName.IsNone() ? SourceMesh->GetComponentTransform()
		: SourceMesh->GetSocketTransform(SocketName, RTS_World);
	const FQuat Rotation = AreaShape.Shape == ETerAttackAreaShape::Box
		? Transform.GetRotation() * AreaShape.LocalRotation.Quaternion() : FQuat::Identity;
	OutTransform = FTransform(Rotation, Transform.TransformPosition(LocalOffset));
	return !OutTransform.ContainsNaN();
}

void UTerAnimNotifyState_AttackArea::NotifyBegin(USkeletalMeshComponent* MeshComp,
	UAnimSequenceBase* Animation, float TotalDuration, const FAnimNotifyEventReference& EventReference)
{
	FTransform Transform;
	AActor* Owner = MeshComp ? MeshComp->GetOwner() : nullptr;
	if (!Owner || !GetAreaTransform(MeshComp, Transform))
	{
		return;
	}
	UTerAttackAreaComponent* Component = Owner->FindComponentByClass<UTerAttackAreaComponent>();
#if WITH_EDITOR
	if (!Component && MeshComp->GetWorld() && MeshComp->GetWorld()->WorldType == EWorldType::EditorPreview)
	{
		Component = NewObject<UTerAttackAreaComponent>(Owner, NAME_None, RF_Transient);
		Component->RegisterComponent();
	}
#endif
	if (Component)
	{
		if (UTerCharacterMovementComponent* Movement = Owner->FindComponentByClass<UTerCharacterMovementComponent>())
		{
			Movement->EndAttackAimAssist();
		}
		const FCollisionShape CollisionShape = AreaShape.Shape == ETerAttackAreaShape::Box
			? FCollisionShape::MakeBox(AreaShape.BoxSize * 0.5) : FCollisionShape::MakeSphere(AreaShape.Radius);
		FTerAttackAreaRequest Request;
		Request.Transform = Transform;
		Request.Shape = CollisionShape;
		Request.Channel = CollisionChannel;
		Request.Source = this;
		Request.HitStopOverride = HitStopOverride;
		Request.ProfileName = CollisionProfile.Name;
		Request.RehitInterval = bRepeatHits ? RehitInterval : 0.0f;
		Component->StartArea(Request);
	}
}

void UTerAnimNotifyState_AttackArea::NotifyTick(USkeletalMeshComponent* MeshComp,
	UAnimSequenceBase* Animation, float FrameDeltaTime, const FAnimNotifyEventReference& EventReference)
{
	AActor* Owner = MeshComp ? MeshComp->GetOwner() : nullptr;
	if (UTerAttackAreaComponent* Component = Owner ? Owner->FindComponentByClass<UTerAttackAreaComponent>() : nullptr)
	{
		FTransform Transform;
		if (bFollowSocket && GetAreaTransform(MeshComp, Transform))
		{
			Component->UpdateArea(this, &Transform);
		}
		else
		{
			Component->UpdateArea(this);
		}
	}
}

void UTerAnimNotifyState_AttackArea::NotifyEnd(USkeletalMeshComponent* MeshComp,
	UAnimSequenceBase* Animation, const FAnimNotifyEventReference& EventReference)
{
	AActor* Owner = MeshComp ? MeshComp->GetOwner() : nullptr;
	if (UTerAttackAreaComponent* Component = Owner ? Owner->FindComponentByClass<UTerAttackAreaComponent>() : nullptr)
	{
		Component->EndArea(this);
	}
}

FString UTerAnimNotifyState_AttackArea::GetNotifyName_Implementation() const
{
	return TEXT("Ter Attack Area");
}

#if WITH_EDITOR
void UTerAnimNotifyState_AttackArea::DrawInEditor(FPrimitiveDrawInterface* PDI,
	USkeletalMeshComponent* MeshComp, const UAnimSequenceBase* Animation, const FAnimNotifyEvent& NotifyEvent) const
{
	UAnimSingleNodeInstance* Preview = MeshComp ? MeshComp->GetSingleNodeInstance() : nullptr;
	if (!PDI || !Preview)
	{
		return;
	}
	const float Time = Preview->GetCurrentTime();
	if (Time < NotifyEvent.GetTriggerTime() || Time >= NotifyEvent.GetEndTriggerTime())
	{
		return;
	}
	FTransform Transform;
	if (!GetAreaTransform(MeshComp, Transform))
	{
		return;
	}
	AActor* Owner = MeshComp->GetOwner();
	const UTerAttackAreaComponent* Component = Owner ? Owner->FindComponentByClass<UTerAttackAreaComponent>() : nullptr;
	FVector AreaCenter;
	FQuat AreaRotation;
	if (Component && Component->GetAreaTransform(this, AreaCenter, AreaRotation))
	{
		Transform.SetLocation(AreaCenter);
		Transform.SetRotation(AreaRotation);
	}
	if (AreaShape.Shape == ETerAttackAreaShape::Box)
	{
		if (!AreaShape.BoxSize.ContainsNaN() && AreaShape.BoxSize.GetMin() > 0.0)
		{
			const FVector HalfExtent = AreaShape.BoxSize * 0.5;
			DrawWireBox(PDI, Transform.ToMatrixNoScale(), FBox(-HalfExtent, HalfExtent),
				FLinearColor::Yellow, SDPG_Foreground, 1.0f);
		}
	}
	else if (FMath::IsFinite(AreaShape.Radius) && AreaShape.Radius > 0.0f)
	{
		DrawWireSphere(PDI, Transform.GetLocation(), FLinearColor::Yellow, AreaShape.Radius, 32, SDPG_Foreground, 1.0f);
	}
}
#endif
