#include "STerSugetFaceEditor.h"
#include "STerSugetPoseTile.h"
#include "STerSugetFaceContourCanvas.h"
#include "TerSugetFaceSequencer.h"
#include "Curves/CurveFloat.h"

#include "AssetToolsModule.h"
#include "Algo/Sort.h"
#include "AssetRegistry/AssetRegistryModule.h"
#include "Character/Suget/TerSugetFaceComponent.h"
#include "Character/Suget/TerSugetFaceLibrary.h"
#include "Components/MeshComponent.h"
#include "Editor.h"
#include "EditorUndoClient.h"
#include "EditorViewportClient.h"
#include "Engine/Selection.h"
#include "Factories/DataAssetFactory.h"
#include "FileHelpers.h"
#include "GameFramework/Actor.h"
#include "IDetailsView.h"
#include "Materials/MaterialInterface.h"
#include "PreviewScene.h"
#include "PropertyCustomizationHelpers.h"
#include "PropertyEditorModule.h"
#include "ScopedTransaction.h"
#include "SEditorViewport.h"
#include "UObject/GCObject.h"
#include "UObject/UnrealType.h"
#include "Widgets/Docking/SDockTab.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Input/SCheckBox.h"

#include "Widgets/Input/SNumericEntryBox.h"
#include "Widgets/Layout/SSplitter.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Text/STextBlock.h"
#include "Widgets/Views/SListView.h"

// 얼굴이 적용되는 실제 메시를 독립 Preview World에 복제한다. 원본 액터에는 쓰지 않는다.
class STerSugetFacePreview final : public SEditorViewport, public FGCObject
{
  public:
    SLATE_BEGIN_ARGS(STerSugetFacePreview) {}
    SLATE_END_ARGS()

    void Construct(const FArguments& Args)
    {
        Scene = MakeUnique<FPreviewScene>(FPreviewScene::ConstructionValues());
        SEditorViewport::Construct(SEditorViewport::FArguments());
    }

    bool CopyFace(UTerSugetFaceComponent* Source)
    {
        if (!Source || !Source->GetOwner()) return false;
        UMeshComponent* SourceMesh = Source->FaceMesh;
        if (!SourceMesh)
        {
            TArray<UMeshComponent*> Meshes;
            Source->GetOwner()->GetComponents(Meshes);
            for (UMeshComponent* Mesh : Meshes)
            {
                if (Mesh->GetMaterialIndex(Source->MaterialSlot) != INDEX_NONE)
                {
                    SourceMesh = Mesh;
                    break;
                }
            }
        }
        if (!SourceMesh) return false;
        if (IsValid(PreviewActor)) PreviewActor->Destroy();
        AActor* Actor = Scene->GetWorld()->SpawnActor<AActor>();
        PreviewActor = Actor;
        UMeshComponent* Mesh = DuplicateObject<UMeshComponent>(SourceMesh, Actor);
        Actor->AddInstanceComponent(Mesh);
        Actor->SetRootComponent(Mesh);
        Mesh->SetRelativeTransform(FTransform::Identity);
        Mesh->RegisterComponent();
        // 작은 바이저도 편집 화면을 충분히 채우도록 미리보기 복사본의 크기만 정규화한다.
        Actor->SetActorScale3D(FVector(75.0f / FMath::Max(0.001f, Mesh->Bounds.SphereRadius)));
        Mesh->UpdateBounds();
        UTerSugetFaceComponent* Face = NewObject<UTerSugetFaceComponent>(Actor);
        Actor->AddInstanceComponent(Face);
        Face->FaceMesh = Mesh;
        Face->FaceMaterial = Source->FaceMaterial;
        Face->MaterialSlot = Source->MaterialSlot;
        Face->UVAspectRatio = Source->UVAspectRatio;
        Face->LeftEye = Source->LeftEye;
        Face->RightEye = Source->RightEye;
        Face->RegisterComponent();
        PreviewFace = Face;
        Client->SetViewLocation(
            Mesh->Bounds.Origin + FVector(0, Mesh->Bounds.SphereRadius * 2.5, 0));
        Client->SetViewRotation(FRotator(0, -90, 0));
        Client->SetLookAtLocation(Mesh->Bounds.Origin);
        return Face->InitializeFace();
    }

    void Apply(const FTerSugetFacePreset& Pose, UTerSugetFaceLibrary* Library)
    {
        if (!IsValid(PreviewFace)) return;
        PreviewFace->PoseLibrary = Library;
        PreviewFace->InitializeFace();
        PreviewFace->SetEyeSettings(ETerSugetFaceEye::Left, Pose.LeftEye, false);
        PreviewFace->SetEyeSettings(ETerSugetFaceEye::Right, Pose.RightEye, false);
        Client->Invalidate();
    }

