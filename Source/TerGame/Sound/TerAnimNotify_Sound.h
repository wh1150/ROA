#pragma once

#include "Animation/AnimNotifies/AnimNotify.h"
#include "GameplayTagContainer.h"
#include "TerAnimNotify_Sound.generated.h"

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

	/** Empty uses the mesh transform. Attached mode follows the mesh or socket. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Sound|Location", meta=(EditCondition="OutputMode != ETerSoundNotifyMode::PlaySFX", EditConditionHides))
	FName SocketName;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Sound|Location", meta=(Units="cm", EditCondition="OutputMode == ETerSoundNotifyMode::PlaySFXAtLocation", EditConditionHides))
	FVector LocationOffset = FVector::ZeroVector;

	virtual void Notify(USkeletalMeshComponent* MeshComp, UAnimSequenceBase* Animation,
		const FAnimNotifyEventReference& EventReference) override;
};
