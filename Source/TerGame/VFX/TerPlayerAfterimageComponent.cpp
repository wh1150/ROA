#include "VFX/TerPlayerAfterimageComponent.h"

#include "VFX/TerAfterimagePreset.h"
#include "VFX/TerAfterimageSamplingData.h"
#include "Animation/AnimMontage.h"
#include "Animation/AnimationPoseData.h"
#include "Animation/AttributesRuntime.h"
#include "Animation/Skeleton.h"
#include "BonePose.h"

#include "Character/TerPresentationMesh.h"
#include "Components/PoseableMeshComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/AssetManager.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/SkeletalMeshSocket.h"
#include "Engine/StreamableManager.h"
#include "Engine/Texture2D.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "GameTime.h"
#include "Materials/MaterialInterface.h"
#include "NiagaraComponent.h"
#include "NiagaraFunctionLibrary.h"
#include "NiagaraSystem.h"
#include "Player/Component/TerWeaponPresentationComponent.h"

#if WITH_EDITOR
#include "Animation/AnimSingleNodeInstance.h"
#include "EngineGlobals.h"
#include "UObject/UnrealType.h"
#endif

struct FTerAfterimagePose
{
	const FReferenceSkeleton* Skeleton = nullptr;
	TArray<FTransform> LocalTransforms;
};

namespace
{
	// Snapshots follow the source's current stencil, so screen effects that mask the player (Dodge World Scan) mask them too.
	// The setters return early on unchanged values; only a real change dirties render state.
	void CopyCustomDepth(const UPrimitiveComponent& Source, UPrimitiveComponent& Target)
	{
		Target.SetCustomDepthStencilWriteMask(Source.CustomDepthStencilWriteMask);
		Target.SetCustomDepthStencilValue(Source.CustomDepthStencilValue);
		Target.SetRenderCustomDepth(Source.bRenderCustomDepth);
	}

	// Toggling visibility recreates a skinned mesh's render state, so released snapshots stay visible while
	// afterimages are running and are clipped by the material instead: a start time far in the past is past any lifetime.
	bool MatchesSettings(const FTerAfterimageWindow& Window, const FTerAfterimageSettings& Settings)
	{
		return Window.Type == Settings.Type && Window.SpawnTimeBasis == Settings.SpawnTiming.Basis
			&& Window.LifetimeTimeBasis == Settings.LifetimeTiming.Basis
			&& Window.SpawnInterval == Settings.SpawnTiming.Seconds
			&& Window.Lifetime == Settings.LifetimeTiming.Seconds && Window.MaterialOverride == Settings.MaterialOverride
			&& Window.NiagaraOverride == Settings.NiagaraOverride && Window.DissolveNiagara == Settings.DissolveNiagara
			&& Window.DissolveStartTime == Settings.DissolveStartTime;
	}

	void ExpireSnapshotMesh(UMeshComponent* Mesh)
	{
		static constexpr float ExpiredSpawnTime = -1.0e6f;
		if (IsValid(Mesh) && Mesh->IsVisible())
		{
			Mesh->SetCustomPrimitiveDataFloat(0, ExpiredSpawnTime);
		}
	}

	// 에셋의 오버레이(림 등)는 잔상 페이드를 따르지 않아 그 부위만 남아 보입니다. 오버레이를 끄는 설정은 정적 드로우
	// 경로에서 무시되고 null은 에셋 값으로 되돌아가므로, 오버레이가 있는 슬롯만 같은 잔상 머티리얼로 덮습니다.
	void ReplaceOverlayMaterials(UMeshComponent& Mesh, UMaterialInterface* Material)
	{
		if (!Material)
		{
			return;
		}
		TArray<TObjectPtr<UMaterialInterface>> SlotOverlays;
		Mesh.GetMaterialSlotsOverlayMaterial(SlotOverlays);
		for (int32 SlotIndex = 0; SlotIndex < SlotOverlays.Num(); ++SlotIndex)
		{
			if (SlotOverlays[SlotIndex] && SlotOverlays[SlotIndex] != Material)
			{
				Mesh.SetOverlayMaterial(Material, true, SlotIndex);
			}
		}
		const UMaterialInterface* GlobalOverlay = Mesh.GetOverlayMaterial();
		if (GlobalOverlay && GlobalOverlay != Material)
		{
			Mesh.SetOverlayMaterial(Material);
		}
	}
}

UTerPlayerAfterimageComponent::UTerPlayerAfterimageComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.bStartWithTickEnabled = false;
	PrimaryComponentTick.TickGroup = TG_PostUpdateWork;
#if WITH_EDITOR
	bTickInEditor = true;
#endif
	AfterimageMesh = TSoftObjectPtr<USkeletalMesh>(
		FSoftObjectPath(TEXT("/Game/CyberPunk_SchoolGirl/Meshes/SK_Complete.SK_Complete")));
	AfterimageNiagaraSystem = TSoftObjectPtr<UNiagaraSystem>(
		FSoftObjectPath(TEXT("/Game/Ter/Player/VFX/AfterImage/NiagaraTest/NS_PoseParticles_Test.NS_PoseParticles_Test")));
	AdditionalSkeletalNiagaraSystem = TSoftObjectPtr<UNiagaraSystem>(
		FSoftObjectPath(TEXT("/Game/Ter/Player/VFX/AfterImage/NiagaraTest/NS_PoseParticles_AdditionalSkeletal.NS_PoseParticles_AdditionalSkeletal")));
	WeaponStaticNiagaraSystem = TSoftObjectPtr<UNiagaraSystem>(
		FSoftObjectPath(TEXT("/Game/Ter/Player/VFX/AfterImage/NiagaraTest/NS_PoseParticles_WeaponStatic.NS_PoseParticles_WeaponStatic")));
}

void UTerPlayerAfterimageComponent::BeginPlay()
{
	Super::BeginPlay();
	if (GetNetMode() == NM_DedicatedServer || AfterimageMesh.IsNull())
	{
		return;
	}
	RefreshAfterimageSources();

	if (AfterimageMesh.IsValid())
	{
		InitializePool();
	}
	else
	{
		MeshLoadHandle = UAssetManager::GetStreamableManager().RequestAsyncLoad(
			AfterimageMesh.ToSoftObjectPath(), FStreamableDelegate::CreateUObject(this, &ThisClass::InitializePool));
	}
}

void UTerPlayerAfterimageComponent::UpdateBackgroundWindow(const UObject* Requester, const FTerAfterimageSettings* Settings)
{
	FTerAfterimageSettings BackgroundSettings = Settings ? ResolveSettings(*Settings) : FTerAfterimageSettings();
	BackgroundSettings.SpawnTiming.Basis = ETerTimeBasis::Real;
	BackgroundSettings.LifetimeTiming.Basis = ETerTimeBasis::Real;
	const int32 Index = Windows.IndexOfByPredicate([Requester](const FTerAfterimageWindow& Window)
	{
		return Window.Requester == Requester;
	});
	if (Index != INDEX_NONE)
	{
		if (Settings && MatchesSettings(Windows[Index], BackgroundSettings))
		{
			return;
		}
		Windows.RemoveAt(Index);
	}
	// Fails until the asynchronous mesh/Niagara preload finishes; the caller retries on its next update.
	if (!Settings || !BeginSettingsWindow(Requester, BackgroundSettings))
	{
		return;
	}
	FTerAfterimageWindow Window = Windows.Pop();
	// Notify and just dodge requests take over emission while they run.
	Windows.Insert(MoveTemp(Window), 0);
}

