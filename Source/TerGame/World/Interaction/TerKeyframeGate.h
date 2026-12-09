#pragma once

#include "GameFramework/Actor.h"
#include "GameplayTagContainer.h"
#include "Math/InterpCurve.h"
#include "World/Event/TerEventActivatable.h"
#include "TerKeyframeGate.generated.h"

class ATerInteractableActor;
class UAudioComponent;
class UBoxComponent;
class UCurveFloat;
class UNiagaraComponent;
class UNiagaraSystem;
class UPrimitiveComponent;
class USceneComponent;
class UTerSoundCatalogComponent;

/** One moving part: its relative pose at every stage (stage 0 = closed, last = fully open). */
USTRUCT(BlueprintType)
struct FTerKeyframeTrack
{
	GENERATED_BODY()

	/** Name of the component (in this actor) the track drives. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Gate")
	FName Component;

	/** Relative locations per stage. Interpolated like a spline (auto tangents) through every stage. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Gate")
	TArray<FVector> Locations;

	/** Relative rotations per stage. Each axis takes the short way from one stage to the next. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Gate")
	TArray<FRotator> Rotations;
};

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FTerKeyframeGateMoveEvent, bool, bOpening);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FTerKeyframeGateNotifyEvent, FName, NotifyName, bool, bOpening);

USTRUCT(BlueprintType)
struct FTerKeyframeGateNotify
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Gate")
	FName Name;

	/** When it fires, as normalized time (seconds = Progress x OpenDuration). Zero is closed and one is open, in both lists. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Gate", meta=(ClampMin="0.0", ClampMax="1.0"))
	float Progress = 0.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Gate|Sound", meta=(Categories="Ter.Sound"))
	FGameplayTag SoundTag;

	/** Optional scene component name for sound placement. Defaults to the gate root. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Gate|Sound")
	FName SoundComponent;

	/** Spawned attached to NiagaraComponent, so it rides along with that part's track. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Gate|Niagara")
	TObjectPtr<UNiagaraSystem> NiagaraSystem;

	/** Optional scene component name to attach the effect to. Defaults to the gate root. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Gate|Niagara")
	FName NiagaraComponent;

	/** Placement relative to NiagaraComponent. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Gate|Niagara")
	FVector NiagaraOffset = FVector::ZeroVector;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Gate|Niagara")
	FRotator NiagaraRotation = FRotator::ZeroRotator;

	/** Keep the sound and the Niagara effect running until this movement ends (sound loops, effect deactivates at the end). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Gate|Lifetime")
	bool bLoopUntilMovementEnds = false;

	/**
	 * Stop the sound and deactivate the Niagara effect at EndProgress. Without it, one-shots play out on their own;
	 * a Niagara system that loops forever then needs bLoopUntilMovementEnds or an end marker.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Gate|Lifetime")
	bool bUseEndProgress = false;

	/** Normalized time where the sound and effect stop. Must lie ahead of Progress in the moving direction (above it when opening, below it when closing); otherwise it is ignored. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Gate|Lifetime", meta=(EditCondition="bUseEndProgress", ClampMin="0.0", ClampMax="1.0"))
	float EndProgress = 1.0f;

	/** Sound fade-out at the end marker. The Niagara effect deactivates and lets its live particles finish. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Gate|Lifetime", meta=(EditCondition="bUseEndProgress", ClampMin="0.0", Units="s"))
	float EndFadeOutTime = 0.12f;
};

/**
 * A door whose parts follow keyframed poses (e.g. Close -> Open 1 -> Open 2 -> Open) captured from placed meshes.
 * Open/Close play the stages forward/backward; reversing mid-way turns back from the current pose.
 */
UCLASS(Blueprintable)
class TERGAME_API ATerKeyframeGate : public AActor, public ITerEventActivatable
{
	GENERATED_BODY()

public:
	ATerKeyframeGate();
	virtual void OnConstruction(const FTransform& Transform) override;
	virtual void Tick(float DeltaSeconds) override;

	UFUNCTION(BlueprintCallable, Category="Gate")
	void OpenGate();

	UFUNCTION(BlueprintCallable, Category="Gate")
	void CloseGate();

	UFUNCTION(BlueprintPure, Category="Gate")
	bool IsOpenRequested() const { return bOpenRequested; }

	/** SetEventActive(true) opens, false closes. bImmediate snaps to the end pose. */
	virtual void SetEventActive_Implementation(bool bActive, bool bImmediate) override;
	virtual bool IsEventActive_Implementation() const override;

	/** Fires when the door starts moving (e.g. to turn on beacons). */
	UPROPERTY(BlueprintAssignable, Category="Gate")
	FTerKeyframeGateMoveEvent OnGateMoveStarted;

	/** Fires when the door reaches the fully open or fully closed pose. */
	UPROPERTY(BlueprintAssignable, Category="Gate")
	FTerKeyframeGateMoveEvent OnGateMoveFinished;

	UPROPERTY(BlueprintAssignable, Category="Gate|Notifies")
	FTerKeyframeGateNotifyEvent OnGateNotify;

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Gate|Sound")
	TObjectPtr<UTerSoundCatalogComponent> SoundCatalogComponent;

