#pragma once

#include "Animation/AnimNotifies/AnimNotify.h"
#include "TerAnimNotify_Sound.generated.h"

class USoundAttenuation;
class USoundBase;
class USoundConcurrency;

UENUM(BlueprintType)
enum class ETerSoundNotifyMode : uint8
{
	PlaySFX UMETA(DisplayName="PlaySFX (2D)"),
	PlaySFXAtLocation UMETA(DisplayName="PlaySFXAtLocation (3D)")
};

UCLASS(meta=(DisplayName="Ter Sound"))
class TERGAME_API UTerAnimNotify_Sound : public UAnimNotify
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Sound")
	ETerSoundNotifyMode OutputMode = ETerSoundNotifyMode::PlaySFX;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Sound")
	TObjectPtr<USoundBase> Sound = nullptr;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Sound", meta=(ClampMin="0.0"))
	float Volume = 1.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Sound")
	bool bRandomizePitch = false;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Sound", meta=(ClampMin="0.01", EditCondition="!bRandomizePitch", EditConditionHides))
	float Pitch = 1.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Sound", meta=(ClampMin="0.01", EditCondition="bRandomizePitch", EditConditionHides))
	float PitchMin = 1.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Sound", meta=(ClampMin="0.01", EditCondition="bRandomizePitch", EditConditionHides))
	float PitchMax = 1.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Sound", meta=(ClampMin="0.0", Units="s"))
	float StartTime = 0.0f;

	/** Empty uses the mesh transform. The sound stays at its initial world location. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Sound|Location", meta=(EditCondition="OutputMode == ETerSoundNotifyMode::PlaySFXAtLocation", EditConditionHides))
	FName SocketName;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Sound|Location", meta=(Units="cm", EditCondition="OutputMode == ETerSoundNotifyMode::PlaySFXAtLocation", EditConditionHides))
	FVector LocationOffset = FVector::ZeroVector;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Sound|Location", meta=(EditCondition="OutputMode == ETerSoundNotifyMode::PlaySFXAtLocation", EditConditionHides))
	FRotator RotationOffset = FRotator::ZeroRotator;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Sound|Location", meta=(EditCondition="OutputMode == ETerSoundNotifyMode::PlaySFXAtLocation", EditConditionHides))
	TObjectPtr<USoundAttenuation> AttenuationSettings = nullptr;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Sound|Location", meta=(EditCondition="OutputMode == ETerSoundNotifyMode::PlaySFXAtLocation", EditConditionHides))
	TObjectPtr<USoundConcurrency> ConcurrencySettings = nullptr;

	virtual void Notify(USkeletalMeshComponent* MeshComp, UAnimSequenceBase* Animation,
		const FAnimNotifyEventReference& EventReference) override;
};
