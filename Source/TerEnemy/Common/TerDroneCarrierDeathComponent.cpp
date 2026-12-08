#include "Common/TerDroneCarrierDeathComponent.h"

#include "Character/TerDroneCarrierSphere.h"
#include "Character/TerStrafeDrone.h"
#include "Components/AudioComponent.h"
#include "Components/ChildActorComponent.h"
#include "Components/LightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/SplineMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/Pawn.h"
#include "Items/World/TerItemPickupActor.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "NiagaraComponent.h"
#include "NiagaraFunctionLibrary.h"
#include "Sound/SoundBase.h"
#include "TimerManager.h"
#include "UObject/ConstructorHelpers.h"
#include "VFX/TerArmorVFXProfile.h"
#include "World/Spawn/TerDeathDropSource.h"

namespace TerDroneCarrierDeathPrivate
{
	static const FName PowerName(TEXT("Power"));
	static const FName FlickerName(TEXT("Flicker"));
	static const FName HeatName(TEXT("Heat"));
	static const FName BeamUVName(TEXT("BeamUVScaleSpeed"));
	static const FName BeamWidthName(TEXT("MeshWidthScale"));

	int32 CountPresentMeshes(TConstArrayView<TObjectPtr<UStaticMesh>> Meshes)
	{
		int32 Count = 0;
		for (const TObjectPtr<UStaticMesh>& Mesh : Meshes)
		{
			if (Mesh)
			{
				++Count;
			}
		}

		return Count;
	}

	/**
	 * 지형하고만 부딪히고 캐릭터·공격 판정·다른 파편과는 부딪히지 않게 한다.
	 * (껍데기 조각의 충돌 상자는 처음부터 서로 겹쳐 있어, 파편끼리 부딪히면 계속 밀어내며 튄다.)
	 */
	void SetupDebrisCollision(UPrimitiveComponent* Component)
	{
		Component->SetCollisionObjectType(ECC_PhysicsBody);
		Component->SetCollisionResponseToAllChannels(ECR_Ignore);
		Component->SetCollisionResponseToChannel(ECC_WorldStatic, ECR_Block);
		Component->SetCollisionResponseToChannel(ECC_WorldDynamic, ECR_Block);
		Component->SetCollisionEnabled(ECollisionEnabled::PhysicsOnly);
	}

	void Launch(UStaticMeshComponent* Piece, const FVector& LinearVelocity, const FVector& AngularDegrees)
	{
		Piece->DetachFromComponent(FDetachmentTransformRules::KeepWorldTransform);
		SetupDebrisCollision(Piece);
		// 바닥에서 오래 미끄러지거나 돌지 않고 묵직하게 멈추게 한다.
		Piece->SetLinearDamping(0.2f);
		Piece->SetAngularDamping(1.5f);
		// 폭발 속도가 빨라 얇은 바닥을 한 스텝에 뚫지 않게 연속 충돌 검사를 켠다.
		Piece->SetUseCCD(true);
		Piece->SetSimulatePhysics(true);
		Piece->SetPhysicsLinearVelocity(LinearVelocity);
		Piece->SetPhysicsAngularVelocityInDegrees(AngularDegrees);
	}
}

UTerDroneCarrierDeathComponent::UTerDroneCarrierDeathComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.bStartWithTickEnabled = false;
	static ConstructorHelpers::FObjectFinder<USoundBase> MinigunHitWaves[] = {
		ConstructorHelpers::FObjectFinder<USoundBase>(TEXT("/Game/Ter/Enemy/DroneCarrier/Audio/SW_DC_MinigunHit_01")),
		ConstructorHelpers::FObjectFinder<USoundBase>(TEXT("/Game/Ter/Enemy/DroneCarrier/Audio/SW_DC_MinigunHit_02")),
		ConstructorHelpers::FObjectFinder<USoundBase>(TEXT("/Game/Ter/Enemy/DroneCarrier/Audio/SW_DC_MinigunHit_03")),
		ConstructorHelpers::FObjectFinder<USoundBase>(TEXT("/Game/Ter/Enemy/DroneCarrier/Audio/SW_DC_MinigunHit_04")),
		ConstructorHelpers::FObjectFinder<USoundBase>(TEXT("/Game/Ter/Enemy/DroneCarrier/Audio/SW_DC_MinigunHit_05")),
		ConstructorHelpers::FObjectFinder<USoundBase>(TEXT("/Game/Ter/Enemy/DroneCarrier/Audio/SW_DC_MinigunHit_06")) };
	for (const ConstructorHelpers::FObjectFinder<USoundBase>& Wave : MinigunHitWaves)
	{
		if (Wave.Object) MinigunHitSounds.Add(Wave.Object);
	}
	static ConstructorHelpers::FObjectFinder<USoundBase> ArmorBreakWave(TEXT("/Game/Ter/Enemy/DroneCarrier/Audio/SW_DC_ArmorBreak"));
	ArmorBreakSound = ArmorBreakWave.Object;
	static ConstructorHelpers::FObjectFinder<USoundBase> MalfunctionWave(TEXT("/Game/Ter/Enemy/DroneCarrier/Audio/SW_DC_Malfunction"));
	MalfunctionSound = MalfunctionWave.Object;
	static ConstructorHelpers::FObjectFinder<USoundBase> ExplodeWave(TEXT("/Game/Ter/Enemy/DroneCarrier/Audio/SW_DC_Explode"));
	FinalExplosionSound = ExplodeWave.Object;

}

void UTerDroneCarrierDeathComponent::BeginPlay()
{
	Super::BeginPlay();
	// 본체의 LED MID 초기화 뒤 미리 준비한다. 전투 중 첫 명중에서는 메시를 생성하지 않는다.
	ArmorPrepareTimer = GetWorld()->GetTimerManager().SetTimerForNextTick(FTimerDelegate::CreateWeakLambda(this, [this]()
	{
		PrepareArmorPieces();
	}));
}

void UTerDroneCarrierDeathComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	ClearDropHold();
	ClearDebrisLightning();
	ClearDebrisSmoke();
	GetWorld()->GetTimerManager().ClearTimer(CorpseDissolveTimer);
	GetWorld()->GetTimerManager().ClearTimer(CorpseCleanupTimer);
	GetWorld()->GetTimerManager().ClearTimer(ArmorPrepareTimer);
	GetWorld()->GetTimerManager().ClearTimer(ArmorSparkTimer);
	Super::EndPlay(EndPlayReason);
}

void UTerDroneCarrierDeathComponent::ClearDebrisSmoke()
{
	for (const auto& Entry : DebrisSmoke)
	{
		if (UNiagaraComponent* Smoke = Entry.Value.Get())
		{
			Smoke->DeactivateImmediate();
			Smoke->ReleaseToPool();
		}
	}
	DebrisSmoke.Reset();
}

USceneComponent* UTerDroneCarrierDeathComponent::FindOwnerComponent(const FName Name) const
{
	TInlineComponentArray<USceneComponent*> Components(GetOwner());
	for (USceneComponent* Component : Components)
	{
		if (Component->GetFName() == Name) return Component;
	}
	return nullptr;
}

FVector UTerDroneCarrierDeathComponent::GetCenter() const
{
	if (Core) return Core->GetComponentLocation();
	const USceneComponent* PivotComponent = Pivot.Get();
	return PivotComponent ? PivotComponent->GetComponentLocation() : GetOwner()->GetActorLocation();
}

bool UTerDroneCarrierDeathComponent::IsDeathPiece(const UPrimitiveComponent* Component) const
{
	return Component && (Component == Core || Component == PowerCore || Chunks.Contains(Component) || Panels.Contains(Component)
		|| InnerChunks.Contains(Component) || DeckPieces.Contains(Component));
}

bool UTerDroneCarrierDeathComponent::IsReleased(const UStaticMeshComponent* Piece) const
{
	return Piece && (Piece->IsSimulatingPhysics() || LandedDebris.Contains(Piece));
}

void UTerDroneCarrierDeathComponent::LaunchDebris(UStaticMeshComponent* Piece, const FVector& LinearVelocity, const FVector& AngularDegrees,
	const uint8 Bounces)
{
	TerDroneCarrierDeathPrivate::Launch(Piece, LinearVelocity, AngularDegrees);
	// 수백 kg짜리 조각: 튀거나 시소처럼 흔들리지 않게 첫 바닥 접촉에서 박는다(Bounces만큼은 먼저 튄다).
	Piece->SetNotifyRigidBodyCollision(true);
	Piece->OnComponentHit.AddUniqueDynamic(this, &ThisClass::HandleDebrisHit);
	FTerDroneDebrisFall& Fall = FallingDebris.AddDefaulted_GetRef();
	Fall.Piece = Piece;
	Fall.LastVelocity = LinearVelocity;
	Fall.BouncesLeft = Bounces;
	SetComponentTickEnabled(true);
}

