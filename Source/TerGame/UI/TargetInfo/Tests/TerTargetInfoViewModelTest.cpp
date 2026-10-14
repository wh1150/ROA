#include "Misc/AutomationTest.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "UI/TargetInfo/TerTargetInfoComponent.h"
#include "UI/Viewmodel/TerArmorInfoViewModel.h"
#include "UI/Viewmodel/TerTargetInfoViewModel.h"

#if WITH_DEV_AUTOMATION_TESTS
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTerTargetInfoViewModelTest, "Ter.UI.TargetInfo.ViewModel",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FTerTargetInfoViewModelTest::RunTest(const FString& Parameters)
{
    UWorld* World = UWorld::CreateWorld(EWorldType::Game, false);
    AActor* Actor = World->SpawnActor<AActor>();
    UTerTargetInfoComponent* Info = NewObject<UTerTargetInfoComponent>(Actor);

    // 컴포넌트가 VM을 하나만 소유하고 원천 Actor를 조회할 수 있다.
    UTerTargetInfoViewModel* Target = Info->GetTargetViewModel();
    TestNotNull(TEXT("Component creates target view model"), Target);
    TestEqual(TEXT("Component keeps one target view model"), Info->GetTargetViewModel(), Target);
    TestEqual(TEXT("Target view model resolves target actor"), Target->GetTargetActor(), Actor);

    // 기존 setter가 VM 값과 변경 통지를 갱신한다.
    Info->SetDisplayName(FText::FromString(TEXT("Crunch")));
    TestTrue(TEXT("Display name reaches view model"),
        Target->DisplayName.EqualTo(FText::FromString(TEXT("Crunch"))));
    int32 HealthNotifications = 0;
    Target->AddFieldValueChangedDelegate(
        UTerTargetInfoViewModel::FFieldNotificationClassDescriptor::Health,
        INotifyFieldValueChanged::FFieldValueChangedDelegate::CreateLambda(
            [&HealthNotifications](UObject*, UE::FieldNotification::FFieldId) { ++HealthNotifications; }));
    Info->SetHealth(30.0f, 120.0f);
    TestEqual(TEXT("Health reaches target view model"), Target->Health, 30.0f);
    TestEqual(TEXT("Max health reaches target view model"), Target->MaxHealth, 120.0f);
    TestEqual(TEXT("Health change notifies once"), HealthNotifications, 1);
    Info->SetHealth(30.0f, 120.0f);
    TestEqual(TEXT("Same health does not notify"), HealthNotifications, 1);
    Info->SetHealth(500.0f, 0.0f);
    TestEqual(TEXT("View model keeps component clamping"), Target->Health, Info->Health);
    TestEqual(TEXT("View model keeps minimum max health"), Target->MaxHealth, 1.0f);

    // 아머 목록은 부위당 ArmorVM 하나로 만들고 쉴드 합계를 함께 계산한다.
    TArray<FTerTargetArmorBinding> Armors;
    Armors.AddDefaulted(2);
    Info->SetArmorList(Armors);
    TestEqual(TEXT("Armor list creates one view model per part"), Target->ArmorViewModels.Num(), 2);
    TestEqual(TEXT("Skill total counts every part"), Target->SkillShieldCount, 2);
    TestEqual(TEXT("Hard total counts every part"), Target->HardShieldCount, 2);
    TestEqual(TEXT("Weak total counts every part"), Target->WeakShieldCount, 2);
    UTerArmorInfoViewModel* FirstArmor = Target->ArmorViewModels[0];
    TestEqual(TEXT("Armor view model resolves target actor"), FirstArmor->GetTargetActor(), Actor);

    // 쉴드 감소는 같은 ArmorVM 인스턴스를 유지하여 HUD가 들고 있는 참조가 계속 유효하다.
    Info->SetArmorShieldValue(0, ETerArmorShieldType::HardShield, 0);
    TestEqual(TEXT("Shield change keeps armor view model instance"), Target->ArmorViewModels[0].Get(), FirstArmor);
    TestEqual(TEXT("Broken shield leaves the hard total"), Target->HardShieldCount, 1);
    int32 BrokenHard = 0;
    for (const UTerArmorShieldViewModel* Shield : FirstArmor->Shields)
    {
        if (Shield->ArmorType == ETerArmorShieldType::HardShield && Shield->bBroken) ++BrokenHard;
    }
    TestEqual(TEXT("Decrease plays break on the armor view model"), BrokenHard, 1);
    Info->SetArmorDisplayName(1, FText::FromString(TEXT("Leg")));
    TestTrue(TEXT("Armor name reaches its view model"),
        Target->ArmorViewModels[1]->DisplayName.EqualTo(FText::FromString(TEXT("Leg"))));
    TestFalse(TEXT("Invalid armor index is rejected"),
        Info->SetArmorShieldValue(5, ETerArmorShieldType::WeakShield, 0));

    World->DestroyWorld(false);
    return true;
}
#endif
