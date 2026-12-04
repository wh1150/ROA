// Copyright Epic Games, Inc. All Rights Reserved.
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Rendering/TerMeshBlendTypes.h"
#include "TerMeshBlendVolume.generated.h"

class UBoxComponent;

/**
 * Defines a bounded region where MeshBlend Stencil assignment and post-process blending apply.
 * Leaving non-target areas outside volumes avoids extra CustomDepth draw cost and CS pass overhead.
 */
UCLASS(Blueprintable, meta = (DisplayName = "Ter Mesh Blend Volume"))
class TERGAME_API ATerMeshBlendVolume : public AActor
{
	GENERATED_BODY()

public:
	ATerMeshBlendVolume();

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "MeshBlend")
	TObjectPtr<UBoxComponent> BoundsBox;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "MeshBlend")
	bool bEnabled = true;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "MeshBlend")
	ETerMeshBlendSize DefaultBlendSize = ETerMeshBlendSize::Medium;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "MeshBlend", meta = (ClampMin = "0.0", Units = "cm"))
	float FadeDistance = 100.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "MeshBlend")
	int32 Priority = 0;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "MeshBlend")
	bool bIncludeLandscape = true;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "MeshBlend", meta = (ClampMin = "1.0", Units = "cm"))
	float AdjacencyPaddingCm = 36.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "MeshBlend")
	bool bSplitInstancedMeshes = true;

	FBox GetWorldBounds() const;
	bool ContainsPoint(const FVector& WorldPoint) const;
	bool IntersectsBox(const FBox& WorldBox) const;

	virtual void PostRegisterAllComponents() override;
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual void Destroyed() override;

#if WITH_EDITOR
	DECLARE_DELEGATE_OneParam(FOnVolumeEditorAction, ATerMeshBlendVolume*);
	static FOnVolumeEditorAction OnBakeVolumeRequested;
	static FOnVolumeEditorAction OnClearVolumeRequested;

	UFUNCTION(CallInEditor, Category = "MeshBlend")
	void BakeVolume();

	UFUNCTION(CallInEditor, Category = "MeshBlend")
	void ClearVolume();
#endif

private:
	void RegisterWithSubsystem();
	void UnregisterFromSubsystem();
};
