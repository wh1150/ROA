#include "Character/BodyPart/TerGameplayAbility_EquipmentAppearance.h"

#include "AbilitySystemComponent.h"
#include "Character/BodyPart/TerBodyPartDefinition.h"
#include "Combat/TerCombatGameplayTags.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "GameFramework/Actor.h"
#include "Items/Equipment/TerEquipmentInstance.h"
#include "Items/Equipment/TerEquipmentTypes.h"
#include "Items/TerItemActionTypes.h"
#include "TerLogChannels.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(TerGameplayAbility_EquipmentAppearance)

namespace TerEquipmentAppearancePrivate
{
	FTerAppearanceSkeletalPart Skeletal(const TCHAR* Component, const TCHAR* MeshPath, bool bHideWhenRemoved)
	{
		FTerAppearanceSkeletalPart Result;
		Result.ComponentName = FName(Component);
		if (MeshPath && *MeshPath)
		{
			Result.Mesh = TSoftObjectPtr<USkeletalMesh>(FSoftObjectPath(MeshPath));
		}
		Result.bHideWhenRemoved = bHideWhenRemoved;
		return Result;
	}

	TSoftObjectPtr<UTerBodyPartDefinition> Static(const TCHAR* Path)
	{
		return TSoftObjectPtr<UTerBodyPartDefinition>(FSoftObjectPath(Path));
	}
}

UTerGameplayAbility_EquipmentAppearance::UTerGameplayAbility_EquipmentAppearance()
{
	using namespace TerEquipmentAppearancePrivate;
	// 스켈레탈 탭: 지금 엘리 파츠 컴포넌트. 기본 아이템은 메시를 지정하지 않는다 = 캐릭터 BP에 들어 있는(리그 루프가 넣거나 비운) 메시를
	// 그대로 쓴다. 그래서 리그 루프가 레이어를 비우면(전체 전송에 --cloth-layer 없음) 기본 의상도 이전 리그 메시를 되살리지 않는다.
	// 다른 메시로 바꾸는 외형 아이템은 Mesh를 지정한다.
	SkeletalParts.Add(TEXT("Appearance_Head"), Skeletal(TEXT("EllieHead"), TEXT(""), false));
	SkeletalParts.Add(TEXT("Appearance_Hair"), Skeletal(TEXT("EllieHair"), TEXT(""), true));
	SkeletalParts.Add(TEXT("Appearance_Torso"), Skeletal(TEXT("SchoolGirlBody"), TEXT(""), false));
	SkeletalParts.Add(TEXT("Appearance_Arm"), Skeletal(TEXT("EllieArms"), TEXT(""), false));
	// 기계팔(사용자 2026-12-09, 새 기본 팔): 팔꿈치 아래 양팔 로봇, 위팔은 엘리 살. Ellie_Tool_RoboArm이 만든 파츠 메시.
	SkeletalParts.Add(TEXT("Appearance_Arm_Robo"),
		Skeletal(TEXT("EllieArms"), TEXT("/Game/Ter/Ellie/Mesh/SKM_Ellie_Arms_Robo.SKM_Ellie_Arms_Robo"), false));
	SkeletalParts.Add(TEXT("Appearance_Leg"), Skeletal(TEXT("EllieLegs"), TEXT(""), false));
	SkeletalParts.Add(TEXT("Appearance_Outfit"), Skeletal(TEXT("EllieCloth"), TEXT(""), true));
	// 스태틱 탭: 포인트에 붙일 바디 파츠(날개·꼬리는 이전 외장 프레임 아이템 행 그대로).
	StaticParts.Add(TEXT("Appearance_Headband"), Static(TEXT("/Game/Ter/Ellie/Accessory/DA_Ellie_Acc_HairPin1.DA_Ellie_Acc_HairPin1")));
	StaticParts.Add(TEXT("Appearance_KneeGear"), Static(TEXT("/Game/Ter/Ellie/Mesh/DA_Ellie_KneeGear.DA_Ellie_KneeGear")));
	StaticParts.Add(TEXT("Frame_Wing1"), Static(TEXT("/Game/Ter/Ellie/Wing/Blueprint/DA_Ellie_Wing.DA_Ellie_Wing")));
	StaticParts.Add(TEXT("Frame_Wing2"), Static(TEXT("/Game/Ter/Ellie/Wing/Blueprint/DA_Ellie_WingMech.DA_Ellie_WingMech")));
	// 뮤리엘 날개(파라곤 Muriel 블랙, 사용자 2026-11-30): 호버 기본, 차지·대쉬 클립과 날개 VFX
	StaticParts.Add(TEXT("Frame_Wing3"), Static(TEXT("/Game/Ter/Ellie/Wing/Blueprint/DA_Ellie_WingMuriel.DA_Ellie_WingMuriel")));
	StaticParts.Add(TEXT("Frame_Tail1"), Static(TEXT("/Game/Ter/Ellie/Tail/DA_Ellie_TailD.DA_Ellie_TailD")));
	// 기존 키(TerEquipmentFrame)를 유지해 번역을 잃지 않는다.
	Descriptions.Add(TEXT("Frame_Wing1"), NSLOCTEXT("TerEquipmentFrame", "Frame_Wing1", "경첩을 활용하여 무기를 콤팩트하게 수납 가능한 전투용 날개"));
	Descriptions.Add(TEXT("Frame_Wing2"), NSLOCTEXT("TerEquipmentFrame", "Frame_Wing2", "부스터가 달려서 신속한 이동이 가능한 이동용 날개"));
	Descriptions.Add(TEXT("Frame_Wing3"), NSLOCTEXT("TerEquipmentFrame", "Frame_Wing3", "공중에 떠 있는 칼날 깃이 차지와 대쉬에 맞춰 펼쳐지는 날개"));
	Descriptions.Add(TEXT("Frame_Tail1"), NSLOCTEXT("TerEquipmentFrame", "Frame_Tail1", "자동화된 자세 제어가 가능한 꼬리"));
	Descriptions.Add(TEXT("Appearance_Arm_Robo"), NSLOCTEXT("TerEquipmentAppearance", "Appearance_Arm_Robo", "가죽 케이블과 각인이 새겨진 기계 의수"));
}

