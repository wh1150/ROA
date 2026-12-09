#include "World/Event/TerAreaTransitionEffectPresenter.h"

#include "Components/AudioComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/ArrowComponent.h"
#include "Components/BillboardComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/LightComponent.h"
#include "Components/PostProcessComponent.h"
#include "Components/ModelComponent.h"
#include "Components/ShapeComponent.h"
#include "Components/RectLightComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/SkyLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/DirectionalLight.h"
#include "Engine/SkyLight.h"
#include "Engine/World.h"
#include "Engine/Level.h"
#include "EngineUtils.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Kismet/GameplayStatics.h"
#include "Kismet/KismetSystemLibrary.h"
#include "Engine/Texture.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "Materials/MaterialParameterCollection.h"
#include "Materials/MaterialParameterCollectionInstance.h"
#include "Physics/TerPhysics.h"
#include "ProfilingDebugging/CpuProfilerTrace.h"
#include "Sound/TerSoundCatalogComponent.h"
#include "Sound/TerSoundSubsystem.h"
#include "TerLogChannels.h"
#include "TimerManager.h"
#include "World/Event/TerTransitionDitherComponent.h"
#include "World/Event/TerTransitionActorFilter.h"
#include "World/Reset/TerWorldResetSubsystem.h"

namespace TerAreaTransitionEffectPresenterPrivate
{
	const FName CoverStartTimeName(TEXT("CoverStartTime"));
	const FName RevealStartTimeName(TEXT("RevealStartTime"));
	const FName CoverDurationName(TEXT("CoverDuration"));
	const FName RevealDurationName(TEXT("RevealDuration"));
	const FName OriginWorldName(TEXT("OriginWorld"));
	const FName ScrollName(TEXT("Scroll"));
	const FName BoundsName(TEXT("Bounds"));
	const FName StepStartName(TEXT("StepStart"));
	const FName StepDirName(TEXT("StepDir"));
	const FName StepAlongName(TEXT("StepAlong"));
	const FName StepSizeName(TEXT("StepSize"));
	const FName StepDurationName(TEXT("StepDuration"));
	const FName RoomTimeAName(TEXT("RoomTimeA"));
	const FName RoomTimeBName(TEXT("RoomTimeB"));
	const FName RoomModeAName(TEXT("RoomModeA"));
	const FName RoomModeBName(TEXT("RoomModeB"));

	// Map wave MID parameters (M_TerAreaTransitionWorldWave).
	const FName ExcludeStencilName(TEXT("ExcludeStencil"));
	const FName FrontSpeedName(TEXT("FrontSpeed"));
	const FName MapRadiusName(TEXT("MapRadius"));
	const FName MapRevealDelayName(TEXT("MapRevealDelay"));
	const FName VoidFadeTimeName(TEXT("VoidFadeTime"));
	const FName TileInTimeName(TEXT("TileInTime"));
	const FName TileSizeName(TEXT("TileSize"));
	const FName EndPulseStartName(TEXT("EndPulseStart"));
	const FName EndPulseSpeedName(TEXT("EndPulseSpeed"));
	const FName EndPulseRadiusName(TEXT("EndPulseRadius"));

	// Holo player MID / restore overlay MID parameters.
	const FName SolidStartName(TEXT("SolidStart"));
	const FName SolidTimeName(TEXT("SolidTime"));
	const FName DitherOriginName(TEXT("DitherOrigin"));
	const FName DitherFrontStartName(TEXT("DitherFrontStart"));
	const FName DitherFrontSpeedName(TEXT("DitherFrontSpeed"));
	const FName DitherBandName(TEXT("DitherBand"));

	/** Actor tags that override the object / terrain size rule of the map wave. */
	const FName ObjectTag(TEXT("TerTransitionObject"));
	const FName TerrainTag(TEXT("TerTransitionTerrain"));

	const FName VoidFogStrengthName(TEXT("VoidFogStrength"));
	const FName VoidFogEndName(TEXT("VoidFogEnd"));

	/** Large static actors whose top is at most this far above the room floor count as ground (map tiles, never dithered). */
	constexpr double GroundHeightTolerance = 150.0;

	/** Restore overlay dither band (cm). */
	constexpr float PlayerRestoreBand = 60.0f;

	constexpr float RescanInterval = 0.5f;
	/** Below the capsule bottom: how far down an airborne start looks for the ground. */
	constexpr double GroundTraceDepth = 2000.0;
	constexpr double CurrentFloorFeetTolerance = 5.0;
	constexpr double DebugMoveZ = 92.0;
	/** Diagonal factor for the wave arrival at the room corner. */
	constexpr double Diagonal = 1.415;
	constexpr float PhaseSoundFadeOutTime = 0.25f;

	UClass* GetLandscapeProxyClass()
	{
		// Landscape is not a TerGame dependency; resolve the class only when the module is loaded.
		static TWeakObjectPtr<UClass> Cached;
		if (!Cached.IsValid())
		{
			Cached = FindObject<UClass>(nullptr, TEXT("/Script/Landscape.LandscapeProxy"));
		}
		return Cached.Get();
	}

	URectLightComponent* MakeRectLight(AActor* Owner, USceneComponent* Parent, FName Name, const FVector& Location, float Width, bool bShadows)
	{
		URectLightComponent* Light = Owner->CreateDefaultSubobject<URectLightComponent>(Name);
		Light->SetupAttachment(Parent);
		Light->SetRelativeLocation(Location);
		Light->SetRelativeRotation(FRotator(-90.0, 0.0, 0.0));
		Light->SourceWidth = Width;
		Light->SourceHeight = 60.0f;
		Light->Intensity = 0.0f;
		Light->bUseTemperature = true;
		Light->Temperature = 6500.0f;
		Light->AttenuationRadius = 2500.0f;
		Light->CastShadows = bShadows;
		Light->SetVisibleFlag(false);
		return Light;
	}

	FLinearColor SideVector(const FTerTransitionRoomSim& Sim, double FTerTransitionRoomSim::FSide::*Field)
	{
		return FLinearColor(static_cast<float>(Sim.Sides[0].*Field), static_cast<float>(Sim.Sides[1].*Field),
			static_cast<float>(Sim.Sides[2].*Field), static_cast<float>(Sim.Sides[3].*Field));
	}

	bool OverlapsRenderBounds(const AActor* Actor, const FVector& Center, const FVector& Extent, double CylinderRadius = 0.0)
	{
		if (!IsValid(Actor) || Actor->IsHidden())
		{
			return false;
		}

		const FBox Range(Center - Extent, Center + Extent);
		TInlineComponentArray<UPrimitiveComponent*> Primitives(Actor);
		for (const UPrimitiveComponent* Primitive : Primitives)
		{
			// Collision shapes, editor helpers and level BSP are not individually rendered actor geometry.
			if (!Primitive->IsRegistered() || !Primitive->IsVisible() || Primitive->bHiddenInGame
				|| !Primitive->ShouldRender() || Primitive->IsA<UShapeComponent>()
				|| Primitive->IsA<UArrowComponent>() || Primitive->IsA<UBillboardComponent>()
				|| Primitive->IsA<UModelComponent>())
			{
				continue;
			}

			const FBox Bounds = Primitive->Bounds.GetBox();
			if (!Bounds.IsValid || Bounds.Min.ContainsNaN() || Bounds.Max.ContainsNaN())
			{
				continue;
			}
			if (Range.Intersect(Bounds))
			{
				return true;
			}
			const double NearX = FMath::Clamp(Center.X, Bounds.Min.X, Bounds.Max.X) - Center.X;
			const double NearY = FMath::Clamp(Center.Y, Bounds.Min.Y, Bounds.Max.Y) - Center.Y;
			if (CylinderRadius > 0.0 && FMath::Square(NearX) + FMath::Square(NearY) < FMath::Square(CylinderRadius))
			{
				return true;
			}
		}
		return false;
	}
}

ATerAreaTransitionEffectPresenter::ATerAreaTransitionEffectPresenter()
{
	using namespace TerAreaTransitionEffectPresenterPrivate;

	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bStartWithTickEnabled = false;
	PrimaryActorTick.TickGroup = TG_PostPhysics;

	RoomRoot = CreateDefaultSubobject<USceneComponent>(TEXT("RoomRoot"));
	RoomRoot->SetupAttachment(RootComponent);
	RoomRoot->SetRelativeLocation(FVector(0.0, 0.0, -90.0));
	// The room shader lays tiles out on world axes; instance axes must not inherit the spawn yaw.
	RoomRoot->SetUsingAbsoluteRotation(true);

	Room = CreateDefaultSubobject<UInstancedStaticMeshComponent>(TEXT("Room"));
	Room->SetupAttachment(RoomRoot);
	Room->SetCollisionProfileName(UCollisionProfile::NoCollision_ProfileName);
	Room->CastShadow = false;
	Room->BoundsScale = 2.0f;
	Room->NumCustomDataFloats = 5;
	Room->SetVisibleFlag(false);

	CeilingBlocks = CreateDefaultSubobject<UInstancedStaticMeshComponent>(TEXT("CeilingBlocks"));
	CeilingBlocks->SetupAttachment(RoomRoot);
	CeilingBlocks->SetCollisionProfileName(UCollisionProfile::NoCollision_ProfileName);
	CeilingBlocks->CastShadow = false;
	CeilingBlocks->BoundsScale = 2.0f;
	CeilingBlocks->NumCustomDataFloats = 6;
	CeilingBlocks->SetVisibleFlag(false);

	UnderPlane = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("UnderPlane"));
	UnderPlane->SetupAttachment(RoomRoot);
	UnderPlane->SetCollisionProfileName(UCollisionProfile::NoCollision_ProfileName);
	UnderPlane->CastShadow = false;
	UnderPlane->SetRelativeLocation(FVector(0.0, 0.0, -40.0));
	UnderPlane->SetRelativeScale3D(FVector(40.0, 40.0, 1.0));
	UnderPlane->SetVisibleFlag(false);

	KeyLight = MakeRectLight(this, RoomRoot, TEXT("KeyLight"), FVector(0.0, 0.0, 570.0), 420.0f, true);
	FillLightA = MakeRectLight(this, RoomRoot, TEXT("FillLightA"), FVector(0.0, 320.0, 570.0), 420.0f, false);
	FillLightB = MakeRectLight(this, RoomRoot, TEXT("FillLightB"), FVector(0.0, -320.0, 570.0), 420.0f, false);
	ConfigureRoomIsolation();

	PostProcess = CreateDefaultSubobject<UPostProcessComponent>(TEXT("PostProcess"));
	PostProcess->SetupAttachment(RootComponent);
	PostProcess->bUnbound = true;

	SoundCatalogComponent = CreateDefaultSubobject<UTerSoundCatalogComponent>(TEXT("SoundCatalogComponent"));

	HideObjectTypes = {
		UEngineTypes::ConvertToObjectType(ECC_WorldStatic),
		UEngineTypes::ConvertToObjectType(ECC_WorldDynamic),
		UEngineTypes::ConvertToObjectType(ECC_Pawn),
		UEngineTypes::ConvertToObjectType(ECC_PhysicsBody),
		UEngineTypes::ConvertToObjectType(TerObjectType::Enemy),
	};
}

