#pragma once

#include "World/Event/TerAreaTransitionPresenter.h"
#include "World/Event/TerTransitionRoomSim.h"
#include "Engine/EngineTypes.h"
#include "GameplayTagContainer.h"
#include "TerAreaTransitionEffectPresenter.generated.h"

class UAudioComponent;
class UInstancedStaticMeshComponent;
class ULevel;
class ULightComponent;
class UMaterialInstanceDynamic;
class UMaterialInterface;
class UMaterialParameterCollection;
class UPrimitiveComponent;
class UMeshComponent;
class UPostProcessComponent;
class URectLightComponent;
class USkyLightComponent;
class UStaticMesh;
class UStaticMeshComponent;
class UTerSoundCatalogComponent;
class UTerTransitionDitherComponent;

/** Inner wall layer opening style when a wall steps outward. Seen from inside the room. */
UENUM(BlueprintType)
enum class ETerTransitionWallOpenMode : uint8
{
	DoubleDoor UMETA(DisplayName="Double Door", ToolTip="Split at the wall center, or at the player when Split At Player is on."),
	HingeLeft UMETA(DisplayName="Left Hinge"),
	HingeRight UMETA(DisplayName="Right Hinge"),
	HingeTop UMETA(DisplayName="Top Edge Hinge"),
	HingeBottom UMETA(DisplayName="Bottom Edge Hinge"),
};

/** How wall tiles appear on cover and leave on reveal. */
UENUM(BlueprintType)
enum class ETerTransitionWallRiseMode : uint8
{
	TiltUp UMETA(DisplayName="Tilt Up From Floor"),
	SwingDown UMETA(DisplayName="Swing Down From Top"),
	SideClose UMETA(DisplayName="Close From Sides"),
	RiseFromBelow UMETA(DisplayName="Rise From Below"),
};

UENUM(BlueprintType)
enum class ETerAreaTransitionEffectState : uint8
{
	Idle,
	Covering,
	Isolated,
	Revealing,
	Revealed,
};

DECLARE_DYNAMIC_MULTICAST_DELEGATE(FTerAreaTransitionEffectSignal);

/** Class defaults map each transition cue to an optional catalog tag. */
USTRUCT(BlueprintType)
struct FTerAreaTransitionSounds
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Cover", meta=(Categories="Ter.Sound.World.AreaTransition"))
	FGameplayTag CoverStart;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Cover", meta=(Categories="Ter.Sound.World.AreaTransition"))
	FGameplayTag CoverRise;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Cover", meta=(Categories="Ter.Sound.World.AreaTransition"))
	FGameplayTag Flash;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Cover", meta=(Categories="Ter.Sound.World.AreaTransition"))
	FGameplayTag TileWave;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Cover", meta=(Categories="Ter.Sound.World.AreaTransition"))
	FGameplayTag WaveLayer;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Cover", meta=(Categories="Ter.Sound.World.AreaTransition"))
	FGameplayTag TileHit;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Cover", meta=(Categories="Ter.Sound.World.AreaTransition"))
	FGameplayTag WallClose;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Isolation", meta=(Categories="Ter.Sound.World.AreaTransition"))
	FGameplayTag IsolationLock;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Isolation", meta=(Categories="Ter.Sound.World.AreaTransition"))
	FGameplayTag IsolationLoop;

	/** Front wall opening as the player walks while isolated. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Isolation", meta=(Categories="Ter.Sound.World.AreaTransition"))
	FGameplayTag WallStepOpen;

	/** Back wall following the player while isolated. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Isolation", meta=(Categories="Ter.Sound.World.AreaTransition"))
	FGameplayTag WallStepFollow;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Reveal", meta=(Categories="Ter.Sound.World.AreaTransition"))
	FGameplayTag RevealStart;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Reveal", meta=(Categories="Ter.Sound.World.AreaTransition"))
	FGameplayTag WallOpen;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Reveal", meta=(Categories="Ter.Sound.World.AreaTransition"))
	FGameplayTag MapRestore;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Reveal", meta=(Categories="Ter.Sound.World.AreaTransition"))
	FGameplayTag EndPulse;
};

/** One player mesh slot replaced by the holo material. The original material is held strongly (it may be a MID). */
USTRUCT()
struct FTerAreaTransitionSavedSlot
{
	GENERATED_BODY()

