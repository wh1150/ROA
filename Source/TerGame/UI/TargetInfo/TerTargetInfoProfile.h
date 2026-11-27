#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "Engine/DeveloperSettings.h"
#include "UI/TargetInfo/TerTargetInfoWidget.h"
#include "TerTargetInfoProfile.generated.h"

class UCurveFloat;

UENUM(BlueprintType)
enum class ETerTargetInfoHealthMode : uint8
{
	Inherit,
	ScreenTopCenter,
	AboveTarget,
	LeaderLine
};

UENUM(BlueprintType)
enum class ETerTargetInfoShieldMode : uint8
{
	Inherit,
	Summary,
	PerArmorRow
};

USTRUCT(BlueprintType)
struct FTerTargetInfoEffectProfile
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, Category="Effect", meta=(DisplayName="Use Custom Timing"))
	bool bOverride = false;

	UPROPERTY(EditAnywhere, Category="Effect", meta=(EditCondition="bOverride"))
	bool bEnabled = true;

	UPROPERTY(EditAnywhere, Category="Effect", meta=(EditCondition="bOverride && bEnabled", ClampMin="0.0", Units="s"))
	float Delay = 0.0f;

	UPROPERTY(EditAnywhere, Category="Effect", meta=(EditCondition="bOverride && bEnabled", ClampMin="0.0", Units="s"))
	float Duration = 0.2f;

	/** 정규화된 시간에 따른 연출 진행률. */
	UPROPERTY(EditAnywhere, Category="Effect", meta=(EditCondition="bOverride && bEnabled"))
	TSoftObjectPtr<UCurveFloat> Curve;
};

UENUM(BlueprintType)
enum class ETerTargetInfoFinalHealthPlacement : uint8
{
    AboveTarget,
    ScreenTopCenter
};

UENUM(BlueprintType)
enum class ETerTargetInfoArmorPlacement : uint8
{
    Inherit UMETA(Hidden),
    LeaderLine UMETA(Hidden),
    BelowHealth,
    Combined UMETA(DisplayName = "Combine"),
    None
};

UENUM(BlueprintType)
enum class ETerArmorSignalLossPlacement : uint8
{
    BesideBone UMETA(DisplayName = "Beside Bone"),
    ScreenTopCenter UMETA(DisplayName = "In Below Health Row"),
    Disabled
};

USTRUCT(BlueprintType)
struct FTerTargetInfoScanSequence
{
    GENERATED_BODY()

    // --- 타겟 영역 -----------------------------
    UPROPERTY(EditAnywhere, Category="Anchors", meta=(ClampMin="0.01"))
    float AreaScale = 1.0f;

    // --- 코너 스캔 등장 및 퇴장 -----------------------------
    // 가로와 세로 코너 팔 각각의 화면 픽셀 길이.
    UPROPERTY(EditAnywhere, Category="Animation|Corner Scan|Entrance", meta=(ClampMin="0.0", DisplayName="Corner Length (px)"))
    float CornerLengthPixels = 40.0f;

    UPROPERTY(EditAnywhere, Category="Animation|Corner Scan|Entrance", meta=(ClampMin="0.0", Units="s"))
    float CornerDuration = 0.25f;

    UPROPERTY(EditAnywhere, Category="Animation|Corner Scan|Entrance")
    TSoftObjectPtr<UCurveFloat> CornerCurve;

    UPROPERTY(EditAnywhere, Category="Animation|Corner Scan|Exit", meta=(ClampMin="0.0", Units="s"))
    float ExitDelay = 1.0f;

    UPROPERTY(EditAnywhere, Category="Animation|Corner Scan|Exit", meta=(ClampMin="0.0", Units="s"))
    float ExitDuration = 0.25f;

    UPROPERTY(EditAnywhere, Category="Animation|Corner Scan|Exit")
    TSoftObjectPtr<UCurveFloat> ExitCurve;

    // --- 닷 등장, 이동 및 소멸 -----------------------------
    UPROPERTY(EditAnywhere, Category="Animation|Dots", meta=(ClampMin="0.0", Units="s"))
    float DotDelay = 0.1f;

    UPROPERTY(EditAnywhere, Category="Animation|Dots", meta=(ClampMin="0.0", Units="s"))
    float DotBlinkDuration = 0.15f;

    UPROPERTY(EditAnywhere, Category="Animation|Dots", meta=(ClampMin="0.0"))
    float DotStartRatio = 0.35f;

    UPROPERTY(EditAnywhere, Category="Animation|Dots", meta=(ClampMin="0.0"))
    float DotEndRatio = 1.25f;

    UPROPERTY(EditAnywhere, Category="Animation|Dots", meta=(ClampMin="0.0", Units="s"))
    float DotMoveDuration = 0.3f;

    UPROPERTY(EditAnywhere, Category="Animation|Dots")
    TSoftObjectPtr<UCurveFloat> DotMoveCurve;

    // 이동이 끝난 닷이 페이드 아웃 전에 3번 깜빡이는 시간.
    UPROPERTY(EditAnywhere, Category="Animation|Dots", meta=(ClampMin="0.0", Units="s"))
    float DotExitBlinkDuration = 0.15f;

