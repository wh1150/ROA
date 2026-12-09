// Copyright Epic Games, Inc. All Rights Reserved.
#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "GameFramework/Actor.h"
#include "TerShantyHouse.generated.h"

class UStaticMesh;
class UMaterialInterface;
class UStaticMeshComponent;
class UInstancedStaticMeshComponent;

/** One mesh of a shanty house, relative to the house actor. */
USTRUCT(BlueprintType)
struct FTerShantyPiece
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Shanty House")
	TObjectPtr<UStaticMesh> Mesh;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Shanty House")
	FTransform Transform;

	/** Per-slot overrides; empty or null entries keep the mesh's own material. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Shanty House")
	TArray<TObjectPtr<UMaterialInterface>> Materials;
};

/** A kind of shanty house: the list of pieces it is built from (DA_ShantyHouse_*). */
UCLASS(BlueprintType)
class TERGAME_API UTerShantyHouseType : public UPrimaryDataAsset
{
	GENERATED_BODY()
public:
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Shanty House")
	TArray<FTerShantyPiece> Pieces;

	/** Bounds of all pieces in house space; the foundation is fitted to it. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Shanty House")
	FBox LocalBounds = FBox(ForceInit);

	/** The level actor the pieces were taken from. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Shanty House")
	FString SourceLabel;

	/** On: the anchors below are hand-set and ComputeAutoAnchors leaves them alone. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Shanty House|Anchors")
	bool bManualAnchors = false;

	/** Direction the entrance faces, house space (XY, unit). The layout turns this towards the alley or road. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Shanty House|Anchors")
	FVector2D FrontDirection = FVector2D(1.0, 0.0);

	/** Foot of the entrance, house space. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Shanty House|Anchors")
	FVector DoorLocation = FVector::ZeroVector;

	/** Where a drop wire from a pole attaches (eave on the entrance side), house space. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Shanty House|Anchors")
	FVector DropWireAnchor = FVector::ZeroVector;

	/** Set FrontDirection / DoorLocation / DropWireAnchor from the door pieces and the bounds (skipped when bManualAnchors). */
	UFUNCTION(CallInEditor, BlueprintCallable, Category = "Shanty House|Anchors")
	void ComputeAutoAnchors();

	/** The anchors to use: the stored ones, or computed on the fly if they were never set. */
	void ResolveAnchors(FVector2D& OutFront, FVector& OutDoor, FVector& OutDropWire) const;

	/** Empty if the anchors are plausible, else what is wrong (outside the bounds, front not unit, ...). */
	UFUNCTION(BlueprintPure, Category = "Shanty House|Anchors")
	FString ValidateAnchors() const;

private:
	void ComputeAnchors(FVector2D& OutFront, FVector& OutDoor, FVector& OutDropWire) const;
};

/**
 * Native base for BP_ShantyHouseBase and its variants. Variants author their pieces as Blueprint components.
 * Settings here apply to every house of every type, so the whole village is tuned from the parent Blueprint.
 */
UCLASS(Blueprintable)
class TERGAME_API ATerShantyHouse : public AActor
{
	GENERATED_BODY()
public:
	ATerShantyHouse();

	virtual void OnConstruction(const FTransform& Transform) override;
	virtual void PreInitializeComponents() override;

	/** Resolve the same layout for PCG placement and ISM generation without spawning an actor. */
	static bool GetBlueprintLayout(TSubclassOf<ATerShantyHouse> HouseClass, FBox& OutBounds, FVector2D& OutFront,
		FVector& OutDoor, FVector& OutWire, TArray<FTerShantyPiece>* OutPieces = nullptr);

	/**
	 * Remove the generated pieces and build the house again (calls Build House). The only place houses are built: the
	 * pieces are saved with the house, and construction (moving, loading, PIE streaming) keeps the last build.
	 */
	UFUNCTION(CallInEditor, BlueprintCallable, Category = "Shanty House")
	void Rebuild();

	/**
	 * Builds the house. Override it in the Blueprint (Functions > Override > Build House) to change how houses are put
	 * together; call "Parent: Build House" to keep the default (HouseType pieces grouped into instanced components,
	 * then the foundation) and add to it, or build from scratch with the nodes below. Runs after the old pieces are removed.
	 */
	UFUNCTION(BlueprintNativeEvent, BlueprintCallable, Category = "Shanty House")
	void BuildHouse();

	/** The default piece build: every HouseType piece, pieces with the same mesh / materials / size class in one instanced component. */
	UFUNCTION(BlueprintCallable, Category = "Shanty House|Build")
	void AddHouseTypePieces();

