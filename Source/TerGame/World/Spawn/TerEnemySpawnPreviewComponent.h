#pragma once

#include "Components/ChildActorComponent.h"
#include "TerEnemySpawnPreviewComponent.generated.h"

/** Editor-only child actor visualization; never creates a Pawn in a play world, including PIE. */
UCLASS()
class UTerEnemySpawnPreviewComponent : public UChildActorComponent
{
	GENERATED_BODY()

public:
	UTerEnemySpawnPreviewComponent();
	virtual void CreateChildActor(TFunction<void(AActor*)> CustomizerFunc = nullptr) override;

#if WITH_EDITOR
protected:
	virtual void OnRegister() override;
#endif
};