    UPROPERTY(EditAnywhere, Category="Animation|Dots", meta=(ClampMin="0.0", Units="s"))
    float DotFadeOutDuration = 0.15f;

    // 커브의 0에서 1까지의 진행값을 반전해 닷의 불투명도로 사용한다.
    UPROPERTY(EditAnywhere, Category="Animation|Dots")
    TSoftObjectPtr<UCurveFloat> DotFadeOutCurve;

    // --- 아머 패널 배치 -----------------------------
    UPROPERTY(EditAnywhere, Category="Armor|Panel Layout")
    ETerTargetInfoArmorPlacement ArmorPlacement = ETerTargetInfoArmorPlacement::BelowHealth;

    // 아머 패널과 코너스캔·다른 리드라인 사이 간격, 화면 가장자리 여백 (화면 픽셀).
    UPROPERTY(EditAnywhere, Category="Armor|Panel Layout", meta=(ClampMin="0.0"))
    float ArmorLeaderGap = 16.0f;

    // 같은 쪽에 쌓인 아머 패널 사이 세로 간격 (화면 픽셀).
    UPROPERTY(EditAnywhere, Category="Armor|Panel Layout", meta=(ClampMin="0.0"))
    float ArmorLeaderRowGap = 6.0f;

    UPROPERTY(EditAnywhere, Category="Armor|Panel Layout", meta=(ClampMin="0.01", Units="s"))
    float ArmorReorderInterval = 1.3f;

    // --- 아머 파괴 표시 -----------------------------
    UPROPERTY(EditAnywhere, Category="Armor|Panel Layout")
    ETerArmorSignalLossPlacement SignalLossPlacement = ETerArmorSignalLossPlacement::BesideBone;

    UPROPERTY(EditAnywhere, Category="Armor|Panel Layout", meta=(ClampMin="0.0", DisplayName="Signal Loss Offset (px)", EditCondition="SignalLossPlacement == ETerArmorSignalLossPlacement::BesideBone"))
    float ArmorSignalLossOffsetPixels = 24.0f;

    // --- 아머 리드라인 형태 -----------------------------
    // 리드라인 3D 꺾임점까지의 거리. 본에서 몸체 중심 반대쪽(수평)으로 몸체 수평 반경 x 이 값만큼 나간 월드 위치에서 꺾인다.
    UPROPERTY(EditAnywhere, Category="Armor|Leader Line Shape", meta=(ClampMin="0.05"))
    float ArmorLeaderReach = 0.5f;

    // 3D 꺾임점의 높이 보정. 몸체 반높이 x 이 값만큼 몸체 중심 높이에서 멀어지는 쪽(본이 위면 위, 아래면 아래)으로 띄운다.
    // 옆으로 뻗는 파츠의 리드라인이 수평으로 눕지 않고 3D로 기울어 꺾이게 한다. 음수면 반대(중심 쪽)로 모은다.
    UPROPERTY(EditAnywhere, Category="Armor|Leader Line Shape")
    float ArmorLeaderLift = 0.35f;

    // 꺾임이 보이도록 코너스캔 밖으로 나온 첫 구간이 가져야 하는 최소 길이 (화면 픽셀).
    UPROPERTY(EditAnywhere, Category="Armor|Leader Line Shape", meta=(ClampMin="1.0"))
    float ArmorLeaderMinLength = 24.0f;

    // 패널에 들어가기 전 수평 착지선의 최소 길이 (화면 픽셀).
    UPROPERTY(EditAnywhere, Category="Armor|Leader Line Shape", meta=(ClampMin="0.0"))
    float ArmorLeaderLanding = 24.0f;

    // --- 아머 등장 및 합류 애니메이션 -----------------------------
    UPROPERTY(EditAnywhere, Category="Animation|Armor|Reveal and Docking", meta=(DisplayName="Armor Animation Enabled"))
    bool bArmorAnimationEnabled = true;

    UPROPERTY(EditAnywhere, Category="Animation|Armor|Reveal and Docking", meta=(ClampMin="0.0", Units="s"))
    float ArmorStartInterval = 0.12f;

    UPROPERTY(EditAnywhere, Category="Animation|Armor|Reveal and Docking", meta=(ClampMin="0.0", Units="s"))
    float ArmorLeaderDuration = 0.25f;

    UPROPERTY(EditAnywhere, Category="Animation|Armor|Reveal and Docking")
    TSoftObjectPtr<UCurveFloat> ArmorLeaderCurve;

    // 리드라인이 다 뻗은 뒤 아머 위젯이 3번 깜빡이며 나타나는 시간.
    UPROPERTY(EditAnywhere, Category="Animation|Armor|Reveal and Docking", meta=(ClampMin="0.0", Units="s"))
    float ArmorPanelBlinkDuration = 0.2f;

    UPROPERTY(EditAnywhere, Category="Animation|Armor|Reveal and Docking", meta=(ClampMin="0.0", Units="s"))
    float ArmorLeaderHold = 5.0f;

