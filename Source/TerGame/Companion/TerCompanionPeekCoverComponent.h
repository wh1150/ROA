// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "Components/ActorComponent.h"
#include "TerCompanionPeekCoverComponent.generated.h"

class UPrimitiveComponent;

UENUM(BlueprintType)
enum class ETerCompanionPeekDirection : uint8
{
	Above,
	Left,
	Right,
};

USTRUCT(BlueprintType)
struct FTerCompanionPeekCoverResult
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category="Companion Cover")
	bool bFoundCover = false;

	UPROPERTY(BlueprintReadOnly, Category="Companion Cover")
	FVector HideLocation = FVector::ZeroVector;

	UPROPERTY(BlueprintReadOnly, Category="Companion Cover")
	FVector PeekOffset = FVector::ZeroVector;

	UPROPERTY(BlueprintReadOnly, Category="Companion Cover")
	FVector BodyOffset = FVector::ZeroVector;

	UPROPERTY(BlueprintReadOnly, Category="Companion Cover")
	TObjectPtr<AActor> CoverActor = nullptr;

	UPROPERTY(BlueprintReadOnly, Category="Companion Cover")
	TObjectPtr<UPrimitiveComponent> CoverComponent = nullptr;

	UPROPERTY(BlueprintReadOnly, Category="Companion Cover")
	ETerCompanionPeekDirection PeekDirection = ETerCompanionPeekDirection::Above;

	UPROPERTY(BlueprintReadOnly, Category="Companion Cover")
	TArray<FVector> MoveWaypoints;

	// Snapshot used for routing and detecting a moved cover object.
	FTransform CoverTransform = FTransform::Identity;
	FVector CoverCenter = FVector::ZeroVector;
	FVector AxisX = FVector::ForwardVector;
	FVector AxisY = FVector::RightVector;
	FVector2D HalfExtent = FVector2D::ZeroVector;
};

/** Searches near the player; ranks valid peek positions by distance from the companion. */
UCLASS(ClassGroup=(Ter), meta=(BlueprintSpawnableComponent))
class TERGAME_API UTerCompanionPeekCoverComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UTerCompanionPeekCoverComponent();
	void SetDebugEnabled(bool bEnabled);
	void SetPeekLeanAngle(float Angle) { PeekLeanAngle = FMath::Clamp(Angle, 0.0f, 80.0f); }
	void SetArrivalTolerance(float Radius) { ArrivalTolerance = FMath::Max(1.0f, Radius); }

	UFUNCTION(BlueprintCallable, Category="Ter|Companion|Cover")
	bool FindBestPeekCover(AActor* LeaderActor, const TArray<AActor*>& ThreatActors,
		FTerCompanionPeekCoverResult& OutResult) const;
	bool IsCoverValid(const FTerCompanionPeekCoverResult& Cover, AActor* LeaderActor,
		const TArray<AActor*>& ThreatActors, bool bUseActualLocation, FString& OutReason) const;
	bool IsMoveSegmentClear(const FVector& Start, const FVector& End) const;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Cover Search", meta=(ClampMin="1.0"))
	float SearchRadius = 1400.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Cover Search", meta=(ClampMin="1.0"))
	float MaximumLeaderDistance = 1600.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Cover Search", meta=(ClampMin="1", ClampMax="32"))
	int32 MaxCandidateComponents = 8;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Cover Search", meta=(ClampMin="1.0"))
	float MinimumCoverHeight = 40.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Cover Search", meta=(ClampMin="0.0"))
	float MaximumVerticalOffset = 250.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Cover Search", meta=(ClampMin="0.0"))
	float CoverSurfaceGap = 2.0f;

private:
	float GetCollisionRadius() const;
	float GetBodyRadius() const;
	FVector GetObservationTarget(const AActor* Actor) const;
	FVector GetPeekOffset(const FTerCompanionPeekCoverResult& Cover, AActor* LeaderActor,
		const FVector& Location) const;
	bool IsPlayerVisible(const FVector& CenterLocation, AActor* LeaderActor,
		const TArray<AActor*>& ThreatActors) const;
	void BuildCandidates(UPrimitiveComponent* Component, AActor* LeaderActor,
		const TArray<AActor*>& ThreatActors, TArray<FTerCompanionPeekCoverResult>& OutCandidates) const;
	bool BuildMoveRoute(FTerCompanionPeekCoverResult& Candidate) const;
	void DebugLabel(const FVector& Location, const FString& Text, const FColor& Color) const;
	void DebugTrace(const FVector& Start, const FVector& End, const FHitResult& Hit,
		const FString& Label, const FColor& Color) const;
	void DebugReport(const FString& Result) const;

	bool bDebugEnabled = false;
	float PeekLeanAngle = 52.5f;
	float ArrivalTolerance = 5.0f;
	mutable TArray<FString> DebugRows;
	mutable int32 DebugCandidateNumber = 0;
};