void UTerDroneCarrierDeathComponent::SpawnImpactDust(const FVector& At, const float PieceRadius, const float Speed)
{
	if (!DebrisImpactDustFX || DebrisImpactDustBudget <= 0 || Speed < DebrisImpactDustMinSpeed) return;
	// 같은 곳에 거의 동시에 떨어진 조각들은 먼지 하나를 함께 쓴다(겹쳐 보이지 않게).
	const float Now = GetWorld()->GetTimeSeconds();
	RecentDust.RemoveAllSwap([this, Now](const TPair<FVector, float>& Dust) { return Now - Dust.Value > DebrisImpactDustMergeTime; });
	const double MergeSq = FMath::Square(DebrisImpactDustMergeRadius);
	if (RecentDust.ContainsByPredicate([MergeSq, At](const TPair<FVector, float>& Dust) { return FVector::DistSquared(Dust.Key, At) < MergeSq; })) return;
	// 한도를 넘으면 가장 먼저 재생한 먼지를 끄고 새 착지에 먼지를 일으킨다(나중에 떨어진 바깥쪽 조각도 먼지가 난다).
	ActiveDust.RemoveAll([](const TWeakObjectPtr<UNiagaraComponent>& Dust) { return !Dust.IsValid() || !Dust->IsActive(); });
	while (ActiveDust.Num() >= DebrisImpactDustBudget)
	{
		if (UNiagaraComponent* Oldest = ActiveDust[0].Get()) Oldest->DeactivateImmediate();
		ActiveDust.RemoveAt(0);
	}
	RecentDust.Emplace(At, Now);
	// 조각 크기로 정한 값이 최대이고, 매번 그 절반~전체 사이에서 무작위로 골라 먼지마다 크기가 달라 보이게 한다.
	// 작게 뽑힌 먼지는 빠르게(1.5배), 크게 뽑힌 먼지는 느리게(0.85배) 재생해 가벼운 흙과 무거운 흙처럼 보이게 한다.
	const float SizeRatio = FMath::FRandRange(0.5f, 1.0f);
	const float Size = FMath::Clamp(PieceRadius / 120.0f, 0.5f, 1.8f) * SizeRatio;
	const float PlayRate = FMath::GetMappedRangeValueClamped(FVector2f(0.5f, 1.0f), FVector2f(1.5f, 0.85f), SizeRatio);
	// 이 컴포넌트를 직접 끄므로 다른 연출과 공유하는 풀에 넣지 않는다(끝나면 스스로 사라진다).
	// 재생 속도를 정한 뒤에 켜서 첫 프레임부터 같은 속도로 재생한다.
	if (UNiagaraComponent* Dust = UNiagaraFunctionLibrary::SpawnSystemAtLocation(GetWorld(), DebrisImpactDustFX, At, FRotator::ZeroRotator,
		FVector(DebrisImpactDustScale * Size), true, false, ENCPoolMethod::None))
	{
		Dust->SetCustomTimeDilation(PlayRate);
		Dust->Activate(true);
		ActiveDust.Add(Dust);
	}
}

void UTerDroneCarrierDeathComponent::HandleDebrisHit(UPrimitiveComponent* HitComponent, AActor* OtherActor,
	UPrimitiveComponent* OtherComp, FVector NormalImpulse, const FHitResult& Hit)
{
	FTerDroneDebrisFall* Fall = FallingDebris.FindByPredicate([HitComponent](const FTerDroneDebrisFall& Entry) { return Entry.Piece.Get() == HitComponent; });
	if (!Fall || Fall->bEmbedded || FMath::Abs(Hit.ImpactNormal.Z) < DebrisGroundNormalZ) return;
	UStaticMeshComponent* Piece = Fall->Piece.Get();
	// 로봇·드론 같은 폰이나 물리로 움직이는 물체 위에 박으면 그것이 비킨 뒤 공중에 뜬다.
	// 지형(폰이 아니고 물리 시뮬레이션하지 않는 것)이 조각 아래에서 받칠 때만 박는다.
	const bool bGround = OtherActor && OtherComp && !OtherActor->IsA<APawn>() && OtherActor != GetOwner() && !OtherComp->IsSimulatingPhysics();
	if (!bGround || Hit.ImpactPoint.Z > Piece->Bounds.Origin.Z) return;
	const float Now = GetWorld()->GetTimeSeconds();
	if (Now < Fall->IgnoreHitsUntil) return;
	// 접촉 직전 속도(접촉 처리 뒤 속도는 이미 튕겨 나간 값이다).
	const FVector Velocity = Fall->LastVelocity.IsNearlyZero() ? Piece->GetPhysicsLinearVelocity() : Fall->LastVelocity;
	const float Speed = Velocity.Size();
	if (Fall->BouncesLeft > 0)
	{
		// 묵직하게 한 번 튀어 오른다: 수평 속도는 줄고, 낙하 속도의 일부로 다시 뜬다(구르던 회전은 이어진다).
		--Fall->BouncesLeft;
		Fall->IgnoreHitsUntil = Now + 0.15f;
		const double Up = FMath::Max(-Velocity.Z * PowerCoreBounce, 150.0);
		Piece->SetPhysicsLinearVelocity(FVector(Velocity.X * 0.55, Velocity.Y * 0.55, Up));
		Fall->LastVelocity = Piece->GetPhysicsLinearVelocity();
		SpawnImpactDust(Hit.ImpactPoint, Piece->Bounds.SphereRadius, Speed);
		return;
	}
	Piece->OnComponentHit.RemoveDynamic(this, &ThisClass::HandleDebrisHit);
	Piece->SetNotifyRigidBodyCollision(false);
	Piece->SetSimulatePhysics(false);
	// 불꽃·전기 빔이 조각 표면을 찾는 트레이스는 계속 받는다.
	Piece->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	const float MaxDepth = FMath::Max(DebrisEmbedDepthMin, FMath::Min(DebrisEmbedDepthMax, Piece->Bounds.SphereRadius * 0.35f));
	const float Depth = FMath::Clamp(Speed * DebrisEmbedDepthPerSpeed, DebrisEmbedDepthMin, MaxDepth);
	FVector Direction = Velocity.GetSafeNormal();
	if (Direction.Z > -0.35f) Direction = (Direction * 0.5f + FVector::DownVector).GetSafeNormal();
	Fall->From = Piece->GetComponentLocation();
	Fall->To = Fall->From + Direction * Depth;
	Fall->EmbedStart = Now;
	Fall->bEmbedded = true;
	LandedDebris.Add(Piece);
	SpawnImpactDust(Hit.ImpactPoint, Piece->Bounds.SphereRadius, Speed);
	SetComponentTickEnabled(true);
}

void UTerDroneCarrierDeathComponent::UpdateFallingDebris()
{
	const float Now = GetWorld()->GetTimeSeconds();
	const float ExtraGravity = (DebrisGravityScale - 1.0f) * -GetWorld()->GetGravityZ();
	for (int32 Index = FallingDebris.Num() - 1; Index >= 0; --Index)
	{
		FTerDroneDebrisFall& Fall = FallingDebris[Index];
		UStaticMeshComponent* Piece = Fall.Piece.Get();
		if (!Piece || (!Fall.bEmbedded && !Piece->IsSimulatingPhysics()))
		{
			FallingDebris.RemoveAtSwap(Index);
			continue;
		}
		if (!Fall.bEmbedded)
		{
			Fall.LastVelocity = Piece->GetPhysicsLinearVelocity();
			if (ExtraGravity > 0.0f) Piece->AddForce(FVector(0.0, 0.0, -ExtraGravity), NAME_None, true);
			continue;
		}
		// 쿵: 처음엔 빠르게, 끝은 부드럽게 멈춘다.
		const float Alpha = DebrisEmbedTime > 0.0f ? FMath::Clamp((Now - Fall.EmbedStart) / DebrisEmbedTime, 0.0f, 1.0f) : 1.0f;
		Piece->SetWorldLocation(FMath::Lerp(Fall.From, Fall.To, 1.0f - FMath::Square(1.0f - Alpha)));
		if (Alpha >= 1.0f) FallingDebris.RemoveAtSwap(Index);
	}
}

UMaterialInterface* UTerDroneCarrierDeathComponent::FindOrCreatePieceHullMaterial(UMaterialInterface* Source)
{
	float Unused = 0.0f;
	if (!Source || !Source->GetScalarParameterValue(FHashedMaterialParameterInfo(TerDroneCarrierDeathPrivate::PowerName), Unused))
	{
		return Source;
	}
	for (UMaterialInstanceDynamic* MID : PieceHullMIDs)
	{
		if (MID->Parent == Source) return MID;
	}
	UMaterialInstanceDynamic* MID = UMaterialInstanceDynamic::Create(Source, this);
	PieceHullMIDs.Add(MID);
	HullMIDs.AddUnique(MID);
	return MID;
}

