#if WITH_DEV_AUTOMATION_TESTS && WITH_EDITOR
#include "Misc/AutomationTest.h"
#include "GameFeatureData.h"
#include "GameFeatureAction_AddComponents.h"
#include "TerSugetCustomizationComponent.h"
#include "Companion/Customization/TerSugetPaintWidget.h"
#include "Player/TerPlayerController.h"
#include "UObject/Package.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTerSugetCustomizationFeatureTest,
	"Ter.GameFeatures.SugetCustomization.Definition",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FTerSugetCustomizationFeatureTest::RunTest(const FString& Parameters)
{
	const UGameFeatureData* Data = LoadObject<UGameFeatureData>(nullptr,
		TEXT("/TerSugetCustomization/TerSugetCustomization.TerSugetCustomization"));
	if (!TestNotNull(TEXT("Feature definition exists"), Data)) return false;
	bool bFoundProvider = false;
	for (const UGameFeatureAction* Action : Data->GetActions())
	{
		const UGameFeatureAction_AddComponents* AddComponents = Cast<UGameFeatureAction_AddComponents>(Action);
		if (!AddComponents) continue;
		for (const FGameFeatureComponentEntry& Entry : AddComponents->ComponentList)
		{
			const UClass* ProviderClass = Entry.ComponentClass.LoadSynchronous();
			if (!ProviderClass || !ProviderClass->IsChildOf(UTerSugetCustomizationComponent::StaticClass())) continue;
			bFoundProvider = true;
			TestTrue(TEXT("Provider targets the modular player controller"),
				Entry.ActorClass.ToSoftObjectPath() == FSoftObjectPath(ATerPlayerController::StaticClass()));
			TestTrue(TEXT("Customization component is client-only"), Entry.bClientComponent && !Entry.bServerComponent);
		}
	}
	TestTrue(TEXT("Activation injects the customization provider"), bFoundProvider);
	TestTrue(TEXT("Paint editor belongs to the optional feature module"),
		UTerSugetPaintWidget::StaticClass()->GetOutermost()->GetName() == TEXT("/Script/TerSugetCustomization"));
	return true;
}
#endif
