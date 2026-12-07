#pragma once

#include "Engine/DataAsset.h"
#include "TerArmorVFXProfile.generated.h"

class UNiagaraSystem;
class UAnimMontage;
class UMaterialInterface;
class UStaticMesh;
class USkeletalMesh;
class USoundBase;

namespace TerArmorPresentation
{
inline constexpr int32 DataVersion = 1;
// Reserved on CorpseDissolve-tagged meshes; weapons never receive these values.
inline constexpr int32 DissolveStartIndex = 24;
inline constexpr int32 DissolveDurationIndex = 25;
}

USTRUCT(BlueprintType)
struct TERGAME_API FTerArmorDebrisPiece
{
	GENERATED_BODY()
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly) TObjectPtr<UStaticMesh> Mesh;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly) FName Bone;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly) FTransform BoneLocalTransform;
	/** Bone-space launch direction for split plates (front/back). Zero launches radially from the break. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly) FVector LaunchDirection = FVector::ZeroVector;
};

USTRUCT(BlueprintType)
struct TERGAME_API FTerArmorDissolveMaterial
{
	GENERATED_BODY()
	UPROPERTY(EditAnywhere, BlueprintReadOnly) TObjectPtr<UMaterialInterface> Intact;
	UPROPERTY(EditAnywhere, BlueprintReadOnly) TObjectPtr<UMaterialInterface> Dissolving;
};

USTRUCT(BlueprintType)
struct TERGAME_API FTerArmorDeathImpulse
{
	GENERATED_BODY()
	UPROPERTY(EditAnywhere, BlueprintReadOnly) FName Bone;
	UPROPERTY(EditAnywhere, BlueprintReadOnly) FVector Velocity = FVector::ZeroVector;
	UPROPERTY(EditAnywhere, BlueprintReadOnly) FVector AngularVelocity = FVector::ZeroVector;
};

USTRUCT(BlueprintType)
struct TERGAME_API FTerArmorDeathPresentation
{
	GENERATED_BODY()
	UPROPERTY(EditAnywhere, BlueprintReadOnly) TObjectPtr<UAnimMontage> Montage;
	/** Each spawned monster picks Montage or one of these with equal chance. Each needs the explosion notify. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly) TArray<TObjectPtr<UAnimMontage>> AlternateMontages;
	UPROPERTY(EditAnywhere, BlueprintReadOnly) TObjectPtr<UNiagaraSystem> Explosion;
	UPROPERTY(EditAnywhere, BlueprintReadOnly) TObjectPtr<USoundBase> ExplosionSound;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, meta=(ClampMin="0.0")) float ExplosionVolume = 0.7f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly) FName ExplosionSocket = TEXT("spine_03");
	UPROPERTY(EditAnywhere, BlueprintReadOnly) FTransform ExplosionOffset;
	/** The break burst forms this far above its origin per unit of scale; Armored Walker Pop spawns that much lower. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, meta=(ClampMin="0.0")) float PopRisePerScale = 440.0f;
	/** Watchdog for missing/interrupted/offscreen montage notifies, not the explosion cue. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, meta=(ClampMin="0.1")) float MaxMalfunctionDuration = 3.0f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, meta=(ClampMin="0.0")) float CorpseHoldTime = 4.0f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, meta=(ClampMin="0.01")) float DissolveDuration = 1.0f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly) TArray<FTerArmorDissolveMaterial> Materials;
	UPROPERTY(EditAnywhere, BlueprintReadOnly) TArray<FTerArmorDeathImpulse> Impulses;
	UPROPERTY(EditAnywhere, BlueprintReadOnly) FName TorsoBone = TEXT("pelvis");
	UPROPERTY(EditAnywhere, BlueprintReadOnly, meta=(ClampMin="0.0")) float TorsoSpeed = 350.0f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, meta=(ClampMin="0.0")) float TorsoSpin = 180.0f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, meta=(ClampMin="0.0",ClampMax="85.0")) float TorsoConeDegrees = 60.0f;
	/** Keeps the body whole instead of severing limbs: at the end of the death montage joint drives hold its final pose
	 *  while shaking, the body tips over, and after landing it shakes for RigorSettleTime before going limp. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly) bool bRigor = false;
	/** Share of deaths, rolled per death, that use the rigor fall; the rest explode like an armored walker with
	 *  Explosion, Impulses and the torso settings. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, meta=(ClampMin="0.0", ClampMax="1.0", EditCondition="bRigor")) float RigorChance = 1.0f;
	/** Initial tipping speed of a rigor body around its feet, away from the killing blow. Gravity does the rest. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, meta=(ClampMin="0.0", Units="deg/s", EditCondition="bRigor")) float RigorToppleSpeed = 60.0f;
	/** Landing is a part above the legs touching something; this is the fallback if nothing is touched. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, meta=(ClampMin="0.1", Units="s", EditCondition="bRigor")) float RigorMaxFallTime = 3.0f;
	/** Shaking time on the ground before the drives switch off and the body goes limp. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, meta=(ClampMin="0.0", Units="s", EditCondition="bRigor")) float RigorSettleTime = 2.0f;
	/** Acceleration-mode drive strength holding the pose; lower lets limbs sag on impact. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, meta=(ClampMin="0.0", EditCondition="bRigor")) float RigorHoldStiffness = 6000.0f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, meta=(ClampMin="0.0", EditCondition="bRigor")) float RigorHoldDamping = 150.0f;
	/** Peak random offset of each joint's held pose per axis. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, meta=(ClampMin="0.0", ClampMax="20.0", Units="deg", EditCondition="bRigor")) float RigorVibrationAngle = 2.5f;
	/** Time between new random offsets; shorter is a finer shake. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, meta=(ClampMin="0.02", Units="s", EditCondition="bRigor")) float RigorVibrationInterval = 0.05f;
};

USTRUCT(BlueprintType)
struct TERGAME_API FTerArmorVFXEffect
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly) TObjectPtr<UNiagaraSystem> System;
	UPROPERTY(EditAnywhere, BlueprintReadOnly) TMap<FName, float> FloatParameters;
	UPROPERTY(EditAnywhere, BlueprintReadOnly) TMap<FName, FLinearColor> ColorParameters;
};

/** Shared by sword/spear and both armor variants. Niagara owns emission timing. */
UCLASS(BlueprintType)
class TERGAME_API UTerArmorVFXEffects : public UDataAsset
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Armor VFX") FTerArmorVFXEffect BreakEffect;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Armor VFX") FTerArmorVFXEffect SmokeEffect;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Armor VFX") FTerArmorVFXEffect SparksEffect;
	/** Optional body embers while a living walker's health is at or below 20%. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Armor VFX") FTerArmorVFXEffect CriticalEmbersEffect;
#if WITH_EDITOR
	virtual EDataValidationResult IsDataValid(class FDataValidationContext& Context) const override;
#endif
};

USTRUCT(BlueprintType)
struct TERGAME_API FTerArmorVFXAttachment
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly) FName SocketName;
	/** Bone/socket-local location, rotation and scale, independently authored per effect. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly) FTransform Offset;
};

USTRUCT(BlueprintType)
struct TERGAME_API FTerArmorTwitchSettings
{
	GENERATED_BODY()

	/** Each damaged part waits a random time in this range between twitch attempts. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, meta=(ClampMin="0.1", Units="s")) float MinInterval = 2.0f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, meta=(ClampMin="0.1", Units="s")) float MaxInterval = 4.0f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, meta=(ClampMin="0.05", Units="s")) float Duration = 0.4f;
	/** Noise speed; higher reads as a finer, more electrical shake. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, meta=(ClampMin="1.0", Units="Hz")) float Frequency = 20.0f;
};

USTRUCT(BlueprintType)
struct TERGAME_API FTerArmorVFXPart
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly) FName EntryId;
	UPROPERTY(EditAnywhere, BlueprintReadOnly) FTerArmorVFXAttachment Break;
	UPROPERTY(EditAnywhere, BlueprintReadOnly) FTerArmorVFXAttachment Smoke;
	UPROPERTY(EditAnywhere, BlueprintReadOnly) FTerArmorVFXAttachment Sparks;
	/** Health-driven profiles only: damage shows at or below this fraction of max health. 0 never shows. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, meta=(ClampMin="0.0", ClampMax="1.0")) float HealthThreshold = 0.0f;
	/** Bone that twitches while this part shows damage. Needs the Malfunction Twitch node in the anim graph. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly) FName TwitchBone;
	/** Peak local rotation per axis. 0 disables the twitch. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, meta=(ClampMin="0.0", ClampMax="45.0", Units="deg")) float TwitchAngle = 0.0f;
	/** Built in the editor from the exterior's dominant bone groups. Never constructed in combat. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly) TArray<FTerArmorDebrisPiece> Debris;
};

/** Per-monster placement preserves independently authored sword/spear break transforms. */
UCLASS(BlueprintType)
class TERGAME_API UTerArmorVFXProfile : public UDataAsset
{
	GENERATED_BODY()

public:
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Armor VFX") int32 PresentationVersion = 0;
	/** Broken armor and corpses remain in their source level until that level is unloaded. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Remains") bool bKeepRemainsUntilLevelUnload = false;
	/** For walkers without armor: parts follow HealthThreshold instead of armor entries and never burst or drop debris. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Armor VFX") bool bHealthDriven = false;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Armor VFX") TObjectPtr<UTerArmorVFXEffects> Effects;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Armor VFX") TArray<FTerArmorVFXPart> Parts;
	/** Damaged parts with a TwitchAngle shake briefly while the owner is not playing a montage. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Armor VFX") FTerArmorTwitchSettings Twitch;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Armor VFX") TObjectPtr<USkeletalMesh> RetainedMesh;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Death") FTerArmorDeathPresentation Death;

#if WITH_EDITOR
	virtual EDataValidationResult IsDataValid(class FDataValidationContext& Context) const override;
#endif
};