void UTerPlayerAfterimageComponent::InitializePool()
{
	USkeletalMesh* MeshAsset = AfterimageMesh.Get();
	const UWorld* World = GetWorld();
	if (!IsRegistered() || !World || (!HasBegunPlay() && World->WorldType != EWorldType::EditorPreview)
		|| !MeshAsset || !Pool.IsEmpty())
	{
		return;
	}

	TArray<FSoftObjectPath> NiagaraPaths;
	for (const TSoftObjectPtr<UNiagaraSystem>* System :
		{ &AfterimageNiagaraSystem, &AdditionalSkeletalNiagaraSystem, &WeaponStaticNiagaraSystem })
	{
		if (!System->IsNull() && !System->IsValid())
		{
			NiagaraPaths.Add(System->ToSoftObjectPath());
		}
	}
	if (!NiagaraPaths.IsEmpty())
	{
		NiagaraLoadHandle = UAssetManager::GetStreamableManager().RequestAsyncLoad(NiagaraPaths);
	}

	const int32 Capacity = FMath::Max(1, PoolSize);
	Pool.Reserve(Capacity);
	for (int32 Index = 0; Index < Capacity; ++Index)
	{
		FTerAfterimageSlot& Slot = Pool.AddDefaulted_GetRef();
		Slot.Body.Mesh = CreateSnapshotMesh(MeshAsset, nullptr);
	}
	// Created here, outside combat, instead of on each slot's first capture.
	PrewarmAdditionalParts();
}

UMeshComponent* UTerPlayerAfterimageComponent::CreateSnapshotMesh(USkeletalMesh* SkeletalAsset, UStaticMesh* StaticAsset)
{
	UMeshComponent* Mesh;
	if (SkeletalAsset)
	{
		UPoseableMeshComponent* Pose = NewObject<UPoseableMeshComponent>(GetOwner(), NAME_None, RF_Transient);
		Pose->SetSkinnedAssetAndUpdate(SkeletalAsset);
		Pose->bPerBoneMotionBlur = false;
		Mesh = Pose;
	}
	else
	{
		UStaticMeshComponent* StaticMesh = NewObject<UStaticMeshComponent>(GetOwner(), NAME_None, RF_Transient);
		StaticMesh->SetStaticMesh(StaticAsset);
		Mesh = StaticMesh;
	}
	// Persona destroys preview-mesh children when changing animation assets.
	if (GetWorld()->WorldType != EWorldType::EditorPreview)
	{
		Mesh->SetupAttachment(GetOwner()->GetRootComponent());
	}
	Mesh->SetAbsolute(true, true, true);
	Mesh->SetMobility(EComponentMobility::Movable);
	Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Mesh->SetGenerateOverlapEvents(false);
	Mesh->SetCanEverAffectNavigation(false);
	Mesh->SetCastShadow(false);
	Mesh->SetVisibility(false);
	Mesh->PrimaryComponentTick.bStartWithTickEnabled = false;
	// Before registration, so PSO precaching covers the afterimage material and the first capture does not swap it.
	ApplyAfterimageMaterial(*Mesh);
	Mesh->RegisterComponent();
	Mesh->SetComponentTickEnabled(false);
	return Mesh;
}

bool UTerPlayerAfterimageComponent::BeginAfterimageWindow(
	const UObject* Requester, float SpawnInterval, float Lifetime, UMaterialInterface* MaterialOverride, ETerAfterimageType Type,
	UNiagaraSystem* NiagaraOverride)
{
	FTerAfterimageSettings Settings;
	Settings.Type = Type;
	Settings.SpawnTiming.Seconds = SpawnInterval;
	Settings.LifetimeTiming.Seconds = Lifetime;
	Settings.MaterialOverride = MaterialOverride;
	Settings.NiagaraOverride = NiagaraOverride;
	Settings.DissolveNiagara = nullptr;
	return BeginSettingsWindow(Requester, Settings);
}

FTerAfterimageSettings UTerPlayerAfterimageComponent::GetDefaultSettings() const
{
	return DefaultPreset ? DefaultPreset->Settings : FTerAfterimageSettings();
}

FTerAfterimageSettings UTerPlayerAfterimageComponent::ResolveSettings(const FTerAfterimageSettings& Requested) const
{
	FTerAfterimageSettings Settings = Requested;
	if (!DefaultPreset)
	{
		return Settings;
	}
	// Assets the request leaves empty come from the character's preset; still-empty ones use this component's assets.
	const FTerAfterimageSettings& Default = DefaultPreset->Settings;
	if (!Settings.MaterialOverride)
	{
		Settings.MaterialOverride = Default.MaterialOverride;
	}
	if (!Settings.NiagaraOverride)
	{
		Settings.NiagaraOverride = Default.NiagaraOverride;
	}
	if (!Settings.DissolveNiagara)
	{
		Settings.DissolveNiagara = Default.DissolveNiagara;
		Settings.DissolveStartTime = Default.DissolveStartTime;
	}
	return Settings;
}

bool UTerPlayerAfterimageComponent::BeginSettingsWindow(const UObject* Requester, const FTerAfterimageSettings& RequestedSettings)
{
	const FTerAfterimageSettings Settings = ResolveSettings(RequestedSettings);
	const UWorld* World = GetWorld();
	const float SpawnInterval = Settings.SpawnTiming.Seconds;
	const float Lifetime = Settings.LifetimeTiming.Seconds;
	if (!World || (!HasBegunPlay() && World->WorldType != EWorldType::EditorPreview)
		|| GetNetMode() == NM_DedicatedServer || !IsValid(Requester)
		|| !FMath::IsFinite(SpawnInterval) || SpawnInterval <= 0.0f
		|| !FMath::IsFinite(Lifetime) || Lifetime <= 0.0f
		|| (Settings.Type == ETerAfterimageType::Niagara && !Settings.NiagaraOverride && !AfterimageNiagaraSystem.IsValid()))
	{
		return false;
	}

	USkeletalMeshComponent* PresentationMesh = World->WorldType == EWorldType::EditorPreview
		? SourceMesh.Get() : TerPresentationMesh::Find(GetOwner());
	if (!IsValid(PresentationMesh) || !PresentationMesh->IsRegistered())
	{
		return false;
	}

	if (SourceMesh.Get() != PresentationMesh)
	{
		if (USkeletalMeshComponent* PreviousSource = SourceMesh.Get())
		{
			RemoveTickPrerequisiteComponent(PreviousSource);
		}
		SourceMesh = PresentationMesh;
		AddTickPrerequisiteComponent(PresentationMesh);
	}
	RefreshAfterimageSources();

	Windows.RemoveAll([Requester](const FTerAfterimageWindow& Window) { return Window.Requester == Requester; });
	FTerAfterimageWindow& Window = Windows.AddDefaulted_GetRef();
	Window.Requester = Requester;
	Window.MaterialOverride = Settings.MaterialOverride;
	Window.NiagaraOverride = Settings.NiagaraOverride;
	Window.DissolveNiagara = Settings.DissolveNiagara;
	Window.DissolveStartTime = FMath::IsFinite(Settings.DissolveStartTime) ? Settings.DissolveStartTime : 0.0f;
	Window.SpawnInterval = SpawnInterval;
	Window.Lifetime = Lifetime;
	Window.Type = Settings.Type;
	Window.SpawnTimeBasis = Settings.SpawnTiming.Basis;
	Window.LifetimeTimeBasis = Settings.LifetimeTiming.Basis;
#if WITH_EDITOR
	AdvancePreviewPlayerTime();
#endif
	Window.NextSpawnTime = GetAfterimageTime(Window.SpawnTimeBasis);
	SetComponentTickEnabled(true);
	return true;
}

