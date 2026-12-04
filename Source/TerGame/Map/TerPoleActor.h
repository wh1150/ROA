// Copyright Epic Games, Inc. All Rights Reserved.
#pragma once

#include "CoreMinimal.h"
#include "Components/SceneComponent.h"
#include "GameFramework/Actor.h"
#include "TerPoleActor.generated.h"

class UStaticMeshComponent;

/**
 * Where a cable leaves a pole. Add it to a pole Blueprint and move it in the viewport.
 * ATerSplineActor joins socket N of one pole to socket N of the next. A socket tagged FrontN instead joins the one
 * tagged BackN on the next pole. When a pole repeats an index (sockets all left at 0, no tags), its sockets join those
 * at the same height on the next pole instead.
 */
UCLASS(ClassGroup = (Ter), meta = (BlueprintSpawnableComponent, DisplayName = "Ter Cable Socket"))
class TERGAME_API UTerCableSocketComponent : public USceneComponent
{
	GENERATED_BODY()
public:
	UTerCableSocketComponent();

	/** Lines run between sockets with the same index on neighbouring poles. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Cable Socket")
	int32 SocketIndex = 0;
};

/**
 * A pole placed at a spline point (BP_TerPoleBase and its children). The mesh, the cable sockets and anything else
 * (lights, decals) live in the Blueprint; ATerSplineActor spawns it as a child actor.
 */
UCLASS(Blueprintable)
class TERGAME_API ATerPoleActor : public AActor
{
	GENERATED_BODY()
public:
	ATerPoleActor();

	/** At the foot of the pole: the spline point. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Pole")
	TObjectPtr<USceneComponent> Root;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Pole")
	TObjectPtr<UStaticMeshComponent> Pole;

	/** A fallen or snapped pole: the lines to it are built as broken cables lying on the ground. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Pole")
	bool bFallen = false;

	/** The cable sockets, sorted by SocketIndex. */
	UFUNCTION(BlueprintPure, Category = "Pole")
	TArray<UTerCableSocketComponent*> GetCableSockets() const;
};