void ATerAreaTransitionEffectPresenter::BeginPlay()
{
	Super::BeginPlay();

	// Reapply after Blueprint component templates and construction overrides have been loaded.
	ConfigureRoomIsolation();

	if (bUseRoom && bUseMapWave && PatternMaterial)
	{
		SetupMapWave();
	}
	else if (PatternMaterial)
	{
		PostProcess->AddOrUpdateBlendable(PatternMaterial, 1.0f);
	}
	if (bUseRoom && FlashMaterial)
	{
		PostProcess->AddOrUpdateBlendable(FlashMaterial, 1.0f);
	}
	// Assets live on actor properties: native component templates in Blueprint children do not reliably keep them.
	if (RoomTileMesh)
	{
		Room->SetStaticMesh(RoomTileMesh);
		CeilingBlocks->SetStaticMesh(RoomTileMesh);
	}
	if (CeilingBlockMaterial)
	{
		CeilingBlocks->SetMaterial(0, CeilingBlockMaterial);
	}
	if (UnderPlaneMesh)
	{
		UnderPlane->SetStaticMesh(UnderPlaneMesh);
	}
	if (UnderPlaneMaterial)
	{
		UnderPlane->SetMaterial(0, UnderPlaneMaterial);
	}
	BuildRoomInstances();
	BuildCeilingBlocks();
	SetRoomVisible(false);

	if (bDebugAutoRun)
	{
		StartCover(FGuid::NewGuid(), FGuid::NewGuid());
	}
}

void ATerAreaTransitionEffectPresenter::ConfigureRoomIsolation()
{
	// Channel 1 is reserved for this presenter's room; map and player components are untouched.
	UPrimitiveComponent* Primitives[] =
	{
		Room.Get(), CeilingBlocks.Get(), UnderPlane.Get()
	};
	for (UPrimitiveComponent* Primitive : Primitives)
	{
		Primitive->SetLightingChannels(false, true, false);
		Primitive->SetReceivesDecals(false);
	}

	URectLightComponent* Lights[] =
	{
		KeyLight.Get(), FillLightA.Get(), FillLightB.Get()
	};
	for (URectLightComponent* Light : Lights)
	{
		Light->SetLightingChannels(false, true, false);
	}
}

void ATerAreaTransitionEffectPresenter::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	CleanupAll();
	Super::EndPlay(EndPlayReason);
}

void ATerAreaTransitionEffectPresenter::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);

	const double Now = GetWorld()->GetTimeSeconds();
	const bool bActive = State == ETerAreaTransitionEffectState::Covering || State == ETerAreaTransitionEffectState::Isolated
		|| State == ETerAreaTransitionEffectState::Revealing;
	if (bActive && bFollowPlayer && !bUseRoom)
	{
		if (const APawn* Pawn = GetPlayerPawn())
		{
			SetActorLocation(Pawn->GetActorLocation(), false, nullptr, ETeleportType::TeleportPhysics);
		}
	}
	WriteOriginMPC();
	if (bUseRoom && bActive)
	{
		UpdateLights(Now);
	}
	if (bUseRoom && (State == ETerAreaTransitionEffectState::Covering || State == ETerAreaTransitionEffectState::Isolated))
	{
		TickRoom(Now);
	}
	if (UsesMapWave() && (State == ETerAreaTransitionEffectState::Covering || State == ETerAreaTransitionEffectState::Revealing))
	{
		TickMapWave(Now);
	}
	if (PlayerRestoreMID)
	{
		// The restore dither front stays on the player while it runs during the reveal.
		PlayerRestoreMID->SetVectorParameterValue(TerAreaTransitionEffectPresenterPrivate::DitherOriginName, FLinearColor(GetPlayerFeet()));
	}
}

void ATerAreaTransitionEffectPresenter::StartCover_Implementation(FGuid RequestId, FGuid PhaseId)
{
	if (State != ETerAreaTransitionEffectState::Idle && State != ETerAreaTransitionEffectState::Revealed)
	{
		UE_LOG(LogTer, Warning, TEXT("%s: StartCover ignored (not idle)."), *GetName());
		return;
	}
	CoverRequestId = RequestId;
	CoverPhaseId = PhaseId;
	ClearTimers();
	ClearPlayerRestoreOverlays();
	RestorePlayer();
	RestorePlayerStencil();
	RestoreHidden();
	RestoreLights();

	const double Now = GetWorld()->GetTimeSeconds();
	CoverStartTime = Now;
	RevealStartTime = -1.0;
	if (bUseRoom)
	{
		ComputeRoomConfig();
		WriteMapWaveParams();
	}
	else
	{
		EffectiveCoverDuration = FMath::Max(CoverDuration, 0.05f);
		EffectiveRevealDuration = FMath::Max3(RevealDuration, 0.05f, GetPlayerRestoreDuration());
	}
	SetMPCScalar(TerAreaTransitionEffectPresenterPrivate::CoverStartTimeName, static_cast<float>(Now));
	SetMPCScalar(TerAreaTransitionEffectPresenterPrivate::RevealStartTimeName, -1.0f);
	SetMPCScalar(TerAreaTransitionEffectPresenterPrivate::CoverDurationName, EffectiveCoverDuration);
	SetMPCScalar(TerAreaTransitionEffectPresenterPrivate::RevealDurationName, EffectiveRevealDuration);

	State = ETerAreaTransitionEffectState::Covering;
	SetActorTickEnabled(true);
	ApplyGhost();
	if (bUseRoom)
	{
		AlignToPawn();
		RoomRoot->SetWorldRotation(FRotator::ZeroRotator);
		RoomSim.Reset(RoomLimits.RoomHalf);
		Scroll = FVector2D::ZeroVector;
		WriteRoomMPC();
		SetRoomVisible(true);
		StartCandidateTracking();
		if (UsesMapWave())
		{
			// Terrain flips to tiles with the wave and is hidden once isolated; moving objects dissolve out as the front passes them.
			MarkPlayerStencil();
			CollectDissolveActors();
			ScheduleGroundDither();
			// Enemies spawn after the map has formed, dithering in (released at reveal end).
			UTerWorldResetSubsystem* Reset = GetWorld()->GetSubsystem<UTerWorldResetSubsystem>();
			if (Reset && !bHeldSpawns)
			{
				bHeldSpawns = Reset->BeginEnemySpawnHold(this);
			}
			GetWorldTimerManager().SetTimer(RescanTimer, this, &ThisClass::HandleRescanTimer, TerAreaTransitionEffectPresenterPrivate::RescanInterval, true);
		}
		else
		{
			HideRoomActors();
		}
		DimLights();
		UpdateLights(Now);
	}
	if (HoloPlayerMaterial)
	{
		if (PlayerSwapDelay > 0.0f)
		{
			GetWorldTimerManager().SetTimer(SwapTimer, this, &ThisClass::HandleSwapTimer, PlayerSwapDelay);
		}
		else
		{
			SwapPlayer();
		}
	}
	GetWorldTimerManager().SetTimer(CoverTimer, this, &ThisClass::HandleCoverTimer, EffectiveCoverDuration);
	StartCoverSounds();
	OnCoverBegin();
}

void ATerAreaTransitionEffectPresenter::ApplySpatialOffset(const FVector& Offset)
{
	Super::ApplySpatialOffset(Offset);
	WriteOriginMPC();
	if (bUseRoom && (State == ETerAreaTransitionEffectState::Covering || State == ETerAreaTransitionEffectState::Isolated))
	{
		// Preserve the completed room and its scroll; isolate the destination before the pawn can see it.
		RefreshRenderCandidates();
		HideRoomActors();
	}
}

void ATerAreaTransitionEffectPresenter::StartReveal_Implementation(FGuid RequestId, FGuid PhaseId)
{
	if (State != ETerAreaTransitionEffectState::Covering && State != ETerAreaTransitionEffectState::Isolated)
	{
		UE_LOG(LogTer, Warning, TEXT("%s: StartReveal ignored (not covering/isolated)."), *GetName());
		return;
	}
	RevealRequestId = RequestId;
	RevealPhaseId = PhaseId;
	FTimerManager& Timers = GetWorldTimerManager();
	Timers.ClearTimer(CoverTimer);
	Timers.ClearTimer(DebugLoadTimer);
	Timers.ClearTimer(SwapTimer);
	Timers.ClearTimer(RescanTimer);
	Timers.ClearTimer(GroundHiddenTimer);
	StopCandidateTracking();
	CancelGroundDithers();
	if (UsesMapWave())
	{
		// Terrain comes back as tiles; static props and moving objects stay hidden until their appearance dither is ready.
		RestoreHiddenStatic();
	}

	RevealStartTime = GetWorld()->GetTimeSeconds();
	SetMPCScalar(TerAreaTransitionEffectPresenterPrivate::RevealStartTimeName, static_cast<float>(RevealStartTime));
	State = ETerAreaTransitionEffectState::Revealing;
	if (bPlayerSwapped && PlayerHoloMID && PlayerSolidTime > 0.0f)
	{
		// The holo player turns back into a solid silhouette first (its cover fade runs backwards), then dithers to its own materials.
		PlayerHoloMID->SetScalarParameterValue(TerAreaTransitionEffectPresenterPrivate::SolidStartName, static_cast<float>(RevealStartTime));
		PlayerHoloMID->SetScalarParameterValue(TerAreaTransitionEffectPresenterPrivate::SolidTimeName, PlayerSolidTime);
		Timers.SetTimer(PlayerRestoreTimer, this, &ThisClass::HandlePlayerSolidTimer, PlayerSolidTime);
	}
	else
	{
		HandlePlayerSolidTimer();
	}
	Timers.SetTimer(RevealTimer, this, &ThisClass::HandleRevealTimer, EffectiveRevealDuration);
	StopTransitionSounds(TerAreaTransitionEffectPresenterPrivate::PhaseSoundFadeOutTime);
	StartRevealSounds();
	OnRevealBegin();
}

void ATerAreaTransitionEffectPresenter::Abort_Implementation(FGuid RequestId)
{
	CleanupAll();
	State = ETerAreaTransitionEffectState::Idle;
	OnAborted();
	if (bDebugAutoRun)
	{
		Destroy();
	}
}

void ATerAreaTransitionEffectPresenter::DebugStartCover()
{
	StartCover(FGuid::NewGuid(), FGuid::NewGuid());
}

void ATerAreaTransitionEffectPresenter::DebugAbort()
{
	Abort(FGuid());
}

void ATerAreaTransitionEffectPresenter::DebugReleaseHold()
{
	if (State == ETerAreaTransitionEffectState::Isolated)
	{
		HandleDebugLoaded();
	}
	else if (State == ETerAreaTransitionEffectState::Covering)
	{
		StartReveal(FGuid::NewGuid(), FGuid::NewGuid());
	}
}

void ATerAreaTransitionEffectPresenter::HandleCoverTimer()
{
	if (State != ETerAreaTransitionEffectState::Covering)
	{
		return;
	}
	State = ETerAreaTransitionEffectState::Isolated;
	// Moving objects still dithering, or not reached by the object front yet (cut short), go now.
	FinishDisappearingDithers();
	for (const TWeakObjectPtr<AActor>& Pending : PendingDissolve)
	{
		if (AActor* Actor = Pending.Get(); Actor && !Actor->IsHidden())
		{
			HideActor(Actor, true);
		}
	}
	PendingDissolve.Reset();
	if (bUseRoom)
	{
		HideRoomActors();
		GetWorldTimerManager().SetTimer(RescanTimer, this, &ThisClass::HandleRescanTimer, TerAreaTransitionEffectPresenterPrivate::RescanInterval, true);
	}
	if (bDebugAutoRun && !bHoldIsolation)
	{
		GetWorldTimerManager().SetTimer(DebugLoadTimer, this, &ThisClass::HandleDebugLoaded, FMath::Max(DebugLoadSeconds, 0.01f));
	}
	StopTransitionSounds(TerAreaTransitionEffectPresenterPrivate::PhaseSoundFadeOutTime);
	PlayTransitionSound(TransitionSounds.IsolationLock);
	PlayTransitionSound(TransitionSounds.IsolationLoop);

	OnIsolated();
	OnCovered.Broadcast();
	// The receiver may advance (even start the reveal) synchronously inside this call; nothing follows it.
	ReportPhaseComplete(CoverRequestId, CoverPhaseId);
}

