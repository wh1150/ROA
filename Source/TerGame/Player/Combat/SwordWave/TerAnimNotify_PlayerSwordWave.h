#pragma once

#include "Animation/AnimNotifies/AnimNotify.h"
#include "Player/Combat/SwordWave/TerSwordWaveTypes.h"
#include "UObject/SoftObjectPtr.h"
#include "TerAnimNotify_PlayerSwordWave.generated.h"

class UTerSwordWaveModuleData;

UCLASS(meta=(DisplayName="Ter Sword Wave"))
class TERGAME_API UTerAnimNotify_PlayerSwordWave : public UAnimNotify
{
	GENERATED_BODY()

public:
	UTerAnimNotify_PlayerSwordWave();

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Sword Wave", meta=(Categories="Ter.Combat.SwordWave"))
	FGameplayTag SwordWaveTag;

	/** Whether this wave paints scars; its BP chooses the scar definition. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Sword Wave")
	bool bLeaveScars = false;

	/** Relative to visible character facing. Roll rotates the slash around its travel direction. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Sword Wave")
	FRotator RotationOffset = FRotator::ZeroRotator;

	/** Relative to character location and visible facing, independent of RotationOffset. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Sword Wave", meta=(Units="cm"))
	FVector SpawnOffset = FVector(100.0, 0.0, 20.0);

#if WITH_EDITORONLY_DATA
	/** Supplies the same projectile BP defaults as gameplay, without equipping a module. */
	UPROPERTY(EditAnywhere, Category="Sword Wave|Preview")
	TSoftObjectPtr<UTerSwordWaveModuleData> PreviewModule;

	/** Mesh-relative correction to the gameplay capsule origin (current player meshes are at Z=-88). */
	UPROPERTY(EditAnywhere, Category="Sword Wave|Preview")
	FVector PreviewOriginOffset = FVector(0.0, 0.0, 88.0);

	/** Current player meshes face actor-forward with a -90 degree relative yaw. */
	UPROPERTY(EditAnywhere, Category="Sword Wave|Preview", meta=(Units="deg"))
	float PreviewFacingYawOffset = 90.0f;
#endif

	virtual void Notify(USkeletalMeshComponent* MeshComp, UAnimSequenceBase* Animation,
		const FAnimNotifyEventReference& EventReference) override;
	virtual FString GetNotifyName_Implementation() const override;
	virtual void Serialize(FArchive& Ar) override;

private:
	// Read-only migration inputs. Existing montage data must keep the original property names.
	UPROPERTY(meta=(DeprecatedProperty, DeprecationMessage="Use SwordWaveTag."))
	bool bThrust = false;

	UPROPERTY(meta=(DeprecatedProperty, DeprecationMessage="Use SwordWaveTag."))
	ETerSwordWaveStrength Strength = ETerSwordWaveStrength::Medium;
};
