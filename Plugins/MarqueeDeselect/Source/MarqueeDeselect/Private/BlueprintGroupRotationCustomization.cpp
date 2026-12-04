#include "BlueprintGroupRotationCustomization.h"

#include "BlueprintEditor.h"
#include "Editor.h"
#include "Editor/TransBuffer.h"
#include "SubobjectData.h"
#include "SSubobjectEditor.h"

TConstArrayView<FName> FBlueprintGroupRotationCustomization::GetGroupRotationClassNames()
{
	static const FName Names[] = { FName(TEXT("StaticMeshComponent")), FName(TEXT("SceneComponent")), FName(TEXT("TerDecalComponent")) };
	return Names;
}

TSharedRef<ISCSEditorCustomization> FBlueprintGroupRotationCustomization::MakeInstance(TSharedRef<IBlueprintEditor> Editor)
{
	// Scene and mesh customizations in one editor must share the same drag snapshot.
	static TArray<TWeakPtr<FBlueprintGroupRotationCustomization>> Instances;
	Instances.RemoveAll([](const auto& Item) { return !Item.IsValid(); });
	const auto BlueprintEditor = StaticCastSharedRef<FBlueprintEditor>(Editor);
	for (const auto& Item : Instances)
	{
		if (auto Existing = Item.Pin(); Existing.IsValid() && Existing->BlueprintEditor.Pin() == BlueprintEditor)
		{
			return Existing.ToSharedRef();
		}
	}
	auto Instance = MakeShared<FBlueprintGroupRotationCustomization>();
	Instance->BlueprintEditor = BlueprintEditor;
	if (UTransBuffer* Transactor = Cast<UTransBuffer>(GEditor->Trans))
	{
		Instance->Transactor = Transactor;
		Instance->TransactionHandle = Transactor->OnTransactionStateChanged().AddSP(Instance, &FBlueprintGroupRotationCustomization::Reset);
	}
	Instances.Add(Instance);
	return Instance;
}

FBlueprintGroupRotationCustomization::~FBlueprintGroupRotationCustomization()
{
	if (Transactor.IsValid())
	{
		Transactor->OnTransactionStateChanged().Remove(TransactionHandle);
	}
}

void FBlueprintGroupRotationCustomization::Reset(const FTransactionContext&, ETransactionStateEventType)
{
	bPrepared = bEligible = false;
	PreviewActor.Reset();
	FirstTemplate.Reset();
	InitialWorldTransforms.Reset();
	AccumulatedRotation = FQuat::Identity;
}

void FBlueprintGroupRotationCustomization::Prepare(const FVector& Pivot)
{
	bPrepared = true;
	const auto Editor = BlueprintEditor.Pin();
	AActor* Actor = Editor.IsValid() ? Editor->GetPreviewActor() : nullptr;
	if (!Actor) { return; }

	const auto Nodes = Editor->GetSelectedSubobjectEditorTreeNodes();
	TMap<const USceneComponent*, USceneComponent*> Selected;
	for (const auto& Node : Nodes)
	{
		const FSubobjectData* Data = Node->GetDataSource();
		if (Data && !Data->IsRootComponent())
		{
			const auto* Component = Cast<USceneComponent>(Data->FindComponentInstanceInActor(Actor));
			auto* Template = const_cast<USceneComponent*>(Cast<USceneComponent>(Data->GetObjectForBlueprint(Editor->GetBlueprintObj())));
			if (Component && Template) { Selected.Add(Component, Template); }
		}
	}
	for (const auto& Item : Selected)
	{
		bool bSelectedAncestor = false;
		for (const USceneComponent* Parent = Item.Key->GetAttachParent(); Parent; Parent = Parent->GetAttachParent())
		{
			if (Selected.Contains(Parent)) { bSelectedAncestor = true; break; }
		}
		if (bSelectedAncestor) { continue; }

		// Other component types can have their own viewport tools; leave mixed groups to the engine.
		if (!GetGroupRotationClassNames().Contains(Item.Key->GetClass()->GetFName()))
		{
			InitialWorldTransforms.Reset();
			return;
		}
		InitialWorldTransforms.Add(Item.Value, Item.Key->GetComponentTransform());
	}
	bEligible = InitialWorldTransforms.Num() > 1;
	PreviewActor = Actor;
	FixedPivot = Pivot;
}

bool FBlueprintGroupRotationCustomization::HandleViewportDrag(const USceneComponent* Component, USceneComponent* Template,
	const FVector& Translation, const FRotator& Rotation, const FVector& Scale, const FVector& Pivot)
{
	if (Rotation.IsNearlyZero() || !Translation.IsNearlyZero() || !Scale.IsNearlyZero()
		|| !Transactor.IsValid() || !Transactor->IsActive())
	{
		return false;
	}
	if (!bPrepared) { Prepare(Pivot); }
	const auto Editor = BlueprintEditor.Pin();
	const FTransform* Initial = InitialWorldTransforms.Find(Template);
	if (!bEligible || !Editor.IsValid() || Editor->GetPreviewActor() != PreviewActor.Get() || !Initial)
	{
		return false;
	}

	const USceneComponent* Parent = Component->GetAttachParent();
	const FTransform ParentWorld = Parent ? Parent->GetSocketTransform(Component->GetAttachSocketName()) : FTransform::Identity;
	if (!FirstTemplate.IsValid()) { FirstTemplate = Template; }
	if (FirstTemplate.Get() == Template)
	{
		// InputWidgetDelta adjusts its rotation argument in-place for each parent.
		// Recover the world delta once, from the first effective target, and reuse it for all targets.
		FQuat WorldDelta = Rotation.Quaternion();
		if (!Component->IsUsingAbsoluteRotation())
		{
			WorldDelta = ParentWorld.GetRotation() * WorldDelta * ParentWorld.GetRotation().Inverse();
		}
		AccumulatedRotation = (WorldDelta * AccumulatedRotation).GetNormalized();
	}
	const FVector WorldLocation = FixedPivot + AccumulatedRotation.RotateVector(Initial->GetLocation() - FixedPivot);
	const FQuat WorldRotation = (AccumulatedRotation * Initial->GetRotation()).GetNormalized();
	const FVector RelativeLocation = Component->IsUsingAbsoluteLocation() ? WorldLocation : ParentWorld.InverseTransformPosition(WorldLocation);
	const FQuat RelativeRotation = Component->IsUsingAbsoluteRotation() ? WorldRotation : ParentWorld.GetRotation().Inverse() * WorldRotation;
	const FRotator RelativeDelta = (RelativeRotation * Template->GetRelativeRotation().Quaternion().Inverse()).Rotator();
	const FVector Zero = FVector::ZeroVector;

	if (GEditor->IsDeltaModificationEnabled()) { Template->Modify(); }
	Template->SetRelativeLocation(RelativeLocation);
	// Keep engine winding, notifications, dirtying, and instance propagation in the normal SCS path.
	GEditor->ApplyDeltaToComponent(Template, true, &Zero, &RelativeDelta, &Zero, RelativeLocation);
	return true;
}

bool FBlueprintGroupRotationCustomization::HandleGetWidgetLocation(const USceneComponent*, FVector& Location)
{
	if (bEligible && FirstTemplate.IsValid())
	{
		Location = FixedPivot;
		return true;
	}
	return false;
}
