// Copyright Epic Games, Inc. All Rights Reserved.
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Components/SplineMeshComponent.h"
#include "TerSplineActor.generated.h"

class USplineComponent;
class UStaticMesh;
class UMaterialInterface;
class UNiagaraComponent;
class UNiagaraSystem;
class ATerSplineActor;

/** How the stretch between two spline points is filled. */
UENUM(BlueprintType)
enum class ETerSplineSegmentMode : uint8
{
	/** Nothing between the points (nodes only). */
	None,
	/** Spline meshes laid along the spline curve (roads, kerbs, pipes). */
	Deform,
	/** A sagging line between the attach points of the two nodes, one per attach point (power and drop wires). */
	Sag,
	/** The mesh repeated at a fixed spacing along the spline (fences, posts, rails). */
	Repeat,
};

/** What is placed at a spline point. */
USTRUCT(BlueprintType)
struct TERGAME_API FTerSplineNodeStyle
{
	GENERATED_BODY()

	/** Actor spawned at the point (a pole Blueprint with cable sockets, lights ...). Set: Mesh and AttachPoints are not used. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Node")
	TSubclassOf<AActor> ActorClass;

	/** Mesh at the point (a pole, a post). Empty: no mesh, the attach points still work. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Node")
	TObjectPtr<UStaticMesh> Mesh = nullptr;

	/** Offset from the spline point, in the node's frame. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Node")
	FVector Offset = FVector::ZeroVector;

	/** true: the node turns (yaw only) to the spline direction at the point; false: the actor's yaw. Rotation is added on top. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Node")
	bool bAlignToSpline = true;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Node")
	FRotator Rotation = FRotator::ZeroRotator;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Node")
	FVector Scale = FVector::OneVector;

	/** Where Sag segments hang their lines, in the node's frame (before Scale), e.g. the cross-arm ends of a pole. Empty: the node origin. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Node")
	TArray<FVector> AttachPoints;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Node")
	TEnumAsByte<ECollisionEnabled::Type> Collision = ECollisionEnabled::QueryAndPhysics;

	/** A pole shared with another line: the wires here hang from the sockets of that actor's point SocketSourcePoint, and
	 *  nothing is placed here. Until that pole is built, AttachPoints are used. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Node")
	TSoftObjectPtr<ATerSplineActor> SocketSource;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Node", meta = (ClampMin = "0"))
	int32 SocketSourcePoint = 0;
};

/** What fills the stretch from a spline point to the next. */
USTRUCT(BlueprintType)
struct TERGAME_API FTerSplineSegmentStyle
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Segment")
	ETerSplineSegmentMode Mode = ETerSplineSegmentMode::None;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Segment")
	TObjectPtr<UStaticMesh> Mesh = nullptr;

	/** Optional material override for the segment meshes. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Segment")
	TObjectPtr<UMaterialInterface> Material = nullptr;

	/** Deform / Sag: wanted piece length (cm). The stretch is cut into max(1, round(length / this)) equal pieces. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Segment", meta = (ClampMin = "1"))
	float TargetPieceLength = 800.f;

	/** Deform: cross-section scale (Y = width, Z = height) of the spline meshes. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Segment")
	FVector2D CrossScale = FVector2D(1.f, 1.f);

	/** Deform: lift above the spline (cm). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Segment")
	float ZOffset = 0.f;

	/** Sag: drop at mid-span as a fraction of the span length. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Segment", meta = (ClampMin = "0"))
	float SagRatio = 0.03f;

	/** Sag: smallest drop at mid-span (cm). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Segment", meta = (ClampMin = "0"))
	float MinSag = 15.f;

	/** Repeat: distance between copies (cm). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Segment", meta = (ClampMin = "1"))
	float Spacing = 300.f;

	/** Deform / Sag: the mesh's long axis. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Segment")
	TEnumAsByte<ESplineMeshAxis::Type> ForwardAxis = ESplineMeshAxis::X;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Segment")
	TEnumAsByte<ECollisionEnabled::Type> Collision = ECollisionEnabled::NoCollision;
};

/** A pole picked at random for the spline points. */
USTRUCT(BlueprintType)
struct TERGAME_API FTerNodeVariant
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Variant")
	TSubclassOf<AActor> ActorClass;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Variant", meta = (ClampMin = "0"))
	float Weight = 1.f;
};

UENUM(BlueprintType)
enum class ETerCableKind : uint8
{
	/** Static: spline meshes along a sagging curve. */
	SplineMesh,
	/** Cable component (rope simulation, sways). Costs a tick per cable. */
	CableComponent,
};