void ATerAreaTransitionEffectPresenter::HandleRevealTimer()
{
	if (State != ETerAreaTransitionEffectState::Revealing)
	{
		return;
	}
	const FGuid RequestId = RevealRequestId;
	const FGuid PhaseId = RevealPhaseId;
	const bool bDestroyAfter = bDebugAutoRun;
	ReleaseSpawnHold(true);
	CleanupAll();
	State = ETerAreaTransitionEffectState::Revealed;
	OnRevealEnd();
	OnRevealed.Broadcast();
	ReportPhaseComplete(RequestId, PhaseId);
	if (bDestroyAfter && IsValid(this))
	{
		Destroy();
	}
}

void ATerAreaTransitionEffectPresenter::HandleSwapTimer()
{
	if (State == ETerAreaTransitionEffectState::Covering || State == ETerAreaTransitionEffectState::Isolated)
	{
		SwapPlayer();
	}
}

void ATerAreaTransitionEffectPresenter::HandleRescanTimer()
{
	if (State == ETerAreaTransitionEffectState::Isolated)
	{
		HideRoomActors();
	}
	else if (State == ETerAreaTransitionEffectState::Covering && UsesMapWave())
	{
		// Moving objects that entered the wave area after the cover started.
		CollectDissolveActors();
	}
}

void ATerAreaTransitionEffectPresenter::HandleDebugLoaded()
{
	if (State != ETerAreaTransitionEffectState::Isolated)
	{
		return;
	}
	APawn* Pawn = GetPlayerPawn();
	if (IsValid(DebugMoveTarget) && Pawn)
	{
		const FVector Target = DebugMoveTarget->GetActorLocation() + FVector(0.0, 0.0, TerAreaTransitionEffectPresenterPrivate::DebugMoveZ);
		Pawn->SetActorLocation(Target, false, nullptr, ETeleportType::TeleportPhysics);
		SetActorLocation(Target, false, nullptr, ETeleportType::TeleportPhysics);
	}
	StartReveal(FGuid::NewGuid(), FGuid::NewGuid());
}

void ATerAreaTransitionEffectPresenter::CleanupAll()
{
	StopTransitionSounds(0.0f);
	StopCandidateTracking();
	ClearTimers();
	ClearPlayerRestoreOverlays();
	ClearGhost();
	RestorePlayer();
	CancelDithers();
	GroundDithers.Reset();
	GroundDissolveActors.Reset();
	RestorePlayerStencil();
	RestoreHidden();
	ReleaseSpawnHold(false);
	GroundActor.Reset();
	RestoreLights();
	SetRoomVisible(false);
	if (CoverStartTime >= 0.0)
	{
		SetMPCScalar(TerAreaTransitionEffectPresenterPrivate::CoverStartTimeName, -1.0f);
		SetMPCScalar(TerAreaTransitionEffectPresenterPrivate::RevealStartTimeName, -1.0f);
	}
	CoverStartTime = -1.0;
	RevealStartTime = -1.0;
	SetActorTickEnabled(false);
}

void ATerAreaTransitionEffectPresenter::StartCoverSounds()
{
	if (!bPlayTransitionSounds || GetNetMode() == NM_DedicatedServer)
	{
		return;
	}

	PlayTransitionSound(TransitionSounds.CoverStart);
	PlayTransitionSound(TransitionSounds.CoverRise);

	if (bUseRoom && FlashMaterial)
	{
		ScheduleTransitionSound(TransitionSounds.Flash, CoverStartTime + PlayerSwapDelay, FlashSoundTimer);
	}

	const double MapFrontTime = GetMapFrontTime();
	if (UsesMapWave())
	{
		PlayTransitionSound(TransitionSounds.TileWave);

		const double WaveEndTime = CoverStartTime + MapFrontTime;
		ScheduleWaveRepeats(
			TransitionSounds.WaveLayer, WaveLayerInterval, WaveLayerMaxCount, WaveEndTime, WaveLayerSoundTimer);
		ScheduleWaveRepeats(
			TransitionSounds.TileHit, TileHitInterval, TileHitMaxCount, WaveEndTime, TileHitSoundTimer);
	}

	if (bUseRoom && bUseWalls)
	{
		ScheduleTransitionSound(TransitionSounds.WallClose, CoverStartTime + MapFrontTime + WallDelay, WallSoundTimer);
	}
}

void ATerAreaTransitionEffectPresenter::StartRevealSounds()
{
	if (!bPlayTransitionSounds || GetNetMode() == NM_DedicatedServer)
	{
		return;
	}

	PlayTransitionSound(TransitionSounds.RevealStart);
	if (bUseRoom && bUseWalls)
	{
		ScheduleTransitionSound(TransitionSounds.WallOpen, RevealStartTime + RevealWallDelay, WallSoundTimer);
	}
	if (UsesMapWave())
	{
		const double MapRestoreTime = RevealStartTime + RevealWallDelay + RevealFloorDelay;
		ScheduleTransitionSound(TransitionSounds.MapRestore, MapRestoreTime, MapRestoreSoundTimer);
	}

	const double EndPulseStart = GetEndPulseStart();
	if (EndPulseStart >= 0.0)
	{
		ScheduleTransitionSound(TransitionSounds.EndPulse, RevealStartTime + EndPulseStart, EndPulseSoundTimer);
	}
}

void ATerAreaTransitionEffectPresenter::PlayTransitionSound(FGameplayTag SoundTag)
{
	if (!bPlayTransitionSounds || !SoundTag.IsValid())
	{
		return;
	}

	if (UTerSoundSubsystem* Sounds = UTerSoundSubsystem::Get(this))
	{
		if (UAudioComponent* Audio = Sounds->SpawnAttached(SoundTag, RootComponent))
		{
			PhaseSounds.RemoveAllSwap([](const TWeakObjectPtr<UAudioComponent>& PlayingSound)
			{
				return !PlayingSound.IsValid();
			}, EAllowShrinking::No);
			PhaseSounds.Add(Audio);
		}
	}
}

void ATerAreaTransitionEffectPresenter::ScheduleTransitionSound(FGameplayTag SoundTag, double PlayTime, FTimerHandle& Timer)
{
	if (!SoundTag.IsValid())
	{
		return;
	}

	const double Delay = PlayTime - GetWorld()->GetTimeSeconds();
	if (Delay <= 0.0)
	{
		PlayTransitionSound(SoundTag);
		return;
	}

	GetWorldTimerManager().SetTimer(
		Timer,
		FTimerDelegate::CreateUObject(this, &ThisClass::PlayTransitionSound, SoundTag),
		static_cast<float>(Delay),
		false);
}

void ATerAreaTransitionEffectPresenter::ScheduleWaveRepeats(
	FGameplayTag SoundTag, float Interval, int32 MaxCount, double WaveEndTime, FTimerHandle& Timer)
{
	const double RemainingWaveTime = WaveEndTime - GetWorld()->GetTimeSeconds();
	if (!SoundTag.IsValid() || MaxCount <= 0
		|| !FMath::IsFinite(Interval) || Interval <= 0.0f || Interval >= RemainingWaveTime)
	{
		return;
	}

	FTimerManagerTimerParameters TimerParameters;
	TimerParameters.bLoop = true;
	// Skip missed beats after a hitch instead of playing them together.
	TimerParameters.bMaxOncePerFrame = true;

	const FTimerDelegate Repeat = FTimerDelegate::CreateWeakLambda(
		this, [this, SoundTag, WaveEndTime, &Timer, RemainingCount = MaxCount]() mutable
	{
		if (GetWorld()->GetTimeSeconds() >= WaveEndTime)
		{
			GetWorldTimerManager().ClearTimer(Timer);
			return;
		}

		PlayTransitionSound(SoundTag);
		if (--RemainingCount == 0)
		{
			GetWorldTimerManager().ClearTimer(Timer);
		}
	});
	GetWorldTimerManager().SetTimer(Timer, Repeat, Interval, TimerParameters);
}

void ATerAreaTransitionEffectPresenter::StopTransitionSounds(float FadeOutTime)
{
	if (UWorld* World = GetWorld())
	{
		FTimerManager& Timers = World->GetTimerManager();
		Timers.ClearTimer(FlashSoundTimer);
		Timers.ClearTimer(WallSoundTimer);
		Timers.ClearTimer(WaveLayerSoundTimer);
		Timers.ClearTimer(TileHitSoundTimer);
		Timers.ClearTimer(MapRestoreSoundTimer);
		Timers.ClearTimer(EndPulseSoundTimer);
	}

	if (FadeOutTime > 0.0f)
	{
		FadingSounds.RemoveAllSwap([](const TWeakObjectPtr<UAudioComponent>& PlayingSound)
		{
			return !PlayingSound.IsValid();
		}, EAllowShrinking::No);

		for (const TWeakObjectPtr<UAudioComponent>& PlayingSound : PhaseSounds)
		{
			if (UAudioComponent* Audio = PlayingSound.Get())
			{
				Audio->FadeOut(FadeOutTime, 0.0f);
				// Cleanup can still stop this sound before the fade completes.
				FadingSounds.Add(PlayingSound);
			}
		}
	}
	else
	{
		for (const TWeakObjectPtr<UAudioComponent>& PlayingSound : PhaseSounds)
		{
			if (UAudioComponent* Audio = PlayingSound.Get())
			{
				Audio->Stop();
			}
		}
		for (const TWeakObjectPtr<UAudioComponent>& PlayingSound : FadingSounds)
		{
			if (UAudioComponent* Audio = PlayingSound.Get())
			{
				Audio->Stop();
			}
		}
		FadingSounds.Reset();
	}

	PhaseSounds.Reset();
}

void ATerAreaTransitionEffectPresenter::ClearTimers()
{
	if (UWorld* World = GetWorld())
	{
		FTimerManager& Timers = World->GetTimerManager();
		Timers.ClearTimer(CoverTimer);
		Timers.ClearTimer(RevealTimer);
		Timers.ClearTimer(SwapTimer);
		Timers.ClearTimer(RescanTimer);
		Timers.ClearTimer(DebugLoadTimer);
		Timers.ClearTimer(PlayerRestoreTimer);
		Timers.ClearTimer(GroundHiddenTimer);
	}
}