UStaticMeshComponent* UTerDroneCarrierDeathComponent::AddPiece(UStaticMesh* Mesh, const FTransform& Relative, bool bArmorHull)
{
	UStaticMeshComponent* Piece = NewObject<UStaticMeshComponent>(GetOwner());
	Piece->SetMobility(EComponentMobility::Movable);
	Piece->SetStaticMesh(Mesh);
	// 조각 표면을 직접 트레이스할 때만 쓰고, 일반 게임플레이 충돌에는 참여하지 않는다.
	Piece->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	Piece->SetCollisionResponseToAllChannels(ECR_Ignore);
	Piece->SetGenerateOverlapEvents(false);
	Piece->SetCanEverAffectNavigation(false);
	Piece->SetupAttachment(Pivot.Get());
	Piece->SetRelativeTransform(Relative);
	Piece->RegisterComponent();

	// 바깥면은 조각 메시 자신의 머티리얼로 만든 공유 LED MID를, 내부·절단면은 공용 MID를 쓴다.
	// 본체의 실행 중 머티리얼(스폰 디더·디졸브 등)은 읽지 않는다.
	const TArray<FStaticMaterial>& Slots = Mesh->GetStaticMaterials();
	for (int32 Index = 0; Index < Slots.Num(); ++Index)
	{
		const FName Slot = Slots[Index].MaterialSlotName;
		if (Slot == InteriorSlotName) Piece->SetMaterial(Index, InteriorMID);
		else if (Slot == CutSlotName) Piece->SetMaterial(Index, CutMID);
		else if (bArmorHull) Piece->SetMaterial(Index, FindOrCreatePieceHullMaterial(Slots[Index].MaterialInterface));
	}
	return Piece;
}

bool UTerDroneCarrierDeathComponent::PrepareArmorPieces()
{
	using namespace TerDroneCarrierDeathPrivate;
	if (!Chunks.IsEmpty()) return true;
	UStaticMeshComponent* Body = Cast<UStaticMeshComponent>(FindOwnerComponent(BodyComponentName));
	if (!Body || !Body->GetStaticMesh() || ShellChunkMeshes.IsEmpty()) return false;

	USceneComponent* PivotComponent = FindOwnerComponent(PivotComponentName);
	if (!PivotComponent || Body->GetAttachParent() != PivotComponent) PivotComponent = Body->GetAttachParent();
	if (!PivotComponent) return false;
	Pivot = PivotComponent;
	PivotBase = PivotComponent->GetRelativeTransform();
	BodyRadius = Body->GetStaticMesh()->GetBounds().SphereRadius * Body->GetComponentScale().GetMax();

	// 상태 LED(표면 줄·팬 발광) MID를 모은다. 떨림 중 깜빡이고 폭발하면 꺼진다.
	TInlineComponentArray<UMeshComponent*> Meshes(GetOwner());
	for (UMeshComponent* Mesh : Meshes)
	{
		for (int32 Index = 0; Index < Mesh->GetNumMaterials(); ++Index)
		{
			UMaterialInstanceDynamic* MID = Cast<UMaterialInstanceDynamic>(Mesh->GetMaterial(Index));
			float Unused = 0.0f;
			if (MID && MID->GetScalarParameterValue(FHashedMaterialParameterInfo(PowerName), Unused)) HullMIDs.AddUnique(MID);
		}
	}

	// 내부·절단면 공용 MID: 첫 조각 메시의 해당 슬롯 머티리얼을 부모로 쓴다.
	const UStaticMesh* FirstChunk = ShellChunkMeshes[0];
	UMaterialInterface* InteriorParent = CoreMaterial;
	UMaterialInterface* CutParent = nullptr;
	for (const FStaticMaterial& Slot : FirstChunk->GetStaticMaterials())
	{
		if (Slot.MaterialSlotName == InteriorSlotName && !InteriorParent) InteriorParent = Slot.MaterialInterface;
		if (Slot.MaterialSlotName == CutSlotName) CutParent = Slot.MaterialInterface;
	}
	if (InteriorParent) InteriorMID = UMaterialInstanceDynamic::Create(InteriorParent, this);
	if (CutParent) CutMID = UMaterialInstanceDynamic::Create(CutParent, this);

	// 본체를 같은 모양의 조각 묶음으로 바꿔치기한다(무늬는 로컬 좌표라 그대로 이어진다).
	const FTransform BodyRelative = Body->GetRelativeTransform();
	for (UStaticMesh* Mesh : ShellChunkMeshes)
	{
		if (Mesh) Chunks.Add(AddPiece(Mesh, BodyRelative, true));
	}
	for (UStaticMesh* Mesh : ArmorPanelMeshes)
	{
		if (Mesh) Panels.Add(AddPiece(Mesh, BodyRelative, true));
	}
	for (UStaticMesh* Mesh : InnerShellMeshes)
	{
		if (Mesh) InnerChunks.Add(AddPiece(Mesh, BodyRelative, true));
	}
	if (CoreMesh)
	{
		FTransform CoreRelative = BodyRelative;
		CoreRelative.SetScale3D(BodyRelative.GetScale3D() * CoreScale);
		Core = AddPiece(CoreMesh, CoreRelative, false);
		for (int32 Index = 0; Index < Core->GetNumMaterials(); ++Index) Core->SetMaterial(Index, InteriorMID);
	}
	// 안쪽 방: 바닥·천장 파편의 면은 내부 MID, 테두리·깨진 면은 절단면 MID. 동력 코어는 자기 머티리얼을 그대로 쓴다.
	for (const TArray<TObjectPtr<UStaticMesh>>* Deck : { &FloorPieceMeshes, &CeilingPieceMeshes })
	{
		for (UStaticMesh* Mesh : *Deck)
		{
			if (Mesh) DeckPieces.Add(AddPiece(Mesh, BodyRelative, false));
		}
	}
	if (PowerCoreMesh) PowerCore = AddPiece(PowerCoreMesh, BodyRelative, false);
	for (UStaticMeshComponent* Piece : Chunks) Piece->SetVisibility(false);
	for (UStaticMeshComponent* Piece : Panels) Piece->SetVisibility(false);
	for (UStaticMeshComponent* Piece : InnerChunks) Piece->SetVisibility(false);
	for (UStaticMeshComponent* Piece : DeckPieces) Piece->SetVisibility(false);
	for (UStaticMeshComponent* Piece : { Core.Get(), PowerCore.Get() }) if (Piece) Piece->SetVisibility(false);
	PanelPopped.Init(false, Panels.Num());
	return true;
}

void UTerDroneCarrierDeathComponent::ShowArmorPieces()
{
	if (bArmorVisible) return;
	bArmorVisible = true;
	if (USceneComponent* Body = FindOwnerComponent(BodyComponentName)) Body->SetVisibility(false);
	for (UStaticMeshComponent* Piece : Chunks) Piece->SetVisibility(true);
	for (UStaticMeshComponent* Piece : Panels) Piece->SetVisibility(true);
	for (UStaticMeshComponent* Piece : InnerChunks) Piece->SetVisibility(true);
	for (UStaticMeshComponent* Piece : DeckPieces) Piece->SetVisibility(true);
	if (PowerCore) PowerCore->SetVisibility(true);
	// 안쪽 방이 있으면 코어 구는 명중 판정에만 쓰고 그리지 않는다.
	if (Core) Core->SetVisibility(DeckPieces.IsEmpty());
}

bool UTerDroneCarrierDeathComponent::BeginDeath(const FVector& AttackDirection)
{
	if (IsDying()) return true;
	if (!PrepareArmorPieces()) return false;
	GetWorld()->GetTimerManager().ClearTimer(ArmorSparkTimer);
	ShowArmorPieces();
	USceneComponent* PivotComponent = Pivot.Get();
	PivotBase = PivotComponent->GetRelativeTransform();

	// 사망 처리(전투 컴포넌트)가 액터 충돌을 통째로 끈다. 파편 물리가 지면에 닿도록 액터 충돌은 다시 켜되,
	// 조각 외 부품은 모두 충돌을 꺼서 캐릭터를 막거나 공격에 맞지 않게 한다.
	TInlineComponentArray<UPrimitiveComponent*> Primitives(GetOwner());
	for (UPrimitiveComponent* Primitive : Primitives)
	{
		if (!IsDeathPiece(Primitive))
		{
			Primitive->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		}
	}
	GetOwner()->SetActorEnableCollision(true);

	// 대상(캐릭터) 쪽을 향한 장갑부터 PanelPopCount장을 골라, 떨림 동안 고르게·무작위 순서로 터뜨린다.
	const FVector Center = GetCenter();
	const APawn* Player = UGameplayStatics::GetPlayerPawn(this, 0);
	const FVector Toward = Player ? (Player->GetActorLocation() - Center).GetSafeNormal() : -AttackDirection.GetSafeNormal();
	TArray<int32> Order;
	for (int32 Index = 0; Index < Panels.Num(); ++Index) if (!PanelPopped[Index]) Order.Add(Index);
	Order.Sort([&](const int32 A, const int32 B)
	{
		return FVector::DotProduct((Panels[A]->Bounds.Origin - Center).GetSafeNormal(), Toward)
			> FVector::DotProduct((Panels[B]->Bounds.Origin - Center).GetSafeNormal(), Toward);
	});
	Order.SetNum(FMath::Min(PanelPopCount, Order.Num()));
	for (int32 Index = Order.Num() - 1; Index > 0; --Index) Order.Swap(Index, FMath::RandRange(0, Index));
	PanelPopTimes.Init(TNumericLimits<float>::Max(), Panels.Num());
	for (int32 Rank = 0; Rank < Order.Num(); ++Rank)
	{
		const float Alpha = Order.Num() > 1 ? static_cast<float>(Rank) / (Order.Num() - 1) : 0.0f;
		PanelPopTimes[Order[Rank]] = ShakeDuration * (0.12f + 0.72f * Alpha);
	}

	Phase = ETerDroneCarrierDeathPhase::Shaking;
	MalfunctionVoice = UGameplayStatics::SpawnSoundAtLocation(this, MalfunctionSound, GetCenter());
	Elapsed = 0.0f;
	NextHoleFXTime = 0.0f;
	NextFlickerTime = 0.0f;
	InitializeDebrisLightning();
	SetComponentTickEnabled(true);
	return true;
}

