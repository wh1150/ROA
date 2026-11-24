#pragma once

#include "Engine/DataAsset.h"
#include "GameplayTagContainer.h"
#include "Kismet/BlueprintFunctionLibrary.h"
#include "TerScreenEffect.generated.h"

class UCurveFloat;
class UMaterialInterface;
class UTerScreenEffectChannel;

class ATerPlayerCameraManager;

class APawn;

class APlayerController;

class UCanvas;

struct FTerScreenEffectState;

struct FTerScreenEffectContext;

UENUM(BlueprintType)
enum class ETerCameraOffsetMode : uint8
{
	/** Moves the current camera by Offset in view space. */
	Additive,
	/** Places the camera from the owner's pivot with its own shoulder values, keeping the current view rotation. */
	Absolute,
};

UENUM(BlueprintType)
enum class ETerCameraAlignYaw : uint8
{
	/** The owner's facing direction plus YawOffset. */
	OwnerForward,
	/** Keeps the current yaw; only the pitch is aligned. */
	KeepCurrent,
};

namespace TerScreenEffect
{
	/** Maps elapsed playback time to the curve key range; missing curves contribute zero. */
	TERGAME_API float EvaluateCurve(const UCurveFloat* Curve, float ElapsedTime, float Duration);
}

UENUM(BlueprintType)
enum class ETerScreenEffectLength : uint8
{
	Fixed,
	Request,
	Persistent
};

UENUM(BlueprintType)
enum class ETerScreenEffectClock : uint8
{
	GameTime,
	RealTime
};

/** Definitions live on the library asset; never duplicate them into playback state. */
UCLASS(Abstract, BlueprintType, EditInlineNew, DefaultToInstanced)
class TERGAME_API UTerScreenEffectElement : public UObject
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere, Category="Timing", meta=(ClampMin="0"))
	float StartDelay = 0.0f;

	/** 끄면 다음 요청부터 이 요소를 제외한다. 재생 중인 요소는 유지하며, 참조 요소를 끄면 자식 엔트리도 펼치지 않는다. */
	UPROPERTY(EditAnywhere, Category="Timing")
	bool bEnabled = true;

	/** 같은 엔트리가 같은 대상에 다시 요청될 때 이 요소를 처음부터 재생한다. 끄면 재생 중인 이 요소는 기존 진행을 이어간다(정지 중이거나 끝났으면 다시 재생). 참조 하위 요소는 부모 요소가 이어갈 때만 이어간다. */
	UPROPERTY(EditAnywhere, Category="Timing")
	bool bRestartOnReplay = true;

	UPROPERTY(EditAnywhere, Category="Timing", meta=(EditCondition="!bChannelDefinesDuration", EditConditionHides, HideEditConditionToggle))
	ETerScreenEffectLength LengthMode = ETerScreenEffectLength::Fixed;

	/** Explicit seconds. Request mode falls back here; curves never determine duration. */
	UPROPERTY(EditAnywhere, Category="Timing", meta=(ClampMin="0", EditCondition="!bChannelDefinesDuration && LengthMode!=ETerScreenEffectLength::Persistent", EditConditionHides))
	float FixedDuration = 1.0f;

	UPROPERTY(EditAnywhere, Category="Timing", meta=(ClampMin="0", EditCondition="!bChannelDefinesDuration && LengthMode==ETerScreenEffectLength::Persistent", EditConditionHides))
	float StartDuration = 0.0f;

	UPROPERTY(EditAnywhere, Category="Timing", meta=(ClampMin="0.001", EditCondition="!bChannelDefinesDuration && LengthMode==ETerScreenEffectLength::Persistent", EditConditionHides))
	float LoopPeriod = 1.0f;

	UPROPERTY(EditAnywhere, Category="Timing", meta=(ClampMin="0"))
	float StopBlendTime = 0.3f;

	UPROPERTY(EditAnywhere, Category="Timing")
	ETerScreenEffectClock Clock = ETerScreenEffectClock::RealTime;

	UPROPERTY(EditAnywhere, Category="Timing", meta=(ClampMin="0"))
	float StrengthMultiplier = 1.0f;

	/** Scales output, never timing or material parameters. References do not apply it again. */
	UPROPERTY(EditAnywhere, Category="Effect")
	bool bApplyRadiusAttenuation = true;

	/** Optional persistent attack envelope; body uses the effect's own normalized curves. */
	UPROPERTY(EditAnywhere, Category="Timing", meta=(EditCondition="!bChannelDefinesDuration && LengthMode==ETerScreenEffectLength::Persistent", EditConditionHides))
	TObjectPtr<UCurveFloat> StartCurve;

	bool HasChannelDefinedDuration() const;

	virtual ETerScreenEffectLength GetLengthMode() const;

	virtual float ResolveDuration(float RequestDuration) const;

	virtual TSubclassOf<UTerScreenEffectChannel> GetChannelClass() const;