	TWeakObjectPtr<UMeshComponent> Component;

	int32 Index = 0;

	UPROPERTY()
	TObjectPtr<UMaterialInterface> Material;
};

/** Actor hidden by the presenter. Dissolve entries (moving objects) follow the map wave front; the rest follow the phase. */
struct FTerAreaTransitionHiddenActor
{
	TWeakObjectPtr<AActor> Actor;
	bool bDissolve = false;
	/** Attached to another hidden entry: follows its parent (the parent's dither covers its meshes). */
	bool bChild = false;
};

/** Primitive custom depth state before a map wave stencil was written. */
struct FTerAreaTransitionSavedStencil
{
	TWeakObjectPtr<UPrimitiveComponent> Component;
	bool bRenderCustomDepth = false;
	int32 StencilValue = 0;
};

/**
 * Area transition presentation logic: phase flow, treadmill tile room, lights, player holo swap, hiding nearby actors.
 * Blueprint children own assets (materials, MPC, meshes), tuning values and extra presentation through the On* hooks.
 * Writes MPC_TerAreaTransition parameters; EndPlay always neutralizes them.
 */
UCLASS(Abstract, Blueprintable)
class TERGAME_API ATerAreaTransitionEffectPresenter : public ATerAreaTransitionPresenter
{
	GENERATED_BODY()

public:
	ATerAreaTransitionEffectPresenter();

	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual void Tick(float DeltaSeconds) override;

	virtual void ApplySpatialOffset(const FVector& Offset) override;

	virtual void StartCover_Implementation(FGuid RequestId, FGuid PhaseId) override;
	virtual void StartReveal_Implementation(FGuid RequestId, FGuid PhaseId) override;
	virtual void Abort_Implementation(FGuid RequestId) override;

	/** Debug driver: start the cover with fresh IDs (the contract events are not BlueprintCallable). */
	UFUNCTION(BlueprintCallable, Category="Ter|Area Transition|Debug")
	void DebugStartCover();

	/** Debug driver: end a held isolation (bHoldIsolation), move to DebugMoveTarget and reveal with fresh IDs. */
	UFUNCTION(BlueprintCallable, Category="Ter|Area Transition|Debug")
	void DebugReleaseHold();

	/** Debug driver: abort immediately. */
	UFUNCTION(BlueprintCallable, Category="Ter|Area Transition|Debug")
	void DebugAbort();

	UFUNCTION(BlueprintPure, Category="Ter|Area Transition")
	ETerAreaTransitionEffectState GetEffectState() const { return State; }

	UFUNCTION(BlueprintPure, Category="Ter|Area Transition")
	float GetEffectiveCoverDuration() const { return EffectiveCoverDuration; }

	UFUNCTION(BlueprintPure, Category="Ter|Area Transition")
	float GetEffectiveRevealDuration() const { return EffectiveRevealDuration; }

	/** Map wave PP instance (room patterns with bUseMapWave), null otherwise. */
	UFUNCTION(BlueprintPure, Category="Ter|Area Transition")
	UMaterialInstanceDynamic* GetPatternMID() const { return PatternMID; }

	/** Map floor radius in cells (bMapFloorTiles with the map wave); 0 when the floor stays inside the room. */
	UFUNCTION(BlueprintPure, Category="Ter|Area Transition")
	int32 GetMapFloorCells() const;

	/** Debug / test listeners. The flow contract is ReportPhaseComplete. */
	UPROPERTY(BlueprintAssignable, Category="Ter|Area Transition")
	FTerAreaTransitionEffectSignal OnCovered;

	UPROPERTY(BlueprintAssignable, Category="Ter|Area Transition")
	FTerAreaTransitionEffectSignal OnRevealed;