void UTerDroneCarrierDeathComponent::SetHullPower(const float Power) const
{
	for (UMaterialInstanceDynamic* MID : HullMIDs)
	{
		MID->SetScalarParameterValue(TerDroneCarrierDeathPrivate::PowerName, Power);
	}
}

void UTerDroneCarrierDeathComponent::ReceiveRideMinigunHit(const FVector& ImpactPoint, const FVector& ShotDirection)
{
	if (!MinigunHitSounds.IsEmpty())
	{
		UGameplayStatics::PlaySoundAtLocation(this, MinigunHitSounds[FMath::RandHelper(MinigunHitSounds.Num())], ImpactPoint,
			FRotator::ZeroRotator, 1.0f, FMath::FRandRange(0.9f, 1.05f), 0.0f, nullptr, nullptr, GetOwner());
	}
	ApplyArmorHits(ImpactPoint, ShotDirection, 1);
}

void UTerDroneCarrierDeathComponent::BreakArmorAt(const FVector& ImpactPoint, const FVector& HitDirection)
{
	ApplyArmorHits(ImpactPoint, HitDirection, ArmorHitsToBreak);
}

void UTerDroneCarrierDeathComponent::ApplyArmorHits(const FVector& ImpactPoint, const FVector& ShotDirection, const uint8 Hits)
{
	if (IsDying() || Chunks.IsEmpty() || ShotDirection.IsNearlyZero() || Hits == 0) return;
	const FVector Direction = ShotDirection.GetSafeNormal();
	// 앞면 장갑만 찾는다. 이미 난 구멍을 통과해 반대편 장갑에 명중 수를 더하지 않는다.
	const FVector Start = ImpactPoint - Direction * BodyRadius * 0.5f;
	const FVector End = ImpactPoint + Direction * BodyRadius * 0.2f;
	FCollisionQueryParams Params(SCENE_QUERY_STAT(TerDroneCarrierArmor), true);
	UStaticMeshComponent* Nearest = nullptr;
	FHitResult NearestHit;
	float NearestTime = 1.0f;
	FHitResult CoreHit;
	if (Core && Core->LineTraceComponent(CoreHit, Start, End, Params)) NearestTime = CoreHit.Time;
	auto Check = [&](UStaticMeshComponent* Piece)
	{
		const uint8* Count = ArmorHitCounts.Find(Piece);
		if (!Piece || IsReleased(Piece)
			|| (Count && *Count >= ArmorHitsToBreak)
			|| !FMath::LineBoxIntersection(Piece->Bounds.GetBox(), Start, End, End - Start)) return;
		FHitResult Hit;
		if (Piece->LineTraceComponent(Hit, Start, End, Params) && Hit.Time < NearestTime)
		{
			Nearest = Piece;
			NearestHit = Hit;
			NearestTime = Hit.Time;
		}
	};
	for (UStaticMeshComponent* Piece : Chunks) Check(Piece);
	for (UStaticMeshComponent* Piece : Panels) Check(Piece);
	if (!Nearest) return;
	uint8& Count = ArmorHitCounts.FindOrAdd(Nearest);
	Count = static_cast<uint8>(FMath::Min<int32>(Count + Hits, ArmorHitsToBreak));
	if (Count < ArmorHitsToBreak) return;

	ShowArmorPieces();
	const int32 PanelIndex = Panels.IndexOfByKey(Nearest);
	if (PanelIndex != INDEX_NONE) PanelPopped[PanelIndex] = true;
	// 구멍 안쪽의 코어 표면에 발화 지점을 고정해 호버·회전에도 같은 부위를 따라간다.
	const FVector HolePoint = GetCenter() + (NearestHit.ImpactPoint - GetCenter()) * CoreScale;
	PopArmorPiece(Nearest, HolePoint);
	SpawnArmorSpark();
}

bool UTerDroneCarrierDeathComponent::TraceThrownDroneImpact(const FVector& Start, const FVector& End,
	FHitResult& OutHit, bool& bOutCoreHit) const
{
	bOutCoreHit = false;
	if (IsDying()) return false;
	FCollisionQueryParams Params(SCENE_QUERY_STAT(TerDroneCarrierThrowSurface), true);
	if (Chunks.IsEmpty())
	{
		UStaticMeshComponent* Body = Cast<UStaticMeshComponent>(FindOwnerComponent(BodyComponentName));
		return Body && Body->LineTraceComponent(OutHit, Start, End, Params);
	}
	float NearestTime = 2.0f;
	FHitResult Hit;
	if (Core && Core->LineTraceComponent(Hit, Start, End, Params))
	{
		OutHit = Hit;
		NearestTime = Hit.Time;
		bOutCoreHit = bArmorVisible && !HoleLocal.IsEmpty();
	}
	auto Check = [&](UStaticMeshComponent* Piece)
	{
		const uint8* Count = ArmorHitCounts.Find(Piece);
		if (!Piece || IsReleased(Piece) || (Count && *Count >= ArmorHitsToBreak)
			|| !FMath::LineBoxIntersection(Piece->Bounds.GetBox(), Start, End, End - Start)) return;
		if (Piece->LineTraceComponent(Hit, Start, End, Params) && Hit.Time < NearestTime)
		{
			OutHit = Hit;
			NearestTime = Hit.Time;
			bOutCoreHit = false;
		}
	};
	for (UStaticMeshComponent* Piece : Chunks) Check(Piece);
	for (UStaticMeshComponent* Piece : Panels) Check(Piece);
	if (NearestTime > 1.0f) return false;
	OutHit.HitObjectHandle = FActorInstanceHandle(GetOwner());
	return true;
}

void UTerDroneCarrierDeathComponent::SpawnArmorSpark()
{
	if (IsDying() || HoleLocal.IsEmpty() || !Pivot.IsValid()) return;
	const FVector At = Pivot->GetComponentTransform().TransformPosition(HoleLocal[FMath::RandRange(0, HoleLocal.Num() - 1)]);
	if (!DebrisSparkFX.IsEmpty())
	{
		UNiagaraSystem* Spark = DebrisSparkFX[FMath::RandRange(0, DebrisSparkFX.Num() - 1)];
		if (Spark) SpawnBurst(Spark, At, (At - GetCenter()).Rotation(), FVector::OneVector, SparkBurstTime);
	}
	GetWorld()->GetTimerManager().SetTimer(ArmorSparkTimer, this, &ThisClass::SpawnArmorSpark, FMath::FRandRange(0.8f, 1.6f));
}

void UTerDroneCarrierDeathComponent::PopPanel(const int32 Index)
{
	UStaticMeshComponent* Panel = Panels[Index];
	PanelPopped[Index] = true;
	if (!Panel) return;
	PopArmorPiece(Panel, Panel->Bounds.Origin);
	SpawnDebrisLightning(Panel);
}

void UTerDroneCarrierDeathComponent::PopArmorPiece(UStaticMeshComponent* Panel, const FVector& HolePoint)
{
	using namespace TerDroneCarrierDeathPrivate;

	const FVector Center = GetCenter();
	const FVector At = Panel->Bounds.Origin;
	const FVector Out = (At - Center).GetSafeNormal();
	if (const USceneComponent* PivotComponent = Pivot.Get())
	{
		HoleLocal.Add(PivotComponent->GetComponentTransform().InverseTransformPosition(HolePoint));
	}
	LaunchDebris(Panel, Out * PanelEjectSpeed + FVector(0.0, 0.0, 250.0) + FMath::VRand() * 150.0, FMath::VRand() * 720.0);
	if (PanelPopFX)
	{
		UNiagaraFunctionLibrary::SpawnSystemAtLocation(GetWorld(), PanelPopFX, HolePoint, Out.Rotation(), FVector::OneVector, true, true, ENCPoolMethod::AutoRelease);
	}
	UGameplayStatics::PlaySoundAtLocation(this, ArmorBreakSound, HolePoint);
	// 터지는 순간 드러난 회로에서 바로 불꽃이 튄다.
	NextHoleFXTime = Elapsed;
}

