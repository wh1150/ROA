#include "Boss/Stalker/TerStalkerBossCharacter.h"

#include "Boss/Animation/TerGaitStateComponent.h"
#include "Boss/TerBossGunComponent.h"
#include "Boss/Stalker/TerStalkerLegBreakComponent.h"
#include "Boss/TerBossGameplayTags.h"
#include "Combat/Component/TerDamageReceiverComponent.h"
#include "Combat/GAS/TerGameplayEffectContext.h"
#include "Combat/TerCombatGameplayTags.h"
#include "Sound/TerSoundSubsystem.h"
#include "Sound/TerSoundTags.h"
#include "Suget/Scan/TerScannableComponent.h"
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
	ScannableComponent->SetScannableInfo(NSLOCTEXT("TerBoss", "StalkerScanName", "Stalker"), FText::GetEmpty());
	CombatMusicTag = TerSoundTags::Music_Boss_Stalker;

	GaitState = CreateDefaultSubobject<UTerGaitStateComponent>(TEXT("GaitState"));
	Gun = CreateDefaultSubobject<UBossGunComponent>(TEXT("Gun"));
	LegBreak = CreateDefaultSubobject<UStalkerLegBreakComponent>(TEXT("LegBreak"));
	// 경직 회전 잠금 동안만 켠다(OnStaggeredTagChanged).
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bStartWithTickEnabled = false;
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
		ASC->RegisterGameplayTagEvent(BossGameplayTags::State_Anchored, EGameplayTagEventType::NewOrRemoved)
			.AddUObject(this, &ThisClass::OnStaggeredTagChanged);
	}
	// 잠금 Tick이 같은 프레임의 이동 회전보다 먼저 돌게 한다.
	GetCharacterMovement()->PrimaryComponentTick.AddPrerequisite(this, PrimaryActorTick);
	GaitState->OnLegPlanted.AddDynamic(this, &ThisClass::HandleLegPlanted);
	HitSoundDelegateHandle = DamageReceiverComponent->OnCombatResolved.AddUObject(this, &ThisClass::HandleHitSound);
}

void AStalkerBossCharacter::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	DamageReceiverComponent->OnCombatResolved.Remove(HitSoundDelegateHandle);
	HitSoundDelegateHandle.Reset();

	Super::EndPlay(EndPlayReason);
}

void AStalkerBossCharacter::HandleHitSound(
	const FTerGameplayEffectContext& EffectContext,
	const FTerCombatHitData& HitData,
	const FTerDamageResolution& Resolution)
{
	if (Resolution.bArmorOnly
		|| Resolution.DefenseResult == ETerDamageDefenseResult::Dodged
		|| HitData.GetAttackSource() != TerCombatGameplayTags::AttackSource_Player)
	{
		return;
	}

	if (UTerSoundSubsystem* Sound = UTerSoundSubsystem::Get(this))
	{
		const FHitResult* Hit = EffectContext.GetHitResult();
		const FVector Location = Hit ? FVector(Hit->ImpactPoint) : GetActorLocation();
		Sound->PlayAtLocation(BossGameplayTags::Sound_Stalker_Hit, Location, this);
	}
}

void AStalkerBossCharacter::HandleLegPlanted(const int32 LegIndex)
{
	FTerGaitLegState Leg;
	if (IsDead() || !GaitState->GetLegState(LegIndex, Leg)) { return; }
	if (UTerSoundSubsystem* Sound = UTerSoundSubsystem::Get(this))
	{
		Sound->SpawnAttached(BossGameplayTags::Sound_Stalker_Footstep, GetMesh(), Leg.FootBone);
	}
}

void AStalkerBossCharacter::OnStaggeredTagChanged(const FGameplayTag Tag, int32 Count)
{
	UCharacterMovementComponent* Movement = GetCharacterMovement();
	const UAbilitySystemComponent* ASC = GetAbilitySystemComponent();
	if (!Movement || !ASC) { return; }
	// 경직 또는 Anchored(다리·집게가 땅에 박힌 구간, 발악의 버둥 포함) 중 하나라도 있으면 잠근다(user 2026-12-03:
	// 박힌 채로 플레이어를 따라 돌았다).
	Count = ASC->HasMatchingGameplayTag(BossGameplayTags::State_Staggered) || ASC->HasMatchingGameplayTag(BossGameplayTags::State_Anchored) ? 1 : 0;
	if (Count > 0 && !bStaggerRotationLocked)
	{
		bSavedOrientRotationToMovement = Movement->bOrientRotationToMovement;
		bSavedUseControllerDesiredRotation = Movement->bUseControllerDesiredRotation;
		Movement->bOrientRotationToMovement = false;
		Movement->bUseControllerDesiredRotation = false;
		bStaggerRotationLocked = true;
		SetActorTickEnabled(true);
	}
	else if (Count == 0 && bStaggerRotationLocked)
	{
		Movement->bOrientRotationToMovement = bSavedOrientRotationToMovement;
		Movement->bUseControllerDesiredRotation = bSavedUseControllerDesiredRotation;
		bStaggerRotationLocked = false;
		SetActorTickEnabled(false);
	}
}

void AStalkerBossCharacter::Tick(const float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	UCharacterMovementComponent* Movement = GetCharacterMovement();
	if (!bStaggerRotationLocked || !Movement) { return; }
	if (Movement->bOrientRotationToMovement)
	{
		bSavedOrientRotationToMovement = true;
		Movement->bOrientRotationToMovement = false;
	}
	if (Movement->bUseControllerDesiredRotation)
	{
		bSavedUseControllerDesiredRotation = true;
		Movement->bUseControllerDesiredRotation = false;
	}
}