void UTerPlayerAfterimageComponent::EndAfterimageWindow(const UObject* Requester)
{
	Windows.RemoveAll([Requester](const FTerAfterimageWindow& Window) { return Window.Requester == Requester; });
}

bool UTerPlayerAfterimageComponent::PlayAfterimages(
	float Duration, float SpawnInterval, float Lifetime, bool bUseRealTime, ETerAfterimageType Type)
{
	FTerAfterimageSettings Settings;
	Settings.Type = Type;
	Settings.SpawnTiming.Seconds = SpawnInterval;
	Settings.LifetimeTiming.Seconds = Lifetime;
	return PlayAfterimagesWithSettings(Duration, bUseRealTime, Settings);
}

bool UTerPlayerAfterimageComponent::PlayAfterimagesWithSettings(float Duration, bool bUseRealTime,
	const FTerAfterimageSettings& Settings)
{
	if (!FMath::IsFinite(Duration) || Duration <= 0.0f || !BeginSettingsWindow(this, Settings))
	{
		return false;
	}
	FTerAfterimageWindow& Window = Windows.Last();
	if (bUseRealTime)
	{
		Window.SpawnTimeBasis = ETerTimeBasis::Real;
		Window.LifetimeTimeBasis = ETerTimeBasis::Real;
	}
	Window.NextSpawnTime = GetAfterimageTime(Window.SpawnTimeBasis);
	Window.EndTime = Window.NextSpawnTime + Duration;
	return true;
}

void UTerPlayerAfterimageComponent::StopAfterimages()
{
	EndAfterimageWindow(this);
}

bool UTerPlayerAfterimageComponent::CaptureMontageAfterimage(UAnimMontage* Montage, float Position,
	const FTerAfterimageSettings& Settings, const FVector& WorldOffset)
{
	const USkeletalMeshComponent* PresentationMesh = TerPresentationMesh::Find(GetOwner());
	USkeletalMesh* MeshAsset = PresentationMesh ? PresentationMesh->GetSkeletalMeshAsset() : nullptr;
	if (GetNetMode() == NM_DedicatedServer || Pool.IsEmpty()
		|| !MeshAsset || !Montage || !Montage->GetSkeleton() || !FMath::IsFinite(Position)
		|| Position < 0.0f || Position > Montage->GetPlayLength()
		|| !Montage->GetSkeleton()->IsCompatibleMesh(MeshAsset)
		|| Montage->SlotAnimTracks.Num() != 1 || Montage->SlotAnimTracks[0].AnimTrack.IsAdditive()
		|| !Montage->SlotAnimTracks[0].AnimTrack.GetSegmentAtTime(Position))
	{
		return false;
	}

	FMemMark Mark(FMemStack::Get());
	const FReferenceSkeleton& Skeleton = MeshAsset->GetRefSkeleton();
	TArray<FBoneIndexType> RequiredBones;
	RequiredBones.Reserve(Skeleton.GetNum());
	for (int32 Index = 0; Index < Skeleton.GetNum(); ++Index)
	{
		RequiredBones.Add(static_cast<FBoneIndexType>(Index));
	}
	FBoneContainer Bones;
	Bones.InitializeTo(RequiredBones, UE::Anim::FCurveFilterSettings(UE::Anim::ECurveFilterMode::DisallowAll), *MeshAsset);
	FCompactPose Pose;
	Pose.SetBoneContainer(&Bones);
	FBlendedCurve Curve;
	Curve.InitFrom(Bones);
	UE::Anim::FStackAttributeContainer Attributes;
	FAnimationPoseData PoseData(Pose, Curve, Attributes);
	Montage->SlotAnimTracks[0].AnimTrack.GetAnimationPose(PoseData, FAnimExtractContext(Position, true));
	FTerAfterimagePose CapturedPose;
	CapturedPose.Skeleton = &Skeleton;
	CapturedPose.LocalTransforms.Reserve(Skeleton.GetNum());
	for (int32 Index = 0; Index < Skeleton.GetNum(); ++Index)
	{
		// Keep the snapshot at the guard impact instead of inheriting authored root travel.
		CapturedPose.LocalTransforms.Add(Index == 0 ? Skeleton.GetRefBonePose()[0] : Pose[FCompactPoseBoneIndex(Index)]);
	}
	if (!BeginSettingsWindow(Montage, Settings))
	{
		return false;
	}
	FTerAfterimageWindow Window = Windows.Pop();
	Window.LifetimeTimeBasis = ETerTimeBasis::Real;
	return CaptureAfterimage(GetAfterimageTime(), Window, &CapturedPose, false, WorldOffset);
}

bool UTerPlayerAfterimageComponent::CaptureCurrentAfterimage(const UObject* Requester,
	const FTerAfterimageSettings& Settings, const FVector& WorldOffset)
{
	if (!BeginSettingsWindow(Requester, Settings))
	{
		return false;
	}
	FTerAfterimageWindow Window = Windows.Pop();
	Window.LifetimeTimeBasis = ETerTimeBasis::Real;
	return CaptureAfterimage(GetAfterimageTime(), Window, nullptr, true, WorldOffset);
}

void UTerPlayerAfterimageComponent::RefreshAfterimageSources()
{
	for (const TWeakObjectPtr<USkeletalMeshComponent>& Source : AdditionalSources)
	{
		if (Source.IsValid() && Source.Get() != SourceMesh.Get())
		{
			RemoveTickPrerequisiteComponent(Source.Get());
		}
	}
	AdditionalSources.Reset();
	// 요청 시작 시 참조를 캐시하므로 잔상을 생성할 때마다 모든 컴포넌트를 검색하지 않습니다.
	for (const FComponentReference& Reference : AdditionalSkeletalMeshes)
	{
		USkeletalMeshComponent* Source = Cast<USkeletalMeshComponent>(Reference.GetComponent(GetOwner()));
		if (IsValid(Source) && Source != SourceMesh.Get() && !AdditionalSources.Contains(Source))
		{
			AdditionalSources.Add(Source);
			AddTickPrerequisiteComponent(Source);
		}
	}
	if (UTerWeaponPresentationComponent* Previous = WeaponPresentation.Get())
	{
		RemoveTickPrerequisiteComponent(Previous);
		Previous->OnWeaponPresentationStateChanged.RemoveDynamic(this, &ThisClass::HandleWeaponPresentationStateChanged);
	}
	WeaponPresentation = GetOwner() ? GetOwner()->FindComponentByClass<UTerWeaponPresentationComponent>() : nullptr;
	if (UTerWeaponPresentationComponent* Presentation = WeaponPresentation.Get())
	{
		AddTickPrerequisiteComponent(Presentation);
		// Equip/draw/stow happen before the first afterimage, so weapon parts are ready by then.
		Presentation->OnWeaponPresentationStateChanged.AddUniqueDynamic(this, &ThisClass::HandleWeaponPresentationStateChanged);
	}
	PrewarmAdditionalParts();
}

double UTerPlayerAfterimageComponent::GetAfterimageTime(ETerTimeBasis TimeBasis) const
{
	if (auto* Time = GetWorld()->GetSubsystem<UTerTimeControlSubsystem>()) return Time->GetTimeSeconds(TimeBasis);
#if WITH_EDITOR
	if (GetWorld()->WorldType == EWorldType::EditorPreview)
	{
		if (TimeBasis == ETerTimeBasis::Player) return PreviewPlayerTime;
		// Realtime animation editor viewports use app time for material Time nodes.
		if (TimeBasis == ETerTimeBasis::World) return FGameTime::GetTimeSinceAppStart().GetWorldTimeSeconds();
	}
#endif
	return TimeBasis == ETerTimeBasis::Real ? GetWorld()->GetRealTimeSeconds() : GetWorld()->GetTimeSeconds();
}