	/** One mesh as its own component (house space transform). Small pieces get the small-piece cull / collision rules. */
	UFUNCTION(BlueprintCallable, Category = "Shanty House|Build")
	UStaticMeshComponent* AddPiece(UStaticMesh* Mesh, const FTransform& Transform, const TArray<UMaterialInterface*>& Materials);

	/** Many copies of one mesh in one instanced component (house space transforms). */
	UFUNCTION(BlueprintCallable, Category = "Shanty House|Build")
	UInstancedStaticMeshComponent* AddInstancedPieces(UStaticMesh* Mesh, const TArray<FTransform>& Transforms, const TArray<UMaterialInterface*>& Materials);

	/** Foundation block under the house bounds down to FoundationDepth (does nothing if the depth or mesh is unset). */
	UFUNCTION(BlueprintCallable, Category = "Shanty House|Build")
	UStaticMeshComponent* AddFoundation();

	/** Remove every component a build added (also done by Rebuild before Build House). */
	UFUNCTION(BlueprintCallable, Category = "Shanty House|Build")
	void ClearGeneratedPieces();

	/** True if any instance of the instanced authored pieces overlaps WorldBounds (a cutout there needs them separate again). */
	bool HasInstancedPieceIn(const FBox& WorldBounds) const;

	/** True for the instanced components that hold this house's authored pieces. */
	static bool IsInstancedPieceComponent(const UActorComponent* Component);

	/** True if this mesh at this transform counts as a small piece (largest side below SmallPieceSize). */
	UFUNCTION(BlueprintPure, Category = "Shanty House|Build")
	bool IsSmallPiece(const UStaticMesh* Mesh, const FTransform& Transform) const;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Shanty House")
	TObjectPtr<USceneComponent> Root;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Shanty House")
	TObjectPtr<UTerShantyHouseType> HouseType;

	/** Read the authored components on this variant. HouseType is retained for older point data and instance overrides. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Shanty House")
	bool bUseBlueprintPieces = false;

	/**
	 * Group repeated pieces (same mesh, materials and settings) into instanced components. Authored pieces that are
	 * grouped are removed as components in level worlds; pieces a cutout reaches, mirrored pieces and single pieces stay.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Shanty House|Rendering")
	bool bUseInstancing = true;

	/** Split instanced pieces into non-adjacent color buckets so touching identical pieces can MeshBlend. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Shanty House|Rendering", meta = (EditCondition = "bUseInstancing"))
	bool bSplitInstancingForMeshBlend = false;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Shanty House|Rendering", meta = (ClampMin = "1.0", Units = "cm", EditCondition = "bUseInstancing && bSplitInstancingForMeshBlend"))
	float MeshBlendBucketPadding = 36.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Shanty House|Rendering")
	bool bCastShadow = true;

	/** 0 = never culled by distance. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Shanty House|Rendering", meta = (ClampMin = "0", Units = "cm"))
	float CullDistance = 0.f;

	/** A piece whose largest side is below this counts as small (props, bricks, pipes). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Shanty House|Small Pieces", meta = (ClampMin = "0", Units = "cm"))
	float SmallPieceSize = 120.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Shanty House|Small Pieces", meta = (ClampMin = "0", Units = "cm"))
	float SmallPieceCullDistance = 8000.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Shanty House|Small Pieces")
	bool bSmallPiecesCollide = false;

	/** Concrete block under the house down to this depth below its lowest point (houses on slopes). 0 = none. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Shanty House|Foundation", meta = (ClampMin = "0", Units = "cm"))
	float FoundationDepth = 0.f;

	/** Foundation footprint as a fraction of the house bounds. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Shanty House|Foundation", meta = (ClampMin = "0.1", ClampMax = "1.2"))
	float FoundationInset = 0.97f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Shanty House|Foundation")
	TObjectPtr<UStaticMesh> FoundationMesh;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Shanty House|Foundation")
	TObjectPtr<UMaterialInterface> FoundationMaterial;

private:
	void BuildAll();
	bool UsesAuthoredPieces() const;
	void UpdateAuthoredPieces(bool bInstance);
	void InstanceAuthoredPieces();
	void RemoveInstancedAuthoredPieces();

	/**
	 * Authored piece components the last build merged into instanced components. The construction script recreates
	 * every authored piece, so construction removes these again; Rebuild clears the list to get them back.
	 */
	UPROPERTY()
	TArray<FName> InstancedPieceNames;
};
