#pragma once

#include "ProceduralMeshComponent.h"
#include "TerMuleDiveCollider.generated.h"

class ACharacter;

/** One player-blocking perimeter around the chassis and both posed front arms. */
UCLASS()
class UTerMuleDiveCollider : public UProceduralMeshComponent
{
	GENERATED_BODY()

public:
	UTerMuleDiveCollider(const FObjectInitializer& ObjectInitializer);
	void BeginDive(ACharacter& Mule, bool bReplaceBodyCollision = true);
	void EndDive(ACharacter& Mule);
	void FitPose(TConstArrayView<FSphere> Armor, double FloorZ, double CoreRadius, double Expansion);
	bool ClipContact(const FVector& Center, double Radius, double HalfHeight, double& Enter, double& Leave, FVector& Push,
		const FVector& ExitDirection = FVector::ZeroVector) const;

protected:
	virtual void InitializeComponent() override;

private:
	static constexpr int32 Sides = 16;
	struct FFootprint
	{
		double Limit[Sides] = {};
		double Bottom = 0.0;
		double Top = 0.0;
	};
	FFootprint Previous, Current;
	FVector Normal[Sides];
	TArray<FVector> Vertices;
	bool bFirstPose = true;
	bool bDiveActive = false;
	bool bRestoreBodyResponses = false;
	ECollisionResponse SavedCapsuleResponse = ECR_Block;
	ECollisionResponse SavedMeshResponse = ECR_Block;
};