void ATerAreaTransitionEffectPresenter::ComputeRoomConfig()
{
	using namespace TerAreaTransitionEffectPresenterPrivate;

	RoomLimits = FTerTransitionRoomSim::MakeLimits(RoomHalfCells, OpenCells, FarCells);
	const double Half = RoomLimits.RoomHalf;
	const double Flip = TileFlipTime;
	const double Wave = FMath::Max(static_cast<double>(FloorWaveSpeed), 0.1);
	const double CoverDiag = Half * Diagonal / Wave;
	const double RevealDiag = (Half + 2.0) * Diagonal / Wave;

	// Map wave: the front crosses MapRadius plus the dissolve band first; walls and ceiling wait for it (WallDelay is the gap).
	const bool bMapWave = UsesMapWave();
	const double MapFrontTime = GetMapFrontTime();
	const double EffWallDelay = MapFrontTime + WallDelay;
	const double EffCeilDelay = MapFrontTime + CeilDelay;

	double Cover = FMath::Max(CoverDiag + Flip, MapFrontTime);
	double Reveal = RevealWallDelay + RevealFloorDelay + RevealDiag + Flip;
	if (bUseWalls)
	{
		Cover = FMath::Max(Cover, EffWallDelay + WallRowSpread + Flip);
		Reveal = FMath::Max(Reveal, RevealWallDelay + WallRowSpread + Flip);
	}
	if (bUseCeiling)
	{
		Cover = FMath::Max(Cover, EffCeilDelay + CoverDiag + Flip);
		Reveal = FMath::Max(Reveal, RevealDiag + Flip);
	}
	if (bUseCeilingBlocks)
	{
		// Blocks appear after the ceiling delay, outward from the player at the floor wave speed, and leave from reveal start.
		const double BlockDiag = CeilingBlockGridN * 0.5 * CeilingBlockCell * Diagonal / FMath::Max(static_cast<double>(CellSize), 1.0) / Wave;
		Cover = FMath::Max(Cover, EffCeilDelay + BlockDiag + Flip);
		Reveal = FMath::Max(Reveal, BlockDiag + Flip);
	}
	const int32 FloorCells = GetMapFloorCells();
	if (FloorCells > 0)
	{
		// The last floor ring flips in / out after the front has run FloorCells.
		Cover = FMath::Max(Cover, FloorCells / Wave + Flip);
		Reveal = FMath::Max(Reveal, RevealWallDelay + RevealFloorDelay + FloorCells / Wave + Flip);
	}
	if (bMapWave)
	{
		// The tiled map fades to void after the room has closed.
		Cover += MapVoidFadeTime;
		Reveal = FMath::Max(Reveal, RevealWallDelay + RevealFloorDelay + MapFrontTime);
	}
	const double PulseStart = GetEndPulseStart();
	if (PulseStart >= 0.0)
	{
		Reveal = FMath::Max(Reveal, PulseStart + EndPulseRadius / (FMath::Max(static_cast<double>(EndPulseSpeed), 0.1) * CellSize) + 0.1);
	}
	// The holo player turns solid and dithers back to its own materials before the reveal reports.
	Reveal = FMath::Max(Reveal, static_cast<double>(GetPlayerRestoreDuration()));
	EffectiveCoverDuration = static_cast<float>(Cover + 0.05);
	EffectiveRevealDuration = static_cast<float>(Reveal + 0.05);

	SetMPCVector(RoomTimeAName, FLinearColor(TileFlipTime, FloorWaveSpeed, static_cast<float>(EffWallDelay), WallRowSpread));
	// The ceiling delay is written even without a ceiling: the ceiling blocks use it.
	SetMPCVector(RoomTimeBName, FLinearColor(static_cast<float>(EffCeilDelay), RevealWallDelay, RevealFloorDelay, WallOpenSpread));
	SetMPCVector(RoomModeAName, FLinearColor(bUseWalls ? 1.0f : 0.0f, bUseCeiling ? 1.0f : 0.0f,
		static_cast<float>(WallOpenMode), static_cast<float>(WallRiseMode)));
	// w: map floor radius in cells (0 = the floor stays inside the room).
	SetMPCVector(RoomModeBName, FLinearColor(bDoorInward ? 1.0f : 0.0f, bSplitAtPlayer ? 1.0f : 0.0f, bWallRiseTopDown ? 1.0f : 0.0f,
		static_cast<float>(FloorCells)));
}

void ATerAreaTransitionEffectPresenter::AlignToPawn()
{
	APawn* Pawn = GetPlayerPawn();
	if (!Pawn)
	{
		return;
	}
	const FVector PawnLocation = Pawn->GetActorLocation();
	SetActorLocation(PawnLocation, false, nullptr, ETeleportType::TeleportPhysics);
	const UCapsuleComponent* Capsule = Pawn->FindComponentByClass<UCapsuleComponent>();
	const double HalfHeight = Capsule ? Capsule->GetScaledCapsuleHalfHeight() : 0.0;
	double FloorZ = PawnLocation.Z - HalfHeight;

	GroundActor.Reset();
	const ACharacter* Character = Cast<ACharacter>(Pawn);
	const UCharacterMovementComponent* Movement = Character ? Character->GetCharacterMovement() : nullptr;
	const bool bCurrentFloorAtFeet = Movement && Movement->IsMovingOnGround()
		&& Movement->CurrentFloor.IsWalkableFloor()
		&& FMath::Abs(Movement->CurrentFloor.HitResult.ImpactPoint.Z - FloorZ)
			<= TerAreaTransitionEffectPresenterPrivate::CurrentFloorFeetTolerance;
	if (bCurrentFloorAtFeet)
	{
		FloorZ = Movement->CurrentFloor.HitResult.ImpactPoint.Z;
		GroundActor = Movement->CurrentFloor.HitResult.GetActor();
	}
	else if (Capsule)
	{
		// Airborne starts and stale walking floors use only surfaces that mutually block the capsule.
		TArray<AActor*> Ignored;
		Pawn->GetAttachedActors(Ignored, true, true);
		Ignored.Add(Pawn);
		Ignored.Add(this);
		FCollisionQueryParams Params(SCENE_QUERY_STAT(TerTransitionGround), false);
		Params.AddIgnoredActors(Ignored);
		Params.bIgnoreTouches = true;
		const FCollisionResponseParams Responses(Capsule->GetCollisionResponseToChannels());
		FHitResult Hit;
		const FVector TraceEnd = PawnLocation - FVector(0.0, 0.0, HalfHeight + TerAreaTransitionEffectPresenterPrivate::GroundTraceDepth);
		if (GetWorld()->LineTraceSingleByChannel(
			Hit, PawnLocation, TraceEnd, Capsule->GetCollisionObjectType(), Params, Responses))
		{
			FloorZ = Hit.ImpactPoint.Z;
			GroundActor = Hit.GetActor();
		}
	}
	RoomRoot->SetRelativeLocation(FVector(0.0, 0.0, FloorZ + FloorLift - PawnLocation.Z), false, nullptr, ETeleportType::TeleportPhysics);
}

void ATerAreaTransitionEffectPresenter::BuildRoomInstances()
{
	// Always rebuilt: instances only carry custom data [type, side, layer, i, j]; the material places them from the MPC.
	Room->ClearInstances();
	if (!bUseRoom)
	{
		return;
	}
	Room->SetNumCustomDataFloats(5);

	const int32 N = FMath::Max(GridN, 2);
	// Map floor: the floor grid spans the map wave circle (the material wraps it with the same count, RoomModeB.w).
	const int32 FloorCells = GetMapFloorCells();
	const int32 FloorN = FloorCells > 0 ? 2 * FloorCells : N;
	const double Cell = CellSize;
	const double Thick = TileThickness;
	const FVector Scale(Cell / 100.0, Cell / 100.0, Thick / 100.0);
	auto WrapIn = [](int32 Index, int32 Count)
	{
		return Index + Count * FMath::RoundToDouble((-Index - 0.5) / Count);
	};
	auto Wrap = [N, &WrapIn](int32 Index)
	{
		return WrapIn(Index, N);
	};

	TArray<FTransform> Transforms;
	Transforms.Reserve(FloorN * FloorN + N * N + 4 * 2 * N * WallRows);

	for (int32 Type = 0; Type < 2; ++Type)
	{
		const int32 TypeN = Type == 0 ? FloorN : N;
		const double Z = Type == 0 ? -Thick * 0.5 : WallRows * Cell + Thick * 0.5;
		for (int32 I = 0; I < TypeN; ++I)
		{
			for (int32 J = 0; J < TypeN; ++J)
			{
				Transforms.Emplace(FQuat::Identity, FVector((WrapIn(I, TypeN) + 0.5) * Cell, (WrapIn(J, TypeN) + 0.5) * Cell, Z), Scale);
			}
		}
	}

	const FVector Normals[4] = {FVector(1, 0, 0), FVector(-1, 0, 0), FVector(0, 1, 0), FVector(0, -1, 0)};
	for (int32 Side = 0; Side < 4; ++Side)
	{
		const FVector Along(-Normals[Side].Y, Normals[Side].X, 0.0);
		const FQuat Rotation = FRotationMatrix::MakeFromXY(Along, FVector::UpVector).ToQuat();
		const double Sign = FTerTransitionRoomSim::SideSign(Side);
		for (int32 Layer = 0; Layer < 2; ++Layer)
		{
			const double Line = 3.0 * Sign + Sign * Layer;
			for (int32 C = 0; C < N; ++C)
			{
				for (int32 Row = 0; Row < WallRows; ++Row)
				{
					const double Offset = Line * Cell + Sign * Thick * 0.5;
					const double AlongPos = (Wrap(C) + 0.5) * Cell;
					const double Z = (Row + 0.5) * Cell;
					const FVector Location = Side < 2 ? FVector(Offset, AlongPos, Z) : FVector(AlongPos, Offset, Z);
					Transforms.Emplace(Rotation, Location, Scale);
				}
			}
		}
	}

	Room->AddInstances(Transforms, false, false);
	int32 Index = 0;
	for (int32 Type = 0; Type < 2; ++Type)
	{
		const int32 TypeN = Type == 0 ? FloorN : N;
		for (int32 I = 0; I < TypeN; ++I)
		{
			for (int32 J = 0; J < TypeN; ++J)
			{
				const float Values[5] = {static_cast<float>(Type), 0.0f, 0.0f, static_cast<float>(I), static_cast<float>(J)};
				Room->SetCustomData(Index++, Values);
			}
		}
	}
	for (int32 Side = 0; Side < 4; ++Side)
	{
		for (int32 Layer = 0; Layer < 2; ++Layer)
		{
			for (int32 C = 0; C < N; ++C)
			{
				for (int32 Row = 0; Row < WallRows; ++Row)
				{
					const float Values[5] = {2.0f, static_cast<float>(Side), static_cast<float>(Layer), static_cast<float>(C), static_cast<float>(Row)};
					Room->SetCustomData(Index++, Values);
				}
			}
		}
	}
	Room->MarkRenderStateDirty();
}

