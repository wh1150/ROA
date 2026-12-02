#include "Character/BodyPart/TerWingMotionData.h"

#include "Animation/AnimMontage.h"
#include "NiagaraSystem.h"
#include "Combat/TerCombatGameplayTags.h"
#include "Player/TerPlayerTags.h"

namespace TerWingTags
{
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(VFX, "Ter.BodyParts.Wing.VFX", "Wing VFX names (UTerWingMotionData::Vfx maps them to Niagara systems).");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(VFX_Loop, "Ter.BodyParts.Wing.VFX.Loop", "Wing VFX kept on until turned off (rule tag duration, VFX notify state window).");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(VFX_Once, "Ter.BodyParts.Wing.VFX.Once", "Wing VFX played once; never cut off.");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(VFX_Off, "Ter.BodyParts.Wing.VFX.Off", "Wing VFX notify tag that turns every wing VFX off (e.g. at the fold timing).");
}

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
	if (Priority != 0)
	{
		Title += FString::Printf(TEXT(" [%d]"), Priority);
	}
}

UTerWingMotionData::UTerWingMotionData()
{
	Rules = MakeDefaultRules();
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
	Locked.Priority = 100;
	Locked.bBlockBodyClips = true;
	Out.Add(Rule({TerPlayerTags::State_Action_Dash}, ETerWingPoseTarget::Full));
	Out.Add(Rule({TerPlayerTags::State_Action_Attack_Strong}, ETerWingPoseTarget::Full));
	Out.Add(Rule({TerPlayerTags::State_Action_Attack}, ETerWingPoseTarget::Fold));
	Out.Add(Rule({TerPlayerTags::State_Movement_InAir}, ETerWingPoseTarget::Full));
	Out.Add(Rule({TerPlayerTags::State_Locomotion_Sprint}, ETerWingPoseTarget::Sprint));
	Out.Add(Rule({TerPlayerTags::State_Locomotion_Run}, ETerWingPoseTarget::Fold));
	for (FTerWingTagRule& R : Out)
	{
		R.UpdateTitle();
	}
	return Out;
}

void FTerWingVfx::UpdateTitle()
{
	const FString Left = Tag.IsValid() ? Tag.GetTagName().ToString().RightChop(FString(TEXT("Ter.BodyParts.Wing.VFX.")).Len()) : FString(TEXT("(태그 없음)"));
	TArray<FString> Keys;
	for (const ETerWingVfxTarget Target : {ETerWingVfxTarget::All, ETerWingVfxTarget::LargeBlades, ETerWingVfxTarget::SmallBlades})
	{
		if (const TSoftObjectPtr<UNiagaraSystem>* System = Effects.Find(Target); System && !System->IsNull())
		{
			Keys.Add(Target == ETerWingVfxTarget::All ? TEXT("전체") : Target == ETerWingVfxTarget::LargeBlades ? TEXT("위쪽") : TEXT("아래쪽"));
		}
	}
	Title = FString::Printf(TEXT("%s → %s"), *Left, Keys.IsEmpty() ? TEXT("(효과 없음)") : *FString::Join(Keys, TEXT("·")));
}

float UTerWingMotionData::GetHoldTime(const ETerWingPoseTarget Target) const
{
	switch (Target)
	{
	case ETerWingPoseTarget::Half: return HalfHoldTime;
	case ETerWingPoseTarget::Full: return FullHoldTime;
	default: return 0.f;  // Fold, Sprint
	}
}

void UTerWingMotionData::GetObservedTags(FGameplayTagContainer& OutTags) const
{
	for (const FTerWingTagRule& R : Rules)
	{
		OutTags.AppendTags(R.Tags);
	}
}

void UTerWingMotionData::PostLoad()
{
	Super::PostLoad();
	for (FTerWingTagRule& R : Rules)
	{
		if (R.bAlwaysWin_DEPRECATED)
		{
			R.Priority = FMath::Max(R.Priority, 50);
			R.bAlwaysWin_DEPRECATED = false;
		}
		R.UpdateTitle();
	}
	for (FTerWingVfx& V : Vfx)
	{
		V.UpdateTitle();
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
	for (FTerWingVfx& V : Vfx)
	{
		V.UpdateTitle();
	}
}

void UTerWingMotionData::ResetRulesToDefault()
{
	Modify();
	Rules = MakeDefaultRules();
}
#endif