#if WITH_EDITOR
void UTerPlayerAfterimageComponent::AdvancePreviewPlayerTime()
{
	if (GetWorld()->WorldType != EWorldType::EditorPreview) return;
	FTerTimeSample Sample = TerTime::GetSample(*GetWorld());
	Sample.WorldSeconds = GetAfterimageTime();
	if (!IsComponentTickEnabled()) PreviewPlayerTimeClock.Reset(Sample);
	const AActor* Owner = GetOwner();
	PreviewPlayerTime += PreviewPlayerTimeClock.Advance(Sample, ETerTimeBasis::Player, Owner ? Owner->CustomTimeDilation : 1.0f);
}
#endif

#if WITH_EDITOR
void UTerPlayerAfterimageComponent::UpdatePreviewWindow(USkeletalMeshComponent* PreviewMesh,
	const UObject* Requester, const FTerAfterimageSettings& Settings)
{
	if (!IsValid(PreviewMesh) || !PreviewMesh->IsRegistered() || !GetWorld()
		|| GetWorld()->WorldType != EWorldType::EditorPreview || !PreviewMesh->GetSkeletalMeshAsset())
	{
		return;
	}
	if (SourceMesh.Get() != PreviewMesh)
	{
		ResetAfterimages();
		SourceMesh = PreviewMesh;
		AddTickPrerequisiteComponent(PreviewMesh);
		RefreshAfterimageSources();
		if (AfterimageMesh.IsValid())
		{
			InitializePool();
		}
		else if (!AfterimageMesh.IsNull())
		{
			MeshLoadHandle = UAssetManager::GetStreamableManager().RequestAsyncLoad(
				AfterimageMesh.ToSoftObjectPath(), FStreamableDelegate::CreateUObject(this, &ThisClass::InitializePool));
		}
	}
	const UAnimSingleNodeInstance* Animation = PreviewMesh->GetSingleNodeInstance();
	if (!Animation || !Animation->IsPlaying())
	{
		EndAfterimageWindow(Requester);
		return;
	}
	FTerAfterimageWindow* Window = Windows.FindByPredicate([Requester](const FTerAfterimageWindow& Candidate)
	{
		return Candidate.Requester == Requester;
	});
	// Restart when the edited notify changes what its snapshots spawn with.
	if (!Window || !MatchesSettings(*Window, ResolveSettings(Settings)))
	{
		if (!BeginSettingsWindow(Requester, Settings))
		{
			return;
		}
		Window = &Windows.Last();
	}
	Window->LastPreviewUpdateFrame = GFrameCounter;
}
#endif

void UTerPlayerAfterimageComponent::TickComponent(
	float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	const double Now = GetAfterimageTime();
#if WITH_EDITOR
	AdvancePreviewPlayerTime();
#endif
	bool bHasActiveAfterimages = false;
	for (FTerAfterimageSlot& Slot : Pool)
	{
		if (Slot.ExpireTime < 0.0)
		{
			continue;
		}
		if (!IsValid(Slot.Body.Mesh) || !Slot.Body.Mesh->IsRegistered())
		{
			ReleaseSnapshot(Slot);
			continue;
		}
		const double SlotNow = GetAfterimageTime(Slot.TimeBasis);
		if (!Slot.bDissolving && Slot.DissolveSystem && SlotNow >= Slot.DissolveTime)
		{
			BeginMeshDissolve(Slot);
		}
		// Two frames let the effect's spawn burst sample the pose before the pose mesh can be reused.
		if (Slot.DissolveEffect && GFrameCounter > Slot.DissolveFrame + 1)
		{
			HandOffDissolve(Slot);
		}
		// Only the mesh lifetime decides the slot; a dissolve still being handed off holds it for those frames.
		if (SlotNow >= Slot.ExpireTime && !Slot.DissolveEffect)
		{
			ReleaseSnapshot(Slot);
		}
		else
		{
			bool bSlotActive = UpdatePart(Slot.Body, Slot, Now);
			for (FTerAfterimagePart& Part : Slot.Parts)
			{
				bSlotActive |= UpdatePart(Part, Slot, Now);
			}
			if (!bSlotActive)
			{
				Slot.ExpireTime = -1.0;
			}
			bHasActiveAfterimages |= bSlotActive;
		}
	}

	bHasActiveAfterimages |= UpdateDissolveEffects();

	Windows.RemoveAll([this](const FTerAfterimageWindow& Window)
	{
		const double WindowNow = GetAfterimageTime(Window.SpawnTimeBasis);
		return !Window.Requester.IsValid() || (Window.EndTime >= 0.0 && WindowNow >= Window.EndTime);
	});
#if WITH_EDITOR
	if (GetWorld()->WorldType == EWorldType::EditorPreview)
	{
		const UAnimSingleNodeInstance* Animation = SourceMesh.IsValid() ? SourceMesh->GetSingleNodeInstance() : nullptr;
		if (!Animation || !Animation->IsPlaying())
		{
			Windows.Reset();
		}
		else
		{
			Windows.RemoveAll([](const FTerAfterimageWindow& Window)
			{
				return GFrameCounter > Window.LastPreviewUpdateFrame + 1;
			});
		}
	}
#endif
	if (!SourceMesh.IsValid() || !SourceMesh->IsRegistered())
	{
		Windows.Reset();
	}
	if (!Windows.IsEmpty() && !Pool.IsEmpty())
	{
		// The most recently started window controls emission while windows overlap.
		FTerAfterimageWindow& Window = Windows.Last();
		const double WindowNow = GetAfterimageTime(Window.SpawnTimeBasis);
		if (WindowNow >= Window.NextSpawnTime)
		{
			CaptureAfterimage(Now, Window);
			Window.NextSpawnTime = WindowNow + Window.SpawnInterval;
		}
	}

	if (Windows.IsEmpty() && !bHasActiveAfterimages)
	{
		// One visibility change per burst instead of per snapshot; idle snapshots keep no render state.
		HideSnapshotMeshes();
		SetComponentTickEnabled(false);
	}
}

bool UTerPlayerAfterimageComponent::UpdatePart(
	FTerAfterimagePart& Part, const FTerAfterimageSlot& Slot, double Now)
{
	if (!Part.bActive)
	{
		return false;
	}
	if (!IsValid(Part.Mesh) || !Part.Mesh->IsRegistered()
		|| (Part.Niagara && (!IsValid(Part.Niagara) || Part.Niagara->IsComplete())))
	{
		ReleaseNiagara(Part);
		// Keeps a visible mesh snapshot visible (clipped by its material) for the rest of the burst.
		ExpireSnapshotMesh(Part.Mesh);
		Part.bActive = false;
		return false;
	}
	if (Slot.TimeBasis != ETerTimeBasis::World)
	{
		if (Part.Niagara)
		{
			Part.Niagara->SetCustomTimeDilation(GetNiagaraTimeDilation(Part.Niagara, Slot.TimeBasis));
		}
		else
		{
			// Materials use world Time, so offset the start to match the selected clock's age.
			Part.Mesh->SetCustomPrimitiveDataFloat(0,
				static_cast<float>(Now - (GetAfterimageTime(Slot.TimeBasis) - Slot.SpawnTime)));
		}
	}
	return true;
}

