#include "TerBulletTimeNiagaraComponent.h"

#include "Combat/TerTimeControlSubsystem.h"
#include "ContentStreaming.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/WorldSettings.h"
#include "Misc/App.h"
#include "NiagaraSystem.h"
#include "NiagaraWorldManager.h"
#include "System/TerUtilLibrary.h"

UTerBulletTimeNiagaraComponent* UTerBulletTimeNiagaraComponent::Spawn(UNiagaraSystem* System,
	AActor* SourceActor, const FTransform& Transform, USceneComponent* AttachParent,
	FName SocketName, bool bAbsoluteScale, bool bAutoActivate)
{
	UWorld* World = IsValid(SourceActor) ? SourceActor->GetWorld() : nullptr;
	if (!System || !World || !FApp::CanEverRender() || World->IsNetMode(NM_DedicatedServer))
	{
		return nullptr;
	}
	if (AttachParent && AttachParent->GetWorld() != World)
	{
		return nullptr;
	}

	const APawn* SourcePawn = AttachParent ? Cast<APawn>(SourceActor) : nullptr;
	const bool bLocalPlayerEffect = SourcePawn && SourcePawn->IsLocallyViewed();
	if (System->AllowCullingForLocalPlayers() || !bLocalPlayerEffect)
	{
		if (FNiagaraWorldManager* WorldManager = FNiagaraWorldManager::Get(World))
		{
			const FVector CullLocation = AttachParent ? AttachParent->GetComponentLocation() : Transform.GetLocation();
			if (WorldManager->ShouldPreCull(System, CullLocation))
			{
				return nullptr;
			}
		}
	}

	AActor* EffectOwner = AttachParent ? AttachParent->GetOwner() : World->GetWorldSettings();
	UTerBulletTimeNiagaraComponent* Component = NewObject<UTerBulletTimeNiagaraComponent>(
		EffectOwner ? static_cast<UObject*>(EffectOwner) : World, NAME_None, RF_Transient);
	Component->SetAutoActivate(false);
	Component->SetAsset(System);
	// Set before time-control registration so its original Solo state is preserved.
	const FNiagaraVariable ForceSoloParameter(FNiagaraTypeDefinition::GetBoolDef(), TEXT("User.ForceSolo"));
	Component->SetForceSolo(System->GetExposedParameters().GetParameterValue<FNiagaraBool>(ForceSoloParameter).GetValue());
	Component->SetAutoDestroy(true);
	Component->bAllowAnyoneToDestroyMe = true;
	Component->SetVisibleInRayTracing(false);
#if WITH_EDITORONLY_DATA
	Component->bWaitForCompilationOnActivate = GIsAutomationTesting;
#endif
	if (AttachParent)
	{
		Component->SetupAttachment(AttachParent, SocketName);
	}
	Component->SetAbsolute(!AttachParent, !AttachParent, bAbsoluteScale);
	Component->SetRelativeTransform(Transform);
	Component->RegisterComponentWithWorld(World);
	if (bAutoActivate)
	{
		Component->Activate(true);
	}
	if (UTerTimeControlSubsystem* TimeControl = UTerUtilLibrary::GetWorldSubsystem<UTerTimeControlSubsystem>(SourceActor))
	{
		TimeControl->RegisterActorEffect(Component, SourceActor);
	}
	if (AttachParent)
	{
		IStreamingManager::Get().NotifyPrimitiveUpdated(Component);
	}
	return Component;
}
