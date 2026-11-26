#pragma once

#include "GameplayEffectTypes.h"
#include "Kismet/BlueprintFunctionLibrary.h"
#include "Animation/AnimNotifies/AnimNotify.h"
#include "TerGameplayCueLibrary.generated.h"

class UGameplayCueNotify_Static;

/** Snapshot of the damage box dimensions, independent of the originating ability. */
USTRUCT()
struct TERGAME_API FTerPunchExplosionCueContext : public FGameplayEffectContext
{
	GENERATED_BODY()
	UPROPERTY()
	FVector_NetQuantize10 BoxSize = FVector::ZeroVector;
	virtual UScriptStruct* GetScriptStruct() const override { return StaticStruct(); }
	virtual FGameplayEffectContext* Duplicate() const override;
	virtual bool NetSerialize(FArchive& Ar, UPackageMap* Map, bool& bOutSuccess) override;
};

template<>
struct TStructOpsTypeTraits<FTerPunchExplosionCueContext> : public TStructOpsTypeTraitsBase2<FTerPunchExplosionCueContext>
{
	enum { WithCopy = true, WithNetSerializer = true };
};

/** Data access shared by Blueprint-authored cue presentation. Does not spawn effects. */
UCLASS()
class TERGAME_API UTerGameplayCueLibrary : public UBlueprintFunctionLibrary
{
	GENERATED_BODY()
public:
	UFUNCTION(BlueprintPure, Category="Ter|GameplayCue")
	static bool GetExplosionBoxSize(const FGameplayCueParameters& Parameters, FVector& BoxSize);
	UFUNCTION(BlueprintPure, Category="Ter|GameplayCue")
	static USkeletalMeshComponent* ResolveCueMesh(AActor* Target, const FGameplayCueParameters& Parameters);
};

/** Preview-only dispatch. Runtime cues are emitted by abilities or gameplay events. */
UCLASS(meta=(DisplayName="Ter Gameplay Cue Preview"))
class TERGAME_API UTerAnimNotify_GameplayCuePreview : public UAnimNotify
{
	GENERATED_BODY()
public:
	UPROPERTY(EditAnywhere, Category="GameplayCue")
	TSubclassOf<UGameplayCueNotify_Static> CueClass;
	virtual void Notify(USkeletalMeshComponent* MeshComp, UAnimSequenceBase* Animation,
		const FAnimNotifyEventReference& EventReference) override;
};
