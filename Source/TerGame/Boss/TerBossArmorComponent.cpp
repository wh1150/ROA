#include "Boss/TerBossArmorComponent.h"

#include "AI/Combat/TerAIHurtboxComponent.h"
#include "GameFramework/Actor.h"
#include "TerLogChannels.h"

#if WITH_EDITOR
#include "Engine/BlueprintGeneratedClass.h"
#include "Engine/SCS_Node.h"
#include "Engine/SimpleConstructionScript.h"
#endif

#if !UE_BUILD_SHIPPING
// D23 TEMP: Debug-only includes for the temporary armor entry display.
#include "DrawDebugHelpers.h"
#include "HAL/IConsoleManager.h"
#endif

namespace TerBossArmorComponentPrivate
{
	int32 GetDefinedArmor(const FBossArmorEntryDefinition& Definition, const EBossArmorType ArmorType)
	{
		switch (ArmorType)
		{
		case EBossArmorType::Weak:
			return FMath::Max(0, Definition.WeakArmor);
		case EBossArmorType::Strong:
			return FMath::Max(0, Definition.StrongArmor);
		case EBossArmorType::Special:
			return FMath::Max(0, Definition.SpecialArmor);
		default:
			return 0;
		}
	}

#if !UE_BUILD_SHIPPING
	// D23 TEMP: Console switch for the temporary armor entry display.
	TAutoConsoleVariable<int32> CVarArmorDebugText(
		TEXT("ter.Combat.Armor.DebugText"),
		1,
		TEXT("Draw temporary boss armor entry state text. 0: disabled, 1: enabled."));
#endif
}

UBossArmorComponent::UBossArmorComponent()
{
#if !UE_BUILD_SHIPPING
	// D23 TEMP: Tick exists only for the temporary armor entry display.
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.TickInterval = 0.1f;
#else
	PrimaryComponentTick.bCanEverTick = false;
#endif
}

void UBossArmorComponent::BeginPlay()
{
	Super::BeginPlay();
	InitializeArmorEntries();
}

void UBossArmorComponent::InitializeArmorEntries()
{
	RuntimeStates.SetNum(ArmorEntries.Num());
	for (int32 EntryIndex = 0; EntryIndex < ArmorEntries.Num(); ++EntryIndex)
	{
		InitializeEntryAtIndex(EntryIndex, false);
	}
	RebuildHurtBoxLookup();

	for (int32 EntryIndex = 0; EntryIndex < ArmorEntries.Num(); ++EntryIndex)
	{
		for (int32 ArmorIndex = 0; ArmorIndex < ArmorTypeCount; ++ArmorIndex)
		{
			OnArmorEntryChanged.Broadcast(
				ArmorEntries[EntryIndex].EntryId,
				static_cast<EBossArmorType>(ArmorIndex),
				RuntimeStates[EntryIndex].CurrentArmor[ArmorIndex]);
		}
	}
}