void UTerDroneCarrierDeathComponent::SpawnHoleFX()
{
	const USceneComponent* PivotComponent = Pivot.Get();
	if (HoleLocal.IsEmpty() || !PivotComponent) return;

	const FVector Center = GetCenter();
	const FVector At = PivotComponent->GetComponentTransform().TransformPosition(HoleLocal[FMath::RandRange(0, HoleLocal.Num() - 1)]);
	// 구멍 안쪽(코어 표면)에서 바깥으로 튄다.
	const FVector Out = (At - Center).GetSafeNormal();
	const FVector Origin = At - Out * BodyRadius * 0.05 + FMath::VRand() * BodyRadius * 0.06;
	const FRotator Facing = (Out + FMath::VRand() * 0.35).Rotation();
	if (!HoleSparkFX.IsEmpty())
	{
		if (UNiagaraSystem* Spark = HoleSparkFX[FMath::RandRange(0, HoleSparkFX.Num() - 1)])
		{
			SpawnBurst(Spark, Origin, Facing, FVector::OneVector, SparkBurstTime);
		}
	}
	if (!HoleElectricFX.IsEmpty() && FMath::FRand() < 0.6f)
	{
		if (UNiagaraSystem* Arc = HoleElectricFX[FMath::RandRange(0, HoleElectricFX.Num() - 1)])
		{
			SpawnBurst(Arc, Origin, Facing, FVector::OneVector, SparkBurstTime);
		}
	}
}

void UTerDroneCarrierDeathComponent::SpawnBurst(UNiagaraSystem* System, const FVector& Location, const FRotator& Rotation, const FVector& Scale, const float EmitTime)
{
	UNiagaraComponent* FX = UNiagaraFunctionLibrary::SpawnSystemAtLocation(GetWorld(), System, Location, Rotation, Scale, true, true, ENCPoolMethod::AutoRelease);
	if (FX)
	{
		Bursts.Emplace(FX, GetWorld()->GetTimeSeconds() + EmitTime);
		SetComponentTickEnabled(true);
	}
}

void UTerDroneCarrierDeathComponent::StopFinishedBursts()
{
	// 방출만 멈추고 이미 나온 입자는 자연스럽게 사라지게 둔다.
	const float Now = GetWorld()->GetTimeSeconds();
	for (int32 Index = Bursts.Num() - 1; Index >= 0; --Index)
	{
		if (Now < Bursts[Index].Value) continue;
		if (UNiagaraComponent* FX = Bursts[Index].Key.Get()) FX->Deactivate();
		Bursts.RemoveAtSwap(Index);
	}
}

void UTerDroneCarrierDeathComponent::SpawnDebrisFX()
{
	// 모든 조각을 섞어 한 바퀴씩 돌며 튀긴다(무작위로만 고르면 일부 조각에 몰린다).
	if (DebrisBag.IsEmpty())
	{
		for (UStaticMeshComponent* Piece : Chunks) if (Piece) DebrisBag.Add(Piece);
		for (UStaticMeshComponent* Piece : Panels) if (Piece) DebrisBag.Add(Piece);
		for (UStaticMeshComponent* Piece : InnerChunks) if (Piece) DebrisBag.Add(Piece);
		for (UStaticMeshComponent* Piece : DeckPieces) if (Piece) DebrisBag.Add(Piece);
		if (PowerCore) DebrisBag.Add(PowerCore);
		for (int32 Index = DebrisBag.Num() - 1; Index > 0; --Index) DebrisBag.Swap(Index, FMath::RandRange(0, Index));
	}
	UStaticMeshComponent* Piece = nullptr;
	while (!Piece && !DebrisBag.IsEmpty()) Piece = DebrisBag.Pop().Get();
	if (!Piece) return;

	// 월드 바운딩 박스 안의 빈 공간이 아니라 조각 메시의 실제 표면을 찾는다.
	const FBoxSphereBounds& Bounds = Piece->Bounds;
	FCollisionQueryParams Params(SCENE_QUERY_STAT(TerDroneDebrisFXSurface), true);
	FHitResult SurfaceHit;
	bool bFoundSurface = false;
	for (int32 Attempt = 0; Attempt < 3 && !bFoundSurface; ++Attempt)
	{
		const FVector Direction = (FVector::UpVector + FMath::VRand() * 0.75).GetSafeNormal();
		const FVector Probe = Direction * (Bounds.SphereRadius + 10.0);
		bFoundSurface = Piece->LineTraceComponent(SurfaceHit, Bounds.Origin + Probe, Bounds.Origin - Probe, Params);
	}
	if (!bFoundSurface) return;
	const FVector At = SurfaceHit.ImpactPoint;
	const FRotator Facing = SurfaceHit.ImpactNormal.Rotation();
	const FVector Scale(DebrisFXScale);
	if (!DebrisSparkFX.IsEmpty())
	{
		if (UNiagaraSystem* Spark = DebrisSparkFX[FMath::RandRange(0, DebrisSparkFX.Num() - 1)])
		{
			SpawnBurst(Spark, At, Facing, Scale, SparkBurstTime);
			StartDebrisSmoke(Piece, At);
		}
	}
}

void UTerDroneCarrierDeathComponent::InitializeDebrisLightning()
{
	if (!DebrisLightningMesh || !DebrisLightningMaterial || GetNetMode() == NM_DedicatedServer) return;
	for (UStaticMeshComponent* Piece : Chunks) if (IsValid(Piece) && Piece->IsVisible()) LightningPieces.Add(Piece);
	for (UStaticMeshComponent* Piece : Panels) if (IsValid(Piece) && Piece->IsVisible()) LightningPieces.Add(Piece);
	for (UStaticMeshComponent* Piece : InnerChunks) if (IsValid(Piece) && Piece->IsVisible()) LightningPieces.Add(Piece);
	for (UStaticMeshComponent* Piece : DeckPieces) if (IsValid(Piece) && Piece->IsVisible()) LightningPieces.Add(Piece);
	if (IsValid(PowerCore) && PowerCore->IsVisible()) LightningPieces.Add(PowerCore);
	if (LightningPieces.Num() < 2) return;
	for (int32 Index = LightningPieces.Num() - 1; Index > 0; --Index) LightningPieces.Swap(Index, FMath::RandRange(0, Index));
	// 짧은 빔 열 개를 재사용한다. 모든 조각을 돌아가며 선택하고, 매 발화마다 컴포넌트를 생성하지 않는다.
	DebrisArcs.SetNum(10);
	AppliedLightningWidth = FMath::Max(0.0f, DebrisLightningWidth);
	for (FTerDroneDebrisArc& Arc : DebrisArcs)
	{
		Arc.Mesh = NewObject<USplineMeshComponent>(GetOwner());
		Arc.Mesh->SetMobility(EComponentMobility::Movable);
		Arc.Mesh->SetStaticMesh(DebrisLightningMesh);
		Arc.Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Arc.Mesh->SetGenerateOverlapEvents(false);
		Arc.Mesh->SetCastShadow(false);
		Arc.Mesh->SetVisibility(false);
		Arc.Mesh->RegisterComponent();
		Arc.Mesh->SetWorldTransform(FTransform::Identity);
		Arc.Material = UMaterialInstanceDynamic::Create(DebrisLightningMaterial, this);
		Arc.Material->SetScalarParameterValue(TerDroneCarrierDeathPrivate::BeamWidthName, AppliedLightningWidth);
		Arc.Mesh->SetMaterial(0, Arc.Material);
		// 빌보드 셰이더가 실제 폭을 만든다. 메시 스케일로 중복 보정하지 않는다.
		Arc.Mesh->SetStartScale(FVector2D(1.0f), false);
		Arc.Mesh->SetEndScale(FVector2D(1.0f), false);
	}
	NextLightningTime = 0.0f;
}