    // 에셋 로딩/Sequencer 편집 중 GC가 실행되어도 독립 미리보기 액터를 유지한다.
    virtual void AddReferencedObjects(FReferenceCollector& Collector) override
    {
        Collector.AddReferencedObject(PreviewActor);
        Collector.AddReferencedObject(PreviewFace);
    }

    virtual FString GetReferencerName() const override { return TEXT("SugetFacePreview"); }

  private:
    virtual TSharedRef<FEditorViewportClient> MakeEditorViewportClient() override
    {
        Client = MakeShared<FEditorViewportClient>(nullptr, Scene.Get(), SharedThis(this));
        Client->SetViewMode(VMI_Lit);
        Client->SetRealtime(true);
        return Client.ToSharedRef();
    }

    TUniquePtr<FPreviewScene> Scene;
    TSharedPtr<FEditorViewportClient> Client;
    TObjectPtr<AActor> PreviewActor;
    TObjectPtr<UTerSugetFaceComponent> PreviewFace;
};

class STerSugetFaceEditor final : public SCompoundWidget, public FGCObject, public FEditorUndoClient
{
  public:
    SLATE_BEGIN_ARGS(STerSugetFaceEditor) {}
    SLATE_END_ARGS()

    void Construct(const FArguments& Args)
    {
        FDetailsViewArgs DetailsArgs;
        DetailsArgs.bHideSelectionTip = true;
        FPropertyEditorModule& Properties
            = FModuleManager::LoadModuleChecked<FPropertyEditorModule>(TEXT("PropertyEditor"));
        PoseDetails = Properties.CreateDetailView(DetailsArgs);
        PoseDetails->OnFinishedChangingProperties().AddSP(this, &STerSugetFaceEditor::OnEdited);
        ContourEdit = CreateTerSugetContourCanvas(
            FSimpleDelegate::CreateSP(this, &STerSugetFaceEditor::OnContourEdited), true);
        // 설정은 Details 한 곳에서 편집하고, 목록과 타임라인은 선택·재생에 집중한다.
        ChildSlot[SNew(SVerticalBox)
            + SVerticalBox::Slot().AutoHeight()[SNew(SHorizontalBox)
                + SHorizontalBox::Slot().AutoWidth().Padding(6, 0)[SNew(STextBlock)
                        .Text(FText::FromString(TEXT("포즈 라이브러리")))]
                + SHorizontalBox::Slot().FillWidth(1)[SNew(SObjectPropertyEntryBox)
                        .AllowedClass(UTerSugetFaceLibrary::StaticClass())
                        .ObjectPath(this, &STerSugetFaceEditor::LibraryPath)
                        .OnObjectChanged(this, &STerSugetFaceEditor::ChooseLibrary)]
                + SHorizontalBox::Slot().AutoWidth()[SNew(SButton)
                        .Text(FText::FromString(TEXT("새 포즈 라이브러리")))
                        .OnClicked(this, &STerSugetFaceEditor::NewLibrary)]
                + SHorizontalBox::Slot().AutoWidth()[SNew(SButton)
                        .Text(FText::FromString(TEXT("에셋 저장")))
                        .OnClicked(this, &STerSugetFaceEditor::SaveAssets)]]
            + SVerticalBox::Slot().FillHeight(1)[SNew(SSplitter).Orientation(Orient_Vertical)
                + SSplitter::Slot().Value(0.6f)[SNew(SSplitter)
                    + SSplitter::Slot().Value(0.25f)[SNew(SVerticalBox)
                        + SVerticalBox::Slot().AutoHeight()[SNew(STextBlock)
                                .Text(FText::FromString(TEXT("Face Details")))]
                        + SVerticalBox::Slot().FillHeight(1)[PoseDetails.ToSharedRef()]]
                    + SSplitter::Slot().Value(0.25f)[SNew(SVerticalBox)
                        + SVerticalBox::Slot().AutoHeight()[SNew(SHorizontalBox)
                            + SHorizontalBox::Slot().AutoWidth()[SNew(SButton)
                                    .Text(FText::FromString(TEXT("왼눈")))
                                    .OnClicked(this, &STerSugetFaceEditor::EditLeftContour)]
                            + SHorizontalBox::Slot().AutoWidth()[SNew(SButton)
                                    .Text(FText::FromString(TEXT("오른눈")))
                                    .OnClicked(this, &STerSugetFaceEditor::EditRightContour)]
                            + SHorizontalBox::Slot().AutoWidth()[SNew(SButton)
                                    .Text(FText::FromString(TEXT("좌우 대칭")))
                                    .ToolTipText(FText::FromString(
                                        TEXT("현재 눈의 형태를 중앙 기준으로 반대 눈에 복사합니다.")))
                                    .OnClicked(this, &STerSugetFaceEditor::MirrorContourEye)]]
                        + SVerticalBox::Slot().AutoHeight()[SNew(SCheckBox)
                                .IsChecked(this, &STerSugetFaceEditor::ContourSmoothState)
                                .OnCheckStateChanged(this, &STerSugetFaceEditor::SetContourSmooth)
                                    [SNew(STextBlock)
                                            .Text(FText::FromString(TEXT("핸들 대칭 연결")))]]
                        + SVerticalBox::Slot().AutoHeight()[SNew(STextBlock)
                                .Text(FText::FromString(TEXT("영역 드래그: 점 선택 / Shift: 추가")))]
                        + SVerticalBox::Slot().FillHeight(1)[ContourEdit.ToSharedRef()]]
                    + SSplitter::Slot().Value(0.32f)[SAssignNew(Preview, STerSugetFacePreview)]
                    + SSplitter::Slot().Value(0.18f)[SNew(SSplitter).Orientation(Orient_Vertical)
                        + SSplitter::Slot().Value(0.5f)[SNew(SVerticalBox)
                            + SVerticalBox::Slot().AutoHeight()[SNew(STextBlock)
                                    .Text(FText::FromString(TEXT("포즈 · 타임라인으로 드래그")))]
                            + SVerticalBox::Slot().FillHeight(1)[SAssignNew(
                                    PoseList, SListView<TSharedPtr<FString>>)
                                    .ListItemsSource(&PoseNames)
                                    .OnGenerateRow(this, &STerSugetFaceEditor::PoseListRow)]]
                        + SSplitter::Slot().Value(0.5f)[SNew(SVerticalBox)
                            + SVerticalBox::Slot().AutoHeight()[SNew(SHorizontalBox)
                                + SHorizontalBox::Slot().FillWidth(1)[SNew(STextBlock)
                                        .Text(FText::FromString(TEXT("애니메이션")))]
                                + SHorizontalBox::Slot().AutoWidth()[SNew(SButton)
                                        .Text(FText::FromString(TEXT("새로고침")))
                                        .OnClicked(this, &STerSugetFaceEditor::RefreshAnimations)]]
                            + SVerticalBox::Slot().AutoHeight()[SNew(SButton)
                                    .Text(FText::FromString(TEXT("새 얼굴 애니메이션")))
                                    .OnClicked(this, &STerSugetFaceEditor::NewAnimation)]
                            + SVerticalBox::Slot().FillHeight(1)[SAssignNew(
                                    AnimationList, SListView<TSharedPtr<FAssetData>>)
                                    .ListItemsSource(&AnimationAssets)
                                    .OnGenerateRow(this, &STerSugetFaceEditor::AnimationRow)
                                    .OnSelectionChanged(
                                        this, &STerSugetFaceEditor::SelectAnimation)]]]]
                + SSplitter::Slot().Value(0.4f)[SNew(SVerticalBox)
                    + SVerticalBox::Slot().AutoHeight()[SNew(SHorizontalBox)
                        + SHorizontalBox::Slot().AutoWidth()[SNew(SButton)
                                .Text(FText::FromString(TEXT("재생 / 정지")))
                                .OnClicked(this, &STerSugetFaceEditor::TogglePlay)]
                        + SHorizontalBox::Slot().AutoWidth()[SNew(SButton)
                                .Text(FText::FromString(TEXT("왼눈 키 추가")))
                                .OnClicked(this, &STerSugetFaceEditor::AddLeftKey)]
                        + SHorizontalBox::Slot().AutoWidth()[SNew(SButton)
                                .Text(FText::FromString(TEXT("오른눈 키 추가")))
                                .OnClicked(this, &STerSugetFaceEditor::AddRightKey)]
                        + SHorizontalBox::Slot().AutoWidth()[SNew(SButton)
                                .Text(FText::FromString(TEXT("깜빡임 키 채우기")))
                                .OnClicked(this, &STerSugetFaceEditor::CreateBlinkKeys)]
                        + SHorizontalBox::Slot().AutoWidth().Padding(8, 0)[SNew(STextBlock)
                                .Text(FText::FromString(TEXT("재생 길이(초)")))]
                        + SHorizontalBox::Slot().AutoWidth()[SNew(SNumericEntryBox<float>)
                                .MinDesiredValueWidth(70).MinValue(0.001f)
                                .Value(this, &STerSugetFaceEditor::AnimationDuration)
                                .OnValueCommitted(this, &STerSugetFaceEditor::SetAnimationDuration)]
                        + SHorizontalBox::Slot().FillWidth(1)[SNew(STextBlock)
                                .Text(this, &STerSugetFaceEditor::AnimationLabel)]]
                    + SVerticalBox::Slot().FillHeight(1)[SAssignNew(
                            NativeTimeline, STerSugetFaceSequencer)
                            .OnChanged(this, &STerSugetFaceEditor::OnTimelineEdited)
                            .OnInvalid(this, &STerSugetFaceEditor::OnInvalidTimeline)
                            .OnScrub(this, &STerSugetFaceEditor::ScrubSeconds)]]]
            + SVerticalBox::Slot().AutoHeight()[SNew(STextBlock)
                    .Text(this, &STerSugetFaceEditor::StatusText)]];
        Status = TEXT("포즈 라이브러리와 오른쪽 목록의 애니메이션을 선택하세요.");
        // 가져오기 버튼 없이 현재 선택한 봇이 있으면 기존 3D 미리보기만 연결한다.
        UseSelectedBot();
        RefreshAnimations();
        if (GEditor) GEditor->RegisterForUndo(this);
        // 선택한 얼굴 에셋이 있으면 탭을 열 때 바로 편집 대상으로 사용한다.
        if (GEditor)
        {
            for (FSelectionIterator It(*GEditor->GetSelectedObjects()); It; ++It)
            {
                if (UTerSugetFaceLibrary* Asset = Cast<UTerSugetFaceLibrary>(*It))
                {
                    ChooseLibrary(FAssetData(Asset));
                }
                if (UTerSugetFaceAnimation* Asset = Cast<UTerSugetFaceAnimation>(*It))
                {
                    ChooseAnimation(FAssetData(Asset));
                }
            }
        }
    }

