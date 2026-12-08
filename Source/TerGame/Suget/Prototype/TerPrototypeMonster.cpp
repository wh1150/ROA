// Copyright Epic Games, Inc. All Rights Reserved.

#include "Suget/Prototype/TerPrototypeMonster.h"

#include "Suget/Scan/TerScannableComponent.h"
#include "Suget/TerSuget.h"
#include "Components/SphereComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/CollisionProfile.h"
#include "Engine/StaticMesh.h"
#include "EngineUtils.h"
#include "GameFramework/Pawn.h"
#include "Materials/MaterialInterface.h"
#include "Physics/TerPhysics.h"
#include "UObject/ConstructorHelpers.h"

ATerPrototypeMonster::ATerPrototypeMonster()
{
	PrimaryActorTick.bCanEverTick = false;

	CubeMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Cube"));
	CubeMesh->SetCollisionProfileName(UCollisionProfile::BlockAllDynamic_ProfileName);
	CubeMesh->SetCollisionObjectType(ECC_WorldDynamic);
	CubeMesh->SetRelativeScale3D(FVector(1.0f));
	SetRootComponent(CubeMesh);

	static ConstructorHelpers::FObjectFinder<UStaticMesh> CubeAsset(TEXT("/Engine/BasicShapes/Cube.Cube"));
	if (CubeAsset.Succeeded())
	{
		CubeMesh->SetStaticMesh(CubeAsset.Object);
	}

	static ConstructorHelpers::FObjectFinder<UMaterialInterface> BasicMaterial(
		TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));
	if (BasicMaterial.Succeeded())
	{
		CubeMesh->SetMaterial(0, BasicMaterial.Object);
	}

	ThreatRange = CreateDefaultSubobject<USphereComponent>(TEXT("ThreatRange"));
	ThreatRange->SetupAttachment(CubeMesh);
	ThreatRange->InitSphereRadius(ThreatRadius);
	ThreatRange->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	ThreatRange->SetCollisionResponseToAllChannels(ECR_Ignore);
	ThreatRange->SetCollisionResponseToChannel(ECC_Pawn, ECR_Overlap);
	ThreatRange->SetCollisionResponseToChannel(TerObjectType::Player, ECR_Overlap);
	ThreatRange->SetGenerateOverlapEvents(true);
	ThreatRange->OnComponentBeginOverlap.AddDynamic(this, &ThisClass::HandleThreatBeginOverlap);

	DisengageRange = CreateDefaultSubobject<USphereComponent>(TEXT("DisengageRange"));
	DisengageRange->SetupAttachment(CubeMesh);
	DisengageRange->InitSphereRadius(DisengageRadius);
	DisengageRange->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	DisengageRange->SetCollisionResponseToAllChannels(ECR_Ignore);
	DisengageRange->SetCollisionResponseToChannel(ECC_Pawn, ECR_Overlap);
	DisengageRange->SetCollisionResponseToChannel(TerObjectType::Player, ECR_Overlap);
	DisengageRange->SetGenerateOverlapEvents(true);
	DisengageRange->OnComponentEndOverlap.AddDynamic(this, &ThisClass::HandleDisengageEndOverlap);

	ScannableComponent = CreateDefaultSubobject<UTerScannableComponent>(TEXT("Scannable"));
	ScannableComponent->SetMaxScanDistance(5000.0f);
	ScannableComponent->SetMarkerColor(FLinearColor(1.0f, 0.08f, 0.05f));
	ScannableComponent->SetScannableInfo(
		NSLOCTEXT("TerScan", "PrototypeMonsterName", "몬스터"),
		NSLOCTEXT("TerScan", "PrototypeMonsterDescription", "스캔 가능한 테스트용 몬스터"));
}

void ATerPrototypeMonster::BeginPlay()
{
	Super::BeginPlay();
	CubeMesh->SetCollisionResponseToChannel(ECC_Camera, ECR_Ignore);

	// Existing Blueprint and placed-instance collision overrides predate the Player channel.
	ThreatRange->SetCollisionResponseToChannel(TerObjectType::Player, ECR_Overlap);
	DisengageRange->SetCollisionResponseToChannel(TerObjectType::Player, ECR_Overlap);

	TArray<AActor*> OverlappingPawns;
	ThreatRange->GetOverlappingActors(OverlappingPawns, APawn::StaticClass());
	for (AActor* OverlappingActor : OverlappingPawns)
	{
		APawn* OverlappingPawn = Cast<APawn>(OverlappingActor);
		if (OverlappingPawn && OverlappingPawn->IsPlayerControlled())
		{
			ActivateEncounter(OverlappingPawn);
			break;
		}
	}
}

void ATerPrototypeMonster::OnConstruction(const FTransform& Transform)
{
	Super::OnConstruction(Transform);
	ThreatRange->SetSphereRadius(ThreatRadius);
	DisengageRange->SetSphereRadius(FMath::Max(ThreatRadius, DisengageRadius));
	CubeMesh->SetVectorParameterValueOnMaterials(TEXT("Color"), FVector(PrototypeColor));
}

void ATerPrototypeMonster::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	DeactivateEncounter();

	Super::EndPlay(EndPlayReason);
}

void ATerPrototypeMonster::HandleThreatBeginOverlap(UPrimitiveComponent* OverlappedComponent, AActor* OtherActor,
	UPrimitiveComponent* OtherComponent, int32 OtherBodyIndex, bool bFromSweep, const FHitResult& SweepResult)
{
	APawn* OverlappingPawn = Cast<APawn>(OtherActor);
	if (!OverlappingPawn || !OverlappingPawn->IsPlayerControlled())
	{
		return;
	}

	ActivateEncounter(OverlappingPawn);
}

void ATerPrototypeMonster::HandleDisengageEndOverlap(UPrimitiveComponent* OverlappedComponent, AActor* OtherActor,
	UPrimitiveComponent* OtherComponent, int32 OtherBodyIndex)
{
	if (OtherActor == EncounterPlayer.Get())
	{
		DeactivateEncounter();
	}
}

void ATerPrototypeMonster::ActivateEncounter(APawn* PlayerPawn)
{
	if (bEncounterActive || !IsValid(PlayerPawn))
	{
		return;
	}

	bEncounterActive = true;
	EncounterPlayer = PlayerPawn;
	for (TActorIterator<ATerSuget> It(GetWorld()); It; ++It)
	{
		ATerSuget* Suget = *It;
		ThreatenedSugets.Add(Suget);
		Suget->RegisterThreat(this, FVector::ZeroVector, false);
	}
}

void ATerPrototypeMonster::DeactivateEncounter()
{
	if (!bEncounterActive)
	{
		return;
	}

	bEncounterActive = false;
	EncounterPlayer.Reset();
	for (ATerSuget* Suget : ThreatenedSugets)
	{
		if (IsValid(Suget))
		{
			Suget->UnregisterThreat(this);
		}
	}
	ThreatenedSugets.Reset();
}
