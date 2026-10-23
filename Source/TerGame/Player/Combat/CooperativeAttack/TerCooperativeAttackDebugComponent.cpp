#include "TerCooperativeAttackDebugComponent.h"

#include "TerCooperativeAttackActor.h"

#if !UE_BUILD_SHIPPING
#include "DrawDebugHelpers.h"
#include "TerCooperativeAttackPattern.h"
#endif

#if WITH_EDITOR
#include "UObject/UnrealType.h"
#endif

UTerCooperativeAttackDebugComponent::UTerCooperativeAttackDebugComponent()
{
	PrimaryComponentTick.bCanEverTick = !UE_BUILD_SHIPPING;
	PrimaryComponentTick.bStartWithTickEnabled = false;
}

void UTerCooperativeAttackDebugComponent::BeginPlay()
{
	Super::BeginPlay();
	if (AActor* Owner = GetOwner())
	{
		AddTickPrerequisiteActor(Owner);
	}
	SetDebugEnabled(bShowDebug);
}

void UTerCooperativeAttackDebugComponent::SetDebugEnabled(bool bEnabled)
{
	bShowDebug = bEnabled;
#if !UE_BUILD_SHIPPING
	SetComponentTickEnabled(bShowDebug && HasBegunPlay());
#endif
}

void UTerCooperativeAttackDebugComponent::RecordHit(const AActor* Target, const FVector& Center,
	ETerCooperativeAttackDebugHit Result)
{
#if !UE_BUILD_SHIPPING
	UWorld* World = GetWorld();
	if (!World || !IsValid(Target))
	{
		return;
	}
	if (Result != ETerCooperativeAttackDebugHit::Ignored)
	{
		++AttackHitCount;
		++TotalHitCount;
	}
	FHitRecord& Record = RecentHits.Insert_GetRef(FHitRecord(), 0);
	Record.TargetName = Target->GetName();
	Record.Time = World->GetTimeSeconds();
	Record.Result = Result;
	RecentHits.SetNum(FMath::Min(RecentHits.Num(), 3));
	if (!bShowDebug)
	{
		return;
	}
	const FColor Color = Result == ETerCooperativeAttackDebugHit::Applied ? FColor::Green
		: Result == ETerCooperativeAttackDebugHit::Rejected ? FColor::Red : FColor(160, 160, 160);
	const TCHAR* Label = Result == ETerCooperativeAttackDebugHit::Applied ? TEXT("Coop Hit")
		: Result == ETerCooperativeAttackDebugHit::Rejected ? TEXT("Coop Hit (rejected)") : TEXT("Coop Hit (ignored, not attacking)");
	const ATerCooperativeAttackActor* Attack = Cast<ATerCooperativeAttackActor>(GetOwner());
	DrawDebugSphere(World, Center, 40.0f, 12, Color, false, HitDisplayDuration, 0, 1.5f);
	DrawDebugString(World, Target->GetActorLocation() + FVector(0.0, 0.0, 120.0),
		FString::Printf(TEXT("%s\n%s"), Label, *GetNameSafe(Attack ? Attack->GetActivePattern() : nullptr)),
		nullptr, Color, HitDisplayDuration, true);
#endif
}

void UTerCooperativeAttackDebugComponent::TickComponent(float DeltaTime, ELevelTick TickType,
	FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
#if !UE_BUILD_SHIPPING
	const ATerCooperativeAttackActor* Attack = Cast<ATerCooperativeAttackActor>(GetOwner());
	AActor* Player = Attack ? Attack->GetOwner() : nullptr;
	if (!bShowDebug || !IsValid(Player))
	{
		return;
	}
	const FString StateName = StaticEnum<ETerCooperativeAttackState>()->GetNameStringByValue(static_cast<int64>(Attack->State));
	const UTerCooperativeAttackPattern* Pattern = Attack->GetActivePattern();
	const FString LengthName = Pattern
		? StaticEnum<ETerCooperativeAttackLength>()->GetNameStringByValue(static_cast<int64>(Pattern->GetLengthCategory()))
		: TEXT("None");
	FString Text = FString::Printf(
		TEXT("Cooperative Attack | %s\nPattern: %s [%s]\nAnimation: %.2f s @ %.2fx\nCooldown: %.2f / %.2f s%s\nReady hold: %.2f s"),
		*StateName, *GetNameSafe(Pattern), *LengthName, Attack->ActiveAttackDuration, Attack->ActivePlayRate,
		Attack->GetCooldownRemaining(), Attack->Cooldown,
		Attack->bTestIgnoreCooldown ? TEXT(" (ignored)") : TEXT(""), Attack->GetPreparationHoldRemaining());
	if (Attack->IsReturningFromAttack())
	{
		Text += TEXT("\nBlending back to preparation");
	}
	// The per-attack count restarts whenever a new attack animation starts playing.
	const bool bPlayingAttack = Attack->State == ETerCooperativeAttackState::Attacking && !Attack->IsReturningFromAttack();
	if (bPlayingAttack && !bWasPlayingAttack)
	{
		AttackHitCount = 0;
	}
	bWasPlayingAttack = bPlayingAttack;
	Text += FString::Printf(TEXT("\nHits: %d this attack / %d total"), AttackHitCount, TotalHitCount);
	const double Now = GetWorld()->GetTimeSeconds();
	for (const FHitRecord& Record : RecentHits)
	{
		const TCHAR* ResultName = Record.Result == ETerCooperativeAttackDebugHit::Applied ? TEXT("applied")
			: Record.Result == ETerCooperativeAttackDebugHit::Rejected ? TEXT("rejected") : TEXT("ignored");
		Text += FString::Printf(TEXT("\n  %s (%s) %.1f s ago"), *Record.TargetName, ResultName, Now - Record.Time);
	}
	DrawDebugString(GetWorld(), TextOffset, Text, Player, FColor::Cyan, 0.0f, true);
#endif
}

#if WITH_EDITOR
void UTerCooperativeAttackDebugComponent::PostEditChangeProperty(FPropertyChangedEvent& PropertyChangedEvent)
{
	if (PropertyChangedEvent.GetPropertyName() == GET_MEMBER_NAME_CHECKED(UTerCooperativeAttackDebugComponent, bShowDebug)
		&& HasBegunPlay())
	{
		SetDebugEnabled(bShowDebug);
		return;
	}
	Super::PostEditChangeProperty(PropertyChangedEvent);
}
#endif