	/** Allow a Blueprint child to mute the inherited sound set. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Transition Sound")
	bool bPlayTransitionSounds = false;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Transition Sound", meta=(EditCondition="bPlayTransitionSounds"))
	FTerAreaTransitionSounds TransitionSounds;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Transition Sound", meta=(ClampMin="0.01", Units="s"))
	float WaveLayerInterval = 0.16f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Transition Sound", meta=(ClampMin="0"))
	int32 WaveLayerMaxCount = 12;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Transition Sound", meta=(ClampMin="0.01", Units="s"))
	float TileHitInterval = 0.11f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Transition Sound", meta=(ClampMin="0"))
	int32 TileHitMaxCount = 12;

	// ---- Pattern (assets) ----
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Pattern")
	TObjectPtr<UMaterialParameterCollection> TransitionMPC;

	/** Screen pattern added to the PostProcess component at BeginPlay. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Pattern")
	TObjectPtr<UMaterialInterface> PatternMaterial;

	/** Whiteout added to the PostProcess component for room patterns. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Pattern")
	TObjectPtr<UMaterialInterface> FlashMaterial;

	/** Overlay on the player's skeletal mesh while the transition runs. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Pattern")
	TObjectPtr<UMaterialInterface> GhostMaterial;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Pattern")
	TObjectPtr<UMaterialInterface> RoomMaterial;

	/** Applied to Room at BeginPlay (a 100 cm cube; instances scale it to CellSize x TileThickness). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Pattern")
	TObjectPtr<UStaticMesh> RoomTileMesh;

	/** Applied to UnderPlane at BeginPlay: the void below the room. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Pattern")
	TObjectPtr<UStaticMesh> UnderPlaneMesh;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Pattern")
	TObjectPtr<UMaterialInterface> UnderPlaneMaterial;

	/**
	 * Replaces every player mesh slot while isolated (one MID). Swapped at cover start + PlayerSwapDelay (whiteout peak).
	 * At reveal start its SolidStart/SolidTime turn it solid, then the original slots come back under PlayerRestoreMaterial.
	 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Pattern")
	TObjectPtr<UMaterialInterface> HoloPlayerMaterial;

	/**
	 * Translucent overlay put on the player's meshes when the holo material is removed at reveal: it starts as the solid holo
	 * silhouette and dithers away bottom-up, showing the original materials underneath. Expects DitherOrigin/DitherFrontStart/
	 * DitherFrontSpeed/DitherBand. None = the original materials come back at once.
	 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Pattern")
	TObjectPtr<UMaterialInterface> PlayerRestoreMaterial;

	/** Reveal start: seconds for the holo player to turn from the sparse dither back into a solid silhouette (HoloPlayerMaterial SolidStart/SolidTime). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Pattern", meta=(ClampMin="0.0"))
	float PlayerSolidTime = 0.25f;

	/** Seconds for the restore overlay to dither away after the solid silhouette. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Pattern", meta=(ClampMin="0.05"))
	float PlayerRestoreTime = 0.5f;

	/** Applied to CeilingBlocks at BeginPlay (bUseCeilingBlocks). Reads per-instance data [i, j, random, N, block cell, room cell]. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Pattern")
	TObjectPtr<UMaterialInterface> CeilingBlockMaterial;

	/** Treadmill tile room with lights and hidden surroundings. Room patterns derive their durations from Room Timing. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Pattern")
	bool bUseRoom = false;

	/** Non-room patterns: keep the actor on the player while active. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Pattern")
	bool bFollowPlayer = true;

	/** Non-room patterns only. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Pattern", meta=(ClampMin="0.05"))
	float CoverDuration = 1.0f;

	/** Non-room patterns only. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Pattern", meta=(ClampMin="0.05"))
	float RevealDuration = 2.2f;

	/** Delay from cover start to the player material swap; match the whiteout peak (FlashIn * 0.5). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Pattern", meta=(ClampMin="0.0"))
	float PlayerSwapDelay = 0.125f;

	// ---- Room layout ----
	/** Room half size in cells (1-4). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Room Layout", meta=(ClampMin="1", ClampMax="4"))
	float RoomHalfCells = 3.0f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Room Layout")
	bool bUseWalls = true;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Room Layout")
	bool bUseCeiling = true;

	/** Open space: floating blocks at ceiling height that bob slowly (CeilingBlockMaterial). They appear after CeilDelay like the ceiling. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Room Layout|Ceiling Blocks")
	bool bUseCeilingBlocks = false;

	/** Blocks per axis. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Room Layout|Ceiling Blocks", meta=(ClampMin="2", ClampMax="24"))
	int32 CeilingBlockGridN = 12;

	/** Block grid pitch (cm). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Room Layout|Ceiling Blocks", meta=(ClampMin="50.0"))
	float CeilingBlockCell = 400.0f;

	/** Block center height above the floor (cm). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Room Layout|Ceiling Blocks")
	float CeilingBlockHeight = 900.0f;

	/** Random block footprint as a fraction of the pitch (min, max). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Room Layout|Ceiling Blocks")
	FVector2D CeilingBlockSizeRange = FVector2D(0.45, 0.95);

	/** Random block thickness in cm (min, max). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Room Layout|Ceiling Blocks")
	FVector2D CeilingBlockThicknessRange = FVector2D(60.0, 260.0);

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Room Layout|Ceiling Blocks")
	int32 CeilingBlockSeed = 1337;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Room Layout")
	ETerTransitionWallOpenMode WallOpenMode = ETerTransitionWallOpenMode::DoubleDoor;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Room Layout")
	bool bDoorInward = false;

	/** Double door / side close split at the player instead of the wall center. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Room Layout")
	bool bSplitAtPlayer = false;

	/** Seconds from the first to the last opening tile; clamped to 70% of StepDuration. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Room Layout", meta=(ClampMin="0.0"))
	float WallOpenSpread = 0.25f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Room Layout")
	ETerTransitionWallRiseMode WallRiseMode = ETerTransitionWallRiseMode::TiltUp;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Room Layout")
	bool bWallRiseTopDown = false;

	/** Must match the room material's GridN (instances per axis). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Room Layout|Grid", meta=(ClampMin="4"))
	int32 GridN = 14;

	/** Must match the room material's Rows. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Room Layout|Grid", meta=(ClampMin="1"))
	int32 WallRows = 3;

	/** Must match the room material's Cell. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Room Layout|Grid", meta=(ClampMin="10.0"))
	float CellSize = 200.0f;

	/** Must match the room material's Thick. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Room Layout|Grid", meta=(ClampMin="1.0"))
	float TileThickness = 12.0f;

	// ---- Room timing (seconds) ----
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Room Timing", meta=(ClampMin="0.01"))
	float TileFlipTime = 0.35f;

	/** Cells per second. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Room Timing", meta=(ClampMin="0.1"))
	float FloorWaveSpeed = 10.0f;

	/** Seconds before the walls rise. With the map wave it counts from the moment the wave reaches MapRadius (tile spread → walls gap). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Room Timing", meta=(ClampMin="0.0"))
	float WallDelay = 0.3f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Room Timing", meta=(ClampMin="0.0"))
	float WallRowSpread = 0.2f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Room Timing", meta=(ClampMin="0.0"))
	float CeilDelay = 0.7f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Room Timing", meta=(ClampMin="0.0"))
	float RevealWallDelay = 0.1f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Room Timing", meta=(ClampMin="0.0"))
	float RevealFloorDelay = 0.3f;

	// ---- Room tuning ----
	/** Wall opens a step when the player is closer than this (cells). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Room Tuning")
	float OpenCells = 2.5f;

	/** Back wall follows when farther than this (cells). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Room Tuning")
	float FarCells = 3.5f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Room Tuning", meta=(ClampMin="0.05"))
	float StepDuration = 0.35f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Room Tuning")
	float SkyDim = 0.0f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Room Tuning")
	float SunDim = 0.0f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Room Tuning", meta=(ClampMin="0.01"))
	float LightFadeTime = 0.3f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Room Tuning")
	float KeyIntensity = 3000.0f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Room Tuning")
	float FillIntensity = 1200.0f;

	/** Floor top above the capsule bottom (cm). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Room Tuning")
	float FloorLift = 1.0f;

	/** Legacy ground/Landscape query only; room hiding and object dissolve use render bounds. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Room Tuning")
	TArray<TEnumAsByte<EObjectTypeQuery>> HideObjectTypes;

	// ---- Map wave (room patterns) ----
	/**
	 * Room patterns: PatternMaterial runs as a MID that turns the map into tiles along a wave from the player (cover),
	 * then dissolves the real map back in along the same kind of wave (reveal). Nearby actors are hidden only while isolated.
	 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Map Wave")
	bool bUseMapWave = true;

	/**
	 * The floor is covered by real room tiles out to MapRadius (they flip in and out with the wave) instead of the PP tile look.
	 * Vertical faces stay PP. While isolated, actors within MapRadius are hidden: they would cut silhouettes into the floor.
	 * Keep FloorWaveSpeed equal to MapWaveSpeed. The floor reaches at most 32 cells.
	 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Map Wave")
	bool bMapFloorTiles = false;

	/**
	 * Swapped onto moving objects while they dissolve (dither front from the player; real transparency), and onto enemies
	 * spawned when the transition releases its spawn hold. Expects DitherOrigin/DitherFrontStart/DitherFrontSpeed/DitherBand/DitherAppear.
	 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Map Wave")
	TObjectPtr<UMaterialInterface> ObjectDissolveMaterial;

	/**
	 * Static actors within MapRadius whose largest bounds dimension is at most this (cm) count as objects and dither like moving ones;
	 * larger ones are terrain and flip to map tiles. Actor tag TerTransitionObject forces object, TerTransitionTerrain forces terrain.
	 * Anything overlapping the room dithers regardless.
	 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Map Wave", meta=(ClampMin="0.0"))
	float DissolveMaxObjectSize = 800.0f;

	/**
	 * Larger static actors also dither when they come this close (cm, nearest edge) and rise more than 150 cm above the room floor
	 * (pillars, walls, buildings). Flat ground stays map tiles. 0 = follow the PP fog: the pattern MI's VoidFogEnd while its fog is on.
	 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Map Wave", meta=(ClampMin="0.0"))
	float TerrainDissolveRadius = 0.0f;

	/** A bright wave runs out from the player once the map has been revealed (the reveal waits for it). Look: PP MI EndPulse*. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Map Wave")
	bool bEndPulse = true;

	/** Cells per second. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Map Wave", meta=(ClampMin="0.1"))
	float EndPulseSpeed = 25.0f;

	/** How far the pulse runs (cm). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Map Wave", meta=(ClampMin="100.0"))
	float EndPulseRadius = 3000.0f;

	/** Seconds after the reveal front has crossed MapRadius; negative starts earlier (never before reveal start). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Map Wave")
	float EndPulseDelay = 0.0f;

	/** Cells per second of the object dissolve front. Faster than MapWaveSpeed: objects vanish just before the tiles reach them. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Map Wave", meta=(ClampMin="0.1"))
	float ObjectWaveSpeed = 20.0f;

	/** Width (cm) of the object dither band. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Map Wave", meta=(ClampMin="1.0"))
	float ObjectDissolveBand = 150.0f;

	/** Wave reach (cm). Pixels farther away switch together with this ring. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Map Wave", meta=(ClampMin="100.0"))
	float MapRadius = 3000.0f;

	/** Cells per second. Match FloorWaveSpeed so the map front lines up with the room floor tiles. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Map Wave", meta=(ClampMin="0.1"))
	float MapWaveSpeed = 10.0f;

	/** Cover: the tiled map fades to void over the last seconds of the cover. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Map Wave", meta=(ClampMin="0.01"))
	float MapVoidFadeTime = 0.3f;

	/** Reveal: the void turns into the tiled map over these seconds before the front dissolves it. Keep it under RevealWallDelay + RevealFloorDelay. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Map Wave", meta=(ClampMin="0.01"))
	float MapTileInTime = 0.3f;

	/**
	 * Custom stencil written on the player, the room and moving objects (they dither themselves) so the map wave leaves them untouched.
	 * 246 and 255 are taken by other systems.
	 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Map Wave", meta=(ClampMin="1", ClampMax="255"))
	int32 MapExcludeStencil = 247;

	// ---- Debug ----
	/** Runs cover → DebugLoadSeconds → reveal by itself and destroys itself (test driver). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Debug", meta=(ExposeOnSpawn="true"))
	bool bDebugAutoRun = false;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Debug", meta=(ExposeOnSpawn="true"))
	TObjectPtr<AActor> DebugMoveTarget;

	/** Debug auto-run: stay isolated until DebugReleaseHold. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Debug", meta=(ExposeOnSpawn="true"))
	bool bHoldIsolation = false;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Debug")
	float DebugLoadSeconds = 2.0f;

	// ---- Components ----
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Components")
	TObjectPtr<USceneComponent> RoomRoot;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Components")
	TObjectPtr<UInstancedStaticMeshComponent> Room;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Components")
	TObjectPtr<UInstancedStaticMeshComponent> CeilingBlocks;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Components")
	TObjectPtr<UStaticMeshComponent> UnderPlane;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Components")
	TObjectPtr<URectLightComponent> KeyLight;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Components")
	TObjectPtr<URectLightComponent> FillLightA;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Components")
	TObjectPtr<URectLightComponent> FillLightB;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Components")
	TObjectPtr<UPostProcessComponent> PostProcess;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Components")
	TObjectPtr<UTerSoundCatalogComponent> SoundCatalogComponent;

protected:
	/** Extra presentation hooks for Blueprint children. */
	UFUNCTION(BlueprintImplementableEvent, Category="Ter|Area Transition")
	void OnCoverBegin();

