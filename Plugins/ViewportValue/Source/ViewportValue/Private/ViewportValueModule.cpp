#include "Modules/ModuleManager.h"
#include "Editor.h"
#include "Framework/Commands/Commands.h"
#include "Framework/Commands/UICommandList.h"
#include "Framework/Application/SlateApplication.h"
#include "Framework/Application/IInputProcessor.h"
#include "GlobalShader.h"
#include "HAL/IConsoleManager.h"
#include "Interfaces/IPluginManager.h"
#include "LevelEditor.h"
#include "Layout/ArrangedChildren.h"
#include "Layout/WidgetPath.h"
#include "Misc/Paths.h"
#include "Misc/CoreDelegates.h"
#include "Misc/ScopeLock.h"
#include "PostProcess/PostProcessMaterialInputs.h"
#include "RenderGraphBuilder.h"
#include "RenderGraphUtils.h"
#include "Rendering/SlateRenderer.h"
#include "RenderingThread.h"
#include "SceneViewExtension.h"
#include "SceneView.h"
#include "ScreenPass.h"
#include "ShaderParameterStruct.h"
#include "Styling/AppStyle.h"
#include "Slate/SlateViewportProvider.h"
#include "Widgets/SViewport.h"
#include "Widgets/SWindow.h"

#define LOCTEXT_NAMESPACE "ViewportValue"

DEFINE_LOG_CATEGORY_STATIC(LogViewportValue, Log, All);

enum class EViewportValueMode : uint8
{
    Off,
    SceneOnly,
    SceneAndUI
};

class FViewportValuePS : public FGlobalShader
{
public:
    DECLARE_GLOBAL_SHADER(FViewportValuePS);
    SHADER_USE_PARAMETER_STRUCT(FViewportValuePS, FGlobalShader);

    BEGIN_SHADER_PARAMETER_STRUCT(FParameters, )
        SHADER_PARAMETER_RDG_TEXTURE(Texture2D, SceneColorTexture)
        SHADER_PARAMETER_SAMPLER(SamplerState, SceneColorSampler)
        RENDER_TARGET_BINDING_SLOTS()
    END_SHADER_PARAMETER_STRUCT()
};

IMPLEMENT_GLOBAL_SHADER(FViewportValuePS,
    "/ViewportValue/Private/ViewportValue.usf", "MainPS", SF_Pixel);

class FViewportValueExtension : public FSceneViewExtensionBase
{
public:
    FViewportValueExtension(const FAutoRegister& AutoRegister)
        : FSceneViewExtensionBase(AutoRegister)
    {
    }

    // Game-thread state is consumed only while gathering view extensions.
    FViewportClient* TargetViewportClient = nullptr;
    EViewportValueMode Mode = EViewportValueMode::Off;

    virtual bool IsActiveThisFrame_Internal(
        const FSceneViewExtensionContext& Context) const override
    {
        // HighResShot uses a temporary viewport with the same client.
        if (Mode == EViewportValueMode::Off || !TargetViewportClient
            || !Context.Viewport || !Context.GetWorld())
        {
            return false;
        }
        if (Context.GetWorld()->WorldType == EWorldType::PIE)
        {
            if (Mode == EViewportValueMode::SceneAndUI)
            {
                return false;
            }
            // Keep the preview enabled when switching from editing into PIE.
            FViewport* PIEViewport = GEditor ? GEditor->GetPIEViewport() : nullptr;
            return PIEViewport && Context.Viewport->GetClient() == PIEViewport->GetClient();
        }
        return Context.GetWorld()->WorldType == EWorldType::Editor
            && Context.Viewport->GetClient() == TargetViewportClient;
    }