    virtual ~STerSugetFaceEditor() override
    {
        if (GEditor) GEditor->UnregisterForUndo(this);
    }

    virtual void PostUndo(bool bSuccess) override
    {
        if (!bSuccess) return;
        const bool bWasTimeline = bTimelinePreview;
        const float PreviousPosition = Position;
        RefreshNames();
        PoseDetails->ForceRefresh();
        ApplySelectedPose();
        NativeTimeline->LoadAnimation(Animation);
        NativeTimeline->SetTime(PreviousPosition);
        // 시간 복원은 스크럽 콜백을 호출하므로 포즈 편집 Undo는 선택 포즈를 다시 표시한다.
        if (bWasTimeline) EvaluatePreview();
        else ApplySelectedPose();
    }

    virtual void PostRedo(bool bSuccess) override { PostUndo(bSuccess); }

    virtual void AddReferencedObjects(FReferenceCollector& Collector) override
    {
        Collector.AddReferencedObject(Library);
        Collector.AddReferencedObject(Animation);
    }

    virtual FString GetReferencerName() const override { return TEXT("SugetFaceEditor"); }

    void LoadAssets(const TArray<FString>& Paths)
    {
        if (Paths.Num() > 0)
        {
            if (UTerSugetFaceLibrary* Asset = LoadObject<UTerSugetFaceLibrary>(nullptr, *Paths[0]))
            {
                ChooseLibrary(FAssetData(Asset));
            }
        }
        if (Paths.Num() > 1)
        {
            if (UTerSugetFaceAnimation* Asset
                = LoadObject<UTerSugetFaceAnimation>(nullptr, *Paths[1]))
            {
                ChooseAnimation(FAssetData(Asset));
            }
        }
    }

