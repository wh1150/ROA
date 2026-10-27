#include "World/Spawn/TerEnemySpawnPreviewComponent.h"

#include "Engine/World.h"
#include "GameFramework/Pawn.h"

UTerEnemySpawnPreviewComponent::UTerEnemySpawnPreviewComponent()
{
	bIsEditorOnly = true;
	SetFlags(RF_Transient);
	PrimaryComponentTick.bCanEverTick = false;
	SetHiddenInGame(true);
#if WITH_EDITOR
	SetIsVisualizationComponent(true);
#endif
}

void UTerEnemySpawnPreviewComponent::CreateChildActor(TFunction<void(AActor*)> CustomizerFunc)
{
#if WITH_EDITOR
	const UWorld* World = GetWorld();
	if (!World || (World->WorldType != EWorldType::Editor && World->WorldType != EWorldType::EditorPreview)) return;
	Super::CreateChildActor([CustomizerFunc](AActor* Actor)
	{
		if (CustomizerFunc) CustomizerFunc(Actor);
		Actor->SetActorEnableCollision(false);
		if (APawn* Pawn = Cast<APawn>(Actor))
		{
			Pawn->AutoPossessAI = EAutoPossessAI::Disabled;
			Pawn->AutoPossessPlayer = EAutoReceiveInput::Disabled;
		}
	});
#endif
}
