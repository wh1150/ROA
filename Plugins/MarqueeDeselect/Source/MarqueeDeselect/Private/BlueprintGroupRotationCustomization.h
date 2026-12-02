#pragma once

#include "CoreMinimal.h"
#include "ISCSEditorCustomization.h"

class FBlueprintEditor;
class IBlueprintEditor;
class UTransBuffer;
struct FTransactionContext;
enum class ETransactionStateEventType : uint8;

class FBlueprintGroupRotationCustomization : public ISCSEditorCustomization,
	public TSharedFromThis<FBlueprintGroupRotationCustomization>
{
public:
	static TSharedRef<ISCSEditorCustomization> MakeInstance(TSharedRef<IBlueprintEditor> Editor);

	/**
	 * Component classes that rotate as one group, by exact class name (the Blueprint editor looks customizations up that way).
	 * Named rather than referenced so the plugin does not depend on the game module (TerDecalComponent lives in TerGame).
	 */
	static TConstArrayView<FName> GetGroupRotationClassNames();
	virtual ~FBlueprintGroupRotationCustomization() override;

	virtual bool HandleViewportClick(const TSharedRef<FEditorViewportClient>&, FSceneView&, HHitProxy*, FKey, EInputEvent, uint32, uint32) override { return false; }
	virtual bool HandleViewportDrag(const USceneComponent* Component, USceneComponent* Template,
		const FVector& Translation, const FRotator& Rotation, const FVector& Scale, const FVector& Pivot) override;
	virtual bool HandleGetWidgetLocation(const USceneComponent*, FVector& Location) override;
	virtual bool HandleGetWidgetTransform(const USceneComponent*, FMatrix&) override { return false; }

private:
	void Prepare(const FVector& Pivot);
	void Reset(const FTransactionContext&, ETransactionStateEventType);

	TWeakPtr<FBlueprintEditor> BlueprintEditor;
	TWeakObjectPtr<UTransBuffer> Transactor;
	FDelegateHandle TransactionHandle;
	TWeakObjectPtr<AActor> PreviewActor;
	TWeakObjectPtr<USceneComponent> FirstTemplate;
	TMap<TWeakObjectPtr<USceneComponent>, FTransform> InitialWorldTransforms;
	FVector FixedPivot = FVector::ZeroVector;
	FQuat AccumulatedRotation = FQuat::Identity;
	bool bPrepared = false;
	bool bEligible = false;
};
