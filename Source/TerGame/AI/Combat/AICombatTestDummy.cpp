#include "AI/Combat/AICombatTestDummy.h"

#include "AI/Combat/AIAttackTraceComponent.h"
#include "Boss/BossAIController.h"
#include "AbilitySystemInterface.h"
#include "AbilitySystemComponent.h"
#include "Abilities/GameplayAbility.h"
#include "Components/BoxComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/TextRenderComponent.h"
#include "DrawDebugHelpers.h"
#include "Engine/Engine.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/Pawn.h"
#include "TimerManager.h"
#include "UObject/ConstructorHelpers.h"
#include "Boss/Ability/GE/BossDamageEffect.h"
#include "Combat/GAS/TerGameplayEffectContext.h"
#include "Combat/GAS/TerGE_Damage.h"
#include "Combat/TerCombatGameplayTags.h"
#include "Physics/TerPhysics.h"

AAICombatTestDummy::AAICombatTestDummy()
{
	PrimaryActorTick.bCanEverTick = false;
	AbilitySystem = CreateDefaultSubobject<UAbilitySystemComponent>(TEXT("AbilitySystem"));
	HitBox = CreateDefaultSubobject<UBoxComponent>(TEXT("HitBox"));
	SetRootComponent(HitBox);
	HitBox->SetBoxExtent(FVector(50.0f));
	HitBox->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	HitBox->SetCollisionObjectType(TerObjectType::Player);
	HitBox->SetCollisionResponseToAllChannels(ECR_Ignore);
	HitBox->SetCollisionResponseToChannel(TerObjectType::Attack, ECR_Overlap);
	HitBox->SetGenerateOverlapEvents(false);
	HitBox->SetCanEverAffectNavigation(false);
	Cube = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Cube"));
	Cube->SetupAttachment(HitBox);
	Cube->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Cube->SetCanEverAffectNavigation(false);
	static ConstructorHelpers::FObjectFinder<UStaticMesh> CubeAsset(TEXT("/Engine/BasicShapes/Cube.Cube"));
	if (CubeAsset.Succeeded()) { Cube->SetStaticMesh(CubeAsset.Object); }
	StatusText = CreateDefaultSubobject<UTextRenderComponent>(TEXT("StatusText"));
	StatusText->SetupAttachment(HitBox);
	StatusText->SetRelativeLocation(FVector(0, 0, 80));
	StatusText->SetHorizontalAlignment(EHTA_Center);
	StatusText->SetWorldSize(18.0f);
}

void AAICombatTestDummy::OnConstruction(const FTransform& Transform)
{
	Super::OnConstruction(Transform);
	ResetTest();
}

void AAICombatTestDummy::BeginPlay()
{
	Super::BeginPlay();
	AbilitySystem->InitAbilityActorInfo(this, this);
	AbilitySystem->OnGameplayEffectAppliedDelegateToSelf.AddUObject(this, &ThisClass::ReceiveDamageEffect);
	ResetTest();
	if (!TraceSource)
	{
		AActor* Candidate = nullptr;
		for (TActorIterator<AActor> It(GetWorld()); It; ++It)
		{
			if (!It->FindComponentByClass<UAIAttackTraceComponent>()) { continue; }
			if (Candidate)
			{
				UE_LOG(LogTemp, Warning, TEXT("[AICombatTest] %s: multiple AI trace owners; assign TraceSource."), *GetName());
				return;
			}
			Candidate = *It;
		}
		TraceSource = Candidate;
	}
	if (!SetTraceSource(TraceSource))
	{
		UE_LOG(LogTemp, Warning, TEXT("[AICombatTest] %s: no AI trace source assigned."), *GetName());
	}
}

