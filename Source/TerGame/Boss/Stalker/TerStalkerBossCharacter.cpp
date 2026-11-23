#include "Boss/Stalker/TerStalkerBossCharacter.h"

#include "Boss/Animation/TerGaitStateComponent.h"
#include "Boss/TerBossGunComponent.h"
#include "Boss/TerBossGameplayTags.h"
#include "AbilitySystemComponent.h"
#include "GameFramework/CharacterMovementComponent.h"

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
	// 머리/집게팔(2026-11-16 추가 메시). 이 뼈들은 로컬 -Y로 뻗는다. 크기는 메시 정점 범위에서 쟀다.
	// 오른쪽 뼈는 로컬 X가 왼쪽과 반대라 X 오프셋만 부호가 바뀐다.
	AddHurtbox(TEXT("Hurtbox_Head"), EAIHitRegion::Head, TEXT("head"), FVector(50, 43, 36), FVector(0, -32, 16));
	for (const TCHAR* Suffix : { TEXT("l"), TEXT("r") })
	{
		const bool bLeft = Suffix[0] == TEXT('l');
		const EAIHitRegion Region = bLeft ? EAIHitRegion::LeftArm : EAIHitRegion::RightArm;
		const float Side = bLeft ? 1.0f : -1.0f;
		AddHurtbox(*FString::Printf(TEXT("Hurtbox_ClawArm_%s"), Suffix), Region, *FString::Printf(TEXT("claw_upper_%s"), Suffix),
			FVector(26, 73, 30), FVector(Side * -2, -73, 3));
		AddHurtbox(*FString::Printf(TEXT("Hurtbox_ClawOuter_%s"), Suffix), Region, *FString::Printf(TEXT("claw_outer_%s"), Suffix),
			FVector(28, 90, 16), FVector(Side * -2, -80, 3));
		AddHurtbox(*FString::Printf(TEXT("Hurtbox_ClawInner_%s"), Suffix), Region, *FString::Printf(TEXT("claw_inner_%s"), Suffix),
			FVector(25, 82, 11), FVector(Side * -1, -77, -4));
	}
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
	UCharacterMovementComponent* Movement = GetCharacterMovement();
	if (!Movement) { return; }
	if (Count > 0 && !bStaggerRotationLocked)
	{
		bSavedOrientRotationToMovement = Movement->bOrientRotationToMovement;
		bSavedUseControllerDesiredRotation = Movement->bUseControllerDesiredRotation;
		Movement->bOrientRotationToMovement = false;
		Movement->bUseControllerDesiredRotation = false;
		bStaggerRotationLocked = true;
	}
	else if (Count == 0 && bStaggerRotationLocked)
	{
		Movement->bOrientRotationToMovement = bSavedOrientRotationToMovement;
		Movement->bUseControllerDesiredRotation = bSavedUseControllerDesiredRotation;
		bStaggerRotationLocked = false;
	}
}
