#include "UI/Viewmodel/TerSkillDetailViewModel.h"

#include "GameplayEffect.h"
#include "Skill/TerSkillDefinition.h"

void UTerSkillDetailViewModel::SetSkill(const UTerSkillDefinition* Definition, const ETerSkillNodeState InState,
    const FLinearColor& InIconTint, const bool bInAffordable, const FText& InButtonText, const FText& InPriceText)
{
    const bool bValid = Definition != nullptr;
    UE_MVVM_SET_PROPERTY_VALUE(bHasSkill, bValid);
    UE_MVVM_SET_PROPERTY_VALUE(SkillTag, bValid ? Definition->SkillTag : FGameplayTag());
    UE_MVVM_SET_PROPERTY_VALUE(Icon, bValid ? Definition->Icon : TSoftObjectPtr<UTexture2D>());
    UE_MVVM_SET_PROPERTY_VALUE(IconTint, InIconTint);
    SetTextField(DisplayName, bValid ? Definition->DisplayName : FText::GetEmpty(),
        FFieldNotificationClassDescriptor::DisplayName);
    SetTextField(Description, bValid ? Definition->GetFormattedDescription() : FText::GetEmpty(),
        FFieldNotificationClassDescriptor::Description);
    SetTextField(KeyHintText, bValid ? Definition->KeyHintText : FText::GetEmpty(),
        FFieldNotificationClassDescriptor::KeyHintText);
    UE_MVVM_SET_PROPERTY_VALUE(State, InState);
    UE_MVVM_SET_PROPERTY_VALUE(Price, bValid ? Definition->Price : 0);
    UE_MVVM_SET_PROPERTY_VALUE(bShowPrice, bValid && InState != ETerSkillNodeState::Learned);
    UE_MVVM_SET_PROPERTY_VALUE(bAffordable, bInAffordable);
    SetTextField(PriceText, InPriceText, FFieldNotificationClassDescriptor::PriceText);
    SetTextField(ButtonText, InButtonText, FFieldNotificationClassDescriptor::ButtonText);
    UE_MVVM_SET_PROPERTY_VALUE(bCanLearn, bValid && Definition->EffectClass
        && InState == ETerSkillNodeState::Available && bInAffordable);
}

void UTerSkillDetailViewModel::SetHoldProgress(const float InProgress)
{
    UE_MVVM_SET_PROPERTY_VALUE(HoldProgress, FMath::Clamp(InProgress, 0.0f, 1.0f));
}

void UTerSkillDetailViewModel::SetTextField(FText& Field, const FText& Value, const UE::FieldNotification::FFieldId& FieldId)
{
    // --- FText는 같은 값 비교 연산자가 없어 문자열로 비교한다.
    if (!Field.EqualTo(Value))
    {
        Field = Value;
        BroadcastFieldValueChanged(FieldId);
    }
}
