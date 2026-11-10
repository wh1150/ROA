#pragma once

#include "Animation/AnimNotifies/AnimNotify.h"
#include "GameplayTagContainer.h"
#include "TerAnimNotify_ScreenEffect.generated.h"

UENUM(BlueprintType)
enum class ETerScreenEffectNotifyTarget : uint8
{
	OwnerCamera,
	Radius
};

UCLASS(meta=(DisplayName="Ter Screen Effect"))
class TERGAME_API UTerAnimNotify_ScreenEffect : public UAnimNotify
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Screen Effect", meta=(Categories="Ter.ScreenEffect"))
	FGameplayTag EntryTag;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Screen Effect")
	ETerScreenEffectNotifyTarget Target = ETerScreenEffectNotifyTarget::OwnerCamera;

	/** Empty uses the mesh origin. A missing named socket cancels playback. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Screen Effect", meta=(EditCondition="Target==ETerScreenEffectNotifyTarget::Radius", EditConditionHides))
	FName SocketName;

	/** Position in the socket's local space (mesh local space without a socket). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Screen Effect", meta=(EditCondition="Target==ETerScreenEffectNotifyTarget::Radius", EditConditionHides, Units="cm"))
	FVector LocationOffset = FVector::ZeroVector;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Screen Effect", meta=(EditCondition="Target==ETerScreenEffectNotifyTarget::Radius", EditConditionHides, ClampMin="0", Units="cm"))
	float InnerRadius = 0.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Screen Effect", meta=(EditCondition="Target==ETerScreenEffectNotifyTarget::Radius", EditConditionHides, ClampMin="0", Units="cm"))
	float OuterRadius = 1000.0f;

	/** Draw the event-time center and radii when this notify fires in a game world. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Debug", meta=(EditCondition="Target==ETerScreenEffectNotifyTarget::Radius", EditConditionHides))
	bool bDrawDebugRadius = false;

	/** Zero draws for one frame. Debug rendering is excluded from Shipping builds. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Debug", meta=(EditCondition="Target==ETerScreenEffectNotifyTarget::Radius && bDrawDebugRadius", EditConditionHides, ClampMin="0", Units="s"))
	float DebugDrawDuration = 2.0f;

	virtual FString GetNotifyName_Implementation() const override;

#if WITH_EDITOR
	virtual void PostEditChangeProperty(FPropertyChangedEvent& PropertyChangedEvent) override;
#endif

	virtual void Notify(USkeletalMeshComponent* MeshComp, UAnimSequenceBase* Animation,
		const FAnimNotifyEventReference& EventReference) override;
};
