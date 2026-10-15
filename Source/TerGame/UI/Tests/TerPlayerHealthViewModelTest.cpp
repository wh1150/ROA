#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "AbilitySystem/TerPlayerAbilitySystemComponent.h"
#include "AbilitySystem/TerPlayerAttributeSet.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "Player/TerPlayerState.h"
#include "UI/Viewmodel/TerPlayerHealthViewModel.h"
#include "UObject/StrongObjectPtr.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTerPlayerHealthViewModelTest,
    "Ter.UI.PlayerHealth.GASMessagesAndLifecycle",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FTerPlayerHealthViewModelTest::RunTest(const FString& Parameters)
{
    TStrongObjectPtr<UGameInstance> Instance(NewObject<UGameInstance>(GEngine));
    Instance->InitializeStandalone();
    UWorld* World = Instance->GetWorld();
    ATerPlayerState* State = World->SpawnActor<ATerPlayerState>();
    ATerPlayerState* OtherState = World->SpawnActor<ATerPlayerState>();
    APlayerController* Controller = World->SpawnActor<APlayerController>();
    Controller->SetPlayerState(State);
    // 자동화 월드는 BeginPlay 이전이므로 런타임의 ASC 초기화·속성 등록을 명시한다.
    State->GetTerAbilitySystemComponent()->InitAbilityActorInfo(State, nullptr);
    State->GetTerAbilitySystemComponent()->AddAttributeSetSubobject(State->GetPlayerAttributes());
    OtherState->GetTerAbilitySystemComponent()->InitAbilityActorInfo(OtherState, nullptr);
    OtherState->GetTerAbilitySystemComponent()->AddAttributeSetSubobject(OtherState->GetPlayerAttributes());
    State->StartHealthMessages();
    OtherState->StartHealthMessages();
    UTerPlayerAbilitySystemComponent* ASC = State->GetTerAbilitySystemComponent();
    ASC->SetNumericAttributeBase(UTerPlayerAttributeSet::GetMaxHealthAttribute(), 200.0f);
    ASC->SetNumericAttributeBase(UTerPlayerAttributeSet::GetHealthAttribute(), 150.0f);
    TStrongObjectPtr<UTerPlayerHealthViewModel> Model(NewObject<UTerPlayerHealthViewModel>());
    TestFalse(TEXT("Null owner is rejected"), Model->StartListening(nullptr));
    TestTrue(TEXT("Owner subscribes"), Model->StartListening(Controller));
    TestEqual(TEXT("Late HUD receives current HP through request"), Model->HP, 150.0f);
    TestEqual(TEXT("Snapshot contains MaxHP"), Model->MaxHP, 200.0f);
    TestEqual(TEXT("Snapshot calculates HPPercent"), Model->HPPercent, 0.75f);

    int32 Notifications = 0;
    Model->AddFieldValueChangedDelegate(
        UTerPlayerHealthViewModel::FFieldNotificationClassDescriptor::HPPercent,
        INotifyFieldValueChanged::FFieldValueChangedDelegate::CreateLambda(
            [&Notifications](UObject*, UE::FieldNotification::FFieldId)
            {
                ++Notifications;
            }));
    Model->StartListening(Controller);
    ASC->SetNumericAttributeBase(UTerPlayerAttributeSet::GetHealthAttribute(), 50.0f);
    TestEqual(TEXT("GAS HP change reaches router and model"), Model->HP, 50.0f);
    TestEqual(TEXT("HP change updates percentage"), Model->HPPercent, 0.25f);
    TestEqual(TEXT("Repeated start does not duplicate notification"), Notifications, 1);
    ASC->SetNumericAttributeBase(UTerPlayerAttributeSet::GetMaxHealthAttribute(), 100.0f);
    TestEqual(TEXT("GAS MaxHP change reaches model"), Model->MaxHP, 100.0f);
    TestEqual(TEXT("MaxHP change updates percentage"), Model->HPPercent, 0.5f);
    OtherState->GetTerAbilitySystemComponent()->SetNumericAttributeBase(
        UTerPlayerAttributeSet::GetHealthAttribute(), 10.0f);
    TestEqual(TEXT("Other player health is ignored"), Model->HP, 50.0f);

    Model->StopListening();
    ASC->SetNumericAttributeBase(UTerPlayerAttributeSet::GetHealthAttribute(), 25.0f);
    TestEqual(TEXT("Stopped HUD remains reset"), Model->HP, 0.0f);
    TestTrue(TEXT("HUD can subscribe again"), Model->StartListening(Controller));
    TestEqual(TEXT("Restart requests latest HP"), Model->HP, 25.0f);
    TestEqual(TEXT("Restart restores latest ratio"), Model->HPPercent, 0.25f);
    Model->StopListening();
    State->StopHealthMessages();
    OtherState->StopHealthMessages();
    Instance->Shutdown();
    GEngine->DestroyWorldContext(World);
    World->DestroyWorld(false);
    return true;
}
#endif
