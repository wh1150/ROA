// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "Items/TerItemFragment.h"
#include "UI/Acquisition/TerAcquisitionBannerTypes.h"
#include "UObject/SoftObjectPtr.h"
#include "TerItemFragment_UI.generated.h"

class FDataValidationContext;
class UTexture2D;
class UTerItemDefinition;

/** UI presentation shared by inventory-facing item widgets. */
UCLASS()
class TERGAME_API UTerItemFragment_UI : public UTerItemFragment
{
	GENERATED_BODY()

public:
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="UI")
	TSoftObjectPtr<UTexture2D> Icon;

	// --- 설명형 특수효과의 제목이다. 비어 있으면 아이템 이름을 사용한다. -----------------------------
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="UI",
		meta=(ToolTip="모듈 정보의 특수효과 제목입니다. 비워 두면 아이템 이름을 사용합니다."))
	FText SpecialEffectName;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="UI|Acquisition Banner")
	ETerAcquisitionBannerOverride AcquisitionBannerOverride = ETerAcquisitionBannerOverride::UseCategoryRule;

#if WITH_EDITOR
	virtual EDataValidationResult ValidateFragment(const UTerItemDefinition& OwnerDefinition, FDataValidationContext& Context) const override;
#endif
};
