// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "Suget/TerCompanionTypes.h"
#include "GameFramework/Pawn.h"

#include "TerCompanion.generated.h"

class USceneComponent;
class USphereComponent;
class UStaticMeshComponent;
class UPrimitiveComponent;
class UTerCompanionMovementComponent;

DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FTerCompanionBehaviorChanged, FGameplayTag, PreviousBehavior, FGameplayTag, NewBehavior);

/** Common behavior arbitration and presentation root for every Ter companion. */
UCLASS(Abstract, Blueprintable)
class TERGAME_API ATerCompanion : public APawn
{
	GENERATED_BODY()

public:
	ATerCompanion(const FObjectInitializer& ObjectInitializer = FObjectInitializer::Get());

	// --- 오버라이드 -----------------------------
	virtual void Tick(float DeltaSeconds) override;

	// --- 고유 함수 -----------------------------
	UFUNCTION(BlueprintCallable, Category="Ter|Companion|Behavior")
	void SubmitBehaviorRequest(FTerCompanionBehaviorRequest Request);

	UFUNCTION(BlueprintCallable, Category="Ter|Companion|Behavior")
	void RemoveBehaviorRequest(FName RequestId);

	// --- 델리게이트 -----------------------------
	UPROPERTY(BlueprintAssignable, Category="Ter|Companion|Behavior")
	FTerCompanionBehaviorChanged OnBehaviorChanged;

	// --- 게터 -----------------------------
	UFUNCTION(BlueprintPure, Category="Ter|Companion")
	AActor* GetCompanionLeader() const { return CompanionLeader.Get(); }

	UFUNCTION(BlueprintPure, Category="Ter|Companion|Behavior")
	FGameplayTag GetActiveBehaviorTag() const { return ActiveBehaviorRequest.BehaviorTag; }

	UFUNCTION(BlueprintPure, Category="Ter|Companion")
	USphereComponent* GetCollisionComponent() const { return CollisionComponent; }

	UFUNCTION(BlueprintPure, Category="Ter|Companion")
	USceneComponent* GetVisualRoot() const { return VisualRoot; }

	UFUNCTION(BlueprintPure, Category="Ter|Companion")
	UTerCompanionMovementComponent* GetCompanionMovement() const { return CompanionMovement; }

	// --- 세터 -----------------------------
	UFUNCTION(BlueprintCallable, Category="Ter|Companion")
	virtual void SetCompanionLeader(AActor* NewLeader);

protected:
	virtual void BeginPlay() override;

	// --- 행동 요청 -----------------------------
	virtual bool UsesBehaviorStateTree() const { return false; }
	virtual float ScoreBehaviorRequest(const FTerCompanionBehaviorRequest& Request) const;
	virtual bool IsBehaviorRequestValid(const FTerCompanionBehaviorRequest& Request) const;
	virtual void HandleActiveBehaviorChanged(const FTerCompanionBehaviorRequest& PreviousRequest, const FTerCompanionBehaviorRequest& NewRequest);
	const FTerCompanionBehaviorRequest& GetActiveBehaviorRequest() const { return ActiveBehaviorRequest; }
	const FTerCompanionBehaviorPolicy* FindBehaviorPolicy(const FGameplayTag& BehaviorTag) const;

	// --- 관심 대상 감지 -----------------------------
	virtual void HandleInterestSourceDetected(AActor* InterestActor, const FVector& InterestLocation);
	virtual bool CanNoticeInterestSource() const { return true; }
	bool IsInterestSourceVisible(AActor* Actor) const;

	// --- Blueprint 설정과 기본 컴포넌트 -----------------------------
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Ter|Companion|Behavior")
	TArray<FTerCompanionBehaviorPolicy> BehaviorPolicies;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Ter|Companion")
	TObjectPtr<USphereComponent> CollisionComponent;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Ter|Companion")
	TObjectPtr<USceneComponent> VisualRoot;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Ter|Companion")
	TObjectPtr<UStaticMeshComponent> PlaceholderMesh;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Ter|Companion")
	TObjectPtr<USphereComponent> AwarenessSphere;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Ter|Companion")
	TObjectPtr<UTerCompanionMovementComponent> CompanionMovement;

	UPROPERTY(EditAnywhere, Category="Ter|Companion", meta=(ClampMin="0.0"))
	float AwarenessRadius = 2000.0f;

private:
	friend struct FTerSugetStateTreeAccess;
	friend struct FTerSugetStateTreeTestAccess;

	// --- 행동 요청 -----------------------------
	void EvaluateBehaviorRequests();
	void PruneInvalidBehaviorRequests();
	void ChangeActiveBehavior(const FTerCompanionBehaviorRequest& NewRequest);

	// --- 관심 대상 감지 -----------------------------
	UFUNCTION()
	void HandleAwarenessBeginOverlap(UPrimitiveComponent* OverlappedComponent, AActor* OtherActor,
		UPrimitiveComponent* OtherComponent, int32 OtherBodyIndex, bool bFromSweep, const FHitResult& SweepResult);

	void QueueInterestSource(AActor* Actor);
	void CheckPendingInterestSources();

	// --- 설정과 런타임 상태 -----------------------------
	UPROPERTY(EditInstanceOnly, Category="Ter|Companion")
	TWeakObjectPtr<AActor> CompanionLeader;

	TMap<FName, FTerCompanionBehaviorRequest> BehaviorRequests;
	FTerCompanionBehaviorRequest ActiveBehaviorRequest;
	double ActiveBehaviorStartedAt = 0.0;

	TSet<TWeakObjectPtr<AActor>> PendingInterestSources;
	float InterestSightCheckElapsed = 0.0f;
};
