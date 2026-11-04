#include "TerDroneCarrierSphere.h"

#include "AbilitySystem/TerAbilitySystemComponent.h"
#include "AI/Combat/TerAIHurtboxComponent.h"
#include "Combat/Component/TerAdaptivePoiseComponent.h"
#include "Combat/Component/TerMonsterDamageReceiverComponent.h"
#include "Combat/TerCombatGameplayTags.h"
#include "Data/TerEnemyAttributeSet.h"
#include "Data/TerEnemyStatusTableRow.h"
#include "UI/Viewmodel/TerTargetInfoViewModel.h"
#include "TerLogChannels.h"
#include "Components/BoxComponent.h"
#include "Components/ChildActorComponent.h"
#include "Engine/BlueprintGeneratedClass.h"
#include "Components/MeshComponent.h"
#include "Engine/World.h"
#include "Materials/MaterialInterface.h"
#include "TimerManager.h"

ATerDroneCarrierSphere::ATerDroneCarrierSphere()
{
	PrimaryActorTick.bCanEverTick = true;
	AutoPossessAI = EAutoPossessAI::Disabled;
	TargetRankTag = TerCombatGameplayTags::Character_Type_Enemy_Elite;
	DisplayName = NSLOCTEXT("TerEnemy", "DroneCarrierName", "Drone Carrier");

	SceneRoot = CreateDefaultSubobject<USceneComponent>(TEXT("SceneRoot"));
	SetRootComponent(SceneRoot);

	HoverPivot = CreateDefaultSubobject<USceneComponent>(TEXT("HoverPivot"));
	HoverPivot->SetupAttachment(SceneRoot);

	GroundAnchor = CreateDefaultSubobject<USceneComponent>(TEXT("GroundAnchor"));
	GroundAnchor->SetupAttachment(SceneRoot);

	// 본체 구체(SM 반경 50 * 5.12)를 감싸는 크기
	Hurtbox = CreateDefaultSubobject<UAIHurtboxComponent>(TEXT("HurtBox"));
	Hurtbox->SetupAttachment(HoverPivot);
	Hurtbox->InitBoxExtent(FVector(256.0));

	AbilitySystemComponent = CreateDefaultSubobject<UTerAbilitySystemComponent>(TEXT("AbilitySystemComponent"));
	AttributeSet = CreateDefaultSubobject<UTerEnemyAttributeSet>(TEXT("Attributes"));
	DamageReceiverComponent = CreateDefaultSubobject<UTerMonsterDamageReceiverComponent>(TEXT("DamageReceiverComponent"));
	CombatComponent = CreateDefaultSubobject<UTerCombatComponent>(TEXT("CombatComponent"));
	PoiseComponent = CreateDefaultSubobject<UTerAdaptivePoiseComponent>(TEXT("PoiseComponent"));
}

UAbilitySystemComponent* ATerDroneCarrierSphere::GetAbilitySystemComponent() const
{
	return AbilitySystemComponent;
}

bool ATerDroneCarrierSphere::ReceiveCombatHit(const FTerCombatHitRequest& Request)
{
	return DamageReceiverComponent && DamageReceiverComponent->ReceiveCombatHit(Request);
}

bool ATerDroneCarrierSphere::TryGetLockOnLocation(FVector& OutLocation) const
{
	if (CombatComponent && CombatComponent->IsDead()) return false;
	OutLocation = HoverPivot->GetComponentTransform().TransformPosition(LockOnOffset);
	return true;
}

UTerTargetInfoViewModel* ATerDroneCarrierSphere::CreateTargetInfoViewModel(UObject* Outer)
{
	return UTerTargetInfoViewModel::CreateFromActor(Outer, this, DisplayName, TargetInfoMeshes);
}

