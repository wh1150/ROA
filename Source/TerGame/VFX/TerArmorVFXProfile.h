#pragma once

#include "Engine/DataAsset.h"
#include "TerArmorVFXProfile.generated.h"

class UNiagaraSystem;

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
struct TERGAME_API FTerArmorVFXPart
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly) FName EntryId;
	UPROPERTY(EditAnywhere, BlueprintReadOnly) FTerArmorVFXAttachment Break;
	UPROPERTY(EditAnywhere, BlueprintReadOnly) FTerArmorVFXAttachment Smoke;
	UPROPERTY(EditAnywhere, BlueprintReadOnly) FTerArmorVFXAttachment Sparks;
};

/** Per-monster placement preserves independently authored sword/spear break transforms. */
UCLASS(BlueprintType)
class TERGAME_API UTerArmorVFXProfile : public UDataAsset
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Armor VFX") TObjectPtr<UTerArmorVFXEffects> Effects;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Armor VFX") TArray<FTerArmorVFXPart> Parts;
};