/** A cable picked at random for the lines between the poles. */
USTRUCT(BlueprintType)
struct TERGAME_API FTerCableVariant
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Variant")
	ETerCableKind Kind = ETerCableKind::SplineMesh;

	/** SplineMesh: the cable mesh, long along ForwardAxis. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Variant")
	TObjectPtr<UStaticMesh> Mesh = nullptr;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Variant")
	TObjectPtr<UMaterialInterface> Material = nullptr;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Variant", meta = (ClampMin = "0"))
	float Weight = 1.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Variant")
	TEnumAsByte<ESplineMeshAxis::Type> ForwardAxis = ESplineMeshAxis::X;

	/** SplineMesh: cross-section scale of the mesh. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Variant")
	FVector2D CrossScale = FVector2D(1.f, 1.f);

	/** SplineMesh: wanted piece length (cm); short pieces for meshes with no loops along their length. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Variant", meta = (ClampMin = "1"))
	float TargetPieceLength = 100000.f;

	/** Drop at mid-span as a fraction of the span, picked between Min and Max for each cable. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Variant", meta = (ClampMin = "0"))
	float SagRatioMin = 0.02f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Variant", meta = (ClampMin = "0"))
	float SagRatioMax = 0.04f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Variant", meta = (ClampMin = "0"))
	float MinSag = 15.f;

	/** false: never used for snapped cables (bundles and meshes with a built-in shape fold badly); another variant is picked. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Variant")
	bool bCanBreak = true;

	/** CableComponent: width (cm). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Variant", meta = (ClampMin = "0.1"))
	float CableWidth = 2.f;
};

/**
 * Base of every spline-built element (power lines, drop wires, roads, fences ...). One spline; a mesh at each point
 * (DefaultNode, NodeOverrides) and a fill between each pair of points (DefaultSegment, SegmentOverrides).
 * Blueprint parent: BP_TerSplineBase; presets derive from it and only change defaults.
 * Points dragged in the viewport are kept (bInputSplinePointsToConstructionScript, edited splines are instance data).
 */
UCLASS(Blueprintable)
class TERGAME_API ATerSplineActor : public AActor
{
	GENERATED_BODY()
public:
	ATerSplineActor();
	virtual void OnConstruction(const FTransform& Transform) override;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Spline")
	TObjectPtr<USplineComponent> Spline;

	/** Straight lines between the points (every point Linear) instead of curves. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Spline")
	bool bStraightSegments = false;

	/** Drop every point onto the ground below it (plus GroundOffset) on each rebuild. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Spline")
	bool bSnapPointsToGround = false;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Spline", meta = (EditCondition = "bSnapPointsToGround"))
	float GroundOffset = 0.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Nodes")
	FTerSplineNodeStyle DefaultNode;

	/** Per point index. Note: inserting a point shifts the indices after it. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Nodes")
	TMap<int32, FTerSplineNodeStyle> NodeOverrides;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Segments")
	FTerSplineSegmentStyle DefaultSegment;

	/** Per segment index (segment i runs from point i to point i + 1). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Segments")
	TMap<int32, FTerSplineSegmentStyle> SegmentOverrides;

	/** Poles picked at random (weighted) for points without a NodeOverrides entry. Empty: DefaultNode. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Random")
	TArray<FTerNodeVariant> NodeVariants;

	/** Cables picked at random (weighted) for Sag segments without a SegmentOverrides entry. Empty: the segment style's mesh. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Random")
	TArray<FTerCableVariant> CableVariants;

	/** Same seed, same picks. Reroll changes it. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Random")
	int32 RandomSeed = 0;

	/** true: the actor's own id is mixed into the seed, so copies of one preset (drop wires) pick differently. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Random")
	bool bSeedPerActor = false;

	/** true: random cables hang with the segment style's SagRatio/MinSag (keeps a sag set per actor); false: each variant's own range. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Random")
	bool bUseSegmentSag = false;

	/** true: each wire picks its own cable; false: all wires of a span share one. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Random")
	bool bRandomCablePerWire = true;

	/** Chance that a pole leans, and the largest lean (degrees). The sockets lean with it. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Random", meta = (ClampMin = "0", ClampMax = "1"))
	float TiltChance = 0.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Random", meta = (ClampMin = "0", ClampMax = "45"))
	float MaxTiltDegrees = 10.f;

	/** Chance that a cable is snapped: it hangs from the socket to the ground and lies there. Lines to a fallen pole always are. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Random", meta = (ClampMin = "0", ClampMax = "1"))
	float BrokenCableChance = 0.f;

	/** Chance that a snapped cable also hangs from the other pole. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Random", meta = (ClampMin = "0", ClampMax = "1"))
	float BrokenBothSidesChance = 0.5f;

	/** Where along the span a snapped cable breaks (fraction from the pole it hangs from). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Random")
	FVector2D BrokenAt = FVector2D(0.3f, 0.7f);

	/** Optional burst played at the free end of each broken wire. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Random|Broken Cable")
	TObjectPtr<UNiagaraSystem> BrokenCableSparks;

	/** New random picks (changes RandomSeed). */
	UFUNCTION(BlueprintCallable, CallInEditor, Category = "Random")
	void Reroll();

	/** Rebuild from the current spline (called from the construction script). */
	UFUNCTION(BlueprintCallable, CallInEditor, Category = "Spline")
	void Rebuild();