namespace TerDroneCarrierPrivate
{
	/** Config가 Base와 다르게 둔 BP 변수만 Dest로 복사한다. 템플릿 소유 서브오브젝트와 컴포넌트/액터 참조는 건너뛴다. */
	void CopyOverriddenBlueprintProperties(UObject* Dest, const UObject* Config, const UObject* Base)
	{
		for (TFieldIterator<FProperty> It(Dest->GetClass()); It; ++It)
		{
			FProperty* Property = *It;
			const UClass* OwnerClass = Property->GetOwnerClass();
			if (!Cast<UBlueprintGeneratedClass>(OwnerClass)) continue;
			if (!Config->GetClass()->IsChildOf(OwnerClass) || !Base->GetClass()->IsChildOf(OwnerClass)) continue;
			if (Property->HasAnyPropertyFlags(CPF_Transient | CPF_DuplicateTransient)) continue;
			if (CastField<FMulticastDelegateProperty>(Property) || CastField<FDelegateProperty>(Property)) continue;

			const void* ConfigValue = Property->ContainerPtrToValuePtr<void>(Config);
			if (Property->Identical(ConfigValue, Property->ContainerPtrToValuePtr<void>(Base))) continue;
			if (const FObjectPropertyBase* ObjectProperty = CastField<FObjectPropertyBase>(Property))
			{
				const UObject* Value = ObjectProperty->GetObjectPropertyValue(ConfigValue);
				if (Value && (Value->IsIn(Config) || Value->IsA<UActorComponent>() || Value->IsA<AActor>())) continue;
			}
			Property->CopyCompleteValue(Property->ContainerPtrToValuePtr<void>(Dest), ConfigValue);
		}
	}
}

void ATerDroneCarrierSphere::ApplyFluidChildConfigs()
{
	using namespace TerDroneCarrierPrivate;
	TInlineComponentArray<UChildActorComponent*> ChildComponents(this);
	for (UChildActorComponent* ChildComponent : ChildComponents)
	{
		const TSubclassOf<AActor>* ConfigClass = FluidChildConfigs.Find(ChildComponent->GetFName());
		AActor* Child = ChildComponent->GetChildActor();
		if (!ConfigClass || !*ConfigClass || !Child || !(*ConfigClass)->IsChildOf(Child->GetClass())) continue;

		CopyOverriddenBlueprintProperties(Child, (*ConfigClass)->GetDefaultObject(), Child->GetClass()->GetDefaultObject());
		for (UActorComponent* Component : Child->GetComponents())
		{
			if (!Component) continue;
			const UActorComponent* Config = AActor::GetActorClassDefaultComponentByName(*ConfigClass, UActorComponent::StaticClass(), Component->GetFName());
			const UActorComponent* Base = AActor::GetActorClassDefaultComponentByName(Child->GetClass(), UActorComponent::StaticClass(), Component->GetFName());
			if (!Config || !Base) continue;

			CopyOverriddenBlueprintProperties(Component, Config, Base);
			if (Config->PrimaryComponentTick.TickInterval != Base->PrimaryComponentTick.TickInterval)
			{
				Component->SetComponentTickInterval(Config->PrimaryComponentTick.TickInterval);
			}
			USceneComponent* Scene = Cast<USceneComponent>(Component);
			const USceneComponent* ConfigScene = Cast<USceneComponent>(Config);
			const USceneComponent* BaseScene = Cast<USceneComponent>(Base);
			if (Scene && ConfigScene && BaseScene)
			{
				if (ConfigScene->IsUsingAbsoluteScale() != BaseScene->IsUsingAbsoluteScale()) Scene->SetUsingAbsoluteScale(ConfigScene->IsUsingAbsoluteScale());
				if (Scene != Child->GetRootComponent() && !ConfigScene->GetRelativeTransform().Equals(BaseScene->GetRelativeTransform()))
				{
					Scene->SetRelativeTransform(ConfigScene->GetRelativeTransform());
				}
			}
			UBoxComponent* Box = Cast<UBoxComponent>(Component);
			const UBoxComponent* ConfigBox = Cast<UBoxComponent>(Config);
			if (Box && ConfigBox && !ConfigBox->GetUnscaledBoxExtent().Equals(Cast<UBoxComponent>(Base)->GetUnscaledBoxExtent()))
			{
				Box->SetBoxExtent(ConfigBox->GetUnscaledBoxExtent());
			}
		}
	}
}

