// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "Components/ActorComponent.h"
#include "CollisionQueryParams.h"
#include "Engine/OverlapResult.h"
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
	FVector CoverLocalOrigin = FVector::ZeroVector;
	FVector CoverLocalExtent = FVector::ZeroVector;
	FVector CoverCenter = FVector::ZeroVector;
	FVector AxisX = FVector::ForwardVector;
	FVector AxisY = FVector::RightVector;
	FVector2D HalfExtent = FVector2D::ZeroVector;
};

UENUM(BlueprintType)
enum class ETerCompanionCoverSearchStatus : uint8
{
	Idle,
	Pending,
	Found,
	Failed,
};

/** Searches near the player; ranks valid peek positions by distance from the companion. */
UCLASS(ClassGroup=(Ter), meta=(BlueprintSpawnableComponent))
class TERGAME_API UTerCompanionPeekCoverComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UTerCompanionPeekCoverComponent();

	// --- 엄폐 탐색 및 검증 -----------------------------
	/** Synchronous compatibility API. Runtime companion code uses BeginSearch/AdvanceSearch instead. */
	UFUNCTION(BlueprintCallable, Category="Ter|Companion|Cover")
	bool FindBestPeekCover(AActor* LeaderActor, const TArray<AActor*>& ThreatActors,
		FTerCompanionPeekCoverResult& OutResult) const;

	UFUNCTION(BlueprintCallable, Category="Ter|Companion|Cover")
	void BeginSearch(AActor* LeaderActor, const TArray<AActor*>& ThreatActors);

	void BeginValidation(const FTerCompanionPeekCoverResult& Cover, AActor* LeaderActor,
		const TArray<AActor*>& ThreatActors, bool bUseActualLocation, const FVector* MoveTarget = nullptr);

	UFUNCTION(BlueprintCallable, Category="Ter|Companion|Cover")
	ETerCompanionCoverSearchStatus AdvanceSearch();

	UFUNCTION(BlueprintCallable, Category="Ter|Companion|Cover")
	void CancelSearch();

	bool IsCoverValid(const FTerCompanionPeekCoverResult& Cover, AActor* LeaderActor,
		const TArray<AActor*>& ThreatActors, bool bUseActualLocation, FString& OutReason) const;
	bool IsMoveSegmentClear(const FVector& Start, const FVector& End) const;

	// --- 탐색 결과 조회 -----------------------------
	UFUNCTION(BlueprintPure, Category="Ter|Companion|Cover")
	ETerCompanionCoverSearchStatus GetSearchStatus() const { return SearchStatus; }

	UFUNCTION(BlueprintPure, Category="Ter|Companion|Cover")
	bool GetSearchResult(FTerCompanionPeekCoverResult& OutResult) const;

	const FString& GetSearchReason() const { return SearchReason; }

	// --- 탐색 환경 설정 -----------------------------
	void SetDebugEnabled(bool bEnabled);
	void SetPeekLeanAngle(float Angle) { PeekLeanAngle = FMath::Clamp(Angle, 0.0f, 80.0f); }
	void SetArrivalTolerance(float Radius) { ArrivalTolerance = FMath::Max(1.0f, Radius); }

	// --- 엄폐 탐색 속성 -----------------------------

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
	// --- 엔진 오버라이드 -----------------------------
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	// --- 충돌, 시야 및 피킹 위치 계산 -----------------------------
	float GetCollisionRadius() const;
	float GetBodyRadius() const;
	FVector GetObservationTarget(const AActor* Actor) const;
	FVector GetPeekOffset(const FTerCompanionPeekCoverResult& Cover, AActor* LeaderActor,
		const FVector& Location, float BodyRadius) const;
	bool IsPlayerVisible(const FVector& CenterLocation, AActor* LeaderActor,
		const TArray<AActor*>& ThreatActors) const;

	// --- 프레임 분할 탐색 컨텍스트 -----------------------------
	struct FSearchBudget
	{
		int32 Queries = 64;
		int32 Operations = 2048;
		double Deadline = 0.0;
		bool HasWork() const;
	};
	enum class ESearchPhase : uint8
	{
		Discover, Collect, RankComponent, Component, Face, SideStart, Sample, Refine, Emit,
		NextCandidate, Player, Body, Position, RouteDirect, RouteEdges, RouteSolve, RouteValidate, Commit
	};
	struct FComponentEntry
	{
		TWeakObjectPtr<UPrimitiveComponent> Component;
		float Distance = 0.0f;
	};
	struct FGeometryCache
	{
		TWeakObjectPtr<UPrimitiveComponent> Component;
		FTransform Transform;
		FVector LocalOrigin;
		FVector LocalExtent;
		FVector Center;
		FVector AxisX;
		FVector AxisY;
		FVector2D HalfExtent;
	};
	struct FSearchState
	{
		ESearchPhase Phase = ESearchPhase::Discover;
		TWeakObjectPtr<AActor> Leader;
		TArray<TWeakObjectPtr<AActor>> Threats;
		FCollisionQueryParams DiscoveryParams;
		FCollisionQueryParams PlayerParams;
		FCollisionQueryParams BodyParams;
		TArray<FOverlapResult> Overlaps;
		TSet<TWeakObjectPtr<UPrimitiveComponent>> Seen;
		TArray<FComponentEntry> Components;
		FComponentEntry RankedComponent;
		TArray<FVector> ComponentLocations;
		FVector LeaderOrigin = FVector::ZeroVector;
		FVector Origin = FVector::ZeroVector;
		FVector FaceCenter = FVector::ZeroVector;
		FVector Outward = FVector::ZeroVector;
		FVector SideDirection = FVector::ZeroVector;
		FVector CheckLocation = FVector::ZeroVector;
		FVector ThreatView = FVector::ZeroVector;
		FVector BodyRight = FVector::ZeroVector;
		FVector MoveTarget = FVector::ZeroVector;
		FVector RouteNodes[6];
		float RouteEdges[6][6] = {};
		float SearchRange = 0.0f;
		float LeaderRange = 0.0f;
		float MinimumHeight = 0.0f;
		float VerticalRange = 0.0f;
		float Gap = 0.0f;
		float Lean = 0.0f;
		float Arrival = 0.0f;
		int32 ComponentLimit = 0;
		float Radius = 0.0f;
		float BodyRadius = 0.0f;
		float TangentExtent = 0.0f;
		float PreviousOffset = 0.0f;
		float SampleOffset = 0.0f;
		float Low = 0.0f;
		float High = 0.0f;
		int32 OverlapIndex = 0;
		int32 RankIndex = 0;
		int32 ComponentIndex = 0;
		int32 FaceIndex = 0;
		int32 Side = -1;
		int32 SampleIndex = 1;
		int32 RefineIndex = 0;
		int32 ThreatIndex = 0;
		int32 PointIndex = 0;
		int32 EdgeA = 0;
		int32 EdgeB = 1;
		int32 RouteIndex = 0;
		bool bPreviousVisible = false;
		bool bValidationOnly = false;
		bool bUseActualLocation = false;
		bool bCheckMoveTarget = false;
		bool bFinalCheck = false;
	};
	// --- 탐색 단계 및 후보 검증 -----------------------------
	void BeginContext(AActor* LeaderActor, const TArray<AActor*>& ThreatActors);
	void AdvanceSearch(FSearchBudget& Budget);
	bool GetCoverGeometry(UPrimitiveComponent* Component, FTerCompanionPeekCoverResult& OutBase);
	FTerCompanionPeekCoverResult MakeSearchCandidate(float Offset) const;
	void QueueSearchCandidate(const FTerCompanionPeekCoverResult& Candidate);
	void RejectSearchCandidate(const TCHAR* Reason);
	void FinishSearch(bool bFound, const TCHAR* Reason);
	void StartCandidateValidation();
	bool IsSearchGeometryCurrent(const FTerCompanionPeekCoverResult& Cover) const;

	// --- 디버그 시각화 -----------------------------
	void DebugLabel(const FVector& Location, const TCHAR* Text, const FColor& Color) const;
	void DebugTrace(const FVector& Start, const FVector& End, const FHitResult& Hit,
		const TCHAR* Label, const FColor& Color) const;
	void DebugReport(const FString& Result) const;

	// --- 탐색 런타임 상태 -----------------------------
	FSearchState Search;
	ETerCompanionCoverSearchStatus SearchStatus = ETerCompanionCoverSearchStatus::Idle;
	FString SearchReason;
	TArray<FGeometryCache> GeometryCache;
	int32 NextGeometryCacheSlot = 0;
	UPROPERTY(Transient)
	TArray<FTerCompanionPeekCoverResult> SearchCandidates;
	UPROPERTY(Transient)
	FTerCompanionPeekCoverResult SearchBase;
	UPROPERTY(Transient)
	FTerCompanionPeekCoverResult SearchCandidate;

	// --- 실행 시 설정 및 디버그 상태 -----------------------------
	bool bDebugEnabled = false;
	float PeekLeanAngle = 52.5f;
	float ArrivalTolerance = 5.0f;
	mutable TArray<FString> DebugRows;
	mutable int32 DebugCandidateNumber = 0;

	friend struct FTerCompanionCoverTestAccess;
};
