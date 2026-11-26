#include "VFX/TerPunchExplosionChain.h"

#include "AbilitySystemBlueprintLibrary.h"
#include "Boss/Ability/TerBossInchPunchAbility.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/World.h"
#include "NiagaraComponent.h"
#include "NiagaraFunctionLibrary.h"
#include "TimerManager.h"
#include "Sound/TerSoundSubsystem.h"

ATerPunchExplosionChain::ATerPunchExplosionChain()
{
	PrimaryActorTick.bCanEverTick = false;
	SetActorEnableCollision(false);
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
}

void ATerPunchExplosionChain::ScheduleSound(FGameplayTag SoundTag, USceneComponent* Component, FName SocketName, float Delay)
{
	if (!SoundTag.IsValid() || !Component) { return; }
	const TWeakObjectPtr<USceneComponent> WeakComponent(Component);
	const auto Play = [WeakComponent, SoundTag, SocketName]()
	{
		if (USceneComponent* Mesh = WeakComponent.Get())
		{
			if (UTerSoundSubsystem* Sound = UTerSoundSubsystem::Get(Mesh))
			{
				Sound->SpawnAttached(SoundTag, Mesh, SocketName);
			}
		}
	};
	if (Delay > UE_KINDA_SMALL_NUMBER)
	{
		GetWorldTimerManager().SetTimer(SoundTimer, FTimerDelegate::CreateWeakLambda(this, [this, Play]()
		{
			Play();
			if (NextIndex >= Count && ActiveEffects == 0) { Destroy(); }
		}), Delay, false);
	}
	else { Play(); }
}

void ATerPunchExplosionChain::Start(const FVector& FullBoxSize)
{
	if (!ExplosionSystem || FullBoxSize.GetMin() <= 0.0 || FullBoxSize.ContainsNaN())
	{
		Destroy();
		return;
	}
	BoxSize = FullBoxSize;
	Count = FMath::Clamp(ExplosionCount, 1, 32);
	Plan.Reset();
	NextIndex = 0;
	const float Duration = FMath::Max(0.0f, SpreadDuration);
	for (int32 Index = 0; Index < Count; ++Index)
	{
		// Smaller, varied bursts leave room for scatter even when width and height are equal.
		const float Diameter = BoxSize.GetMin() * FMath::FRandRange(0.6f, 0.8f);
		const FVector Margin = (BoxSize - FVector(Diameter)) * 0.5;
		const float Alpha = Count > 1 ? float(Index) / float(Count - 1) : 0.0f;
		const double SideSpread = FMath::Min(Margin.Y, BoxSize.Y * PositionSpreadFraction);
		const double VerticalSpread = FMath::Min(Margin.Z, BoxSize.Z * PositionSpreadFraction);
		// The first center is exactly at the socket, not a burst radius in front of it.
		const FVector Position = Index == 0 ? FVector(-BoxSize.X * 0.5, 0, 0)
			: FVector(FMath::Lerp(-BoxSize.X * 0.5, Margin.X, double(Alpha)),
				FMath::FRandRange(-SideSpread, SideSpread), FMath::FRandRange(-VerticalSpread, VerticalSpread));
		const float Time = Index == 0 ? 0.0f : FMath::Clamp(
			Duration * Alpha + FMath::FRandRange(-TimeJitter, TimeJitter), 0.0f, Duration);
		Plan.Add({Position, Diameter, Time});
	}
	// Keep the contact flash first, including when several later bursts share time zero.
	if (Count > 1)
	{
		MakeArrayView(Plan.GetData() + 1, Count - 1).StableSort(
			[](const FPlannedExplosion& A, const FPlannedExplosion& B) { return A.Time < B.Time; });
	}
	PlanStartTime = GetWorld()->GetTimeSeconds();
	SpawnNext();
}

void ATerPunchExplosionChain::SpawnNext()
{
	while (NextIndex < Count)
	{
		const FPlannedExplosion& Explosion = Plan[NextIndex];
		const float Delay = PlanStartTime + Explosion.Time - GetWorld()->GetTimeSeconds();
		if (Delay > UE_KINDA_SMALL_NUMBER)
		{
			GetWorldTimerManager().SetTimer(ExplosionTimer, this, &ThisClass::SpawnNext, Delay, false);
			return;
		}
		UNiagaraComponent* Effect = UNiagaraFunctionLibrary::SpawnSystemAtLocation(this, ExplosionSystem,
			GetActorTransform().TransformPosition(Explosion.Position), GetActorRotation(), FVector::OneVector,
			true, false, ENCPoolMethod::None, false);
		++NextIndex;
		if (Effect)
		{
			++ActiveEffects;
			static const FName SizeParameter(TEXT("User.ExplosionSize"));
			Effect->SetVariableFloat(SizeParameter, Explosion.Diameter / FMath::Max(1.0f, ReferenceBurstDiameter));
			Effect->OnSystemFinished.AddDynamic(this, &ThisClass::OnExplosionFinished);
			Effect->Activate(true);
		}
	}
	if (ActiveEffects == 0 && !GetWorldTimerManager().IsTimerActive(SoundTimer))
	{
		Destroy();
	}
}

void ATerPunchExplosionChain::OnExplosionFinished(UNiagaraComponent* Component)
{
	--ActiveEffects;
	if (NextIndex >= Count && ActiveEffects == 0 && !GetWorldTimerManager().IsTimerActive(SoundTimer)) { Destroy(); }
}

void ATerPunchExplosionChain::EndPlay(const EEndPlayReason::Type Reason)
{
	GetWorldTimerManager().ClearTimer(ExplosionTimer);
	GetWorldTimerManager().ClearTimer(SoundTimer);
	Super::EndPlay(Reason);
}

void UTerAnimNotify_PunchExplosionPreview::Notify(USkeletalMeshComponent* MeshComp,
	UAnimSequenceBase* Animation, const FAnimNotifyEventReference& EventReference)
{
	Super::Notify(MeshComp, Animation, EventReference);
	if (!MeshComp || !MeshComp->GetOwner() || !ExplosionAbility
		|| UAbilitySystemBlueprintLibrary::GetAbilitySystemComponent(MeshComp->GetOwner())) { return; }
	// The standalone Crunch mesh faces local +Y; unlike the boss, a SkeletalMeshActor has no facing root.
	const float PreviewYawOffset = MeshComp->GetComponentRotation().Yaw + 90.0f
		- MeshComp->GetOwner()->GetActorRotation().Yaw;
	ExplosionAbility->GetDefaultObject<UBossInchPunchAbility>()->PlayExplosionVisual(MeshComp, PreviewYawOffset);
}