void ATerAreaTransitionEffectPresenter::BuildCeilingBlocks()
{
	CeilingBlocks->ClearInstances();
	if (!bUseRoom || !bUseCeilingBlocks)
	{
		return;
	}
	// Custom data [i, j, random, N, block cell, room cell]: the material wraps and times the blocks without matching parameters.
	CeilingBlocks->SetNumCustomDataFloats(6);
	const int32 N = FMath::Clamp(CeilingBlockGridN, 2, 24);
	const double Cell = FMath::Max(static_cast<double>(CeilingBlockCell), 50.0);
	FRandomStream Random(CeilingBlockSeed);
	TArray<FTransform> Transforms;
	TArray<float> Randoms;
	Transforms.Reserve(N * N);
	Randoms.Reserve(N * N);
	for (int32 I = 0; I < N; ++I)
	{
		for (int32 J = 0; J < N; ++J)
		{
			const double X = (I + N * FMath::RoundToDouble((-I - 0.5) / N) + 0.5) * Cell;
			const double Y = (J + N * FMath::RoundToDouble((-J - 0.5) / N) + 0.5) * Cell;
			const double SizeX = Cell * Random.FRandRange(static_cast<float>(CeilingBlockSizeRange.X), static_cast<float>(CeilingBlockSizeRange.Y));
			const double SizeY = Cell * Random.FRandRange(static_cast<float>(CeilingBlockSizeRange.X), static_cast<float>(CeilingBlockSizeRange.Y));
			const double Thickness = Random.FRandRange(static_cast<float>(CeilingBlockThicknessRange.X), static_cast<float>(CeilingBlockThicknessRange.Y));
			Transforms.Emplace(FQuat::Identity, FVector(X, Y, CeilingBlockHeight), FVector(SizeX, SizeY, Thickness) / 100.0);
			Randoms.Add(Random.FRand());
		}
	}
	CeilingBlocks->AddInstances(Transforms, false, false);
	int32 Index = 0;
	for (int32 I = 0; I < N; ++I)
	{
		for (int32 J = 0; J < N; ++J)
		{
			const float Values[6] = {static_cast<float>(I), static_cast<float>(J), Randoms[Index], static_cast<float>(N),
				static_cast<float>(Cell), CellSize};
			CeilingBlocks->SetCustomData(Index++, Values);
		}
	}
	CeilingBlocks->MarkRenderStateDirty();
}

void ATerAreaTransitionEffectPresenter::SetRoomVisible(bool bVisible)
{
	if (bVisible && RoomMaterial)
	{
		Room->SetMaterial(0, RoomMaterial);
	}
	Room->SetVisibility(bVisible);
	CeilingBlocks->SetVisibility(bVisible && bUseCeilingBlocks);
	// With the map wave the tiled map itself is the ground; the void plane would hide lower terrain around the room.
	UnderPlane->SetVisibility(bVisible && !UsesMapWave());
	KeyLight->SetVisibility(bVisible);
	FillLightA->SetVisibility(bVisible);
	FillLightB->SetVisibility(bVisible);
}

void ATerAreaTransitionEffectPresenter::TickRoom(double Now)
{
	if (APawn* Pawn = GetPlayerPawn())
	{
		// Treadmill: the player stays on the anchor and the floor scrolls under them.
		const FVector PawnLocation = Pawn->GetActorLocation();
		const FVector Anchor = GetActorLocation();
		Scroll.X += PawnLocation.X - Anchor.X;
		Scroll.Y += PawnLocation.Y - Anchor.Y;
		Pawn->SetActorLocation(FVector(Anchor.X, Anchor.Y, PawnLocation.Z), false, nullptr, ETeleportType::TeleportPhysics);
	}
	const FTerTransitionRoomSim::FStepStarts StepStarts = RoomSim.Update(Now, StepDuration, Scroll / CellSize, RoomLimits);
	WriteRoomMPC();

	// Walking steps sound only while isolated; TickRoom also runs during the cover.
	if (State == ETerAreaTransitionEffectState::Isolated && GetNetMode() != NM_DedicatedServer)
	{
		if (StepStarts.bOpen)
		{
			PlayTransitionSound(TransitionSounds.WallStepOpen);
		}
		if (StepStarts.bFollow)
		{
			PlayTransitionSound(TransitionSounds.WallStepFollow);
		}
	}
}

void ATerAreaTransitionEffectPresenter::WriteRoomMPC()
{
	using namespace TerAreaTransitionEffectPresenterPrivate;

	SetMPCVector(ScrollName, FLinearColor(static_cast<float>(Scroll.X), static_cast<float>(Scroll.Y), 0.0f, 1.0f));
	SetMPCVector(BoundsName, SideVector(RoomSim, &FTerTransitionRoomSim::FSide::Line));
	SetMPCVector(StepStartName, SideVector(RoomSim, &FTerTransitionRoomSim::FSide::StepStart));
	SetMPCVector(StepDirName, SideVector(RoomSim, &FTerTransitionRoomSim::FSide::StepDir));
	SetMPCVector(StepAlongName, SideVector(RoomSim, &FTerTransitionRoomSim::FSide::StepAlong));
	SetMPCVector(StepSizeName, SideVector(RoomSim, &FTerTransitionRoomSim::FSide::StepSize));
	SetMPCScalar(StepDurationName, StepDuration);
	WriteOriginMPC();
}

void ATerAreaTransitionEffectPresenter::WriteOriginMPC()
{
	SetMPCVector(TerAreaTransitionEffectPresenterPrivate::OriginWorldName, FLinearColor(RoomRoot->GetComponentLocation()));
}

void ATerAreaTransitionEffectPresenter::UpdateLights(double Now)
{
	const double Fade = FMath::Max(static_cast<double>(LightFadeTime), 0.01);
	const float Alpha = static_cast<float>(State == ETerAreaTransitionEffectState::Revealing
		? 1.0 - FMath::Clamp((Now - RevealStartTime) / Fade, 0.0, 1.0)
		: FMath::Clamp((Now - CoverStartTime) / Fade, 0.0, 1.0));
	if (bLightsDimmed)
	{
		if (USkyLightComponent* Sky = SkyComp.Get())
		{
			Sky->SetIntensity(FMath::Lerp(PrevSkyIntensity, SkyDim, Alpha));
		}
		if (ULightComponent* Sun = SunComp.Get())
		{
			Sun->SetIntensity(FMath::Lerp(PrevSunIntensity, SunDim, Alpha));
		}
	}
	KeyLight->SetIntensity(KeyIntensity * Alpha);
	FillLightA->SetIntensity(FillIntensity * Alpha);
	FillLightB->SetIntensity(FillIntensity * Alpha);
}

void ATerAreaTransitionEffectPresenter::DimLights()
{
	if (bLightsDimmed)
	{
		return;
	}
	UWorld* World = GetWorld();
	for (TActorIterator<ASkyLight> It(World); It; ++It)
	{
		if (USkyLightComponent* Sky = It->GetLightComponent())
		{
			SkyComp = Sky;
			PrevSkyIntensity = Sky->Intensity;
			break;
		}
	}
	for (TActorIterator<ADirectionalLight> It(World); It; ++It)
	{
		if (ULightComponent* Sun = It->GetLightComponent())
		{
			SunComp = Sun;
			PrevSunIntensity = Sun->Intensity;
			break;
		}
	}
	bLightsDimmed = true;
}

void ATerAreaTransitionEffectPresenter::RestoreLights()
{
	if (!bLightsDimmed)
	{
		return;
	}
	if (USkyLightComponent* Sky = SkyComp.Get())
	{
		Sky->SetIntensity(PrevSkyIntensity);
	}
	if (ULightComponent* Sun = SunComp.Get())
	{
		Sun->SetIntensity(PrevSunIntensity);
	}
	bLightsDimmed = false;
}

void ATerAreaTransitionEffectPresenter::HideRoomActors()
{
	TRACE_CPUPROFILER_EVENT_SCOPE(TerTransition_CollectRenderCandidates);
	const bool bWide = GetMapFloorCells() > 0;
	TArray<AActor*> Ignored;
	GetIgnoredActors(Ignored, !bWide);
	if (Ignored.Num() <= 1)
	{
		return;
	}
	const double FogRadius = GetFogHideRadius();
	for (auto It = RenderCandidates.CreateIterator(); It; ++It)
	{
		AActor* Actor = It->Get();
		if (!Actor)
		{
			It.RemoveCurrent();
			continue;
		}
		TryHideRoomActor(Actor, Ignored, FogRadius);
	}
}

void ATerAreaTransitionEffectPresenter::TryHideRoomActor(AActor* Actor, const TArray<AActor*>& Ignored, double FogRadius)
{
	if (TerTransitionActorFilter::IsExcluded(Actor) || Actor->IsHidden() || Ignored.Contains(Actor))
	{
		return;
	}
	const bool bWide = GetMapFloorCells() > 0;
	UClass* LandscapeClass = TerAreaTransitionEffectPresenterPrivate::GetLandscapeProxyClass();
	const bool bLandscape = LandscapeClass && Actor->IsA(LandscapeClass);
	if (!bWide && bLandscape)
	{
		return;
	}

	const double Extent = bWide ? static_cast<double>(MapRadius) : (RoomLimits.RoomHalf + 3.5) * CellSize;
	const FVector Center = RoomRoot->GetComponentLocation() + FVector(0.0, 0.0, 300.0);
	if (!TerAreaTransitionEffectPresenterPrivate::OverlapsRenderBounds(Actor, Center,
		FVector(Extent, Extent, bWide ? 1000.0 : 400.0), FogRadius))
	{
		return;
	}

	const APawn* Player = GetPlayerPawn();
	const AActor* MovementBase = Player ? APawn::GetMovementBaseActor(Player) : nullptr;
	const bool bGround = bWide && (bLandscape || Actor == GroundActor.Get()
		|| Actor == MovementBase || GroundDissolveActors.Contains(Actor));
	const bool bMoving = UsesMapWave() && !bGround && IsMovingObject(Actor);
	const bool bWithinMap = FVector::Dist2D(Actor->GetActorLocation(), Center) < MapRadius;
	if (bWide && bMoving && !bWithinMap
		&& (FogRadius <= 0.0 || !TerAreaTransitionEffectPresenterPrivate::OverlapsRenderBounds(
			Actor, Center, FVector::ZeroVector, FogRadius)))
	{
		// Preserve the old map-circle exclusion unless the fog adds this actor to the isolation area.
		return;
	}
	// Destination props must use the same object/terrain classification as the cover wave,
	// including static walls whose pivot can lie outside the map while their bounds reach into the room.
	FVector BoundsCenter;
	FVector BoundsExtent;
	Actor->GetActorBounds(false, BoundsCenter, BoundsExtent);
	const double NearEdge = FVector::Dist2D(BoundsCenter, RoomRoot->GetComponentLocation())
		- FVector2D(BoundsExtent.X, BoundsExtent.Y).Size();
	const bool bDissolve = UsesMapWave() && !bGround && NearEdge < MapRadius
		&& IsDissolveObject(Actor, GetTerrainDissolveRadius());
	if (bDissolve)
	{
		MarkActorStencil(Actor, MapExcludeStencil);
	}
	HideActor(Actor, bDissolve);
}

void ATerAreaTransitionEffectPresenter::StartCandidateTracking()
{
	StopCandidateTracking();
	ActorSpawnedHandle = GetWorld()->AddOnActorSpawnedHandler(
		FOnActorSpawned::FDelegate::CreateUObject(this, &ThisClass::HandleActorSpawned));
	LevelAddedHandle = FWorldDelegates::LevelAddedToWorld.AddUObject(this, &ThisClass::HandleLevelAdded);
	RefreshRenderCandidates();
}

void ATerAreaTransitionEffectPresenter::StopCandidateTracking()
{
	if (UWorld* World = GetWorld(); World && ActorSpawnedHandle.IsValid())
	{
		World->RemoveOnActorSpawnedHandler(ActorSpawnedHandle);
	}
	ActorSpawnedHandle.Reset();
	FWorldDelegates::LevelAddedToWorld.Remove(LevelAddedHandle);
	LevelAddedHandle.Reset();
	RenderCandidates.Reset();
}