  private:
#if WITH_DEV_AUTOMATION_TESTS
    friend class FTerSugetContourFrameworkTest;
#endif
    // 미리보기와 에셋 선택. 레벨 원본은 선택 가져오기에서 수정하지 않는다.
    FReply UseSelectedBot()
    {
        AActor* Actor
            = GEditor ? Cast<AActor>(GEditor->GetSelectedActors()->GetTop<AActor>()) : nullptr;
        SourceFace = Actor ? Actor->FindComponentByClass<UTerSugetFaceComponent>() : nullptr;
        if (!SourceFace.IsValid() || !Preview->CopyFace(SourceFace.Get()))
            return FReply::Handled();
        Base.LeftEye = SourceFace->LeftEye;
        Base.RightEye = SourceFace->RightEye;
        CurrentPose = Base;
        ApplyPreview();
        Status = TEXT("미리보기 봇을 가져왔습니다. 원본 액터는 변경하지 않았습니다.");
        return FReply::Handled();
    }

    UObject* CreateAsset(UClass* Class, const FString& Name)
    {
        UDataAssetFactory* Factory = NewObject<UDataAssetFactory>();
        Factory->DataAssetClass = Class;
        FAssetToolsModule& Tools
            = FModuleManager::LoadModuleChecked<FAssetToolsModule>("AssetTools");
        return Tools.Get().CreateAssetWithDialog(
            Name, TEXT("/Game/Ter/Character/Suget/Face"), Class, Factory, NAME_None, false);
    }

