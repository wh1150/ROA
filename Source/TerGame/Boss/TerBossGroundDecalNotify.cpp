#include "Boss/TerBossGroundDecalNotify.h"

#include "Components/DecalComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/World.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInterface.h"

void UBossAnimNotify_GroundDecal::Notify(USkeletalMeshComponent* MeshComp, UAnimSequenceBase* Animation,
	const FAnimNotifyEventReference& EventReference)
{
	Super::Notify(MeshComp, Animation, EventReference);
	UWorld* World = MeshComp ? MeshComp->GetWorld() : nullptr;
	// 애니 편집기 미리보기와 데디케이티드 서버에서는 찍지 않는다.
	if (!World || !World->IsGameWorld() || World->GetNetMode() == NM_DedicatedServer || Materials.IsEmpty()) { return; }

	FCollisionObjectQueryParams Objects;
	// 바닥은 맵마다 WorldStatic(랜드스케이프 등)일 수도 WorldDynamic(L_OJMTest1 Floor_0, BlockAllDynamic)일 수도 있다.
	Objects.AddObjectTypesToQuery(ECC_WorldStatic);
	Objects.AddObjectTypesToQuery(ECC_WorldDynamic);
	FCollisionQueryParams Params(SCENE_QUERY_STAT(BossGroundDecal), false, MeshComp->GetOwner());
	for (const FName Socket : Sockets)
	{
		const FVector Foot = MeshComp->GetSocketLocation(Socket);
		FHitResult Hit;
		if (!World->LineTraceSingleByObjectType(Hit, Foot + FVector::UpVector * TraceUp, Foot - FVector::UpVector * TraceDown, Objects, Params))
		{
			continue;
		}
		UMaterialInterface* Material = Materials[FMath::RandRange(0, Materials.Num() - 1)];
		if (!Material) { continue; }
		const float Radius = 0.5f * FMath::FRandRange(SizeRange.X, SizeRange.Y);
		// 데칼은 X축으로 투영한다: 바닥 법선 반대(아래)를 보게 하고 그 축을 중심으로 무작위로 돌린다.
		FRotator Rotation = (-Hit.ImpactNormal).Rotation();
		Rotation.Roll = FMath::FRandRange(-180.0f, 180.0f);
		if (UDecalComponent* Decal = UGameplayStatics::SpawnDecalAtLocation(World, Material, FVector(Depth, Radius, Radius),
			Hit.ImpactPoint, Rotation, LifeSpan))
		{
			Decal->SetFadeScreenSize(0.0f);
			if (FadeOutTime > 0.0f && LifeSpan > 0.0f)
			{
				Decal->SetFadeOut(FMath::Max(0.0f, LifeSpan - FadeOutTime), FadeOutTime, false);
			}
		}
	}
}