void ATerAreaTransitionEffectPresenter::RefreshRenderCandidates()
{
	TRACE_CPUPROFILER_EVENT_SCOPE(TerTransition_RefreshRenderCache);
	for (TActorIterator<AActor> It(GetWorld()); It; ++It)
	{
		RenderCandidates.Add(*It);
	}
}

void ATerAreaTransitionEffectPresenter::HandleActorSpawned(AActor* Actor)
{
	if (!IsValid(Actor) || Actor->GetWorld() != GetWorld())
	{
		return;
	}
	RenderCandidates.Add(Actor);
	TArray<AActor*> Ignored;
	if (State == ETerAreaTransitionEffectState::Isolated)
	{
		GetIgnoredActors(Ignored, GetMapFloorCells() <= 0);
		TryHideRoomActor(Actor, Ignored, GetFogHideRadius());
	}
	else if (State == ETerAreaTransitionEffectState::Covering)
	{
		if (UsesMapWave())
		{
			GetIgnoredActors(Ignored);
			TryCollectDissolveActor(Actor, Ignored, GetTerrainDissolveRadius());
		}
		else
		{
			GetIgnoredActors(Ignored, GetMapFloorCells() <= 0);
			TryHideRoomActor(Actor, Ignored, GetFogHideRadius());
		}
	}
}

void ATerAreaTransitionEffectPresenter::HandleLevelAdded(ULevel* Level, UWorld* World)
{
	if (!Level || World != GetWorld())
	{
		return;
	}
	for (AActor* Actor : Level->Actors)
	{
		HandleActorSpawned(Actor);
	}
}

void ATerAreaTransitionEffectPresenter::GetIgnoredActors(TArray<AActor*>& OutIgnored, bool bIgnoreGround) const
{
	OutIgnored.Reset();
	OutIgnored.Add(const_cast<ThisClass*>(this));
	if (bIgnoreGround)
	{
		if (AActor* Ground = GroundActor.Get())
		{
			OutIgnored.Add(Ground);
		}
		for (const TWeakObjectPtr<AActor>& Entry : GroundDissolveActors)
		{
			if (AActor* Ground = Entry.Get())
			{
				OutIgnored.AddUnique(Ground);
			}
		}
	}
	APawn* Pawn = GetPlayerPawn();
	if (!Pawn)
	{
		return;
	}
	TArray<AActor*> Attached;
	Pawn->GetAttachedActors(Attached, true, true);
	OutIgnored.Append(Attached);
	if (bIgnoreGround)
	{
		if (AActor* Base = APawn::GetMovementBaseActor(Pawn))
		{
			OutIgnored.Add(Base);
		}
	}
	OutIgnored.Add(Pawn);
}

bool ATerAreaTransitionEffectPresenter::IsMovingObject(const AActor* Actor)
{
	if (!Actor)
	{
		return false;
	}
	if (Actor->IsA<APawn>())
	{
		return true;
	}
	const USceneComponent* Root = Actor->GetRootComponent();
	return Root && Root->Mobility != EComponentMobility::Static;
}

void ATerAreaTransitionEffectPresenter::CollectDissolveActors()
{
	TRACE_CPUPROFILER_EVENT_SCOPE(TerTransition_CollectRenderCandidates);
	TArray<AActor*> Ignored;
	GetIgnoredActors(Ignored);
	const double TerrainRadius = GetTerrainDissolveRadius();
	for (auto It = RenderCandidates.CreateIterator(); It; ++It)
	{
		AActor* Actor = It->Get();
		if (!Actor)
		{
			It.RemoveCurrent();
			continue;
		}
		TryCollectDissolveActor(Actor, Ignored, TerrainRadius);
	}
}

void ATerAreaTransitionEffectPresenter::TryCollectDissolveActor(AActor* Actor, const TArray<AActor*>& Ignored, double TerrainRadius)
{
	if (TerTransitionActorFilter::IsExcluded(Actor) || Actor->IsHidden() || Ignored.Contains(Actor)
		|| PendingDissolve.Contains(Actor) || Actor->FindComponentByClass<UTerTransitionDitherComponent>())
	{
		return;
	}
	UClass* LandscapeClass = TerAreaTransitionEffectPresenterPrivate::GetLandscapeProxyClass();
	if (LandscapeClass && Actor->IsA(LandscapeClass))
	{
		return;
	}

	const FVector Origin = RoomRoot->GetComponentLocation();
	const double RoomExtent = (RoomLimits.RoomHalf + 3.5) * CellSize;
	const bool bInRoom = TerAreaTransitionEffectPresenterPrivate::OverlapsRenderBounds(Actor,
		Origin + FVector(0.0, 0.0, 300.0), FVector(RoomExtent, RoomExtent, 400.0));
	const bool bInMap = FVector::Dist2D(Actor->GetActorLocation(), Origin) < MapRadius
		&& IsDissolveObject(Actor, TerrainRadius)
		&& TerAreaTransitionEffectPresenterPrivate::OverlapsRenderBounds(Actor, Origin, FVector(MapRadius, MapRadius, 1000.0));
	if (bInRoom || bInMap)
	{
		MarkActorStencil(Actor, MapExcludeStencil);
		PendingDissolve.Add(Actor);
	}
}

double ATerAreaTransitionEffectPresenter::GetTerrainDissolveRadius() const
{
	double Radius = TerrainDissolveRadius;
	if (Radius <= 0.0)
	{
		Radius = GetFogHideRadius();
	}
	return FMath::Clamp(Radius, 0.0, static_cast<double>(MapRadius));
}

double ATerAreaTransitionEffectPresenter::GetFogHideRadius() const
{
	if (!PatternMID)
	{
		return 0.0;
	}
	float FogStrength = 0.0f;
	float FogEnd = 0.0f;
	PatternMID->GetScalarParameterValue(FHashedMaterialParameterInfo(TerAreaTransitionEffectPresenterPrivate::VoidFogStrengthName), FogStrength);
	PatternMID->GetScalarParameterValue(FHashedMaterialParameterInfo(TerAreaTransitionEffectPresenterPrivate::VoidFogEndName), FogEnd);
	return FogStrength > 0.0f ? FMath::Max(static_cast<double>(FogEnd), 0.0) : 0.0;
}

bool ATerAreaTransitionEffectPresenter::IsDissolveObject(const AActor* Actor, double TerrainRadius) const
{
	using namespace TerAreaTransitionEffectPresenterPrivate;

	if (!Actor)
	{
		return false;
	}
	if (Actor->IsA<APawn>())
	{
		return true;
	}
	if (Actor->ActorHasTag(TerrainTag))
	{
		return false;
	}
	if (IsMovingObject(Actor) || Actor->ActorHasTag(ObjectTag))
	{
		return true;
	}
	// Static: small things are objects.
	FVector Center;
	FVector Extent;
	Actor->GetActorBounds(false, Center, Extent);
	if (2.0 * Extent.GetMax() <= DissolveMaxObjectSize)
	{
		return true;
	}
	// Large: inside the terrain radius, anything standing up (pillars, walls, buildings) dithers too.
	// Flat ground stays map tiles: the object front runs ahead of the tiles, so a dithering floor would open holes.
	if (TerrainRadius <= 0.0)
	{
		return false;
	}
	const FVector Origin = RoomRoot->GetComponentLocation();
	const double NearEdge = FVector::Dist2D(Center, Origin) - FVector2D(Extent.X, Extent.Y).Size();
	const bool bStanding = Center.Z + Extent.Z > Origin.Z + TerAreaTransitionEffectPresenterPrivate::GroundHeightTolerance;
	return NearEdge < TerrainRadius && bStanding;
}

double ATerAreaTransitionEffectPresenter::MapFrontRadius(double Now) const
{
	// Same front as the PP: from cover start, or from reveal start + RevealWallDelay + RevealFloorDelay.
	const double Speed = FMath::Max(static_cast<double>(MapWaveSpeed), 0.1) * CellSize;
	if (State == ETerAreaTransitionEffectState::Revealing)
	{
		return Speed * (Now - RevealStartTime - RevealWallDelay - RevealFloorDelay);
	}
	return Speed * (Now - CoverStartTime);
}

void ATerAreaTransitionEffectPresenter::TickMapWave(double Now)
{
	const FVector Origin = RoomRoot->GetComponentLocation();
	const double Radius = MapFrontRadius(Now);
	auto Extent2D = [&Origin](const AActor* Actor, double& OutNear, double& OutFar)
	{
		FVector Center;
		FVector Extent;
		Actor->GetActorBounds(false, Center, Extent);
		const double CenterDist = FVector::Dist2D(Center, Origin);
		const double Size = FVector2D(Extent.X, Extent.Y).Size();
		OutNear = FMath::Max(CenterDist - Size, 0.0);
		OutFar = CenterDist + Size;
	};

	const double Band = ObjectDissolveBand;
	if (State == ETerAreaTransitionEffectState::Covering)
	{
		// The object front runs ahead of the tile front (ObjectWaveSpeed): objects dither out just before the tiles reach them.
		const double ObjectRadius = FMath::Max(static_cast<double>(ObjectWaveSpeed), 0.1) * CellSize * (Now - CoverStartTime);
		for (int32 Index = PendingDissolve.Num() - 1; Index >= 0; --Index)
		{
			AActor* Actor = PendingDissolve[Index].Get();
			if (!Actor || Actor->IsHidden())
			{
				PendingDissolve.RemoveAtSwap(Index);
				continue;
			}
			double Near = 0.0;
			double Far = 0.0;
			Extent2D(Actor, Near, Far);
			if (ObjectRadius >= Near - Band)
			{
				PendingDissolve.RemoveAtSwap(Index);
				BeginObjectDither(Actor, false);
			}
		}
		return;
	}

	// Revealing: static props and moving objects come back with the map front and dither in.
	TArray<AActor*> Appearing;
	for (int32 Index = HiddenActors.Num() - 1; Index >= 0; --Index)
	{
		const FTerAreaTransitionHiddenActor& Entry = HiddenActors[Index];
		AActor* Actor = Entry.Actor.Get();
		if (!Actor)
		{
			HiddenActors.RemoveAtSwap(Index);
			continue;
		}
		if (!Entry.bDissolve || Entry.bChild)
		{
			continue;
		}
		double Near = 0.0;
		double Far = 0.0;
		Extent2D(Actor, Near, Far);
		if (Radius >= Near - Band)
		{
			Appearing.Add(Actor);
			HiddenActors.RemoveAtSwap(Index);
		}
	}
	for (AActor* Actor : Appearing)
	{
		// Install the masked material before making any meshes visible, including attached children.
		BeginObjectDither(Actor, true);
		// Attached children come back with their parent; the parent's dither covers their meshes.
		TArray<AActor*> Attached;
		Actor->GetAttachedActors(Attached, true, true);
		HiddenActors.RemoveAll([&Attached](const FTerAreaTransitionHiddenActor& Entry)
		{
			if (Entry.bChild && Attached.Contains(Entry.Actor.Get()))
			{
				Entry.Actor->SetActorHiddenInGame(false);
				return true;
			}
			return false;
		});
		Actor->SetActorHiddenInGame(false);
	}
}

