#include "UI/Viewmodel/TerTargetInfoViewModel.h"
#include "Combat/TerCombatGameplayTags.h"

#include "AbilitySystem/TerCharacterAttributeSet.h"
#include "AbilitySystemComponent.h"
#include "AbilitySystemGlobals.h"
#include "Boss/TerBossArmorComponent.h"
#include "Components/MeshComponent.h"
#include "GameFramework/Character.h"
#include "Player/Component/TerLockOnComponent.h"
#include "UI/Viewmodel/TerArmorInfoViewModel.h"

FText UTerTargetInfoViewModel::GetHealthText() const
{
    return FText::Format(NSLOCTEXT("TerTargetInfo", "Health", "{0} / {1}"),
        FText::AsNumber(Health), FText::AsNumber(MaxHealth));
}

FText UTerTargetInfoViewModel::GetMarkerSummary() const
{
    return FText::Format(NSLOCTEXT("TerTargetInfo", "NameAndHealth", "{0}  HP {1} / {2}"),
        DisplayName, FText::AsNumber(Health), FText::AsNumber(MaxHealth));
}

FText UTerTargetInfoViewModel::GetShieldSummary() const
{
    return FText::Format(NSLOCTEXT("TerTargetInfo", "ShieldSummary", "S{0} H{1} W{2}"),
        FText::AsNumber(SkillShieldCount), FText::AsNumber(HardShieldCount),
        FText::AsNumber(WeakShieldCount));
}

void UTerTargetInfoViewModel::SetSelectedArmorEntryId(FName EntryId)
{
    UE_MVVM_SET_PROPERTY_VALUE(SelectedArmorEntryId, EntryId);
}

UTerTargetInfoViewModel* UTerTargetInfoViewModel::CreateFromActor(
    UObject* Outer,
    AActor* Target,
    const FText& NewDisplayName,
    const TArray<FComponentReference>& MeshReferences)
{
    if (!Outer || !Target)
    {
        return nullptr;
    }

    TArray<UMeshComponent*> Meshes;
    for (const FComponentReference& Reference : MeshReferences)
    {
        if (UMeshComponent* Mesh = Cast<UMeshComponent>(Reference.GetComponent(Target)))
        {
            Meshes.AddUnique(Mesh);
        }
    }
    if (Meshes.IsEmpty())
    {
        if (const ACharacter* Character = Cast<ACharacter>(Target))
        {
            Meshes.Add(Character->GetMesh());
        }
    }

    UTerTargetInfoViewModel* ViewModel = NewObject<UTerTargetInfoViewModel>(Outer);
    ViewModel->Initialize(Target, Target->FindComponentByClass<UBossArmorComponent>(),
        NewDisplayName, Meshes);
    return ViewModel;
}

void UTerTargetInfoViewModel::Initialize(AActor* Target, UBossArmorComponent* Armor,
    const FText& NewDisplayName, const TArray<UMeshComponent*>& Meshes)
{
    UnbindHealthSource();
    if (UBossArmorComponent* PreviousArmor = ArmorComponent.Get())
    {
        PreviousArmor->OnArmorEntryChanged.RemoveDynamic(this, &ThisClass::HandleArmorEntryChanged);
    }
    TargetActor = Target;
    FGameplayTag Rank;
    if (const UAbilitySystemComponent* Source = UAbilitySystemGlobals::GetAbilitySystemComponentFromActor(Target))
    {
        for (const FGameplayTag& Candidate : {TerCombatGameplayTags::Character_Type_Enemy_Boss.GetTag(),
            TerCombatGameplayTags::Character_Type_Enemy_Elite.GetTag(),
            TerCombatGameplayTags::Character_Type_Enemy_Normal.GetTag()})
        {
            if (Source->HasMatchingGameplayTag(Candidate))
            {
                Rank = Candidate;
                break;
            }
        }
    }
    UE_MVVM_SET_PROPERTY_VALUE(TargetRankTag, Rank);
    ArmorComponent = Armor;
    if (Armor)
    {
        Armor->OnArmorEntryChanged.AddUniqueDynamic(this, &ThisClass::HandleArmorEntryChanged);
    }
    TrackedMeshes.Reset(Meshes.Num());
    for (UMeshComponent* Mesh : Meshes)
    {
        TrackedMeshes.Add(Mesh);
    }
    SetDisplayName(NewDisplayName);
    BindHealthSource(Target);
    RebuildArmorList();
}

