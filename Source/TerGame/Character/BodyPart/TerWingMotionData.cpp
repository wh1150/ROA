#include "Character/BodyPart/TerWingMotionData.h"

#include "Combat/TerCombatGameplayTags.h"
#include "Player/TerPlayerTags.h"

namespace TerWingMotion
{
	FTerWingTagRule Rule(const TCHAR* Label, std::initializer_list<FGameplayTag> Tags, const ETerWingPoseTarget Target)
	{
		FTerWingTagRule R;
		R.Label = Label;
		for (const FGameplayTag& Tag : Tags)
		{
			R.Tags.AddTag(Tag);
		}
		R.Target = Target;
		return R;
	}
}

UTerWingMotionData::UTerWingMotionData()
{
	Rules = MakeDefaultRules();
	DashTag = TerPlayerTags::State_Action_Dash;
	ChargeTag = TerPlayerTags::State_Action_Charge;
	ChargeCompleteTag = TerPlayerTags::State_Action_Charge_Complete;
	// clips and VFX are set on the DA asset (DA_Ellie_WingMurielMotion), not here
	DashClip.FadeTime = 0.12f;
	for (const TCHAR* SideName : {TEXT("l"), TEXT("r")})
	{
		LargeBlades.Add(FName(*FString::Printf(TEXT("wing_blade_A_%s"), SideName)));
		LargeBlades.Add(FName(*FString::Printf(TEXT("wing_blade_D_%s"), SideName)));
		SmallBlades.Add(FName(*FString::Printf(TEXT("wing_blade_B_%s"), SideName)));
		SmallBlades.Add(FName(*FString::Printf(TEXT("wing_blade_C_%s"), SideName)));
	}
}

TArray<FTerWingTagRule> UTerWingMotionData::MakeDefaultRules()
{
	using namespace TerWingMotion;
	TArray<FTerWingTagRule> Out;
	// 접힘 고정 그룹(사용자 2026-12-01 임시 결정): 상태별 동작이 정해지면 행을 나눈다.
	FTerWingTagRule& Locked = Out.Add_GetRef(Rule(TEXT("접힘 고정"), {
		TerPlayerTags::State_Action_Guard, TerCombatGameplayTags::State_Reacting, TerCombatGameplayTags::State_Staggered,
		TerPlayerTags::State_Action_Execution, TerPlayerTags::State_Grabbed, TerPlayerTags::State_Action_Rest,
		TerPlayerTags::State_Action_Interact, TerPlayerTags::State_Action_UseItem, TerPlayerTags::State_Action_Ride,
		TerCombatGameplayTags::State_Dead}, ETerWingPoseTarget::Folded));
	Locked.bCloseImmediately = true;
	Locked.bBlockBodyClips = true;
	Out.Add_GetRef(Rule(TEXT("대시"), {TerPlayerTags::State_Action_Dash}, ETerWingPoseTarget::Hover)).bFastOpen = true;
	Out.Add_GetRef(Rule(TEXT("강공"), {TerPlayerTags::State_Action_Attack_Strong}, ETerWingPoseTarget::Hover)).bFireOnOpen = true;
	Out.Add_GetRef(Rule(TEXT("약공"), {TerPlayerTags::State_Action_Attack}, ETerWingPoseTarget::Folded)).bCloseImmediately = true;
	Out.Add(Rule(TEXT("공중"), {TerPlayerTags::State_Movement_InAir}, ETerWingPoseTarget::Hover));
	Out.Add(Rule(TEXT("질주"), {TerPlayerTags::State_Locomotion_Sprint}, ETerWingPoseTarget::Sprint));
	Out.Add(Rule(TEXT("달리기"), {TerPlayerTags::State_Locomotion_Run}, ETerWingPoseTarget::Folded));
	return Out;
}

void UTerWingMotionData::GetObservedTags(FGameplayTagContainer& OutTags) const
{
	for (const FTerWingTagRule& R : Rules)
	{
		OutTags.AppendTags(R.Tags);
	}
	for (const FGameplayTag& Tag : {DashTag, ChargeTag, ChargeCompleteTag})
	{
		if (Tag.IsValid())
		{
			OutTags.AddTag(Tag);
		}
	}
}

#if WITH_EDITOR
void UTerWingMotionData::ResetRulesToDefault()
{
	Modify();
	Rules = MakeDefaultRules();
}
#endif