    FReply NewLibrary()
    {
        if (UObject* Asset
            = CreateAsset(UTerSugetFaceLibrary::StaticClass(), TEXT("DA_SugetPoses")))
        {
            ChooseLibrary(FAssetData(Asset));
        }
        return FReply::Handled();
    }

    FReply NewAnimation()
    {
        if (UTerSugetFaceAnimation* Asset = Cast<UTerSugetFaceAnimation>(
                CreateAsset(UTerSugetFaceAnimation::StaticClass(), TEXT("DA_SugetAnimation"))))
        {
            Asset->Modify();
            Asset->Library = Library;
            ChooseAnimation(FAssetData(Asset));
            RefreshAnimations();
        }
        return FReply::Handled();
    }

    FReply SaveAssets()
    {
        if (Animation && !NativeTimeline->SaveToAnimation())
        {
            Status = TEXT(
                "포즈 이름/시간 범위를 확인하세요. 잘못된 Sequencer 편집은 저장하지 않습니다.");
            return FReply::Handled();
        }
        TArray<UPackage*> Packages;
        TArray<UTerSugetFaceAnimation*> Animations;
        if (Library) Packages.AddUnique(Library->GetOutermost());
        if (Animation) Animations.AddUnique(Animation);
        if (Library)
        {
            for (const auto& Expression : Library->Expressions)
            {
                if (Expression.Value.EntryAnimation)
                    Animations.AddUnique(Expression.Value.EntryAnimation);
                if (Expression.Value.LoopAnimation)
                    Animations.AddUnique(Expression.Value.LoopAnimation);
            }
        }
        // 전환 커브도 얼굴 애니메이션의 저장 원천에 포함해 별도 에셋 편집을 놓치지 않는다.
        for (UTerSugetFaceAnimation* FaceAnimation : Animations)
        {
            Packages.AddUnique(FaceAnimation->GetOutermost());
            for (const TArray<FTerSugetFaceKey>* Keys
                : {&FaceAnimation->LeftKeys, &FaceAnimation->RightKeys})
            {
                for (const FTerSugetFaceKey& Key : *Keys)
                {
                    if (Key.TransitionCurve)
                        Packages.AddUnique(Key.TransitionCurve->GetOutermost());
                }
            }
        }
        Status = UEditorLoadingAndSavingUtils::SavePackages(Packages, false)
            ? TEXT("선택한 얼굴 에셋을 저장했습니다.")
            : TEXT("저장하지 못했습니다.");
        return FReply::Handled();
    }

    void ChooseLibrary(const FAssetData& Asset)
    {
        NativeTimeline->Stop();
        Library = Cast<UTerSugetFaceLibrary>(Asset.GetAsset());
        CurrentPose = FTerSugetFacePreset();
        Base = CurrentPose;
        SelectedName = NAME_None;
        LoadContourEdit();
        PoseDetails->SetObject(Library);
        RefreshNames();
        if (PoseNames.Num() > 0)
        {
            SelectedName = FName(**PoseNames[0]);
            ApplySelectedPose();
        }
    }

    void ChooseAnimation(const FAssetData& Asset)
    {
        Animation = Cast<UTerSugetFaceAnimation>(Asset.GetAsset());
        Position = 0;
        NativeTimeline->LoadAnimation(Animation);
        if (Animation) ChooseLibrary(FAssetData(Animation->Library));
    }

    // Details에서 수정한 포즈 목록을 선택·드래그 목록에 반영한다.
    void RefreshNames()
    {
        PoseNames.Empty();
        if (Library)
        {
            TArray<FName> Names;
            Library->Poses.GetKeys(Names);
            Names.Sort(FNameLexicalLess());
            for (FName Name : Names)
                PoseNames.Add(MakeShared<FString>(Name.ToString()));
        }
        PoseList->RequestListRefresh();
    }

