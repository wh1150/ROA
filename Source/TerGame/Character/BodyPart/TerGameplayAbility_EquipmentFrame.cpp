#include "Character/BodyPart/TerGameplayAbility_EquipmentFrame.h"

#include "AbilitySystemComponent.h"
#include "Character/BodyPart/TerBodyPartDefinition.h"
#include "Combat/TerCombatGameplayTags.h"
#include "GameFramework/Actor.h"
#include "Items/TerItemActionTypes.h"
#include "TerLogChannels.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(TerGameplayAbility_EquipmentFrame)

namespace TerEquipmentFramePrivate
{
	FTerBodyPartSlot Part(const TCHAR* Slot, const TCHAR* Path)
	{
		FTerBodyPartSlot Result;
		Result.Slot = FName(Slot);
		Result.Definition = TSoftObjectPtr<UTerBodyPartDefinition>(FSoftObjectPath(Path));
		return Result;
	}
}

UTerGameplayAbility_EquipmentFrame::UTerGameplayAbility_EquipmentFrame()
{
	using namespace TerEquipmentFramePrivate;
	Frames.Add(TEXT("Frame_Wing1"), Part(TEXT("Wing"), TEXT("/Game/Ter/Ellie/Wing/DA_Ellie_Wing.DA_Ellie_Wing")));
	Frames.Add(TEXT("Frame_Wing2"), Part(TEXT("Wing"), TEXT("/Game/Ter/Ellie/Wing/DA_Ellie_WingMech.DA_Ellie_WingMech")));
	Frames.Add(TEXT("Frame_Tail1"), Part(TEXT("Tail"), TEXT("/Game/Ter/Ellie/Tail/DA_Ellie_TailD.DA_Ellie_TailD")));
	Descriptions.Add(TEXT("Frame_Wing1"), NSLOCTEXT("TerEquipmentFrame", "Frame_Wing1", "경첩을 활용하여 무기를 콤팩트하게 수납 가능한 전투용 날개"));
	Descriptions.Add(TEXT("Frame_Wing2"), NSLOCTEXT("TerEquipmentFrame", "Frame_Wing2", "부스터가 달려서 신속한 이동이 가능한 이동용 날개"));
	Descriptions.Add(TEXT("Frame_Tail1"), NSLOCTEXT("TerEquipmentFrame", "Frame_Tail1", "자동화된 자세 제어가 가능한 꼬리"));
}

bool UTerGameplayAbility_EquipmentFrame::ValidateEquipmentData(FName ItemRowName, FGameplayTag SetTag, FString& OutError) const
{
	if (!ItemRowName.IsNone() && !Frames.Contains(ItemRowName))
	{
		OutError = FString::Printf(TEXT("Frame: no body part for item row %s"), *ItemRowName.ToString());
		return false;
	}
	return true;
}

void UTerGameplayAbility_EquipmentFrame::GetEquipmentInfoRows(FName ItemRowName, FGameplayTag SetTag, TArray<FTerItemInfoRow>& OutRows) const
{
	if (const FText* Text = Descriptions.Find(ItemRowName))
	{
		// a plain line in the general effects (not bUseDescription: that goes to the special effects)
		FTerItemInfoRow& Row = OutRows.AddDefaulted_GetRef();
		Row.Label = *Text;
	}
}

UTerBodyPartComponent* UTerGameplayAbility_EquipmentFrame::FindParts() const
{
	const AActor* Avatar = GetScriptAvatar();
	return Avatar ? Avatar->FindComponentByClass<UTerBodyPartComponent>() : nullptr;
}

TArray<FName> UTerGameplayAbility_EquipmentFrame::FrameSlots() const
{
	TArray<FName> Slots;
	for (const TPair<FName, FTerBodyPartSlot>& Pair : Frames)
	{
		Slots.AddUnique(Pair.Value.Slot);
	}
	return Slots;
}

bool UTerGameplayAbility_EquipmentFrame::StartScript(const FName ItemRowName, FGameplayTag SetTag)
{
	const FTerBodyPartSlot* Entry = Frames.Find(ItemRowName);
	UTerBodyPartComponent* Parts = FindParts();
	if (!Entry || !Parts)
	{
		UE_LOG(LogTer, Warning, TEXT("EquipmentFrame: %s (%s)"), *ItemRowName.ToString(),
			!Entry ? TEXT("no frame for this item row") : TEXT("avatar has no TerBodyPartComponent"));
		return false;
	}
	for (const FName Slot : FrameSlots())
	{
		if (Slot != Entry->Slot)
		{
			Parts->ClearPart(Slot);
		}
	}
	Parts->SetPart(Entry->Slot, Entry->Definition);
	AppliedParts = Parts;
	Applied = *Entry;
	return true;
}

void UTerGameplayAbility_EquipmentFrame::StopScript()
{
	UTerBodyPartComponent* Parts = AppliedParts.Get();
	const FTerBodyPartSlot Mine = Applied;
	AppliedParts.Reset();
	Applied = FTerBodyPartSlot();
	if (!Parts || Mine.Slot.IsNone())
	{
		return;
	}
	// death: keep the look on the fallen body (a new pawn restarts the script through OnAvatarSet)
	if (const UAbilitySystemComponent* ASC = GetScriptASC())
	{
		if (ASC->HasMatchingGameplayTag(TerCombatGameplayTags::State_Dead))
		{
			return;
		}
	}
	// restore only what this script still owns: another frame module may already have been applied
	const TArray<FName> Slots = FrameSlots();
	for (const FName Slot : Slots)
	{
		const TSoftObjectPtr<UTerBodyPartDefinition> Current = Parts->GetPartDefinition(Slot);
		if (Slot == Mine.Slot ? Current != Mine.Definition : !Current.IsNull())
		{
			return;
		}
	}
	for (const FName Slot : Slots)
	{
		const FTerBodyPartSlot* Default = Parts->DefaultParts.FindByPredicate(
			[Slot](const FTerBodyPartSlot& Entry) { return Entry.Slot == Slot; });
		if (Default && !Default->Definition.IsNull())
		{
			Parts->SetPart(Slot, Default->Definition);
		}
		else
		{
			Parts->ClearPart(Slot);
		}
	}
}
