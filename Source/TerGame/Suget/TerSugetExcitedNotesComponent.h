// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "TerSugetExcitedNotesComponent.generated.h"

class UMaterialBillboardComponent;
class UMaterialInstanceDynamic;
class UMaterialInterface;

/** 수젯 주변에 떠오르는 음표의 빌보드와 머티리얼을 재사용한다. */
UCLASS()
class TERGAME_API UTerSugetExcitedNotesComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	void UpdateExcitedNotes(float DeltaSeconds, const FVector& Center, float Scale, UMaterialInterface* NoteMaterial);
	void ClearExcitedNotes();

protected:
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
	void DestroyExcitedNotes();

	// --- 음표 렌더링 풀 -----------------------------
	UPROPERTY(Transient)
	TArray<TObjectPtr<UMaterialBillboardComponent>> ExcitedNotes;

	UPROPERTY(Transient)
	TArray<TObjectPtr<UMaterialInstanceDynamic>> ExcitedNoteMaterials;

	TArray<FVector> ExcitedNoteOrigins;
	TArray<int32> ExcitedNoteCycles;
	TArray<float> ExcitedNoteOpacities;
	TWeakObjectPtr<UMaterialInterface> PooledExcitedNoteMaterial;
	bool bExcitedNotesActive = false;
	float ExcitedNoteElapsed = 0.0f;
};