void ATerDroneCarrierSphere::PostInitializeComponents()
{
	Super::PostInitializeComponents();
	// 레벨 로드 시 자식 액터가 부모보다 먼저 BeginPlay 할 수 있으므로, 모든 BeginPlay 이전 단계에서 설정을 넣는다.
	if (GetWorld() && GetWorld()->IsGameWorld())
	{
		ApplyFluidChildConfigs();
	}
}

void ATerDroneCarrierSphere::BeginPlay()
{
	Super::BeginPlay();

	if (const FTerEnemyStatusTableRow* Balance = BalanceRow.IsNull() ?
		nullptr : BalanceRow.GetRow<FTerEnemyStatusTableRow>(TEXT("EnemyStatus")))
	{
		InitialHealth = Balance->MaxHealth;
		InitialPoise = Balance->MaxPoise;
	}

	CombatComponent->SetFinishReactionWithoutMontage(true);
	CombatComponent->OnReactionRequested.AddUniqueDynamic(this, &ThisClass::HandleCombatReaction);
	InitAbilitySystemComponent();

	SnapGroundAnchor();
	// 자식 NinjaLive 액터의 출력 머티리얼은 그 액터의 BeginPlay 이후 생성되므로 생길 때까지 재시도한다.
	GetWorldTimerManager().SetTimer(FluidShellBindTimer, this, &ThisClass::TryBindFluidShell, 0.1f, true, 0.0f);

	SetActorTickEnabled(bHoverEnabled);
}

void ATerDroneCarrierSphere::OnConstruction(const FTransform& Transform)
{
	Super::OnConstruction(Transform);
	SnapGroundAnchor();
}

void ATerDroneCarrierSphere::SnapGroundAnchor()
{
	UWorld* World = GetWorld();
	if (!World) return;

	FCollisionQueryParams Params(SCENE_QUERY_STAT(DroneCarrierGroundAnchor), false, this);
	TArray<AActor*> AttachedActors;
	GetAttachedActors(AttachedActors, true, true);
	Params.AddIgnoredActors(AttachedActors);

	const FVector Start = GetActorLocation();
	FHitResult Hit;
	if (World->LineTraceSingleByChannel(Hit, Start, Start - FVector(0.0, 0.0, GroundTraceDistance), ECC_Visibility, Params))
	{
		GroundAnchor->SetWorldLocation(Hit.ImpactPoint + FVector(0.0, 0.0, GroundAnchorHeight));
	}
}

void ATerDroneCarrierSphere::TryBindFluidShell()
{
	UChildActorComponent* Source = nullptr;
	UMeshComponent* Shell = nullptr;
	for (UActorComponent* Component : GetComponents())
	{
		if (!Component) continue;
		if (Component->GetFName() == FluidShellSourceName) Source = Cast<UChildActorComponent>(Component);
		else if (Component->GetFName() == FluidShellMeshName) Shell = Cast<UMeshComponent>(Component);
	}

	UMaterialInterface* Material = nullptr;
	if (const AActor* FluidActor = Source ? Source->GetChildActor() : nullptr)
	{
		for (UActorComponent* Component : FluidActor->GetComponents())
		{
			// NinjaLive는 BP 플러그인이라 MI_Output을 리플렉션으로 읽는다.
			const FObjectProperty* Property = Component ? FindFProperty<FObjectProperty>(Component->GetClass(), TEXT("MI_Output")) : nullptr;
			if (!Property) continue;
			Material = Cast<UMaterialInterface>(Property->GetObjectPropertyValue_InContainer(Component));
			break;
		}
	}

	constexpr int32 MaxAttempts = 50;
	if (Shell && Material)
	{
		Shell->SetMaterial(0, Material);
	}
	else if (++FluidShellBindAttempts < MaxAttempts)
	{
		return;
	}
	else
	{
		UE_LOG(LogTer, Warning, TEXT("%s: fluid shell material not bound (source '%s', mesh '%s')."),
			*GetName(), *FluidShellSourceName.ToString(), *FluidShellMeshName.ToString());
	}
	GetWorldTimerManager().ClearTimer(FluidShellBindTimer);
}

