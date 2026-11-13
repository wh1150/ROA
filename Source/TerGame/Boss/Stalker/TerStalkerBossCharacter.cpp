#include "Boss/Stalker/TerStalkerBossCharacter.h"

#include "Boss/Animation/TerGaitStateComponent.h"
#include "Boss/TerBossGunComponent.h"
#include "Boss/TerBossGameplayTags.h"
#include "AbilitySystemComponent.h"
#include "TimerManager.h"

namespace StalkerBossCharacterPrivate
{
	// 다리 뼈는 왼쪽(_l*)이 +X, 오른쪽(_r*)이 -X 방향으로 뻗는다.
	constexpr float ThighLength = 272.0f;
	constexpr float CalfLength = 285.0f;
	const TCHAR* const LegSuffixes[] = { TEXT("l"), TEXT("l_001"), TEXT("l_002"), TEXT("r"), TEXT("r_001"), TEXT("r_002") };
}

AStalkerBossCharacter::AStalkerBossCharacter(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	using namespace StalkerBossCharacterPrivate;
	GaitState = CreateDefaultSubobject<UTerGaitStateComponent>(TEXT("GaitState"));
	Gun = CreateDefaultSubobject<UBossGunComponent>(TEXT("Gun"));
	// pelvis/turrete는 로컬 Y가 위, 로컬 Z가 뒤쪽이다.
	AddHurtbox(TEXT("Hurtbox_Body"), EAIHitRegion::Body, TEXT("pelvis"), FVector(110, 60, 140), FVector(0, 20, 0));
	AddHurtbox(TEXT("Hurtbox_Turret"), EAIHitRegion::Head, TEXT("turrete"), FVector(60, 50, 110), FVector(0, 40, 0));
	for (const TCHAR* Suffix : LegSuffixes)
	{
		const bool bLeft = Suffix[0] == TEXT('l');
		const EAIHitRegion Region = bLeft ? EAIHitRegion::LeftLeg : EAIHitRegion::RightLeg;
		const float Side = bLeft ? 1.0f : -1.0f;
		AddHurtbox(*FString::Printf(TEXT("Hurtbox_Thigh_%s"), Suffix), Region, *FString::Printf(TEXT("thigh_%s"), Suffix),
			FVector(ThighLength * 0.5f, 22, 22), FVector(Side * ThighLength * 0.5f, 0, 0));
		AddHurtbox(*FString::Printf(TEXT("Hurtbox_Calf_%s"), Suffix), Region, *FString::Printf(TEXT("calf_%s"), Suffix),
			FVector(CalfLength * 0.5f, 18, 18), FVector(Side * CalfLength * 0.5f, 0, 0));
	}
}

void AStalkerBossCharacter::BeginPlay()
{
	Super::BeginPlay();
	if (UAbilitySystemComponent* ASC = GetAbilitySystemComponent())
	{
		ASC->RegisterGameplayTagEvent(BossGameplayTags::State_Staggered, EGameplayTagEventType::NewOrRemoved)
			.AddUObject(this, &ThisClass::OnStaggeredTagChanged);
	}
}

void AStalkerBossCharacter::OnStaggeredTagChanged(const FGameplayTag Tag, int32 Count)
{
	GetWorldTimerManager().ClearTimer(FallbackStaggerTimer);
	// 경직 Ability(몽타주)가 있으면 그쪽이 경직을 끝낸다. 없으면 경직이 끝나지 않으므로 시간으로 끝낸다.
	if (Count > 0 && !StaggerAbilityClass && HasAuthority())
	{
		GetWorldTimerManager().SetTimer(FallbackStaggerTimer, this, &ThisClass::FinishStagger, FallbackStaggerDuration, false);
	}
}