bool UTerPlayerAfterimageComponent::CaptureAfterimage(double Now, const FTerAfterimageWindow& Window,
	const FTerAfterimagePose* Pose, const bool bIncludeTransitioningWeapons, const FVector& WorldOffset)
{
	UNiagaraSystem* NiagaraSystem = Window.NiagaraOverride ? Window.NiagaraOverride.Get() : AfterimageNiagaraSystem.Get();
	if (Window.Type == ETerAfterimageType::Niagara && !NiagaraSystem)
	{
		return false;
	}
	if (Window.Type == ETerAfterimageType::Niagara && BodySamplingData
		&& !BodySamplingData->IsCompatible(AfterimageMesh.Get(), 0))
	{
		return false;
	}
	USkeletalMeshComponent* Source = SourceMesh.Get();
	USkeletalMesh* SourceAsset = Source ? Source->GetSkeletalMeshAsset() : nullptr;
	if (!IsValid(Source) || !Source->IsRegistered() || !SourceAsset)
	{
		return false;
	}

	FTerAfterimageSlot* SelectedSlot = nullptr;
	for (FTerAfterimageSlot& Slot : Pool)
	{
		if (!IsValid(Slot.Body.Mesh) || !Slot.Body.Mesh->IsRegistered())
		{
			continue;
		}
		if (Slot.ExpireTime < 0.0)
		{
			SelectedSlot = &Slot;
			break;
		}
	}
	// Preserve live snapshots and Niagara sampling; a full pool skips this capture.
	if (!SelectedSlot)
	{
		return false;
	}

	ReleaseSnapshot(*SelectedSlot);
	static const FName HeadBone(TEXT("head"));
	static const FName LeftFootBone(TEXT("foot_l"));
	static const FName RightFootBone(TEXT("foot_r"));
	const FVector FeetPosition = (Source->GetBoneLocation(LeftFootBone) + Source->GetBoneLocation(RightFootBone)) * 0.5 + WorldOffset;
	const FVector FeetToHead = Source->GetBoneLocation(HeadBone) + WorldOffset - FeetPosition;
	const FVector ProjectionAxis = FeetToHead / FMath::Max(FeetToHead.SizeSquared(), 1.0);
	// Kept for the dissolve Niagara spawned when this mesh snapshot expires.
	SelectedSlot->FeetPosition = FeetPosition;
	SelectedSlot->ProjectionAxis = ProjectionAxis;
	if (!CapturePart(SelectedSlot->Body, Source, AfterimageMesh.Get(), NiagaraSystem, Now, Window,
		FeetPosition, ProjectionAxis, BodySamplingData, Pose, nullptr, WorldOffset))
	{
		return false;
	}

	WeaponSources.Reset();
	if (bIncludeWeapons && WeaponPresentation.IsValid())
	{
		WeaponPresentation->GetHandPresentedMeshes(WeaponSources, Pose != nullptr || bIncludeTransitioningWeapons);
	}
	const int32 RequiredParts = AdditionalSources.Num() + WeaponSources.Num();
	while (SelectedSlot->Parts.Num() < RequiredParts)
	{
		SelectedSlot->Parts.AddDefaulted();
	}
	for (int32 Index = 0; Index < RequiredParts; ++Index)
	{
		UMeshComponent* PartSource = Index < AdditionalSources.Num()
			? AdditionalSources[Index].Get() : WeaponSources[Index - AdditionalSources.Num()].Get();
		const bool bPosedWeapon = Pose && WeaponSources.Contains(PartSource);
		if (!IsValid(PartSource) || !PartSource->IsRegistered()
			|| (!bPosedWeapon && (!PartSource->IsVisible() || PartSource->bHiddenInGame
				|| (PartSource->GetOwner() && PartSource->GetOwner()->IsHidden()))))
		{
			continue;
		}
		// 배열에서 무기를 직접 선택해도 손 도착/수납 규칙을 우회하지 않습니다.
		if (WeaponPresentation.IsValid() && WeaponPresentation->IsPresentedMesh(PartSource)
			&& !WeaponSources.Contains(PartSource))
		{
			continue;
		}
		// A hand weapon may also have been explicitly selected in the skeletal component array.
		if (Index >= AdditionalSources.Num() && (PartSource == Source || AdditionalSources.ContainsByPredicate(
			[PartSource](const TWeakObjectPtr<USkeletalMeshComponent>& Candidate) { return Candidate.Get() == PartSource; })))
		{
			continue;
		}
		UNiagaraSystem* PartSystem = Cast<UStaticMeshComponent>(PartSource)
			? WeaponStaticNiagaraSystem.Get() : AdditionalSkeletalNiagaraSystem.Get();
		CapturePart(SelectedSlot->Parts[Index], PartSource, nullptr, PartSystem, Now, Window, FeetPosition, ProjectionAxis,
			nullptr, Pose, SelectedSlot->Body.Mesh, WorldOffset);
	}
	WeaponSources.Reset();
	SelectedSlot->SpawnTime = GetAfterimageTime(Window.LifetimeTimeBasis);
	const float ScatterDuration = Window.Type == ETerAfterimageType::Niagara ? FMath::Max(0.0f, NiagaraScatterDuration) : 0.0f;
	const double SlotStart = SelectedSlot->SpawnTime;
	SelectedSlot->ExpireTime = SlotStart + Window.Lifetime + ScatterDuration;
	SelectedSlot->TimeBasis = Window.LifetimeTimeBasis;
	if (Window.Type == ETerAfterimageType::Mesh && Window.DissolveNiagara)
	{
		// Within the lifetime: the slot releases at expiry unless the dissolve has started.
		SelectedSlot->DissolveSystem = Window.DissolveNiagara;
		SelectedSlot->DissolveTime = SlotStart + FMath::Clamp(Window.DissolveStartTime, 0.0f, Window.Lifetime);
	}
	return true;
}

void UTerPlayerAfterimageComponent::PreparePartMesh(FTerAfterimagePart& Part, USkeletalMesh* SkeletalAsset,
	UStaticMesh* StaticAsset)
{
	const bool bNeedsPoseMesh = SkeletalAsset != nullptr;
	if (!IsValid(Part.Mesh) || !Part.Mesh->IsRegistered()
		|| bNeedsPoseMesh != Part.Mesh->IsA<UPoseableMeshComponent>())
	{
		if (IsValid(Part.Mesh))
		{
			Part.Mesh->DestroyComponent();
		}
		Part.Mesh = CreateSnapshotMesh(SkeletalAsset, StaticAsset);
		return;
	}
	UPoseableMeshComponent* Pose = Cast<UPoseableMeshComponent>(Part.Mesh);
	UStaticMeshComponent* StaticMesh = Cast<UStaticMeshComponent>(Part.Mesh);
	if ((Pose && Pose->GetSkinnedAsset() != SkeletalAsset) || (StaticMesh && StaticMesh->GetStaticMesh() != StaticAsset))
	{
		Part.Mesh->EmptyOverrideMaterials();
		if (Pose)
		{
			Pose->SetSkinnedAssetAndUpdate(SkeletalAsset);
		}
		else
		{
			StaticMesh->SetStaticMesh(StaticAsset);
		}
		ApplyAfterimageMaterial(*Part.Mesh);
	}
}