bool UTerGameplayAbility_EquipmentAppearance::ValidateEquipmentData(FName ItemRowName, FGameplayTag SetTag, FString& OutError) const
{
	if (!ItemRowName.IsNone() && !SkeletalParts.Contains(ItemRowName) && !StaticParts.Contains(ItemRowName))
	{
		OutError = FString::Printf(TEXT("Appearance: no appearance part for item row %s"), *ItemRowName.ToString());
		return false;
	}
	return true;
}

void UTerGameplayAbility_EquipmentAppearance::GetEquipmentInfoRows(FName ItemRowName, FGameplayTag SetTag, TArray<FTerItemInfoRow>& OutRows) const
{
	if (const FText* Text = Descriptions.Find(ItemRowName))
	{
		// a plain line in the general effects (not bUseDescription: that goes to the special effects)
		FTerItemInfoRow& Row = OutRows.AddDefaulted_GetRef();
		Row.Label = *Text;
	}
}

USkeletalMeshComponent* UTerGameplayAbility_EquipmentAppearance::FindComponent(const FName ComponentName) const
{
	const AActor* Avatar = GetScriptAvatar();
	if (!Avatar)
	{
		return nullptr;
	}
	TArray<USkeletalMeshComponent*> Meshes;
	Avatar->GetComponents(Meshes);
	for (USkeletalMeshComponent* Mesh : Meshes)
	{
		if (Mesh->GetFName() == ComponentName)
		{
			return Mesh;
		}
	}
	return nullptr;
}

bool UTerGameplayAbility_EquipmentAppearance::StartScript(const FName ItemRowName, FGameplayTag SetTag)
{
	if (const FTerAppearanceSkeletalPart* Part = SkeletalParts.Find(ItemRowName))
	{
		return StartSkeletal(ItemRowName, *Part);
	}
	if (const TSoftObjectPtr<UTerBodyPartDefinition>* Definition = StaticParts.Find(ItemRowName))
	{
		return StartStatic(ItemRowName, *Definition);
	}
	UE_LOG(LogTer, Warning, TEXT("EquipmentAppearance: %s (no appearance part for this item row)"), *ItemRowName.ToString());
	return false;
}