protected:
	/** Internal authoring gate; channel-defined durations ignore serialized generic timing. */
	UPROPERTY(Transient)
	bool bChannelDefinesDuration = false;

public:

	float GetOutputWeight(const FTerScreenEffectContext& Context, const FTerScreenEffectState& State) const;

	virtual void Apply(FTerScreenEffectContext& Context, FTerScreenEffectState& State) const;

	virtual void GetCurves(TArray<const UCurveFloat*>& OutCurves) const;

	/** Authored PP resources collected once for Experience render warmup. */
	virtual void GetMaterials(TArray<UMaterialInterface*>& OutMaterials) const;
};

UCLASS(EditInlineNew)
class TERGAME_API UTerScreenEffectFOV : public UTerScreenEffectElement
{
	GENERATED_BODY()
public:
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="FieldOfView")
	TObjectPtr<UCurveFloat> Curve = nullptr;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="FieldOfView")
	float Strength = 1.0f;

	virtual void Apply(FTerScreenEffectContext& Context, FTerScreenEffectState& State) const override;

	virtual void GetCurves(TArray<const UCurveFloat*>& OutCurves) const override;
};

UENUM(BlueprintType)
enum class ETerScreenEffectFocusSource : uint8
{
	/** Primary request focus. Attacks prefer the victim's default lock-on pivot. */
	BodyCenter,
	/** Optional impact location supplied separately by the caller. */
	ImpactPoint,
};

UENUM(BlueprintType)
enum class ETerScreenEffectZoomDistance : uint8
{
	Absolute,
	FocusRatio,
};

UENUM(BlueprintType)
enum class ETerScreenEffectZoomRotation : uint8
{
	Instigator,
	Focus,
};

UCLASS(EditInlineNew)
class TERGAME_API UTerScreenEffectZoom : public UTerScreenEffectElement
{
	GENERATED_BODY()
public:
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Zoom")
	ETerScreenEffectZoomDistance DistanceMode = ETerScreenEffectZoomDistance::Absolute;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Zoom")
	float DollyDistance = 0.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Zoom", meta=(EditCondition="DistanceMode == ETerScreenEffectZoomDistance::FocusRatio", EditConditionHides, ClampMin="0.0"))
	float DollyRatio = 0.0f;