    // 모든 얼굴 애니메이션을 에셋 레지스트리에서 읽는다. 라이브러리가 달라도 목록에 포함한다.
    FReply RefreshAnimations()
    {
        FAssetRegistryModule& Registry
            = FModuleManager::LoadModuleChecked<FAssetRegistryModule>(TEXT("AssetRegistry"));
        TArray<FAssetData> Assets;
        Registry.Get().GetAssetsByClass(
            UTerSugetFaceAnimation::StaticClass()->GetClassPathName(), Assets, true);
        Algo::SortBy(Assets, &FAssetData::AssetName, FNameLexicalLess());
        AnimationAssets.Empty();
        for (const FAssetData& Asset : Assets)
        {
            if (!Asset.PackagePath.ToString().Contains(TEXT("/Legacy")))
                AnimationAssets.Add(MakeShared<FAssetData>(Asset));
        }
        AnimationList->RequestListRefresh();
        return FReply::Handled();
    }

    TSharedRef<ITableRow> PoseListRow(
        TSharedPtr<FString> Name, const TSharedRef<STableViewBase>& Owner)
    {
        return SNew(STableRow<TSharedPtr<FString>>, Owner)[SNew(STerSugetPoseTile)
                .PoseName(FName(**Name))
                .OnSelected(FSimpleDelegate::CreateSP(
                    this, &STerSugetFaceEditor::PreviewNamedPose, FName(**Name)))];
    }

    void PreviewNamedPose(FName Name)
    {
        NativeTimeline->Stop();
        SelectedName = Name;
        ApplySelectedPose();
    }

    TSharedRef<ITableRow> AnimationRow(
        TSharedPtr<FAssetData> Asset, const TSharedRef<STableViewBase>& Owner)
    {
        return SNew(STableRow<TSharedPtr<FAssetData>>, Owner)[SNew(STextBlock)
                .Text(FText::FromName(Asset->AssetName))
                .ToolTipText(FText::FromString(Asset->GetObjectPathString()))];
    }

    void SelectAnimation(TSharedPtr<FAssetData> Asset, ESelectInfo::Type Selection)
    {
        if (Asset.IsValid()) ChooseAnimation(*Asset);
    }

    void OnTimelineEdited() { EvaluatePreview(); }

    void OnInvalidTimeline()
    {
        Status
            = TEXT("키 시각을 재생 길이 안에 놓고 포즈 이름을 확인하세요. 저장 원본은 유지됩니다.");
    }

    void ScrubSeconds(float Time)
    {
        Position = Time;
        EvaluatePreview();
    }

    void ApplySelectedPose()
    {
        if (!Library) return;
        if (const FTerSugetFacePreset* Pose = Library->Poses.Find(SelectedName))
        {
            CurrentPose = *Pose;
            Base = *Pose;
            bTimelinePreview = false;
            LoadContourEdit();
            ApplyPreview();
        }
    }

    void OnEdited(const FPropertyChangedEvent& Event)
    {
        RefreshNames();
        if (NativeTimeline->IsPlaying())
            EvaluatePreview();
        else
            ApplySelectedPose();
    }

    // 윤곽 편집 결과를 원본 라이브러리와 3D 미리보기에 반영한다.
    void OnContourEdited()
    {
        NativeTimeline->Stop();
        if (!Library) return;
        if (const FTerSugetFacePreset* Pose = Library->Poses.Find(SelectedName))
        {
            CurrentPose = *Pose;
            Base = *Pose;
            bTimelinePreview = false;
            ApplyPreview();
        }
    }

    void ApplyPreview()
    {
        Preview->Apply(CurrentPose, Library);
    }

    void LoadContourEdit()
    {
        EditTerSugetContourPose(ContourEdit, Library, SelectedName, bEditRight);
    }

    FReply EditLeftContour()
    {
        bEditRight = false;
        LoadContourEdit();
        return FReply::Handled();
    }

    FReply EditRightContour()
    {
        bEditRight = true;
        LoadContourEdit();
        return FReply::Handled();
    }

    ECheckBoxState ContourSmoothState() const { return TerSugetContourSmoothState(ContourEdit); }

    FReply MirrorContourEye()
    {
        NativeTimeline->Stop();
        MirrorTerSugetContourEye(ContourEdit);
        return FReply::Handled();
    }

    void SetContourSmooth(ECheckBoxState State) { SetTerSugetContourSmooth(ContourEdit, State); }

    FReply TogglePlay()
    {
        if (!Animation) return FReply::Handled();
        NativeTimeline->TogglePlay();
        return FReply::Handled();
    }