    // 아머 재선택 시 코너스캔과 포스트 프로세스를 유지하는 시간.
    UPROPERTY(EditAnywhere, Category="Animation|Armor", meta=(ClampMin="0.0", Units="s"))
    float ArmorFocusHoldDuration = 2.0f;

    // --- 체력바 위치 및 등장 -----------------------------
    UPROPERTY(EditAnywhere, Category="Health|Placement")
    ETerTargetInfoFinalHealthPlacement FinalHealthPlacement = ETerTargetInfoFinalHealthPlacement::AboveTarget;

    UPROPERTY(EditAnywhere, Category="Animation|Health", meta=(ClampMin="0.0", Units="s"))
    float HealthBlinkDuration = 0.2f;

    // --- 텍스트 복호화 -----------------------------
    UPROPERTY(EditAnywhere, Category="Animation|Text Reveal|Target", meta=(ClampMin="0.0", Units="s", DisplayName="Lock On Duration"))
    float TargetLockOnTextRevealDuration = 0.6f;

    UPROPERTY(EditAnywhere, Category="Animation|Text Reveal|Target", meta=(ClampMin="0.0", Units="s", DisplayName="Target Change Duration"))
    float TargetTargetChangeTextRevealDuration = 0.6f;

    UPROPERTY(EditAnywhere, Category="Animation|Text Reveal|Armor", meta=(ClampMin="0.0", Units="s", DisplayName="Lock On Duration"))
    float ArmorLockOnTextRevealDuration = 0.6f;

    UPROPERTY(EditAnywhere, Category="Animation|Text Reveal|Armor", meta=(ClampMin="0.0", Units="s", DisplayName="Target Change Duration"))
    float ArmorTargetChangeTextRevealDuration = 0.6f;

    UPROPERTY(EditAnywhere, Category="Animation|Text Reveal|Scan Info", meta=(ClampMin="0.0", Units="s", DisplayName="Lock On Duration"))
    float ScanInfoLockOnTextRevealDuration = 0.6f;

    UPROPERTY(EditAnywhere, Category="Animation|Text Reveal|Scan Info", meta=(ClampMin="0.0", Units="s", DisplayName="Target Change Duration"))
    float ScanInfoTargetChangeTextRevealDuration = 0.6f;

    // --- 이전 DA 직렬화 -----------------------------
    UPROPERTY()
    float CornerLengthRatio = 0.2f;

    float GetEntranceEndTime() const
    {
        return FMath::Max(CornerDuration, DotDelay + DotBlinkDuration + DotMoveDuration + DotExitBlinkDuration + DotFadeOutDuration);
    }
};

UCLASS(BlueprintType)
class TERGAME_API UTerTargetInfoProfile : public UPrimaryDataAsset
{
	GENERATED_BODY()

public:
	virtual void PostLoad() override;
	void CollectAssetPaths(TArray<FSoftObjectPath>& OutPaths) const;

	/** 비우면 ViewModel이 추적 중인 메시를 사용한다. */
	UPROPERTY(EditAnywhere, Category="Anchors")
	FName MeshComponentName;

	UPROPERTY(EditAnywhere, Category="Anchors")
	TArray<FName> AreaBonesOrSockets;

	/** 화면에 투영한 영역의 최소 크기(픽셀). */
	UPROPERTY(EditAnywhere, Category="Anchors")
	FVector2D MinimumAreaSize = FVector2D(48.0, 48.0);

	UPROPERTY(EditAnywhere, Category="Anchors")
	FName HealthBoneOrSocket;

	UPROPERTY(EditAnywhere, Category="Health|Placement")
	ETerTargetInfoHealthMode HealthMode = ETerTargetInfoHealthMode::Inherit;

	/** 끄면 아머 마커를 몬스터 몸체 영역에서 자르지 않고 각 장갑 위치에 표시한다. */
	UPROPERTY(EditAnywhere, Category="Armor|Panel Layout")
	bool bConstrainArmorMarkersToBody = true;

    // 기존 프로필의 직렬화 데이터를 유지한다. 새 연출은 ScanSequence에서 편집한다.
    UPROPERTY()
    FTerTargetInfoEffectProfile CornerScan;

    UPROPERTY()
    FTerTargetInfoEffectProfile Dots;

    UPROPERTY(EditAnywhere, Category="Scan Sequence", meta=(ShowOnlyInnerProperties))
    FTerTargetInfoScanSequence ScanSequence;

private:
    // 기존 DA의 쉴드 표시 설정을 로드할 때 이관한다.
    UPROPERTY()
    ETerTargetInfoShieldMode ShieldMode = ETerTargetInfoShieldMode::Inherit;
};

UCLASS(Config=Game, DefaultConfig, meta=(DisplayName="Ter Target Info"))
class TERGAME_API UTerTargetInfoProfileSettings : public UDeveloperSettings
{
	GENERATED_BODY()

public:
	UPROPERTY(Config, EditAnywhere, Category="Target Info")
	TSoftObjectPtr<UTerTargetInfoProfile> DefaultProfile;

	virtual FName GetCategoryName() const override { return TEXT("Game"); }
};