void ATerAreaTransitionEffectPresenter::ScheduleGroundDither()
{
	GroundDissolveActors.Reset();
	if (GetMapFloorCells() <= 0)
	{
		return;
	}

	TArray<AActor*> Ignored;
	GetIgnoredActors(Ignored, false);
	auto AddGround = [this, &Ignored](AActor* Actor)
	{
		if (!TerTransitionActorFilter::IsExcluded(Actor) && !Actor->IsHidden() && !Ignored.Contains(Actor))
		{
			GroundDissolveActors.AddUnique(Actor);
		}
	};
	AddGround(GroundActor.Get());
	if (const APawn* Pawn = GetPlayerPawn())
	{
		AddGround(APawn::GetMovementBaseActor(Pawn));
	}

	TArray<AActor*> Found;
	const FVector Center = RoomRoot->GetComponentLocation() + FVector(0.0, 0.0, 300.0);
	UKismetSystemLibrary::BoxOverlapActors(this, Center, FVector(MapRadius, MapRadius, 1000.0),
		HideObjectTypes, nullptr, Ignored, Found);
	UClass* LandscapeClass = TerAreaTransitionEffectPresenterPrivate::GetLandscapeProxyClass();
	for (AActor* Actor : Found)
	{
		if (Actor && LandscapeClass && Actor->IsA(LandscapeClass))
		{
			AddGround(Actor);
		}
	}

	const double Available = FMath::Max(static_cast<double>(EffectiveCoverDuration - MapVoidFadeTime), 0.0);
	GroundDitherEndTime = CoverStartTime + Available;
	const double Speed = FMath::Max(FloorWaveSpeed, 0.1f) * CellSize;
	const double HalfCellDiagonal = CellSize * FMath::Sqrt(2.0) * 0.5;
	const double Band = FMath::Max(ObjectDissolveBand, 1.0f);
	// Tile cover has no wall/ceiling delay: center distance / speed + flip time.
	// Delay the entire dither band past completion, including the farthest cell center from any pixel.
	GroundDitherStartTime = CoverStartTime + FMath::Max(TileFlipTime, 0.01f) + (Band + HalfCellDiagonal) / Speed;
	HandleGroundDitherTimer();
}

void ATerAreaTransitionEffectPresenter::HandleGroundDitherTimer()
{
	if (State != ETerAreaTransitionEffectState::Covering || GetMapFloorCells() <= 0)
	{
		return;
	}

	for (const TWeakObjectPtr<AActor>& Entry : GroundDissolveActors)
	{
		if (AActor* Actor = Entry.Get(); Actor && !Actor->IsHidden())
		{
			// Ground keeps the map PP stencil path; only its material is replaced.
			BeginObjectDither(Actor, false);
		}
	}

	const double Remaining = GroundDitherEndTime - GetWorld()->GetTimeSeconds();
	if (Remaining > 0.0)
	{
		GetWorldTimerManager().SetTimer(GroundHiddenTimer, this, &ThisClass::HandleGroundHiddenTimer, Remaining);
	}
	else
	{
		HandleGroundHiddenTimer();
	}
}

void ATerAreaTransitionEffectPresenter::HandleGroundHiddenTimer()
{
	if (State != ETerAreaTransitionEffectState::Covering)
	{
		return;
	}

	// Huge terrain bounds extend beyond the room. Finish at the void deadline rather than waiting for the whole actor.
	const TArray<TWeakObjectPtr<UTerTransitionDitherComponent>> Dithers = GroundDithers;
	for (const TWeakObjectPtr<UTerTransitionDitherComponent>& Entry : Dithers)
	{
		if (UTerTransitionDitherComponent* Dither = Entry.Get())
		{
			Dither->FinishNow();
		}
	}
	// Landscape and ground without a usable dither material stay visible until this same deadline.
	for (const TWeakObjectPtr<AActor>& Entry : GroundDissolveActors)
	{
		if (AActor* Actor = Entry.Get(); Actor && !Actor->IsHidden())
		{
			HideActor(Actor, false);
		}
	}
}

void ATerAreaTransitionEffectPresenter::CancelGroundDithers()
{
	for (const TWeakObjectPtr<UTerTransitionDitherComponent>& Entry : GroundDithers)
	{
		if (UTerTransitionDitherComponent* Dither = Entry.Get())
		{
			Dither->Cancel();
		}
	}
	GroundDithers.Reset();
}

void ATerAreaTransitionEffectPresenter::BeginObjectDither(AActor* Actor, bool bAppear)
{
	if (TerTransitionActorFilter::IsExcluded(Actor))
	{
		return;
	}
	const bool bGround = !bAppear && GroundDissolveActors.Contains(Actor);
	UClass* LandscapeClass = TerAreaTransitionEffectPresenterPrivate::GetLandscapeProxyClass();
	if (!ObjectDissolveMaterial || (bGround && LandscapeClass && Actor->IsA(LandscapeClass)))
	{
		// Ground without a dither waits for HandleGroundHiddenTimer; other objects keep their fallback.
		if (!bAppear && !bGround)
		{
			HideActor(Actor, !bGround);
		}
		return;
	}
	const FVector Origin = RoomRoot->GetComponentLocation();
	double Start = bAppear ? RevealStartTime + RevealWallDelay + RevealFloorDelay : CoverStartTime;
	float Speed = (bAppear ? FMath::Max(MapWaveSpeed, 0.1f) : FMath::Max(ObjectWaveSpeed, 0.1f)) * CellSize;
	if (bGround)
	{
		Start = GroundDitherStartTime;
		Speed = FMath::Max(FloorWaveSpeed, 0.1f) * CellSize;
	}
	UTerTransitionDitherComponent* Dither = UTerTransitionDitherComponent::Begin(Actor, ObjectDissolveMaterial, Origin, Start, Speed,
		ObjectDissolveBand, bAppear);
	if (!Dither)
	{
		if (!bAppear && !bGround)
		{
			HideActor(Actor, !bGround);
		}
		return;
	}
	Dither->OnFinished.AddUObject(this, &ThisClass::HandleDitherFinished);
	ActiveDithers.Add(Dither);
	if (bGround)
	{
		GroundDithers.Add(Dither);
	}
}

void ATerAreaTransitionEffectPresenter::HandleDitherFinished(AActor* Actor, bool bAppear)
{
	if (!bAppear && IsValid(Actor) && !Actor->IsHidden())
	{
		HideActor(Actor, !GroundDissolveActors.Contains(Actor));
	}
}

void ATerAreaTransitionEffectPresenter::FinishDisappearingDithers()
{
	// Copy: finishing broadcasts into HideActor but never touches ActiveDithers.
	const TArray<TWeakObjectPtr<UTerTransitionDitherComponent>> Dithers = ActiveDithers;
	for (const TWeakObjectPtr<UTerTransitionDitherComponent>& Dither : Dithers)
	{
		if (UTerTransitionDitherComponent* Valid = Dither.Get(); Valid && !Valid->IsAppear())
		{
			Valid->FinishNow();
		}
	}
	ActiveDithers.RemoveAll([](const TWeakObjectPtr<UTerTransitionDitherComponent>& Dither) { return !Dither.IsValid(); });
}

void ATerAreaTransitionEffectPresenter::CancelDithers()
{
	for (const TWeakObjectPtr<UTerTransitionDitherComponent>& Dither : ActiveDithers)
	{
		if (UTerTransitionDitherComponent* Valid = Dither.Get())
		{
			Valid->Cancel();
		}
	}
	ActiveDithers.Reset();
}

void ATerAreaTransitionEffectPresenter::ReleaseSpawnHold(bool bWithAppearance)
{
	if (!bHeldSpawns)
	{
		return;
	}
	bHeldSpawns = false;
	UTerWorldResetSubsystem* Reset = GetWorld() ? GetWorld()->GetSubsystem<UTerWorldResetSubsystem>() : nullptr;
	if (!Reset)
	{
		return;
	}
	if (bWithAppearance && ObjectDissolveMaterial)
	{
		FTerEnemySpawnAppearance Appearance;
		Appearance.Material = ObjectDissolveMaterial;
		const APawn* Pawn = GetPlayerPawn();
		Appearance.Origin = Pawn ? Pawn->GetActorLocation() : GetActorLocation();
		Appearance.Speed = FMath::Max(ObjectWaveSpeed, 0.1f) * CellSize;
		Appearance.Band = ObjectDissolveBand;
		Reset->EndEnemySpawnHold(this, true, &Appearance);
	}
	else
	{
		Reset->EndEnemySpawnHold(this, true);
	}
}

void ATerAreaTransitionEffectPresenter::HideActor(AActor* Actor, bool bDissolve)
{
	if (TerTransitionActorFilter::IsExcluded(Actor) || Actor->IsHidden())
	{
		return;
	}
	Actor->SetActorHiddenInGame(true);
	HiddenActors.Add({Actor, bDissolve, false});
	TArray<AActor*> Attached;
	Actor->GetAttachedActors(Attached, true, true);
	for (AActor* Child : Attached)
	{
		if (!TerTransitionActorFilter::IsExcluded(Child) && !Child->IsHidden())
		{
			Child->SetActorHiddenInGame(true);
			HiddenActors.Add({Child, bDissolve, true});
		}
	}
}

void ATerAreaTransitionEffectPresenter::RestoreHidden()
{
	for (const FTerAreaTransitionHiddenActor& Entry : HiddenActors)
	{
		if (AActor* Valid = Entry.Actor.Get())
		{
			Valid->SetActorHiddenInGame(false);
		}
	}
	HiddenActors.Reset();
	PendingDissolve.Reset();
}

void ATerAreaTransitionEffectPresenter::RestoreHiddenStatic()
{
	for (int32 Index = HiddenActors.Num() - 1; Index >= 0; --Index)
	{
		const FTerAreaTransitionHiddenActor& Entry = HiddenActors[Index];
		if (Entry.bDissolve)
		{
			continue;
		}
		if (AActor* Valid = Entry.Actor.Get())
		{
			Valid->SetActorHiddenInGame(false);
		}
		HiddenActors.RemoveAtSwap(Index);
	}
}

void ATerAreaTransitionEffectPresenter::ApplyGhost()
{
	if (GhostMesh.IsValid() || !GhostMaterial)
	{
		return;
	}
	APawn* Pawn = GetPlayerPawn();
	USkeletalMeshComponent* Mesh = Pawn ? Pawn->FindComponentByClass<USkeletalMeshComponent>() : nullptr;
	if (!Mesh)
	{
		return;
	}
	GhostMesh = Mesh;
	PrevOverlay = Mesh->GetOverlayMaterial();
	Mesh->SetOverlayMaterial(GhostMaterial);
}

void ATerAreaTransitionEffectPresenter::ClearGhost()
{
	if (UMeshComponent* Mesh = GhostMesh.Get())
	{
		Mesh->SetOverlayMaterial(PrevOverlay);
	}
	GhostMesh.Reset();
	PrevOverlay = nullptr;
}

void ATerAreaTransitionEffectPresenter::SwapPlayer()
{
	APawn* Pawn = GetPlayerPawn();
	if (!Pawn || !HoloPlayerMaterial || bPlayerSwapped)
	{
		return;
	}
	TArray<UMeshComponent*> Meshes;
	Pawn->GetComponents<UMeshComponent>(Meshes);
	TArray<AActor*> Attached;
	Pawn->GetAttachedActors(Attached, true, true);
	for (AActor* Actor : Attached)
	{
		if (Actor)
		{
			TArray<UMeshComponent*> ActorMeshes;
			Actor->GetComponents<UMeshComponent>(ActorMeshes);
			Meshes.Append(ActorMeshes);
		}
	}
	// One instance for every slot: the reveal drives its SolidStart.
	PlayerHoloMID = UMaterialInstanceDynamic::Create(HoloPlayerMaterial, this);
	UMaterialInterface* Holo = PlayerHoloMID ? static_cast<UMaterialInterface*>(PlayerHoloMID) : HoloPlayerMaterial.Get();
	for (UMeshComponent* Mesh : Meshes)
	{
		for (int32 Slot = 0; Slot < Mesh->GetNumMaterials(); ++Slot)
		{
			FTerAreaTransitionSavedSlot& Saved = SavedSlots.AddDefaulted_GetRef();
			Saved.Component = Mesh;
			Saved.Index = Slot;
			Saved.Material = Mesh->GetMaterial(Slot);
			Mesh->SetMaterial(Slot, Holo);
		}
	}
	bPlayerSwapped = true;
}