	/** Keep this world-space distance from the focus when advancing in ratio mode. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Zoom", meta=(EditCondition="DistanceMode == ETerScreenEffectZoomDistance::FocusRatio", EditConditionHides, ClampMin="0.0"))
	float MinimumFocusDistance = 30.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Zoom")
	ETerScreenEffectZoomRotation RotationTarget = ETerScreenEffectZoomRotation::Instigator;

	/** Keep dolly motion, but leave view rotation to lock-on while the target pawn is locked on. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Zoom")
	bool bSkipRotationWhileLockedOn = true;

	/** Shared by ratio distance and Focus rotation; ignored by Absolute/Instigator behavior. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Zoom")
	ETerScreenEffectFocusSource FocusSource = ETerScreenEffectFocusSource::BodyCenter;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Zoom")
	TObjectPtr<UCurveFloat> DollyCurve = nullptr;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Zoom")
	TObjectPtr<UCurveFloat> RotationWeightCurve = nullptr;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Zoom", meta=(ClampMin="0.0", ClampMax="180.0"))
	float MaxRotationAngle = 15.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Zoom", meta=(ClampMin="0.0"))
	float CollisionSweepRadius = 12.0f;

	virtual void Apply(FTerScreenEffectContext& Context, FTerScreenEffectState& State) const override;

	virtual void GetCurves(TArray<const UCurveFloat*>& OutCurves) const override;
};

UCLASS(EditInlineNew)
class TERGAME_API UTerScreenEffectShake : public UTerScreenEffectElement
{
	GENERATED_BODY()
public:
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Shake")
	TSubclassOf<UCameraShakeBase> ShakeClass;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Shake", meta=(ClampMin="0.0"))
	float Scale = 1.0f;

	virtual void Apply(FTerScreenEffectContext& Context, FTerScreenEffectState& State) const override;
};

UCLASS(EditInlineNew)
class TERGAME_API UTerScreenEffectOffset : public UTerScreenEffectElement
{
	GENERATED_BODY()
public:
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Offset")
	ETerCameraOffsetMode Mode = ETerCameraOffsetMode::Additive;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Offset", meta=(EditCondition="Mode==ETerCameraOffsetMode::Additive", EditConditionHides, Units="cm"))
	FVector Offset = FVector::ZeroVector;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Offset", meta=(EditCondition="Mode==ETerCameraOffsetMode::Absolute", EditConditionHides, ClampMin="0.0", Units="cm"))
	float ArmLength = 300.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Offset", meta=(EditCondition="Mode==ETerCameraOffsetMode::Absolute", EditConditionHides, Units="cm"))
	float PivotHeightOffset = 0.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Offset", meta=(EditCondition="Mode==ETerCameraOffsetMode::Absolute", EditConditionHides, Units="cm"))
	float CameraRightOffset = 50.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Offset", meta=(EditCondition="Mode==ETerCameraOffsetMode::Absolute", EditConditionHides, Units="cm"))
	float CameraUpOffset = 10.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Offset", meta=(EditCondition="Mode==ETerCameraOffsetMode::Absolute", EditConditionHides))
	bool bApplyUserZoom = false;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Offset")
	TObjectPtr<UCurveFloat> Curve = nullptr;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Offset", meta=(ClampMin="0.0", Units="s"))
	float BlendTime = 0.2f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Offset", meta=(ClampMin="0.0"))
	float CollisionSweepRadius = 12.0f;

	virtual void Apply(FTerScreenEffectContext& Context, FTerScreenEffectState& State) const override;

	virtual void GetCurves(TArray<const UCurveFloat*>& OutCurves) const override;
};

UCLASS(EditInlineNew)
class TERGAME_API UTerScreenEffectAlign : public UTerScreenEffectElement
{
	GENERATED_BODY()
public:
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Align")
	ETerCameraAlignYaw YawSource = ETerCameraAlignYaw::OwnerForward;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Align", meta=(EditCondition="YawSource==ETerCameraAlignYaw::OwnerForward", EditConditionHides, Units="deg"))
	float YawOffset = 0.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Align")
	bool bAlignPitch = true;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Align", meta=(EditCondition="bAlignPitch", Units="deg", ClampMin="-89.0", ClampMax="89.0"))
	float Pitch = -10.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Align")
	TObjectPtr<UCurveFloat> Curve = nullptr;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Align")
	bool bBlockLookInput = true;

	virtual void Apply(FTerScreenEffectContext& Context, FTerScreenEffectState& State) const override;

	virtual void GetCurves(TArray<const UCurveFloat*>& OutCurves) const override;
};

UCLASS(EditInlineNew)
class TERGAME_API UTerScreenEffectEntryReference : public UTerScreenEffectElement
{
	GENERATED_BODY()
public:
	UPROPERTY(EditAnywhere, Category="Effect", meta=(Categories="Ter.ScreenEffect"))
	FGameplayTag EntryTag;
};

USTRUCT(BlueprintType)
struct TERGAME_API FTerScreenEffectEntry
{
	GENERATED_BODY()

	/** 끄면 다음 요청부터 이 엔트리를 재생하지 않는다. 다른 단계로 폴백하지 않으며, 재생 중인 연출은 유지한다. */
	UPROPERTY(EditAnywhere, Category="Effect")
	bool bEnabled = true;

	UPROPERTY(EditAnywhere, Instanced, Category="Effect")
	TArray<TObjectPtr<UTerScreenEffectElement>> Elements;

	/** Root entry policy; referenced entries inherit their caller's permission. */
	UPROPERTY(EditAnywhere, Category="Effect")
	bool bAllowDuringCinematic = false;
};

UCLASS(BlueprintType)
class TERGAME_API UTerScreenEffectLibrary : public UDataAsset
{
	GENERATED_BODY()
public:
	/** Entries must be strict descendants of this root. References may cross library roots. */
	UPROPERTY(EditAnywhere, Category="Effects", meta=(Categories="Ter.ScreenEffect"))
	FGameplayTag OwnedTagRoot;

	UPROPERTY(EditAnywhere, Category="Effects", meta=(Categories="Ter.ScreenEffect"))
	TMap<FGameplayTag, FTerScreenEffectEntry> Entries;

