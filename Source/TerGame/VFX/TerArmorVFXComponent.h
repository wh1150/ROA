#pragma once

#include "Components/ActorComponent.h"
#include "TerArmorVFXComponent.generated.h"

class UBossArmorComponent;
class UNiagaraComponent;
class USkeletalMeshComponent;
class UTerArmorVFXProfile;
struct FTerArmorVFXAttachment;
struct FTerArmorVFXEffect;
struct FTerArmorVFXPart;

USTRUCT()
struct FTerArmorVFXRuntimePart
{
	GENERATED_BODY()

	bool bHasArmorState = false;
	bool bBroken = false;
	bool bDamageShown = false;
	UPROPERTY(Transient) TObjectPtr<UNiagaraComponent> Smoke;
	UPROPERTY(Transient) TObjectPtr<UNiagaraComponent> Sparks;
};

/** Armor events drive break bursts and persistent damage layers; no Tick or timers. */
UCLASS(ClassGroup=(VFX), meta=(BlueprintSpawnableComponent))
class TERGAME_API UTerArmorVFXComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UTerArmorVFXComponent();

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Armor VFX")
	TObjectPtr<UTerArmorVFXProfile> Profile;

	/** Test presentation only; does not change armor health or trigger a break burst. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Armor VFX|Test")
	bool bShowDamageWhileIntact = false;

	UFUNCTION(BlueprintCallable, Category="Armor VFX|Test")
	void SetShowDamageWhileIntact(bool bShow);

	/** Construction Script bridge for existing editor-only break-preview markers. */
	UFUNCTION(BlueprintCallable, CallInEditor, Category="Armor VFX")
	void RefreshEditorPreview();

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
	UFUNCTION() void HandleArmorChanged(FName EntryId, float CurrentArmor, float MaxArmor);
	void UpdatePart(int32 Index, bool bBroken, bool bAllowBreakBurst);
	void SetDamageShown(int32 Index, bool bShow);
	UNiagaraComponent* SpawnAttached(const FTerArmorVFXEffect& Effect, const FTerArmorVFXAttachment& Attachment);
	void SpawnBreak(const FTerArmorVFXPart& Part);
	USkeletalMeshComponent* ResolveMesh() const;

	UPROPERTY(Transient) TObjectPtr<UBossArmorComponent> Armor;
	UPROPERTY(Transient) TObjectPtr<USkeletalMeshComponent> Mesh;
	UPROPERTY(Transient) TArray<FTerArmorVFXRuntimePart> RuntimeParts;
};
