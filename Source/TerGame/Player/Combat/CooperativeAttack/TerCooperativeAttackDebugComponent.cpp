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