    FReply AddLeftKey() { return AddKey(false); }
    FReply AddRightKey() { return AddKey(true); }

    FReply CreateBlinkKeys()
    {
        if (!Animation || !Animation->Library || !SourceFace.IsValid())
        {
            Status = TEXT("봇과 라이브러리를 가진 애니메이션을 먼저 선택하세요.");
            return FReply::Handled();
        }
        if (!Animation->LeftKeys.IsEmpty() || !Animation->RightKeys.IsEmpty())
        {
            Status = TEXT("이미 작성한 키는 덮어쓰지 않습니다. 빈 애니메이션에서 실행하세요.");
            return FReply::Handled();
        }
        const FTerSugetBlinkPoses& Poses = SourceFace->BlinkPoses;
        const FName Names[] = {NAME_None, Poses.ClosingDrop, Poses.Closed, Poses.OpeningMound,
            Poses.OpeningDrop, Poses.Oval};
        for (int32 Index = 1; Index < 6; ++Index)
        {
            if (!Animation->Library->Poses.Contains(Names[Index]))
            {
                Status = TEXT("B~F 포즈를 라이브러리에 가져온 뒤 다시 실행하세요.");
                return FReply::Handled();
            }
        }
        const FScopedTransaction Transaction(FText::FromString(TEXT("Create Suget Blink Keys")));
        Animation->Modify();
        static const int32 Sequence[2][8] = {{0, 0, 1, 2, 3, 4, 5, 0}, {0, 1, 2, 3, 4, 5, 0, 0}};
        for (int32 Eye = 0; Eye < 2; ++Eye)
        {
            TArray<FTerSugetFaceKey>& Keys = Eye == 0 ? Animation->LeftKeys : Animation->RightKeys;
            for (int32 Frame = 0; Frame < 8; ++Frame)
            {
                FTerSugetFaceKey Key;
                Key.Time = Frame * Animation->Duration / 8.0f;
                Key.PoseName = Names[Sequence[Eye][Frame]];
                Keys.Add(Key);
            }
        }
        NativeTimeline->LoadAnimation(Animation);
        EvaluatePreview();
        return FReply::Handled();
    }

    FReply AddKey(bool bRight)
    {
        if (!Animation || !Animation->Library || !Animation->Library->Poses.Contains(SelectedName))
        {
            Status = TEXT("애니메이션 라이브러리에 포함된 포즈를 먼저 선택하세요.");
            return FReply::Handled();
        }
        const FScopedTransaction Transaction(FText::FromString(TEXT("Add Suget Face Key")));
        Animation->Modify();
        FTerSugetFaceKey Key;
        Key.Time = Position;
        Key.PoseName = SelectedName;
        TArray<FTerSugetFaceKey>& Keys = bRight ? Animation->RightKeys : Animation->LeftKeys;
        Keys.Add(Key);
        NativeTimeline->LoadAnimation(Animation);
        EvaluatePreview();
        return FReply::Handled();
    }

    TOptional<float> AnimationDuration() const
    {
        return Animation ? TOptional<float>(Animation->Duration) : TOptional<float>();
    }

    // 전체 길이 변경은 기존 에셋의 비례 시간 조절 규칙과 Undo를 그대로 사용한다.
    void SetAnimationDuration(float Value, ETextCommit::Type Commit)
    {
        if (!Animation || !FMath::IsFinite(Value)) return;
        Value = FMath::Max(0.001f, Value);
        if (FMath::IsNearlyEqual(Animation->Duration, Value)) return;
        const FScopedTransaction Transaction(
            FText::FromString(TEXT("Set Suget Animation Duration")));
        FProperty* Property
            = FindFProperty<FProperty>(UTerSugetFaceAnimation::StaticClass(), TEXT("Duration"));
        Animation->Modify();
        UObject* EditedAsset = Animation;
        EditedAsset->PreEditChange(Property);
        Animation->Duration = Value;
        FPropertyChangedEvent Event(Property, EPropertyChangeType::ValueSet);
        EditedAsset->PostEditChangeProperty(Event);
        NativeTimeline->LoadAnimation(Animation);
        Position = FMath::Clamp(Position, 0.0f, Value);
        NativeTimeline->SetTime(Position);
        EvaluatePreview();
    }

    // 타임라인 스크럽은 런타임과 같은 애니메이션 평가 함수를 사용한다.
    void EvaluatePreview()
    {
        if (!Animation) return;
        bTimelinePreview = true;
        if (Animation->Evaluate(Position, Base, CurrentPose))
        {
            ApplyPreview();
            Status = TEXT("얼굴 애니메이션을 미리보기 중입니다.");
        }
        else
            Status = TEXT("키의 시간 또는 포즈 이름을 확인하세요.");
    }