bool AAICombatTestDummy::SetTraceSource(AActor* InSource)
{
	if (UAIAttackTraceComponent* Trace = BoundTrace.Get())
	{
		Trace->OnTraceHit.RemoveDynamic(this, &ThisClass::ReceiveTraceHit);
	}
	BoundTrace = nullptr;
	TraceSource = InSource;
	UAIAttackTraceComponent* Trace = IsValid(InSource) ? InSource->FindComponentByClass<UAIAttackTraceComponent>() : nullptr;
	if (!Trace || !GetWorld() || !GetWorld()->IsGameWorld()) { return false; }
	BoundTrace = Trace;
	Trace->OnTraceHit.AddUniqueDynamic(this, &ThisClass::ReceiveTraceHit);
	return true;
}

void AAICombatTestDummy::ResetTest()
{
	Health = FMath::Max(1.0f, MaxHealth);
	if (AbilitySystem && AbilitySystem->GetAvatarActor())
	{
		AbilitySystem->SetLooseGameplayTagCount(TerCombatGameplayTags::State_PerfectGuard, bPerfectGuardTestMode ? 1 : 0);
	}
	DamageHitCount = 0;
	PerfectGuardCount = 0;
	LastHitId = NAME_None;
	if (GetWorld()) { GetWorld()->GetTimerManager().ClearTimer(FeedbackTimer); }
	UpdateStatusText();
}

void AAICombatTestDummy::UpdateStatusText()
{
	StatusText->SetText(FText::FromString(FString::Printf(TEXT("HP %.0f / %.0f\nHits %d | Perfect Guards %d\nPerfect Guard test: %s"),
		Health, MaxHealth, DamageHitCount, PerfectGuardCount, bPerfectGuardTestMode ? TEXT("ON") : TEXT("OFF"))));
	StatusText->SetTextRenderColor(FColor::White);
}

bool AAICombatTestDummy::ReceiveCombatHit(const FTerCombatHitRequest& Request)
{
	const FGameplayEffectSpecHandle* ContextSpec = Request.DamageSpec.IsValid()
		? &Request.DamageSpec
		: Request.PoiseDamageSpec.IsValid()
			? &Request.PoiseDamageSpec
			: Request.ArmorDamageSpec.IsValid()
				? &Request.ArmorDamageSpec
				: nullptr;
	if (!ContextSpec)
	{
		return false;
	}

	const FTerGameplayEffectContext* EffectContext = FTerGameplayEffectContext::Extract(
		ContextSpec->Data->GetContext());
	const FTerCombatHitData* CombatHitData = EffectContext
		? EffectContext->GetCombatHitData()
		: nullptr;
	if (!CombatHitData)
	{
		return false;
	}
	if (CombatHitData->CanBeGuarded()
		&& AbilitySystem->HasMatchingGameplayTag(TerCombatGameplayTags::State_PerfectGuard))
	{
		return true;
	}

	if (Request.DamageSpec.IsValid() && Request.DamageSpec.Data->Def
		&& Request.DamageSpec.Data->Def->IsA<UTerGE_Damage>())
	{
		const float Damage = Request.DamageSpec.Data->GetSetByCallerMagnitude(
			TerCombatGameplayTags::Data_Damage_Fixed, false, 0.0f);
		if (FMath::IsFinite(Damage) && Damage > 0.0f)
		{
			Health = FMath::Max(0.0f, Health - Damage);
			UpdateStatusText();
		}
	}
	return true;
}

void AAICombatTestDummy::ReceiveDamageEffect(UAbilitySystemComponent* Source, const FGameplayEffectSpec& Spec,
	FActiveGameplayEffectHandle Handle)
{
	const UBossDamageEffect* Effect = Cast<UBossDamageEffect>(Spec.Def);
	if (!Effect || !Effect->DamageSetByCallerTag.IsValid()) { return; }
	const float Damage = Spec.GetSetByCallerMagnitude(Effect->DamageSetByCallerTag, false, 0.0f);
	// Debug health only. Production health attributes and modifiers belong to the player.
	if (FMath::IsFinite(Damage) && Damage > 0.0f)
	{
		Health = FMath::Max(0.0f, Health - Damage);
		UpdateStatusText();
	}
}

