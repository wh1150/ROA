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

AAICombatTestDummy::AAICombatTestDummy()
{
	PrimaryActorTick.bCanEverTick = false;
	HitBox = CreateDefaultSubobject<UBoxComponent>(TEXT("HitBox"));
	SetRootComponent(HitBox);
	HitBox->SetBoxExtent(FVector(50.0f));
	HitBox->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	HitBox->SetCollisionResponseToAllChannels(ECR_Ignore);
	HitBox->SetCollisionResponseToChannel(ECC_GameTraceChannel4, ECR_Overlap);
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
	DamageHitCount = 0;
	ParryCount = 0;
	LastHitId = NAME_None;
	if (GetWorld()) { GetWorld()->GetTimerManager().ClearTimer(FeedbackTimer); }
	UpdateStatusText();
}

void AAICombatTestDummy::UpdateStatusText()
{
	StatusText->SetText(FText::FromString(FString::Printf(TEXT("HP %.0f / %.0f\nHits %d | Parries %d\nParry test: %s"),
		Health, MaxHealth, DamageHitCount, ParryCount, bParryTestMode ? TEXT("ON") : TEXT("OFF"))));
	StatusText->SetTextRenderColor(FColor::White);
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

void AAICombatTestDummy::ReceiveTraceHit(const FHitResult& Hit, FName HitId, bool bCanBeParried)
{
	if (Hit.GetActor() != this) { return; }
	LastHitId = HitId;
	const bool bParried = bParryTestMode && bCanBeParried;
	const float PreviousHealth = Health;
	if (bParried) { ++ParryCount; }
	else
	{
		++DamageHitCount;
		Health = FMath::Max(0.0f, Health - FMath::Max(0.0f, DamagePerHit));
	}
	FString Pattern = TEXT("DirectTrace");
	if (IAbilitySystemInterface* AbilityOwner = Cast<IAbilitySystemInterface>(TraceSource))
	{
		if (UAbilitySystemComponent* ASC = AbilityOwner->GetAbilitySystemComponent())
		{
			if (UGameplayAbility* Ability = ASC->GetAnimatingAbility()) { Pattern = Ability->GetClass()->GetName(); }
		}
	}
	const FColor Color = bParried ? FColor::Green : FColor::Red;
	const FString Message = FString::Printf(TEXT("[AICombatTest] %s | %s | HitId=%s | t=%.3f | CanParry=%d | %s | Damage=%.0f | HP=%.0f/%.0f | Hits=%d Parries=%d"),
		*GetName(), *Pattern, *HitId.ToString(), GetWorld()->GetTimeSeconds(), bCanBeParried,
		bParried ? TEXT("PARRY") : TEXT("HIT"), PreviousHealth - Health, Health, MaxHealth, DamageHitCount, ParryCount);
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
	GetWorld()->GetTimerManager().ClearTimer(FeedbackTimer);
	Super::EndPlay(EndPlayReason);
}