void UBossArmorComponent::InitializeEntryAtIndex(const int32 EntryIndex, const bool bBroadcast)
{
	if (!ArmorEntries.IsValidIndex(EntryIndex) || !RuntimeStates.IsValidIndex(EntryIndex))
	{
		return;
	}

	const FBossArmorEntryDefinition& Definition = ArmorEntries[EntryIndex];
	FArmorEntryRuntimeState& State = RuntimeStates[EntryIndex];
	State.HurtBoxes.Reset();
	State.bReferencesResolved = true;
	for (int32 ArmorIndex = 0; ArmorIndex < ArmorTypeCount; ++ArmorIndex)
	{
		State.CurrentArmor[ArmorIndex] = TerBossArmorComponentPrivate::GetDefinedArmor(
			Definition, static_cast<EBossArmorType>(ArmorIndex));
		if (bBroadcast)
		{
			OnArmorEntryChanged.Broadcast(
				Definition.EntryId,
				static_cast<EBossArmorType>(ArmorIndex),
				State.CurrentArmor[ArmorIndex]);
		}
	}

	TArray<UAIHurtboxComponent*> OwnedHurtBoxes;
	if (AActor* Owner = GetOwner())
	{
		Owner->GetComponents(OwnedHurtBoxes);
	}

	for (const FName HurtBoxName : Definition.HurtBoxes)
	{
		UAIHurtboxComponent* HurtBox = nullptr;
		if (!HurtBoxName.IsNone())
		{
			if (UAIHurtboxComponent* const* FoundHurtBox = OwnedHurtBoxes.FindByPredicate([HurtBoxName](const UAIHurtboxComponent* Candidate)
			{
				return Candidate && Candidate->GetFName() == HurtBoxName;
			}))
			{
				HurtBox = *FoundHurtBox;
			}
		}

		if (!HurtBox)
		{
			State.bReferencesResolved = false;
			UE_LOG(LogTer, Error, TEXT("Armor entry '%s' on '%s' cannot resolve HurtBox name '%s'."),
				*Definition.EntryId.ToString(), *GetNameSafe(GetOwner()), *HurtBoxName.ToString());
			continue;
		}

		if (State.HurtBoxes.Contains(HurtBox))
		{
			State.bReferencesResolved = false;
			UE_LOG(LogTer, Error, TEXT("Armor entry '%s' on '%s' lists HurtBox '%s' more than once."),
				*Definition.EntryId.ToString(), *GetNameSafe(GetOwner()), *GetNameSafe(HurtBox));
			continue;
		}
		State.HurtBoxes.Add(HurtBox);
	}
}

TArray<FName> UBossArmorComponent::GetHurtBoxNameOptions() const
{
	TArray<FName> Options;
	const AActor* Owner = GetOwner();
	if (!Owner)
	{
		return Options;
	}

	TArray<UAIHurtboxComponent*> HurtBoxes;
	Owner->GetComponents(HurtBoxes);
	for (const UAIHurtboxComponent* HurtBox : HurtBoxes)
	{
		if (HurtBox)
		{
			Options.AddUnique(HurtBox->GetFName());
		}
	}

#if WITH_EDITOR
	for (UClass* Class = Owner->GetClass(); Class; Class = Class->GetSuperClass())
	{
		const UBlueprintGeneratedClass* BlueprintClass = Cast<UBlueprintGeneratedClass>(Class);
		USimpleConstructionScript* ConstructionScript = BlueprintClass ? BlueprintClass->SimpleConstructionScript : nullptr;
		if (!ConstructionScript)
		{
			continue;
		}

		for (const USCS_Node* Node : ConstructionScript->GetAllNodes())
		{
			if (Node && Node->ComponentClass && Node->ComponentClass->IsChildOf(UAIHurtboxComponent::StaticClass()))
			{
				Options.AddUnique(Node->GetVariableName());
			}
		}
	}
#endif

	Options.Sort([](const FName Left, const FName Right)
	{
		return Left.LexicalLess(Right);
	});
	return Options;
}