bool UTerGameplayAbility_EquipmentAppearance::StartSkeletal(const FName ItemRowName, const FTerAppearanceSkeletalPart& Part)
{
	USkeletalMeshComponent* Component = FindComponent(Part.ComponentName);
	// no Mesh = the character BP's own mesh for this component (the component template), so a default item restores it
	// after another item swapped it and follows what the rig loop put there (or cleared); a different mesh loads here once
	USkeletalMesh* Mesh = nullptr;
	if (Part.Mesh.IsNull())
	{
		const USkeletalMeshComponent* Template = Component ? Cast<USkeletalMeshComponent>(Component->GetArchetype()) : nullptr;
		Mesh = Template ? Template->GetSkeletalMeshAsset() : nullptr;
		if (Component && !Mesh)
		{
			UE_LOG(LogTer, Warning, TEXT("EquipmentAppearance: %s (%s has no mesh in the character BP: shows nothing)"),
				*ItemRowName.ToString(), *Part.ComponentName.ToString());
		}
	}
	else
	{
		Mesh = Part.Mesh.LoadSynchronous();
	}
	if (!Component || (!Part.Mesh.IsNull() && !Mesh))
	{
		UE_LOG(LogTer, Warning, TEXT("EquipmentAppearance: %s (%s)"), *ItemRowName.ToString(),
			!Component ? *FString::Printf(TEXT("avatar has no skeletal mesh component %s"), *Part.ComponentName.ToString())
				: *FString::Printf(TEXT("cannot load %s"), *Part.Mesh.ToString()));
		return false;
	}
	if (Mesh && Component->GetSkeletalMeshAsset() != Mesh)
	{
		Component->SetSkeletalMeshAsset(Mesh);
	}
	Component->SetHiddenInGame(false);
	AppliedComponent = Component;
	AppliedMesh = Component->GetSkeletalMeshAsset();
	bAppliedHideWhenRemoved = Part.bHideWhenRemoved;
	return true;
}

bool UTerGameplayAbility_EquipmentAppearance::StartStatic(const FName ItemRowName, const TSoftObjectPtr<UTerBodyPartDefinition>& Definition)
{
	const AActor* Avatar = GetScriptAvatar();
	UTerBodyPartComponent* Parts = Avatar ? Avatar->FindComponentByClass<UTerBodyPartComponent>() : nullptr;
	// the point is the slot the item sits in (Static.<Point>), so a Static.Common item follows the cell it was put in
	const UTerEquipmentInstance* Instance = Cast<UTerEquipmentInstance>(GetCurrentSourceObject());
	const FName Point = Instance ? TerEquipmentSlotTags::GetStaticPointName(Instance->GetEquipmentSlot().SlotType) : NAME_None;
	if (!Parts || Point.IsNone())
	{
		UE_LOG(LogTer, Warning, TEXT("EquipmentAppearance: %s (%s)"), *ItemRowName.ToString(),
			!Parts ? TEXT("avatar has no TerBodyPartComponent") : TEXT("not equipped in a static point slot"));
		return false;
	}
	Parts->SetPart(Point, Definition);
	AppliedParts = Parts;
	AppliedStatic = {Point, Definition};
	return true;
}

bool UTerGameplayAbility_EquipmentAppearance::IsDeadStop() const
{
	const UAbilitySystemComponent* ASC = GetScriptASC();
	return ASC && ASC->HasMatchingGameplayTag(TerCombatGameplayTags::State_Dead);
}

void UTerGameplayAbility_EquipmentAppearance::StopScript()
{
	USkeletalMeshComponent* Component = AppliedComponent.Get();
	const USkeletalMesh* Mesh = AppliedMesh.Get();
	const bool bHide = bAppliedHideWhenRemoved;
	UTerBodyPartComponent* Parts = AppliedParts.Get();
	const FTerBodyPartSlot Mine = AppliedStatic;
	AppliedComponent.Reset();
	AppliedMesh.Reset();
	bAppliedHideWhenRemoved = false;
	AppliedParts.Reset();
	AppliedStatic = FTerBodyPartSlot();
	// death: keep the look on the fallen body (a new pawn restarts the script through OnAvatarSet)
	if (IsDeadStop())
	{
		return;
	}
	// restore only what this script still owns: another item may already have been applied to the same part
	if (Component && bHide && Component->GetSkeletalMeshAsset() == Mesh)
	{
		Component->SetHiddenInGame(true);
	}
	if (Parts && !Mine.Slot.IsNone() && Parts->GetPartDefinition(Mine.Slot) == Mine.Definition)
	{
		Parts->ClearPart(Mine.Slot);
	}
}
