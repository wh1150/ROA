#include "Character/BodyPart/TerWingMotionData.h"

#include "Animation/AnimMontage.h"
#include "Combat/TerCombatGameplayTags.h"
#include "Player/TerPlayerTags.h"

namespace TerWingMotion
{
	FTerWingTagRule Rule(std::initializer_list<FGameplayTag> Tags, const ETerWingPoseTarget Target)
	{
		FTerWingTagRule R;
		for (const FGameplayTag& Tag : Tags)
		{
			R.Tags.AddTag(Tag);
		}
		R.Target = Target;
		return R;
	}

	FString LeafName(const FGameplayTag& Tag)
	{
		FString Name = Tag.GetTagName().ToString();
		int32 Dot = INDEX_NONE;
		return Name.FindLastChar(TEXT('.'), Dot) ? Name.RightChop(Dot + 1) : Name;
	}
}

void FTerWingTagRule::UpdateTitle()
{
	const TArray<FGameplayTag>& List = Tags.GetGameplayTagArray();
	FString Left = List.IsEmpty() ? FString(TEXT("(태그 없음)")) : TerWingMotion::LeafName(List[0]);
	if (List.Num() > 1)
	{
		Left += FString::Printf(TEXT(" 외 %d"), List.Num() - 1);
	}
	const FString Loop = StaticEnum<ETerWingPoseTarget>()->GetDisplayNameTextByValue(static_cast<int64>(Target)).ToString();
	Title = Montage.IsNull() ? FString::Printf(TEXT("%s → %s"), *Left, *Loop)
		: FString::Printf(TEXT("%s → %s → %s"), *Left, *Montage.GetAssetName(), *Loop);
}

UTerWingMotionData::UTerWingMotionData()
{
	Rules = MakeDefaultRules();
	ChargeCompleteTag = TerPlayerTags::State_Action_Charge_Complete;
	// montages and VFX are set on the DA asset (DA_Ellie_WingMurielMotion), not here
}

TArray<FTerWingTagRule> UTerWingMotionData::MakeDefaultRules()
{
	using namespace TerWingMotion;
	TArray<FTerWingTagRule> Out;
	// 접힘 고정 그룹(사용자 2026-12-01 임시 결정): 상태별 동작이 정해지면 행을 나눈다.
	FTerWingTagRule& Locked = Out.Add_GetRef(Rule({
		TerPlayerTags::State_Action_Guard, TerCombatGameplayTags::State_Reacting, TerCombatGameplayTags::State_Staggered,
		TerPlayerTags::State_Action_Execution, TerPlayerTags::State_Grabbed, TerPlayerTags::State_Action_Rest,
		TerPlayerTags::State_Action_Interact, TerPlayerTags::State_Action_UseItem, TerPlayerTags::State_Action_Ride,
		TerCombatGameplayTags::State_Dead}, ETerWingPoseTarget::Fold));
	Locked.bAlwaysWin = true;
	Locked.bCloseImmediately = true;
	Locked.bBlockBodyClips = true;
	Out.Add(Rule({TerPlayerTags::State_Action_Dash}, ETerWingPoseTarget::Full));
	Out.Add_GetRef(Rule({TerPlayerTags::State_Action_Attack_Strong}, ETerWingPoseTarget::Full)).bFireOnOpen = true;
	Out.Add_GetRef(Rule({TerPlayerTags::State_Action_Attack}, ETerWingPoseTarget::Fold)).bCloseImmediately = true;
	Out.Add(Rule({TerPlayerTags::State_Movement_InAir}, ETerWingPoseTarget::Full));
	Out.Add(Rule({TerPlayerTags::State_Locomotion_Sprint}, ETerWingPoseTarget::Sprint));
	Out.Add(Rule({TerPlayerTags::State_Locomotion_Run}, ETerWingPoseTarget::Fold));
	for (FTerWingTagRule& R : Out)
	{
		R.UpdateTitle();
	}
	return Out;
}

void UTerWingMotionData::GetObservedTags(FGameplayTagContainer& OutTags) const
{
	for (const FTerWingTagRule& R : Rules)
	{
		OutTags.AppendTags(R.Tags);
	}
	if (ChargeCompleteTag.IsValid())
	{
		OutTags.AddTag(ChargeCompleteTag);
	}
}

void UTerWingMotionData::PostLoad()
{
	Super::PostLoad();
	for (FTerWingTagRule& R : Rules)
	{
		R.UpdateTitle();
	}
}

#if WITH_EDITOR
void UTerWingMotionData::PostEditChangeProperty(FPropertyChangedEvent& PropertyChangedEvent)
{
	Super::PostEditChangeProperty(PropertyChangedEvent);
	for (FTerWingTagRule& R : Rules)
	{
		R.UpdateTitle();
	}
}

void UTerWingMotionData::ResetRulesToDefault()
{
	Modify();
	Rules = MakeDefaultRules();
}
#endif