    virtual void SubscribeToPostProcessingPass(EPostProcessingPass Pass, const FSceneView& View,
        FPostProcessingPassDelegateArray& Callbacks, bool bIsPassEnabled) override
    {
        // Spatial AA runs after tonemapping; visualize its output rather than its input.
        EPostProcessingPass TargetPass = View.AntiAliasingMethod == AAM_FXAA
            ? EPostProcessingPass::FXAA : EPostProcessingPass::Tonemap;
        if (View.AntiAliasingMethod == AAM_SMAA)
        {
            TargetPass = EPostProcessingPass::SMAA;
        }
        if (Pass == TargetPass && bIsPassEnabled)
        {
            Callbacks.Add(FPostProcessingPassDelegate::CreateRaw(this,
                &FViewportValueExtension::RenderValue));
        }
    }

private:
    FScreenPassTexture RenderValue(FRDGBuilder& GraphBuilder, const FSceneView& View,
        const FPostProcessMaterialInputs& Inputs)
    {
        const FScreenPassTexture Input = FScreenPassTexture::CopyFromSlice(GraphBuilder,
            Inputs.GetInput(EPostProcessMaterialInput::SceneColor));
        FScreenPassRenderTarget Output = Inputs.OverrideOutput;
        if (!Output.IsValid())
        {
            Output = FScreenPassRenderTarget::CreateFromInput(GraphBuilder, Input,
                ERenderTargetLoadAction::ENoAction, TEXT("ViewportValue"));
        }

        auto* Parameters = GraphBuilder.AllocParameters<FViewportValuePS::FParameters>();
        Parameters->SceneColorTexture = Input.Texture;
        Parameters->SceneColorSampler = TStaticSamplerState<SF_Point>::GetRHI();
        Parameters->RenderTargets[0] = Output.GetRenderTargetBinding();
        TShaderMapRef<FViewportValuePS> PixelShader(GetGlobalShaderMap(View.GetFeatureLevel()));
        AddDrawScreenPass(GraphBuilder, RDG_EVENT_NAME("Viewport HSV Value"), View,
            FScreenPassTextureViewport(Output), FScreenPassTextureViewport(Input),
            PixelShader, Parameters);
        return Output;
    }
};

class FViewportValueCommands : public TCommands<FViewportValueCommands>
{
public:
    FViewportValueCommands()
        : TCommands(TEXT("ViewportValue"), LOCTEXT("Context", "Viewport HSV Value"),
            NAME_None, FAppStyle::GetAppStyleSetName())
    {
    }

    TSharedPtr<FUICommandInfo> Toggle;

    virtual void RegisterCommands() override
    {
        UI_COMMAND(Toggle, "Cycle HSV Value", "Cycle Off, Scene Only, and Scene + Game UI",
            EUserInterfaceActionType::ToggleButton,
            FInputChord(EModifierKey::Control | EModifierKey::Alt, EKeys::V));
    }
};

class FViewportValueInput : public IInputProcessor
{
public:
    explicit FViewportValueInput(TSharedRef<FUICommandList> InCommands) : Commands(InCommands)
    {
    }

    virtual void Tick(const float DeltaTime, FSlateApplication& SlateApp,
        TSharedRef<ICursor> Cursor) override
    {
    }

    virtual bool HandleKeyDownEvent(FSlateApplication& SlateApp, const FKeyEvent& Event) override
    {
        // The same configurable shortcut must work while PIE owns keyboard focus.
        return Commands->ProcessCommandBindings(Event);
    }

private:
    TSharedRef<FUICommandList> Commands;
};

class FViewportValueModule : public IModuleInterface
{
public:
    virtual void StartupModule() override
    {
        const auto Plugin = IPluginManager::Get().FindPlugin(TEXT("ViewportValue"));
        AddShaderSourceDirectoryMapping(TEXT("/ViewportValue"),
            FPaths::Combine(Plugin->GetBaseDir(), TEXT("Shaders")));
        // Commandlets load shader modules but do not initialize editor UI/Slate.
        if (IsRunningCommandlet())
        {
            return;
        }
        ConsoleCommand = IConsoleManager::Get().RegisterConsoleCommand(
            TEXT("ViewportValue.Toggle"), TEXT("Toggle HSV Value in the active level viewport."),
            FConsoleCommandDelegate::CreateRaw(this, &FViewportValueModule::Toggle), ECVF_Default);

        // LevelEditor loads later than the shader module. Register its shortcut when ready.
        ModuleChangedHandle = FModuleManager::Get().OnModulesChanged().AddRaw(this,
            &FViewportValueModule::OnModulesChanged);
        PostEngineInitHandle = FCoreDelegates::GetOnPostEngineInit().AddRaw(this,
            &FViewportValueModule::RegisterShortcut);
        if (FModuleManager::Get().IsModuleLoaded(TEXT("LevelEditor")))
        {
            RegisterShortcut();
        }
    }

