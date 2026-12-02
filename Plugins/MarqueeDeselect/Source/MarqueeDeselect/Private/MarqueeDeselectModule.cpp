#include "Framework/Application/SlateApplication.h"
#include "MarqueeDeselectInputProcessor.h"
#include "BlueprintMeshSelectionInputProcessor.h"
#include "Modules/ModuleManager.h"
#include "BlueprintEditorModule.h"
#include "BlueprintGroupRotationCustomization.h"

class FMarqueeDeselectModule : public IModuleInterface
{
public:
	virtual void StartupModule() override
	{
		FBlueprintEditorModule& BlueprintModule = FModuleManager::LoadModuleChecked<FBlueprintEditorModule>(TEXT("Kismet"));
		for (const FName Type : FBlueprintGroupRotationCustomization::GetGroupRotationClassNames())
		{
			BlueprintModule.RegisterSCSEditorCustomization(Type, FSCSEditorCustomizationBuilder::CreateStatic(&FBlueprintGroupRotationCustomization::MakeInstance));
		}
		if (FSlateApplication::IsInitialized())
		{
			InputProcessor = MakeShared<FMarqueeDeselectInputProcessor>();
			BlueprintInputProcessor = MakeShared<FBlueprintMeshSelectionInputProcessor>();
			// Index 0: run ahead of other pre-processors so the viewport never sees the gesture.
			FSlateApplication::Get().RegisterInputPreProcessor(InputProcessor, 0);
			FSlateApplication::Get().RegisterInputPreProcessor(BlueprintInputProcessor, 0);
		}
	}

	virtual void ShutdownModule() override
	{
		if (FBlueprintEditorModule* BlueprintModule = FModuleManager::GetModulePtr<FBlueprintEditorModule>(TEXT("Kismet")))
		{
			for (const FName Type : FBlueprintGroupRotationCustomization::GetGroupRotationClassNames())
			{
				BlueprintModule->UnregisterSCSEditorCustomization(Type);
			}
		}
		if (BlueprintInputProcessor.IsValid())
		{
			BlueprintInputProcessor->Cancel();
			if (FSlateApplication::IsInitialized())
			{
				FSlateApplication::Get().UnregisterInputPreProcessor(BlueprintInputProcessor);
			}
			BlueprintInputProcessor.Reset();
		}
		if (InputProcessor.IsValid())
		{
			InputProcessor->Cancel();
			if (FSlateApplication::IsInitialized())
			{
				FSlateApplication::Get().UnregisterInputPreProcessor(InputProcessor);
			}
			InputProcessor.Reset();
		}
	}

private:
	TSharedPtr<FMarqueeDeselectInputProcessor> InputProcessor;
	TSharedPtr<FBlueprintMeshSelectionInputProcessor> BlueprintInputProcessor;
};

IMPLEMENT_MODULE(FMarqueeDeselectModule, MarqueeDeselect)