void UBossArmorComponent::RebuildHurtBoxLookup()
{
	HurtBoxToEntryIndex.Reset();
	TMap<FName, int32> EntryIds;
	TMap<TWeakObjectPtr<UAIHurtboxComponent>, int32> HurtBoxOwners;

	for (int32 EntryIndex = 0; EntryIndex < ArmorEntries.Num(); ++EntryIndex)
	{
		const FBossArmorEntryDefinition& Definition = ArmorEntries[EntryIndex];
		FArmorEntryRuntimeState& State = RuntimeStates[EntryIndex];
		State.bValid = State.bReferencesResolved && !Definition.EntryId.IsNone();
		if (Definition.EntryId.IsNone())
		{
			UE_LOG(LogTer, Error, TEXT("Armor entry %d on '%s' has no EntryId."), EntryIndex, *GetNameSafe(GetOwner()));
		}
		else if (const int32* ExistingIndex = EntryIds.Find(Definition.EntryId))
		{
			State.bValid = false;
			RuntimeStates[*ExistingIndex].bValid = false;
			UE_LOG(LogTer, Error, TEXT("Armor EntryId '%s' is duplicated on '%s'."),
				*Definition.EntryId.ToString(), *GetNameSafe(GetOwner()));
		}
		else
		{
			EntryIds.Add(Definition.EntryId, EntryIndex);
		}
	}

	for (int32 EntryIndex = 0; EntryIndex < RuntimeStates.Num(); ++EntryIndex)
	{
		for (const TWeakObjectPtr<UAIHurtboxComponent>& HurtBox : RuntimeStates[EntryIndex].HurtBoxes)
		{
			if (const int32* ExistingIndex = HurtBoxOwners.Find(HurtBox))
			{
				RuntimeStates[EntryIndex].bValid = false;
				RuntimeStates[*ExistingIndex].bValid = false;
				UE_LOG(LogTer, Error, TEXT("HurtBox '%s' is assigned to armor entries '%s' and '%s' on '%s'."),
					*GetNameSafe(HurtBox.Get()), *ArmorEntries[*ExistingIndex].EntryId.ToString(),
					*ArmorEntries[EntryIndex].EntryId.ToString(), *GetNameSafe(GetOwner()));
			}
			else
			{
				HurtBoxOwners.Add(HurtBox, EntryIndex);
			}
		}
	}

	for (int32 EntryIndex = 0; EntryIndex < RuntimeStates.Num(); ++EntryIndex)
	{
		if (!RuntimeStates[EntryIndex].bValid)
		{
			continue;
		}
		for (const TWeakObjectPtr<UAIHurtboxComponent>& HurtBox : RuntimeStates[EntryIndex].HurtBoxes)
		{
			HurtBoxToEntryIndex.Add(HurtBox, EntryIndex);
		}
	}
}

FBossArmorHitResult UBossArmorComponent::ResolveArmorHit(
	const UActorComponent* HitComponent,
	const int32 WeakDamage,
	const int32 StrongDamage,
	const int32 SpecialDamage,
	const float RawDamage)
{
	if (RuntimeStates.Num() != ArmorEntries.Num())
	{
		InitializeArmorEntries();
	}

	FBossArmorHitResult Result;
	Result.Damage = FMath::IsFinite(RawDamage) ? FMath::Max(0.0f, RawDamage) : 0.0f;
	TArray<int32> AppliedEntryIndices;
	int32 PartEntryIndex = INDEX_NONE;
	if (const UAIHurtboxComponent* HurtBox = Cast<UAIHurtboxComponent>(HitComponent))
	{
		const TWeakObjectPtr<UAIHurtboxComponent> HurtBoxKey(const_cast<UAIHurtboxComponent*>(HurtBox));
		if (const int32* FoundIndex = HurtBoxToEntryIndex.Find(HurtBoxKey))
		{
			PartEntryIndex = *FoundIndex;
			AppliedEntryIndices.Add(PartEntryIndex);
		}
	}

	for (int32 EntryIndex = 0; EntryIndex < ArmorEntries.Num(); ++EntryIndex)
	{
		if (RuntimeStates[EntryIndex].bValid && ArmorEntries[EntryIndex].HurtBoxes.IsEmpty())
		{
			AppliedEntryIndices.Add(EntryIndex);
		}
	}

	for (const int32 EntryIndex : AppliedEntryIndices)
	{
		Result.bHadApplicableArmor |= GetTotalArmorAtIndex(EntryIndex) > 0;
		Result.Damage *= GetDamageMultiplierAtIndex(EntryIndex);
	}

	TArray<int32> DepletedEntryIndices;
	for (const int32 EntryIndex : AppliedEntryIndices)
	{
		const bool bHadArmor = GetTotalArmorAtIndex(EntryIndex) > 0;
		BreakArmorAtIndex(EntryIndex, EBossArmorType::Weak, WeakDamage);
		BreakArmorAtIndex(EntryIndex, EBossArmorType::Strong, StrongDamage);
		BreakArmorAtIndex(EntryIndex, EBossArmorType::Special, SpecialDamage);
		if (bHadArmor && GetTotalArmorAtIndex(EntryIndex) == 0)
		{
			DepletedEntryIndices.Add(EntryIndex);
		}
	}

	Result.bAnyEntryDepleted = !DepletedEntryIndices.IsEmpty();
	if (DepletedEntryIndices.Contains(PartEntryIndex))
	{
		Result.bShouldReactToDepletion = true;
		Result.DepletedEntryId = ArmorEntries[PartEntryIndex].EntryId;
		Result.DepletionReactionMontages = ArmorEntries[PartEntryIndex].DepletionReactionMontages;
		Result.bHasDepletionReactionMontages = Result.DepletionReactionMontages.HasAnyMontage();
	}
	else
	{
		for (const int32 EntryIndex : DepletedEntryIndices)
		{
			const FTerCombatReactionMontages& Montages = ArmorEntries[EntryIndex].DepletionReactionMontages;
			if (Montages.HasAnyMontage())
			{
				Result.bShouldReactToDepletion = true;
				Result.bHasDepletionReactionMontages = true;
				Result.DepletedEntryId = ArmorEntries[EntryIndex].EntryId;
				Result.DepletionReactionMontages = Montages;
				break;
			}
		}
	}
	return Result;
}

