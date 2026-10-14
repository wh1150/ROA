#include "Misc/AutomationTest.h"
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

    UBossArmorComponent* Armor = NewObject<UBossArmorComponent>(Actor);
    FBossArmorEntryDefinition Arm;
    Arm.EntryId = TEXT("Arm");
    Arm.DisplayName = FText::FromString(TEXT("Left Arm"));
    Arm.SpecialArmor = 1;
    Arm.StrongArmor = 2;
    Arm.WeakArmor = 3;
    Arm.HurtBoxes = { ArmBox->GetFName() };
    FBossArmorEntryDefinition Body;
    Body.EntryId = TEXT("Body");
    Body.WeakArmor = 1;
    FBossArmorEntryDefinition Broken;
    Broken.EntryId = TEXT("Broken");
    Broken.WeakArmor = 1;
    Broken.HurtBoxes = { TEXT("MissingBox") };
    Armor->ArmorEntries = { Arm, Body, Broken };
    AddExpectedMessagePlain(TEXT("cannot resolve HurtBox name 'MissingBox'"), ELogVerbosity::Error);
    Armor->RestoreArmor();

    UTerTargetInfoViewModel* Target = NewObject<UTerTargetInfoViewModel>();
    Target->Initialize(Actor, Armor, FText::FromString(TEXT("Crunch")), 30.0f, 120.0f, { BodyMesh });

    // 조립 시점 값: 이름, 체력, 유효 엔트리만 ArmorVM, EntryId 짝, 쉴드 매핑과 합계.
    TestTrue(TEXT("Display name is assigned"), Target->DisplayName.EqualTo(FText::FromString(TEXT("Crunch"))));
    TestEqual(TEXT("Health is assigned"), Target->Health, 30.0f);
    TestEqual(TEXT("Max health is assigned"), Target->MaxHealth, 120.0f);
    TestEqual(TEXT("Target actor resolves"), Target->GetTargetActor(), Actor);
    if (TestEqual(TEXT("Invalid entries are excluded"), Target->ArmorViewModels.Num(), 2))
    {
        const UTerArmorInfoViewModel* ArmVM = Target->ArmorViewModels[0];
        TestEqual(TEXT("Armor VM keeps EntryId"), ArmVM->EntryId, FName(TEXT("Arm")));
        TestTrue(TEXT("Armor VM uses entry DisplayName"), ArmVM->DisplayName.EqualTo(Arm.DisplayName));
        if (TestEqual(TEXT("Armor VM has one icon per shield"), ArmVM->Shields.Num(), 6))
        {
            TestTrue(TEXT("Special maps to SkillShield first"), ArmVM->Shields[0]->ArmorType == ETerArmorShieldType::SkillShield);
            TestTrue(TEXT("Strong maps to HardShield next"), ArmVM->Shields[1]->ArmorType == ETerArmorShieldType::HardShield
                && ArmVM->Shields[2]->ArmorType == ETerArmorShieldType::HardShield);
            TestTrue(TEXT("Weak maps to WeakShield last"), ArmVM->Shields[5]->ArmorType == ETerArmorShieldType::WeakShield);
        }
        TestEqual(TEXT("Global entry pairs by EntryId"), Target->ArmorViewModels[1]->EntryId, FName(TEXT("Body")));
    }
    TestEqual(TEXT("Skill count"), Target->SkillShieldCount, 1);
    TestEqual(TEXT("Hard count"), Target->HardShieldCount, 2);
    TestEqual(TEXT("Weak count"), Target->WeakShieldCount, 4);

    // 체력 변경은 FieldNotify와 호환 델리게이트 경로 모두에서 보인다. 같은 값은 통지하지 않는다.
    int32 HealthNotifications = 0;
    Target->AddFieldValueChangedDelegate(UTerTargetInfoViewModel::FFieldNotificationClassDescriptor::Health,
        INotifyFieldValueChanged::FFieldValueChangedDelegate::CreateLambda(
            [&HealthNotifications](UObject*, UE::FieldNotification::FFieldId) { ++HealthNotifications; }));
    Target->SetHealth(20.0f, 120.0f);
    Target->SetHealth(20.0f, 120.0f);
    TestEqual(TEXT("Health change notifies once"), HealthNotifications, 1);
    Target->SetHealth(500.0f, 0.0f);
    TestEqual(TEXT("Max health clamps to one"), Target->MaxHealth, 1.0f);
    TestEqual(TEXT("Health clamps to max"), Target->Health, 1.0f);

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

    // R3: 장갑 이벤트로 살아 있는 VM 전부가 실시간 갱신된다. 아이콘 인스턴스는 유지한다.
    UTerTargetInfoViewModel* Second = NewObject<UTerTargetInfoViewModel>();
    Second->Initialize(Actor, Armor, FText::FromString(TEXT("Crunch")), 30.0f, 120.0f, { BodyMesh });
    if (Target->ArmorViewModels.Num() == 2 && Second->ArmorViewModels.Num() == 2)
    {
        UTerArmorInfoViewModel* ArmVM = Target->ArmorViewModels[0];
        UTerArmorInfoViewModel* BodyVM = Target->ArmorViewModels[1];
        TArray<UTerArmorShieldViewModel*> Before;
        for (UTerArmorShieldViewModel* Shield : ArmVM->Shields) Before.Add(Shield);
        int32 ShieldListNotifications = 0;
        ArmVM->AddFieldValueChangedDelegate(UTerArmorInfoViewModel::FFieldNotificationClassDescriptor::Shields,
            INotifyFieldValueChanged::FFieldValueChangedDelegate::CreateLambda(
                [&ShieldListNotifications](UObject*, UE::FieldNotification::FFieldId) { ++ShieldListNotifications; }));

        // 부위 피격: Weak 1 + Strong 1. 부위와 전역만 줄고 아이콘은 같은 인스턴스가 깨진다.
        Armor->ResolveArmorHit(ArmBox, 1, 1, 0, 100.0f);
        int32 BrokenWeak = 0, BrokenHard = 0;
        for (const UTerArmorShieldViewModel* Shield : ArmVM->Shields)
        {
            if (!Shield->bBroken) continue;
            BrokenWeak += Shield->ArmorType == ETerArmorShieldType::WeakShield;
            BrokenHard += Shield->ArmorType == ETerArmorShieldType::HardShield;
        }
        TestEqual(TEXT("Hit breaks one weak icon"), BrokenWeak, 1);
        TestEqual(TEXT("Hit breaks one hard icon"), BrokenHard, 1);
        TestEqual(TEXT("Breaking keeps icon instances"), ArmVM->Shields.Num(), Before.Num());
        TestTrue(TEXT("Breaking keeps the same objects"), ArmVM->Shields[0] == Before[0]);
        TestEqual(TEXT("Breaking does not notify list change"), ShieldListNotifications, 0);
        // 부위 Weak 3→2, Strong 2→1, 전역 Weak 1→0.
        TestEqual(TEXT("Weak count excludes broken icons"), Target->WeakShieldCount, 2);
        TestEqual(TEXT("Hard count excludes broken icons"), Target->HardShieldCount, 1);
        TestEqual(TEXT("Global entry also broke"), BodyVM->Shields[0]->bBroken, true);
        TestEqual(TEXT("Second live VM receives the same update"), Second->WeakShieldCount, Target->WeakShieldCount);

        // 복구: 깨진 아이콘은 그대로 디졸브하고, 새 아이콘이 종류 순서 안에 추가된다.
        Armor->RestoreArmorEntry(TEXT("Arm"));
        TestTrue(TEXT("Restore adds icons and notifies the list"), ShieldListNotifications > 0);
        TestEqual(TEXT("Restore returns live counts"), Target->HardShieldCount, 2);
        int32 LastOrder = -1;
        bool bOrdered = true;
        for (const UTerArmorShieldViewModel* Shield : ArmVM->Shields)
        {
            const int32 Order = Shield->ArmorType == ETerArmorShieldType::SkillShield ? 0
                : Shield->ArmorType == ETerArmorShieldType::HardShield ? 1 : 2;
            bOrdered &= Order >= LastOrder;
            LastOrder = Order;
        }
        TestTrue(TEXT("Skill -> Hard -> Weak order is kept"), bOrdered);
        ArmVM->AdvanceDissolve(1.0f, 1.0f);
        TestEqual(TEXT("Dissolved broken icons are removed after restore"), ArmVM->Shields.Num(), 6);
    }

    World->DestroyWorld(false);
    return true;
}
#endif
