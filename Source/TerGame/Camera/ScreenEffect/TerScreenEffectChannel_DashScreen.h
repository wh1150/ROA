#pragma once

#include "Camera/ScreenEffect/TerScreenEffectChannel.h"
#include "Camera/ScreenEffect/TerDashScreenEffect.h"
#include "Engine/Scene.h"
#include "TerScreenEffectChannel_DashScreen.generated.h"

class APawn;
class UMaterialInstanceDynamic;

USTRUCT()
struct FTerDashScreenMaterialCache
{
	GENERATED_BODY()

	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> MID;

	FVector2D Radii = FVector2D(-1.0, -1.0);
	FVector2D Center = FVector2D(-1.0, -1.0);
	float Feather = -1.0f;
	float AspectRatio = -1.0f;
	float Blur = -1.0f;
	float Chromatic = -1.0f;
};

/** DashScreen's single slot, reusable materials and final-POV presentation. */
UCLASS()
class TERGAME_API UTerScreenEffectChannel_DashScreen : public UTerScreenEffectChannel
{
	GENERATED_BODY()

public:
	static FVector2D GetDirectionAxis(const FVector& Direction, const FRotator& CameraRotation);
	static FVector2D GetEllipseCenter(const FVector2D& PlayerCenter, const FVector2D& Axis,
		float Offset, float AspectRatio);
	static bool ProjectBounds(const FBox& Bounds, const FMatrix& ViewProjection, const FIntRect& Rect,
		FVector2D& Center, float& AspectRatio);
	static bool CanReplace(bool bContinuing, bool bCurrentPerfect, bool bIncomingPerfect);
	static float EvaluateStrength(const FTerDashScreenChannel& Channel, float Age,
		float InitialVisible, float InitialWeight, float Weight);

	virtual int32 GetSubmissionOrder() const override;
	virtual void Submit(const FTerScreenEffectContext& Context) override;

protected:
	virtual bool Start(const FTerScreenEffectContext& Context, const FTerScreenEffectState& State) override;
	virtual void Update(const FTerScreenEffectContext& Context, const FTerScreenEffectState& State) override;
	virtual void Stop() override;

private:
	UPROPERTY(Transient)
	TArray<FTerDashScreenMaterialCache> Materials;

	UPROPERTY(Transient)
	FTerDashScreenProfile Profile;

	UPROPERTY(Transient)
	FPostProcessSettings PostProcess;

	TWeakObjectPtr<APawn> Target;
	FTerDashEllipseSettings Ellipse;
	FVector2D DirectionAxis = FVector2D(1.0, 0.0);
	int32 MaterialIndex = INDEX_NONE;
	float Age = 0.0f;
	float Weight = 1.0f;
	float InitialWeight = 1.0f;
	float InitialBlur = 0.0f;
	float InitialChromatic = 0.0f;
	float VisibleBlur = 0.0f;
	float VisibleChromatic = 0.0f;
	bool bPerfectActive = false;
};