bool UBossArmorComponent::InitArmorEntry(const FName EntryId)
{
	const int32 EntryIndex = FindEntryIndex(EntryId);
	if (!ArmorEntries.IsValidIndex(EntryIndex))
	{
		return false;
	}
	if (RuntimeStates.Num() != ArmorEntries.Num())
	{
		InitializeArmorEntries();
		return RuntimeStates.IsValidIndex(EntryIndex) && RuntimeStates[EntryIndex].bValid;
	}
	InitializeEntryAtIndex(EntryIndex, true);
	RebuildHurtBoxLookup();
	return RuntimeStates[EntryIndex].bValid;
}

bool UBossArmorComponent::RestoreArmorEntry(const FName EntryId)
{
	return RestoreEntryAtIndex(FindEntryIndex(EntryId));
}

void UBossArmorComponent::RestoreArmor()
{
	if (RuntimeStates.Num() != ArmorEntries.Num())
	{
		InitializeArmorEntries();
		return;
	}
	for (int32 EntryIndex = 0; EntryIndex < ArmorEntries.Num(); ++EntryIndex)
	{
		RestoreEntryAtIndex(EntryIndex);
	}
}

bool UBossArmorComponent::RestoreEntryAtIndex(const int32 EntryIndex)
{
	if (!ArmorEntries.IsValidIndex(EntryIndex) || !RuntimeStates.IsValidIndex(EntryIndex))
	{
		return false;
	}
	for (int32 ArmorIndex = 0; ArmorIndex < ArmorTypeCount; ++ArmorIndex)
	{
		RuntimeStates[EntryIndex].CurrentArmor[ArmorIndex] = GetMaxArmorAtIndex(
			EntryIndex, static_cast<EBossArmorType>(ArmorIndex));
		OnArmorEntryChanged.Broadcast(
			ArmorEntries[EntryIndex].EntryId,
			static_cast<EBossArmorType>(ArmorIndex),
			RuntimeStates[EntryIndex].CurrentArmor[ArmorIndex]);
	}
	return RuntimeStates[EntryIndex].bValid;
}

bool UBossArmorComponent::GetArmorEntryState(const FName EntryId, FBossArmorEntryState& OutState) const
{
	const int32 EntryIndex = FindEntryIndex(EntryId);
	if (!RuntimeStates.IsValidIndex(EntryIndex))
	{
		return false;
	}
	OutState = MakeEntryState(EntryIndex);
	return true;
}

TArray<FBossArmorEntryState> UBossArmorComponent::GetArmorEntryStates() const
{
	TArray<FBossArmorEntryState> States;
	States.Reserve(FMath::Min(ArmorEntries.Num(), RuntimeStates.Num()));
	for (int32 EntryIndex = 0; EntryIndex < ArmorEntries.Num() && RuntimeStates.IsValidIndex(EntryIndex); ++EntryIndex)
	{
		States.Add(MakeEntryState(EntryIndex));
	}
	return States;
}