void UTerTargetInfoViewModel::BindHealthSource(AActor* Target)
{
    // 인터페이스 구현 Actor와 ASC 컴포넌트만 붙은 Actor를 모두 지원한다.
    UAbilitySystemComponent* AbilitySystem =
        UAbilitySystemGlobals::GetAbilitySystemComponentFromActor(Target);
    if (!AbilitySystem
        || !AbilitySystem->HasAttributeSetForAttribute(UTerCharacterAttributeSet::GetHealthAttribute())
        || !AbilitySystem->HasAttributeSetForAttribute(UTerCharacterAttributeSet::GetMaxHealthAttribute()))
    {
        SetHealth(0.0f, 1.0f);
        return;
    }

    AbilitySystemComponent = AbilitySystem;
    HealthChangedHandle = AbilitySystem->GetGameplayAttributeValueChangeDelegate(
        UTerCharacterAttributeSet::GetHealthAttribute()).AddUObject(
            this, &ThisClass::HandleHealthAttributeChanged);
    MaxHealthChangedHandle = AbilitySystem->GetGameplayAttributeValueChangeDelegate(
        UTerCharacterAttributeSet::GetMaxHealthAttribute()).AddUObject(
            this, &ThisClass::HandleHealthAttributeChanged);
    SetHealth(
        AbilitySystem->GetNumericAttribute(UTerCharacterAttributeSet::GetHealthAttribute()),
        AbilitySystem->GetNumericAttribute(UTerCharacterAttributeSet::GetMaxHealthAttribute()));
}

void UTerTargetInfoViewModel::UnbindHealthSource()
{
    if (UAbilitySystemComponent* AbilitySystem = AbilitySystemComponent.Get())
    {
        AbilitySystem->GetGameplayAttributeValueChangeDelegate(
            UTerCharacterAttributeSet::GetHealthAttribute()).Remove(HealthChangedHandle);
        AbilitySystem->GetGameplayAttributeValueChangeDelegate(
            UTerCharacterAttributeSet::GetMaxHealthAttribute()).Remove(MaxHealthChangedHandle);
    }
    HealthChangedHandle.Reset();
    MaxHealthChangedHandle.Reset();
    AbilitySystemComponent.Reset();
}

void UTerTargetInfoViewModel::HandleHealthAttributeChanged(const FOnAttributeChangeData& Data)
{
    (void)Data;
    if (const UAbilitySystemComponent* AbilitySystem = AbilitySystemComponent.Get())
    {
        SetHealth(
            AbilitySystem->GetNumericAttribute(UTerCharacterAttributeSet::GetHealthAttribute()),
            AbilitySystem->GetNumericAttribute(UTerCharacterAttributeSet::GetMaxHealthAttribute()));
    }
}

void UTerTargetInfoViewModel::SetDisplayName(const FText& NewName)
{
    if (!DisplayName.EqualTo(NewName))
    {
        DisplayName = NewName;
        UE_MVVM_BROADCAST_FIELD_VALUE_CHANGED(DisplayName);
        UE_MVVM_BROADCAST_FIELD_VALUE_CHANGED(GetMarkerSummary);
        OnInfoChanged.Broadcast();
    }
}

void UTerTargetInfoViewModel::SetHealth(float NewHealth, float NewMaxHealth)
{
    const float SafeMaxHealth = FMath::Max(1.0f, NewMaxHealth);
    const float SafeHealth = FMath::Clamp(NewHealth, 0.0f, SafeMaxHealth);
    const bool bChanged = !FMath::IsNearlyEqual(MaxHealth, SafeMaxHealth)
        || !FMath::IsNearlyEqual(Health, SafeHealth);
    UE_MVVM_SET_PROPERTY_VALUE(MaxHealth, SafeMaxHealth);
    UE_MVVM_SET_PROPERTY_VALUE(Health, SafeHealth);
    UE_MVVM_SET_PROPERTY_VALUE(HealthPercent, SafeHealth / SafeMaxHealth);
    if (bChanged)
    {
        UE_MVVM_BROADCAST_FIELD_VALUE_CHANGED(GetHealthText);
        UE_MVVM_BROADCAST_FIELD_VALUE_CHANGED(GetMarkerSummary);
        OnInfoChanged.Broadcast();
    }
}

