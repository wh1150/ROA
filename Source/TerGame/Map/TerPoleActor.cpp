// Copyright Epic Games, Inc. All Rights Reserved.
#include "Map/TerPoleActor.h"

#include "Components/StaticMeshComponent.h"

UTerCableSocketComponent::UTerCableSocketComponent()
{
#if WITH_EDITORONLY_DATA
	bVisualizeComponent = true;  // editor sprite, so the socket can be seen and picked in the viewport
#endif
}

ATerPoleActor::ATerPoleActor()
{
	PrimaryActorTick.bCanEverTick = false;
	Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	Root->SetMobility(EComponentMobility::Static);
	SetRootComponent(Root);
	Pole = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Pole"));
	Pole->SetMobility(EComponentMobility::Static);
	Pole->SetupAttachment(Root);
}

TArray<UTerCableSocketComponent*> ATerPoleActor::GetCableSockets() const
{
	TArray<UTerCableSocketComponent*> Sockets;
	GetComponents(Sockets);
	Sockets.Sort([](const UTerCableSocketComponent& A, const UTerCableSocketComponent& B)
	{
		return A.SocketIndex != B.SocketIndex ? A.SocketIndex < B.SocketIndex : A.GetName() < B.GetName();
	});
	return Sockets;
}