EBossArmorType UBossArmorComponent::GetArmorTypeForAttack(const ETerAttackInput Input, const int32 ComboIndex)
{
	if (ComboIndex >= BurstComboIndex)
	{
		return EBossArmorType::Special;
	}
	return Input == ETerAttackInput::Weak ? EBossArmorType::Weak : EBossArmorType::Strong;
}

int32 UBossArmorComponent::FindEntryIndex(const FName EntryId) const
{
	return ArmorEntries.IndexOfByPredicate([EntryId](const FBossArmorEntryDefinition& Definition)
	{
		return Definition.EntryId == EntryId;
	});
}

int32 UBossArmorComponent::GetArmorAtIndex(const int32 EntryIndex, const EBossArmorType ArmorType) const
{
	return RuntimeStates.IsValidIndex(EntryIndex)
		? RuntimeStates[EntryIndex].CurrentArmor[static_cast<uint8>(ArmorType)]
		: 0;
}

int32 UBossArmorComponent::GetMaxArmorAtIndex(const int32 EntryIndex, const EBossArmorType ArmorType) const
{
	return ArmorEntries.IsValidIndex(EntryIndex)
		? TerBossArmorComponentPrivate::GetDefinedArmor(ArmorEntries[EntryIndex], ArmorType)
		: 0;
}

int32 UBossArmorComponent::GetTotalArmorAtIndex(const int32 EntryIndex) const
{
	int32 Total = 0;
	for (int32 ArmorIndex = 0; ArmorIndex < ArmorTypeCount; ++ArmorIndex)
	{
		Total += GetArmorAtIndex(EntryIndex, static_cast<EBossArmorType>(ArmorIndex));
	}
	return Total;
}

int32 UBossArmorComponent::GetTotalMaxArmorAtIndex(const int32 EntryIndex) const
{
	int32 Total = 0;
	for (int32 ArmorIndex = 0; ArmorIndex < ArmorTypeCount; ++ArmorIndex)
	{
		Total += GetMaxArmorAtIndex(EntryIndex, static_cast<EBossArmorType>(ArmorIndex));
	}
	return Total;
}

int32 UBossArmorComponent::BreakArmorAtIndex(
	const int32 EntryIndex,
	const EBossArmorType ArmorType,
	const int32 BreakCount)
{
	if (!RuntimeStates.IsValidIndex(EntryIndex))
	{
		return 0;
	}
	int32& Armor = RuntimeStates[EntryIndex].CurrentArmor[static_cast<uint8>(ArmorType)];
	const int32 Broken = FMath::Min(Armor, FMath::Max(0, BreakCount));
	if (Broken > 0)
	{
		Armor -= Broken;
		OnArmorEntryChanged.Broadcast(ArmorEntries[EntryIndex].EntryId, ArmorType, Armor);
	}
	return Broken;
}

float UBossArmorComponent::GetDamageMultiplierAtIndex(const int32 EntryIndex) const
{
	if (!ArmorEntries.IsValidIndex(EntryIndex))
	{
		return 1.0f;
	}
	const FBossArmorEntryDefinition& Definition = ArmorEntries[EntryIndex];
	const int32 Current = GetTotalArmorAtIndex(EntryIndex);
	if (Current <= 0)
	{
		return FMath::IsFinite(Definition.DestroyedDamageMultiplier)
			? FMath::Max(0.0f, Definition.DestroyedDamageMultiplier)
			: 1.0f;
	}
	const int32 Max = GetTotalMaxArmorAtIndex(EntryIndex);
	const float Reduction = FMath::Clamp(Definition.MaxDamageReduction, 0.0f, 1.0f)
		* static_cast<float>(Current) / FMath::Max(1, Max);
	return 1.0f - Reduction;
}

