#pragma once

#include "Animation/AnimNotifies/AnimNotify.h"
#include "GameplayTagContainer.h"
#include "TerAnimNotify_Sound.generated.h"

class USoundAttenuation;
class USoundBase;
class USoundConcurrency;

UENUM(BlueprintType)
enum class ETerSoundNotifyMode : uint8
{
	PlaySFX UMETA(DisplayName="PlaySFX (2D)"),
	PlaySFXAtLocation UMETA(DisplayName="PlayAtLocation (3D)"),
	Attached UMETA(DisplayName="Attached (3D)")
};

UCLASS(meta=(DisplayName="Ter Sound"))
class TERGAME_API UTerAnimNotify_Sound : public UAnimNotify
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Sound", meta=(Categories="Ter.Sound"))
	FGameplayTag SoundTag;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Sound")
	ETerSoundNotifyMode OutputMode = ETerSoundNotifyMode::PlaySFX;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Sound|Legacy", meta=(ToolTip="Migration only. Ignored when SoundTag is valid; configure the catalog sound asset instead."))
	TObjectPtr<USoundBase> Sound = nullptr;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Sound|Legacy", meta=(ClampMin="0.0", ToolTip="Migration only. Ignored when SoundTag is valid."))
	float Volume = 1.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Sound|Legacy", meta=(ToolTip="Migration only. Ignored when SoundTag is valid."))
	bool bRandomizePitch = false;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Sound|Legacy", meta=(ClampMin="0.01", EditCondition="!bRandomizePitch", EditConditionHides, ToolTip="Migration only. Ignored when SoundTag is valid."))
	float Pitch = 1.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Sound|Legacy", meta=(ClampMin="0.01", EditCondition="bRandomizePitch", EditConditionHides, ToolTip="Migration only. Ignored when SoundTag is valid."))
	float PitchMin = 1.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Sound|Legacy", meta=(ClampMin="0.01", EditCondition="bRandomizePitch", EditConditionHides, ToolTip="Migration only. Ignored when SoundTag is valid."))
	float PitchMax = 1.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Sound|Legacy", meta=(ClampMin="0.0", Units="s", ToolTip="Migration only. Ignored when SoundTag is valid."))
	float StartTime = 0.0f;

	/** Empty uses the mesh transform. Attached mode follows the mesh or socket. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Sound|Location", meta=(EditCondition="OutputMode != ETerSoundNotifyMode::PlaySFX", EditConditionHides))
	FName SocketName;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Sound|Location", meta=(Units="cm", EditCondition="OutputMode == ETerSoundNotifyMode::PlaySFXAtLocation", EditConditionHides))
	FVector LocationOffset = FVector::ZeroVector;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Sound|Legacy", meta=(EditCondition="OutputMode == ETerSoundNotifyMode::PlaySFXAtLocation", EditConditionHides, ToolTip="Migration only. Ignored when SoundTag is valid."))
	FRotator RotationOffset = FRotator::ZeroRotator;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Sound|Legacy", meta=(EditCondition="OutputMode == ETerSoundNotifyMode::PlaySFXAtLocation", EditConditionHides, ToolTip="Migration only. Ignored when SoundTag is valid; configure the sound asset instead."))
	TObjectPtr<USoundAttenuation> AttenuationSettings = nullptr;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Sound|Legacy", meta=(EditCondition="OutputMode == ETerSoundNotifyMode::PlaySFXAtLocation", EditConditionHides, ToolTip="Migration only. Ignored when SoundTag is valid; configure the sound asset instead."))
	TObjectPtr<USoundConcurrency> ConcurrencySettings = nullptr;

	virtual void Notify(USkeletalMeshComponent* MeshComp, UAnimSequenceBase* Animation,
		const FAnimNotifyEventReference& EventReference) override;
};
