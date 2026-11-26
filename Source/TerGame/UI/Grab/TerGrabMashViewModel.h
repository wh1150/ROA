#pragma once

#include "MVVMViewModelBase.h"
#include "TerGrabMashViewModel.generated.h"

UCLASS(BlueprintType)
class TERGAME_API UTerGrabMashViewModel : public UMVVMViewModelBase
{
	GENERATED_BODY()

private:
	friend class UTerGrabMashWidget;

	void SetProgress(float InGrabGaugePercent, float InGunFireRemainingPercent, float InGunFiringProgressPercent)
	{
		UE_MVVM_SET_PROPERTY_VALUE(GrabGaugePercent, FMath::Clamp(InGrabGaugePercent, 0.0f, 1.0f));
		UE_MVVM_SET_PROPERTY_VALUE(GunFireRemainingPercent, FMath::Clamp(InGunFireRemainingPercent, 0.0f, 1.0f));
		UE_MVVM_SET_PROPERTY_VALUE(GunFiringProgressPercent, FMath::Clamp(InGunFiringProgressPercent, 0.0f, 1.0f));
	}

	/** 탈출 진행 비율. 1이면 탈출한다. */
	UPROPERTY(BlueprintReadOnly, FieldNotify, Category="Grab Mash", meta=(AllowPrivateAccess="true"))
	float GrabGaugePercent = 0.0f;

	/** 첫 발사까지 남은 준비 시간의 비율. 준비 시작 시 1, 발사 시작 시 0. */
	UPROPERTY(BlueprintReadOnly, FieldNotify, Category="Grab Mash", meta=(AllowPrivateAccess="true"))
	float GunFireRemainingPercent = 0.0f;

	/** 연사 시작부터 잡기 제한 시간까지의 진행 비율. */
	UPROPERTY(BlueprintReadOnly, FieldNotify, Category="Grab Mash", meta=(AllowPrivateAccess="true"))
	float GunFiringProgressPercent = 0.0f;
};