FBossArmorEntryState UBossArmorComponent::MakeEntryState(const int32 EntryIndex) const
{
	FBossArmorEntryState State;
	if (!ArmorEntries.IsValidIndex(EntryIndex) || !RuntimeStates.IsValidIndex(EntryIndex))
	{
		return State;
	}
	const FBossArmorEntryDefinition& Definition = ArmorEntries[EntryIndex];
	State.EntryId = Definition.EntryId;
	State.DisplayName = Definition.DisplayName;
	State.bGlobal = Definition.HurtBoxes.IsEmpty();
	State.bValid = RuntimeStates[EntryIndex].bValid;
	State.WeakArmor = GetArmorAtIndex(EntryIndex, EBossArmorType::Weak);
	State.StrongArmor = GetArmorAtIndex(EntryIndex, EBossArmorType::Strong);
	State.SpecialArmor = GetArmorAtIndex(EntryIndex, EBossArmorType::Special);
	State.MaxWeakArmor = GetMaxArmorAtIndex(EntryIndex, EBossArmorType::Weak);
	State.MaxStrongArmor = GetMaxArmorAtIndex(EntryIndex, EBossArmorType::Strong);
	State.MaxSpecialArmor = GetMaxArmorAtIndex(EntryIndex, EBossArmorType::Special);
	return State;
}

#if !UE_BUILD_SHIPPING
// D23 TEMP DEBUG BLOCK: Remove after the user verifies the R3 armor HUD in editor/PIE.
void UBossArmorComponent::TickComponent(
	const float DeltaTime,
	const ELevelTick TickType,
	FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	if (TerBossArmorComponentPrivate::CVarArmorDebugText.GetValueOnGameThread() != 0)
	{
		DrawArmorDebugText();
	}
}

void UBossArmorComponent::DrawArmorDebugText() const
{
	const AActor* Owner = GetOwner();
	if (!Owner || !GetWorld())
	{
		return;
	}

	FVector ActorOrigin;
	FVector ActorExtent;
	Owner->GetActorBounds(false, ActorOrigin, ActorExtent, true);
	int32 ActorStackIndex = 0;

	for (int32 EntryIndex = 0; EntryIndex < ArmorEntries.Num(); ++EntryIndex)
	{
		if (!RuntimeStates.IsValidIndex(EntryIndex))
		{
			continue;
		}

		const FBossArmorEntryState State = MakeEntryState(EntryIndex);
		const bool bDepleted = State.WeakArmor + State.StrongArmor + State.SpecialArmor == 0;
		const FString Label = State.DisplayName.IsEmpty()
			? State.EntryId.ToString()
			: FString::Printf(TEXT("%s(%s)"), *State.EntryId.ToString(), *State.DisplayName.ToString());
		const FString Text = FString::Printf(
			TEXT("%s [%s] W %d/%d S %d/%d Sp %d/%d Invalid=%s AllDestroyed=%s"),
			*Label,
			State.bGlobal ? TEXT("Global") : TEXT("Part"),
			State.WeakArmor, State.MaxWeakArmor,
			State.StrongArmor, State.MaxStrongArmor,
			State.SpecialArmor, State.MaxSpecialArmor,
			State.bValid ? TEXT("No") : TEXT("Yes"),
			bDepleted ? TEXT("Yes") : TEXT("No"));

		FVector Location;
		FBox HurtBoxBounds(ForceInit);
		if (!State.bGlobal)
		{
			for (const TWeakObjectPtr<UAIHurtboxComponent>& HurtBox : RuntimeStates[EntryIndex].HurtBoxes)
			{
				if (HurtBox.IsValid())
				{
					HurtBoxBounds += HurtBox->Bounds.GetBox();
				}
			}
		}

		if (HurtBoxBounds.IsValid)
		{
			Location = HurtBoxBounds.GetCenter();
		}
		else
		{
			Location = ActorOrigin + FVector(0.0f, 0.0f, ActorExtent.Z + ActorStackIndex * 25.0f);
			++ActorStackIndex;
		}

		const FColor Color = !State.bValid ? FColor::Red : bDepleted ? FColor::Orange : FColor::Cyan;
		DrawDebugString(GetWorld(), Location, Text, nullptr, Color, 0.12f, true, 1.0f);
	}
}
// END D23 TEMP DEBUG BLOCK.
#endif