	UFUNCTION(BlueprintImplementableEvent, Category="Ter|Area Transition")
	void OnIsolated();

	UFUNCTION(BlueprintImplementableEvent, Category="Ter|Area Transition")
	void OnRevealBegin();

	UFUNCTION(BlueprintImplementableEvent, Category="Ter|Area Transition")
	void OnRevealEnd();

	UFUNCTION(BlueprintImplementableEvent, Category="Ter|Area Transition")
	void OnAborted();

private:
	void HandleCoverTimer();
	void HandleRevealTimer();
	void HandleSwapTimer();
	void HandleRescanTimer();
	void HandleDebugLoaded();

	void CleanupAll();
	void ClearTimers();
	void StartCoverSounds();
	void StartRevealSounds();
	void PlayTransitionSound(FGameplayTag SoundTag);
	void ScheduleTransitionSound(FGameplayTag SoundTag, double PlayTime, FTimerHandle& Timer);
	void ScheduleWaveRepeats(FGameplayTag SoundTag, float Interval, int32 MaxCount, double WaveEndTime, FTimerHandle& Timer);
	void StopTransitionSounds(float FadeOutTime);
	void ConfigureRoomIsolation();
	void ComputeRoomConfig();
	void AlignToPawn();
	void BuildRoomInstances();
	void BuildCeilingBlocks();
	void SetRoomVisible(bool bVisible);
	void TickRoom(double Now);
	void WriteRoomMPC();
	void WriteOriginMPC();
	void UpdateLights(double Now);
	void DimLights();
	void RestoreLights();
	void HideRoomActors();
	void TryHideRoomActor(AActor* Actor, const TArray<AActor*>& Ignored, double FogRadius);
	void StartCandidateTracking();
	void StopCandidateTracking();
	void RefreshRenderCandidates();
	void HandleActorSpawned(AActor* Actor);
	void HandleLevelAdded(ULevel* Level, UWorld* World);
	void HideActor(AActor* Actor, bool bDissolve = false);
	void RestoreHidden();
	void RestoreHiddenStatic();
	void CollectDissolveActors();
	void TryCollectDissolveActor(AActor* Actor, const TArray<AActor*>& Ignored, double TerrainRadius);
	void ScheduleGroundDither();
	void HandleGroundDitherTimer();
	void HandleGroundHiddenTimer();
	void CancelGroundDithers();
	void TickMapWave(double Now);
	void MarkActorStencil(AActor* Actor, int32 Value);
	void GetIgnoredActors(TArray<AActor*>& OutIgnored, bool bIgnoreGround = true) const;
	double MapFrontRadius(double Now) const;
	static bool IsMovingObject(const AActor* Actor);
	void BeginObjectDither(AActor* Actor, bool bAppear);
	void HandleDitherFinished(AActor* Actor, bool bAppear);
	void FinishDisappearingDithers();
	void CancelDithers();
	void ReleaseSpawnHold(bool bWithAppearance);
	void ApplyGhost();
	void ClearGhost();
	void SwapPlayer();
	void RestorePlayer();
	void HandlePlayerSolidTimer();
	void HandlePlayerRestoreTimer();
	void ClearPlayerRestoreOverlays();
	/** Bottom of the player capsule (restore dither origin). */
	FVector GetPlayerFeet() const;
	bool IsDissolveObject(const AActor* Actor, double TerrainRadius) const;
	/** Radius (cm) inside which standing terrain dithers; 0 = off. */
	double GetTerrainDissolveRadius() const;
	double GetFogHideRadius() const;
	double GetMapFrontTime() const;
	/** Seconds from reveal start to the end pulse; negative when there is none. */
	double GetEndPulseStart() const;
	float GetPlayerRestoreDuration() const;
	bool UsesMapWave() const;
	void SetupMapWave();
	void WriteMapWaveParams() const;
	void MarkPlayerStencil();
	void RestorePlayerStencil();
	void SetMPCScalar(FName Name, float Value) const;
	void SetMPCVector(FName Name, const FLinearColor& Value) const;
	APawn* GetPlayerPawn() const;