void AAICombatTestDummy::StartBossTest()
{
	APawn* Pawn = Cast<APawn>(TraceSource);
	ABossAIController* Controller = Pawn ? Cast<ABossAIController>(Pawn->GetController()) : nullptr;
	if (!GetWorld() || !GetWorld()->IsGameWorld() || !Controller)
	{
		UE_LOG(LogTemp, Warning, TEXT("[AICombatTest] StartBossTest requires PIE and a possessed boss TraceSource."));
		return;
	}
	Controller->StartCombat(this);
}

void AAICombatTestDummy::ReceiveTraceHit(const FHitResult& Hit, FName HitId, bool bCanBeGuarded)
{
	if (Hit.GetActor() != this) { return; }
	const float PreviousHealth = Health;
	FString Pattern = TEXT("DirectTrace");
	if (IAbilitySystemInterface* AbilityOwner = Cast<IAbilitySystemInterface>(TraceSource))
	{
		if (UAbilitySystemComponent* ASC = AbilityOwner->GetAbilitySystemComponent())
		{
			if (UGameplayAbility* Ability = ASC->GetAnimatingAbility()) { Pattern = Ability->GetClass()->GetName(); }
		}
	}
	// The ability applies its GE later in this broadcast. Read the result next tick.
	GetWorld()->GetTimerManager().SetTimerForNextTick(FTimerDelegate::CreateWeakLambda(this,
		[this, HitId, bCanBeGuarded, PreviousHealth, Pattern]() { ReportTraceHit(HitId, bCanBeGuarded, PreviousHealth, Pattern); }));
}

void AAICombatTestDummy::ReportTraceHit(FName HitId, bool bCanBeGuarded, float PreviousHealth, FString Pattern)
{
	LastHitId = HitId;
	const bool bPerfectGuarded = bCanBeGuarded && AbilitySystem->HasMatchingGameplayTag(TerCombatGameplayTags::State_PerfectGuard);
	if (bPerfectGuarded) { ++PerfectGuardCount; }
	else if (PreviousHealth > Health) { ++DamageHitCount; }
	const FColor Color = bPerfectGuarded ? FColor::Green : FColor::Red;
	const FString Message = FString::Printf(TEXT("[AICombatTest] %s | %s | HitId=%s | t=%.3f | CanGuard=%d | %s | Damage=%.0f | HP=%.0f/%.0f | Hits=%d PerfectGuards=%d"),
		*GetName(), *Pattern, *HitId.ToString(), GetWorld()->GetTimeSeconds(), bCanBeGuarded,
		bPerfectGuarded ? TEXT("PERFECT GUARD") : TEXT("HIT"), PreviousHealth - Health, Health, MaxHealth, DamageHitCount, PerfectGuardCount);
	UE_LOG(LogTemp, Log, TEXT("%s"), *Message);
	if (GEngine) { GEngine->AddOnScreenDebugMessage(uint64(GetUniqueID()), 4.0f, Color, Message); }
	UpdateStatusText();
	StatusText->SetTextRenderColor(Color);
#if ENABLE_DRAW_DEBUG
	DrawDebugBox(GetWorld(), HitBox->GetComponentLocation(), HitBox->GetScaledBoxExtent(), HitBox->GetComponentQuat(),
		Color, false, 0.35f, 0, 3.0f);
#endif
	GetWorld()->GetTimerManager().SetTimer(FeedbackTimer, this, &ThisClass::UpdateStatusText, 0.35f, false);
}

void AAICombatTestDummy::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	SetTraceSource(nullptr);
	AbilitySystem->OnGameplayEffectAppliedDelegateToSelf.RemoveAll(this);
	GetWorld()->GetTimerManager().ClearTimer(FeedbackTimer);
	Super::EndPlay(EndPlayReason);
}
