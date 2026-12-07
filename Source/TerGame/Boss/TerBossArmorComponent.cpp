#include "Boss/TerBossArmorComponent.h"

#include "AI/Combat/TerAIHurtboxComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "GameFramework/Character.h"
#include "TerLogChannels.h"

#if !UE_BUILD_SHIPPING && WITH_EDITORONLY_DATA
#include "DrawDebugHelpers.h"
#endif

#if WITH_EDITOR
#include "Engine/BlueprintGeneratedClass.h"
#include "Engine/SCS_Node.h"
#include "Engine/SimpleConstructionScript.h"
#include "UObject/UnrealType.h"
#endif

UBossArmorComponent::UBossArmorComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
#if !UE_BUILD_SHIPPING && WITH_EDITORONLY_DATA
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.bStartWithTickEnabled = false;
#endif
}

void UBossArmorComponent::BeginPlay()
{
	Super::BeginPlay();
	InitializeArmorEntries();
#if !UE_BUILD_SHIPPING && WITH_EDITORONLY_DATA
	SetComponentTickEnabled(bShowArmorDebugText);
#endif
}

#if !UE_BUILD_SHIPPING && WITH_EDITORONLY_DATA
void UBossArmorComponent::TickComponent(float DeltaTime, ELevelTick TickType,
	FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	AActor* Owner = GetOwner();
	if (!bShowArmorDebugText || !Owner)
	{
		return;
	}

	FString Text = Owner->GetName() + TEXT(" | Armor\n");
	for (int32 EntryIndex = 0; EntryIndex < ArmorEntries.Num(); ++EntryIndex)
	{
		const FBossArmorEntryState State = MakeEntryState(EntryIndex);
		Text += FString::Printf(TEXT("%s: %.6g / %.6g%s\n"),
			*ArmorEntries[EntryIndex].EntryId.ToString(), State.CurrentArmor, State.MaxArmor,
			State.bValid ? TEXT("") : TEXT(" [INVALID]"));
	}
	FVector Origin, Extent;
	Owner->GetActorBounds(true, Origin, Extent);
	DrawDebugString(GetWorld(), Origin + FVector(0.0, 0.0, Extent.Z + 30.0),
		Text, nullptr, FColor::Cyan, 0.0f, true);
}
#endif

#if WITH_EDITOR
void UBossArmorComponent::PostEditChangeProperty(FPropertyChangedEvent& PropertyChangedEvent)
{
	const bool bDebugVisibilityChanged = PropertyChangedEvent.GetPropertyName()
		== GET_MEMBER_NAME_CHECKED(UBossArmorComponent, bShowArmorDebugText);
#if !UE_BUILD_SHIPPING && WITH_EDITORONLY_DATA
	if (bDebugVisibilityChanged && HasBegunPlay())
	{
		SetComponentTickEnabled(bShowArmorDebugText);
		// A PIE visibility toggle must not reconstruct the component and reset its armor.
		return;
	}
#endif
	Super::PostEditChangeProperty(PropertyChangedEvent);
}
#endif

void UBossArmorComponent::InitializeArmorEntries()
{
	RuntimeStates.SetNum(ArmorEntries.Num());
	for (int32 EntryIndex = 0; EntryIndex < ArmorEntries.Num(); ++EntryIndex)
	{
		InitializeEntryAtIndex(EntryIndex);
	}
	RebuildHurtBoxLookup();

	for (int32 EntryIndex = 0; EntryIndex < ArmorEntries.Num(); ++EntryIndex)
	{
		BroadcastEntryAtIndex(EntryIndex);
	}
}

void UBossArmorComponent::BroadcastEntryAtIndex(const int32 EntryIndex)
{
	OnArmorEntryChanged.Broadcast(ArmorEntries[EntryIndex].EntryId,
		GetArmorAtIndex(EntryIndex), GetMaxArmorAtIndex(EntryIndex));
}