	ETerAreaTransitionEffectState State = ETerAreaTransitionEffectState::Idle;
	FGuid CoverRequestId;
	FGuid CoverPhaseId;
	FGuid RevealRequestId;
	FGuid RevealPhaseId;
	double CoverStartTime = -1.0;
	double RevealStartTime = -1.0;
	float EffectiveCoverDuration = 0.0f;
	float EffectiveRevealDuration = 0.0f;

	FTerTransitionRoomSim RoomSim;
	FTerTransitionRoomSim::FLimits RoomLimits;
	FVector2D Scroll = FVector2D::ZeroVector;

	FTimerHandle CoverTimer;
	FTimerHandle RevealTimer;
	FTimerHandle SwapTimer;
	FTimerHandle RescanTimer;
	FTimerHandle DebugLoadTimer;
	FTimerHandle PlayerRestoreTimer;
	FTimerHandle GroundHiddenTimer;
	FTimerHandle FlashSoundTimer;
	FTimerHandle WallSoundTimer;
	FTimerHandle WaveLayerSoundTimer;
	FTimerHandle TileHitSoundTimer;
	FTimerHandle MapRestoreSoundTimer;
	FTimerHandle EndPulseSoundTimer;
	TArray<TWeakObjectPtr<UAudioComponent>> PhaseSounds;
	TArray<TWeakObjectPtr<UAudioComponent>> FadingSounds;