void UTerDroneCarrierDeathComponent::SpawnDebrisLightning(UStaticMeshComponent* DetachedPiece)
{
	if (LightningPieces.IsEmpty() || DebrisLightningMaxDistance <= 0.0f || DebrisLightningWidth <= 0.0f) return;
	FTerDroneDebrisArc* FreeArc = DebrisArcs.FindByPredicate([](const FTerDroneDebrisArc& Arc) { return !Arc.Source.IsValid(); });
	if (!FreeArc) return;
	UStaticMeshComponent* Source = DetachedPiece;
	// 본체가 깨지는 중에는 떨어져 나온 조각에서만 시작한다. 아직 붙은 외피 내부에 전기가 묻히지 않게 한다.
	for (int32 Attempt = 0; !Source && Attempt < LightningPieces.Num(); ++Attempt)
	{
		UStaticMeshComponent* Piece = LightningPieces[NextLightningPiece].Get();
		NextLightningPiece = (NextLightningPiece + 1) % LightningPieces.Num();
		if (IsValid(Piece) && (Phase == ETerDroneCarrierDeathPhase::Exploded || IsReleased(Piece))) Source = Piece;
	}
	if (!IsValid(Source) || !Source->IsVisible()) return;
	UStaticMeshComponent* Target = nullptr;
	double ClosestSquared = FMath::Square(DebrisLightningMaxDistance);
	for (const auto& Candidate : LightningPieces)
	{
		UStaticMeshComponent* Piece = Candidate.Get();
		if (!IsValid(Piece) || Piece == Source || !Piece->IsVisible()) continue;
		const double DistanceSquared = FVector::DistSquared(Source->Bounds.Origin, Piece->Bounds.Origin);
		if (DistanceSquared < 100.0 || DistanceSquared >= ClosestSquared) continue;
		// 같은 조각 쌍에 빔이 겹쳐 생기지 않게 한다.
		if (DebrisArcs.ContainsByPredicate([Source, Piece](const FTerDroneDebrisArc& Arc)
		{
			return (Arc.Source == Source && Arc.Target == Piece) || (Arc.Source == Piece && Arc.Target == Source);
		})) continue;
		Target = Piece;
		ClosestSquared = DistanceSquared;
	}
	if (!Target) return;
	const FVector Direction = (Target->Bounds.Origin - Source->Bounds.Origin).GetSafeNormal();
	FCollisionQueryParams Params(SCENE_QUERY_STAT(TerDroneDebrisLightningSurface), true);
	FHitResult SourceHit, TargetHit;
	const FVector SourceProbe = Direction * (Source->Bounds.SphereRadius + 10.0);
	const FVector TargetProbe = Direction * (Target->Bounds.SphereRadius + 10.0);
	if (!Source->LineTraceComponent(SourceHit, Source->Bounds.Origin + SourceProbe, Source->Bounds.Origin - SourceProbe, Params)
		|| !Target->LineTraceComponent(TargetHit, Target->Bounds.Origin - TargetProbe, Target->Bounds.Origin + TargetProbe, Params)) return;
	FreeArc->Source = Source;
	FreeArc->Target = Target;
	FreeArc->SourceLocal = Source->GetComponentTransform().InverseTransformPosition(SourceHit.ImpactPoint);
	FreeArc->TargetLocal = Target->GetComponentTransform().InverseTransformPosition(TargetHit.ImpactPoint);
	FreeArc->EndTime = Elapsed + FMath::FRandRange(0.3f, 0.6f);
}

void UTerDroneCarrierDeathComponent::UpdateDebrisLightning()
{
	const float Width = FMath::Max(0.0f, DebrisLightningWidth);
	if (AppliedLightningWidth != Width)
	{
		for (FTerDroneDebrisArc& Arc : DebrisArcs)
		{
			Arc.Material->SetScalarParameterValue(TerDroneCarrierDeathPrivate::BeamWidthName, Width);
		}
		AppliedLightningWidth = Width;
	}
	for (FTerDroneDebrisArc& Arc : DebrisArcs)
	{
		UStaticMeshComponent* Source = Arc.Source.Get();
		UStaticMeshComponent* Target = Arc.Target.Get();
		if (Width <= 0.0f || !Source || !Target || Elapsed >= Arc.EndTime || !Source->IsVisible() || !Target->IsVisible()
			|| FVector::DistSquared(Source->Bounds.Origin, Target->Bounds.Origin) > FMath::Square(DebrisLightningMaxDistance))
		{
			if (Arc.Mesh->IsVisible()) Arc.Mesh->SetVisibility(false);
			Arc.Source.Reset();
			Arc.Target.Reset();
			continue;
		}
		const FVector Start = Source->GetComponentTransform().TransformPosition(Arc.SourceLocal);
		const FVector End = Target->GetComponentTransform().TransformPosition(Arc.TargetLocal);
		const FVector Tangent = End - Start;
		// LightningFast의 DrawBeam과 같은 메시/UV 구성. 셰이더가 전기 가지와 깜빡임을 그린다.
		if (!Arc.Mesh->GetStartPosition().Equals(Start, 0.1f) || !Arc.Mesh->GetEndPosition().Equals(End, 0.1f))
		{
			Arc.Mesh->SetStartAndEnd(Start, Tangent, End, Tangent);
			Arc.Material->SetVectorParameterValue(TerDroneCarrierDeathPrivate::BeamUVName, FLinearColor(Tangent.Size() * 0.001f, 0.0f, -0.3f, 0.2f));
		}
		if (!Arc.Mesh->IsVisible()) Arc.Mesh->SetVisibility(true);
	}
}

void UTerDroneCarrierDeathComponent::ClearDebrisLightning()
{
	for (FTerDroneDebrisArc& Arc : DebrisArcs) if (Arc.Mesh) Arc.Mesh->DestroyComponent();
	DebrisArcs.Reset();
	LightningPieces.Reset();
	NextLightningPiece = 0;
	AppliedLightningWidth = -1.0f;
}

void UTerDroneCarrierDeathComponent::StartDebrisSmoke(UStaticMeshComponent* Piece, const FVector& Location)
{
	if (!DebrisSmokeEffects || !DebrisSmokeEffects->SmokeEffect.System || DebrisSmoke.Contains(Piece)) return;
	const FTerArmorVFXEffect& Effect = DebrisSmokeEffects->SmokeEffect;
	UNiagaraComponent* Smoke = UNiagaraFunctionLibrary::SpawnSystemAttached(Effect.System, Piece, NAME_None,
		Location, FRotator::ZeroRotator, EAttachLocation::KeepWorldPosition, false, false, ENCPoolMethod::ManualRelease);
	if (!Smoke) return;
	Smoke->SetWorldScale3D(FVector(DebrisFXScale * 2.0f));
	for (const auto& Parameter : Effect.FloatParameters)
	{
		Smoke->SetVariableFloat(Parameter.Key, Parameter.Value);
	}
	for (const auto& Parameter : Effect.ColorParameters)
	{
		Smoke->SetVariableLinearColor(Parameter.Key, Parameter.Value);
	}
	Smoke->Activate(true);
	DebrisSmoke.Add(Piece, Smoke);
}