void ATerDroneCarrierSphere::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	GetWorldTimerManager().ClearTimer(FluidShellBindTimer);
	DamageReceiverComponent->UninitializeFromAbilitySystem();
	CombatComponent->OnReactionRequested.RemoveDynamic(this, &ThisClass::HandleCombatReaction);
	CombatComponent->UninitializeFromAbilitySystem();
	PoiseComponent->UninitializeFromAbilitySystem();
	AbilitySystemComponent->CancelAllAbilities();
	Super::EndPlay(EndPlayReason);
}

void ATerDroneCarrierSphere::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);

	HoverTime += DeltaSeconds;
	UpdateHover();
}

void ATerDroneCarrierSphere::UpdateHover()
{
	// MovingBall1: 위치 = 시작점 + (sin(t*Fx)*Rx, cos(t*Fy)*Ry, sin(t*Fz)*Rz) * Amplitude, t = 경과시간 * Speed
	const float PathTime = HoverTime * HoverSpeed;
	const FVector Offset(
		FMath::Sin(PathTime * HoverFrequency.X) * HoverRange.X,
		FMath::Cos(PathTime * HoverFrequency.Y) * HoverRange.Y,
		FMath::Sin(PathTime * HoverFrequency.Z) * HoverRange.Z);

	// 흔들림은 위치 궤적과 별도 배율을 쓴다(원본은 배율 1).
	const float Sway = FMath::Sin(HoverTime * HoverSwaySpeed);
	HoverPivot->SetRelativeLocationAndRotation(Offset * HoverAmplitude, FRotator(Sway * HoverSwayPitch, Sway * HoverSwayYaw, 0.0f));
}

void ATerDroneCarrierSphere::HandleCombatReaction(FTerCombatReactionResult Result, FVector AttackDirection)
{
	if (Result.Reaction != ETerCombatReaction::Death) return;

	SetActorTickEnabled(false);
	OnDroneCarrierDied(AttackDirection);
	if (DeathLifeSpan > 0.0f) SetLifeSpan(DeathLifeSpan);
}

void ATerDroneCarrierSphere::InitAbilitySystemComponent()
{
	AbilitySystemComponent->InitAbilityActorInfo(this, this);
	if (TargetRankTag.IsValid())
	{
		AbilitySystemComponent->SetLooseGameplayTagCount(TargetRankTag, 1);
	}
	PoiseComponent->InitializeWithAbilitySystem(AbilitySystemComponent);
	CombatComponent->InitializeWithAbilitySystem(AbilitySystemComponent);
	DamageReceiverComponent->InitializeWithAbilitySystem(AbilitySystemComponent);

	AbilitySystemComponent->SetNumericAttributeBase(UTerEnemyAttributeSet::GetMaxHealthAttribute(), FMath::Max(1.0f, InitialHealth));
	AbilitySystemComponent->SetNumericAttributeBase(UTerEnemyAttributeSet::GetHealthAttribute(), AttributeSet->GetMaxHealth());
	AbilitySystemComponent->SetNumericAttributeBase(UTerEnemyAttributeSet::GetMaxPoiseAttribute(), FMath::Max(1.0f, InitialPoise));
	AbilitySystemComponent->SetNumericAttributeBase(UTerEnemyAttributeSet::GetPoiseAttribute(), AttributeSet->GetMaxPoise());
}