	double GroundDitherStartTime = 0.0;
	double GroundDitherEndTime = 0.0;

	TArray<FTerAreaTransitionHiddenActor> HiddenActors;

	// Keep hidden/out-of-range actors too, so the timer can catch visibility changes and movement without world searches.
	TSet<TWeakObjectPtr<AActor>> RenderCandidates;
	FDelegateHandle ActorSpawnedHandle;
	FDelegateHandle LevelAddedHandle;

	/** Moving objects stencil-marked at cover start, dithered out when the object front reaches them. */
	TArray<TWeakObjectPtr<AActor>> PendingDissolve;

	TArray<TWeakObjectPtr<UTerTransitionDitherComponent>> ActiveDithers;

	/** This presenter owns the world's enemy spawn hold (taken at map-wave cover, released at reveal end / cleanup). */
	bool bHeldSpawns = false;

	/** Ground found below the player at cover start; map-floor patterns hide it late in cover. */
	TWeakObjectPtr<AActor> GroundActor;
	TArray<TWeakObjectPtr<AActor>> GroundDissolveActors;
	TArray<TWeakObjectPtr<UTerTransitionDitherComponent>> GroundDithers;

	UPROPERTY(Transient)
	TArray<FTerAreaTransitionSavedSlot> SavedSlots;

	bool bPlayerSwapped = false;

	/** One instance of HoloPlayerMaterial for every swapped slot (the reveal drives its SolidStart). */
	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> PlayerHoloMID;

	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> PlayerRestoreMID;

	/** Overlay materials the restore overlay replaced (Index unused). */
	UPROPERTY(Transient)
	TArray<FTerAreaTransitionSavedSlot> SavedOverlays;

	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> PatternMID;

	TArray<FTerAreaTransitionSavedStencil> SavedStencils;

	TWeakObjectPtr<UMeshComponent> GhostMesh;

	UPROPERTY(Transient)
	TObjectPtr<UMaterialInterface> PrevOverlay;

	bool bLightsDimmed = false;
	TWeakObjectPtr<USkyLightComponent> SkyComp;
	TWeakObjectPtr<ULightComponent> SunComp;
	float PrevSkyIntensity = 0.0f;
	float PrevSunIntensity = 0.0f;
};
