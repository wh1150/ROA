#include "World/Event/TerAreaTransitionEffectPresenter.h"

#include "Components/CapsuleComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/LightComponent.h"
#include "Components/PostProcessComponent.h"
#include "Components/RectLightComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/SkyLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/DirectionalLight.h"
#include "Engine/SkyLight.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/Character.h"
#include "Kismet/GameplayStatics.h"
#include "Kismet/KismetSystemLibrary.h"
#include "Materials/MaterialInterface.h"
#include "Materials/MaterialParameterCollection.h"
#include "Materials/MaterialParameterCollectionInstance.h"
#include "Physics/TerPhysics.h"
#include "TerLogChannels.h"
#include "TimerManager.h"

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

	constexpr float RescanInterval = 0.5f;
	constexpr double DebugMoveZ = 92.0;
	/** Diagonal factor for the wave arrival at the room corner. */
	constexpr double Diagonal = 1.415;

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

	PostProcess = CreateDefaultSubobject<UPostProcessComponent>(TEXT("PostProcess"));
	PostProcess->SetupAttachment(RootComponent);
	PostProcess->bUnbound = true;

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

	if (PatternMaterial)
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
	SetRoomVisible(false);

	if (bDebugAutoRun)
	{
		StartCover(FGuid::NewGuid(), FGuid::NewGuid());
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
	RestorePlayer();
	RestoreHidden();
	RestoreLights();

	const double Now = GetWorld()->GetTimeSeconds();
	CoverStartTime = Now;
	RevealStartTime = -1.0;
	if (bUseRoom)
	{
		ComputeRoomConfig();
	}
	else
	{
		EffectiveCoverDuration = FMath::Max(CoverDuration, 0.05f);
		EffectiveRevealDuration = FMath::Max(RevealDuration, 0.05f);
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
		RoomSim.Reset(RoomLimits.RoomHalf);
		Scroll = FVector2D::ZeroVector;
		WriteRoomMPC();
		SetRoomVisible(true);
		HideRoomActors();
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
	OnCoverBegin();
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
	RestorePlayer();

	RevealStartTime = GetWorld()->GetTimeSeconds();
	SetMPCScalar(TerAreaTransitionEffectPresenterPrivate::RevealStartTimeName, static_cast<float>(RevealStartTime));
	State = ETerAreaTransitionEffectState::Revealing;
	Timers.SetTimer(RevealTimer, this, &ThisClass::HandleRevealTimer, EffectiveRevealDuration);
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
	if (bUseRoom)
	{
		HideRoomActors();
		GetWorldTimerManager().SetTimer(RescanTimer, this, &ThisClass::HandleRescanTimer, TerAreaTransitionEffectPresenterPrivate::RescanInterval, true);
	}
	if (bDebugAutoRun && !bHoldIsolation)
	{
		GetWorldTimerManager().SetTimer(DebugLoadTimer, this, &ThisClass::HandleDebugLoaded, FMath::Max(DebugLoadSeconds, 0.01f));
	}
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
	ClearTimers();
	ClearGhost();
	RestorePlayer();
	RestoreHidden();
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

	double Cover = CoverDiag + Flip;
	double Reveal = RevealWallDelay + RevealFloorDelay + RevealDiag + Flip;
	if (bUseWalls)
	{
		Cover = FMath::Max(Cover, WallDelay + WallRowSpread + Flip);
		Reveal = FMath::Max(Reveal, RevealWallDelay + WallRowSpread + Flip);
	}
	if (bUseCeiling)
	{
		Cover = FMath::Max(Cover, CeilDelay + CoverDiag + Flip);
		Reveal = FMath::Max(Reveal, RevealDiag + Flip);
	}
	EffectiveCoverDuration = static_cast<float>(Cover + 0.05);
	EffectiveRevealDuration = static_cast<float>(Reveal + 0.05);

	SetMPCVector(RoomTimeAName, FLinearColor(TileFlipTime, FloorWaveSpeed, WallDelay, WallRowSpread));
	SetMPCVector(RoomTimeBName, FLinearColor(CeilDelay, RevealWallDelay, RevealFloorDelay, WallOpenSpread));
	SetMPCVector(RoomModeAName, FLinearColor(bUseWalls ? 1.0f : 0.0f, bUseCeiling ? 1.0f : 0.0f,
		static_cast<float>(WallOpenMode), static_cast<float>(WallRiseMode)));
	SetMPCVector(RoomModeBName, FLinearColor(bDoorInward ? 1.0f : 0.0f, bSplitAtPlayer ? 1.0f : 0.0f, bWallRiseTopDown ? 1.0f : 0.0f, 1.0f));
}

void ATerAreaTransitionEffectPresenter::AlignToPawn()
{
	APawn* Pawn = GetPlayerPawn();
	if (!Pawn)
	{
		return;
	}
	SetActorLocation(Pawn->GetActorLocation(), false, nullptr, ETeleportType::TeleportPhysics);
	if (const UCapsuleComponent* Capsule = Pawn->FindComponentByClass<UCapsuleComponent>())
	{
		RoomRoot->SetRelativeLocation(FVector(0.0, 0.0, FloorLift - Capsule->GetScaledCapsuleHalfHeight()), false, nullptr, ETeleportType::TeleportPhysics);
	}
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
	const double Cell = CellSize;
	const double Thick = TileThickness;
	const FVector Scale(Cell / 100.0, Cell / 100.0, Thick / 100.0);
	auto Wrap = [N](int32 Index)
	{
		return Index + N * FMath::RoundToDouble((-Index - 0.5) / N);
	};

	TArray<FTransform> Transforms;
	Transforms.Reserve(2 * N * N + 4 * 2 * N * WallRows);

	for (int32 Type = 0; Type < 2; ++Type)
	{
		const double Z = Type == 0 ? -Thick * 0.5 : WallRows * Cell + Thick * 0.5;
		for (int32 I = 0; I < N; ++I)
		{
			for (int32 J = 0; J < N; ++J)
			{
				Transforms.Emplace(FQuat::Identity, FVector((Wrap(I) + 0.5) * Cell, (Wrap(J) + 0.5) * Cell, Z), Scale);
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
		for (int32 I = 0; I < N; ++I)
		{
			for (int32 J = 0; J < N; ++J)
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

void ATerAreaTransitionEffectPresenter::SetRoomVisible(bool bVisible)
{
	if (bVisible && RoomMaterial)
	{
		Room->SetMaterial(0, RoomMaterial);
	}
	Room->SetVisibility(bVisible);
	UnderPlane->SetVisibility(bVisible);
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
	RoomSim.Update(Now, StepDuration, Scroll / CellSize, RoomLimits);
	WriteRoomMPC();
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
	ACharacter* Character = UGameplayStatics::GetPlayerCharacter(this, 0);
	if (!Character)
	{
		return;
	}
	TArray<AActor*> Ignored;
	Character->GetAttachedActors(Ignored, true, true);
	if (AActor* Base = APawn::GetMovementBaseActor(Character))
	{
		Ignored.Add(Base);
	}
	Ignored.Add(Character);
	Ignored.Add(this);

	const double Extent = (RoomLimits.RoomHalf + 3.5) * CellSize;
	const FVector Center = RoomRoot->GetComponentLocation() + FVector(0.0, 0.0, 300.0);
	TArray<AActor*> Found;
	UKismetSystemLibrary::BoxOverlapActors(this, Center, FVector(Extent, Extent, 400.0), HideObjectTypes, nullptr, {this, Character}, Found);
	UClass* LandscapeClass = TerAreaTransitionEffectPresenterPrivate::GetLandscapeProxyClass();
	for (AActor* Actor : Found)
	{
		if (!Actor || Actor->IsHidden() || Ignored.Contains(Actor) || (LandscapeClass && Actor->IsA(LandscapeClass)))
		{
			continue;
		}
		HideActor(Actor);
	}

	// Pawns in range regardless of their collision object type (enemies, companions).
	for (TActorIterator<APawn> It(GetWorld()); It; ++It)
	{
		APawn* Pawn = *It;
		if (Pawn->IsHidden() || Ignored.Contains(Pawn) || FVector::Dist2D(Pawn->GetActorLocation(), Center) >= Extent)
		{
			continue;
		}
		HideActor(Pawn);
	}
}

void ATerAreaTransitionEffectPresenter::HideActor(AActor* Actor)
{
	Actor->SetActorHiddenInGame(true);
	HiddenActors.Add(Actor);
	TArray<AActor*> Attached;
	Actor->GetAttachedActors(Attached, true, true);
	for (AActor* Child : Attached)
	{
		if (Child && !Child->IsHidden())
		{
			Child->SetActorHiddenInGame(true);
			HiddenActors.Add(Child);
		}
	}
}

void ATerAreaTransitionEffectPresenter::RestoreHidden()
{
	for (const TWeakObjectPtr<AActor>& Actor : HiddenActors)
	{
		if (AActor* Valid = Actor.Get())
		{
			Valid->SetActorHiddenInGame(false);
		}
	}
	HiddenActors.Reset();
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
	for (UMeshComponent* Mesh : Meshes)
	{
		for (int32 Slot = 0; Slot < Mesh->GetNumMaterials(); ++Slot)
		{
			FTerAreaTransitionSavedSlot& Saved = SavedSlots.AddDefaulted_GetRef();
			Saved.Component = Mesh;
			Saved.Index = Slot;
			Saved.Material = Mesh->GetMaterial(Slot);
			Mesh->SetMaterial(Slot, HoloPlayerMaterial);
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
	bPlayerSwapped = false;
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

APawn* ATerAreaTransitionEffectPresenter::GetPlayerPawn() const
{
	return UGameplayStatics::GetPlayerPawn(this, 0);
}
