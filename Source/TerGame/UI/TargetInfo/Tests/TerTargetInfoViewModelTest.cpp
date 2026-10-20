#include "Misc/AutomationTest.h"
#include "AbilitySystem/TerCharacterAttributeSet.h"
#include "AbilitySystemComponent.h"
#include "AI/Combat/TerAIHurtboxComponent.h"
#include "Boss/TerBossArmorComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "UI/Viewmodel/TerArmorInfoViewModel.h"
#include "UI/Viewmodel/TerTargetInfoViewModel.h"

#if WITH_DEV_AUTOMATION_TESTS
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTerTargetInfoViewModelTest, "Ter.UI.TargetInfo.ViewModel",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FTerTargetInfoViewModelTest::RunTest(const FString& Parameters)
{
    UWorld* World = UWorld::CreateWorld(EWorldType::Game, false);
    AActor* Actor = World->SpawnActor<AActor>();
    UAIHurtboxComponent* ArmBox = NewObject<UAIHurtboxComponent>(Actor, TEXT("ArmBox"));
    ArmBox->SetBoxExtent(FVector(10.0));
    ArmBox->SetWorldLocation(FVector(100.0, 0.0, 0.0));
    ArmBox->RegisterComponent();
    UStaticMeshComponent* BodyMesh = NewObject<UStaticMeshComponent>(Actor, TEXT("BodyMesh"));
    BodyMesh->RegisterComponent();

    // R5: 체력 원천은 ASC 컴포넌트만 붙은 일반 Actor(인터페이스 미구현)다.
    UAbilitySystemComponent* AbilitySystem = NewObject<UAbilitySystemComponent>(Actor);
    AbilitySystem->RegisterComponent();
    AbilitySystem->InitAbilityActorInfo(Actor, Actor);
    AbilitySystem->InitStats(UTerCharacterAttributeSet::StaticClass(), nullptr);
    AbilitySystem->SetNumericAttributeBase(UTerCharacterAttributeSet::GetMaxHealthAttribute(), 120.0f);
    AbilitySystem->SetNumericAttributeBase(UTerCharacterAttributeSet::GetHealthAttribute(), 30.0f);

    UBossArmorComponent* Armor = NewObject<UBossArmorComponent>(Actor);
    FBossArmorEntryDefinition Arm;
    Arm.EntryId = TEXT("Arm");
    Arm.DisplayName = FText::FromString(TEXT("Left Arm"));
    Arm.MaxArmor = 60.0f;
    Arm.HurtBoxes = { ArmBox->GetFName() };
    FBossArmorEntryDefinition Body;
    Body.EntryId = TEXT("Body");
    Body.MaxArmor = 20.0f;
    FBossArmorEntryDefinition Broken;
    Broken.EntryId = TEXT("Broken");
    Broken.MaxArmor = 10.0f;
    Broken.HurtBoxes = { TEXT("MissingBox") };
    Armor->ArmorEntries = { Arm, Body, Broken };
    // 초기 RestoreArmor + 마지막 전체 복구에서 한 번씩.
    AddExpectedMessagePlain(TEXT("cannot resolve HurtBox name 'MissingBox'"), ELogVerbosity::Error,
        EAutomationExpectedMessageFlags::Contains, 2);
    Armor->RestoreArmor();

    UTerTargetInfoViewModel* Target = NewObject<UTerTargetInfoViewModel>();
    Target->Initialize(Actor, Armor, FText::FromString(TEXT("Crunch")), { BodyMesh });

    // 조립 시점 값: 이름, 체력, 유효 엔트리만 ArmorVM, EntryId 짝, 게이지 값. 쉴드 호환 멤버는 비어 있다(D12).
    TestTrue(TEXT("Display name is assigned"), Target->DisplayName.EqualTo(FText::FromString(TEXT("Crunch"))));
    TestEqual(TEXT("Health is assigned"), Target->Health, 30.0f);
    TestEqual(TEXT("Max health is assigned"), Target->MaxHealth, 120.0f);
    TestEqual(TEXT("Target actor resolves"), Target->GetTargetActor(), Actor);
    if (TestEqual(TEXT("Invalid entries are excluded"), Target->ArmorViewModels.Num(), 2))
    {
        const UTerArmorInfoViewModel* ArmVM = Target->ArmorViewModels[0];
        TestEqual(TEXT("Armor VM keeps EntryId"), ArmVM->EntryId, FName(TEXT("Arm")));
        TestTrue(TEXT("Armor VM uses entry DisplayName"), ArmVM->DisplayName.EqualTo(Arm.DisplayName));
        TestEqual(TEXT("Armor VM current gauge"), ArmVM->CurrentArmor, 60.0f);
        TestEqual(TEXT("Armor VM max gauge"), ArmVM->MaxArmor, 60.0f);
        TestEqual(TEXT("Armor VM ratio"), ArmVM->Ratio, 1.0f);
        TestFalse(TEXT("Full gauge is not depleted"), ArmVM->bDepleted);
        TestEqual(TEXT("Deprecated shield icons stay empty"), ArmVM->Shields.Num(), 0);
        TestEqual(TEXT("Global entry pairs by EntryId"), Target->ArmorViewModels[1]->EntryId, FName(TEXT("Body")));
    }
    TestEqual(TEXT("Deprecated skill count stays zero"), Target->SkillShieldCount, 0);
    TestEqual(TEXT("Deprecated hard count stays zero"), Target->HardShieldCount, 0);
    TestEqual(TEXT("Deprecated weak count stays zero"), Target->WeakShieldCount, 0);

    // R5: 체력은 VM이 ASC를 직접 구독한다. 같은 값은 통지하지 않는다.
    int32 HealthNotifications = 0;
    Target->AddFieldValueChangedDelegate(UTerTargetInfoViewModel::FFieldNotificationClassDescriptor::Health,
        INotifyFieldValueChanged::FFieldValueChangedDelegate::CreateLambda(
            [&HealthNotifications](UObject*, UE::FieldNotification::FFieldId) { ++HealthNotifications; }));
    UTerTargetInfoViewModel* Reused = UTerTargetInfoViewModel::CreateFromActor(
        GetTransientPackage(), Actor, FText::FromString(TEXT("Crunch")), {});
    AbilitySystem->SetNumericAttributeBase(UTerCharacterAttributeSet::GetHealthAttribute(), 20.0f);
    AbilitySystem->SetNumericAttributeBase(UTerCharacterAttributeSet::GetHealthAttribute(), 20.0f);
    TestEqual(TEXT("ASC health change reaches the VM"), Target->Health, 20.0f);
    TestTrue(TEXT("ASC health updates the health ratio"),
        FMath::IsNearlyEqual(Target->HealthPercent, Target->Health / Target->MaxHealth));
    TestEqual(TEXT("ASC health change notifies once"), HealthNotifications, 1);
    TestEqual(TEXT("Every live VM receives ASC health"), Reused ? Reused->Health : -1.0f, 20.0f);
    AbilitySystem->SetNumericAttributeBase(UTerCharacterAttributeSet::GetMaxHealthAttribute(), 200.0f);
    TestEqual(TEXT("ASC max health change reaches the VM"), Target->MaxHealth, 200.0f);
    TestTrue(TEXT("Max health change updates the health ratio"),
        FMath::IsNearlyEqual(Target->HealthPercent, 0.1f));

    // 조립 헬퍼: ASC와 장갑 컴포넌트를 Actor에서 찾는다. 둘 다 없는 Actor도 기본값으로 만든다.
    if (TestNotNull(TEXT("Helper creates a VM"), Reused))
    {
        TestEqual(TEXT("Helper finds the armor component"), Reused->ArmorViewModels.Num(), 2);
        TestEqual(TEXT("Helper reads ASC max health"), Reused->MaxHealth, 200.0f);
    }
    AActor* Plain = World->SpawnActor<AActor>();
    UTerTargetInfoViewModel* PlainVM = UTerTargetInfoViewModel::CreateFromActor(
        GetTransientPackage(), Plain, FText::GetEmpty(), {});
    if (TestNotNull(TEXT("Helper handles an actor without ASC or armor"), PlainVM))
    {
        TestEqual(TEXT("No ASC keeps default health"), PlainVM->Health, 0.0f);
        TestEqual(TEXT("No ASC keeps default max health"), PlainVM->MaxHealth, 1.0f);
        TestEqual(TEXT("No ASC keeps zero health ratio"), PlainVM->HealthPercent, 0.0f);
        TestEqual(TEXT("No armor means no armor VMs"), PlainVM->ArmorViewModels.Num(), 0);
    }

    // 재초기화하면 이전 ASC 구독이 풀린다.
    if (Reused)
    {
        Reused->Initialize(Plain, nullptr, FText::GetEmpty(), {});
        AbilitySystem->SetNumericAttributeBase(UTerCharacterAttributeSet::GetHealthAttribute(), 10.0f);
        TestEqual(TEXT("Rebound VM ignores the old ASC"), Reused->Health, 0.0f);
        TestEqual(TEXT("Bound VM still follows the ASC"), Target->Health, 10.0f);
    }

    // 직접 호출 시 클램프는 유지한다.
    Target->SetHealth(500.0f, 0.0f);
    TestEqual(TEXT("Max health clamps to one"), Target->MaxHealth, 1.0f);
    TestEqual(TEXT("Health clamps to max"), Target->Health, 1.0f);

    // R5: LockOn 계산기가 쓰는 장갑 컴포넌트의 해석 결과.
    FBossArmorEntryRuntimeView ArmView;
    if (TestTrue(TEXT("Part entry exposes runtime view"), Armor->GetArmorEntryRuntimeView(TEXT("Arm"), ArmView)))
    {
        TestFalse(TEXT("Part entry is not global"), ArmView.bGlobal);
        TestTrue(TEXT("Part entry exposes resolved HurtBox"),
            ArmView.HurtBoxes.Num() == 1 && ArmView.HurtBoxes[0].Get() == ArmBox);
    }
    FBossArmorEntryRuntimeView BodyView;
    TestTrue(TEXT("Global entry is global"), Armor->GetArmorEntryRuntimeView(TEXT("Body"), BodyView) && BodyView.bGlobal);
    FBossArmorEntryRuntimeView BrokenView;
    TestFalse(TEXT("Invalid entry has no runtime view"), Armor->GetArmorEntryRuntimeView(TEXT("Broken"), BrokenView));

    // 바운드: 전체 = 추적 메시, 부위 = 연결 HurtBox, 전역 = 전체.
    FVector Min, Max;
    const bool bPart = Target->ArmorViewModels.IsValidIndex(0) && Target->ArmorViewModels[0]->GetWorldBounds(Min, Max);
    TestTrue(TEXT("Part bounds resolve"), bPart);
    if (bPart)
    {
        TestTrue(TEXT("Part bounds center on the HurtBox"), ((Min + Max) * 0.5).Equals(FVector(100.0, 0.0, 0.0), 1.0));
        TestTrue(TEXT("Part bounds use HurtBox extent"), ((Max - Min) * 0.5).Equals(FVector(10.0), 1.0));
    }
    FVector WholeMin, WholeMax, GlobalMin, GlobalMax;
    const bool bWhole = Target->GetWorldBounds(WholeMin, WholeMax);
    const bool bGlobal = Target->ArmorViewModels.IsValidIndex(1)
        && Target->ArmorViewModels[1]->GetWorldBounds(GlobalMin, GlobalMax);
    TestEqual(TEXT("Global bounds follow whole bounds result"), bGlobal, bWhole);
    if (bWhole && bGlobal)
    {
        TestTrue(TEXT("Global bounds equal whole bounds"), GlobalMin.Equals(WholeMin) && GlobalMax.Equals(WholeMax));
    }

    // R3/R1: 장갑 이벤트로 살아 있는 VM 전부가 게이지를 실시간 갱신한다.
    UTerTargetInfoViewModel* Second = NewObject<UTerTargetInfoViewModel>();
    Second->Initialize(Actor, Armor, FText::FromString(TEXT("Crunch")), { BodyMesh });
    if (Target->ArmorViewModels.Num() == 2 && Second->ArmorViewModels.Num() == 2)
    {
        UTerArmorInfoViewModel* ArmVM = Target->ArmorViewModels[0];
        UTerArmorInfoViewModel* BodyVM = Target->ArmorViewModels[1];
        int32 RatioNotifications = 0;
        ArmVM->AddFieldValueChangedDelegate(UTerArmorInfoViewModel::FFieldNotificationClassDescriptor::Ratio,
            INotifyFieldValueChanged::FFieldValueChangedDelegate::CreateLambda(
                [&RatioNotifications](UObject*, UE::FieldNotification::FFieldId) { ++RatioNotifications; }));
        int32 DepletedNotifications = 0;
        BodyVM->AddFieldValueChangedDelegate(UTerArmorInfoViewModel::FFieldNotificationClassDescriptor::bDepleted,
            INotifyFieldValueChanged::FFieldValueChangedDelegate::CreateLambda(
                [&DepletedNotifications](UObject*, UE::FieldNotification::FFieldId) { ++DepletedNotifications; }));

        // 부위 피격 30: 부위 60→30, 전역 20→0.
        Armor->ResolveArmorHit(ArmBox, 30.0f);
        TestEqual(TEXT("Part VM current follows the gauge"), ArmVM->CurrentArmor, 30.0f);
        TestEqual(TEXT("Part VM ratio follows the gauge"), ArmVM->Ratio, 0.5f);
        TestEqual(TEXT("Ratio change notifies once"), RatioNotifications, 1);
        TestEqual(TEXT("Global VM reaches zero"), BodyVM->CurrentArmor, 0.0f);
        TestTrue(TEXT("Global VM is depleted"), BodyVM->bDepleted);
        TestEqual(TEXT("Depletion notifies once"), DepletedNotifications, 1);
        TestEqual(TEXT("Second live VM receives the same update"),
            Second->ArmorViewModels[0]->CurrentArmor, ArmVM->CurrentArmor);
        TestEqual(TEXT("Deprecated shield icons stay empty after updates"), ArmVM->Shields.Num(), 0);

        // 이미 0인 전역에 다시 피격: 값이 같으면 통지 없음.
        Armor->ResolveArmorHit(nullptr, 5.0f);
        TestEqual(TEXT("Unchanged gauge does not notify again"), DepletedNotifications, 1);

        // 복구.
        Armor->RestoreArmorEntry(TEXT("Arm"));
        TestEqual(TEXT("Entry restore refills the part VM"), ArmVM->CurrentArmor, 60.0f);
        TestEqual(TEXT("Entry restore keeps global VM empty"), BodyVM->CurrentArmor, 0.0f);
        Armor->RestoreArmor();
        TestFalse(TEXT("Full restore clears global depletion"), BodyVM->bDepleted);
        TestEqual(TEXT("Full restore refills global VM"), BodyVM->Ratio, 1.0f);
    }

    World->DestroyWorld(false);
    return true;
}
#endif