	/** Snap the points to the ground once (keeps bSnapPointsToGround as it is). */
	UFUNCTION(BlueprintCallable, CallInEditor, Category = "Spline")
	void SnapPointsToGroundNow();

	/** Override in a Blueprint to build something else from the spline; the native version builds nodes and segments. */
	UFUNCTION(BlueprintNativeEvent, Category = "Spline")
	void BuildFromSpline();

	UFUNCTION(BlueprintPure, Category = "Spline")
	FTerSplineNodeStyle GetNodeStyle(int32 PointIndex) const;

	UFUNCTION(BlueprintPure, Category = "Spline")
	FTerSplineSegmentStyle GetSegmentStyle(int32 SegmentIndex) const;

	/** Node transform (actor space) of a point: spline location + style offset/rotation/scale. */
	UFUNCTION(BlueprintPure, Category = "Spline")
	FTransform GetNodeTransform(int32 PointIndex) const;

	/** Attach points of a node in actor space. */
	UFUNCTION(BlueprintPure, Category = "Spline")
	TArray<FVector> GetNodeAttachPoints(int32 PointIndex) const;

	/** Helpers for Blueprint overrides of BuildFromSpline. Components made here are rebuilt with the construction script. */
	UFUNCTION(BlueprintCallable, Category = "Spline|Build")
	UStaticMeshComponent* AddGeneratedMesh(UStaticMesh* Mesh, const FTransform& RelativeTransform, ECollisionEnabled::Type Collision, UMaterialInterface* Material = nullptr);

	UFUNCTION(BlueprintCallable, Category = "Spline|Build")
	USplineMeshComponent* AddGeneratedSplineMesh(UStaticMesh* Mesh, FVector StartPos, FVector StartTangent, FVector EndPos, FVector EndTangent,
		FVector2D Scale, ESplineMeshAxis::Type Axis, ECollisionEnabled::Type Collision, UMaterialInterface* Material = nullptr);

	/** A sagging line from A to B (actor space), Pieces spline meshes along a parabola. */
	UFUNCTION(BlueprintCallable, Category = "Spline|Build")
	void AddSagLine(FVector A, FVector B, const FTerSplineSegmentStyle& Style);

	/** Attach points of a node in actor space, with their socket indices (0..N-1 for mesh nodes). OutOrigin: the pole foot. */
	void GetNodeSockets(int32 PointIndex, TArray<int32>& OutIndices, TArray<FVector>& OutPoints, FVector* OutOrigin = nullptr) const;

	/** true when an actor (pole) was built at the point. */
	bool HasNodeActor(int32 PointIndex) const;

	/** A snapped cable hanging from Anchor towards Toward (actor space): a rope simulation drops it and rests it on the ground. */
	void AddBrokenLine(FVector Anchor, FVector Toward, const FTerCableVariant& Cable, FRandomStream& Stream);

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;

	/** The actor class for a point: NodeOverrides, then NodeVariants, then DefaultNode. */
	TSubclassOf<AActor> ResolveNodeClass(int32 PointIndex) const;
	FRandomStream PointStream(int32 PointIndex, int32 Salt) const;
	void AddCable(FVector A, FVector B, const FTerCableVariant& Cable, FRandomStream& Stream);
	bool IsNodeFallen(int32 PointIndex) const;
	/** The other line's actor whose pole this point uses (SocketSource), if it has built that pole. */
	const ATerSplineActor* GetSocketSource(int32 PointIndex, int32& OutSourcePoint) const;
	/** An actor node here, or a shared pole that is built: their sockets pair by socket index. */
	bool HasSocketNode(int32 PointIndex) const;
	/** Rebuild the lines whose shared poles (SocketSource) are on this actor. */
	void RebuildDependents();

	/** Child actor per spline point (null where the point has no actor), filled by BuildNodes. */
	UPROPERTY(Transient)
	TArray<TObjectPtr<class UChildActorComponent>> NodeActors;

	void BuildNodes();
	/** Fills from point SegmentIndex to point EndPoint with the style of segment SegmentIndex. */
	void BuildSegment(int32 SegmentIndex, int32 EndPoint);
	void ApplyPointTypes();
	void SnapPointsToGround();
	int32 NumSegments() const;
	float DistanceAtPoint(int32 PointIndex) const;

private:
	void AddBrokenCableSpark(USceneComponent* Parent, const FTransform& RelativeTransform, FName SocketName = NAME_None);
	void UpdateBrokenLineGroundTimer();
	void RetryBrokenLinesWhenGroundIsReady();
	void UpdateBrokenCableSparkTimer();
	void PlayNearbyBrokenCableSparks();

	UPROPERTY()
	TArray<TObjectPtr<UNiagaraComponent>> BrokenCableSparkComponents;

	UPROPERTY()
	TArray<FVector> PendingBrokenLineGroundProbes;

	FTimerHandle BrokenLineGroundTimer;
	FTimerHandle BrokenCableSparkTimer;
};