    FString LibraryPath() const { return Library ? Library->GetPathName() : FString(); }
    FText AnimationLabel() const
    {
        return FText::FromString(Animation ? Animation->GetName() : TEXT("애니메이션 없음"));
    }
    FText StatusText() const { return FText::FromString(Status); }

    // 편집 중인 에셋과 표시 상태. 참조 에셋은 AddReferencedObjects에서 유지한다.
    TObjectPtr<UTerSugetFaceLibrary> Library;
    TObjectPtr<UTerSugetFaceAnimation> Animation;
    TWeakObjectPtr<UTerSugetFaceComponent> SourceFace;
    FTerSugetFacePreset Base;
    FTerSugetFacePreset CurrentPose;
    FName SelectedName;

    FString Status;
    float Position = 0;
    TArray<TSharedPtr<FString>> PoseNames;

    TSharedPtr<IDetailsView> PoseDetails;
    TSharedPtr<STerSugetFacePreview> Preview;
    TSharedPtr<SWidget> ContourEdit;

    bool bEditRight = false;
    bool bTimelinePreview = false;
    TSharedPtr<STerSugetFaceSequencer> NativeTimeline;
    TSharedPtr<SListView<TSharedPtr<FString>>> PoseList;
    TArray<TSharedPtr<FAssetData>> AnimationAssets;
    TSharedPtr<SListView<TSharedPtr<FAssetData>>> AnimationList;
};

TSharedRef<SDockTab> SpawnTerSugetFaceEditor(const FSpawnTabArgs& Args)
{
    return SNew(SDockTab).TabRole(ETabRole::NomadTab)[SNew(STerSugetFaceEditor)];
}

void ConfigureTerSugetFaceEditor(const TSharedPtr<SDockTab>& Tab, const TArray<FString>& Paths)
{
    if (Tab.IsValid())
        StaticCastSharedRef<STerSugetFaceEditor>(Tab->GetContent())->LoadAssets(Paths);
}

#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTerSugetContourFrameworkTest, "Ter.SugetFace.ContourFramework",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FTerSugetContourFrameworkTest::RunTest(const FString& Parameters)
{
    TSharedRef<STerSugetFaceEditor> Editor = SNew(STerSugetFaceEditor);
    Editor->Library
        = NewObject<UTerSugetFaceLibrary>(GetTransientPackage(), NAME_None, RF_Transactional);
    UTerSugetEyeContour* Contour = NewObject<UTerSugetEyeContour>();
    FTerSugetFacePreset Pose;
    Pose.LeftEye.ContourPoints = Contour->Points;
    Pose.RightEye.ContourPoints = Contour->Points;
    Editor->Library->Poses.Add(TEXT("Open"), Pose);
    Editor->Library->Poses.Add(TEXT("Copied"), Pose);
    Editor->ChooseLibrary(FAssetData(Editor->Library));
    Editor->PreviewNamedPose(TEXT("Copied"));
    TestTrue(TEXT("Library details are available"), Editor->PoseDetails.IsValid());
    TestEqual(TEXT("Pose list follows library"), Editor->PoseNames.Num(), 2);
    Editor->Animation = NewObject<UTerSugetFaceAnimation>();
    Editor->Animation->Library = Editor->Library;
    Editor->Animation->Duration = 1;
    Editor->Position = 0.3f;
    Editor->AddRightKey();
    TestEqual(TEXT("Native timeline accepts contour pose"), Editor->Animation->RightKeys.Num(), 1);
    TestEqual(TEXT("Right key resolves selected pose"), Editor->Animation->RightKeys[0].PoseName,
        FName(TEXT("Copied")));
    Editor->ScrubSeconds(0.3f);
    TestEqual(
        TEXT("Scrub returns matched contour"), Editor->CurrentPose.RightEye.ContourPoints.Num(), 8);
    Editor->PostUndo(true);
    TestTrue(TEXT("Timeline undo refresh retains preview mode"), Editor->bTimelinePreview);
    TestTrue(
        TEXT("Timeline undo refresh retains time"), FMath::IsNearlyEqual(Editor->Position, 0.3f));
    Editor->ApplySelectedPose();
    Editor->PostUndo(true);
    TestFalse(TEXT("Pose undo refresh keeps editing selected pose"), Editor->bTimelinePreview);
    return true;
}
#endif
