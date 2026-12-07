#pragma once

#include "Components/ActorComponent.h"
#include "UI/TargetInfo/TerTargetInfoProfile.h"
#include "TerTargetInfoProfileComponent.generated.h"

class UTerTargetInfoProfile;
struct FStreamableHandle;

UCLASS(ClassGroup=(UI), meta=(BlueprintSpawnableComponent))
class TERGAME_API UTerTargetInfoProfileComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	const UTerTargetInfoProfile* GetLoadedProfile() const { return bProfileReady ? Profile.Get() : nullptr; }

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	UPROPERTY(EditDefaultsOnly, Category="Target Info")
	TSoftObjectPtr<UTerTargetInfoProfile> Profile;

private:
	void LoadEffectCurves();
	void HandleProfileAssetsLoaded();

	TSharedPtr<FStreamableHandle> ProfileLoad;
	TSharedPtr<FStreamableHandle> EffectLoad;
	bool bProfileReady = false;
};
