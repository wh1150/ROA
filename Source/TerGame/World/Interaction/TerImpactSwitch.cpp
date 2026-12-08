#include "World/Interaction/TerImpactSwitch.h"

#include "AbilitySystem/TerCharacterAttributeSet.h"
#include "AbilitySystemComponent.h"
#include "Combat/GAS/TerGE_Damage.h"
#include "Combat/GAS/TerGE_PoiseDamage.h"
#include "Combat/TerCombatGameplayTags.h"
#include "Components/BoxComponent.h"
#include "Components/SceneComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Physics/TerPhysics.h"
#include "TerLogChannels.h"
#include "UObject/ConstructorHelpers.h"
#include "World/Event/TerEventActivatable.h"
#include "World/Progress/TerWorldProgressComponent.h"

namespace
{
	void SetImpactSwitchCurveKeys(FRuntimeFloatCurve& Curve, std::initializer_list<FVector2f> Keys)
	{
		FRichCurve* RichCurve = Curve.GetRichCurve();
		for (const FVector2f& Key : Keys)
		{
			RichCurve->SetKeyInterpMode(RichCurve->AddKey(Key.X, Key.Y), RCIM_Cubic);
		}
	}
}

ATerImpactSwitch::ATerImpactSwitch()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bStartWithTickEnabled = false;
	WorldProgress = CreateDefaultSubobject<UTerWorldProgressComponent>(TEXT("WorldProgress"));

	USceneComponent* SceneRoot = CreateDefaultSubobject<USceneComponent>(TEXT("SceneRoot"));
	SetRootComponent(SceneRoot);

	BaseMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("BaseMesh"));
	BaseMesh->SetupAttachment(SceneRoot);
	BaseMesh->SetCollisionProfileName(TEXT("BlockAllDynamic"));
	BaseMesh->SetCollisionResponseToChannel(TerObjectType::Attack, ECR_Ignore);

	BodyMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("BodyMesh"));
	BodyMesh->SetupAttachment(SceneRoot);
	BodyMesh->SetCollisionProfileName(TEXT("BlockAllDynamic"));
	BodyMesh->SetCollisionResponseToChannel(TerObjectType::Attack, ECR_Ignore);

	PlatePivot = CreateDefaultSubobject<USceneComponent>(TEXT("PlatePivot"));
	PlatePivot->SetupAttachment(SceneRoot);
	PlatePivot->SetRelativeLocation(FVector(30.0, 0.0, 70.0));

	PlateMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("PlateMesh"));
	PlateMesh->SetupAttachment(PlatePivot);
	PlateMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	PlateMesh->SetCanEverAffectNavigation(false);

	HitBounds = CreateDefaultSubobject<UBoxComponent>(TEXT("HitBounds"));
	HitBounds->SetupAttachment(PlatePivot);
	HitBounds->SetRelativeLocation(FVector(0.0, 0.0, 52.5));
	HitBounds->InitBoxExtent(FVector(6.0, 42.0, 47.0));
	HitBounds->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	HitBounds->SetCollisionObjectType(ECC_WorldDynamic);
	HitBounds->SetCollisionResponseToAllChannels(ECR_Ignore);
	HitBounds->SetCollisionResponseToChannel(TerObjectType::Attack, ECR_Overlap);
	HitBounds->SetGenerateOverlapEvents(false);
	HitBounds->SetCanEverAffectNavigation(false);

	static ConstructorHelpers::FObjectFinder<UStaticMesh> BaseAsset(TEXT("/Game/Ter/Map/M1_OldCity/InteractionOBJ/ImpactSwitch/SM_ImpactSwitch_Base.SM_ImpactSwitch_Base"));
	static ConstructorHelpers::FObjectFinder<UStaticMesh> BodyAsset(TEXT("/Game/Ter/Map/M1_OldCity/InteractionOBJ/ImpactSwitch/SM_ImpactSwitch_Body.SM_ImpactSwitch_Body"));
	static ConstructorHelpers::FObjectFinder<UStaticMesh> PlateAsset(TEXT("/Game/Ter/Map/M1_OldCity/InteractionOBJ/ImpactSwitch/SM_ImpactSwitch_Plate.SM_ImpactSwitch_Plate"));
	if (BaseAsset.Succeeded()) BaseMesh->SetStaticMesh(BaseAsset.Object);
	if (BodyAsset.Succeeded()) BodyMesh->SetStaticMesh(BodyAsset.Object);
	if (PlateAsset.Succeeded()) PlateMesh->SetStaticMesh(PlateAsset.Object);

	AbilitySystem = CreateDefaultSubobject<UAbilitySystemComponent>(TEXT("AbilitySystem"));
	Attributes = CreateDefaultSubobject<UTerCharacterAttributeSet>(TEXT("Attributes"));

	SetImpactSwitchCurveKeys(HitAngleByDamageRatio, {{0.0f, 6.0f}, {0.3f, 15.0f}, {1.0f, 30.0f}});
	SetImpactSwitchCurveKeys(HitReactionCurve, {{0.0f, 0.0f}, {0.06f, 1.0f}, {0.18f, -0.25f}, {0.3f, 0.1f}, {0.42f, 0.0f}});
	SetImpactSwitchCurveKeys(ActivateCurve, {{0.0f, 0.0f}, {0.3f, 80.0f}, {0.38f, 72.0f}, {0.5f, 80.0f}});
}