    virtual void ShutdownModule() override
    {
        FModuleManager::Get().OnModulesChanged().Remove(ModuleChangedHandle);
        FCoreDelegates::GetOnPostEngineInit().Remove(PostEngineInitHandle);
        if (bShortcutRegistered)
        {
            if (FSlateApplication::IsInitialized())
            {
                FSlateApplication::Get().UnregisterInputPreProcessor(InputProcessor);
                FSlateApplication::Get().OnPreTick().Remove(PreTickHandle);
                if (FSlateApplication::Get().GetRenderer())
                {
                    FSlateApplication::Get().GetRenderer()->OnBackBufferReadyToPresent().Remove(
                        BackBufferHandle);
                }
            }
            if (auto* LevelEditor = FModuleManager::GetModulePtr<FLevelEditorModule>("LevelEditor"))
            {
                LevelEditor->GetGlobalLevelEditorActions()->UnmapAction(
                    FViewportValueCommands::Get().Toggle);
            }
            FViewportValueCommands::Unregister();
        }
        if (ConsoleCommand)
        {
            IConsoleManager::Get().UnregisterConsoleObject(ConsoleCommand);
        }
        if (Extension)
        {
            Extension->TargetViewportClient = nullptr;
            FlushRenderingCommands();
            Extension.Reset();
        }
    }

private:
    TSharedPtr<FViewportValueExtension, ESPMode::ThreadSafe> Extension;
    IConsoleObject* ConsoleCommand = nullptr;
    FDelegateHandle ModuleChangedHandle;
    FDelegateHandle PostEngineInitHandle;
    bool bShortcutRegistered = false;
    TSharedPtr<FViewportValueInput> InputProcessor;
    FDelegateHandle PreTickHandle;
    FDelegateHandle BackBufferHandle;
    FCriticalSection RegionLock;
    const SWindow* RenderWindow = nullptr;
    FIntRect RenderRect;

    void OnModulesChanged(FName Name, EModuleChangeReason Reason)
    {
        if (Name == TEXT("LevelEditor") && Reason == EModuleChangeReason::ModuleLoaded)
        {
            RegisterShortcut();
        }
    }

    void RegisterShortcut()
    {
        if (bShortcutRegistered || IsRunningCommandlet()
            || !FSlateApplication::IsInitialized()
            || !FSlateApplication::Get().GetRenderer()
            || !FModuleManager::Get().IsModuleLoaded(TEXT("LevelEditor")))
        {
            return;
        }
        FViewportValueCommands::Register();
        auto& LevelEditor = FModuleManager::GetModuleChecked<FLevelEditorModule>("LevelEditor");
        const auto Commands = MakeShared<FUICommandList>();
        Commands->MapAction(FViewportValueCommands::Get().Toggle,
            FExecuteAction::CreateRaw(this, &FViewportValueModule::Toggle), FCanExecuteAction(),
            FIsActionChecked::CreateLambda([this]()
            {
                return Extension && Extension->TargetViewportClient != nullptr;
            }));
        LevelEditor.GetGlobalLevelEditorActions()->Append(Commands);
        InputProcessor = MakeShared<FViewportValueInput>(Commands);
        FSlateApplication::Get().RegisterInputPreProcessor(InputProcessor);
        PreTickHandle = FSlateApplication::Get().OnPreTick().AddRaw(this,
            &FViewportValueModule::UpdateUIRegion);
        auto& BackBufferEvent = FSlateApplication::Get().GetRenderer()->OnBackBufferReadyToPresent();
        BackBufferHandle = BackBufferEvent.AddRaw(this, &FViewportValueModule::RenderUIValue);
        bShortcutRegistered = true;
    }

    void Toggle()
    {
        if (!GEditor)
        {
            return;
        }
        // Shader registration precedes GEngine; create the extension only after editor startup.
        if (!Extension)
        {
            Extension = FSceneViewExtensions::NewExtension<FViewportValueExtension>();
        }
        Extension->Mode = static_cast<EViewportValueMode>(
            (static_cast<uint8>(Extension->Mode) + 1) % 3);
        if (Extension->Mode == EViewportValueMode::Off)
        {
            Extension->TargetViewportClient = nullptr;
            UE_LOG(LogViewportValue, Display, TEXT("HSV Value OFF"));
        }
        else
        {
            FViewport* Viewport = GEditor->GetPIEViewport();
            if (!Viewport)
            {
                Viewport = GEditor->GetActiveViewport();
            }
            if (Viewport)
            {
                Extension->TargetViewportClient = Viewport->GetClient();
                UE_LOG(LogViewportValue, Display, TEXT("HSV Value: %s"),
                    Extension->Mode == EViewportValueMode::SceneOnly
                        ? TEXT("Scene Only") : TEXT("Scene + Game UI"));
            }
        }
        UpdateUIRegion(0.0f);
        if (GEditor)
        {
            GEditor->RedrawLevelEditingViewports();
        }
    }

