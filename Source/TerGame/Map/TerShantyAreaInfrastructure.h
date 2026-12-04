#pragma once
#include "CoreMinimal.h"
#include "PCGManagedResource.h"
#include "TerShantyAreaInfrastructure.generated.h"
class ALandscape;
UCLASS()
class UTerSlumAreaRoadLayer : public UPCGManagedResource
{
	GENERATED_BODY()
  public:
	UPROPERTY() TSoftObjectPtr<ALandscape> Landscape;
	UPROPERTY() FGuid LayerGuid;
	virtual bool Release(bool bHardRelease, TSet<TSoftObjectPtr<AActor>> &OutActorsToDelete) override;
};
class UPCGComponent;
class UPCGTerShantyClustersSettings;
namespace TerShanty
{
struct FLayoutInput;
struct FLayoutResult;
void SpawnAreaInfrastructure(UPCGComponent &Component, const UPCGTerShantyClustersSettings &Settings,
                             const FLayoutInput &Input, const FLayoutResult &Layout, const TArray<UClass *> &Classes);
} // namespace TerShanty