void ATerAreaTransitionEffectPresenter::RestorePlayer()
{
	for (const FTerAreaTransitionSavedSlot& Saved : SavedSlots)
	{
		if (UMeshComponent* Mesh = Saved.Component.Get())
		{
			Mesh->SetMaterial(Saved.Index, Saved.Material);
		}
	}
	SavedSlots.Reset();
	PlayerHoloMID = nullptr;
	bPlayerSwapped = false;
}

void ATerAreaTransitionEffectPresenter::HandlePlayerSolidTimer()
{
	using namespace TerAreaTransitionEffectPresenterPrivate;

	const bool bWasSwapped = bPlayerSwapped;
	TArray<TWeakObjectPtr<UMeshComponent>> Meshes;
	for (const FTerAreaTransitionSavedSlot& Saved : SavedSlots)
	{
		Meshes.AddUnique(Saved.Component);
	}
	RestorePlayer();
	if (!bWasSwapped || !PlayerRestoreMaterial || State != ETerAreaTransitionEffectState::Revealing)
	{
		return;
	}
	PlayerRestoreMID = UMaterialInstanceDynamic::Create(PlayerRestoreMaterial, this);
	if (!PlayerRestoreMID)
	{
		return;
	}
	// The overlay starts as the solid holo silhouette and dithers away bottom-up over PlayerRestoreTime.
	const APawn* Pawn = GetPlayerPawn();
	const UCapsuleComponent* Capsule = Pawn ? Pawn->FindComponentByClass<UCapsuleComponent>() : nullptr;
	const double HalfHeight = Capsule ? Capsule->GetScaledCapsuleHalfHeight() : 90.0;
	// Front metric of the dither shader: length(xy, z * 0.6); reach the head and the arms, plus the band.
	const float Reach = static_cast<float>(HalfHeight * 2.0 * 0.6 + 50.0) + PlayerRestoreBand;
	// Tick keeps the origin on the feet: there is no treadmill while revealing, the player may run.
	PlayerRestoreMID->SetVectorParameterValue(DitherOriginName, FLinearColor(GetPlayerFeet()));
	PlayerRestoreMID->SetScalarParameterValue(DitherFrontStartName, static_cast<float>(GetWorld()->GetTimeSeconds()));
	PlayerRestoreMID->SetScalarParameterValue(DitherFrontSpeedName, Reach / FMath::Max(PlayerRestoreTime, 0.05f));
	PlayerRestoreMID->SetScalarParameterValue(DitherBandName, PlayerRestoreBand);
	// The ghost outline belongs to the isolation and uses the same overlay slot.
	ClearGhost();
	for (const TWeakObjectPtr<UMeshComponent>& Weak : Meshes)
	{
		if (UMeshComponent* Mesh = Weak.Get())
		{
			FTerAreaTransitionSavedSlot& Saved = SavedOverlays.AddDefaulted_GetRef();
			Saved.Component = Mesh;
			Saved.Material = Mesh->GetOverlayMaterial();
			Mesh->SetOverlayMaterial(PlayerRestoreMID);
		}
	}
	GetWorldTimerManager().SetTimer(PlayerRestoreTimer, this, &ThisClass::HandlePlayerRestoreTimer, FMath::Max(PlayerRestoreTime, 0.05f));
}

FVector ATerAreaTransitionEffectPresenter::GetPlayerFeet() const
{
	const APawn* Pawn = GetPlayerPawn();
	if (!Pawn)
	{
		return GetActorLocation();
	}
	const UCapsuleComponent* Capsule = Pawn->FindComponentByClass<UCapsuleComponent>();
	return Pawn->GetActorLocation() - FVector(0.0, 0.0, Capsule ? Capsule->GetScaledCapsuleHalfHeight() : 90.0);
}

void ATerAreaTransitionEffectPresenter::HandlePlayerRestoreTimer()
{
	ClearPlayerRestoreOverlays();
}

void ATerAreaTransitionEffectPresenter::ClearPlayerRestoreOverlays()
{
	for (const FTerAreaTransitionSavedSlot& Saved : SavedOverlays)
	{
		// Only where the overlay is still ours: another system may have replaced it meanwhile.
		UMeshComponent* Mesh = Saved.Component.Get();
		if (Mesh && Mesh->GetOverlayMaterial() == PlayerRestoreMID)
		{
			Mesh->SetOverlayMaterial(Saved.Material);
		}
	}
	SavedOverlays.Reset();
	PlayerRestoreMID = nullptr;
}

void ATerAreaTransitionEffectPresenter::SetMPCScalar(FName Name, float Value) const
{
	UWorld* World = GetWorld();
	if (!TransitionMPC || !World)
	{
		return;
	}
	if (UMaterialParameterCollectionInstance* Instance = World->GetParameterCollectionInstance(TransitionMPC))
	{
		Instance->SetScalarParameterValue(Name, Value);
	}
}

void ATerAreaTransitionEffectPresenter::SetMPCVector(FName Name, const FLinearColor& Value) const
{
	UWorld* World = GetWorld();
	if (!TransitionMPC || !World)
	{
		return;
	}
	if (UMaterialParameterCollectionInstance* Instance = World->GetParameterCollectionInstance(TransitionMPC))
	{
		Instance->SetVectorParameterValue(Name, Value);
	}
}

bool ATerAreaTransitionEffectPresenter::UsesMapWave() const
{
	return bUseRoom && bUseMapWave && PatternMID != nullptr;
}

double ATerAreaTransitionEffectPresenter::GetMapFrontTime() const
{
	if (!UsesMapWave())
	{
		return 0.0;
	}

	return (MapRadius + CellSize) / (FMath::Max(static_cast<double>(MapWaveSpeed), 0.1) * CellSize);
}

double ATerAreaTransitionEffectPresenter::GetEndPulseStart() const
{
	if (!bEndPulse || !UsesMapWave())
	{
		return -1.0;
	}
	return FMath::Max(RevealWallDelay + RevealFloorDelay + GetMapFrontTime() + EndPulseDelay, 0.0);
}

float ATerAreaTransitionEffectPresenter::GetPlayerRestoreDuration() const
{
	if (!HoloPlayerMaterial)
	{
		return 0.0f;
	}
	return PlayerSolidTime + (PlayerRestoreMaterial ? PlayerRestoreTime : 0.0f);
}

int32 ATerAreaTransitionEffectPresenter::GetMapFloorCells() const
{
	if (!bMapFloorTiles || !UsesMapWave())
	{
		return 0;
	}
	return FMath::Clamp(FMath::CeilToInt32(MapRadius / FMath::Max(CellSize, 1.0f)), 2, 32);
}

void ATerAreaTransitionEffectPresenter::SetupMapWave()
{
	using namespace TerAreaTransitionEffectPresenterPrivate;

	PatternMID = UMaterialInstanceDynamic::Create(PatternMaterial, this);
	if (!PatternMID)
	{
		return;
	}
	PostProcess->AddOrUpdateBlendable(PatternMID, 1.0f);

	// Owned components: tagged for the whole lifetime, nothing to restore.
	for (UPrimitiveComponent* Primitive : {static_cast<UPrimitiveComponent*>(Room), static_cast<UPrimitiveComponent*>(CeilingBlocks),
		static_cast<UPrimitiveComponent*>(UnderPlane)})
	{
		Primitive->SetCustomDepthStencilValue(MapExcludeStencil);
		Primitive->SetRenderCustomDepth(true);
	}
}

void ATerAreaTransitionEffectPresenter::WriteMapWaveParams() const
{
	using namespace TerAreaTransitionEffectPresenterPrivate;

	if (!UsesMapWave())
	{
		return;
	}
	PatternMID->SetScalarParameterValue(ExcludeStencilName, static_cast<float>(MapExcludeStencil));
	PatternMID->SetScalarParameterValue(FrontSpeedName, FMath::Max(MapWaveSpeed, 0.1f) * CellSize);
	PatternMID->SetScalarParameterValue(MapRadiusName, MapRadius);
	PatternMID->SetScalarParameterValue(MapRevealDelayName, RevealWallDelay + RevealFloorDelay);
	// Map cells share the room floor grid (same size, origin at RoomRoot) so floor tiles and map tiles read as one surface.
	PatternMID->SetScalarParameterValue(TileSizeName, CellSize);
	PatternMID->SetScalarParameterValue(EndPulseStartName, static_cast<float>(GetEndPulseStart()));
	PatternMID->SetScalarParameterValue(EndPulseSpeedName, FMath::Max(EndPulseSpeed, 0.1f) * CellSize);
	PatternMID->SetScalarParameterValue(EndPulseRadiusName, EndPulseRadius);
	PatternMID->SetScalarParameterValue(VoidFadeTimeName, MapVoidFadeTime);
	PatternMID->SetScalarParameterValue(TileInTimeName, MapTileInTime);
}

void ATerAreaTransitionEffectPresenter::MarkPlayerStencil()
{
	if (APawn* Pawn = GetPlayerPawn())
	{
		MarkActorStencil(Pawn, MapExcludeStencil);
	}
}

void ATerAreaTransitionEffectPresenter::MarkActorStencil(AActor* Actor, int32 Value)
{
	TArray<AActor*> Actors;
	Actor->GetAttachedActors(Actors, true, true);
	Actors.Add(Actor);
	for (AActor* Each : Actors)
	{
		if (TerTransitionActorFilter::IsExcluded(Each))
		{
			continue;
		}
		TArray<UPrimitiveComponent*> Primitives;
		Each->GetComponents<UPrimitiveComponent>(Primitives);
		for (UPrimitiveComponent* Primitive : Primitives)
		{
			// The first saved state wins, so a later re-mark never records our own value as the original.
			if (!SavedStencils.ContainsByPredicate([Primitive](const FTerAreaTransitionSavedStencil& Saved) { return Saved.Component == Primitive; }))
			{
				SavedStencils.Add({Primitive, Primitive->bRenderCustomDepth != 0, Primitive->CustomDepthStencilValue});
			}
			Primitive->SetCustomDepthStencilValue(Value);
			Primitive->SetRenderCustomDepth(true);
		}
	}
}

void ATerAreaTransitionEffectPresenter::RestorePlayerStencil()
{
	for (const FTerAreaTransitionSavedStencil& Saved : SavedStencils)
	{
		if (UPrimitiveComponent* Primitive = Saved.Component.Get())
		{
			Primitive->SetCustomDepthStencilValue(Saved.StencilValue);
			Primitive->SetRenderCustomDepth(Saved.bRenderCustomDepth);
		}
	}
	SavedStencils.Reset();
}

APawn* ATerAreaTransitionEffectPresenter::GetPlayerPawn() const
{
	return UGameplayStatics::GetPlayerPawn(this, 0);
}