void UTerPlayerAfterimageComponent::ApplyAfterimageMaterial(UMeshComponent& Mesh) const
{
	UMaterialInterface* Material = AfterimageMaterial.Get();
	if (!Material)
	{
		return;
	}
	for (int32 MaterialIndex = 0; MaterialIndex < Mesh.GetNumMaterials(); ++MaterialIndex)
	{
		if (Mesh.GetMaterial(MaterialIndex) != Material)
		{
			Mesh.SetMaterial(MaterialIndex, Material);
		}
	}
	ReplaceOverlayMaterials(Mesh, Material);
}

void UTerPlayerAfterimageComponent::PrewarmPart(int32 PartIndex, UMeshComponent* Source)
{
	USkeletalMeshComponent* SkeletalSource = Cast<USkeletalMeshComponent>(Source);
	UStaticMeshComponent* StaticSource = Cast<UStaticMeshComponent>(Source);
	USkeletalMesh* SkeletalAsset = SkeletalSource ? SkeletalSource->GetSkeletalMeshAsset() : nullptr;
	UStaticMesh* StaticAsset = !SkeletalSource && StaticSource ? StaticSource->GetStaticMesh() : nullptr;
	if (PartIndex < 0 || (!SkeletalAsset && !StaticAsset))
	{
		return;
	}
	for (FTerAfterimageSlot& Slot : Pool)
	{
		if (Slot.Parts.Num() <= PartIndex)
		{
			Slot.Parts.SetNum(PartIndex + 1);
		}
		// A showing snapshot keeps its mesh; the next capture of this slot prepares it as before.
		FTerAfterimagePart& Part = Slot.Parts[PartIndex];
		if (!Part.bActive)
		{
			PreparePartMesh(Part, SkeletalAsset, StaticAsset);
		}
	}
}

void UTerPlayerAfterimageComponent::PrewarmAdditionalParts()
{
	for (int32 Index = 0; Index < AdditionalSources.Num(); ++Index)
	{
		PrewarmPart(Index, AdditionalSources[Index].Get());
	}
}

void UTerPlayerAfterimageComponent::PrewarmWeaponParts(FTerEquipmentSlot EquipmentSlot)
{
	const UTerWeaponPresentationComponent* Presentation = WeaponPresentation.Get();
	if (!bIncludeWeapons || !Presentation || Pool.IsEmpty())
	{
		return;
	}
	// Same meshes and order as UTerWeaponPresentationComponent::GetHandPresentedMeshes, so capture reuses these parts.
	TInlineComponentArray<UMeshComponent*> Meshes;
	if (const AActor* WeaponActor = Presentation->GetPresentedActor(EquipmentSlot))
	{
		WeaponActor->GetComponents(Meshes);
	}
	else if (UMeshComponent* Mesh = Presentation->GetPresentedMesh(EquipmentSlot))
	{
		Meshes.Add(Mesh);
	}
	for (int32 Index = 0; Index < Meshes.Num(); ++Index)
	{
		PrewarmPart(AdditionalSources.Num() + Index, Meshes[Index]);
	}
}

void UTerPlayerAfterimageComponent::HandleWeaponPresentationStateChanged(FTerEquipmentSlot EquipmentSlot,
	ETerWeaponPresentationState PresentationState)
{
	PrewarmWeaponParts(EquipmentSlot);
}

UNiagaraComponent* UTerPlayerAfterimageComponent::SpawnSnapshotNiagara(UMeshComponent& Mesh,
	const UPrimitiveComponent& Source, UNiagaraSystem* NiagaraSystem, UTerAfterimageSamplingData* SamplingData,
	float HoldTime, ETerTimeBasis TimeBasis, const FVector& FeetPosition, const FVector& ProjectionAxis)
{
	UNiagaraComponent* Niagara = UNiagaraFunctionLibrary::SpawnSystemAttached(NiagaraSystem, &Mesh,
		NAME_None, FVector::ZeroVector, FRotator::ZeroRotator, EAttachLocation::KeepRelativeOffset,
		false, false, ENCPoolMethod::ManualRelease);
	if (!Niagara)
	{
		return nullptr;
	}
	// Translucent particles write custom depth only when their material allows custom depth writes.
	CopyCustomDepth(Source, *Niagara);
	if (SamplingData)
	{
		// Only the texture reference/count are set. The baked texels stay in one shared GPU texture.
		static const FString SurfaceTextureParameter(TEXT("User.SurfaceSamples"));
		static const FName SurfaceCountParameter(TEXT("User.SurfaceSampleCount"));
		UNiagaraFunctionLibrary::SetTextureObject(Niagara, SurfaceTextureParameter, SamplingData->SampleTexture);
		Niagara->SetVariableInt(SurfaceCountParameter, SamplingData->SampleCount);
	}
	// Preserve the authored effect bounds while covering differently sized weapons and clothing.
	FBox Bounds = NiagaraSystem->GetFixedBounds();
	Bounds += Mesh.CalcBounds(FTransform::Identity).GetBox();
	Bounds += Source.Bounds.GetBox().TransformBy(Source.GetComponentTransform().ToInverseMatrixWithScale());
	const float ScatterDuration = FMath::Max(0.0f, NiagaraScatterDuration);
	const float ScatterStrength = FMath::Max(0.0f, NiagaraScatterStrength);
	const double MinScale = FMath::Max(Mesh.GetComponentScale().GetAbsMin(), UE_SMALL_NUMBER);
	Bounds = Bounds.ExpandBy(2.0 * ScatterStrength * ScatterDuration / MinScale);
	Niagara->SetSystemFixedBounds(Bounds);
	// Lifetime은 유지 시간이며, 입자 수명과 풀 반환 시간에는 ScatterDuration도 포함합니다.
	static const FName LifetimeParameter(TEXT("User.Lifetime"));
	static const FName ScatterDurationParameter(TEXT("User.ScatterDuration"));
	static const FName ScatterStrengthParameter(TEXT("User.ScatterStrength"));
	static const FName FadeStartParameter(TEXT("User.FadeStartHeight"));
	static const FName FadeEndParameter(TEXT("User.FadeEndHeight"));
	static const FName FeetOffsetParameter(TEXT("User.FeetOffset"));
	static const FName ProjectionAxisParameter(TEXT("User.ProjectionAxis"));
	Niagara->SetVariableFloat(LifetimeParameter, HoldTime);
	Niagara->SetVariableFloat(ScatterDurationParameter, ScatterDuration);
	Niagara->SetVariableFloat(ScatterStrengthParameter, ScatterStrength);
	const float StartHeight = FMath::Clamp(NiagaraFadeStartHeight, 0.0f, 1.0f);
	Niagara->SetVariableFloat(FadeStartParameter, StartHeight);
	Niagara->SetVariableFloat(FadeEndParameter, FMath::Clamp(NiagaraFadeEndHeight, StartHeight, 1.0f));
	Niagara->SetVariableVec3(FeetOffsetParameter, FeetPosition - Mesh.GetComponentLocation());
	Niagara->SetVariableVec3(ProjectionAxisParameter, ProjectionAxis);
	Niagara->SetForceSolo(TimeBasis != ETerTimeBasis::World);
	Niagara->SetCustomTimeDilation(TimeBasis != ETerTimeBasis::World ? GetNiagaraTimeDilation(Niagara, TimeBasis) : 1.0f);
	Niagara->AddTickPrerequisiteComponent(this);
	Niagara->SetVisibility(true);
	Niagara->Activate(true);
	return Niagara;
}