void UBossArmorComponent::InitializeEntryAtIndex(const int32 EntryIndex)
{
	if (!ArmorEntries.IsValidIndex(EntryIndex) || !RuntimeStates.IsValidIndex(EntryIndex))
	{
		return;
	}

	const FBossArmorEntryDefinition& Definition = ArmorEntries[EntryIndex];
	FArmorEntryRuntimeState& State = RuntimeStates[EntryIndex];
	State.HurtBoxes.Reset();
	State.bReferencesResolved = true;
	State.CurrentArmor = GetMaxArmorAtIndex(EntryIndex);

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

TArray<FName> UBossArmorComponent::GetHUDLeaderSocketNameOptions() const
{
	TArray<FName> Options;
	const ACharacter* Character = Cast<ACharacter>(GetOwner());
	const USkeletalMeshComponent* MainMesh = Character ? Character->GetMesh() : nullptr;
	if (!MainMesh)
	{
		return Options;
	}

	for (const FName Name : MainMesh->GetAllSocketNames())
	{
		Options.AddUnique(Name);
	}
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
	const float RawDamage,
	TSet<FName>* AppliedEntries,
	const bool bIncludeGlobalArmor,
	const float ArmorDamageScale)
{
	if (RuntimeStates.Num() != ArmorEntries.Num())
	{
		InitializeArmorEntries();
	}

	FBossArmorHitResult Result;
	Result.Damage = FMath::IsFinite(RawDamage) ? FMath::Max(0.0f, RawDamage) : 0.0f;
	TArray<int32, TInlineAllocator<8>> AppliedEntryIndices;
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
		if (bIncludeGlobalArmor && RuntimeStates[EntryIndex].bValid && ArmorEntries[EntryIndex].HurtBoxes.IsEmpty())
		{
			AppliedEntryIndices.Add(EntryIndex);
		}
	}

	for (const int32 EntryIndex : AppliedEntryIndices)
	{
		const bool bHasArmor = GetArmorAtIndex(EntryIndex) > 0.0f;
		Result.bHadApplicableArmor |= bHasArmor;
		// The hit part is first; global entries follow in their authored order.
		if (bHasArmor && !Result.HitVFXOverrideProfile && ArmorEntries[EntryIndex].HitVFXOverrideProfile)
		{
			Result.HitVFXOverrideProfile = ArmorEntries[EntryIndex].HitVFXOverrideProfile.Get();
		}
		Result.Damage *= GetDamageMultiplierAtIndex(EntryIndex);
	}
	if (Result.bHadApplicableArmor && !Result.HitVFXOverrideProfile)
	{
		Result.HitVFXOverrideProfile = ArmorHitVFXProfile.Get();
	}

	// ArmorDamageScale only changes how much armor breaks; the HP damage above keeps RawDamage.
	const float ArmorScale = FMath::IsFinite(ArmorDamageScale) ? FMath::Max(0.0f, ArmorDamageScale) : 1.0f;
	const float ArmorDamage = (FMath::IsFinite(RawDamage) ? FMath::Max(0.0f, RawDamage) : 0.0f) * ArmorScale;
	TArray<int32, TInlineAllocator<8>> ChangedEntryIndices;
	TArray<int32, TInlineAllocator<8>> DepletedEntryIndices;
	for (const int32 EntryIndex : AppliedEntryIndices)
	{
		const float PreviousArmor = GetArmorAtIndex(EntryIndex);
		if (AppliedEntries)
		{
			const FName EntryId = ArmorEntries[EntryIndex].EntryId;
			if (AppliedEntries->Contains(EntryId))
			{
				continue;
			}
			AppliedEntries->Add(EntryId);
		}
		const bool bHadArmor = PreviousArmor > 0.0f;
		BreakArmorAtIndex(EntryIndex, ArmorDamage);
		if (GetArmorAtIndex(EntryIndex) != PreviousArmor)
		{
			ChangedEntryIndices.Add(EntryIndex);
		}
		if (bHadArmor && GetArmorAtIndex(EntryIndex) == 0)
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
	for (const int32 EntryIndex : ChangedEntryIndices)
	{
		BroadcastEntryAtIndex(EntryIndex);
	}
	if (Result.bAnyEntryDepleted)
	{
		DepletionReactionOverride.ExecuteIfBound(Result);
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
	InitializeEntryAtIndex(EntryIndex);
	RebuildHurtBoxLookup();
	BroadcastEntryAtIndex(EntryIndex);
	return RuntimeStates[EntryIndex].bValid;
}

bool UBossArmorComponent::RestoreArmorEntry(const FName EntryId)
{
	return RestoreEntryAtIndex(FindEntryIndex(EntryId));
}

void UBossArmorComponent::RestoreArmor()
{
	InitializeArmorEntries();
}

bool UBossArmorComponent::RestoreEntryAtIndex(const int32 EntryIndex)
{
	if (!ArmorEntries.IsValidIndex(EntryIndex) || !RuntimeStates.IsValidIndex(EntryIndex))
	{
		return false;
	}
	RuntimeStates[EntryIndex].CurrentArmor = GetMaxArmorAtIndex(EntryIndex);
	BroadcastEntryAtIndex(EntryIndex);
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

bool UBossArmorComponent::GetArmorEntryRuntimeView(
	const FName EntryId,
	FBossArmorEntryRuntimeView& OutView) const
{
	OutView = FBossArmorEntryRuntimeView();
	const int32 EntryIndex = FindEntryIndex(EntryId);
	if (!ArmorEntries.IsValidIndex(EntryIndex)
		|| !RuntimeStates.IsValidIndex(EntryIndex)
		|| !RuntimeStates[EntryIndex].bValid)
	{
		return false;
	}

	const FBossArmorEntryDefinition& Definition = ArmorEntries[EntryIndex];
	OutView.bGlobal = Definition.HurtBoxes.IsEmpty();
	OutView.HUDLeaderSocketName = Definition.HUDLeaderSocketName;
	OutView.HurtBoxes = MakeArrayView(RuntimeStates[EntryIndex].HurtBoxes);
	return true;
}

int32 UBossArmorComponent::FindEntryIndex(const FName EntryId) const
{
	return ArmorEntries.IndexOfByPredicate([EntryId](const FBossArmorEntryDefinition& Definition)
	{
		return Definition.EntryId == EntryId;
	});
}

float UBossArmorComponent::GetArmorAtIndex(const int32 EntryIndex) const
{
	return RuntimeStates.IsValidIndex(EntryIndex) ? RuntimeStates[EntryIndex].CurrentArmor : 0.0f;
}

float UBossArmorComponent::GetMaxArmorAtIndex(const int32 EntryIndex) const
{
	if (!ArmorEntries.IsValidIndex(EntryIndex))
	{
		return 0.0f;
	}
	const float MaxArmor = ArmorEntries[EntryIndex].MaxArmor;
	return FMath::IsFinite(MaxArmor) ? FMath::Max(0.0f, MaxArmor) : 0.0f;
}

void UBossArmorComponent::BreakArmorAtIndex(const int32 EntryIndex, const float Damage)
{
	float& Armor = RuntimeStates[EntryIndex].CurrentArmor;
	Armor = FMath::Max(0.0f, Armor - Damage);
}

float UBossArmorComponent::GetDamageMultiplierAtIndex(const int32 EntryIndex) const
{
	if (!ArmorEntries.IsValidIndex(EntryIndex))
	{
		return 1.0f;
	}
	const FBossArmorEntryDefinition& Definition = ArmorEntries[EntryIndex];
	const float Current = GetArmorAtIndex(EntryIndex);
	if (Current <= 0)
	{
		return FMath::IsFinite(Definition.DestroyedDamageMultiplier)
			? FMath::Max(0.0f, Definition.DestroyedDamageMultiplier)
			: 1.0f;
	}
	const float Max = GetMaxArmorAtIndex(EntryIndex);
	const float Reduction = FMath::Clamp(Definition.MaxDamageReduction, 0.0f, 1.0f)
		* (Max > 0.0f ? FMath::Clamp(Current / Max, 0.0f, 1.0f) : 0.0f);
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
	State.CurrentArmor = GetArmorAtIndex(EntryIndex);
	State.MaxArmor = GetMaxArmorAtIndex(EntryIndex);
	return State;
}