void UTerTargetInfoViewModel::RebuildArmorList()
{
    ArmorViewModels.Reset();
    if (UBossArmorComponent* Armor = ArmorComponent.Get())
    {
        for (const FBossArmorEntryState& State : Armor->GetArmorEntryStates())
        {
            if (!State.bValid)
            {
                continue;
            }
            UTerArmorInfoViewModel* ArmorViewModel = NewObject<UTerArmorInfoViewModel>(this);
            ArmorViewModel->Initialize(this, State);
            ArmorViewModels.Add(ArmorViewModel);
        }
    }
    UE_MVVM_BROADCAST_FIELD_VALUE_CHANGED(ArmorViewModels);
    RefreshShieldCounts();
    RefreshTotalArmor();
    OnArmorListChanged.Broadcast();
}

void UTerTargetInfoViewModel::HandleArmorEntryChanged(
    const FName EntryId, const float CurrentArmor, const float MaxArmor)
{

    UBossArmorComponent* Armor = ArmorComponent.Get();
    if (!Armor)
    {
        return;
    }

    UTerArmorInfoViewModel* MatchingViewModel = nullptr;
    for (UTerArmorInfoViewModel* ArmorViewModel : ArmorViewModels)
    {
        if (ArmorViewModel && ArmorViewModel->EntryId == EntryId)
        {
            MatchingViewModel = ArmorViewModel;
            break;
        }
    }
    if (!MatchingViewModel)
    {
        return;
    }

    FBossArmorEntryState State;
    if (!Armor->GetArmorEntryState(EntryId, State) || !State.bValid)
    {
        return;
    }

    State.CurrentArmor = CurrentArmor;
    State.MaxArmor = MaxArmor;
    MatchingViewModel->SetArmorData(State);
    const bool bTotalChanged = RefreshTotalArmor();
    if (RefreshShieldCounts() || bTotalChanged)
    {
        OnInfoChanged.Broadcast();
    }
}

bool UTerTargetInfoViewModel::RefreshTotalArmor()
{
    float Current = 0.0f;
    float Maximum = 0.0f;
    for (const UTerArmorInfoViewModel* Armor : ArmorViewModels)
    {
        Current += Armor->CurrentArmor;
        Maximum += Armor->MaxArmor;
    }
    const float Percent = Maximum > 0.0f ? FMath::Clamp(Current / Maximum, 0.0f, 1.0f) : 0.0f;
    const bool bCurrentChanged = UE_MVVM_SET_PROPERTY_VALUE(TotalArmor, Current);
    const bool bMaxChanged = UE_MVVM_SET_PROPERTY_VALUE(MaxTotalArmor, Maximum);
    const bool bPercentChanged = UE_MVVM_SET_PROPERTY_VALUE(TotalArmorPercent, Percent);
    return bCurrentChanged || bMaxChanged || bPercentChanged;
}

bool UTerTargetInfoViewModel::GetWorldBounds(FVector& Min, FVector& Max)
{
    return UTerLockOnComponent::CalculateTargetWorldBounds(
        TargetActor.Get(), TrackedMeshes, Min, Max);
}

bool UTerTargetInfoViewModel::RefreshShieldCounts()
{
    int32 Skill = 0;
    int32 Hard = 0;
    int32 Weak = 0;
    for (const UTerArmorInfoViewModel* Armor : ArmorViewModels)
    {
        if (!Armor) continue;
        for (const UTerArmorShieldViewModel* Shield : Armor->Shields)
        {
            if (!Shield || Shield->bBroken) continue;
            if (Shield->ArmorType == ETerArmorShieldType::SkillShield) ++Skill;
            else if (Shield->ArmorType == ETerArmorShieldType::HardShield) ++Hard;
            else if (Shield->ArmorType == ETerArmorShieldType::WeakShield) ++Weak;
        }
    }
    const bool bChanged = SkillShieldCount != Skill
        || HardShieldCount != Hard
        || WeakShieldCount != Weak;
    UE_MVVM_SET_PROPERTY_VALUE(SkillShieldCount, Skill);
    UE_MVVM_SET_PROPERTY_VALUE(HardShieldCount, Hard);
    UE_MVVM_SET_PROPERTY_VALUE(WeakShieldCount, Weak);
    return bChanged;
}

void UTerTargetInfoViewModel::BeginDestroy()
{
    UnbindHealthSource();
    if (UBossArmorComponent* Armor = ArmorComponent.Get())
    {
        Armor->OnArmorEntryChanged.RemoveDynamic(this, &ThisClass::HandleArmorEntryChanged);
    }
    Super::BeginDestroy();
}