void UTerPlayerAfterimageComponent::BeginMeshDissolve(FTerAfterimageSlot& Slot)
{
	// Marked first so a failed spawn is not retried every tick.
	Slot.bDissolving = true;
	UNiagaraSystem* System = Slot.DissolveSystem;
	UMeshComponent* Mesh = Slot.Body.Mesh;
	if (!System || !Slot.Body.bActive || Slot.Body.Niagara || Slot.DissolveEffect || !IsValid(Mesh) || !Mesh->IsRegistered()
		|| !Mesh->IsA<UPoseableMeshComponent>())
	{
		return;
	}
	UTerAfterimageSamplingData* SamplingData = BodySamplingData && BodySamplingData->IsCompatible(AfterimageMesh.Get(), 0)
		? BodySamplingData.Get() : nullptr;
	// Body only, no hold: the particles scatter from the frozen pose while the meshes keep fading.
	Slot.DissolveEffect = SpawnSnapshotNiagara(*Mesh, *Mesh, System, SamplingData, 0.0f, Slot.TimeBasis,
		Slot.FeetPosition, Slot.ProjectionAxis);
	Slot.DissolveFrame = GFrameCounter;
}

bool UTerPlayerAfterimageComponent::CapturePart(FTerAfterimagePart& Part, UMeshComponent* Source,
	USkeletalMesh* SkeletalAsset, UNiagaraSystem* NiagaraSystem, double Now, const FTerAfterimageWindow& Window,
	const FVector& FeetPosition, const FVector& ProjectionAxis, UTerAfterimageSamplingData* SamplingData,
	const FTerAfterimagePose* CapturedPose, UMeshComponent* SnapshotBody, const FVector& WorldOffset)
{
	if (!IsValid(Source) || !Source->IsRegistered() || (Window.Type == ETerAfterimageType::Niagara && !NiagaraSystem))
	{
		return false;
	}
	USkeletalMeshComponent* SkeletalSource = Cast<USkeletalMeshComponent>(Source);
	UStaticMeshComponent* StaticSource = Cast<UStaticMeshComponent>(Source);
	USkeletalMeshComponent* PoseSource = SkeletalSource;
	if (SkeletalSource)
	{
		SkeletalAsset = SkeletalAsset ? SkeletalAsset : SkeletalSource->GetSkeletalMeshAsset();
		if (USkeletalMeshComponent* Leader = Cast<USkeletalMeshComponent>(SkeletalSource->LeaderPoseComponent.Get()))
		{
			PoseSource = Leader;
		}
		if (!SkeletalAsset || !PoseSource->GetSkeletalMeshAsset()
			|| PoseSource->GetBoneSpaceTransformsView().Num() != PoseSource->GetSkeletalMeshAsset()->GetRefSkeleton().GetNum())
		{
			return false;
		}
	}
	UStaticMesh* StaticAsset = StaticSource ? StaticSource->GetStaticMesh() : nullptr;
	if (!SkeletalAsset && !StaticAsset)
	{
		return false;
	}
	PreparePartMesh(Part, SkeletalAsset, StaticAsset);
	UPoseableMeshComponent* Pose = Cast<UPoseableMeshComponent>(Part.Mesh);
	UMeshComponent* Mesh = Part.Mesh;
	const bool bWeaponPose = CapturedPose && WeaponSources.Contains(Source);
	FTransform SnapshotTransform = Source->GetComponentTransform();
	SnapshotTransform.AddToTranslation(WorldOffset);
	Mesh->SetWorldTransform(SnapshotTransform);
	// The visible source, not the leader pose mesh: hidden leaders are never stencil-masked.
	CopyCustomDepth(*Source, *Mesh);
	if (Pose)
	{
		// Leader Pose/Copy Pose components are copied using the source's evaluated bone transforms.
		// Cloth simulation and material WPO are intentionally not baked into this snapshot.
		Pose->CopyPoseFromSkeletalComponent(PoseSource);
		if (CapturedPose && !bWeaponPose)
		{
			const FReferenceSkeleton& PartSkeleton = SkeletalAsset->GetRefSkeleton();
			for (int32 Index = 0; Index < PartSkeleton.GetNum(); ++Index)
			{
				const int32 PoseIndex = CapturedPose->Skeleton->FindBoneIndex(PartSkeleton.GetBoneName(Index));
				if (PoseIndex != INDEX_NONE)
				{
					Pose->BoneSpaceTransforms[Index] = CapturedPose->LocalTransforms[PoseIndex];
				}
			}
		}
		Pose->RefreshBoneTransforms();
	}
	if (bWeaponPose)
	{
		// Weapons can have an actor root and intermediate presentation components before the hand socket.
		const USceneComponent* Child = Source;
		while (const USceneComponent* Parent = Child->GetAttachParent())
		{
			const USkeletalMeshComponent* ParentMesh = Cast<USkeletalMeshComponent>(Parent);
			if (ParentMesh && ParentMesh->GetOwner() == GetOwner())
			{
				const FName SocketName = Child->GetAttachSocketName();
				const USkeletalMeshSocket* Socket = ParentMesh->GetSocketByName(SocketName);
				int32 BoneIndex = CapturedPose->Skeleton->FindBoneIndex(Socket ? Socket->BoneName : SocketName);
				if (SnapshotBody && BoneIndex != INDEX_NONE)
				{
					// The merged snapshot mesh can omit weapon bones even when its skeleton exposes the socket.
					FTransform SocketTransform = Socket ? Socket->GetSocketLocalTransform() : FTransform::Identity;
					while (BoneIndex != INDEX_NONE)
					{
						SocketTransform = SocketTransform * CapturedPose->LocalTransforms[BoneIndex];
						BoneIndex = CapturedPose->Skeleton->GetParentIndex(BoneIndex);
					}
					FTransform AttachmentTransform = Child->GetRelativeTransform();
					WeaponPresentation->GetActionAttachmentTransform(Child, AttachmentTransform);
					Mesh->SetWorldTransform(Source->GetComponentTransform().GetRelativeTransform(Child->GetComponentTransform())
						* AttachmentTransform * SocketTransform * SnapshotBody->GetComponentTransform());
				}
				break;
			}
			Child = Parent;
		}
	}

	if (Window.Type == ETerAfterimageType::Niagara)
	{
		// Niagara samples the pose mesh; the mesh itself is never drawn.
		Mesh->SetVisibility(false);
		Part.Niagara = SpawnSnapshotNiagara(*Mesh, *Source, NiagaraSystem, SamplingData, Window.Lifetime,
			Window.LifetimeTimeBasis, FeetPosition, ProjectionAxis);
		if (!Part.Niagara)
		{
			return false;
		}
	}
	else
	{
		UMaterialInterface* Material = Window.MaterialOverride ? Window.MaterialOverride.Get() : AfterimageMaterial.Get();
		// 본체와 추가 부위 모두 실제 슬롯을 확인하여 같은 잔상 머티리얼을 적용합니다.
		bool bMaterialChanged = false;
		for (int32 MaterialIndex = 0; MaterialIndex < Mesh->GetNumMaterials(); ++MaterialIndex)
		{
			if (Mesh->GetMaterial(MaterialIndex) != Material)
			{
				Mesh->SetMaterial(MaterialIndex, Material);
				bMaterialChanged = true;
			}
		}
		// 머티리얼이 바뀔 때만 오버레이도 맞춥니다. 같은 머티리얼로 반복 캡처할 때는 배열을 만들지 않습니다.
		if (bMaterialChanged)
		{
			ReplaceOverlayMaterials(*Mesh, Material);
		}
		// Shared afterimage material: CPD 0 = game-time start, CPD 1 = lifetime in seconds.
		Mesh->SetCustomPrimitiveDataFloat(0, static_cast<float>(Now));
		Mesh->SetCustomPrimitiveDataFloat(1, Window.Lifetime);
		// 모든 부위가 몸 기준의 머리~발 weight를 공유합니다. 옷/무기에 head/foot 본이 없어도 같은 fade를 사용합니다.
		Mesh->SetCustomPrimitiveDataVector3(2, FeetPosition);
		Mesh->SetCustomPrimitiveDataVector3(6, ProjectionAxis);
		Mesh->SetVisibility(true);
	}
	Part.bActive = true;
	return true;
}

