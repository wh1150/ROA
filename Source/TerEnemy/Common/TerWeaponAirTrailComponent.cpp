#include "Common/TerWeaponAirTrailComponent.h"
#include "Animation/AnimNotifies/AnimNotifyState.h"
#include "Components/MeshComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "NiagaraComponent.h"
#include "NiagaraFunctionLibrary.h"
#include "NiagaraSystem.h"

UTerWeaponAirTrailComponent::UTerWeaponAirTrailComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
}

UMeshComponent* UTerWeaponAirTrailComponent::ResolveSourceMesh(USkeletalMeshComponent* AnimationMesh) const
{
#if WITH_EDITOR
	UWorld* World = GetWorld();

	if (World && World->WorldType == EWorldType::EditorPreview)
	{
		if (!IsValid(AnimationMesh)) return nullptr;

		// 두 소켓이 캐릭터 메시 자체에 있는 경우
		if (AnimationMesh->DoesSocketExist(BaseSocketName) && AnimationMesh->DoesSocketExist(TipSocketName))
		{
			return AnimationMesh;
		}

		// 캐릭터에 부착된 미리보기 무기를 검색
		TArray<USceneComponent*> Children;
		AnimationMesh->GetChildrenComponents(true, Children);

		UMeshComponent* MatchedMesh = nullptr;

		for (USceneComponent* Child : Children)
		{
			UMeshComponent* Mesh = Cast<UMeshComponent>(Child);

			if (!IsValid(Mesh) || !Mesh->DoesSocketExist(BaseSocketName) || !Mesh->DoesSocketExist(TipSocketName))
			{
				continue;
			}

			// 같은 소켓 쌍을 가진 메시가 여러 개면 임의로 선택 안함
			if (MatchedMesh) return nullptr;

			MatchedMesh = Mesh;
		}

		return MatchedMesh;
	}
#endif

	// 게임에서 사용하는 기존 메시 선택 방식
	if (SourceMeshComponentName.IsNone()) return AnimationMesh;

	AActor* Owner = GetOwner();
	if (!Owner) return nullptr;

	TInlineComponentArray<UMeshComponent*> Meshes;
	Owner->GetComponents(Meshes);

	for (UMeshComponent* Mesh : Meshes)
	{
		if (IsValid(Mesh) && Mesh->GetFName() == SourceMeshComponentName)
		{
			return Mesh;
		}
	}

	return nullptr;
}

bool UTerWeaponAirTrailComponent::ReadBladePositions(UMeshComponent* Mesh, FVector& OutBase, FVector& OutTip) const
{
	if (!IsValid(Mesh) || !Mesh->DoesSocketExist(BaseSocketName) || !Mesh->DoesSocketExist(TipSocketName))
	{
		return false;
	}

	OutBase = Mesh->GetSocketLocation(BaseSocketName);
	OutTip = Mesh->GetSocketLocation(TipSocketName);

	return !OutBase.ContainsNaN() && !OutTip.ContainsNaN() && !OutBase.Equals(OutTip, KINDA_SMALL_NUMBER);
}

void UTerWeaponAirTrailComponent::BeginTrail(USkeletalMeshComponent* AnimationMesh, UAnimNotifyState* NotifySource, UNiagaraSystem* NiagaraSystem)
{
	StopTrail();

	UWorld* World = GetWorld();
	bool bAllowedWorld = World && World->IsGameWorld();

#if WITH_EDITOR
	bAllowedWorld = bAllowedWorld || (World && World->WorldType == EWorldType::EditorPreview);
#endif

	if (!bAllowedWorld) return;

	if (World->GetNetMode() == NM_DedicatedServer || !IsValid(NiagaraSystem) || !IsValid(AnimationMesh)
		|| !IsValid(NotifySource)) return;

	UMeshComponent* Mesh = ResolveSourceMesh(AnimationMesh);
	FVector BasePosition;
	FVector TipPosition;

	if (!ReadBladePositions(Mesh, BasePosition, TipPosition)) return;

	ActiveTrail = UNiagaraFunctionLibrary::SpawnSystemAttached(NiagaraSystem, Mesh, NAME_None, FVector::ZeroVector, FRotator::ZeroRotator, EAttachLocation::KeepRelativeOffset, true, false, ENCPoolMethod::None, false);

	if (!IsValid(ActiveTrail)) return;

	ActiveMesh = Mesh;
	ActiveNotify = NotifySource;

	ActiveTrail->SetVariablePosition(BladeBaseParameter, BasePosition);
	ActiveTrail->SetVariablePosition(BladeTipParameter, TipPosition);
	ActiveTrail->SetVariableFloat(WidthScaleParameter, WidthScale);
	ActiveTrail->SetVariableFloat(TrailProgressParameter, 0.0f);
	ActiveTrail->Activate(true);
	ActiveTrail->Activate(true);
}

void UTerWeaponAirTrailComponent::UpdateTrail(UAnimNotifyState* NotifySource, float TrailProgress)
{
	if (ActiveNotify.Get() != NotifySource) return;
	if (!IsValid(ActiveTrail))
	{
		StopTrail();
		return;
	}

	FVector BasePosition;
	FVector TipPosition;

	if (!ReadBladePositions(ActiveMesh.Get(), BasePosition, TipPosition))
	{
		StopTrail();
		return;
	}

	ActiveTrail->SetVariablePosition(BladeBaseParameter, BasePosition);
	ActiveTrail->SetVariablePosition(BladeTipParameter, TipPosition);
	ActiveTrail->SetVariableFloat(TrailProgressParameter, FMath::Clamp(TrailProgress, 0.0f, 1.0f));
}

void UTerWeaponAirTrailComponent::EndTrail(UAnimNotifyState* NotifySource)
{
	// 이전 Notify의 End가 새 트레일을 종료하지 않도록 구분
	if (ActiveNotify.Get() == NotifySource) StopTrail();
}

void UTerWeaponAirTrailComponent::StopTrail()
{
	// 기존 입자는 남은 수명 동안 유지
	if (IsValid(ActiveTrail)) ActiveTrail->Deactivate();
	ActiveTrail = nullptr;
	ActiveMesh.Reset();
	ActiveNotify.Reset();
}

void UTerWeaponAirTrailComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	StopTrail();
	Super::EndPlay(EndPlayReason);
}

void UTerWeaponAirTrailComponent::OnUnregister()
{
#if WITH_EDITOR
	UWorld* World = GetWorld();
	if (World && World->WorldType == EWorldType::EditorPreview && IsValid(ActiveTrail))
	{
		ActiveTrail->DestroyComponent();
		ActiveTrail = nullptr;
	}
#endif

	StopTrail();
	Super::OnUnregister();
}
