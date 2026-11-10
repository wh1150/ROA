#pragma once

#include "World/Event/TerAreaTransitionPresenter.h"
#include "World/Event/TerTransitionRoomSim.h"
#include "Engine/EngineTypes.h"
#include "TerAreaTransitionEffectPresenter.generated.h"

class UInstancedStaticMeshComponent;
class ULightComponent;
class UMaterialInterface;
class UMaterialParameterCollection;
class UMeshComponent;
class UPostProcessComponent;
class URectLightComponent;
class USkyLightComponent;
class UStaticMesh;
class UStaticMeshComponent;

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

	/** Debug / test listeners. The flow contract is ReportPhaseComplete. */
	UPROPERTY(BlueprintAssignable, Category="Ter|Area Transition")
	FTerAreaTransitionEffectSignal OnCovered;

	UPROPERTY(BlueprintAssignable, Category="Ter|Area Transition")
	FTerAreaTransitionEffectSignal OnRevealed;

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

	/** Replaces every player mesh slot while isolated. Swapped at cover start + PlayerSwapDelay (whiteout peak), restored at reveal start. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Pattern")
	TObjectPtr<UMaterialInterface> HoloPlayerMaterial;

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

	/** Object types hidden around the room while isolated. Pawns in range are hidden regardless of type. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Room Tuning")
	TArray<TEnumAsByte<EObjectTypeQuery>> HideObjectTypes;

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
	TObjectPtr<UStaticMeshComponent> UnderPlane;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Components")
	TObjectPtr<URectLightComponent> KeyLight;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Components")
	TObjectPtr<URectLightComponent> FillLightA;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Components")
	TObjectPtr<URectLightComponent> FillLightB;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Components")
	TObjectPtr<UPostProcessComponent> PostProcess;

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
	void ComputeRoomConfig();
	void AlignToPawn();
	void BuildRoomInstances();
	void SetRoomVisible(bool bVisible);
	void TickRoom(double Now);
	void WriteRoomMPC();
	void WriteOriginMPC();
	void UpdateLights(double Now);
	void DimLights();
	void RestoreLights();
	void HideRoomActors();
	void HideActor(AActor* Actor);
	void RestoreHidden();
	void ApplyGhost();
	void ClearGhost();
	void SwapPlayer();
	void RestorePlayer();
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

	TArray<TWeakObjectPtr<AActor>> HiddenActors;

	UPROPERTY(Transient)
	TArray<FTerAreaTransitionSavedSlot> SavedSlots;

	bool bPlayerSwapped = false;

	TWeakObjectPtr<UMeshComponent> GhostMesh;

	UPROPERTY(Transient)
	TObjectPtr<UMaterialInterface> PrevOverlay;

	bool bLightsDimmed = false;
	TWeakObjectPtr<USkyLightComponent> SkyComp;
	TWeakObjectPtr<ULightComponent> SunComp;
	float PrevSkyIntensity = 0.0f;
	float PrevSunIntensity = 0.0f;
};