void UTerPlayerAfterimageComponent::ReleaseSnapshot(FTerAfterimageSlot& Slot)
{
	ReleaseNiagara(Slot.Body);
	ExpireSnapshotMesh(Slot.Body.Mesh);
	Slot.Body.bActive = false;
	for (FTerAfterimagePart& Part : Slot.Parts)
	{
		ReleaseNiagara(Part);
		ExpireSnapshotMesh(Part.Mesh);
		Part.bActive = false;
	}
	// A dissolve still waiting for its hand-off is stopped with the slot (reset or invalid mesh only).
	ReleaseNiagaraComponent(Slot.DissolveEffect);
	Slot.DissolveEffect = nullptr;
	Slot.ExpireTime = -1.0;
	Slot.bDissolving = false;
	Slot.DissolveSystem = nullptr;
}

void UTerPlayerAfterimageComponent::HandOffDissolve(FTerAfterimageSlot& Slot)
{
	UNiagaraComponent* Niagara = Slot.DissolveEffect;
	Slot.DissolveEffect = nullptr;
	if (!IsValid(Niagara))
	{
		return;
	}
	// The burst has sampled the frozen pose, so the effect no longer needs the pose mesh: it stays where it is,
	// finishes on its own, and the slot follows only the mesh lifetime.
	Niagara->DetachFromComponent(FDetachmentTransformRules::KeepWorldTransform);
	DissolveEffects.Add({ Niagara, Slot.TimeBasis });
}

bool UTerPlayerAfterimageComponent::UpdateDissolveEffects()
{
	for (int32 Index = DissolveEffects.Num() - 1; Index >= 0; --Index)
	{
		UNiagaraComponent* Niagara = DissolveEffects[Index].Niagara;
		if (!IsValid(Niagara) || Niagara->IsComplete())
		{
			ReleaseNiagaraComponent(Niagara);
			DissolveEffects.RemoveAtSwap(Index, 1, EAllowShrinking::No);
		}
		else if (DissolveEffects[Index].TimeBasis != ETerTimeBasis::World)
		{
			Niagara->SetCustomTimeDilation(GetNiagaraTimeDilation(Niagara, DissolveEffects[Index].TimeBasis));
		}
	}
	return !DissolveEffects.IsEmpty();
}

void UTerPlayerAfterimageComponent::HideSnapshotMeshes()
{
	for (FTerAfterimageSlot& Slot : Pool)
	{
		if (IsValid(Slot.Body.Mesh))
		{
			Slot.Body.Mesh->SetVisibility(false);
		}
		for (FTerAfterimagePart& Part : Slot.Parts)
		{
			if (IsValid(Part.Mesh))
			{
				Part.Mesh->SetVisibility(false);
			}
		}
	}
}

void UTerPlayerAfterimageComponent::ReleaseNiagara(FTerAfterimagePart& Part)
{
	UNiagaraComponent* Niagara = Part.Niagara;
	Part.Niagara = nullptr;
	ReleaseNiagaraComponent(Niagara);
}

void UTerPlayerAfterimageComponent::ReleaseNiagaraComponent(UNiagaraComponent* Niagara)
{
	if (!IsValid(Niagara))
	{
		return;
	}
	Niagara->DeactivateImmediate();
	Niagara->RemoveTickPrerequisiteComponent(this);
	Niagara->DetachFromComponent(FDetachmentTransformRules::KeepWorldTransform);
	Niagara->SetCustomTimeDilation(1.0f);
	Niagara->SetForceSolo(false);
	Niagara->ClearSystemFixedBounds();
	if (Niagara->PoolingMethod == ENCPoolMethod::ManualRelease)
	{
		Niagara->ReleaseToPool();
	}
	else
	{
		Niagara->DestroyComponent();
	}
}

float UTerPlayerAfterimageComponent::GetNiagaraTimeDilation(const UNiagaraComponent* Niagara, ETerTimeBasis TimeBasis) const
{
	const UWorld* World = GetWorld();
	const AActor* EffectOwner = Niagara->GetOwner();
	const float OwnerDilation = EffectOwner ? EffectOwner->CustomTimeDilation : 1.0f;
	const float TickDelta = World->GetDeltaSeconds() * OwnerDilation;
	const AActor* Player = GetOwner();
	const auto* Time = World->GetSubsystem<UTerTimeControlSubsystem>();
	const float DesiredDelta = Time ? Time->GetDeltaSeconds(TimeBasis) : TerTime::GetDeltaSeconds(World->GetDeltaSeconds(),
		World->GetTime().GetDeltaRealTimeSeconds(), TimeBasis, Player ? Player->CustomTimeDilation : 1.0f);
	return DesiredDelta / FMath::Max(TickDelta, UE_SMALL_NUMBER);
}

void UTerPlayerAfterimageComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	ResetAfterimages();
	Super::EndPlay(EndPlayReason);
}

void UTerPlayerAfterimageComponent::OnUnregister()
{
#if WITH_EDITOR
	if (GetWorld() && GetWorld()->WorldType == EWorldType::EditorPreview)
	{
		ResetAfterimages();
	}
#endif
	Super::OnUnregister();
}

void UTerPlayerAfterimageComponent::ResetAfterimages()
{
	SetComponentTickEnabled(false);
#if WITH_EDITOR
	PreviewPlayerTimeClock = FTerTimeClock();
	PreviewPlayerTime = 0.0;
#endif
	Windows.Reset();
	if (USkeletalMeshComponent* Source = SourceMesh.Get())
	{
		RemoveTickPrerequisiteComponent(Source);
	}
	SourceMesh.Reset();
	for (const TWeakObjectPtr<USkeletalMeshComponent>& Source : AdditionalSources)
	{
		if (Source.IsValid())
		{
			RemoveTickPrerequisiteComponent(Source.Get());
		}
	}
	AdditionalSources.Reset();
	if (UTerWeaponPresentationComponent* Presentation = WeaponPresentation.Get())
	{
		RemoveTickPrerequisiteComponent(Presentation);
		Presentation->OnWeaponPresentationStateChanged.RemoveDynamic(this, &ThisClass::HandleWeaponPresentationStateChanged);
	}
	WeaponPresentation.Reset();
	WeaponSources.Reset();
	if (MeshLoadHandle)
	{
		MeshLoadHandle->CancelHandle();
		MeshLoadHandle.Reset();
	}
	if (NiagaraLoadHandle)
	{
		NiagaraLoadHandle->CancelHandle();
		NiagaraLoadHandle.Reset();
	}
	for (const FTerAfterimageEffect& Effect : DissolveEffects)
	{
		ReleaseNiagaraComponent(Effect.Niagara);
	}
	DissolveEffects.Reset();
	for (FTerAfterimageSlot& Slot : Pool)
	{
		ReleaseSnapshot(Slot);
		if (IsValid(Slot.Body.Mesh))
		{
			Slot.Body.Mesh->DestroyComponent();
		}
		for (FTerAfterimagePart& Part : Slot.Parts)
		{
			if (IsValid(Part.Mesh))
			{
				Part.Mesh->DestroyComponent();
			}
		}
	}
	Pool.Reset();
}
