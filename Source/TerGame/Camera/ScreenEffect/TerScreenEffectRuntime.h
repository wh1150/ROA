#pragma once

#include "Camera/CameraModifier.h"
#include "Camera/ScreenEffect/TerScreenEffect.h"
#include "Engine/Scene.h"
#include "Camera/ScreenEffect/TerScreenEffectChannel.h"
#include "Misc/Optional.h"
#include "TerScreenEffectRuntime.generated.h"

enum class ETerScreenEffectKind : uint8
{
	Other,
	FOV,
	Shake,
	Offset,
	Align,
	PostProcessMaterial,
	Reference
};

class UTerScreenEffectPostProcessMaterial;

class UMaterialInterface;

class UMaterialInstanceDynamic;

/** Mutable operation state only. Definition points directly into the library asset. */
USTRUCT()
struct FTerScreenEffectState
{
	GENERATED_BODY()

	UPROPERTY()
	TObjectPtr<UTerScreenEffectElement> Definition;

	UPROPERTY()
	TObjectPtr<UCameraShakeBase> Shake;

	ETerScreenEffectKind Kind = ETerScreenEffectKind::Other;

	int32 SourceIndex = INDEX_NONE;

	int32 MaterialIndex = INDEX_NONE;

	FGameplayTag EntryTag;

	int32 Parent = INDEX_NONE;

	float Age = 0.0f;

	float StopAge = 0.0f;

	float StopSample = 0.0f;

	float StopEnvelope = 1.0f;

	float StopWeight = 1.0f;

	float StopSuppression = 1.0f;

	float Sample = 0.0f;

	float Envelope = 1.0f;

	float Weight = 1.0f;

	float PreviousProgress = 0.0f;

	float Suppression = 1.0f;

	float LastLoop = -1.0f;

	float ShakeLoop = -2.0f;

	float EffectiveRequestDuration = 0.0f;

	float ActiveDelta = 0.0f;

	float SelectionAge = 0.0f;

	FVector OffsetFrom = FVector::ZeroVector;

	FVector LastOffset = FVector::ZeroVector;

	FVector StopOffset = FVector::ZeroVector;

	int32 CycleSerial = 0;

	int32 ParentCycle = INDEX_NONE;

	bool bOffsetSelected = false;

	bool bFinishAfterApply = false;

	bool bStarted = false;

	bool bStopping = false;

	bool bParentStopping = false;

	bool bReplaced = false;

	bool bShakeStarted = false;

	bool bAppliedLookBlock = false;

	bool bDone = false;

	bool IsStopping() const;

	void ResetShake(bool bReleaseInstance = true);

	void ResetRuntimeEffects(bool bReleaseShake = true);

	FTerScreenEffectClaim Claim;
};

/** One reusable MID per authored material per camera, retained for the camera lifetime. */
USTRUCT()
struct FTerScreenEffectMaterialState
{
	GENERATED_BODY()

	UPROPERTY(Transient)
	TObjectPtr<UMaterialInterface> Material;

	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> MID;

	UPROPERTY(Transient)
	FPostProcessSettings Settings;

	TArray<FName> ParameterNames;

	TArray<TOptional<float>> ParameterValues;

	FName FocusParameterName = NAME_None;

	// Frame-local pointer, selected after playback arrays have stopped changing.
	FTerScreenEffectState* SelectedState = nullptr;

	uint64 SelectionSerial = 0;
};

USTRUCT()
struct FTerScreenEffectPlayback
{
	GENERATED_BODY()

	UPROPERTY()
	TObjectPtr<UTerScreenEffectLibrary> Library;

	UPROPERTY()
	TArray<FTerScreenEffectState> Elements;

	TWeakObjectPtr<AActor> Instigator;

	TWeakObjectPtr<APawn> Target;

	FGameplayTag EntryTag;

	int32 Id = 0;

	int64 Order = 0;

	float RequestDuration = 0.0f;

	float RadiusAttenuation = 1.0f;

	bool bAllowDuringCinematic = false;
	bool bSuppressAlign = false;

	bool bHasFocus = false;

	FVector FocusLocation = FVector::ZeroVector;

	bool bHasImpactPoint = false;

	FVector ImpactPoint = FVector::ZeroVector;
};

struct FTerScreenEffectContext
{
	ATerPlayerCameraManager* Camera = nullptr;

	class UTerCameraModifier_ScreenEffect* Runtime = nullptr;

	APlayerController* Controller = nullptr;

	FTerScreenEffectPlayback* Playback = nullptr;

	FMinimalViewInfo* POV = nullptr;

	float DeltaTime = 0.0f;

