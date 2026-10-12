#include "Framework/Application/SlateApplication.h"
#include "MarqueeDeselectInputProcessor.h"
#include "Modules/ModuleManager.h"

class FMarqueeDeselectModule : public IModuleInterface
{
public:
	virtual void StartupModule() override
	{
		if (FSlateApplication::IsInitialized())
		{
			InputProcessor = MakeShared<FMarqueeDeselectInputProcessor>();
			// Index 0: run ahead of other pre-processors so the viewport never sees the gesture.
			FSlateApplication::Get().RegisterInputPreProcessor(InputProcessor, 0);
		}
	}

	virtual void ShutdownModule() override
	{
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
};

IMPLEMENT_MODULE(FMarqueeDeselectModule, MarqueeDeselect)