void UTerDroneCarrierDeathComponent::Explode(const FVector& GroundPoint)
{
	using namespace TerDroneCarrierDeathPrivate;
	Phase = ETerDroneCarrierDeathPhase::Exploded;
	Elapsed = 0.0f;
	// 공중에서 쓰던 빔 풀은 그대로 사용하되, 초기화된 사망 단계 시간에 맞춰 수명을 다시 시작한다.
	for (FTerDroneDebrisArc& Arc : DebrisArcs) Arc.EndTime = 0.0f;
	NextLightningTime = 0.0f;
	// 폭발 직후 잠깐은 큰 불꽃만 보이게, 조각 불꽃은 조금 뒤부터 튄다.
	NextHoleFXTime = FinalExplosionEmitTime;
	AActor* Owner = GetOwner();
	UWorld* World = GetWorld();
	ExplosionTime = World->GetTimeSeconds();
	const FVector Center = GetCenter();
	if (UAudioComponent* Voice = MalfunctionVoice.Get()) Voice->FadeOut(0.05f, 0.0f);
	MalfunctionVoice.Reset();
	UGameplayStatics::PlaySoundAtLocation(this, FinalExplosionSound, Center);

	for (UNiagaraSystem* FX : FinalExplosionFX)
	{
		if (FX) SpawnBurst(FX, Center, FRotator::ZeroRotator, FVector(FinalExplosionScale), FinalExplosionEmitTime);
	}

	// 껍데기 조각과 남은 장갑이 LED 줄을 따라 갈라져 바깥으로 흩어진다.
	auto Blast = [&](UStaticMeshComponent* Piece)
	{
		if (!Piece || IsReleased(Piece)) return;
		const FVector Out = (Piece->Bounds.Origin - Center).GetSafeNormal();
		const FVector Linear = Out * ChunkEjectSpeed * FMath::FRandRange(0.8f, 1.2f) + FVector(0.0, 0.0, ChunkUpSpeed * FMath::FRandRange(0.6f, 1.2f));
		LaunchDebris(Piece, Linear, FMath::VRand() * ChunkSpin);
	};
	for (UStaticMeshComponent* Piece : Chunks) Blast(Piece);
	for (UStaticMeshComponent* Piece : Panels) Blast(Piece);
	for (UStaticMeshComponent* Piece : InnerChunks) Blast(Piece);
	if (Core) Core->SetVisibility(false);
	// 바닥·천장도 부서져 껍데기와 함께 흩어진다.
	for (UStaticMeshComponent* Piece : DeckPieces) Blast(Piece);
	// 동력 코어는 튀어 오르며 옆으로 넘어가듯 돌고(roll), 바닥에 한 번 튄 뒤 잔해 사이에 박힌다.
	if (PowerCore)
	{
		const FVector Drift = FVector(FMath::FRandRange(-1.0f, 1.0f), FMath::FRandRange(-1.0f, 1.0f), 0.0f).GetSafeNormal();
		const FVector RollAxis = FVector::CrossProduct(FVector::UpVector, Drift).GetSafeNormal();
		const float Roll = PowerCoreRollSpeed * FMath::FRandRange(0.8f, 1.2f);
		LaunchDebris(PowerCore, Drift * PowerCorePopSpeed * 0.35f + FVector(0.0, 0.0, PowerCorePopSpeed), RollAxis * Roll, 1);
	}

	SetHullPower(0.0f);
	if (InteriorMID)
	{
		// 내부는 다 켜진 채로 두고, 모니터 일부만 깜빡인다.
		InteriorMID->SetScalarParameterValue(PowerName, 1.0f);
		InteriorMID->SetScalarParameterValue(FlickerName, 1.0f);
	}

	// 조각 외의 본체 부속(추진기·라벨·해치·연기·조명)은 폭발과 함께 사라진다.
	TInlineComponentArray<USceneComponent*> Components(Owner);
	for (USceneComponent* Component : Components)
	{
		if (IsDeathPiece(Cast<UPrimitiveComponent>(Component))) continue;
		if (DebrisArcs.ContainsByPredicate([Component](const FTerDroneDebrisArc& Arc) { return Arc.Mesh == Component; })) continue;
		if (UNiagaraComponent* Niagara = Cast<UNiagaraComponent>(Component)) Niagara->Deactivate();
		if (ULightComponent* Light = Cast<ULightComponent>(Component)) Light->SetVisibility(false);
		if (UPrimitiveComponent* Primitive = Cast<UPrimitiveComponent>(Component))
		{
			Primitive->SetHiddenInGame(true);
			Primitive->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		}
		if (const UChildActorComponent* ChildComponent = Cast<UChildActorComponent>(Component))
		{
			if (AActor* Child = ChildComponent->GetChildActor())
			{
				Child->SetActorHiddenInGame(true);
				Child->SetActorEnableCollision(false);
			}
		}
	}

	// 안에 있던 드론 시체들이 조각난 채 튀어나온다.
	if (CorpseDroneClass)
	{
		FActorSpawnParameters Params;
		Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		for (int32 Index = 0; Index < CorpseCount; ++Index)
		{
			const FVector Out = (FMath::VRand() * FVector(1.0, 1.0, 0.4) + FVector(0.0, 0.0, 0.3)).GetSafeNormal();
			const FVector At = Center + Out * BodyRadius * 0.35;
			ATerStrafeDrone* Corpse = World->SpawnActor<ATerStrafeDrone>(CorpseDroneClass, At, FRotator(FMath::FRandRange(-60.0f, 60.0f), FMath::FRandRange(0.0f, 360.0f), FMath::FRandRange(-90.0f, 90.0f)), Params);
			if (!Corpse) continue;
			Corpse->BlowApart(Out * CorpseEjectSpeed + FVector(0.0, 0.0, ChunkUpSpeed), DebrisLifetime);
			Corpse->SetLifeSpan(DebrisLifetime + FMath::Max(1.0f, Corpse->GetCorpseDissolveEndDelay()));
		}
	}

	if (ATerDroneCarrierSphere* Carrier = Cast<ATerDroneCarrierSphere>(Owner))
	{
		Carrier->SetDeathDropFallbackLocation(GroundPoint);
	}

	const TWeakObjectPtr<UStaticMeshComponent> RequestedAnchor = FindDropAnchor();
	ATerItemPickupActor* Pickup = ReleaseDeathDrop(Owner, RequestedAnchor.Get(), DropAttachSocket);
	if (!HasBegunPlay() || !IsValid(Owner) || Owner->IsActorBeingDestroyed())
	{
		return;
	}

	if (IsValid(Pickup) && !Pickup->IsActorBeingDestroyed() && Pickup->IsPickupAvailable()
		&& RequestedAnchor.IsValid() && Pickup->GetRootComponent()
		&& Pickup->GetRootComponent()->GetAttachParent() == RequestedAnchor.Get())
	{
		DropAnchor = RequestedAnchor;
		HeldDrop = Pickup;
		DropCollectedHandle = Pickup->OnPickupCollected.AddUObject(this, &ThisClass::HandleDropCollected);
		Pickup->OnDestroyed.AddUniqueDynamic(this, &ThisClass::HandleDropDestroyed);
		if (MaxDropHoldTime > 0.0f)
		{
			World->GetTimerManager().SetTimer(DropHoldTimer, this, &ThisClass::EndDropHold, MaxDropHoldTime, false);
		}
	}

	ScheduleCorpseCleanup();
}

UStaticMeshComponent* UTerDroneCarrierDeathComponent::FindDropAnchor() const
{
	using namespace TerDroneCarrierDeathPrivate;
	const TArray<TObjectPtr<UStaticMeshComponent>>* Pieces = nullptr;
	TConstArrayView<TObjectPtr<UStaticMesh>> MeshSlots;
	int32 GeneratedIndex = 0;
	switch (DropPiece)
	{
	case ETerDroneCarrierDropPiece::PowerCore:
		return PowerCore.Get();
	case ETerDroneCarrierDropPiece::ShellChunk:
		Pieces = &Chunks;
		MeshSlots = ShellChunkMeshes;
		break;
	case ETerDroneCarrierDropPiece::ArmorPanel:
		Pieces = &Panels;
		MeshSlots = ArmorPanelMeshes;
		break;
	case ETerDroneCarrierDropPiece::InnerShell:
		Pieces = &InnerChunks;
		MeshSlots = InnerShellMeshes;
		break;
	case ETerDroneCarrierDropPiece::FloorPiece:
		Pieces = &DeckPieces;
		MeshSlots = FloorPieceMeshes;
		break;
	case ETerDroneCarrierDropPiece::CeilingPiece:
		Pieces = &DeckPieces;
		MeshSlots = CeilingPieceMeshes;
		GeneratedIndex = CountPresentMeshes(FloorPieceMeshes);
		break;
	default:
		return nullptr;
	}

	if (!MeshSlots.IsValidIndex(DropPieceIndex) || !MeshSlots[DropPieceIndex])
	{
		return nullptr;
	}

	// The generated arrays omit null slots and the deck stores its floor before its ceiling.
	GeneratedIndex += CountPresentMeshes(MeshSlots.Left(DropPieceIndex));
	if (Pieces->IsValidIndex(GeneratedIndex))
	{
		return (*Pieces)[GeneratedIndex].Get();
	}

	return nullptr;
}

void UTerDroneCarrierDeathComponent::ClearDropHold()
{
	GetWorld()->GetTimerManager().ClearTimer(DropHoldTimer);
	if (ATerItemPickupActor* Pickup = HeldDrop.Get(true))
	{
		Pickup->OnPickupCollected.Remove(DropCollectedHandle);
		Pickup->OnDestroyed.RemoveDynamic(this, &ThisClass::HandleDropDestroyed);
	}

	DropCollectedHandle.Reset();
	HeldDrop.Reset();
}

void UTerDroneCarrierDeathComponent::EndDropHold()
{
	ClearDropHold();
	if (DebrisLifetime <= 0.0f)
	{
		return;
	}

	const float Duration = FMath::Min(CorpseDissolveDuration, DebrisLifetime);
	UStaticMeshComponent* Anchor = DropAnchor.Get();
	if (!bCorpseCleanupStarted || !Anchor || !CorpseDissolveMaterial || Duration <= 0.0f)
	{
		DropAnchor.Reset();
		if (!GetWorld()->GetTimerManager().TimerExists(CorpseCleanupTimer))
		{
			GetOwner()->Destroy();
		}
		return;
	}

	DropDissolveStartTime = GetWorld()->GetTimeSeconds();
	DropDissolve.Replacements = CorpseDissolve.Replacements;
	UMeshComponent* AnchorMeshes[] = {Anchor};
	DropDissolve.Begin(this, CorpseDissolveMaterial, AnchorMeshes, Duration);
	GetOwner()->SetLifeSpan(CorpseDissolveLeadIn + Duration + FTerDroneCorpseDissolve::GetEndDelay(Duration));
	SetComponentTickEnabled(true);
}

void UTerDroneCarrierDeathComponent::HandleDropDestroyed(AActor* Actor)
{
	if (HeldDrop.Get(true) == Actor)
	{
		EndDropHold();
	}
}

void UTerDroneCarrierDeathComponent::HandleDropCollected(ATerItemPickupActor* Pickup)
{
	if (HeldDrop.Get() == Pickup)
	{
		EndDropHold();
	}
}