    void UpdateUIRegion(float DeltaTime)
    {
        // Read Slate geometry on the game thread and publish only the window and pixel rectangle.
        const SWindow* WindowAddress = nullptr;
        FIntRect Rect(0, 0, 0, 0);
        if (Extension && Extension->Mode == EViewportValueMode::SceneAndUI
            && GEditor && GEditor->PlayWorld)
        {
            const auto Viewport = FSlateApplication::Get().GetGameViewport();
            const auto Window = Viewport
                ? FSlateApplication::Get().FindWidgetWindow(Viewport.ToSharedRef()) : nullptr;
            if (Viewport && Window)
            {
                FArrangedChildren Children(EVisibility::Visible);
                Children.AddWidget(FArrangedWidget(Window.ToSharedRef(),
                    Window->GetWindowGeometryInWindow()));
                FWidgetPath Path(Window, Children);
                if (Path.ExtendPathTo(FWidgetMatcher(Viewport.ToSharedRef()), EVisibility::Visible))
                {
                    const auto Widget = Path.FindArrangedWidget(Viewport.ToSharedRef());
                    if (Widget.IsSet())
                    {
                        const FVector2D Position = Widget.GetValue().Geometry.GetAbsolutePosition();
                        const FVector2D Size = Widget.GetValue().Geometry.GetAbsoluteSize();
                        Rect = FIntRect(FMath::CeilToInt(Position.X), FMath::CeilToInt(Position.Y),
                            FMath::FloorToInt(Position.X + Size.X),
                            FMath::FloorToInt(Position.Y + Size.Y));
                        WindowAddress = Window.Get();
                    }
                }
            }
        }
        FScopeLock Lock(&RegionLock);
        RenderWindow = WindowAddress;
        RenderRect = Rect;
    }

    void RenderUIValue(SWindow& Window, ISlateViewportProvider& Provider)
    {
        FIntRect Rect;
        {
            FScopeLock Lock(&RegionLock);
            if (RenderWindow != &Window || RenderRect.IsEmpty())
            {
                return;
            }
            Rect = RenderRect;
        }
        FRHITexture* BackBuffer = Provider.GetBackBufferResource();
        if (!BackBuffer)
        {
            return;
        }
        const FIntPoint Extent = BackBuffer->GetDesc().Extent;
        Rect.Clip(FIntRect(FIntPoint::ZeroValue, Extent));
        if (Rect.IsEmpty())
        {
            return;
        }

        FRDGBuilder GraphBuilder(FRHICommandListImmediate::Get());
        const auto Output = GraphBuilder.RegisterExternalTexture(
            CreateRenderTarget(BackBuffer, TEXT("ViewportValue.BackBuffer")));
        const auto Input = GraphBuilder.CreateTexture(FRDGTextureDesc::Create2D(Extent,
            BackBuffer->GetFormat(), FClearValueBinding::None,
            TexCreate_ShaderResource | TexCreate_RenderTargetable), TEXT("ViewportValue.UICopy"));
        // Separate input/output textures and preserve editor pixels outside the game rectangle.
        AddCopyTexturePass(GraphBuilder, Output, Input);
        auto* Parameters = GraphBuilder.AllocParameters<FViewportValuePS::FParameters>();
        Parameters->SceneColorTexture = Input;
        Parameters->SceneColorSampler = TStaticSamplerState<SF_Point>::GetRHI();
        Parameters->RenderTargets[0] = FRenderTargetBinding(Output, ERenderTargetLoadAction::ELoad);
        TShaderMapRef<FViewportValuePS> PixelShader(GetGlobalShaderMap(GMaxRHIFeatureLevel));
        AddDrawScreenPass(GraphBuilder, RDG_EVENT_NAME("Viewport HSV Value + UI"),
            FScreenPassViewInfo(), FScreenPassTextureViewport(Output, Rect),
            FScreenPassTextureViewport(Input, Rect), PixelShader, Parameters);
        GraphBuilder.SetTextureAccessFinal(Output, ERHIAccess::Present);
        GraphBuilder.Execute();
    }
};

IMPLEMENT_MODULE(FViewportValueModule, ViewportValue)

#undef LOCTEXT_NAMESPACE