void ATerImpactSwitch::BeginPlay()
{
	Super::BeginPlay();
	AbilitySystem->InitAbilityActorInfo(this, this);
	AbilitySystem->AddAttributeSetSubobject(Attributes.Get());
	Attributes->GetIncomingDamageDelegate().AddUObject(this, &ThisClass::HandleIncomingDamage);

	const int32 LampIndex = BodyMesh->GetMaterialIndex(TEXT("M_IS_Lamp"));
	if (LampIndex != INDEX_NONE)
	{
		LampMaterial = BodyMesh->CreateDynamicMaterialInstance(LampIndex);
	}
	const int32 ButtonIndex = BodyMesh->GetMaterialIndex(TEXT("M_IS_Button"));
	if (ButtonIndex != INDEX_NONE)
	{
		ButtonMaterial = BodyMesh->CreateDynamicMaterialInstance(ButtonIndex);
	}
	UpdateLights();
	WorldProgress->OnProgressResolved.AddUniqueDynamic(this, &ThisClass::HandleProgressResolved);
	if (WorldProgress->IsProgressReady())
	{
		HandleProgressResolved(WorldProgress->IsCompleted());
	}
}

void ATerImpactSwitch::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	Attributes->GetIncomingDamageDelegate().RemoveAll(this);
	WorldProgress->OnProgressResolved.RemoveDynamic(this, &ThisClass::HandleProgressResolved);
	Super::EndPlay(EndPlayReason);
}

void ATerImpactSwitch::HandleProgressResolved(const bool bCompleted)
{
	bActivated = bCompleted;
	AccumulatedDamage = bCompleted ? FMath::Max(1.0f, RequiredDamage) : 0.0f;
	SetActorTickEnabled(false);
	float StartTime = 0.0f;
	ActivateCurve.GetRichCurveConst()->GetTimeRange(StartTime, ReactionEndTime);
	ReactionTime = bCompleted ? ReactionEndTime : 0.0f;
	const float Angle = bCompleted ? ActivateCurve.GetRichCurveConst()->Eval(ReactionEndTime) : 0.0f;
	PlatePivot->SetRelativeRotation(FRotator(Angle, 0.0, 0.0));
	HitBounds->SetCollisionEnabled(bCompleted ? ECollisionEnabled::NoCollision : ECollisionEnabled::QueryOnly);
	UpdateLights();
}

UAbilitySystemComponent* ATerImpactSwitch::GetAbilitySystemComponent() const
{
	return AbilitySystem;
}