void UTerDroneCarrierDeathComponent::ScheduleCorpseCleanup()
{
	if (DebrisLifetime <= 0.0f)
	{
		return;
	}

	UWorld* World = GetWorld();
	const double Now = World->GetTimeSeconds();
	const float Duration = FMath::Min(CorpseDissolveDuration, DebrisLifetime);
	double RemovalTime = ExplosionTime + DebrisLifetime;
	if (CorpseDissolveMaterial && Duration > 0.0f)
	{
		CorpseDissolveLeadIn = FMath::Min(FTerDroneCorpseDissolve::StartTimeJitter, DebrisLifetime - Duration);
		const double PlannedStartTime = RemovalTime - Duration - CorpseDissolveLeadIn;
		const double StartTime = FMath::Max(Now, PlannedStartTime);
		RemovalTime = StartTime + CorpseDissolveLeadIn + Duration + FTerDroneCorpseDissolve::GetEndDelay(Duration);
		const float Delay = static_cast<float>(StartTime - Now);
		if (Delay > 0.0f)
		{
			World->GetTimerManager().SetTimer(CorpseDissolveTimer, this, &ThisClass::BeginCorpseDissolve, Delay, false);
		}
		else
		{
			BeginCorpseDissolve();
		}
	}

	const float Remaining = static_cast<float>(RemovalTime - Now);
	if (DropAnchor.IsValid())
	{
		World->GetTimerManager().SetTimer(CorpseCleanupTimer, this, &ThisClass::FinishCorpseCleanup, Remaining, false);
	}
	else
	{
		GetOwner()->SetLifeSpan(Remaining);
	}
}

void UTerDroneCarrierDeathComponent::FinishCorpseCleanup()
{
	UStaticMeshComponent* Anchor = DropAnchor.Get();
	if (!Anchor)
	{
		GetOwner()->Destroy();
		return;
	}

	bCorpseCleanupStarted = true;
	ClearDebrisLightning();
	ClearDebrisSmoke();

	const auto RemovePiece = [Anchor](TObjectPtr<UStaticMeshComponent>& Piece)
	{
		if (Piece && Piece != Anchor)
		{
			Piece->DestroyComponent();
			Piece = nullptr;
		}
	};
	for (auto* Pieces : {&Chunks, &Panels, &InnerChunks, &DeckPieces})
	{
		for (TObjectPtr<UStaticMeshComponent>& Piece : *Pieces)
		{
			RemovePiece(Piece);
		}
	}
	RemovePiece(PowerCore);
	CorpseDissolve.Reset();
}

void UTerDroneCarrierDeathComponent::BeginCorpseDissolve()
{
	bCorpseCleanupStarted = true;
	CorpseDissolveStartTime = GetWorld()->GetTimeSeconds();
	ClearDebrisLightning();

	const UStaticMeshComponent* Anchor = DropAnchor.Get();
	TArray<UMeshComponent*, TInlineAllocator<160>> Meshes;
	for (const auto* Pieces : {&Chunks, &Panels, &InnerChunks, &DeckPieces})
	{
		for (UStaticMeshComponent* Piece : *Pieces)
		{
			if (Piece && Piece != Anchor)
			{
				Meshes.Add(Piece);
			}
		}
	}
	if (PowerCore && PowerCore != Anchor)
	{
		Meshes.Add(PowerCore);
	}

	CorpseDissolve.Begin(this, CorpseDissolveMaterial, Meshes, FMath::Min(CorpseDissolveDuration, DebrisLifetime));
	for (const auto& Entry : DebrisSmoke)
	{
		if (UNiagaraComponent* Smoke = Entry.Value.Get())
		{
			Smoke->Deactivate();
		}
	}
	SetComponentTickEnabled(true);
}

void UTerDroneCarrierDeathComponent::TickComponent(const float DeltaTime, const ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	using namespace TerDroneCarrierDeathPrivate;
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	Elapsed += DeltaTime;
	StopFinishedBursts();
	UpdateFallingDebris();
	if (Phase == ETerDroneCarrierDeathPhase::None)
	{
		if (Bursts.IsEmpty() && FallingDebris.IsEmpty()) SetComponentTickEnabled(false);
		return;
	}
	USceneComponent* PivotComponent = Pivot.Get();
	// 장갑이 떨어지는 순간부터 낙하·바닥 폭발 이후까지 계속 연결한다.
	if (!DebrisArcs.IsEmpty())
	{
		UpdateDebrisLightning();
		if (Elapsed >= NextLightningTime)
		{
			SpawnDebrisLightning();
			NextLightningTime = Elapsed + FMath::FRandRange(0.04f, 0.08f);
		}
	}

	if (Phase == ETerDroneCarrierDeathPhase::Exploded)
	{
		if (bCorpseCleanupStarted)
		{
			const float Duration = FMath::Max(FMath::Min(CorpseDissolveDuration, DebrisLifetime), UE_SMALL_NUMBER);
			const double Time = GetWorld()->GetTimeSeconds() - CorpseDissolveLeadIn;
			if (CorpseDissolve.IsActive())
			{
				CorpseDissolve.Update(static_cast<float>((Time - CorpseDissolveStartTime) / Duration));
			}
			if (DropDissolve.IsActive())
			{
				DropDissolve.Update(static_cast<float>((Time - DropDissolveStartTime) / Duration));
			}
			if (!CorpseDissolve.IsActive() && !DropDissolve.IsActive() && Bursts.IsEmpty() && FallingDebris.IsEmpty())
			{
				SetComponentTickEnabled(false);
			}
			return;
		}
		// 폭발 불꽃은 잠깐만 뿜고, 이후엔 흩어진 조각에서 가끔 작은 불꽃이 튄다.
		if (Elapsed >= NextHoleFXTime)
		{
			SpawnDebrisFX();
			NextHoleFXTime = Elapsed + FMath::FRandRange(DebrisFXIntervalMin, DebrisFXIntervalMax);
		}

		// 절단면의 붉은 빛이 서서히 식는다.
		const float Alpha = CutFaceCoolTime > 0.0f ? FMath::Clamp(Elapsed / CutFaceCoolTime, 0.0f, 1.0f) : 1.0f;
		if (CutMID) CutMID->SetScalarParameterValue(HeatName, FMath::Lerp(1.0f, CutFaceMinHeat, Alpha));
		if (Alpha >= 1.0f && Bursts.IsEmpty() && DebrisArcs.IsEmpty() && FallingDebris.IsEmpty()) SetComponentTickEnabled(false);
		return;
	}
	if (!PivotComponent) return;

	// 공중에서 점점 거세게 떤다. 표면 LED와 내부 회로가 불규칙하게 깜빡인다.
	const float ShakeAlpha = ShakeDuration > 0.0f ? FMath::Clamp(Elapsed / ShakeDuration, 0.0f, 1.0f) : 1.0f;
	const float Amplitude = ShakeAmplitude * (1.0f + ShakeAlpha);
	const FRotator Jitter(FMath::FRandRange(-1.0f, 1.0f) * ShakeAngle, FMath::FRandRange(-1.0f, 1.0f) * ShakeAngle, FMath::FRandRange(-1.0f, 1.0f) * ShakeAngle);
	PivotComponent->SetRelativeLocationAndRotation(PivotBase.GetLocation() + FMath::VRand() * Amplitude * FMath::FRand(),
		PivotBase.Rotator() + Jitter * (0.5f + ShakeAlpha));
	if (Elapsed >= NextFlickerTime)
	{
		NextFlickerTime = Elapsed + FMath::FRandRange(0.04f, 0.12f);
		SetHullPower(FMath::FRand() < 0.35f ? FMath::FRandRange(0.0f, 0.2f) : FMath::FRandRange(0.6f, 1.0f));
		if (InteriorMID) InteriorMID->SetScalarParameterValue(FlickerName, ShakeAlpha);
	}

	for (int32 Index = 0; Index < Panels.Num(); ++Index)
	{
		if (!PanelPopped[Index] && Elapsed >= PanelPopTimes[Index]) PopPanel(Index);
	}
	if (Elapsed >= NextHoleFXTime && !HoleLocal.IsEmpty())
	{
		SpawnHoleFX();
		NextHoleFXTime = Elapsed + FMath::FRandRange(HoleFXIntervalMin, HoleFXIntervalMax);
	}

	if (Phase == ETerDroneCarrierDeathPhase::Shaking)
	{
		if (Elapsed >= ShakeDuration)
		{
			Phase = ETerDroneCarrierDeathPhase::Falling;
			FallSpeed = 0.0f;
		}
		return;
	}

	// 낙하: 구 아래가 지면에 닿으면 폭발한다. 캐릭터·드론은 무시한다.
	FallSpeed += FallGravity * DeltaTime;
	const float Step = FallSpeed * DeltaTime;
	const FVector Center = GetCenter();
	FCollisionQueryParams Params(SCENE_QUERY_STAT(TerDroneCarrierFall), false, GetOwner());
	for (TActorIterator<APawn> It(GetWorld()); It; ++It)
	{
		if (*It != GetOwner()) Params.AddIgnoredActor(*It);
	}
	FHitResult Ground;
	const bool bHit = GetWorld()->LineTraceSingleByChannel(Ground, Center, Center - FVector(0.0, 0.0, BodyRadius + Step + 5.0), ECC_Visibility, Params);
	if (bHit || Elapsed > ShakeDuration + 4.0f)
	{
		if (bHit) GetOwner()->AddActorWorldOffset(FVector(0.0, 0.0, Ground.ImpactPoint.Z + BodyRadius - Center.Z));
		Explode(bHit ? Ground.ImpactPoint : Center - FVector(0.0, 0.0, BodyRadius));
		return;
	}
	GetOwner()->AddActorWorldOffset(FVector(0.0, 0.0, -Step));
}