	/** Legacy serialized values for manual migration only; runtime uses UTerCameraSettings. */
	UPROPERTY(VisibleAnywhere, Category="Migration", meta=(DisplayName="Legacy Minimum FOV (unused)"))
	float MinimumFOV = 5.0f;

	UPROPERTY(VisibleAnywhere, Category="Migration", meta=(DisplayName="Legacy Maximum FOV (unused)"))
	float MaximumFOV = 170.0f;

#if WITH_EDITOR
	virtual EDataValidationResult IsDataValid(FDataValidationContext& Context) const override;
#endif
};

/** Camera-owned, GC-visible index. Entry addresses are resolved on demand, never cached. */
USTRUCT()
struct TERGAME_API FTerScreenEffectLibrarySet
{
	GENERATED_BODY()

public:
	bool Build(const TArray<UTerScreenEffectLibrary*>& Libraries, TArray<FText>& Errors);
	const FTerScreenEffectEntry* FindEntry(FGameplayTag Tag, UTerScreenEffectLibrary** OutLibrary = nullptr) const;
	FGameplayTag ResolveHitEntry(FGameplayTag AttackStage, bool bRegenerativeArmor) const;
	FGameplayTag ResolveAttackEntry(FGameplayTag AttackStage) const;

#if WITH_EDITOR
	void ValidateReferences(FDataValidationContext& Context) const;
#endif

private:
	FGameplayTag ResolveHitFamilyEntry(FGameplayTag AttackStage, bool bRegenerativeArmor) const;

	UPROPERTY(Transient)
	TMap<FGameplayTag, TObjectPtr<UTerScreenEffectLibrary>> Owners;

	TMap<FGameplayTag, FGameplayTag> HitEntries;
	TMap<FGameplayTag, FGameplayTag> RegenerativeArmorEntries;
	TMap<FGameplayTag, FGameplayTag> AttackEntries;
};

USTRUCT(BlueprintType)
struct TERGAME_API FTerScreenEffectRequest
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Effect", meta=(Categories="Ter.ScreenEffect"))
	FGameplayTag EntryTag;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Effect")
	TObjectPtr<AActor> Instigator = nullptr;

	/** Required target Pawn. Notify owner routing passes its owner here. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Effect")
	TObjectPtr<APawn> Target = nullptr;

	/** Zero means omitted, not an instantaneous playback. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Effect", meta=(ClampMin="0"))
	float PlaybackDuration = 0.0f;

	/** Primary local focus; attacks supply body center. Copied at request time, never follows an actor. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Effect", meta=(InlineEditConditionToggle))
	bool bHasFocus = false;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Effect", meta=(EditCondition="bHasFocus"))
	FVector FocusLocation = FVector::ZeroVector;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Effect", meta=(InlineEditConditionToggle))
	bool bHasImpactPoint = false;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Effect", meta=(EditCondition="bHasImpactPoint"))
	FVector ImpactPoint = FVector::ZeroVector;

	/** Play the other outputs without rotating the controller. */
	bool bSuppressAlign = false;
};

USTRUCT(BlueprintType)
struct TERGAME_API FTerScreenEffectHandle
{
	GENERATED_BODY()

	UPROPERTY()
	TWeakObjectPtr<ATerPlayerCameraManager> Camera;

	UPROPERTY()
	int32 Id = 0;
};

UCLASS()
class TERGAME_API UTerScreenEffectFunctions : public UBlueprintFunctionLibrary
{
	GENERATED_BODY()
public:
	UFUNCTION(BlueprintCallable, Category="Ter|Screen Effect")
	static FTerScreenEffectHandle PlayScreenEffect(const FTerScreenEffectRequest& Request);

	UFUNCTION(BlueprintCallable, Category="Ter|Screen Effect", meta=(WorldContext="WorldContextObject"))
	static void PlayScreenEffectInRadius(const UObject* WorldContextObject, FGameplayTag EntryTag,
		FVector Location, float InnerRadius, float OuterRadius, AActor* Instigator);

	/** Returns zero for invalid radii/distances. Inner==outer is a hard cutoff. */
	static float CalculateRadiusAttenuation(float Distance, float InnerRadius, float OuterRadius);

	UFUNCTION(BlueprintCallable, Category="Ter|Screen Effect")
	static void StopScreenEffect(FTerScreenEffectHandle Handle);
};