	float RadiusAttenuation = 1.0f;

	bool bApplyOffset = false;

	bool bApplyAlign = false;

	bool bBlockLook = false;

	UWorld* GetEffectWorld() const;

	APawn* GetTargetPawn() const;

	bool GetFocusLocation(ETerScreenEffectFocusSource Source, FVector& OutLocation) const;

	bool GetTargetBounds(APawn* Target, FBox& Bounds) const;

	bool GetProjection(FMatrix& ViewProjection, FIntRect& ViewRect) const;

	FRotator GetCameraRotation() const;

	void SubmitPostProcess(FPostProcessSettings& Settings, float Weight) const;

	AActor* GetActiveSuget() const;
};

/** Player-camera-owned parallel runtime. Disabled completely when empty. */
UCLASS()
class TERGAME_API UTerCameraModifier_ScreenEffect : public UCameraModifier
{
	GENERATED_BODY()
public:
	UTerCameraModifier_ScreenEffect();

	int32 Play(const FTerScreenEffectRequest& Request, float RadiusAttenuation = 1.0f);

	void ApplyPostProcessMaterial(const UTerScreenEffectPostProcessMaterial& Definition,
		const FTerScreenEffectContext& Context, FTerScreenEffectState& State);

	void Stop(int32 Id);

	void StopTag(FGameplayTag Tag);

	void Clear();

	void SetCinematicBlocked(bool bBlocked);

	void DrawDebug(UCanvas* Canvas) const;

	virtual bool ModifyCamera(float DeltaTime, FMinimalViewInfo& InOutPOV) override;

private:
	UTerScreenEffectChannel* FindOrCreateChannel(TSubclassOf<UTerScreenEffectChannel> Type);

	void SubmitChannels(APlayerController* Controller, FMinimalViewInfo& POV);

	void SubmitPostProcessMaterials(APlayerController* Controller, FMinimalViewInfo& POV);

	bool Expand(const ATerPlayerCameraManager* Camera, FTerScreenEffectPlayback& Playback,
		FGameplayTag Tag, int32 Parent, TArray<FGameplayTag>& Path);

	static void BeginStop(FTerScreenEffectState& State, bool bFromParent = false);

	static void StopPlayback(FTerScreenEffectPlayback& Playback);

	static void RestartElement(FTerScreenEffectState& State, int32 ParentCycle);

	static bool RefreshDefinition(const ATerPlayerCameraManager* Camera, FTerScreenEffectState& State);

	static void AdvanceSample(FTerScreenEffectState& State, float RequestDuration);

	static void AdvanceElement(FTerScreenEffectPlayback& Playback, FTerScreenEffectState& State, float GameDelta, float RealDelta);

	void AdvancePlaybacks(const ATerPlayerCameraManager* Camera, APlayerController* Controller, float GameDelta, float RealDelta);

	void SelectElements(FTerScreenEffectState*& Offset, FTerScreenEffectState*& Align);

	int32 FindOrCreateMaterial(UMaterialInterface* Material);

	void ApplyPlaybacks(APlayerController* Controller, FMinimalViewInfo& POV, FTerScreenEffectState* Offset, FTerScreenEffectState* Align);

	bool FinishPlaybacks();

	void ApplyPendingPlaybacks();

	static void ReplacePlayback(FTerScreenEffectPlayback& Previous, FTerScreenEffectPlayback&& Next);

	void SetLookBlocked(APlayerController* Controller, bool bBlocked);

	void PruneCinematicPlaybacks();

	UPROPERTY(Transient)
	TArray<FTerScreenEffectPlayback> Active;

	UPROPERTY(Transient)
	TArray<FTerScreenEffectPlayback> Pending;

	UPROPERTY(Transient)
	TArray<FTerScreenEffectMaterialState> Materials;

	UPROPERTY(Transient)
	TMap<TSubclassOf<UTerScreenEffectChannel>, TObjectPtr<UTerScreenEffectChannel>> Channels;

	UPROPERTY(Transient)
	TArray<TObjectPtr<UTerScreenEffectChannel>> SubmissionChannels;

	TSet<int32> DeferredStops;

	TWeakObjectPtr<APlayerController> LookController;

	int32 NextId = 0;

	int64 NextOrder = 0;

	uint64 MaterialSelectionSerial = 0;

	double LastRealTime = 0.0;

	bool bOrderDirty = false;

	bool bUpdating = false;

	bool bClearRequested = false;

	bool bCinematicBlocked = false;

	bool bCinematicPruneRequested = false;

	FVector LastOffsetLocalDelta = FVector::ZeroVector;

	float LastOffsetSuppression = 1.0f;
};