	/** Fired while opening, as the pose rises from 0 to 1. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Gate|Notifies", meta=(TitleProperty="Name"))
	TArray<FTerKeyframeGateNotify> OpeningNotifies;

	/** Fired while closing, as the pose falls from 1 to 0. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Gate|Notifies", meta=(TitleProperty="Name"))
	TArray<FTerKeyframeGateNotify> ClosingNotifies;

	/** A player-controlled pawn entering this box opens the gate (move/resize it per instance). */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Gate|Proximity")
	TObjectPtr<UBoxComponent> ProximityTrigger;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Gate|Proximity")
	bool bOpenOnProximity = true;

	/** Close again once no player-controlled pawn is inside the trigger. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Gate|Proximity", meta=(EditCondition="bOpenOnProximity"))
	bool bCloseWhenPlayerLeaves = true;

	/**
	 * Placed buttons that open this gate. Each must carry a "Set Event Active" interaction action; the gate joins its
	 * Targets on BeginPlay. A button can also list gates in that action's Targets itself, so one button opens many gates.
	 */
	UPROPERTY(EditInstanceOnly, BlueprintReadOnly, Category="Gate|Buttons")
	TArray<TObjectPtr<ATerInteractableActor>> Buttons;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Gate|Keyframes")
	TArray<FTerKeyframeTrack> Tracks;

	/** When each stage is reached, as normalized time (seconds = value x OpenDuration). One entry per stage, starting at 0, ending at 1 and rising; otherwise stages are evenly spaced. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Gate|Keyframes")
	TArray<float> StageTimes = {0.0f, 0.25f, 0.72f, 1.0f};

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Gate", meta=(ClampMin="0.05", Units="s"))
	float OpenDuration = 4.0f;

	/** Easing inside each stage. X: time within the stage (0..1), Y: travel within the stage (0..1). Unset eases in and out of every stage. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Gate")
	TObjectPtr<UCurveFloat> OpenCurve;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Gate")
	bool bStartOpened = false;

	/** Warning beacon rotors (scene components carrying the beacon lights): shown and spun about their own Z only while the door moves. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Gate|Beacon")
	TArray<FName> BeaconRotors;

	/** Beacon lens meshes, lit only while the door moves: custom primitive data 0 = lit, 1 = spin speed. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Gate|Beacon")
	TArray<FName> BeaconLenses;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Gate|Beacon", meta=(Units="DegreesPerSecond"))
	float BeaconSpinSpeed = 540.0f;

	/** Editor only: scrub the door pose in the level by normalized time (0 = closed, 1 = open). Ignored during play. */
	UPROPERTY(EditAnywhere, Category="Gate|Preview", meta=(ClampMin="0.0", ClampMax="1.0", UIMin="0.0", UIMax="1.0"))
	float PreviewAlpha = 0.0f;

private:
	struct FResolvedTrack
	{
		TWeakObjectPtr<USceneComponent> Component;
		FInterpCurveVector Location;
		FInterpCurveVector Rotation;
	};

	void BuildTracks();
	void RegisterWithButtons();
	void ApplyPose(float Time);
	float TimeToKey(float Time) const;
	void StartMoving(bool bOpen, bool bImmediate);
	void DispatchMovementNotifies(float Previous, float Current, bool bOpening, uint32 Revision, bool bAtStart = false);
	const TArray<FTerKeyframeGateNotify>& GetNotifies(bool bOpening) const { return bOpening ? OpeningNotifies : ClosingNotifies; }
	USceneComponent* FindNotifyComponent(FName ComponentName) const;
	void PlayNotify(const FTerKeyframeGateNotify& Notify, bool bOpening);
	void PlayNotifySound(const FTerKeyframeGateNotify& Notify, bool bEnds);
	void SpawnNotifyNiagara(const FTerKeyframeGateNotify& Notify, bool bEnds);
	void ResumeMovementLoop(bool bOpening);
	void StopEndedEffects(bool bOpening);
	void StopMovementEffects(float FadeOutTime = 0.0f);
	void SetBeacons(bool bOn);
	bool IsPlayerInside() const;

	UFUNCTION()
	void OnTriggerBeginOverlap(UPrimitiveComponent* Component, AActor* OtherActor, UPrimitiveComponent* OtherComponent,
		int32 OtherBodyIndex, bool bFromSweep, const FHitResult& Hit);

	UFUNCTION()
	void OnTriggerEndOverlap(UPrimitiveComponent* Component, AActor* OtherActor, UPrimitiveComponent* OtherComponent,
		int32 OtherBodyIndex);

	TArray<FResolvedTrack> Resolved;
	TArray<TWeakObjectPtr<USceneComponent>> BeaconRotorComponents;
	TArray<TWeakObjectPtr<UPrimitiveComponent>> BeaconLensComponents;
	int32 StageCount = 0;
	float TimeAlpha = 0.0f;
	float PoseProgress = 0.0f;
	float NotifyProgress = 0.0f;
	uint32 MoveRevision = 0;
	bool bOpenRequested = false;
	TWeakObjectPtr<UAudioComponent> MovementSound;
	TArray<TWeakObjectPtr<UNiagaraComponent>> MovementEffects;

	/** Sounds and effects started by notifies with an end marker, stopped once the pose reaches it. */
	struct FEndingEffect
	{
		TWeakObjectPtr<UAudioComponent> Audio;
		TWeakObjectPtr<UNiagaraComponent> Niagara;
		float EndProgress = 1.0f;
		float FadeOutTime = 0.0f;
	};
	TArray<FEndingEffect> EndingEffects;
};
