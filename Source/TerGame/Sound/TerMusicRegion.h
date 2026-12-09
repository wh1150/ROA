#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "TerMusicRegion.generated.h"

class UBoxComponent;
class USoundBase;
class UTerMusicRegionSubsystem;

/** 로컬 플레이어의 위치로 2D 배경음악을 선택하는 월드 영역. */
UCLASS(Blueprintable)
class TERGAME_API ATerMusicRegion : public AActor
{
	GENERATED_BODY()

public:
	ATerMusicRegion();
	bool IsMusicBounds(const UPrimitiveComponent* Component) const;

	// --- 지역 음악 설정 -----------------------------
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Music|Bounds")
	TObjectPtr<UBoxComponent> Bounds;

	/** 영역에 들어왔을 때 재생할 루프 음원. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Music")
	TSoftObjectPtr<USoundBase> Music;

	/** 겹치는 영역 중 높은 값의 음악을 재생한다. 기본값은 0. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Music")
	int32 Priority = 0;

	/** 진입 페이드 시간. 단위는 초이며 0이면 즉시 적용한다. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Music|Fade", meta = (ClampMin = "0.0", Units = "s"))
	float FadeInSeconds = 1.0f;

	/** 이탈 페이드 시간. 단위는 초이며 0이면 즉시 적용한다. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Music|Fade", meta = (ClampMin = "0.0", Units = "s"))
	float FadeOutSeconds = 2.0f;

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
	friend class UTerMusicRegionSubsystem;

	/** 이 영역에 머무는 동안 전투 BGM을 억제한다. 지역 음원 없이도 사용할 수 있다. */
	UPROPERTY(EditAnywhere, Category = "Music")
	bool bSuppressCombatMusic = false;

	// --- 음악 영역 오버랩 -----------------------------
	UFUNCTION()
	void OnBoundsBeginOverlap(UPrimitiveComponent* Component, AActor* OtherActor,
		UPrimitiveComponent* OtherComponent, int32 OtherBodyIndex, bool bFromSweep, const FHitResult& Hit);

	UFUNCTION()
	void OnBoundsEndOverlap(UPrimitiveComponent* Component, AActor* OtherActor,
		UPrimitiveComponent* OtherComponent, int32 OtherBodyIndex);

	TWeakObjectPtr<UTerMusicRegionSubsystem> MusicRegions;
};