bool ATerImpactSwitch::ReceiveCombatHit(const FTerCombatHitRequest& Request)
{
	if (!HasAuthority() || !WorldProgress->IsProgressReady() || bActivated || Request.bArmorOnly)
	{
		return false;
	}

	float Damage = 0.0f;
	if (DamageType == ETerImpactSwitchDamageType::PoiseDamage)
	{
		if (Request.PoiseDamageSpec.IsValid() && Request.PoiseDamageSpec.Data->Def
			&& Request.PoiseDamageSpec.Data->Def->IsA<UTerGE_PoiseDamage>())
		{
			Damage = Request.PoiseDamageSpec.Data->GetSetByCallerMagnitude(
				TerCombatGameplayTags::Data_PoiseDamage, false, 0.0f);
		}
	}
	else if (Request.DamageSpec.IsValid() && Request.DamageSpec.Data->Def
		&& Request.DamageSpec.Data->Def->IsA<UTerGE_Damage>())
	{
		// Reuse combat's attack-power calculation instead of reading only fixed damage.
		IncomingDamage = 0.0f;
		AbilitySystem->ApplyGameplayEffectSpecToSelf(*Request.DamageSpec.Data.Get());
		Damage = IncomingDamage;
	}

	if (!FMath::IsFinite(Damage) || Damage <= 0.0f)
	{
		return false;
	}

	const float Threshold = FMath::Max(1.0f, RequiredDamage);
	AccumulatedDamage = FMath::Min(AccumulatedDamage + Damage, Threshold);
	bActivated = AccumulatedDamage >= Threshold;

	const FRuntimeFloatCurve& Reaction = bActivated ? ActivateCurve : HitReactionCurve;
	float StartTime = 0.0f;
	Reaction.GetRichCurveConst()->GetTimeRange(StartTime, ReactionEndTime);
	ReactionTime = 0.0f;
	HitPeakAngle = HitAngleByDamageRatio.GetRichCurveConst()->Eval(Damage / Threshold);
	SetActorTickEnabled(true);

	UGameplayStatics::PlaySoundAtLocation(this, bActivated ? ActivateSound : HitSound, PlateMesh->GetComponentLocation());
	if (bActivated)
	{
		WorldProgress->RecordCompleted();
		UpdateLights();
		HitBounds->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		for (AActor* Target : ActivateTargets)
		{
			if (!IsValid(Target) || Target->IsActorBeingDestroyed()
				|| !Target->GetClass()->ImplementsInterface(UTerEventActivatable::StaticClass()))
			{
				UE_LOG(LogTer, Warning, TEXT("%s: activate target %s is invalid or does not implement TerEventActivatable; skipping."),
					*GetPathName(), *GetPathNameSafe(Target));
				continue;
			}
			ITerEventActivatable::Execute_SetEventActive(Target, true, false);
		}
		OnActivated.Broadcast();
	}
	return true;
}

void ATerImpactSwitch::HandleIncomingDamage(const FGameplayEffectSpec& Spec, const float Damage)
{
	if (Spec.Def && Spec.Def->IsA<UTerGE_Damage>() && FMath::IsFinite(Damage))
	{
		IncomingDamage += FMath::Max(0.0f, Damage);
	}
}

void ATerImpactSwitch::UpdateLights() const
{
	// Unlit glass keeps a dim tint of its color so the off light still reads as red/green.
	const auto SetLight = [](UMaterialInstanceDynamic* Material, const FLinearColor& Color, const float OnStrength, const bool bOn)
	{
		if (Material)
		{
			Material->SetVectorParameterValue(TEXT("BaseColor"), bOn ? Color : Color * 0.08f);
			Material->SetVectorParameterValue(TEXT("EmissiveColor"), Color);
			Material->SetScalarParameterValue(TEXT("EmissiveStrength"), bOn ? OnStrength : 0.0f);
			// M_Crate16-based light MIs (textured version) read EmissiveIntensity; their blink comes from the MI.
			Material->SetScalarParameterValue(TEXT("EmissiveIntensity"), bOn ? OnStrength : 0.0f);
		}
	};
	SetLight(ButtonMaterial, IdleLightColor, IdleLightStrength, !bActivated);
	SetLight(LampMaterial, ActiveLightColor, ActiveLightStrength, bActivated);
}

void ATerImpactSwitch::Tick(const float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	ReactionTime = FMath::Min(ReactionTime + DeltaSeconds, ReactionEndTime);
	const float Angle = bActivated
		? ActivateCurve.GetRichCurveConst()->Eval(ReactionTime)
		: HitPeakAngle * HitReactionCurve.GetRichCurveConst()->Eval(ReactionTime);
	PlatePivot->SetRelativeRotation(FRotator(Angle, 0.0, 0.0));
	if (ReactionTime >= ReactionEndTime)
	{
		SetActorTickEnabled(false);
	}
}
