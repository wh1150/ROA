#include "Character/TerMuleCarrier.h"
#include "Character/TerMuleExecutionComponent.h"
#include "Animation/RigUnits/TerRigUnit_MuleMechanism.h"
#include "Animation/RigUnits/TerRigUnit_MuleBulldozer.h"
#include "Animation/RigUnits/TerRigUnit_MuleComboStomp.h"
#include "Animation/RigUnits/TerMuleSweep.h"
#include "Animation/RigUnits/TerMuleHeavyPlant.h"
#include "Animation/RigUnits/TerRigUnit_MuleGait.h"

#include "AbilitySystem/TerAbilitySystemComponent.h"
#include "Suget/Scan/TerScannableComponent.h"
#include "AIController.h"
#include "NavigationSystem.h"
#include "Navigation/PathFollowingComponent.h"
#include "AI/Combat/TerAIHurtboxComponent.h"
#include "Boss/TerBossArmorComponent.h"
#include "Character/SilkTrap/TerSilkTrap.h"
#include "Character/SilkTrap/TerSilkTrapSpider.h"
#include "Character/SilkTrap/TerSilkTrapBouncingBetty.h"
#include "Combat/Component/TerAdaptivePoiseComponent.h"
#include "Combat/Component/TerCombatComponent.h"
#include "Combat/Component/TerMonsterDamageReceiverComponent.h"
#include "Combat/Component/TerDamageReceiverComponent.h"
#include "Combat/Damage/TerCombatHitDispatcher.h"
#include "Combat/GAS/TerGameplayEffectContext.h"
#include "Combat/TerCombatGameplayTags.h"
#include "Combat/Damage/TerDamageTypes.h"
#include "Common/TerEnemyHitSound.h"
#include "Common/TerEnemyNativeGameplayTags.h"
#include "Sound/TerSoundSubsystem.h"
#include "Common/TerSilkTrapAttackGroup.h"
#include "Components/CapsuleComponent.h"
#include "Components/BoxComponent.h"
#include "Components/DecalComponent.h"
#include "Components/AudioComponent.h"
#include "Materials/MaterialInterface.h"
#include "Components/PointLightComponent.h"
#include "Character/TerCharacter.h"
#include "Components/SkeletalMeshComponent.h"
#include "ControlRig.h"
#include "ControlRigComponent.h"
#include "Animation/TerMuleControlRigComponent.h"
#include "Data/TerEnemyAttributeSet.h"
#include "Engine/World.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Kismet/GameplayStatics.h"
#include "NiagaraComponent.h"
#include "NiagaraFunctionLibrary.h"
#include "NiagaraSystem.h"
#include "VFX/TerDamageVFXComponent.h"
#include "Physics/TerPhysics.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshActor.h"
#include "Components/StaticMeshComponent.h"
#include "Player/Abilities/TerGameplayAbility_Execution.h"
#include "Items/TerItemTags.h"
#include "TimerManager.h"
#include "Camera/CameraShakeBase.h"
#include "Camera/CameraShakeSourceComponent.h"
#include "Camera/Mode/TerCameraMode.h"
#include "Camera/TerCameraTags.h"
#include "Character/TerMuleBodyBlockComponent.h"
#include "Private/TerMuleDiveCollider.h"
#include "Private/TerMuleNuxDrop.h"
#include "Sound/SoundWave.h"
#include "UObject/ConstructorHelpers.h"
#include "Player/Component/TerCharacterMovementComponent.h"
#include "Player/Data/TerCharacterMovementProfile.h"
#include "UI/Viewmodel/TerTargetInfoViewModel.h"
#include "VFX/TerArmorPresentationSubsystem.h"
#include "AnimationRuntime.h"
#include "Animation/AnimSequence.h"
#include "Animation/Skeleton.h"
#include "GameFramework/GameStateBase.h"
#include "Net/UnrealNetwork.h"
#include "EngineUtils.h"
#include "HAL/IConsoleManager.h"

namespace TerMulePrivate
{
	static TAutoConsoleVariable<int32> CVarLegacyAttacks(TEXT("Ter.Mule.LegacyAttacks"), UE_BUILD_SHIPPING ? 1 : 0,
		TEXT("Include the legacy stationary two-foot stomp in the MULE's automatic attack selection."), ECVF_Cheat);
#if WITH_EDITOR
	static TAutoConsoleVariable<FString> CVarPIEAutoLoop(TEXT("Ter.Mule.PIEAutoLoop"), TEXT(""),
		TEXT("PIE only: every MULE that begins play loops this melee attack (HeavyPlant, ComboStomp, StompSweep, BulldozerWindup),")
		TEXT(" or Homing to cycle through all four homing attacks. Empty: off."));
	static TAutoConsoleVariable<FString> CVarPIEAutoLoopMap(TEXT("Ter.Mule.PIEAutoLoopMap"), TEXT(""),
		TEXT("PIE only: when set, Ter.Mule.PIEAutoLoop applies only in the map of this name (e.g. L_EnemyTest_wh). Empty: every map."));
#endif
	// The melee attacks that turn and step toward their target, in the order the homing preview loop plays them.
	constexpr ETerMuleSlamPhase HomingLoopAttacks[] = {ETerMuleSlamPhase::HeavyPlant, ETerMuleSlamPhase::ComboStomp,
		ETerMuleSlamPhase::StompSweep, ETerMuleSlamPhase::BulldozerWindup};
	constexpr float EscapeSpiderFlightTime = 0.68f;
	constexpr int32 EscapeDurationSeconds = 20;
	constexpr double RewardDropRearOffset = 170.0;
	constexpr float MeleeStampRadiusScale = 1.35f;
constexpr float ComboFinisherHitRadiusScale = 2.6f;
	constexpr double BulldozerSlamForwardReach = 60.0;
	constexpr double LightCraterExtent = 80.0;
	constexpr double HeavyCraterExtent = 240.0;
	constexpr double JumpReleasePitch = -8.0;
	constexpr double JumpBraceTravelFraction = 0.014;
	double JumpGroundPushTime(float CrouchTime)
	{
		return FMath::Min(0.16, 0.5 * CrouchTime);
	}
	constexpr float JumpDustInterval = 0.03f;
	constexpr float JumpContactTime = 86.0f / 60.0f;
	double JumpWalkingClearance()
	{
		return 0.5 * (UCharacterMovementComponent::MIN_FLOOR_DIST + UCharacterMovementComponent::MAX_FLOOR_DIST);
	}
	constexpr int32 JumpDustFootOrder[] = {0, 3, 1, 2}; // FL, BR, FR, BL
	double JumpGather(const float RiseFraction)
	{
		return FMath::SmoothStep(0.90, 0.995, static_cast<double>(RiseFraction));
	}
	double JumpLegSpread(double AirAlpha, double ApexAlpha, double AirTime)
	{
		// Carry the release footprint during early rise, then gather under the hull at the apex.
		if (AirAlpha <= ApexAlpha)
		{
			return FMath::SmoothStep(0.43 * ApexAlpha, ApexAlpha, AirAlpha);
		}
		// Unwind the long hinges before the falling chassis can drive the toes through the floor.
		const double StrikeWindow = FMath::Min(0.30 / AirTime, 0.75 * (1.0 - ApexAlpha));
		const double Strike = FMath::Clamp(1.0 - (1.0 - AirAlpha) / StrikeWindow, 0.0, 1.0);
		return 1.0 - Strike * Strike;
	}
	const FName LegIds[] = {TEXT("Leg_FL"), TEXT("Leg_FR"), TEXT("Leg_BL"), TEXT("Leg_BR")};
	const FName BodyArmorId(TEXT("MuleArmor"));
	const FName LegBones[] = {TEXT("Leg_FL_Lower05"), TEXT("Leg_FR_Lower05"), TEXT("Leg_BL_Lower05"), TEXT("Leg_BR_Lower05")};
	const FName FrontToeBones[] = {TEXT("Leg_FL_Lower02"), TEXT("Leg_FR_Lower02")};
	const FName SweepStampId(TEXT("MuleSweepStamp"));
	/** 장갑이 66% 아래일 때 정강이(LegBones) 말고도 스파크가 튀는 앞다리 관절. */
	const FName LegDamageJoints[2][4] = {
		{TEXT("Leg_FL_Upper"), TEXT("Leg_FL_Mid"), TEXT("Leg_FL_Lower00"), TEXT("Leg_FL_Lower08")},
		{TEXT("Leg_FR_Upper"), TEXT("Leg_FR_Mid"), TEXT("Leg_FR_Lower00"), TEXT("Leg_FR_Lower08")}};
	struct FArmorSpiderMount
	{
		int32 Leg;
		FName Bone;
		FTransform Relative;
	};
	// Captured from the three manually posed spiders in PIE, in the order they unfold.
	const FArmorSpiderMount ArmorSpiderMounts[] = {
		{0, TEXT("Leg_FL_Lower00"), FTransform(FQuat(0.544609, -0.819041, 0.166905, 0.068667).GetNormalized(), FVector(4.5103, -116.1489, -76.7647))},
		{1, TEXT("Leg_FR_Lower00"), FTransform(FQuat(0.900452, -0.390207, -0.178069, -0.072222).GetNormalized(), FVector(-13.6219, -117.7939, -68.3490))},
		{0, TEXT("Leg_FL_Lower00"), FTransform(FQuat(-0.094965, 0.991099, 0.092083, -0.015017).GetNormalized(), FVector(-3.4651, -31.6291, -86.0118))}
	};
	const FName HurtboxNames[] = {TEXT("LegHurtbox_FL"), TEXT("LegHurtbox_FR"), TEXT("LegHurtbox_BL"), TEXT("LegHurtbox_BR")};
	// Ankle, knee hinge, and the large hip hinge, in the same FL/FR/BL/BR order as damage bits.
	const FName SteamBones[4][3] = {
		{TEXT("Leg_FL_Lower09"), TEXT("Leg_FL_Lower08"), TEXT("Leg_FL_Lower00")},
		{TEXT("Leg_FR_Lower09"), TEXT("Leg_FR_Lower08"), TEXT("Leg_FR_Lower00")},
		{TEXT("Leg_BL_Lower09"), TEXT("Leg_BL_Lower08"), TEXT("Leg_BL_Lower00")},
		{TEXT("Leg_BR_Lower09"), TEXT("Leg_BR_Lower08"), TEXT("Leg_BR_Lower00")}};

	void MovePastArmor(ACharacter& Character, AActor& Mule, const FVector& Push)
	{
		UCapsuleComponent* Capsule = Character.GetCapsuleComponent();
		const bool bAlreadyIgnored = Capsule->GetMoveIgnoreActors().Contains(&Mule);
		Capsule->IgnoreActorWhenMoving(&Mule, true);
		FHitResult Wall;
		Character.GetCharacterMovement()->MoveUpdatedComponent(Push, Capsule->GetComponentQuat(), true, &Wall);
		if (!bAlreadyIgnored) Capsule->IgnoreActorWhenMoving(&Mule, false);
	}
}

ATerMuleCarrier::ATerMuleCarrier()
	: BulldozerHoldTime(static_cast<float>(Ter::MuleRig::BulldozerDefaultHoldSeconds))
{
	PrimaryActorTick.bCanEverTick = true;
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> Crater(TEXT("/Game/Ter/Enemy/MULE/Effects/Decals/MI_MuleJumpCrater_Dirt"));
	ComboCraterMaterial = Crater.Object;
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> FinisherCrater(TEXT("/Game/Ter/Enemy/MULE/Effects/Decals/MI_MuleJumpCrater_Dirt"));
	ComboFinisherCraterMaterial = FinisherCrater.Object;
	static ConstructorHelpers::FObjectFinder<UNiagaraSystem> GroundDebris(TEXT("/Game/Ter/Enemy/MULE/Effects/NS_MuleGroundImpact"));
	GroundImpactFX = GroundDebris.Object;
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> Scrape(TEXT("/Game/Ter/Enemy/MULE/Effects/M_MuleGroundScrape"));
	GroundScrapeMaterial = Scrape.Object;
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> Underlay(TEXT("/Game/Ter/Enemy/MULE/Effects/M_MuleGroundScrapeUnderlay"));
	GroundScrapeUnderlay = Underlay.Object;
	static ConstructorHelpers::FObjectFinder<USoundBase> WindupCue(TEXT("/Game/Ter/Enemy/MULE/Audio/Attacks/SC_Mule_Windup"));
	WindupSound = WindupCue.Object;
	static ConstructorHelpers::FObjectFinder<USoundBase> DriveCue(TEXT("/Game/Ter/Enemy/MULE/Audio/Attacks/SC_Mule_Drive"));
	DriveSound = DriveCue.Object;
	static ConstructorHelpers::FObjectFinder<USoundBase> StompCue(TEXT("/Game/Ter/Enemy/MULE/Audio/Attacks/SC_Mule_Stomp"));
	StompSound = StompCue.Object;
	static ConstructorHelpers::FObjectFinder<USoundBase> SlamCue(TEXT("/Game/Ter/Enemy/MULE/Audio/Attacks/SC_Mule_Slam"));
	SlamSound = SlamCue.Object;
	static ConstructorHelpers::FObjectFinder<USoundBase> PushDirtCue(TEXT("/Game/Ter/Enemy/MULE/Audio/Attacks/SC_Mule_PushDirt"));
	PushDirtSound = PushDirtCue.Object;
	static ConstructorHelpers::FObjectFinder<USoundBase> SlideDirtCue(TEXT("/Game/Ter/Enemy/MULE/Audio/Attacks/SC_Mule_SlideDirt"));
	SlideDirtSound = SlideDirtCue.Object;
	static ConstructorHelpers::FObjectFinder<USoundBase> JointCue(TEXT("/Game/Ter/Enemy/MULE/Audio/Attacks/SC_Mule_Joint"));
	JointMotionSound = JointCue.Object;
	static ConstructorHelpers::FObjectFinder<USoundBase> ArmorBreakCue(TEXT("/Game/Ter/Enemy/MULE/Audio/Explosions/SC_Mule_ArmorBreak"));
	ArmorBreakSound = ArmorBreakCue.Object;
	static ConstructorHelpers::FObjectFinder<USoundBase> ChainBlastCue(TEXT("/Game/Ter/Enemy/MULE/Audio/Explosions/SC_Mule_ChainBlast"));
	ChainBlastSound = ChainBlastCue.Object;
	static ConstructorHelpers::FObjectFinder<USoundBase> FinalBlastCue(TEXT("/Game/Ter/Enemy/MULE/Audio/Explosions/SC_Mule_FinalBlast"));
	FinalBlastSound = FinalBlastCue.Object;
	JointVoice = CreateDefaultSubobject<UAudioComponent>(TEXT("JointDriveAudio"));
	JointVoice->SetupAttachment(GetRootComponent());
	JointVoice->bAutoActivate = false;
	static ConstructorHelpers::FObjectFinder<USoundBase> BurstCue(TEXT("/Game/Ter/Enemy/MULE/Audio/Attacks/SC_Mule_SoilBurst"));
	SoilBurstSound = BurstCue.Object;
	ExecutionPresentation = CreateDefaultSubobject<UTerMuleExecutionComponent>(TEXT("ExecutionPresentation"));
	BodyBlock = CreateDefaultSubobject<UTerMuleBodyBlockComponent>(TEXT("BodyBlock"));
	BodyBlock->SetupAttachment(GetCapsuleComponent());
	DiveCollider = CreateDefaultSubobject<UTerMuleDiveCollider>(TEXT("DiveCollider"));
	DiveCollider->SetupAttachment(GetCapsuleComponent());
	BulldozerRumbleSource = CreateDefaultSubobject<UCameraShakeSourceComponent>(TEXT("BulldozerRumbleSource"));
	BulldozerRumbleSource->SetupAttachment(GetCapsuleComponent());
	BulldozerRumbleSource->InnerAttenuationRadius = 480.0f;
	BulldozerRumbleSource->OuterAttenuationRadius = 1800.0f;
	AutoPossessAI = EAutoPossessAI::PlacedInWorldOrSpawned;
	AIControllerClass = AAIController::StaticClass();
	bUseControllerRotationYaw = false;
	GetCapsuleComponent()->InitCapsuleSize(100, 180);
	GetCapsuleComponent()->SetCollisionProfileName(TEXT("MuleCapsule"));

	ScannableComponent = CreateDefaultSubobject<UTerScannableComponent>(TEXT("ScannableComponent"));
	ScannableComponent->SetMaxScanDistance(5000.0f);
	ScannableComponent->SetScannableInfo(NSLOCTEXT("TerEnemy", "MuleCarrier", "MULE"), FText::GetEmpty());
	ScannableComponent->SetMarkerColor(FLinearColor(1.0f, 0.08f, 0.05f));
	ScannableComponent->SetOutlineColor(ScannableComponent->GetMarkerColor());

	GetMesh()->SetRelativeLocationAndRotation(FVector(0, 0, -180), FRotator(0, -90, 0));
	GetMesh()->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	GetMesh()->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones;
	GetCharacterMovement()->bRunPhysicsWithNoController = true;
	GetCharacterMovement()->bOrientRotationToMovement = false;
	GetCharacterMovement()->MaxWalkSpeed = FollowSpeed;
	// Steep takeoff and touchdown tangents, with a rounded crest that keeps moving through the apex.
	FRichCurve* HeightCurve = SlamHeightCurve.GetRichCurve();
	for (const float Alpha : {0.0f, 0.5f, 1.0f})
	{
		FRichCurveKey& Key = HeightCurve->GetKey(HeightCurve->AddKey(Alpha, 4.0f * Alpha * (1.0f - Alpha)));
		Key.InterpMode = RCIM_Cubic;
		Key.TangentMode = RCTM_User;
		Key.ArriveTangent = Key.LeaveTangent = 5.4f * (1.0f - 2.0f * Alpha);
	}
	{
		// 처형 카메라: 축은 끝까지 MULE 오른쪽. 지뢰 컷은 충돌 0.18초 전에 들어가 날아오는 지뢰를 첫 프레임부터 담는다.
		using enum ETerExecutionBeat;
		using Shake = ETerExecutionCueShake;
		const auto Cue = [](const ETerExecutionBeat Beat, const int32 Occurrence, const float Offset, const FGameplayTag Profile,
			const Shake ShakeKind = Shake::None, const float ShakeScale = 0.0f, const bool bFromLanding = false, const bool bReturn = false)
		{
			FTerExecutionCameraCue Out;
			Out.Beat = Beat;
			Out.Occurrence = Occurrence;
			Out.Offset = Offset;
			Out.ProfileTag = Profile;
			Out.Shake = ShakeKind;
			Out.ShakeScale = ShakeScale;
			Out.bFromLanding = bFromLanding;
			Out.bReturnToPlayerCamera = bReturn;
			return Out;
		};
		constexpr float DeflectLead = -0.18f;
		// 좌·우·후방 베기(지뢰 1~3)는 컷 없이 한 샷(Deflect)이 빠르게 돌며 따라간다. 착지하면 그 자리에서 평소 카메라로 돌아간다.
		ExecutionCameraCues = {
			Cue(Climb, 0, 0.0f, TerCameraTags::Profile_Execution_Climb),
			Cue(CallCompanion, 0, 0.0f, TerCameraTags::Profile_Execution_Call),
			Cue(RipCover, 0, 0.0f, TerCameraTags::Profile_Execution_Rip),
			Cue(Hack, 0, 0.0f, TerCameraTags::Profile_Execution_Slash),
			Cue(DeflectBetty, 0, DeflectLead, TerCameraTags::Profile_Execution_Deflect),
			Cue(DeflectBetty, 0, 0.0f, FGameplayTag(), Shake::Light, 0.5f),
			Cue(DeflectBetty, 1, 0.0f, FGameplayTag(), Shake::Light, 0.5f),
			Cue(DeflectBetty, 2, 0.0f, FGameplayTag(), Shake::Light, 0.5f),
			Cue(Swarm, 0, 0.0f, TerCameraTags::Profile_Execution_Swarm),
			Cue(DeflectBetty, 3, 0.0f, FGameplayTag(), Shake::Light, 0.5f),
			Cue(LeapPrepare, 0, 0.0f, TerCameraTags::Profile_Execution_LeapPrepare),
			Cue(DetonateRear, 0, 0.0f, FGameplayTag(), Shake::Heavy, 0.35f),
			Cue(Leap, 0, 0.0f, TerCameraTags::Profile_Execution_Finale),
			Cue(Finale, 0, 0.0f, FGameplayTag(), Shake::Heavy, 0.3f),
			Cue(Leap, 0, 0.0f, FGameplayTag(), Shake::None, 0.0f, true, true),
		};
	}
	// 머리 정면 원통 끝(정면에서 본 번호 순서: 윗줄 1·8·6·4, 아랫줄 5·3·7·2). 기준 포즈(BP 뷰포트 자세) 기준이며 뷰포트에서 옮길 수 있다.
	// PIE 정면 캡처를 역투영한 값에, 서 있는 자세보다 기준 포즈의 머리가 29cm 높은 만큼을 더했다.
	AttackWarningPoints = {
		FVector(141, 53, 215), FVector(141, -43, 183), FVector(141, 15, 183), FVector(141, -53, 215),
		FVector(141, 43, 183), FVector(141, -25, 215), FVector(141, -15, 183), FVector(141, 25, 215)};
	AbilitySystem = CreateDefaultSubobject<UTerAbilitySystemComponent>(TEXT("AbilitySystem"));
	Attributes = CreateDefaultSubobject<UTerEnemyAttributeSet>(TEXT("Attributes"));
	DamageReceiver = CreateDefaultSubobject<UTerMonsterDamageReceiverComponent>(TEXT("DamageReceiver"));
	SoundCatalogComponent = TerEnemyHitSound::CreateSoundCatalog(this);
	// 몸통 장갑은 일반 피격으로도 깎이지만 장갑 차감량에만 배율이 걸린다(체력 피해·장갑 감소율은 그대로).
	// 지뢰 착지 피해(최대 장갑의 33.4%)는 장갑 컴포넌트를 직접 호출하므로 이 배율을 받지 않는다. BP의 DamageReceiver에서 조절한다.
	DamageReceiver->bHitsConsumeArmor = true;
	DamageReceiver->HitArmorDamageMultiplier = 0.3f;
	Combat = CreateDefaultSubobject<UTerCombatComponent>(TEXT("Combat"));
	Poise = CreateDefaultSubobject<UTerAdaptivePoiseComponent>(TEXT("Poise"));
	Armor = CreateDefaultSubobject<UBossArmorComponent>(TEXT("Armor"));
	SpiderGroup = CreateDefaultSubobject<UTerSilkTrapAttackGroup>(TEXT("SpiderGroup"));
	BodyHurtbox = CreateDefaultSubobject<UAIHurtboxComponent>(TEXT("BodyHurtbox"));
	BodyHurtbox->SetupAttachment(GetMesh(), BodyLockOnBone);
	BodyHurtbox->InitBoxExtent(FVector(100, 100, 65));
	ExecutionBounds = CreateDefaultSubobject<UBoxComponent>(TEXT("ExecutionBounds"));
	ExecutionBounds->SetupAttachment(GetCapsuleComponent());
	ExecutionBounds->SetRelativeLocation(FVector(250, 0, -100));
	ExecutionBounds->InitBoxExtent(FVector(150, 150, 140));
	ExecutionBounds->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	ExecutionBounds->SetCollisionObjectType(TerObjectType::Interactable);
	ExecutionBounds->SetCollisionResponseToAllChannels(ECR_Ignore);
	ExecutionBounds->SetCollisionResponseToChannel(ECC_Pawn, ECR_Overlap);
	EmergencyLight = CreateDefaultSubobject<UPointLightComponent>(TEXT("EmergencyLight"));
	EmergencyLight->SetupAttachment(GetMesh(), BodyLockOnBone);
	EmergencyLight->SetRelativeLocation(FVector(0, 0, 120));
	EmergencyLight->SetLightColor(EmergencyLightColor);
	EmergencyLight->SetIntensity(0.0f);
	EmergencyLight->SetAttenuationRadius(EmergencyLightRadius);
	EmergencyLight->SetCastShadows(false);
	EmergencyLight->SetVisibility(false);
	ProceduralRig = CreateDefaultSubobject<UTerMuleControlRigComponent>(TEXT("ProceduralRig"));
	ProceduralRig->SetupAttachment(GetCapsuleComponent());
	ProceduralRig->SetRelativeTransform(GetMesh()->GetRelativeTransform());
	ProceduralRig->bDrawBones = false;
	ProceduralRig->bShowDebugDrawing = false;
	ProceduralRig->PrimaryComponentTick.bTickEvenWhenPaused = false;
	ProceduralRig->OnPreInitializeDelegate.AddUniqueDynamic(this, &ThisClass::MapRig);
	ProceduralRig->OnPreForwardsSolveDelegate.AddUniqueDynamic(this, &ThisClass::UpdateRigPresentation);
	ProceduralRig->OnPostForwardsSolveDelegate.AddUniqueDynamic(this, &ThisClass::CheckSweepContacts);
	ProceduralRig->AddTickPrerequisiteComponent(GetCharacterMovement());
	for (int32 Index = 0; Index < 4; ++Index)
	{
		UAIHurtboxComponent* Leg = CreateDefaultSubobject<UAIHurtboxComponent>(TerMulePrivate::HurtboxNames[Index]);
		Leg->SetupAttachment(GetMesh(), TerMulePrivate::LegBones[Index]);
		Leg->InitBoxExtent(FVector(48, 48, 55));
		LegHurtboxes.Add(Leg);
		if (Index >= 2) continue; // Only the front legs visually break when whole-body armor depletes.
		if (Index == 0)
		{
			FBossArmorEntryDefinition& Entry = Armor->ArmorEntries.AddDefaulted_GetRef();
			Entry.EntryId = TerMulePrivate::BodyArmorId;
			Entry.DisplayName = NSLOCTEXT("TerEnemy", "MuleArmor", "Armor");
			Entry.MaxArmor = 5000;
			Entry.MaxDamageReduction = 0.7f;
			// Empty HurtBoxes is the existing boss-armor system's whole-body armor mode.
			Entry.HUDLeaderSocketName = BodyLockOnBone;
		}
	}
}

UAbilitySystemComponent* ATerMuleCarrier::GetAbilitySystemComponent() const { return AbilitySystem; }

void ATerMuleCarrier::MapRig(UControlRigComponent* Component)
{
	Component->ClearMappedElements();
	Component->AddMappedCompleteSkeletalMesh(GetMesh());
}

void ATerMuleCarrier::BeginPlay()
{
	Super::BeginPlay();
	HitSoundDelegateHandle = DamageReceiver->OnCombatResolved.AddWeakLambda(this,
		[this](const FTerGameplayEffectContext& Context, const FTerCombatHitData& HitData, const FTerDamageResolution& Resolution)
		{
			TerEnemyHitSound::PlayResolved(this, Context, HitData, Resolution);
		});
	// The dash moves the capsule in actor tick. Solve planted feet against that same-frame transform.
	ProceduralRig->AddTickPrerequisiteActor(this);
	// The jump samples its clip in actor tick, while the normal rig prerequisite is suspended.
	GetMesh()->AddTickPrerequisiteActor(this);
	// 공격 그룹은 모체 사망 후에도 남은 거미들이 소유한다. 파괴되는 액터의 서브오브젝트 수명에 묶지 않는다.
	SpiderGroup = DuplicateObject<UTerSilkTrapAttackGroup>(SpiderGroup, GetWorld());
	AbilitySystem->InitAbilityActorInfo(this, this);
	AbilitySystem->SetLooseGameplayTagCount(TerCombatGameplayTags::Character_Type_Enemy_Elite, 1);
	AbilitySystem->SetNumericAttributeBase(UTerEnemyAttributeSet::GetMaxHealthAttribute(), FMath::Max(InitialHealth, 1.0f));
	AbilitySystem->SetNumericAttributeBase(UTerEnemyAttributeSet::GetHealthAttribute(), FMath::Max(InitialHealth, 1.0f));
	AbilitySystem->SetNumericAttributeBase(UTerEnemyAttributeSet::GetMaxPoiseAttribute(), 1000);
	AbilitySystem->SetNumericAttributeBase(UTerEnemyAttributeSet::GetPoiseAttribute(), 1000);
	Poise->InitializeWithAbilitySystem(AbilitySystem);
	Combat->SetFinishReactionWithoutMontage(true);
	Combat->InitializeWithAbilitySystem(AbilitySystem);
	DamageReceiver->InitializeWithAbilitySystem(AbilitySystem);
	TInlineComponentArray<UTerDamageVFXComponent*> DamageVFXComponents;
	GetComponents(DamageVFXComponents);
	for (UTerDamageVFXComponent* DamageVFX : DamageVFXComponents)
	{
		DamageVFX->Initialize(GetMesh());
		AbilitySystem->GetGameplayAttributeValueChangeDelegate(UTerEnemyAttributeSet::GetHealthAttribute())
			.AddWeakLambda(DamageVFX, [this, DamageVFX](const FOnAttributeChangeData& Change)
			{
				DamageVFX->ProcessHealthDamage(Change.OldValue, Change.NewValue, Attributes->GetMaxHealth(), nullptr);
			});
	}
	GetCharacterMovement()->MaxWalkSpeed = FollowSpeed;
	if (ProceduralRigClass)
	{
		ProceduralRig->SetControlRigAssetReference(FControlRigAssetStrongReference(ProceduralRigClass));
		ProceduralRig->Initialize();
		UpdateRigBrokenLegs();
	}
	for (TActorIterator<ATerSilkTrapSpider> It(GetWorld()); It; ++It) It->AddMuleToAvoid(this);
#if WITH_EDITOR
	StartPIEAutoLoop();
#endif
}

#if WITH_EDITOR
void ATerMuleCarrier::StartPIEAutoLoop()
{
	// Same as the Ter.Test.Mule*Loop console commands, without typing them on every PIE session.
	if (GetWorld()->WorldType != EWorldType::PIE) return;
	const FString Map = TerMulePrivate::CVarPIEAutoLoopMap.GetValueOnGameThread();
	if (!Map.IsEmpty() && UWorld::RemovePIEPrefix(GetWorld()->GetMapName()) != Map) return;
	const FString AutoLoop = TerMulePrivate::CVarPIEAutoLoop.GetValueOnGameThread();
	if (AutoLoop == TEXT("Homing"))
	{
		SetMeleeLoopForCheat(nullptr, true, TerMulePrivate::HomingLoopAttacks[0]);
		HomingLoopStep = 0;
		return;
	}
	const int64 Pattern = AutoLoop.IsEmpty() ? INDEX_NONE : StaticEnum<ETerMuleSlamPhase>()->GetValueByNameString(AutoLoop);
	if (Pattern != INDEX_NONE) SetMeleeLoopForCheat(nullptr, true, static_cast<ETerMuleSlamPhase>(Pattern));
}
#endif

void ATerMuleCarrier::GetSpiderAvoidanceContacts(TArray<FVector, TInlineAllocator<4>>& OutContacts) const
{
	OutContacts.Reset();
	if (bDestroyed || RigLeapTuck >= 0.0 || !ProceduralRig->GetControlRig()) return;
	for (int32 Index = 0; Index < 4; ++Index) OutContacts.Add(GetPosedFootContact(Index));
}

FVector ATerMuleCarrier::GetPosedFootContact(int32 Index) const
{
	static const FName SoleBones[] = {TEXT("Leg_FL_Lower01"), TEXT("Leg_FR_Lower01"), TEXT("Leg_BL_Lower01"), TEXT("Leg_BR_Lower01")};
	const bool bBroken = (BrokenLegMask & (1 << Index)) != 0;
	const FName Bone = bBroken ? TerMulePrivate::SteamBones[Index][1] : SoleBones[Index];
	const FVector RestContact = bBroken ? Ter::MuleRig::GetStumpContactRest(Index) : Ter::MuleRig::GetToeTipRest(Index);
	const FVector LocalContact = ProceduralRig->GetInitialBoneTransform(Bone).InverseTransformPosition(RestContact);
	return (bShowingJumpPose || bRestoreJumpRig) ? GetMesh()->GetSocketTransform(Bone).TransformPosition(LocalContact)
		: ProceduralRig->GetComponentTransform().TransformPosition(ProceduralRig->GetBoneTransform(Bone).TransformPosition(LocalContact));
}

void ATerMuleCarrier::UpdateRigBrokenLegs()
{
	if (UControlRig* Rig = ProceduralRig->GetControlRig())
	{
		static const FName MaskVariable(TEXT("CarrierBrokenLegMask"));
		Rig->SetPublicVariableValue<int32>(MaskVariable, BrokenLegMask);
	}
}

bool ATerMuleCarrier::IsBulldozerPhase() const
{
	return SlamPhase >= ETerMuleSlamPhase::BulldozerGather && SlamPhase <= ETerMuleSlamPhase::BulldozerPush;
}

void ATerMuleCarrier::UpdateRigPresentation(UControlRigComponent* Component)
{
	if (UControlRig* Rig = Component->GetControlRig())
	{
		const bool bResumeRig = bRestoreJumpRig;
		const bool bPlantedJumpExit = bResumeRig && GetMesh()->GetPosition() >= TerMulePrivate::JumpContactTime;
		if (bResumeRig)
		{
			if (bPlantedJumpExit)
			{
				// Seed the gait from the displayed soles before switching the mesh back to the rig.
				static const FName Controls[] = {TEXT("CTRL_Foot_FL"), TEXT("CTRL_Foot_FR"), TEXT("CTRL_Foot_BL"), TEXT("CTRL_Foot_BR")};
				URigHierarchy* Hierarchy = Rig->GetHierarchy();
				const FTransform& ToWorld = Component->GetComponentTransform();
				Ter::MuleRig::SeedJumpLegs(*Hierarchy, *GetMesh());
				// The ground rig adds the floor offset after gait. Remove the supporting plane once
				// from the already grounded clip contacts and pelvis before handing them to gait.
				const FFindFloorResult& Floor = GetCharacterMovement()->CurrentFloor;
				const FVector Normal = Floor.HitResult.ImpactNormal;
				const FVector RigUp = ToWorld.TransformVector(FVector::UpVector);
				auto GroundOffset = [&](const FVector& Local)
				{
					const double AlongUp = FVector::DotProduct(Normal, RigUp);
					if (!Floor.IsWalkableFloor() || AlongUp <= UE_SMALL_NUMBER) return 0.0;
					const FVector Base = ToWorld.TransformPosition(FVector(Local.X, Local.Y, 0.0));
					return FVector::DotProduct(Floor.HitResult.ImpactPoint - Base, Normal) / AlongUp;
				};
				for (int32 Index = 0; Index < UE_ARRAY_COUNT(Controls); ++Index)
				{
					const FRigElementKey Key(Controls[Index], ERigElementType::Control);
					FTransform Contact = Hierarchy->GetGlobalTransform(Key);
					FVector Tip = ToWorld.InverseTransformPosition(GetPosedFootContact(Index));
					Tip.Z -= GroundOffset(Tip);
					Contact.SetLocation(Tip);
					Hierarchy->SetGlobalTransform(Key, Contact);
				}
				static const FName Pelvis(TEXT("Body_008"));
				const FTransform Landed = GetMesh()->GetSocketTransform(Pelvis).GetRelativeTransform(ToWorld);
				const FTransform Rest = Component->GetInitialBoneTransform(Pelvis);
				FVector BodyOffset = Landed.GetLocation() - Rest.GetLocation();
				BodyOffset.Z -= GroundOffset(Landed.GetLocation());
				JumpExitBody = FTransform(Landed.GetRotation() * Rest.GetRotation().Inverse(), BodyOffset);
				JumpBodyReturnRemaining = FRigUnit_MuleGait::JumpReturnCycle;
			}
			// Keep the clip visible until this solve can publish its replacement.
			GetMesh()->SetAnimationMode(EAnimationMode::AnimationBlueprint);
			bRestoreJumpRig = false;
		}
		static const FName PoseVariable(TEXT("CarrierBodyPresentation"));
		FTransform RigBody = BodyPresentation;
		if (JumpBodyReturnRemaining > 0.0)
		{
			RigBody.Blend(BodyPresentation, JumpExitBody,
				FMath::SmoothStep(0.0, FRigUnit_MuleGait::JumpReturnCycle, JumpBodyReturnRemaining));
			JumpBodyReturnRemaining = FMath::Max(0.0, JumpBodyReturnRemaining - Rig->GetDeltaTime());
		}
		Rig->SetPublicVariableValue<FTransform>(PoseVariable, RigBody);
		static const FName WakeVariable(TEXT("CarrierWakeProgress"));
		Rig->SetPublicVariableValue<double>(WakeVariable, WakeProgress);
		static const FName DownedVariable(TEXT("CarrierDownedTime"));
		Rig->SetPublicVariableValue<double>(DownedVariable, RigDownedTime);
		static const FName LeapVariable(TEXT("CarrierLeapTuck"));
		Rig->SetPublicVariableValue<double>(LeapVariable,
			bPlantedJumpExit ? FRigUnit_MuleGait::BakedJumpReturn :
			SlamPhase == ETerMuleSlamPhase::Crouch ? FRigUnit_MuleGait::JumpBrace : RigLeapTuck);
		static const FName JumpLandingVariable(TEXT("CarrierJumpLandingTime"));
		double JumpLandingTime = -1.0;
		if (SlamPhase == ETerMuleSlamPhase::Air)
		{
			const double TimeToLand = FMath::Max(SlamAirTime, 0.2f) - SlamElapsed;
			if (TimeToLand <= 0.16) JumpLandingTime = -TimeToLand;
		}
		else if (SlamPhase == ETerMuleSlamPhase::Recover)
			JumpLandingTime = SlamElapsed;
		Rig->SetPublicVariableValue<double>(JumpLandingVariable, JumpLandingTime);
		static const FName FrontLiftVariable(TEXT("CarrierFrontLift"));
		Rig->SetPublicVariableValue<double>(FrontLiftVariable, RigFrontLift);
		static const FName StompClosureVariable(TEXT("CarrierStompClosure"));
		// The gait wire carries legacy closure above zero and the independent heavy plant clock at or below -1.
		Rig->SetPublicVariableValue<double>(StompClosureVariable, SlamPhase == ETerMuleSlamPhase::HeavyPlant
			? -1.0 - Ter::MuleRig::HeavyPlant::LegPoseTime(Ter::MuleRig::HeavyPlant::MotionTime(SlamElapsed)) : RigStompClosure);
		static const FName BulldozerVariable(TEXT("CarrierBulldozerPose"));
		Rig->SetPublicVariableValue<FVector>(BulldozerVariable, RigBulldozerPose);
		static const FName KickOffset(TEXT("CarrierRearKickOffset"));
		Rig->SetPublicVariableValue<FVector>(KickOffset, RearKickOffset);
		static const FName ComboTime(TEXT("CarrierComboStompTime"));
		Rig->SetPublicVariableValue<double>(ComboTime, SlamPhase == ETerMuleSlamPhase::ComboStomp ? SlamElapsed : -1.0);
		static const FName SweepTime(TEXT("CarrierStompSweepTime"));
		const bool bSweeping = SlamPhase == ETerMuleSlamPhase::StompSweep;
		Rig->SetPublicVariableValue<double>(SweepTime, bSweeping ? SlamElapsed : -1.0);
		static const FName ResetGaitVariable(TEXT("CarrierBulldozerActive"));
		Rig->SetPublicVariableValue<bool>(ResetGaitVariable, bResumeRig || bResetGaitOnLoopReturn || IsBulldozerPhase()
			|| (bSweeping && SlamElapsed >= Ter::MuleRig::Sweep::Launch));
		bResetGaitOnLoopReturn = false;
		// 공중에서는 지면 IK가 발과 몸을 땅으로 끌어내리지 않게 끈다.
		static const FName GroundTraceVariable(TEXT("ShouldDoIKTrace"));
		Rig->SetPublicVariableValue<bool>(GroundTraceVariable, (RigLeapTuck < 0.0 || RigStompClosure > 0.0)
			&& RigBulldozerPose.X <= 0.0 && RigBulldozerPose.Y <= 0.0);
	}
}

void ATerMuleCarrier::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (SteamVoice.IsValid()) SteamVoice->Stop();
	bEndingPlay = true;
	GetWorldTimerManager().ClearTimer(DeathEffectsTimer);
	const TArray<TWeakObjectPtr<UNiagaraComponent>> RemainingEffects = MuleEffects.Array();
	for (const auto& Weak : RemainingEffects)
	{
		if (UNiagaraComponent* Effect = Weak.Get())
		{
			Effect->OnSystemFinished.RemoveDynamic(this, &ATerMuleCarrier::OnMuleEffectFinished);
			if (Effect->PoolingMethod == ENCPoolMethod::None) Effect->SetAutoDestroy(true);
			Effect->Deactivate();
		}
	}
	MuleEffects.Reset();
	DamageReceiver->OnCombatResolved.Remove(HitSoundDelegateHandle);
	HitSoundDelegateHandle.Reset();
	GetWorldTimerManager().ClearTimer(JointStopTimer);
	DiveCollider->EndDive(*this);
	FinishBulldozerSoil();
	GetWorldTimerManager().ClearTimer(FirstMineImpactTimer);
	// 사후 연쇄 폭발이 끝나기 전에 사라지면 남은 지뢰를 바로 터뜨린다(남겨 두지 않는다).
	GetWorldTimerManager().ClearTimer(CorpseMineTimer);
	if (EndPlayReason == EEndPlayReason::Destroyed)
		for (const TWeakObjectPtr<ATerSilkTrap>& Mine : CorpseMinesToDetonate)
			if (Mine.IsValid() && Mine->GetTrapState() != ETerSilkTrapState::Dead) Mine->DetonateForCheat();
	CorpseMinesToDetonate.Reset();
	StopArmorSpiderDeployment();
	// 살아 있는 모체가 지워지면(리스폰 때 스포너가 새로 만든다) 자기가 깐 베티·지뢰·거미도 함께 지운다.
	// 죽은 모체는 사망 때 지뢰를 이미 터뜨렸고, 남은 거미는 모체 사후에도 살아 있는 것이 의도다.
	// AI 빙의가 Owner를 컨트롤러로 바꾸므로 스폰 때 지정한 Instigator로 고른다.
	if (EndPlayReason == EEndPlayReason::Destroyed && HasAuthority() && !bDestroyed)
		for (TActorIterator<ATerSilkTrap> It(GetWorld()); It; ++It)
			if (It->GetInstigator() == this) It->Destroy();
	// 싸우다 부서진 장갑 파편(레벨에 남는 연출 액터)도 지운다. 파편은 연출이라 권한과 무관하게 생긴 쪽에서 지운다.
	if (EndPlayReason == EEndPlayReason::Destroyed && !bDestroyed)
		for (TActorIterator<AStaticMeshActor> It(GetWorld()); It; ++It)
			if (It->GetOwner() == this) It->Destroy();
	StopNavigationFollow();
	StopAttackWarning();
	DamageReceiver->UninitializeFromAbilitySystem();
	Combat->UninitializeFromAbilitySystem();
	Poise->UninitializeFromAbilitySystem();
	Super::EndPlay(EndPlayReason);
}

FVector ATerMuleCarrier::GetDefaultLockOnPivotLocation() const
{
	return GetMesh()->GetSocketLocation(BodyLockOnBone);
}

bool ATerMuleCarrier::TryGetLockOnLocation(FVector& OutLocation) const
{
	if (bDestroyed) return false;
	OutLocation = GetDefaultLockOnPivotLocation();
	return true;
}

bool ATerMuleCarrier::TryGetLockOnPointLocation(const FName PointId, FVector& OutLocation) const
{
	if (bDestroyed || PointId.IsNone()) return false;
	for (const FTerLockOnPointDefinition& Point : LockOnPoints)
	{
		if (Point.PointId != PointId) continue;
		FBossArmorEntryState State;
		if (!Armor->GetArmorEntryState(Point.ArmorEntryId, State) || !State.bValid || State.CurrentArmor <= 0
			|| !GetMesh()->DoesSocketExist(Point.SocketOrBoneName)) return false;
		OutLocation = GetMesh()->GetSocketLocation(Point.SocketOrBoneName);
		return true;
	}
	return false;
}

int32 ATerMuleCarrier::ResolveAttackAimLeg(const AActor* Attacker, FVector* OutLocation) const
{
	if (!Attacker || bDestroyed || bDowned) return INDEX_NONE;
	const FName Sockets[] = {AttackAimLeftLegSocket, AttackAimRightLegSocket};
	FVector Points[2];
	double Distances[2];
	bool bUsable[2] = {false, false};
	for (int32 Leg = 0; Leg < 2; ++Leg)
	{
		if ((BrokenLegMask & (1 << Leg)) || Sockets[Leg].IsNone() || !GetMesh()->DoesSocketExist(Sockets[Leg])) continue;
		Points[Leg] = GetMesh()->GetSocketTransform(Sockets[Leg]).TransformPosition(AttackAimLegOffset);
		Distances[Leg] = FVector::Dist2D(Attacker->GetActorLocation(), Points[Leg]);
		bUsable[Leg] = true;
	}
	int32 Leg = INDEX_NONE;
	if (bUsable[0] && bUsable[1])
	{
		Leg = Distances[0] <= Distances[1] ? 0 : 1;
		// Keep the committed leg until the other one is clearly closer.
		if (AttackAimLeg != INDEX_NONE && Leg != AttackAimLeg
			&& Distances[AttackAimLeg] - Distances[Leg] < AttackAimLegSwitchMargin) Leg = AttackAimLeg;
	}
	else if (bUsable[0] || bUsable[1]) Leg = bUsable[0] ? 0 : 1;
	// A front leg within the attacker's attack reach (the player's aim-assist search distance, measured the same way) is
	// aimed even when the body is nearer, e.g. hugging the chest or flank.
	double Reach = -1.0;
	if (const ACharacter* Character = Cast<ACharacter>(Attacker))
		if (const UTerCharacterMovementComponent* Movement = Cast<UTerCharacterMovementComponent>(Character->GetCharacterMovement()))
			Reach = Movement->GetLocomotionData()->AttackAimAssistSearchDistance + Character->GetCapsuleComponent()->GetScaledCapsuleRadius();
	// Otherwise, from behind or the far side the body is much nearer than any front leg: keep aiming at the body.
	if (Leg != INDEX_NONE && Distances[Leg] > Reach && Distances[Leg] > FVector::Dist2D(Attacker->GetActorLocation(), GetActorLocation())
		- GetCapsuleComponent()->GetScaledCapsuleRadius() + AttackAimLegBodyMargin) Leg = INDEX_NONE;
	if (Leg != INDEX_NONE && OutLocation) *OutLocation = Points[Leg];
	return Leg;
}

bool ATerMuleCarrier::TryGetAttackAimLocation(const AActor* Attacker, FVector& OutLocation) const
{
	return ResolveAttackAimLeg(Attacker, &OutLocation) != INDEX_NONE;
}

void ATerMuleCarrier::CommitAttackAim(const AActor* Attacker)
{
	AttackAimLeg = ResolveAttackAimLeg(Attacker);
}

UTerTargetInfoViewModel* ATerMuleCarrier::CreateTargetInfoViewModel(UObject* Outer)
{
	UTerTargetInfoViewModel* VM = NewObject<UTerTargetInfoViewModel>(Outer);
	VM->Initialize(this, Armor, NSLOCTEXT("TerEnemy", "MuleCarrier", "MULE"), {GetMesh()});
	return VM;
}

bool ATerMuleCarrier::ReceiveCombatHit(const FTerCombatHitRequest& Request)
{
	// 처형 연출 중에는 다른 피해로 죽어 연출이 끊기지 않는다.
	if (bDestroyed || bExecutionActive) return false;
	if (HasAuthority() && EscapeDeadline >= 0.0 && AdvanceEscapeClock())
	{
		DestroyMule();
		return false;
	}
	// 처형할 수 있을 때 점프 공격이 맞으면 피해 대신 처형으로 들어간다. 공격 판정 처리 중에 공격 어빌리티가 끊기지 않게
	// 다음 틱에 시작하고, 그때까지 오는 타격은 피해 없이 받는다.
	if (PendingJumpExecutor.IsValid()) return true;
	if (HasAuthority() && IsInExecutionWindow(true))
	{
		const FGameplayEffectContextHandle& HitContext = Request.DamageSpec.IsValid() ? Request.DamageSpec.Data->GetContext() : Request.ArmorHitContext;
		const FTerGameplayEffectContext* TerContext = FTerGameplayEffectContext::Extract(HitContext);
		const FTerCombatHitData* HitData = TerContext ? TerContext->GetCombatHitData() : nullptr;
		const UAbilitySystemComponent* SourceASC = TerContext ? TerContext->GetOriginalInstigatorAbilitySystemComponent() : nullptr;
		ATerCharacter* Jumper = SourceASC ? Cast<ATerCharacter>(SourceASC->GetAvatarActor()) : nullptr;
		if (HitData && Jumper && IsJumpAttackHitId(HitData->GetHitId()))
		{
			PendingJumpExecutor = Jumper;
			GetWorldTimerManager().SetTimerForNextTick(this, &ThisClass::StartPendingJumpExecution);
			return true;
		}
	}
	// 장갑이 남아 있으면 장갑 양과 상관없이 HP 피해를 같은 비율로 줄인다. 공용 장갑의 비례 감소는 이 피격 동안만 끄고,
	// 허트박스 배율로 HP 피해를 줄인다. 허트박스 배율은 장갑 차감량에도 곱해지므로 장갑 피해 배수를 그만큼 나눠 차감량은 그대로 둔다.
	const float HealthScale = HasArmorLeft() ? FMath::Clamp(ArmoredHealthDamageMultiplier, 0.01f, 1.0f) : 1.0f;
	float NoBodyArmorEntry = 0.0f;
	FBossArmorEntryDefinition* BodyArmorEntry = Armor->ArmorEntries.FindByPredicate([](const FBossArmorEntryDefinition& Entry)
	{
		return Entry.EntryId == TerMulePrivate::BodyArmorId;
	});
	bool bHandled;
	{
		TGuardValue<float> NoProportionalReduction(BodyArmorEntry ? BodyArmorEntry->MaxDamageReduction : NoBodyArmorEntry, 0.0f);
		TGuardValue<float> SameArmorLoss(DamageReceiver->HitArmorDamageMultiplier, DamageReceiver->HitArmorDamageMultiplier / HealthScale);
		DamageReceiver->SetHurtBoxDamageMultiplier(BodyHurtbox, HealthScale);
		for (const UAIHurtboxComponent* Leg : LegHurtboxes) DamageReceiver->SetHurtBoxDamageMultiplier(Leg, HealthScale);
		bHandled = DamageReceiver->ReceiveCombatHit(Request);
		// 이 배율은 뮬 피격 처리에만 쓴다(다른 곳에서는 뮬 허트박스에 배율을 두지 않는다).
		DamageReceiver->SetHurtBoxDamageMultiplier(BodyHurtbox, 1.0f);
		for (const UAIHurtboxComponent* Leg : LegHurtboxes) DamageReceiver->SetHurtBoxDamageMultiplier(Leg, 1.0f);
	}
	if (bHandled)
	{
		const FHitResult* Hit = Request.DamageSpec.IsValid() ? Request.DamageSpec.Data->GetContext().GetHitResult()
			: Request.ArmorHitContext.GetHitResult();
		BeginEngagement();
		CheckBrokenLegs(Hit);
		if (Attributes->GetHealth() <= 0)
		{
			const FGameplayEffectContextHandle& Context = Request.DamageSpec.IsValid() ? Request.DamageSpec.Data->GetContext() : Request.ArmorHitContext;
			const FTerGameplayEffectContext* TerContext = FTerGameplayEffectContext::Extract(Context);
			const UAbilitySystemComponent* SourceASC = Context.GetOriginalInstigatorAbilitySystemComponent();
			const APawn* InstigatorPawn = SourceASC ? Cast<APawn>(SourceASC->GetAvatarActor()) : Cast<APawn>(Context.GetInstigator());
			const bool bPlayerHit = (TerContext && TerContext->GetCombatHitData()
				&& TerContext->GetCombatHitData()->GetAttackSource() == TerCombatGameplayTags::AttackSource_Player)
				|| (InstigatorPawn && InstigatorPawn->IsPlayerControlled());
			DestroyMule(false, bPlayerHit);
		}
	}
	return bHandled;
}

void ATerMuleCarrier::ReceiveTrapExplosion(const FVector& Location, const float Radius, const float Damage,
	UAbilitySystemComponent* SourceASC, ATerSilkTrap* SourceTrap)
{
	if (bDestroyed || bExecutionActive || !HasAuthority() || !SourceASC || !SourceTrap) return;
	int32 NearestLeg = INDEX_NONE;
	FVector NearestPoint = FVector::ZeroVector;
	double NearestDistance = FMath::Square(FMath::Min(FMath::Max(Radius, 0.0f), 90.0f));
	for (int32 Index = 0; Index < 2; ++Index)
	{
		UAIHurtboxComponent* Leg = LegHurtboxes[Index];
		if (BrokenLegs.Contains(TerMulePrivate::LegIds[Index])) continue;
		// Box collision is an overlap shape; use its oriented box rather than GetClosestPointOnCollision's physics-body fallback.
		const FVector Local = Leg->GetComponentTransform().InverseTransformPosition(Location);
		const FVector ClosestLocal = Local.BoundToBox(-Leg->GetUnscaledBoxExtent(), Leg->GetUnscaledBoxExtent());
		const FVector Closest = Leg->GetComponentTransform().TransformPosition(ClosestLocal);
		const double Distance = FVector::DistSquared(Closest, Location);
		if (Distance > NearestDistance || (Distance == NearestDistance && NearestLeg != INDEX_NONE)) continue;
		NearestLeg = Index;
		NearestPoint = Closest;
		NearestDistance = Distance;
	}
	if (NearestLeg == INDEX_NONE) return;
	// 베티가 부딪혀 터지면 장갑도 깎는다. 다른 트랩의 반사 폭발은 HP만 깎는다.
	const bool bBetty = SourceTrap && SourceTrap->IsA<ATerSilkTrapBouncingBetty>();
	ApplyTrapImpact(Location, NearestPoint, Damage, NearestLeg, SourceASC, SourceTrap, bBetty);
}

void ATerMuleCarrier::ApplyTrapImpact(const FVector& Origin, const FVector& HitPoint, const float Damage, const int32 ContactLeg,
	UAbilitySystemComponent* SourceASC, ATerSilkTrap* SourceTrap, const bool bBreakArmor)
{
	if (bDestroyed || bExecutionActive || !HasAuthority()) return;
	if (SourceASC && SourceTrap)
	{
		FTerCombatHitDispatchParams Hit;
		Hit.SourceAbilitySystem = SourceASC;
		Hit.SourceObject = SourceTrap;
		Hit.Target = this;
		// 베티 충돌은 뮬 전용 피해를 쓴다(워커 등은 베티 쪽 값을 그대로 받는다).
		Hit.FixedDamage = FMath::Max(bBreakArmor ? BettyImpactDamage : Damage, 0.0f);
		Hit.HitId = TEXT("SilkTrapReflectedExplosion");
		Hit.AttackSource = TerCombatGameplayTags::AttackSource_Player;
		const FVector Direction = (HitPoint - Origin).GetSafeNormal();
		Hit.AttackDirection = Direction.IsNearlyZero() ? (GetActorLocation() - Origin).GetSafeNormal2D() : Direction;
		Hit.HitResult.HitObjectHandle = FActorInstanceHandle(this);
		Hit.HitResult.Component = BodyHurtbox;
		Hit.HitResult.Location = Hit.HitResult.ImpactPoint = HitPoint;
		Hit.HitResult.TraceStart = Origin;
		Hit.HitResult.TraceEnd = HitPoint;
		// HP damage is reduced by the armor left before this impact; the hit itself never breaks armor.
		TGuardValue<float> NoArmorBreak(DamageReceiver->HitArmorDamageMultiplier, 0.0f);
		FTerCombatHitDispatcher::Dispatch(Hit);
	}
	if (bBreakArmor) ApplyMineLandingDamage(ContactLeg);
}

void ATerMuleCarrier::ApplyMineLandingDamage(const int32 ContactLeg)
{
	if (bDestroyed || !HasAuthority()) return;
	const int32 BrokenBefore = BrokenLegMask;
	FBossArmorEntryState State;
	if (!Armor->GetArmorEntryState(TerMulePrivate::BodyArmorId, State) || !State.bValid || State.CurrentArmor <= 0) return;
	if (!bFirstMineImpactRecorded)
	{
		bFirstMineImpactRecorded = true;
		if (LegBreakFX && GetNetMode() != NM_DedicatedServer)
		{
			const FName Bone = TerMulePrivate::LegBones[FMath::Clamp(ContactLeg, 0, 3)];
			GetWorldTimerManager().SetTimer(FirstMineImpactTimer, FTimerDelegate::CreateWeakLambda(this, [this, Bone]
			{
				if (!bDestroyed && !bExecutionActive)
					SpawnExecutionFX(LegBreakFX, GetMesh()->GetSocketLocation(Bone), 0.42f);
			}), 0.2f, false);
		}
	}
	Armor->ResolveArmorHit(LegHurtboxes[0], State.MaxArmor * 0.334f);
	CheckBrokenLegs(nullptr);
	// 첫 경고와 장갑이 떨어지는 두 번째 착지 모두 따가운 걸 밟은 듯 두 앞발을 들었다가 내려놓는다.
	// 부러지는 착지는 앞발을 들고 휘청이는 그로기가 맡는다.
	if (BrokenLegMask == BrokenBefore && !bDowned && !bDestroyed)
		LegDamageFlinchElapsed = 0.0f;
}

void ATerMuleCarrier::BreakFrontLegForCheat(const int32 LegIndex)
{
	if (bDestroyed || !HasAuthority() || LegIndex < 0 || LegIndex > 1 || GetBrokenLegCount() == 2) return;
	FBossArmorEntryState State;
	if (Armor->GetArmorEntryState(TerMulePrivate::BodyArmorId, State)) Armor->ResolveArmorHit(LegHurtboxes[LegIndex], State.MaxArmor);
	CheckBrokenLegs(nullptr);
	ApplyArmorBreakCheatHealth();
}

void ATerMuleCarrier::BreakFrontLegArmorForCheat()
{
	if (bDestroyed || !HasAuthority() || GetBrokenLegCount() == 2) return;
	ApplyMineLandingDamage();
	ApplyMineLandingDamage();
	ApplyMineLandingDamage();
	ApplyArmorBreakCheatHealth();
}

void ATerMuleCarrier::ApplyArmorBreakCheatHealth()
{
	const float TargetHealth = Attributes->GetMaxHealth() * 0.4f;
	if (GetBrokenLegCount() == 2 && Attributes->GetHealth() > TargetHealth)
		AbilitySystem->SetNumericAttributeBase(UTerEnemyAttributeSet::GetHealthAttribute(), TargetHealth);
}

void ATerMuleCarrier::KillForCheat()
{
	// 처형 중에는 처형 어빌리티가 끝을 맡는다(여기서 죽이면 피날레에 닿지 못한다).
	if (bDestroyed || bExecutionActive || !HasAuthority()) return;
	DestroyMule(false, true);
}

void ATerMuleCarrier::CheckBrokenLegs(const FHitResult* Hit)
{
	bool bChanged = false;
	bool bArmorShed = false;
	for (int32 Index = 0; Index < 2; ++Index)
	{
		const FName Id = TerMulePrivate::LegIds[Index];
		FBossArmorEntryState State;
		if (BrokenLegs.Contains(Id) || !Armor->GetArmorEntryState(TerMulePrivate::BodyArmorId, State) || !State.bValid) continue;
		if (State.CurrentArmor <= State.MaxArmor * 0.666f + 0.01f) WarningLegMask |= 1 << Index;
		// 공유 장갑의 두 번째 단계에서 양쪽 장갑 파츠가 탈락한다.
		if (!(DamagedLegMask & (1 << Index)) && State.CurrentArmor <= State.MaxArmor * 0.332f + 0.01f)
		{
			bArmorShed = true;
			DamagedLegMask |= 1 << Index;
			PresentLegBreak(Index, Hit, true);
			const auto& DamageDebris = GetClass()->GetDefaultObject<ThisClass>()->LegDamageDebris;
			const FTerMuleLegDebris* Damaged = DamageDebris.FindByPredicate([Id](const FTerMuleLegDebris& Entry) { return Entry.EntryId == Id; });
			if (Damaged && Damaged->HiddenMaterialSlot != INDEX_NONE)
				GetMesh()->ShowMaterialSection(Damaged->HiddenMaterialSlot, 0, false, 0);
		}
		if (State.CurrentArmor > 0) continue;
		BrokenLegs.Add(Id);
		bChanged = true;
		BrokenLegMask |= 1 << Index;
		PresentLegBreak(Index, Hit);
		// 부서진 다리는 남은 윗부분(그루터기)으로 판정을 옮긴다. 장갑은 이미 0이라 이후로는 HP만 깎인다.
		const FName Stump = Index == 0 ? StumpBoneFL : StumpBoneFR;
		if (GetMesh()->DoesSocketExist(Stump))
			LegHurtboxes[Index]->AttachToComponent(GetMesh(), FAttachmentTransformRules::SnapToTargetNotIncludingScale, Stump);
		else LegHurtboxes[Index]->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		// This is class-authored data; old placed actors may still serialize a previous bake.
		const auto& ConfiguredDebris = GetClass()->GetDefaultObject<ThisClass>()->LegDebris;
		const FTerMuleLegDebris* Part = ConfiguredDebris.FindByPredicate([Id](const FTerMuleLegDebris& Entry) { return Entry.EntryId == Id; });
		if (Part && Part->HiddenMaterialSlot != INDEX_NONE)
			GetMesh()->ShowMaterialSection(Part->HiddenMaterialSlot, 0, false, 0);
		else GetMesh()->HideBoneByName(TerMulePrivate::LegBones[Index], PBO_None);
		OnLegArmorBroken(Id);
	}
	if (bArmorShed && !bChanged && !bDowned && !bDestroyed)
	{
		LegDamageFlinchElapsed = 0.0f;
		if (SpiderClass)
		{
			ArmorSpidersRemaining = UE_ARRAY_COUNT(TerMulePrivate::ArmorSpiderMounts);
			ArmorSpiderDelay = 0.12f;
			DeploymentPhase = ETerMuleDeploymentPhase::Idle;
			PendingMineLandings.Reset();
			bQueueSpiders = false;
			bWaitingForWaveEnd = HasLiveTraps();
			NextDeploymentTime = GetWorld()->GetTimeSeconds() + FMath::Max(DeploymentCooldown, 0.1f);
			SeatArmorSpiders();
		}
	}
	if (bChanged) UpdateRigBrokenLegs();
	if ((BrokenLegMask & 3) == 3) EnterDownedState();
}

void ATerMuleCarrier::EnterDownedState()
{
	if (bCollapsedOnce || bDowned || bDestroyed) return;
	StopArmorSpiderDeployment();
	// 공중에서는 착지한 뒤에 엎드린다. 웅크리거나 착지 회복 중이면 내려찍기를 그만둔다.
	if (SlamPhase == ETerMuleSlamPhase::Air)
	{
		bSlamPendingDown = true;
		return;
	}
	CancelSlam();
	LegDamageFlinchElapsed = -1.0f;
	bCollapsedOnce = true;
	bDowned = true;
	DownedElapsed = 0.0f;
	// 먼저 앞다리를 들고 휘청인 뒤(RearDuration) 엎드린다. 그동안 리그는 아직 엎드리지 않는다.
	RigDownedTime = RearDuration > 0.0f ? -1.0 : 0.0;
	WakeProgress = 1.0f;
	WakeElapsed = FMath::Max(WakeElapsed, RiseDuration);
	BodyAimYaw = 0.0f;
	LegBreakReactionElapsed = 1.2f;
	bTurningWithLegs = false;
	DeploymentPhase = ETerMuleDeploymentPhase::Idle;
	PendingMineLandings.Reset();
	bQueueSpiders = false;
	StopNavigationFollow();
	GetCharacterMovement()->DisableMovement();
	ExecutionBounds->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	OnMuleDowned();
}

bool ATerMuleCarrier::IsInExecutionWindow(const bool bJumpEntry) const
{
	// 상호작용 키·점프 공격·처형 어빌리티 시작 확인이 모두 이 창을 거친다.
	if (!bExecutionEnabled || bDestroyed || bExecutionActive
		|| (EscapeDeadline >= 0.0 && GetWorld()->GetTimeSeconds() >= EscapeDeadline)) return false;
	// 그로기에서 다시 일어난 뒤(두 앞다리 없이 선 상태)에도 처형할 수 있다.
	if (!bDowned) return bCollapsedOnce && (BrokenLegMask & 3) == 3;
	// 점프 공격은 엎드리기 시작하자마자, F는 다 엎드린 뒤(1.1초)부터. 다시 일어나는 중에도 된다.
	return bRecovering || DownedElapsed - RearDuration >= (bJumpEntry ? 0.0f : 1.1f);
}

bool ATerMuleCarrier::IsJumpAttackHitId(const FName HitId)
{
	return HitId != NAME_None && (HitId == TerItemTags::Equipment_Katana_JumpAttack.GetTag().GetTagName()
		|| HitId == TerItemTags::Equipment_Katana_JumpAttack2.GetTag().GetTagName()
		|| HitId == TerItemTags::Equipment_GreatSword_JumpStrongAttack.GetTag().GetTagName());
}

void ATerMuleCarrier::StartPendingJumpExecution()
{
	ATerCharacter* Character = PendingJumpExecutor.Get();
	PendingJumpExecutor.Reset();
	if (!IsValid(Character) || !HasAuthority() || !IsInExecutionWindow(true)) return;
	JumpExecutionCharacter = Character;
	UTerGameplayAbility_Execution::Start(Character, this);
	JumpExecutionCharacter.Reset();
}

void ATerMuleCarrier::PrepareExecutionCollapse()
{
	if (bDowned && !bRecovering) return;
	ExecutionBlendFrom = BodyPresentation;
	ExecutionBlendElapsed = 0.0f;
	if (bRecovering)
	{
		// 일어나던 만큼 리그의 엎드림 시각을 되짚어(일어날 때 1.6에서 0으로 감는다) 발이 그 자리에서 다시 눕는다.
		const float A = FMath::SmoothStep(0.0f, 1.0f, FMath::Clamp(RecoverElapsed / FMath::Max(RecoverDuration, 0.2f), 0.0f, 1.0f));
		bRecovering = false;
		DownedElapsed = FMath::Max(RearDuration, 0.0f) + 1.6f * (1.0f - A);
		return;
	}
	// 다시 선 상태: 하던 공격·배치를 멈추고 그 자리에서 엎드리기 시작한다.
	CancelSlam();
	LegDamageFlinchElapsed = -1.0f;
	DeploymentPhase = ETerMuleDeploymentPhase::Idle;
	PendingMineLandings.Reset();
	bQueueSpiders = false;
	bTurningWithLegs = false;
	BodyAimYaw = 0.0f;
	StopNavigationFollow();
	GetCharacterMovement()->DisableMovement();
	bDowned = true;
	DownedElapsed = FMath::Max(RearDuration, 0.0f);
	RigDownedTime = 0.0;
}

bool ATerMuleCarrier::CanInteract_Implementation(const ATerCharacter* Interactor) const
{
	// 처형: 다 엎드린 뒤(1.1초)부터 일어나는 중, 다시 선 뒤까지 정면에서.
	if (!IsValid(Interactor) || !IsInExecutionWindow(false)) return false;
	const FVector Local = GetActorTransform().InverseTransformPosition(Interactor->GetActorLocation());
	return Local.X >= 150.0 && Local.X <= 480.0 && FMath::Abs(Local.Y) <= 160.0 && FMath::Abs(Local.Z) <= 220.0;
}

void ATerMuleCarrier::GetInteractionOptions_Implementation(const ATerCharacter* Interactor, TArray<FTerInteractionOption>& OutOptions) const
{
	OutOptions.Reset();
	if (!ITerInteractable::Execute_CanInteract(const_cast<ThisClass*>(this), Interactor)) return;
	FTerInteractionOption& Option = OutOptions.AddDefaulted_GetRef();
	Option.Target = const_cast<ThisClass*>(this);
	Option.StableId = TEXT("MuleExecute");
	Option.Prompt = NSLOCTEXT("TerEnemy", "MuleExecute", "처형");
}

bool ATerMuleCarrier::ExecuteInteractionOption_Implementation(ATerCharacter* Interactor, const FTerInteractionOption& Option)
{
	if (!HasAuthority() || Option.Target != this || Option.StableId != TEXT("MuleExecute")
		|| !ITerInteractable::Execute_CanInteract(this, Interactor)) return false;
	return UTerGameplayAbility_Execution::Start(Interactor, this);
}

bool ATerMuleCarrier::CanBeExecuted(const AActor* Executor) const
{
	const ATerCharacter* Character = Cast<ATerCharacter>(Executor);
	// 점프 공격으로 시작하는 처형은 정면 자리·F 조건 없이 받는다.
	return HasAuthority() && Character && ((Character == JumpExecutionCharacter.Get() && IsInExecutionWindow(true))
		|| ITerInteractable::Execute_CanInteract(const_cast<ThisClass*>(this), Character));
}

void ATerMuleCarrier::BeginExecution(AActor* Executor)
{
	if (EscapeDeadline >= 0.0 && AdvanceEscapeClock())
	{
		DestroyMule();
		return;
	}
	bExecutionCaughtEscape = IsInEmergency() && EscapeDeadline >= 0.0;
	RearKickLeg = INDEX_NONE;
	RearKickOffset = FVector::ZeroVector;
	ExecutionPresentation->Begin(Executor);
	PrepareExecutionCollapse();
	ExecutionBlendFrom = BodyPresentation;
	ExecutionBlendElapsed = 0.0f;
	bRecovering = false;
	DownedElapsed = FMath::Max(RearDuration, 0.0f) + 1.6f;
	BodyAimYaw = 0;
	bExecutionActive = true;
	ExecutionBeat = ETerExecutionBeat::Climb;
	ExecutionBeatElapsed = 0.0f;
	ExecutionPerformanceTime = ExecutionResistance = 0.0f;
	ExecutionBodyYaw = 0.0;
	bExecutionDetonating = false;
	ExecutionJolt = 0.0f;
	ExecutionBounds->SetCollisionEnabled(ECollisionEnabled::NoCollision);
}

UAnimMontage* ATerMuleCarrier::GetExecutionMontage(const ETerExecutionBeat Beat) const
{
	switch (Beat)
	{
	case ETerExecutionBeat::Climb: return ExecutionClimbMontage;
	case ETerExecutionBeat::CallCompanion: return ExecutionCallMontage;
	case ETerExecutionBeat::RipCover: return ExecutionRipMontage;
	case ETerExecutionBeat::Hack: return ExecutionHackDefenseMontage ? ExecutionHackDefenseMontage : ExecutionHackMontage;
	case ETerExecutionBeat::Swarm: return ExecutionHackMontage;
	case ETerExecutionBeat::Buck: return ExecutionClingMontage;
	case ETerExecutionBeat::Slash: return ExecutionSlashMontage;
	case ETerExecutionBeat::Leap: return ExecutionBackflipMontage;
	default: return nullptr;
	}
}

USceneComponent* ATerMuleCarrier::GetExecutionAnchor(const ETerExecutionBeat Beat, FName& OutSocket, FTransform& OutRelative) const
{
	if (UsesHackingExecution())
	{
		if (bDestroyed || !GetMesh()->DoesSocketExist(ExecutionSeatSocket)) return nullptr;
		OutSocket = ExecutionSeatSocket;
		OutRelative = FTransform::Identity;
		return GetMesh();
	}
	// 오르기~고꾸라짐은 몸체 위, 베기부터는 머리 위. 앵커는 뼈에 붙으므로 날뛰는 몸을 그대로 따라간다.
	bool bHead = false;
	switch (Beat)
	{
	case ETerExecutionBeat::Slash: case ETerExecutionBeat::SlashHit: case ETerExecutionBeat::Leap: case ETerExecutionBeat::Finale:
		bHead = true;
		break;
	default:
		break;
	}
	// The hacking performance remains on the head throughout; changing anchors would slide the supporting hand.
	bHead = UsesHackingExecution() || bHead;
	const FName Bone = bHead ? ExecutionSlashBone : ExecutionMountBone;
	if (bDestroyed || !GetMesh()->DoesSocketExist(Bone)) return nullptr;
	const FTransform BoneWorld = GetMesh()->GetSocketTransform(Bone);
	const FRotator Facing(0.0, GetActorRotation().Yaw + (bHead ? 180.0 : 0.0), 0.0);
	const FVector Offset = GetActorRotation().RotateVector(bHead ? ExecutionSlashOffset : ExecutionMountOffset);
	OutSocket = Bone;
	OutRelative = FTransform(Facing, BoneWorld.GetLocation() + Offset).GetRelativeTransform(BoneWorld);
	return GetMesh();
}

void ATerMuleCarrier::NotifyExecutionBeat(const ETerExecutionBeat Beat)
{
	if (!bExecutionActive || bDestroyed) return;
	ExecutionPresentation->Beat(Beat);
	if (Beat == ETerExecutionBeat::DetonateRear) bExecutionDetonating = true;
	const FVector Head = GetMesh()->DoesSocketExist(ExecutionSlashBone) ? GetMesh()->GetSocketLocation(ExecutionSlashBone) : GetActorLocation();
	switch (Beat)
	{
	case ETerExecutionBeat::SlamImpact:
		if (UsesHackingExecution()) break;
		SpawnExecutionFX(LegBreakFX, GetActorLocation() + GetActorForwardVector() * 300.0f - FVector(0, 0, 150), 2.0f);
		break;
	case ETerExecutionBeat::SlashHit:
	{
		// 베일 때마다 머릿속에서 폭발이 일어나 머리가 튄다. 튀는 방향과 폭발 자리는 매번 조금씩 다르다.
		ExecutionJolt = 1.0f;
		ExecutionJoltAxis = FVector2D(FMath::FRandRange(-1.0f, -0.4f), FMath::FRandRange(-1.0f, 1.0f));
		SpawnExecutionFX(LegBreakFX, Head + FMath::VRand() * FMath::FRandRange(10.0f, 45.0f), 0.9f);
		break;
	}
	case ETerExecutionBeat::Finale:
		DestroyMule(true);
		return;
	default:
		break;
	}
	// 연속 곡선(Buck -> Slam -> SlamImpact)은 비트가 바뀐 순간의 자세에서 출발한다.
	if (Beat == ETerExecutionBeat::Buck || Beat == ETerExecutionBeat::Slam || Beat == ETerExecutionBeat::SlamImpact
		|| Beat == ETerExecutionBeat::Slash)
	{
		ExecutionBeat = Beat;
		ExecutionBeatElapsed = 0.0f;
		ExecutionFromPitch = LastExecutionPitch;
		ExecutionFromOffset = LastExecutionOffset;
	}
}

void ATerMuleCarrier::NotifyExecutionEnded(const bool bCompleted)
{
	ExecutionPresentation->Finish();
	bExecutionActive = false;
	// 이미 터졌거나 레벨에서 빠지는 중이면 아무것도 하지 않는다. 중단이면 처형 연출 없이 바로 전원이 꺼지며 죽는다.
	if (bDestroyed || bEndingPlay || IsActorBeingDestroyed() || !HasAuthority() || GetWorld()->bIsTearingDown) return;
	DestroyMule(false, bCompleted);
}

UTerMuleShockwaveComponent* ATerMuleCarrier::SpawnBlastShockwave(const FVector& Location, const float Scale)
{
	if (!BlastShockwaveMaterial || Scale <= 0.0f) return nullptr;
	UTerMuleShockwaveComponent* Wave = NewObject<UTerMuleShockwaveComponent>(this);
	Wave->SetWorldLocation(Location);
	Wave->RegisterComponent();
	Wave->Begin(BlastShockwaveMaterial, BlastShockwave, Scale);
	return Wave;
}

void ATerMuleCarrier::MulticastBlastFX_Implementation(UNiagaraSystem* System, USoundBase* Sound,
	FVector_NetQuantize10 Location, FRotator Rotation, float Scale)
{
	if (!System || GetNetMode() == NM_DedicatedServer) return;
	TrackMuleEffect(UNiagaraFunctionLibrary::SpawnSystemAtLocation(GetWorld(), System, Location, Rotation,
		FVector(Scale), true, true, ENCPoolMethod::AutoRelease));
	if (Sound) UGameplayStatics::PlaySoundAtLocation(this, Sound, Location);
}

void ATerMuleCarrier::SpawnExecutionFX(UNiagaraSystem* System, const FVector& Location, const float Scale, const float WidthScale,
	const FRotator& Rotation)
{
	if (!System) return;
	// Paired rock and dust emitters represent one burst at the same contact.
	if (HasAuthority() && (System == GroundImpactFX || (!GroundImpactFX && System == SlamFootDustFX)))
		MulticastSoilBurst(Location);
	TrackMuleEffect(UNiagaraFunctionLibrary::SpawnSystemAtLocation(GetWorld(), System, Location, Rotation,
		FVector(Scale, Scale * WidthScale, Scale), true, true, ENCPoolMethod::AutoRelease));
}

void ATerMuleCarrier::SpawnGroundDebris(const FVector& Surface, const FVector& Normal, const FVector& Direction, const float Strength)
{
	if (!GroundImpactFX) return;
	if (HasAuthority()) MulticastSoilBurst(Surface - FVector(0, 0, 37));
	if (GetNetMode() == NM_DedicatedServer) return;
	const float Scale = SlamFootImpactScale * Strength;
	const FRotator Rotation = FRotationMatrix::MakeFromZY(Normal, Direction).Rotator();
	if (UNiagaraComponent* Debris = TrackMuleEffect(UNiagaraFunctionLibrary::SpawnSystemAtLocation(GetWorld(), GroundImpactFX,
		Surface + Normal * 8.0, Rotation, FVector(Scale, Scale * 1.8f, Scale), true, false, ENCPoolMethod::AutoRelease)))
	{
		static const FName CountNames[] = {TEXT("User.ChunksMin"), TEXT("User.ChunksMax"),
			TEXT("User.Rocks80Min"), TEXT("User.Rocks80Max"), TEXT("User.Rocks30Min"), TEXT("User.Rocks30Max")};
		constexpr int32 Counts[] = {7, 10, 4, 6, 6, 9};
		for (int32 I = 0; I < UE_ARRAY_COUNT(Counts); ++I)
			Debris->SetVariableInt(CountNames[I], FMath::Max(1, FMath::RoundToInt(Counts[I] * Strength * Strength)));
		Debris->SetVariableFloat(TEXT("User.DebrisVelocityScale"), Strength);
		Debris->Activate();
	}
}

void ATerMuleCarrier::ApplyExecutionPose(double& Pitch, double& Roll, FVector& Offset, const float DeltaSeconds)
{
	ExecutionBeatElapsed += DeltaSeconds;
	if (UsesHackingExecution())
	{
		// All four feet stay planted. The head/socket follows a restrained torsion of the chassis.
		RigLeapTuck = -1;
		RigFrontLift = 0;
		ExecutionPerformanceTime += DeltaSeconds;
		const double T = ExecutionPerformanceTime;
		const float Target = !bExecutionDetonating && T >= 1.3 ? 1.0f : 0.0f;
		ExecutionResistance = FMath::FInterpConstantTo(ExecutionResistance, Target, DeltaSeconds, 5.0f);
		const double Sway = 0.68 * FMath::Sin(T * 4.3) + 0.32 * FMath::Sin(T * 7.1 + 0.4);
		Pitch = -8.0 + ExecutionResistance * 3.5 * FMath::Sin(T * 5.3);
		Roll = ExecutionResistance * 5.5 * Sway;
		ExecutionBodyYaw = ExecutionResistance * 4.0 * FMath::Sin(T * 3.7 + 0.8);
		Offset = FVector(ExecutionResistance * 6.0 * Sway, 0, -55 + ExecutionResistance * 1.8 * FMath::Sin(T * 8.0));
		LastExecutionPitch = Pitch;
		LastExecutionOffset = Offset;
		return;
	}
	ExecutionJolt = FMath::Max(0.0f, ExecutionJolt - DeltaSeconds * 3.0f);
	const double T = ExecutionBeatElapsed;
	const double BasePitch = Pitch;
	const FVector BaseOffset = Offset;
	switch (ExecutionBeat)
	{
	case ETerExecutionBeat::Buck:
	{
		RigLeapTuck = 0;
		RigFrontLift = FMath::SmoothStep(0.0, 0.6, T) * 1.35;
		// 놀란 말처럼 앞을 들어 올려 흔든다: 들어 올린 높이에서 크게 출렁이고 옆으로도 비튼다.
		const double Rise = FMath::SmoothStep(0.0, 0.55, T);
		Pitch = FMath::Lerp(ExecutionFromPitch, static_cast<double>(ExecutionBuckPitch), Rise) + 7.0 * Rise * FMath::Sin(T * 8.5);
		Roll = 6.0 * Rise * FMath::Sin(T * 5.3);
		Offset = FMath::Lerp(ExecutionFromOffset, FVector(0, -10, -35), Rise) + FVector(0, 0, 10.0 * Rise * FMath::Sin(T * 8.5));
		break;
	}
	case ETerExecutionBeat::Slam:
	{
		RigLeapTuck = 0;
		RigFrontLift = 1.35 * (1.0 - FMath::Square(FMath::Clamp(T / 0.35, 0.0, 1.0)));
		// 중심을 잃고 가속하며 앞으로 고꾸라진다. 바닥에 닿는 순간은 SlamImpact 비트가 정한다.
		const double Fall = FMath::Square(FMath::Clamp(T / 0.35, 0.0, 1.0));
		Pitch = FMath::Lerp(ExecutionFromPitch, static_cast<double>(ExecutionSlamPitch), Fall);
		Offset = FMath::Lerp(ExecutionFromOffset, BaseOffset - FVector(0, 0, 15), Fall);
		break;
	}
	case ETerExecutionBeat::SlamImpact:
	{
		RigLeapTuck = -1;
		RigFrontLift = 0;
		// 바닥에 부딪혀 튕긴 뒤 원래 엎드린 자세로 가라앉는다.
		const double Decay = FMath::Exp(-T * 5.0) * FMath::Cos(T * 14.0);
		Pitch = BasePitch + (ExecutionFromPitch - BasePitch) * Decay;
		Offset = BaseOffset + (ExecutionFromOffset - BaseOffset) * Decay;
		break;
	}
	default:
		break;
	}
	// 검 꽂힘과 머릿속 폭발: 짧게 튀었다가 감쇠한다.
	Pitch += 5.0 * ExecutionJolt * ExecutionJoltAxis.X;
	Roll += 4.0 * ExecutionJolt * ExecutionJoltAxis.Y;
	LastExecutionPitch = Pitch;
	LastExecutionOffset = Offset;
}

void ATerMuleCarrier::FinishExecution()
{
	if (HasAuthority() && bDowned && !bDestroyed) DestroyMule(false, true);
}

void ATerMuleCarrier::UpdateLegDamageFX(const float DeltaSeconds)
{
	if (bExecutionActive || !(WarningLegMask | BrokenLegMask)) return;
	LegWarningCountdown[0] -= DeltaSeconds;
	if (LegWarningCountdown[0] <= 0.0f)
	{
		LegWarningCountdown[0] = FMath::FRandRange(1.2f, 2.0f);
		// One diagonal pair per pulse: front-left/rear-right or front-right/rear-left.
		const int32 Front = FMath::RandHelper(2);
		const FName FrontJoint = (BrokenLegMask & (1 << Front))
			? (Front == 0 ? StumpBoneFL : StumpBoneFR) : TerMulePrivate::LegDamageJoints[Front][1];
		const FName SparkJoints[] = {FrontJoint, Front == 0 ? FName(TEXT("Leg_BR_Mid")) : FName(TEXT("Leg_BL_Mid"))};
		for (const FName Joint : SparkJoints)
		{
			if (!LegDamageSparkFX || !GetMesh()->DoesSocketExist(Joint)) continue;
			const FVector At = GetMesh()->GetSocketLocation(Joint);
			const FVector Outward = (At - GetActorLocation()).GetSafeNormal();
			TrackMuleEffect(UNiagaraFunctionLibrary::SpawnSystemAtLocation(GetWorld(), LegDamageSparkFX, At + Outward * 12.0f,
				FRotationMatrix::MakeFromZ(Outward).Rotator(), FVector(FMath::Max(LegDamageFXScale, 0.0f)),
				true, true, ENCPoolMethod::AutoRelease));
		}
	}
	LegWarningCountdown[1] -= DeltaSeconds;
	if (LegWarningCountdown[1] > 0.0f) return;
	LegWarningCountdown[1] = FMath::FRandRange(0.8f, 1.8f);
	if (!LegDamageSmokeFX || !CanEmitSteam() || GetWorld()->GetTimeSeconds() < AttackIdleUntil
		|| (GetVelocity().SizeSquared2D() < 25.0 && !bTurningWithLegs)) return;
	for (int32 Index = 0; Index < 2; ++Index)
	{
		if (!(WarningLegMask & (1 << Index)) || (BrokenLegMask & (1 << Index))) continue;
		// 정강이 관절과 함께 같은 다리의 다른 관절 하나(골반·허벅지·무릎·종아리 중 무작위)에서도 튄다.
		const FName* OtherJoints = TerMulePrivate::LegDamageJoints[Index];
		const FName Joints[] = {TerMulePrivate::LegBones[Index],
			OtherJoints[FMath::RandHelper(UE_ARRAY_COUNT(TerMulePrivate::LegDamageJoints[0]))]};
		for (const FName Joint : Joints)
		{
			if (!GetMesh()->DoesSocketExist(Joint)) continue;
			const FVector At = GetMesh()->GetSocketLocation(Joint);
			if (TrackMuleEffect(UNiagaraFunctionLibrary::SpawnSystemAtLocation(GetWorld(), LegDamageSmokeFX, At,
				FRotationMatrix::MakeFromZ(At - GetActorLocation()).Rotator(),
				FVector(FMath::Max(LegDamageFXScale, 0.0f)), true, true, ENCPoolMethod::AutoRelease)))
			{
				if (LegDamageSmokeFX == RiseSteamFX) PlaySteamSound(At);
			}
		}
	}
}

void ATerMuleCarrier::UpdateArmorSpiderDeployment(const float DeltaSeconds)
{
	if (ArmorSpidersRemaining == 0)
	{
		ArmorSpidersDescending.RemoveAllSwap([](const TWeakObjectPtr<ATerSilkTrapSpider>& Spider)
		{
			return !Spider.IsValid() || !Spider->IsCrawlingDownCarrier();
		});
		return;
	}
	if (IsFlinching()) return;
	ArmorSpiderDelay -= DeltaSeconds;
	if (ArmorSpiderDelay > 0.0f) return;
	StartArmorSpiderDescent(ArmorSpidersDescending.Num() - ArmorSpidersRemaining);
	--ArmorSpidersRemaining;
	ArmorSpiderDelay = 0.36f;
}

void ATerMuleCarrier::SeatArmorSpiders()
{
	USkeletalMeshComponent* Body = GetMesh();
	ArmorSpidersDescending.SetNum(ArmorSpidersRemaining);
	SpiderGroup->SetTarget(UGameplayStatics::GetPlayerPawn(this, 0));
	for (int32 Index = 0; Index < ArmorSpidersDescending.Num(); ++Index)
	{
		const auto& Mount = TerMulePrivate::ArmorSpiderMounts[Index];
		if (!Body->DoesSocketExist(Mount.Bone)) continue;
		const FTransform Pose = Mount.Relative * Body->GetSocketTransform(Mount.Bone);

		FActorSpawnParameters Params;
		Params.Owner = this;
		Params.Instigator = this;
		Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		ATerSilkTrapSpider* Spider = GetWorld()->SpawnActor<ATerSilkTrapSpider>(SpiderClass, Pose, Params);
		if (!Spider) continue;
		Spider->GetCapsuleComponent()->IgnoreActorWhenMoving(this, true);
		Spider->SetAttackGroup(SpiderGroup);
		Spider->HoldInCarrierArmor();
		Spider->AttachToComponent(Body, FAttachmentTransformRules::KeepWorldTransform, Mount.Bone);
		Spider->GetRootComponent()->SetRelativeTransform(Mount.Relative);
		ArmorSpidersDescending[Index] = Spider;
	}
}

void ATerMuleCarrier::StartArmorSpiderDescent(const int32 Index)
{
	ATerSilkTrapSpider* Spider = ArmorSpidersDescending[Index].Get();
	if (!Spider) return;
	USkeletalMeshComponent* Body = GetMesh();
	const int32 Leg = TerMulePrivate::ArmorSpiderMounts[Index].Leg;
	const FVector Toe = Body->GetSocketLocation(TerMulePrivate::FrontToeBones[Leg]);
	const FVector Side = GetActorRightVector() * (Leg == 0 ? -1.0 : 1.0);
	const FVector Out = (Side + GetActorForwardVector() * (Index == 2 ? 0.7 : 0.15)).GetSafeNormal2D();
	const FVector Desired = Toe + Out * (Index == 2 ? 145.0 : 110.0);
	const float HalfHeight = Spider->GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
	FVector Landing;
	if (!FindLandingLocation(Desired, Landing))
		Landing = FVector(Desired.X, Desired.Y, GetActorLocation().Z - GetCapsuleComponent()->GetScaledCapsuleHalfHeight() + 37.0);
	Landing.Z += HalfHeight - 37.0f + 4.0f;

	TArray<FVector> Path;
	if (Leg == 0)
	{
		Path.Add(Body->GetSocketLocation(TerMulePrivate::SteamBones[Leg][1]) + Side * 42.0 + FVector::UpVector * 27.0);
		Path.Add(Body->GetSocketLocation(TerMulePrivate::LegBones[Leg]) + Out * 44.0);
	}
	Path.Add(Toe + Out * 50.0 + FVector::UpVector * 12.0);
	Path.Add(Landing);
	Spider->CrawlDownCarrier(Path, 180.0f, 0.85f);
}

void ATerMuleCarrier::StopArmorSpiderDeployment()
{
	ArmorSpidersRemaining = 0;
	for (const TWeakObjectPtr<ATerSilkTrapSpider>& Spider : ArmorSpidersDescending)
	{
		if (!Spider.IsValid()) continue;
		if (Spider->GetAttachParentActor() == this) Spider->Destroy();
		else Spider->FinishCarrierCrawl();
	}
	ArmorSpidersDescending.Reset();
}

void ATerMuleCarrier::PresentLegBreak(const int32 LegIndex, const FHitResult* Hit, const bool bDamageStage)
{
	const FVector Origin = LegHurtboxes[LegIndex]->GetComponentLocation();
	FVector Away = (GetActorLocation() - Origin).GetSafeNormal2D();
	if (Hit && !Hit->TraceStart.Equals(Hit->TraceEnd))
		Away = (GetActorLocation() - Hit->TraceStart).GetSafeNormal2D();
	if (Away.IsNearlyZero()) Away = -GetActorForwardVector();
	LegBreakPushWorld = Away;
	LegBreakReactionElapsed = 0.0f;
	StopNavigationFollow();
	MulticastBlastFX(LegBreakFX, ArmorBreakSound, Origin, Away.Rotation(), 1.0f);
	if (UTerArmorPresentationSubsystem* Presentation = GetWorld()->GetSubsystem<UTerArmorPresentationSubsystem>())
	{
		const ThisClass* Defaults = GetClass()->GetDefaultObject<ThisClass>();
		const auto& ConfiguredDebris = bDamageStage ? Defaults->LegDamageDebris : Defaults->LegDebris;
		const FTerMuleLegDebris* Part = ConfiguredDebris.FindByPredicate([LegIndex](const FTerMuleLegDebris& Entry)
		{ return Entry.EntryId == TerMulePrivate::LegIds[LegIndex]; });
		if (Part) SpawnPartDebris(*Part, Origin, Away, GetVelocity() + Away * 100.0f);
	}
}

void ATerMuleCarrier::SpawnPartDebris(const FTerMuleLegDebris& Part, const FVector& Origin, const FVector& Away, const FVector& Velocity) const
{
	UTerArmorPresentationSubsystem* Presentation = GetWorld()->GetSubsystem<UTerArmorPresentationSubsystem>();
	if (!Presentation || Part.Pieces.IsEmpty()) return;
	TArray<FTerArmorDebrisPiece> Pieces = Part.Pieces;
	const FName Root = GetMesh()->GetBoneName(0);
	const FTransform RootWorld = GetMesh()->GetSocketTransform(Root);
	for (FTerArmorDebrisPiece& Piece : Pieces)
	{
		// Snapshot before HideBoneByName zeroes this subtree; queued pieces use the visible root.
		const FTransform World = Piece.BoneLocalTransform * GetMesh()->GetSocketTransform(Piece.Bone);
		Piece.BoneLocalTransform = World.GetRelativeTransform(RootWorld);
		Piece.Bone = Root;
		Piece.LaunchDirection = RootWorld.InverseTransformVectorNoScale(Away);
	}
	Presentation->SpawnDebris(Pieces, GetMesh(), Origin, Velocity, true);
}

void ATerMuleCarrier::SetPendingDrop(const FTerPendingDrop& Drop)
{
	if (!bDestroyed)
	{
		PendingDrop = Drop;
	}
}

FTerPendingDrop ATerMuleCarrier::ConsumePendingDrop()
{
	return MoveTemp(PendingDrop);
}

UNiagaraComponent* ATerMuleCarrier::TrackMuleEffect(UNiagaraComponent* Effect)
{
	if (!Effect) return nullptr;
	if (!MuleEffects.Contains(Effect))
	{
		MuleEffects.Add(Effect);
		Effect->OnSystemFinished.AddUniqueDynamic(this, &ATerMuleCarrier::OnMuleEffectFinished);
	}
	if (DeathEffectsStart >= 0.0)
	{
		static const FName DeathStartParameter(TEXT("User.DeathStartTime"));
		bool bSupportsDeathFade = false;
		const float PreviousStart = Effect->GetVariableFloat(DeathStartParameter, bSupportsDeathFade);
		if (bSupportsDeathFade && PreviousStart != static_cast<float>(DeathEffectsStart))
			Effect->SetVariableFloat(DeathStartParameter, static_cast<float>(DeathEffectsStart));
	}
	return Effect;
}

void ATerMuleCarrier::OnMuleEffectFinished(UNiagaraComponent* Effect)
{
	MuleEffects.Remove(Effect);
	Effect->OnSystemFinished.RemoveDynamic(this, &ATerMuleCarrier::OnMuleEffectFinished);
}

void ATerMuleCarrier::MulticastFadeDeathEffects_Implementation()
{
	if (DeathEffectsStart >= 0.0 || GetNetMode() == NM_DedicatedServer) return;
	TInlineComponentArray<UNiagaraComponent*> AttachedEffects;
	GetComponents(AttachedEffects);
	for (UNiagaraComponent* Effect : AttachedEffects) TrackMuleEffect(Effect);
	DeathEffectsStart = GetWorld()->GetTimeSeconds();
	for (const auto& Weak : MuleEffects)
		if (UNiagaraComponent* Effect = Weak.Get()) TrackMuleEffect(Effect);
	// Niagara computes the fade; only stop emission and final cleanup need callbacks.
	GetWorldTimerManager().SetTimer(DeathEffectsTimer, this, &ATerMuleCarrier::UpdateDeathEffects, 17.0f, false);
}

void ATerMuleCarrier::UpdateDeathEffects()
{
	const float Elapsed = GetWorld()->GetTimeSeconds() - DeathEffectsStart;
	const TArray<TWeakObjectPtr<UNiagaraComponent>> Effects = MuleEffects.Array();
	for (const auto& Weak : Effects)
	{
		UNiagaraComponent* Effect = Weak.Get();
		if (!Effect) { MuleEffects.Remove(Weak); continue; }
		if (Elapsed >= 20.0f)
		{
			// Completion releases pooled components; never destroy a component reused by another effect.
			if (Effect->PoolingMethod == ENCPoolMethod::None) Effect->DestroyComponent();
			else Effect->DeactivateImmediate();
			MuleEffects.Remove(Weak);
			continue;
		}
		if (Effect->PoolingMethod == ENCPoolMethod::None) Effect->SetAutoDestroy(true);
		Effect->Deactivate();
	}
	if (Elapsed < 20.0f)
		GetWorldTimerManager().SetTimer(DeathEffectsTimer, this, &ATerMuleCarrier::UpdateDeathEffects,
			FMath::Max(20.0f - Elapsed, 0.01f), false);
}

void ATerMuleCarrier::DestroyMule(const bool bExecutionFinale, const bool bPlayerKill)
{
	if (bDestroyed) return;
	const bool bWasFleeing = EscapeDeadline >= 0.0 && !bExecutionActive;
	if (bWasFleeing && !bEscapeTimedOut && !bExecutionCaughtEscape) AdvanceEscapeClock();
	const bool bDropBounty = HasAuthority() && !bEscapeTimedOut && (bPlayerKill || bExecutionFinale);
	RearKickLeg = INDEX_NONE;
	if (!bEscapeTimedOut) RearKickOffset = FVector::ZeroVector;
	StopNavigationFollow();
	CancelSlam();
	StopArmorSpiderDeployment();
	LegDamageFlinchElapsed = -1.0f;
	bDestroyed = true;

	if (bDropBounty)
	{
		DropEscapeNux(300);
	}

	if (HasAuthority())
	{
		PendingDrop.DeathTransform = GetActorTransform();
		PendingDrop.DeathTransform.AddToTranslation(-GetActorForwardVector() * TerMulePrivate::RewardDropRearOffset);
		ReleaseDeathDrop(this, nullptr, NAME_None);
	}

	AbilitySystem->SetNumericAttributeBase(UTerEnemyAttributeSet::GetHealthAttribute(), 0);
	AbilitySystem->SetLooseGameplayTagCount(TerCombatGameplayTags::State_Dead, 1);
	FTerDamageResolution Resolution;
	Resolution.bKilled = true;
	Combat->HandleDamageResolved(FTerGameplayEffectContext(), FTerCombatHitData(), Resolution);
	MulticastFadeDeathEffects();
	GetCharacterMovement()->DisableMovement();
	if (bExecutionFinale)
	{
		SetActorTickEnabled(false);
		SetActorEnableCollision(false);
		// 큰 폭발과 함께 머리가 목에서, 네 다리가 골반에서 떨어져 나가고 남은 몸체가 무너진다.
		// 덩어리들이 지금 자세를 넘겨받으므로 메시는 숨기고 리그·포즈 갱신도 멈춘다.
		MulticastBlastFX(ExplosionFX, FinalBlastSound, GetDefaultLockOnPivotLocation(), FRotator::ZeroRotator, 5.0f);
		SpawnBlastShockwave(GetDefaultLockOnPivotLocation(), 1.0f);
		SpawnWreckChunks(NAME_None, true);
		GetMesh()->SetVisibility(false, true);
		BodyBlock->SetBlocking(false);
		GetMesh()->SetComponentTickEnabled(false);
		ProceduralRig->SetComponentTickEnabled(false);
		OnMuleDestroyed();
		// The shockwave component lives on this actor: keep the actor until the wave has finished.
		SetLifeSpan(FMath::Max(FMath::Max(DeathLifeSpan, 0.1f), BlastShockwave.GetDuration() + 0.1f));
		return;
	}
	BeginPowerDown();
}

void ATerMuleCarrier::BeginPowerDown()
{
	// 맞을 판정은 모두 끄고, 캡슐은 폰만 막는 시체로 남긴다. 시체는 스캔에도 잡히지 않는다.
	if (ScannableComponent) ScannableComponent->SetScanEnabled(false);
	BodyHurtbox->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	for (UAIHurtboxComponent* Leg : LegHurtboxes) Leg->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	ExecutionBounds->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	GetCapsuleComponent()->SetCollisionResponseToAllChannels(ECR_Ignore);
	GetCapsuleComponent()->SetCollisionResponseToChannel(ECC_Pawn, ECR_Block);
	// 죽으면 사이렌 불도 꺼진다.
	bEmergencyLightOn = false;
	EmergencyLight->SetIntensity(0.0f);
	EmergencyLight->SetVisibility(false);
	// 자기가 깐 지뢰와 거미는(멀리 걸어간 뒤라도) 그 자리에서 아무도 다치지 않게 터진다. 남이 깐 지뢰는 그대로 둔다.
	// 한꺼번에 사라지지 않고, 서로 반대편을 번갈아 가며 짧은 간격으로 하나씩 폭발 이펙트와 함께 터진다.
	{
		// 남아 있던 뮬의 근접 거미(웨이브·장갑·비상)도 지뢰와 함께 터진다. 시체에서 기어 나오는 거미는 아직 없다.
		struct FBearingMine { double Bearing; TWeakObjectPtr<ATerSilkTrap> Mine; };
		TArray<FBearingMine> Mines;
		const FVector Center = GetActorLocation();
		for (TActorIterator<ATerSilkTrap> It(GetWorld()); It; ++It)
		{
			ATerSilkTrap* Trap = *It;
			if (Trap->GetInstigator() != this || Trap->GetTrapState() == ETerSilkTrapState::Dead) continue;
			const FVector At = Trap->IsDeployingFromCarrier() ? Trap->GetDeploymentEnd() : Trap->GetActorLocation();
			Mines.Add({FMath::Atan2(At.Y - Center.Y, At.X - Center.X), Trap});
		}
		Mines.Sort([](const FBearingMine& A, const FBearingMine& B) { return A.Bearing < B.Bearing; });
		const int32 Half = (Mines.Num() + 1) / 2;
		CorpseMinesToDetonate.Reset(Mines.Num());
		for (int32 Index = 0; Index < Half; ++Index)
		{
			CorpseMinesToDetonate.Add(Mines[Index].Mine);
			if (Mines.IsValidIndex(Index + Half)) CorpseMinesToDetonate.Add(Mines[Index + Half].Mine);
		}
		DetonateNextCorpseMine();
	}
	PendingMineLandings.Reset();
	DeploymentPhase = ETerMuleDeploymentPhase::Idle;
	bQueueSpiders = false;
	// 엎드렸거나 일어나던 중이면 리그 엎드림 시각을 그 자리에 고정하고 다리 힘이 빠지며 바닥에 내려앉는다.
	bDiedWhileDown = bDowned;
	bRecovering = false;
	// 휘청이던 중이면 리그를 엎드림 시작 자리에 고정해 그로기 사망으로 이어 간다.
	RigLeapTuck = -1.0;
	RigFrontLift = 0.0;
	if (bDiedWhileDown && RigDownedTime < 0.0) RigDownedTime = 0.0;
	PowerDownFromPose = BodyPresentation;
	DeathWakeProgress = WakeProgress;
	bCorpseImpactDone = false;
	bCorpseHeadBroken = false;
	bPoweringDown = true;
	CorpseElapsed = 0.0f;
	PowerDownBursts = 0;
	CorpseSpidersSpawned = 0;
	OnMuleDestroyed();
	SetActorTickEnabled(true);
}

void ATerMuleCarrier::UpdateCorpse(const float DeltaSeconds)
{
	CorpseElapsed += DeltaSeconds;
	// 바닥에 닿는 순간과 머리 파괴는 자세가 굳기 전에 일어난다.
	const float Settle = FMath::Max(PowerDownDuration - 0.2f, 0.3f);
	const float ImpactTime = FMath::Min(bDiedWhileDown ? GroggyImpactTime : StandingImpactTime, Settle);
	if (bPoweringDown)
	{
		// 몸체 곳곳이 연달아 터지며 동력이 빠진다(가장 큰 폭발은 바닥에 닿을 때).
		static constexpr float BurstTimes[] = {0.0f, 0.3f, 0.6f, 0.9f};
		constexpr int32 BurstCount = UE_ARRAY_COUNT(BurstTimes);
		while (!bEscapeTimedOut && PowerDownBursts < BurstCount && CorpseElapsed >= BurstTimes[PowerDownBursts])
		{
			const FVector Burst = GetDefaultLockOnPivotLocation() + FMath::VRand() * FMath::FRandRange(20.0f, 90.0f);
			MulticastBlastFX(LegBreakFX, ChainBlastSound, Burst, FRotator::ZeroRotator, 1.1f);
			++PowerDownBursts;
		}
		FTransform Pose = PowerDownFromPose;
		double Fall;
		if (bEscapeTimedOut)
		{
			const double Slack = FMath::SmoothStep(0.0, 0.23, static_cast<double>(CorpseElapsed));
			Fall = FMath::Square(FMath::Clamp(CorpseElapsed / ImpactTime, 0.f, 1.f));
			const double Rebound = 6.0 * FMath::Sin(UE_DOUBLE_PI * FMath::Clamp((CorpseElapsed - ImpactTime) / 0.28f, 0.f, 1.f));
			// Let planted IK fold the supports as the hull descends. Rewinding wake would lower the pelvis a second time.
			RearKickOffset *= FMath::Exp(-9.0 * DeltaSeconds);
			if (Fall >= 0.6) RearKickOffset = FVector::ZeroVector;
			Pose.AddToTranslation(FVector(14.0 * Fall, 48.0 * (1.0 - FMath::Square(1.0 - Slack)), -SlumpDrop * Fall + Rebound));
			Pose.SetRotation((FQuat(FVector::RightVector, FMath::DegreesToRadians(10.0 * Fall))
				* FQuat(FVector::ForwardVector, FMath::DegreesToRadians(-9.0 * Slack)) * Pose.GetRotation()).GetNormalized());
		}
		else if (bDiedWhileDown)
		{
			// 다리 실린더 힘이 빠진다: 리그가 다리를 벌려 펴고(WakeProgress 1→0) 받쳐 주지 못한 몸체가 앞을 내린 채 바닥에 내려앉는다.
			Fall = FMath::Square(FMath::Clamp(CorpseElapsed / ImpactTime, 0.0f, 1.0f));
			WakeProgress = static_cast<float>(1.0 - Fall);
			const FTransform Target(FQuat(FVector::ForwardVector, FMath::DegreesToRadians(-4.0)),
				FVector(0.0, PowerDownFromPose.GetTranslation().Y, -DownedDeathDrop));
			Pose.Blend(PowerDownFromPose, Target, static_cast<float>(Fall));
		}
		else
		{
			// 오른쪽 다리는 디딘 채 몸체가 왼쪽(+X)으로 점점 빠르게 넘어가고, 쿵 닿으면 살짝 튀었다가 바닥에 박힌다.
			// 깨어나던 중이면(리그가 이미 몸을 낮춤) 그때의 기상 정도만큼만 넘어간다.
			Fall = FMath::Square(FMath::Clamp((CorpseElapsed - 0.3f) / FMath::Max(ImpactTime - 0.3f, 0.1f), 0.0f, 1.0f));
			const double After = FMath::Max(CorpseElapsed - ImpactTime, 0.0f);
			const double Bounce = After > 0.0 ? 6.0 * FMath::Sin(FMath::Min(After / 0.3, 1.0) * UE_DOUBLE_PI) : 0.0;
			const double Embed = SlumpEmbed * FMath::SmoothStep(0.0, 0.4, After);
			const double Weight = DeathWakeProgress;
			const FQuat Tilt = FQuat(FVector::RightVector, FMath::DegreesToRadians(SlumpRoll * Weight * Fall))
				* FQuat(FVector::ForwardVector, FMath::DegreesToRadians(SlumpPitch * Weight * Fall));
			Pose.SetRotation((Tilt * PowerDownFromPose.GetRotation()).GetNormalized());
			Pose.AddToTranslation(FVector(SlumpShift * Fall, 0.0, Bounce - SlumpDrop * Fall - Embed) * Weight);
		}
		const double Twitch = (bEscapeTimedOut ? 0.0 : 1.0 - Fall) * FMath::Sin(CorpseElapsed * 23.0) * (FMath::Sin(CorpseElapsed * 5.0) > 0.3 ? 1.0 : 0.0);
		Pose.AddToTranslation(FVector(0, 0, 4.0 * Twitch));
		Pose.SetRotation((FQuat(FVector::RightVector, FMath::DegreesToRadians(1.5 * Twitch)) * Pose.GetRotation()).GetNormalized());
		BodyPresentation = Pose;
		if (CorpseElapsed >= PowerDownDuration)
		{
			// 시체로 굳힌다: 리그와 포즈 갱신을 멈춰 마지막 자세를 남기고, 이후로는 프레임 비용이 없다.
			bPoweringDown = false;
			ProceduralRig->SetComponentTickEnabled(false);
			GetMesh()->SetComponentTickEnabled(false);
		}
	}
	if (!bCorpseImpactDone && CorpseElapsed >= ImpactTime)
	{
		bCorpseImpactDone = true;
		// 무거운 몸체가 닿은 자리(서서 사망은 왼쪽 옆구리 아래, 그로기 사망은 머리 아래)에서 흙이 터진다.
		const FVector Ground = GetActorLocation() - FVector(0, 0, GetCapsuleComponent()->GetScaledCapsuleHalfHeight())
			+ (bEscapeTimedOut || bDiedWhileDown ? GetActorForwardVector() * 150.0f : GetActorRightVector() * -130.0f);
		SpawnExecutionFX(GroundImpactFX, Ground, 1.6f);
		if (!bDiedWhileDown && !bEscapeTimedOut)
		{
			MulticastBlastFX(ExplosionFX, FinalBlastSound, GetDefaultLockOnPivotLocation(), FRotator::ZeroRotator, 2.0f);
			SpawnBlastShockwave(GetDefaultLockOnPivotLocation(), DeathShockwaveScale);
		}
	}
	if (bDiedWhileDown && !bCorpseHeadBroken && CorpseElapsed >= FMath::Min(GroggyHeadBreakTime, Settle))
	{
		// 머리가 터져 날아가고, 그 속에 있던 거미들이 드러난다.
		bCorpseHeadBroken = true;
		CorpseSpiderOrigin = GetMesh()->DoesSocketExist(ExecutionSlashBone)
			? GetMesh()->GetSocketLocation(ExecutionSlashBone) : GetDefaultLockOnPivotLocation();
		SpawnWreckChunks(TEXT("Head"));
		GetMesh()->HideBoneByName(ExecutionSlashBone, PBO_None);
	}
	const float SpiderDelay = bDiedWhileDown ? GroggySpiderDelay : CorpseSpiderDelay;
	while (!bEscapeTimedOut && CorpseSpidersSpawned < CorpseSpiderCount && (!bDiedWhileDown || bCorpseHeadBroken)
		&& CorpseElapsed >= SpiderDelay + CorpseSpidersSpawned * CorpseSpiderInterval)
		SpawnCorpseSpider(CorpseSpidersSpawned++);
	if (!bPoweringDown && (bEscapeTimedOut || CorpseSpidersSpawned >= CorpseSpiderCount)) SetActorTickEnabled(false);
}

void ATerMuleCarrier::SpawnCorpseSpider(const int32 Index)
{
	if (!SpiderClass) return;
	USkeletalMeshComponent* Body = GetMesh();
	const FVector Up = FVector::UpVector;
	const FVector Pivot = GetDefaultLockOnPivotLocation();
	// 서서 죽은 시체는 머리 속에서, 그로기 사망은 머리가 날아간 자리에서 나타난다.
	const FVector Start = bCorpseHeadBroken ? CorpseSpiderOrigin
		: (Body->DoesSocketExist(ExecutionSlashBone) ? Body->GetSocketLocation(ExecutionSlashBone) : Pivot);
	// 몸 위를 지나 다리 하나를 타고 내려간다. 서서 죽으면 왼쪽이 깔리므로 오른쪽 둘과 왼쪽 뒷다리, 그로기 사망은 앞다리 둘과 오른쪽 뒷다리.
	static constexpr int32 StandingLegs[] = {3, 1, 2};
	static constexpr int32 GroggyLegs[] = {1, 0, 3};
	const int32 Leg = (bDiedWhileDown ? GroggyLegs : StandingLegs)[Index % 3];
	const FString Prefix = TerMulePrivate::LegIds[Leg].ToString();
	TArray<FName, TInlineAllocator<6>> Chain;
	Chain.Add(FName(*(Prefix + TEXT("_Upper"))));
	Chain.Add(FName(*(Prefix + TEXT("_Mid"))));
	// 온전한 다리는 무릎(Lower00)을 넘어 정강이(Lower08, Lower05)를 타고 발끝(Lower02)까지, 부서진 다리는 그루터기(Mid)까지.
	if ((BrokenLegMask & (1 << Leg)) == 0)
		for (const TCHAR* Suffix : {TEXT("_Lower00"), TEXT("_Lower08"), TEXT("_Lower05"), TEXT("_Lower02")}) Chain.Add(FName(*(Prefix + Suffix)));
	bool bHasChain = true;
	for (const FName Bone : Chain) bHasChain &= Body->DoesSocketExist(Bone);
	// 거미 액터 위치는 발보다 이만큼 위다(착지 오프셋과 같다).
	const float SpiderHalfHeight = SpiderClass->GetDefaultObject<ATerSilkTrapSpider>()->GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
	const double Lift = FMath::Max(SpiderHalfHeight - 37.0f, 0.0f) + 5.0;
	TArray<FVector> Path;
	Path.Add(Start);
	FVector Desired;
	if (bHasChain)
	{
		// 메시 표면은 베이크한 조각 메시들의 박스로 잡는다(시체 메시는 충돌이 없다). 숨긴 뼈(날아간 머리)와 부서진 앞다리 조각은 뺀다.
		struct FPieceBox { FTransform World; FBox Local; };
		TArray<FPieceBox> Boxes;
		const ThisClass* Defaults = GetClass()->GetDefaultObject<ThisClass>();
		auto AddPart = [&](const FTerMuleLegDebris& Part)
		{
			for (const FTerArmorDebrisPiece& Piece : Part.Pieces)
				if (Piece.Mesh && Body->DoesSocketExist(Piece.Bone) && !Body->IsBoneHiddenByName(Piece.Bone))
					Boxes.Add({Piece.BoneLocalTransform * Body->GetSocketTransform(Piece.Bone), Piece.Mesh->GetBoundingBox()});
		};
		for (const FTerMuleLegDebris& Part : Defaults->ExecutionDebris) AddPart(Part);
		for (const FTerMuleLegDebris& Part : Defaults->LegDebris)
		{
			// 앞다리 파괴 조각은 EntryId(Leg_FL..)로 다리를 찾고, 이미 부서진 다리 것은 뺀다.
			int32 LegIndex = INDEX_NONE;
			for (int32 Candidate = 0; Candidate < UE_ARRAY_COUNT(TerMulePrivate::LegIds); ++Candidate)
				if (TerMulePrivate::LegIds[Candidate] == Part.EntryId) LegIndex = Candidate;
			if (LegIndex != INDEX_NONE && (BrokenLegMask & (1 << LegIndex)) == 0) AddPart(Part);
		}
		// Origin에서 Dir로 나가며 이어진 형상(12cm 틈까지)을 다 빠져나간 거리. 박스는 실제 표면보다 조금 바깥이라 겹치지 않는다.
		auto Exit = [&Boxes](const FVector& Origin, const FVector& Dir)
		{
			double T = 0.0;
			for (int32 Pass = 0; Pass < 8; ++Pass)
			{
				double Next = T;
				for (const FPieceBox& Box : Boxes)
				{
					const FVector O = Box.World.InverseTransformPosition(Origin);
					const FVector D = Box.World.InverseTransformVector(Dir);
					double T0 = -UE_BIG_NUMBER, T1 = UE_BIG_NUMBER;
					bool bHit = true;
					for (int32 Axis = 0; Axis < 3 && bHit; ++Axis)
					{
						if (FMath::Abs(D[Axis]) < UE_KINDA_SMALL_NUMBER)
						{
							bHit = O[Axis] >= Box.Local.Min[Axis] && O[Axis] <= Box.Local.Max[Axis];
							continue;
						}
						double A = (Box.Local.Min[Axis] - O[Axis]) / D[Axis];
						double B = (Box.Local.Max[Axis] - O[Axis]) / D[Axis];
						if (A > B) Swap(A, B);
						T0 = FMath::Max(T0, A);
						T1 = FMath::Min(T1, B);
					}
					if (bHit && T0 <= T1 && T0 <= T + 12.0 && T1 > Next) Next = T1;
				}
				if (Next <= T) break;
				T = FMath::Min(Next, 200.0);
			}
			return T;
		};
		// 머리 속에서 윗면으로 솟아 나와 몸 윗면을 따라 그 다리의 골반 위까지 간다.
		const FVector Hip = Body->GetSocketLocation(Chain[0]);
		for (int32 Step = 0; Step <= 4; ++Step)
		{
			const FVector Inside = FMath::Lerp(Start, Hip, Step / 4.0);
			Path.Add(Inside + Up * (Exit(Inside, Up) + Lift));
		}
		// 다리 뼈마다 다리 방향에 수직인 위·바깥쪽 표면을 밟는다.
		FVector Out = (Body->GetSocketLocation(Chain.Last()) - Pivot).GetSafeNormal2D();
		if (Out.IsNearlyZero()) Out = GetActorRightVector();
		for (int32 Bone = 1; Bone < Chain.Num(); ++Bone)
		{
			const FVector At = Body->GetSocketLocation(Chain[Bone]);
			const FVector Along = (Body->GetSocketLocation(Chain[FMath::Min(Bone + 1, Chain.Num() - 1)])
				- Body->GetSocketLocation(Chain[Bone - 1])).GetSafeNormal();
			FVector Normal = (Up - Along * (Up | Along)).GetSafeNormal();
			Normal = Normal.IsNearlyZero() ? Out : (Normal + (Out - Along * (Out | Along)) * 0.35).GetSafeNormal();
			Path.Add(At + Normal * (Exit(At, Normal) + Lift));
		}
		Desired = Body->GetSocketLocation(Chain.Last()) + Out * 40.0f;
	}
	else
	{
		// 뼈가 없으면 머리 옆과 몸체 옆을 타고 내려간다(오른쪽, 왼쪽, 앞).
		const float Side = Index % 3 == 0 ? 1.0f : (Index % 3 == 1 ? -1.0f : 0.0f);
		const FVector Right = GetActorRightVector();
		const FVector Forward = GetActorForwardVector();
		Path.Add(Start + Up * 50.0f);
		Path.Add(Start + Right * (Side * 90.0f) + Forward * (Side == 0.0f ? 70.0f : 0.0f) + Up * 30.0f);
		Path.Add(Pivot + Right * (Side * 160.0f) + Forward * (Side == 0.0f ? 200.0f : 40.0f));
		Desired = GetActorLocation() + Right * (Side * 300.0f) + Forward * (Side == 0.0f ? 380.0f : 140.0f);
	}
	// 세 마리를 넘는 다음 묶음은 같은 다리를 타되, 앞 묶음이 내려선 자리보다 90cm씩 바깥에 내려선다.
	Desired += (Desired - GetActorLocation()).GetSafeNormal2D() * (90.0 * (Index / 3));
	FVector Landing;
	if (!FindLandingLocation(Desired, Landing))
		Landing = FVector(Desired.X, Desired.Y, GetActorLocation().Z - GetCapsuleComponent()->GetScaledCapsuleHalfHeight());
	Path.Add(Landing + Up * Lift);
	FActorSpawnParameters Params;
	Params.Owner = this;
	Params.Instigator = this;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	ATerSilkTrapSpider* Spider = GetWorld()->SpawnActor<ATerSilkTrapSpider>(SpiderClass, Start,
		FRotator(0.0, (Landing - Start).GetSafeNormal2D().Rotation().Yaw, 0.0), Params);
	if (!Spider) return;
	Spider->SetActorLocation(Start, false, nullptr, ETeleportType::TeleportPhysics);
	Spider->GetCapsuleComponent()->IgnoreActorWhenMoving(this, true);
	SpiderGroup->SetTarget(UGameplayStatics::GetPlayerPawn(this, 0));
	Spider->SetAttackGroup(SpiderGroup);
	Spider->CrawlDownCarrier(Path, CorpseSpiderCrawlSpeed);
}

namespace TerMuleFlyingPart
{
	/** 날릴 만한 작은 부품의 메시 반지름 범위(cm). */
	constexpr float MinRadius = 15.0f;
	constexpr float MaxRadius = 35.0f;
	/** 플레이어 시점 기준 방향(오른쪽에서 반시계, 도): 오른쪽 위, 왼쪽 위, 오른쪽 아래, 왼쪽 아래. 아래쪽은 낮게 깔리도록 얕다. */
	constexpr float ScreenAngles[] = { 40.0f, 145.0f, -35.0f, -145.0f, 90.0f, 0.0f, 180.0f, -90.0f };
	/** 플레이어 반대쪽(뒤)으로 조금 기울여 카메라로 날아들지 않게 한다. */
	constexpr float Depth = 0.25f;
	/** 바닥에 바로 박히지 않도록 모든 방향의 최소 월드 위쪽 성분. */
	constexpr float MinUp = 0.25f;
	constexpr float SpeedJitter = 0.15f;
	constexpr float Spin = 720.0f;
	const FName SpawnRateParam(TEXT("User.SpawnRate"));
}

void ATerMuleCarrier::SpawnWreckChunks(const FName OnlyEntry, const bool bLaunchFlyingParts)
{
	const FVector Body = GetDefaultLockOnPivotLocation();
	TArray<FTerMuleLegDebris> Configured = GetClass()->GetDefaultObject<ThisClass>()->ExecutionDebris;
	// Only the hacking execution has already torn these plates off; normal death keeps the intact head chunk.
	if (bExecutionActive && ExecutionPresentation->OpenHeadDebrisMesh)
		for (FTerMuleLegDebris& Part : Configured)
			for (FTerArmorDebrisPiece& Piece : Part.Pieces)
				if (Piece.Bone == TEXT("Head")) Piece.Mesh = ExecutionPresentation->OpenHeadDebrisMesh;
	struct FChunk
	{
		const FTerMuleLegDebris* Part = nullptr;
		TArray<FTransform, TInlineAllocator<48>> World;
		FVector Center = FVector::ZeroVector;
		int32 RootIndex = 0;
		/** 따로 떼어 날릴 조각(용접에서 뺀다). */
		TArray<int32, TInlineAllocator<4>> Flying;
	};
	TArray<FChunk, TInlineAllocator<6>> Chunks;
	// 모든 조각의 자리를 같은 프레임의 현재 자세에서 먼저 잡아 둔다(메시를 숨기기 전).
	for (const FTerMuleLegDebris& Part : Configured)
	{
		if (!OnlyEntry.IsNone() && Part.EntryId != OnlyEntry) continue;
		FChunk& Chunk = Chunks.AddDefaulted_GetRef();
		Chunk.Part = &Part;
		for (const FTerArmorDebrisPiece& Piece : Part.Pieces)
		{
			const FTransform World = GetMesh()->DoesSocketExist(Piece.Bone)
				? Piece.BoneLocalTransform * GetMesh()->GetSocketTransform(Piece.Bone) : GetMesh()->GetComponentTransform();
			Chunk.World.Add(World);
			Chunk.Center += World.GetLocation();
		}
		if (!Chunk.World.IsEmpty()) Chunk.Center /= Chunk.World.Num();
		// 가장 큰 조각을 물리 몸체로 삼고 나머지를 같은 자리에 용접해 한 덩어리로 날린다.
		const TArray<FTerArmorDebrisPiece>& Pieces = Part.Pieces;
		for (int32 Index = 1; Index < Pieces.Num(); ++Index)
			if (Pieces[Index].Mesh && (!Pieces[Chunk.RootIndex].Mesh
				|| Pieces[Index].Mesh->GetBounds().SphereRadius > Pieces[Chunk.RootIndex].Mesh->GetBounds().SphereRadius)) Chunk.RootIndex = Index;
	}
	LaunchedFlyingParts.Reset();
	int32 FlyingCount = 0;
	if (bLaunchFlyingParts && FlyingParts.Count > 0)
	{
		// 덩어리마다 작은 부품 후보를 큰 것부터 줄 세우고, 덩어리를 돌아가며 하나씩 골라 여러 자리에서 튀어나가게 한다.
		TArray<TArray<int32, TInlineAllocator<16>>, TInlineAllocator<6>> Candidates;
		int32 Longest = 0;
		for (const FChunk& Chunk : Chunks)
		{
			auto& List = Candidates.AddDefaulted_GetRef();
			const TArray<FTerArmorDebrisPiece>& Pieces = Chunk.Part->Pieces;
			for (int32 Index = 0; Index < Pieces.Num(); ++Index)
			{
				if (Index == Chunk.RootIndex || !Pieces[Index].Mesh) continue;
				const float Radius = Pieces[Index].Mesh->GetBounds().SphereRadius;
				if (Radius >= TerMuleFlyingPart::MinRadius && Radius <= TerMuleFlyingPart::MaxRadius) List.Add(Index);
			}
			List.Sort([&Pieces](const int32 A, const int32 B)
				{ return Pieces[A].Mesh->GetBounds().SphereRadius > Pieces[B].Mesh->GetBounds().SphereRadius; });
			Longest = FMath::Max(Longest, List.Num());
		}
		const int32 Wanted = FMath::Min(FlyingParts.Count, static_cast<int32>(UE_ARRAY_COUNT(TerMuleFlyingPart::ScreenAngles)));
		for (int32 Round = 0; Round < Longest && FlyingCount < Wanted; ++Round)
			for (int32 ChunkIndex = 0; ChunkIndex < Chunks.Num() && FlyingCount < Wanted; ++ChunkIndex)
				if (Candidates[ChunkIndex].IsValidIndex(Round))
				{
					Chunks[ChunkIndex].Flying.Add(Candidates[ChunkIndex][Round]);
					++FlyingCount;
				}
	}
	FActorSpawnParameters Params;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	auto Configure = [](UStaticMeshComponent* Component)
	{
		Component->SetMobility(EComponentMobility::Movable);
		Component->SetCanEverAffectNavigation(false);
		Component->SetGenerateOverlapEvents(false);
		Component->SetCollisionObjectType(ECC_PhysicsBody);
		Component->SetCollisionResponseToAllChannels(ECR_Ignore);
		Component->SetCollisionResponseToChannel(ECC_WorldStatic, ECR_Block);
		Component->SetCollisionResponseToChannel(ECC_WorldDynamic, ECR_Block);
		Component->SetCollisionResponseToChannel(TerObjectType::Obstacle, ECR_Block);
		Component->SetCollisionEnabled(ECollisionEnabled::PhysicsOnly);
	};
	for (const FChunk& Chunk : Chunks)
	{
		const TArray<FTerArmorDebrisPiece>& Pieces = Chunk.Part->Pieces;
		if (Pieces.IsEmpty()) continue;
		const int32 RootIndex = Chunk.RootIndex;
		if (!Pieces[RootIndex].Mesh) continue;
		AStaticMeshActor* Actor = GetWorld()->SpawnActor<AStaticMeshActor>(AStaticMeshActor::StaticClass(), Chunk.World[RootIndex], Params);
		if (!Actor) continue;
		Actor->SetActorTickEnabled(false);
		UStaticMeshComponent* Root = Actor->GetStaticMeshComponent();
		Configure(Root);
		Root->SetStaticMesh(Pieces[RootIndex].Mesh);
		Actor->SetActorTransform(Chunk.World[RootIndex]);
		for (int32 Index = 0; Index < Pieces.Num(); ++Index)
		{
			if (Index == RootIndex || !Pieces[Index].Mesh || Chunk.Flying.Contains(Index)) continue;
			UStaticMeshComponent* Piece = NewObject<UStaticMeshComponent>(Actor);
			Configure(Piece);
			Piece->SetStaticMesh(Pieces[Index].Mesh);
			Piece->SetWorldTransform(Chunk.World[Index]);
			Piece->RegisterComponent();
			Piece->AttachToComponent(Root, FAttachmentTransformRules(EAttachmentRule::KeepWorld, true));
		}
		const FName Id = Chunk.Part->EntryId;
		FVector Away = (Chunk.Center - Body).GetSafeNormal2D();
		if (Away.IsNearlyZero()) Away = GetActorForwardVector();
		FVector Velocity = Away * 350.0f + FVector(0, 0, 300);
		if (Id == TEXT("Head")) Velocity = GetActorForwardVector() * 350.0f + FVector(0, 0, 750);
		else if (Id == TEXT("Body")) Velocity = FVector(0, 0, 150);
		Root->SetSimulatePhysics(true);
		Root->SetPhysicsLinearVelocity(Velocity);
		Root->SetPhysicsAngularVelocityInDegrees(FMath::VRand() * (Id == TEXT("Body") ? 40.0f : 220.0f));
		Actor->SetLifeSpan(FMath::Max(ExecutionWreckLifeSpan, 0.1f));
		if (!bExecutionActive && Id != TEXT("Body"))
		{
			const bool bHead = Id == TEXT("Head");
			MulticastBlastFX(bHead ? ExplosionFX : LegBreakFX, bHead ? FinalBlastSound : ArmorBreakSound,
				Chunk.Center, FRotator::ZeroRotator, bHead ? 2.5f : 1.5f);
		}
		// The groggy death's head blast is the MULE blowing up too.
		if (!bExecutionActive && Id == TEXT("Head")) SpawnBlastShockwave(Chunk.Center, DeathShockwaveScale);
	}
	if (FlyingCount == 0) return;
	// 작은 부품은 화면 기준으로 사방(위·옆·아래쪽 낮게)에 흩어 멀리 날리고 크기에 맞는 연기 꼬리를 단다.
	// 덩어리와 같은 충돌 설정(PhysicsBody끼리 무시)이라 겹친 자리에서 시작해도 서로 밀어내지 않는다.
	// 처형 카메라는 폭발 직후 플레이어 시점으로 돌아가므로, 플레이어가 MULE을 보는 방향을 기준으로 옆으로 가로질러 날린다.
	FVector Forward = GetActorForwardVector();
	if (const APawn* Player = UGameplayStatics::GetPlayerPawn(this, 0))
		Forward = (Body - Player->GetActorLocation()).GetSafeNormal2D();
	if (Forward.IsNearlyZero()) Forward = GetActorForwardVector();
	const FVector Up = FVector::UpVector;
	const FVector Right = FVector::CrossProduct(Up, Forward).GetSafeNormal();
	int32 Launched = 0;
	for (const FChunk& Chunk : Chunks)
	{
		for (const int32 Index : Chunk.Flying)
		{
			const FTerArmorDebrisPiece& Source = Chunk.Part->Pieces[Index];
			AStaticMeshActor* Actor = GetWorld()->SpawnActor<AStaticMeshActor>(AStaticMeshActor::StaticClass(), Chunk.World[Index], Params);
			if (!Actor) continue;
			Actor->SetActorTickEnabled(false);
			UStaticMeshComponent* Root = Actor->GetStaticMeshComponent();
			Configure(Root);
			Root->SetStaticMesh(Source.Mesh);
			Actor->SetActorTransform(Chunk.World[Index]);
			const float Angle = FMath::DegreesToRadians(TerMuleFlyingPart::ScreenAngles[Launched]);
			FVector Direction = Right * FMath::Cos(Angle) + Up * FMath::Sin(Angle)
				+ Forward * TerMuleFlyingPart::Depth;
			Direction.Normalize();
			Direction.Z = FMath::Max(Direction.Z, TerMuleFlyingPart::MinUp);
			Direction.Normalize();
			const float Speed = FlyingParts.Speed * (1.0f + FMath::FRandRange(-TerMuleFlyingPart::SpeedJitter, TerMuleFlyingPart::SpeedJitter));
			Root->SetSimulatePhysics(true);
			Root->SetPhysicsLinearVelocity(Direction * Speed);
			Root->SetPhysicsAngularVelocityInDegrees(FMath::VRand() * TerMuleFlyingPart::Spin);
			Actor->SetLifeSpan(FMath::Max(ExecutionWreckLifeSpan, 0.1f));
			LaunchedFlyingParts.Add(Actor);
			++Launched;
			if (!FlyingParts.SmokeTrailFX) continue;
			UNiagaraComponent* Smoke = TrackMuleEffect(UNiagaraFunctionLibrary::SpawnSystemAttached(FlyingParts.SmokeTrailFX, Root, NAME_None,
				FVector::ZeroVector, FRotator::ZeroRotator, EAttachLocation::SnapToTarget, true));
			if (!Smoke) continue;
			Smoke->SetUsingAbsoluteScale(true);
			Smoke->SetWorldScale3D(FVector(FMath::Clamp(Source.Mesh->GetBounds().SphereRadius * FlyingParts.SmokeScalePerCm,
				FlyingParts.SmokeScaleMin, FMath::Max(FlyingParts.SmokeScaleMin, FlyingParts.SmokeScaleMax))));
			Smoke->SetVariableFloat(TerMuleFlyingPart::SpawnRateParam, FlyingParts.SmokeSpawnRate);
			// 정해진 시간 뒤 방출만 멈춘다(남은 연기는 수명대로 흩어진다).
			FTimerHandle StopSmoke;
			GetWorld()->GetTimerManager().SetTimer(StopSmoke, FTimerDelegate::CreateWeakLambda(Smoke, [Smoke] { Smoke->Deactivate(); }),
				FMath::Max(FlyingParts.SmokeTime, 0.01f), false);
		}
	}
}

void ATerMuleCarrier::Tick(const float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (!HasAuthority())
	{
		if (JumpPlaybackStart >= 0.0)
		{
			if (const AGameStateBase* State = GetWorld()->GetGameState())
			{
				const float Elapsed = FMath::Max(0.0, State->GetServerWorldTimeSeconds() - JumpPlaybackStart);
				const bool bStarting = !bShowingJumpPose;
				SetJumpPlaybackTime(Elapsed);
				if (Elapsed < SlamCrouchTime)
				{
					if (bStarting) StartAttackWarning();
					UpdateAttackWarning(FMath::Max(0.0f, Elapsed - AttackWarningElapsed));
				}
				else if (AttackWarningLit >= 0) StopAttackWarning();
			}
		}
		else if (bShowingJumpPose)
		{
			StopAttackWarning();
			StopJumpPlayback();
		}
		return;
	}
	if (bMeleeLoopForCheat && GetWorld()->IsPaused()) return;
	if (bDestroyed)
	{
		UpdateCorpse(DeltaSeconds);
		return;
	}
	UpdateLegDamageFX(DeltaSeconds);
	// 두 앞다리를 잃고 그로기에서 다시 서면 비상 상태: 사이렌 불과 비상 거미.
	UpdateEmergency(DeltaSeconds);
	if (bDestroyed) return;
	if (IsInEmergency())
	{
		if (APawn* Player = UGameplayStatics::GetPlayerPawn(this, 0)) UpdateEscapeMovement(*Player, DeltaSeconds);
		UpdateBodyPresentation(DeltaSeconds);
		return;
	}
	if (bDowned)
	{
		UpdateBodyPresentation(DeltaSeconds);
		return;
	}
	if (bMeleeLoopForCheat && !bExecutionActive)
	{
		StopNavigationFollow();
		bTurningWithLegs = false;
		BeginEngagement();
		if ((BrokenLegMask & 3) == 0 && LegBreakReactionElapsed >= 1.2f && !IsFlinching())
		{
			if (SlamPhase == ETerMuleSlamPhase::None && WakeProgress >= 1.0f && GetWorld()->GetTimeSeconds() >= AttackIdleUntil)
			{
				if (!BulldozerLoopTarget.IsValid()) BulldozerLoopTarget = UGameplayStatics::GetPlayerPawn(this, 0);
				if (BulldozerLoopTarget.IsValid())
				{
					if (!GetActorTransform().Equals(BulldozerLoopStart))
						bResetGaitOnLoopReturn = SetActorTransform(BulldozerLoopStart, false, nullptr, ETeleportType::TeleportPhysics);
					if (HomingLoopStep != INDEX_NONE)
					{
						PreviewMeleeAttack = TerMulePrivate::HomingLoopAttacks[HomingLoopStep];
						HomingLoopStep = (HomingLoopStep + 1) % UE_ARRAY_COUNT(TerMulePrivate::HomingLoopAttacks);
						UE_LOG(LogTemp, Display, TEXT("MULE homing loop: %s"), *StaticEnum<ETerMuleSlamPhase>()->GetNameStringByValue(
							static_cast<int64>(PreviewMeleeAttack)));
					}
					if (PreviewMeleeAttack == ETerMuleSlamPhase::StompSweep) BeginStompSweep(BulldozerLoopTarget.Get());
					else if (PreviewMeleeAttack == ETerMuleSlamPhase::ComboStomp) BeginComboStomp(BulldozerLoopTarget.Get());
					else if (PreviewMeleeAttack == ETerMuleSlamPhase::HeavyPlant) BeginHeavyPlant(BulldozerLoopTarget.Get());
					else BeginBulldozer(BulldozerLoopTarget.Get());
				}
			}
			if (IsBulldozerPhase() || SlamPhase == ETerMuleSlamPhase::ComboStomp
				|| SlamPhase == ETerMuleSlamPhase::StompSweep || SlamPhase == ETerMuleSlamPhase::HeavyPlant)
			{
				UpdateSlam(DeltaSeconds);
			}
		}
		else if (SlamPhase != ETerMuleSlamPhase::None) CancelAttackForArmorBreak();
		UpdateBodyPresentation(DeltaSeconds);
		return;
	}
	if (IsDeployingArmorSpiders() && SlamPhase != ETerMuleSlamPhase::Air)
	{
		CancelAttackForArmorBreak();
		StopNavigationFollow();
		bTurningWithLegs = false;
		UpdateArmorSpiderDeployment(DeltaSeconds);
		UpdateBodyPresentation(DeltaSeconds);
		return;
	}
	UpdateDeployment(DeltaSeconds);
	if (SlamPhase != ETerMuleSlamPhase::None)
	{
		// 장갑이 터져(다리 파괴 반응이나 앞발을 드는 움찔) 휘청이면 하던 공격을 버리고, 반응이 끝나도 바로 다시 공격하지 않는다.
		// 공중에 뜬 내려찍기만 착지까지 간다(착지 회복은 이어서 끊긴다).
		if (SlamPhase != ETerMuleSlamPhase::Air && (LegBreakReactionElapsed < 1.2f || IsFlinching())) CancelAttackForArmorBreak();
		else
		{
			UpdateSlam(DeltaSeconds);
			UpdateBodyPresentation(DeltaSeconds);
			return;
		}
	}
	// 앞발을 들었다 내려놓는 중에도(착지 회복보다 길 수 있다) 걷거나 공격하지 않고 제자리에 선다.
	const double Now = GetWorld()->GetTimeSeconds();
	if (LegBreakReactionElapsed < 1.2f || IsFlinching() || Now < AttackIdleUntil)
	{
		StopNavigationFollow();
		bTurningWithLegs = false;
		UpdateBodyPresentation(DeltaSeconds);
		return;
	}
	if (bStompFollowUpPending)
	{
		bStompFollowUpPending = false;
		if (SlamTarget.IsValid() && !bExecutionActive && (BrokenLegMask & 3) == 0)
		{
			BeginSlam(SlamTarget.Get());
			UpdateBodyPresentation(DeltaSeconds);
			return;
		}
	}
	APawn* Player = UGameplayStatics::GetPlayerPawn(this, 0);
	const double Distance = IsValid(Player) ? FVector::Dist2D(Player->GetActorLocation(), GetActorLocation()) : UE_BIG_NUMBER;
	// 처음 인지한 뒤에는 멀어져도 계속 따라간다.
	if (!IsValid(Player) || (!bEngaged && Distance > AggroRadius))
	{
		UpdateBodyPresentation(DeltaSeconds);
		StopNavigationFollow();
		return;
	}
	BeginEngagement();
	SpiderGroup->SetTarget(Player);
	const FVector Direction = (Player->GetActorLocation() - GetActorLocation()).GetSafeNormal2D();
	if (WakeProgress >= 1.0f && DeploymentPhase == ETerMuleDeploymentPhase::Idle)
	{
		const bool bTranslating = UpdateNavigationFollow(Player, Distance);
		UpdateFacing(Direction, DeltaSeconds, bTranslating);
	}
	else StopNavigationFollow();
	UpdateBodyPresentation(DeltaSeconds);
	if (DeploymentPhase != ETerMuleDeploymentPhase::Idle) return;
	HasLiveTraps();
	if (bWaitingForWaveEnd && LiveTraps.IsEmpty())
	{
		bWaitingForWaveEnd = false;
		NextDeploymentTime = Now + FMath::Max(DeploymentCooldown, 0.0f);
	}
	// 오류 베티가 모두 소모·소멸됐는데 장갑이 남아 있으면, 남은 정상 지뢰와 상관없이 쿨다운 뒤 지뢰를 리필한다.
	if (!bMineRefillPending && ShouldRefillMines())
	{
		bMineRefillPending = true;
		bWaitingForWaveEnd = false;
		NextDeploymentTime = Now + FMath::Max(DeploymentCooldown, 0.0f);
	}
	// 비상 상태에서는 일반 지뢰 살포를 쉬고 비상 거미만 뿌린다.
	if (Now >= NextDeploymentTime && (LiveTraps.IsEmpty() || bMineRefillPending) && !IsInEmergency()
		&& (WakeProgress < 1.0f || FVector::DotProduct(GetActorForwardVector(), Direction) > 0.9))
	{
		// 남은 트랩이 있는 채로 하는 리필은 지뢰만 다시 뿌린다. 다 사라진 뒤의 웨이브는 예전처럼 거미도 부른다.
		if (bMineRefillPending && !LiveTraps.IsEmpty()) DeployMines();
		else DeployTraps();
	}
	else if (WakeProgress >= 1.0f && (BrokenLegMask & 3) == 0
		&& FVector::DotProduct(GetActorForwardVector(), Direction) > 0.9)
	{
		const bool bUseLegacyAttacks = TerMulePrivate::CVarLegacyAttacks.GetValueOnGameThread() != 0;
		const bool bInStompReach = IsInStompReach(Player->GetActorLocation(), LastMeleeAttack == ETerMuleSlamPhase::StompSweep);
		const bool bCanBulldoze = Now >= NextStompTime && Now >= NextBulldozerTime
			&& IsInBulldozerReach(Player->GetActorLocation() - GetActorForwardVector().GetSafeNormal2D() * Ter::MuleRig::BulldozerSlamTravel);
		if (Now >= NextStompTime && (bInStompReach || bCanBulldoze))
		{
			if (bInStompReach && LastMeleeAttack == ETerMuleSlamPhase::ComboStomp) BeginStompSweep(Player);
			else if (bInStompReach && LastMeleeAttack == ETerMuleSlamPhase::StompSweep) BeginHeavyPlant(Player);
			else if (bUseLegacyAttacks && bInStompReach && LastMeleeAttack == ETerMuleSlamPhase::HeavyPlant) BeginStomp(Player);
			else if (bInStompReach && (LastMeleeAttack == ETerMuleSlamPhase::BulldozerWindup ||
				(LastMeleeAttack == ETerMuleSlamPhase::StompRaise && !bCanBulldoze))) BeginComboStomp(Player);
			else if (bCanBulldoze) BeginBulldozer(Player);
			else if (bUseLegacyAttacks) BeginStomp(Player);
			else BeginComboStomp(Player);
		}
		else if (Now >= NextSlamTime && !bInStompReach && Distance >= SlamMinDistance
			&& GetJumpTravelTo(*Player, Direction).SizeSquared2D() <= FMath::Square(static_cast<double>(SlamMaxDistance))) BeginSlam(Player);
	}
}

bool ATerMuleCarrier::IsInEmergency() const
{
	// 두 앞다리를 잃고 그로기에서 다시 선 뒤.
	return !bDestroyed && !bExecutionActive && (BrokenLegMask & 3) == 3 && bCollapsedOnce && !bDowned && !bRecovering;
}

void ATerMuleCarrier::UpdateEmergency(const float DeltaSeconds)
{
	if (!IsInEmergency())
	{
		NextEmergencySpiderTime = 0.0;
		if (bEmergencyLightOn)
		{
			bEmergencyLightOn = false;
			EmergencyLight->SetIntensity(0.0f);
			EmergencyLight->SetVisibility(false);
		}
		return;
	}
	if (EscapeDeadline < 0.0) BeginEscape();
	if (AdvanceEscapeClock())
	{
		DestroyMule();
		return;
	}
	// 사이렌처럼 천천히 밝아졌다 꺼진다.
	EmergencyElapsed += DeltaSeconds;
	if (!bEmergencyLightOn)
	{
		bEmergencyLightOn = true;
		EmergencyElapsed = 0.0f;
		EmergencyWaveCount = 0;
		EmergencyLight->SetLightColor(EmergencyLightColor);
		EmergencyLight->SetAttenuationRadius(EmergencyLightRadius);
		EmergencyLight->SetVisibility(true);
	}
	const float Pulse = 0.5f * (1.0f - FMath::Cos(2.0f * UE_PI * EmergencyElapsed / FMath::Max(EmergencyLightPeriod, 0.1f)));
	const float LastSecond = FMath::Clamp(static_cast<float>(GetWorld()->GetTimeSeconds() - EscapeDeadline + 1.0), 0.f, 1.f);
	const float Signal = EscapeDropCount == TerMulePrivate::EscapeDurationSeconds - 1 ? 1.0f - FMath::SmoothStep(0.35f, 1.0f, LastSecond) : Pulse;
	EmergencyLight->SetIntensity(EmergencyLightIntensity * Signal);
	// 다시 선 순간부터 간격을 재고, 양옆의 낮은 사출구를 연다.
	const double Now = GetWorld()->GetTimeSeconds();
	if (NextEmergencySpiderTime <= 0.0)
	{
		NextEmergencySpiderTime = Now + FMath::Max(EmergencySpiderInterval, 0.1f);
		return;
	}
	if (Now < NextEmergencySpiderTime) return;
	NextEmergencySpiderTime = Now + FMath::Max(EmergencySpiderInterval, 0.1f);
	LaunchEmergencySpiders();
}

void ATerMuleCarrier::BeginEscape()
{
	EscapeDeadline = GetWorld()->GetTimeSeconds() + TerMulePrivate::EscapeDurationSeconds;
	NextRearKickTime = GetWorld()->GetTimeSeconds() + 0.6;
	StopNavigationFollow();
	// The physical hull resolves contact with Ellie. The locomotion capsule must not step onto her while the kick is braced.
	GetCapsuleComponent()->SetCollisionResponseToChannel(TerObjectType::Player, ECR_Ignore);
	GetCharacterMovement()->MaxWalkSpeed = FMath::Max(FollowSpeed, 330.f);
}

bool ATerMuleCarrier::AdvanceEscapeClock()
{
	constexpr int32 TotalDrops = TerMulePrivate::EscapeDurationSeconds; // One drop per elapsed second.
	const int32 Due = FMath::Clamp(TotalDrops - FMath::CeilToInt(EscapeDeadline - GetWorld()->GetTimeSeconds()), 0, TotalDrops);
	bEscapeTimedOut = Due == TotalDrops;
	while (EscapeDropCount < Due)
	{
		++EscapeDropCount;
		DropEscapeNux(5);
	}
	return bEscapeTimedOut;
}

void ATerMuleCarrier::DropEscapeNux(const int32 Amount)
{
	const double Side = EscapeDropCount % 2 == 0 ? 1.0 : -1.0;
	const FVector Rear = -GetActorForwardVector();
	const FVector Out = GetActorRightVector() * Side;
	const FVector Origin = GetActorLocation() + Rear * TerMulePrivate::RewardDropRearOffset + Out * 82.0;
	const FTransform Transform(GetActorRotation(), Origin);
	if (ATerMuleNuxDrop* Chip = GetWorld()->SpawnActorDeferred<ATerMuleNuxDrop>(ATerMuleNuxDrop::StaticClass(),
		Transform, this, this, ESpawnActorCollisionHandlingMethod::AlwaysSpawn))
	{
		Chip->Launch(Amount, Rear * 150.0 + Out * 85.0 + FVector::UpVector * 60.0);
		UGameplayStatics::FinishSpawningActor(Chip, Transform);
	}
}

void ATerMuleCarrier::UpdateEmergencyFrontBlock()
{
	const FVector Center = GetActorLocation();
	const FVector Forward = GetActorForwardVector().GetSafeNormal2D();
	const UCapsuleComponent* Body = GetCapsuleComponent();
	const double RootRadius = 0.5 * Body->GetScaledCapsuleRadius();
	const FSphere Gap[] = {
		FSphere(Center + Forward * RootRadius, RootRadius),
		FSphere(GetPosedFootContact(0), 16.0),
		FSphere(GetPosedFootContact(1), 16.0)
	};
	// Grow from the chest to the two planted stumps as the escape begins.
	const double Elapsed = GetWorld()->GetTimeSeconds() + TerMulePrivate::EscapeDurationSeconds - EscapeDeadline;
	const double Expansion = FMath::SmoothStep(0.0, 0.25, Elapsed);
	DiveCollider->BeginDive(*this, /*bReplaceBodyCollision=*/false);
	DiveCollider->FitPose(Gap, Center.Z - Body->GetScaledCapsuleHalfHeight(), RootRadius, Expansion);

	ACharacter* Player = UGameplayStatics::GetPlayerCharacter(this, 0);
	if (!Player || Player->GetAttachParentActor()) return;
	const UCapsuleComponent* Capsule = Player->GetCapsuleComponent();
	if (!Capsule->IsQueryCollisionEnabled()) return;
	const FVector Position = Capsule->GetComponentLocation();
	// Clear an occupied gap forwards on entry. During turns let the nearest edge slide past Ellie.
	const FVector Exit = Expansion < 1.0 && FVector::DotProduct(Position - Center, Forward) > 0.0 ? Forward : FVector::ZeroVector;
	double Enter, Leave;
	FVector Push;
	if (DiveCollider->ClipContact(Position, Capsule->GetScaledCapsuleRadius(), Capsule->GetScaledCapsuleHalfHeight(),
		Enter, Leave, Push, Exit) && !Push.IsNearlyZero())
		TerMulePrivate::MovePastArmor(*Player, *this, Push);
}

void ATerMuleCarrier::PickEscapeGoal(const APawn& Player)
{
	const FVector Feet = GetCharacterMovement()->GetActorFeetLocation();
	const FVector Away = (Feet - Player.GetActorLocation()).GetSafeNormal2D();
	const FVector Heading = Away.IsNearlyZero() ? GetActorForwardVector() : Away;
	const double Side = FVector::DotProduct(Player.GetActorLocation() - Feet, GetActorRightVector()) > 0.0 ? -1.0 : 1.0;
	const bool bChangingLane = NextEscapeGoalTime > 0.0;
	NextEscapeGoalTime = GetWorld()->GetTimeSeconds() + 0.5;
	EscapeGoal = Feet;
	UNavigationSystemV1* Nav = FNavigationSystem::GetCurrent<UNavigationSystemV1>(GetWorld());
	const FNavAgentProperties& Agent = GetNavAgentPropertiesRef();
	FNavLocation Start;
	if (!Nav || !Nav->ProjectPointToNavigation(Feet, Start, FVector(65, 65, 220), &Agent)) return;
	const double Angles[] = {bChangingLane ? 32.0 : 0.0, -40.0, 65.0, -80.0, 110.0, -125.0};
	for (const double Angle : Angles)
	{
		const FVector Direction = Heading.RotateAngleAxis(Side * Angle, FVector::UpVector);
		const FVector End = Start.Location + Direction * 1150.0;
		FVector Edge;
		const bool bBlocked = UNavigationSystemV1::NavigationRaycast(this, Start.Location, End, Edge, nullptr, GetController());
		const FVector Candidate = bBlocked ? Edge - Direction * 110.0 : End;
		FNavLocation Goal;
		if (FVector::DotProduct(Candidate - Start.Location, Direction) < 300.0 ||
			!Nav->ProjectPointToNavigation(Candidate, Goal, FVector(80, 80, 260), &Agent)) continue;
		EscapeGoal = Goal.Location;
		NextEscapeGoalTime = GetWorld()->GetTimeSeconds() + 1.8;
		return;
	}
}

namespace
{
	constexpr double RearKickStarts[] = {0.36, 0.94};
	constexpr double RearKickPlant = 1.42;
	constexpr double RearKickEnd = 1.78;
}

void ATerMuleCarrier::UpdateEscapeMovement(APawn& Player, float DeltaSeconds)
{
	const FVector Relative = GetActorTransform().InverseTransformPositionNoScale(Player.GetActorLocation());
	const double Now = GetWorld()->GetTimeSeconds();
	if (RearKickLeg == INDEX_NONE && Now >= NextRearKickTime && Relative.X < -115.0 && Relative.X > -535.0
		&& FMath::Abs(Relative.Y) < 335.0 && FMath::Abs(Relative.Z) < 245.0)
	{
		RearKickLeg = Relative.Y <= 0.0 ? 2 : 3;
		RearKickLateral = FMath::Clamp(-Relative.Y - Ter::MuleRig::GetToeTipRest(RearKickLeg).X, -140.0, 140.0);
		RearKickElapsed = RearKickSampleTime = 0.0;
		MulticastAttackSound(WindupSound, GetActorLocation());
		LastRearKickHit = INDEX_NONE;
		bHasRearToe = false;
	}
	if (RearKickLeg != INDEX_NONE)
	{
		RearKickElapsed += DeltaSeconds;
		const double T = RearKickElapsed;
		for (const double Kick : RearKickStarts)
			if (T - DeltaSeconds < Kick && T >= Kick) MulticastAttackSound(DriveSound, GetActorLocation());
		const double Lift = FMath::SmoothStep(0.12, RearKickStarts[0], T) * (1.0 - FMath::SmoothStep(RearKickPlant, RearKickEnd, T));
		const double First = T - RearKickStarts[0], Second = T - RearKickStarts[1];
		const double FlickOut = FMath::SmoothStep(0.0, 0.19, First) * (1.0 - FMath::SmoothStep(0.19, 0.54, First));
		const double FlickIn = FMath::SmoothStep(0.0, 0.22, Second) * (1.0 - FMath::SmoothStep(0.22, 0.54, Second));
		// Fold back along the outside of the first arc, then whip the raised sole back across the rear quarter.
		const double Outside = FMath::SmoothStep(0.03, 0.30, First) * (1.0 - FMath::SmoothStep(-0.04, 0.22, Second));
		const double Tuck = FMath::SmoothStep(0.23, 0.49, First) * (1.0 - FMath::SmoothStep(0.0, 0.20, Second));
		const double Side = RearKickLeg == 2 ? 1.0 : -1.0;
		const double Lateral = RearKickLateral * (FlickOut + FlickIn) + Side * (74.0 * Outside - 34.0 * FlickIn);
		const double Z = 73.0 * Lift + 28.0 * FlickOut + 48.0 * Tuck + 48.0 * FlickIn;
		RearKickOffset = FVector(Lateral, 33.0 * Lift - 219.0 * FlickOut - 245.0 * FlickIn, Side * Z);
		if (T < RearKickEnd) return;
		RearKickOffset = FVector::ZeroVector;
		RearKickLeg = INDEX_NONE;
		NextRearKickTime = Now + 1.6;
		NextEscapeGoalTime = Now;
	}
	const bool bAtGoal = FVector::DistSquared2D(GetActorLocation(), EscapeGoal) < FMath::Square(180.0);
	if (NextEscapeGoalTime <= 0.0 || (Now >= NextEscapeGoalTime && (bAtGoal || Relative.X > -100.0
		|| Relative.SizeSquared2D() < FMath::Square(800.0) || GetVelocity().SizeSquared2D() < 100.0)))
		PickEscapeGoal(Player);
	const FVector ToGoal = EscapeGoal - GetActorLocation();
	if (ToGoal.SizeSquared2D() < FMath::Square(100.0)) return;
	const FVector Direction = ToGoal.GetSafeNormal2D();
	SetActorRotation(FMath::RInterpConstantTo(GetActorRotation(), FRotator(0.0, Direction.Rotation().Yaw, 0.0), DeltaSeconds, 108.f));
	BodyAimYaw = FMath::FInterpConstantTo(BodyAimYaw, 0.f, DeltaSeconds, 75.f);
	const double Alignment = FVector::DotProduct(Direction, GetActorForwardVector());
	AddMovementInput(Direction, FMath::SmoothStep(0.58, 0.95, Alignment));
}

void ATerMuleCarrier::CheckRearKickContact(UControlRigComponent& Component)
{
	const int32 Leg = RearKickLeg;
	static const FName SoleBones[] = {TEXT("Leg_BL_Lower01"), TEXT("Leg_BR_Lower01")};
	const FName Sole = SoleBones[Leg - 2];
	const FVector Local = Component.GetInitialBoneTransform(Sole).InverseTransformPosition(Ter::MuleRig::GetToeTipRest(Leg));
	const FVector Toe = Component.GetComponentTransform().TransformPosition(Component.GetBoneTransform(Sole).TransformPosition(Local));
	APawn* Player = UGameplayStatics::GetPlayerPawn(this, 0);
	if (bHasRearToe && Player && RearKickElapsed > RearKickSampleTime)
	{
		for (int32 Beat = 0; Beat < UE_ARRAY_COUNT(RearKickStarts); ++Beat)
		{
			const double Start = RearKickStarts[Beat], End = Start + 0.23;
			if (LastRearKickHit == Beat || RearKickElapsed < Start || RearKickSampleTime >= End) continue;
			const double Dt = RearKickElapsed - RearKickSampleTime;
			const FVector From = FMath::Lerp(PreviousRearToe, Toe, FMath::Clamp((Start - RearKickSampleTime) / Dt, 0.0, 1.0));
			const FVector To = FMath::Lerp(PreviousRearToe, Toe, FMath::Clamp((End - RearKickSampleTime) / Dt, 0.0, 1.0));
			const double Radius = Player->GetSimpleCollisionRadius();
			const FVector Axis(0, 0, FMath::Max(0.0, Player->GetSimpleCollisionHalfHeight() - Radius));
			FVector FootContact, PawnContact;
			FMath::SegmentDistToSegmentSafe(From, To, Player->GetActorLocation() - Axis, Player->GetActorLocation() + Axis, FootContact, PawnContact);
			if (FVector::DistSquared(FootContact, PawnContact) > FMath::Square(70.0 + Radius)) continue;
			LastRearKickHit = Beat;
			FTerCombatHitDispatchParams Hit = MakeStompHit(Player, FootContact);
			static const FName Ids[] = {TEXT("MuleRearKick1"), TEXT("MuleRearKick2")};
			static_assert(UE_ARRAY_COUNT(Ids) == UE_ARRAY_COUNT(RearKickStarts));
			Hit.HitId = Ids[Beat];
			Hit.AttackDirection = (Player->GetActorLocation() - GetActorLocation()).GetSafeNormal2D();
			Hit.HitResult.ImpactNormal = -Hit.AttackDirection;
			Hit.FixedDamage *= 0.5f;
			Hit.AttackType = ETerAttackType::Strong;
			Hit.ReactionStage = TerCombatGameplayTags::Reaction_Falldown;
			FTerCombatHitDispatcher::Dispatch(Hit);
		}
	}
	bHasRearToe = true;
	PreviousRearToe = Toe;
	RearKickSampleTime = RearKickElapsed;
}

void ATerMuleCarrier::LaunchEmergencySpiders()
{
	if (!SpiderClass) return;
	HasLiveTraps();
	EmergencySpiders.RemoveAll([](const TWeakObjectPtr<ATerSilkTrapSpider>& Spider)
	{
		return !Spider.IsValid() || Spider->GetTrapState() == ETerSilkTrapState::Dead;
	});
	const int32 Count = FMath::Min(FMath::Max(EmergencySpiderCount, 0), FMath::Max(EmergencySpiderMaxAlive, 0) - EmergencySpiders.Num());
	if (Count <= 0) return;
	SpiderGroup->SetTarget(UGameplayStatics::GetPlayerPawn(this, 0));
	const FVector Center = GetActorLocation();
	const FVector Forward = GetActorForwardVector().GetSafeNormal2D();
	const FVector Right = GetActorRightVector().GetSafeNormal2D();
	for (int32 Index = 0; Index < Count; ++Index)
	{
		const int32 Side = (EmergencyWaveCount + Index) % 2 == 0 ? -1 : 1;
		const FVector Desired = Center + Right * (Side * FMath::Max(210.0f, EmergencySideDistance + FMath::FRandRange(-45.0f, 45.0f)))
			- Forward * FMath::FRandRange(60.0f, 180.0f);
		FVector Landing;
		if (!FindLandingLocation(Desired, Landing))
			Landing = FVector(Desired.X, Desired.Y, Center.Z - GetCapsuleComponent()->GetScaledCapsuleHalfHeight());
		if (ATerSilkTrapSpider* Spider = Cast<ATerSilkTrapSpider>(SpawnTrap(SpiderClass, Landing, false, Side)))
		{
			const FVector Port = Spider->GetActorLocation();
			Spider->SetActorRotation((Landing - Port).GetSafeNormal2D().Rotation());
			Spider->UnfoldFromSidePort(TerMulePrivate::EscapeSpiderFlightTime);
			if (RiseSteamFX && CanEmitSteam())
			{
				if (TrackMuleEffect(UNiagaraFunctionLibrary::SpawnSystemAtLocation(this, RiseSteamFX, Port,
					FRotationMatrix::MakeFromZ(Right * Side - FVector::UpVector * 0.3).Rotator(), FVector(0.65), true, true, ENCPoolMethod::AutoRelease)))
					PlaySteamSound(Port);
			}
			Spider->SetAttackGroup(SpiderGroup);
			EmergencySpiders.Add(Spider);
		}
	}
	++EmergencyWaveCount;
}

void ATerMuleCarrier::DetonateNextCorpseMine()
{
	while (!CorpseMinesToDetonate.IsEmpty())
	{
		ATerSilkTrap* Mine = CorpseMinesToDetonate[0].Get();
		CorpseMinesToDetonate.RemoveAt(0);
		if (!IsValid(Mine) || Mine->GetTrapState() == ETerSilkTrapState::Dead) continue;
		Mine->DetonateForCheat();
		break;
	}
	if (CorpseMinesToDetonate.IsEmpty()) return;
	GetWorldTimerManager().SetTimer(CorpseMineTimer, this, &ThisClass::DetonateNextCorpseMine,
		FMath::Max(CorpseMineDetonationInterval, 0.01f) * FMath::FRandRange(0.5f, 1.5f), false);
}

bool ATerMuleCarrier::HasLiveTraps()
{
	LiveTraps.RemoveAllSwap([](const TWeakObjectPtr<ATerSilkTrap>& Trap)
	{
		return !Trap.IsValid() || Trap->GetTrapState() == ETerSilkTrapState::Dead;
	});
	return !LiveTraps.IsEmpty();
}

void ATerMuleCarrier::BeginEngagement()
{
	if (bEngaged) return;
	bEngaged = true;
	for (float& Progress : RiseSteamProgress) Progress = FMath::FRandRange(0.12f, 0.8f);
	NextDeploymentTime = GetWorld()->GetTimeSeconds() + FMath::Max(FirstLaunchDelay, 0.0f);
	NextSlamTime = GetWorld()->GetTimeSeconds() + FMath::Max(SlamCooldown, 0.0f) * 0.5;
}

void ATerMuleCarrier::StopNavigationFollow()
{
	if (AAIController* AI = Cast<AAIController>(GetController()); AI && AI->GetMoveStatus() != EPathFollowingStatus::Idle)
		AI->StopMovement();
	if (!GetVelocity().IsNearlyZero() || !GetCharacterMovement()->GetCurrentAcceleration().IsNearlyZero())
		GetCharacterMovement()->StopMovementImmediately();
	ConsumeMovementInputVector();
}

double ATerMuleCarrier::GetStompApproachDistance() const
{
	// Leave the 75cm stop band plus 25cm inside both the actual strike and the jump boundary.
	FVector Feet[2];
	GetStompFootprint(Feet, LastMeleeAttack == ETerMuleSlamPhase::StompSweep);
	const FVector Front = (Feet[0] + Feet[1]) * 0.5;
	const double HalfGapSq = FVector::DistSquared2D(Feet[0], Front);
	const double CenterlineReach = FMath::Sqrt(FMath::Max(0.0, FMath::Square(static_cast<double>(StompRadius)) - HalfGapSq));
	const double Reach = FVector::DotProduct(Front - GetActorLocation(), GetActorForwardVector().GetSafeNormal2D()) + CenterlineReach;
	const double Distance = FMath::Min3(static_cast<double>(FollowStopDistance), static_cast<double>(SlamMinDistance) - 100.0, Reach - 100.0);
	return FMath::Max(Distance, 100.0);
}

bool ATerMuleCarrier::UpdateNavigationFollow(const AActor* Target, const double Distance)
{
	AAIController* AI = Cast<AAIController>(GetController());
	const double ApproachDistance = GetStompApproachDistance();
	// The existing distance band applies to both approach and retreat.
	if (!AI || !IsValid(Target) || FMath::Abs(Distance - ApproachDistance) <= 75.0)
	{
		StopNavigationFollow();
		return false;
	}
	const double Now = GetWorld()->GetTimeSeconds();
	if (Now >= NextNavigationFollowTime)
	{
		NextNavigationFollowTime = Now + 0.35;
		UNavigationSystemV1* Navigation = FNavigationSystem::GetCurrent<UNavigationSystemV1>(GetWorld());
		const FVector Feet = GetCharacterMovement()->GetActorFeetLocation();
		const FVector Direction = (Target->GetActorLocation() - GetActorLocation()).GetSafeNormal2D();
		FVector Goal = Target->GetActorLocation() - Direction * ApproachDistance;
		Goal.Z -= Target->GetSimpleCollisionHalfHeight();
		FNavLocation StartOnNav, GoalOnNav;
		const FNavAgentProperties& Agent = GetNavAgentPropertiesRef();
		// Do not snap a MULE outside the navmesh onto a distant island, or fall back to direct movement.
		if (!Navigation || !Navigation->ProjectPointToNavigation(Feet, StartOnNav, FVector(50, 50, 200), &Agent)
			|| !Navigation->ProjectPointToNavigation(Goal, GoalOnNav, FVector(100, 100, 200), &Agent))
		{
			StopNavigationFollow();
			return false;
		}
		if (AI->GetMoveStatus() != EPathFollowingStatus::Moving || FVector::DistSquared2D(GoalOnNav.Location, NavigationFollowGoal) > FMath::Square(75.0))
		{
			FAIMoveRequest Request(GoalOnNav.Location);
			Request.SetUsePathfinding(true);
			Request.SetProjectGoalLocation(false);
			Request.SetRequireNavigableEndLocation(true);
			Request.SetAllowPartialPath(false);
			Request.SetAcceptanceRadius(25.0f);
			Request.SetReachTestIncludesAgentRadius(false);
			Request.SetReachTestIncludesGoalRadius(false);
			Request.SetCanStrafe(true);
			NavigationFollowGoal = GoalOnNav.Location;
			if (AI->MoveTo(Request).Code != EPathFollowingRequestResult::RequestSuccessful)
			{
				StopNavigationFollow();
				return false;
			}
		}
	}
	return AI->GetMoveStatus() == EPathFollowingStatus::Moving;
}

void ATerMuleCarrier::UpdateFacing(const FVector& Direction, const float DeltaSeconds, const bool bTranslating)
{
	if (Direction.IsNearlyZero()) return;
	const float TargetYaw = Direction.Rotation().Yaw;
	const float Threshold = FMath::Clamp(BodyTurnThreshold, 1.0f, 45.0f);
	const float StopAngle = FMath::Clamp(BodyTurnStopAngle, 0.0f, Threshold * 0.5f);
	const float Error = FMath::FindDeltaAngleDegrees(GetActorRotation().Yaw, TargetYaw);
	if (bTranslating) bTurningWithLegs = false;
	else if (FMath::Abs(Error) > Threshold) bTurningWithLegs = true;
	else if (FMath::Abs(Error) <= StopAngle) bTurningWithLegs = false;
	// 내려찍기 착지 직후에는 몸통을 먼저 비틀지 않고 다리로 천천히 돌아선다.
	const bool bSettling = GetWorld()->GetTimeSeconds() < SlamSettleEndTime;
	if (bTranslating || bTurningWithLegs)
		SetActorRotation(FMath::RInterpConstantTo(GetActorRotation(), FRotator(0, TargetYaw, 0), DeltaSeconds, bSettling ? SlamSettleTurnSpeed : TurnSpeed));
	const float RemainingYaw = FMath::FindDeltaAngleDegrees(GetActorRotation().Yaw, TargetYaw);
	const float Aim = bTranslating || bSettling ? 0.0f : FMath::Clamp(RemainingYaw, -Threshold, Threshold);
	BodyAimYaw = FMath::FInterpConstantTo(BodyAimYaw, Aim, DeltaSeconds, 60.0f);
}

void ATerMuleCarrier::UpdateBodyPresentation(const float DeltaSeconds)
{
	PresentationTime += DeltaSeconds;
	if (bDowned)
	{
		DownedElapsed += DeltaSeconds;
		// 앞다리가 부서진 충격으로 먼저 앞다리를 들고 뒤로 휘청인다. 리그는 몸에 붙은 채 앞발(그루터기)만 든다.
		const float CollapseTime = DownedElapsed - FMath::Max(RearDuration, 0.0f);
		if (CollapseTime < 0.0f)
		{
			const double R = DownedElapsed / FMath::Max(RearDuration, 0.01f);
			const double Lift = FMath::SmoothStep(0.0, 0.3, R);
			const double Sway = Lift * (1.0 - FMath::SmoothStep(0.55, 1.0, R));
			RigDownedTime = -1.0;
			RigLeapTuck = 0.0;
			RigFrontLift = Lift;
			const double Shake = 2.0 * Sway * FMath::Sin(DownedElapsed * 41.0);
			BodyPresentation = FTransform(FQuat(FVector::ForwardVector, FMath::DegreesToRadians(RearPitch * Sway + 0.8 * Shake)),
				FVector(0, -RearShift * Sway, 20.0 * Sway + Shake));
			UpdateSteam(DeltaSeconds);
			return;
		}
		RigLeapTuck = -1.0;
		RigFrontLift = 0.0;
		// 그로기가 끝나면(처형 중이 아닐 때) 부서진 앞다리로 다시 일어나기 시작한다. 처형은 계속 가능하다.
		if (!bRecovering && !bExecutionActive && CollapseTime >= GroggyDuration)
		{
			bRecovering = true;
			RecoverElapsed = 0.0f;
			RecoverFromPose = BodyPresentation;
			if (RiseSteamFX) for (int32 Outlet = 0; Outlet < 12; Outlet += 3) EmitSteamOutlet(Outlet + 1);
		}
		const double Alpha = FMath::SmoothStep(0.0f, 1.1f, CollapseTime);
		const double Struggle = FMath::SmoothStep(1.1f, 1.6f, CollapseTime);
		double Pitch = -24.0 * Alpha + 1.2 * Struggle * FMath::Sin(CollapseTime * 7.0);
		double Roll = 0.0;
		FVector Offset(0, 30.0 * Alpha, -100.0 * Alpha + 2.0 * Struggle * FMath::Sin(CollapseTime * 8.0));
		if (bExecutionActive) ApplyExecutionPose(Pitch, Roll, Offset, DeltaSeconds);
		// 메시 공간: X축 회전이 몸의 앞뒤 기울기(피치), +Y(앞) 축 회전이 좌우 기울기.
		BodyPresentation = FTransform(FQuat(FVector::UpVector, FMath::DegreesToRadians(bExecutionActive ? ExecutionBodyYaw : 0.0))
			* FQuat(FVector::ForwardVector, FMath::DegreesToRadians(Pitch))
			* FQuat(FVector::RightVector, FMath::DegreesToRadians(Roll)), Offset);
		if (ExecutionBlendElapsed >= 0.0f)
		{
			// 일어나던·선 자세에서 처형이 시작되면 그 자세에서 엎드린 자세로 0.4초 동안 넘어간다.
			ExecutionBlendElapsed += DeltaSeconds;
			const float BlendAlpha = FMath::SmoothStep(0.0f, 0.4f, ExecutionBlendElapsed);
			FTransform Blended;
			Blended.Blend(ExecutionBlendFrom, BodyPresentation, BlendAlpha);
			BodyPresentation = Blended;
			if (BlendAlpha >= 1.0f) ExecutionBlendElapsed = -1.0f;
		}
		if (bRecovering)
		{
			RecoverElapsed += DeltaSeconds;
			const double A = FMath::SmoothStep(0.0f, 1.0f, FMath::Clamp(RecoverElapsed / FMath::Max(RecoverDuration, 0.2f), 0.0f, 1.0f));
			// 리그의 엎드림 시각을 거꾸로 감아 발을 엎드리기 전에 디딘 자리로 되돌린다(뒷다리 버둥거림도 함께 풀린다).
			RigDownedTime = 1.6 * (1.0 - A);
			// 엎드린 자세에서 그루터기로 선 자세로, 힘겹게 떨며 몸을 일으킨다.
			FTransform Stand(FQuat(FVector::ForwardVector, FMath::DegreesToRadians(BrokenStancePitch)), FVector(0, 0, -BrokenStanceDrop));
			Stand.AddToTranslation(Stand.GetRotation().RotateVector(FVector::UpVector) * EmergencyBodyLift);
			FTransform Pose;
			Pose.Blend(RecoverFromPose, Stand, A);
			const double Effort = FMath::Sin(UE_PI * A);
			Pose.AddToTranslation(FVector(0, 0, 6.0 * Effort * FMath::Sin(RecoverElapsed * 19.0)));
			Pose.SetRotation((FQuat(FVector::RightVector, FMath::DegreesToRadians(3.0 * Effort * FMath::Sin(RecoverElapsed * 11.0)))
				* Pose.GetRotation()).GetNormalized());
			BodyPresentation = Pose;
			if (RecoverElapsed >= RecoverDuration)
			{
				bRecovering = false;
				bDowned = false;
				RigDownedTime = -1.0;
				GetCharacterMovement()->SetMovementMode(MOVE_Walking);
				if (IsInEmergency()) BeginEscape();
			}
		}
		else RigDownedTime = CollapseTime;
		UpdateSteam(DeltaSeconds);
		return;
	}
	if (bEngaged) WakeElapsed += DeltaSeconds;
	WakeProgress = FMath::Clamp(WakeElapsed / FMath::Max(RiseDuration, 1.0f), 0.0f, 1.0f);
	const double IdleWeight = bEngaged
		? FMath::Clamp(1.0 - GetVelocity().Size2D() / FMath::Max(FollowSpeed, 1.0f), 0.0, 1.0) : 0.0;
	double Height = IdleBobHeight * FMath::Sin(PresentationTime * 1.6) * IdleWeight;
	double Pitch = FMath::DegreesToRadians(0.65 * FMath::Sin(PresentationTime * 1.1) * IdleWeight);
	double Roll = FMath::DegreesToRadians(0.45 * FMath::Sin(PresentationTime * 0.83) * IdleWeight);
	double Back = 0.0;
	if (DeploymentPhase != ETerMuleDeploymentPhase::Idle)
	{
		Pitch = Roll = 0;
		if (DeploymentPhase == ETerMuleDeploymentPhase::MineWindup)
			Height = LaunchBodyLift * FMath::SmoothStep(0.0f, 1.0f, FMath::Clamp(PhaseElapsed / FMath::Max(MineWindupTime, 0.05f), 0.0f, 1.0f));
		else if (DeploymentPhase == ETerMuleDeploymentPhase::MineRecovery)
		{
			const double Alpha = FMath::Clamp(PhaseElapsed / FMath::Max(MineRecoveryTime, 0.1f), 0.0f, 1.0f);
			const double Kick = FMath::Sin(UE_PI * FMath::Clamp(PhaseElapsed / 0.22f, 0.0f, 1.0f));
			Height = LaunchBodyLift * (1.0 - FMath::SmoothStep(0.0, 1.0, Alpha))
				- LaunchRecoilDepth * Kick * FMath::Exp(-PhaseElapsed * 2.0f);
		}
		else if (DeploymentPhase == ETerMuleDeploymentPhase::SpiderWindup)
		{
			const double Alpha = FMath::Clamp(PhaseElapsed / FMath::Max(SpiderWindupTime, 0.05f), 0.0f, 1.0f);
			Height = 8.0 * FMath::SmoothStep(0.0, 1.0, Alpha);
			Pitch = FMath::DegreesToRadians(2.0 * Alpha);
		}
		else
		{
			const double Alpha = FMath::Clamp(PhaseElapsed / FMath::Max(SpiderRecoveryTime, 0.1f), 0.0f, 1.0f);
			Height = 8.0 * (1.0 - Alpha) - 6.0 * FMath::Sin(UE_PI * Alpha);
			Pitch = FMath::DegreesToRadians(2.0 * (1.0 - Alpha));
		}
	}
	if (SlamPhase == ETerMuleSlamPhase::Crouch)
	{
		// 땅을 짚은 채 압축하고, 마지막 밀기에서 차체가 먼저 올라간다.
		const double PushTime = TerMulePrivate::JumpGroundPushTime(SlamCrouchTime);
		const double PushStart = SlamCrouchTime - PushTime;
		const double Load = FMath::SmoothStep(0.0, PushStart, double(SlamElapsed));
		const double Drive = FMath::Clamp((SlamElapsed - PushStart) / PushTime, 0.0, 1.0);
		const double LoadedHeight = -1.40 * SlamCrouchDrop * Load;
		const double BracePose = FMath::SmoothStep(0.0, 1.0, Drive);
		// Integrate a short acceleration from rest, then carry launch speed through toe-off.
		const double PushElapsed = Drive * PushTime;
		const double RampTime = 0.14 * PushTime;
		const double RampElapsed = FMath::Min(PushElapsed, RampTime);
		const double Travel = SlamTakeoffSpeed * (0.5 * RampElapsed * (RampElapsed / RampTime) + PushElapsed - RampElapsed);
		const double FullTravel = SlamTakeoffSpeed * (PushTime - 0.5 * RampTime);
		// Finish fitting the ground stroke just before release so it carries launch speed through toe-off.
		const double StrokeBlend = FMath::SmoothStep(0.0, 0.96, Drive);
		Height = LoadedHeight + Travel + (FRigUnit_MuleGait::JumpReleaseHeight - LoadedHeight - FullTravel) * StrokeBlend;
		Back = -SlamTravelFraction * (TerMulePrivate::JumpBraceTravelFraction * SlamMaxDistance * Load
			+ SlamFullRangeDrive * FMath::Square(FMath::Square(Drive)));
		Pitch = FMath::DegreesToRadians(SlamTravelFraction * FMath::Lerp(-12.0 * Load, TerMulePrivate::JumpReleasePitch, BracePose));
		Roll *= 1.0 - Load;
	}
	else if (SlamPhase == ETerMuleSlamPhase::Air)
	{
		// 웅크린 몸이 펴지며 앞을 들고 떠올랐다가, 내려올 때 앞을 숙여 내리꽂는다.
		const double AirAlpha = FMath::Clamp(SlamElapsed / FMath::Max(SlamAirTime, 0.2f), 0.0f, 1.0f);
		const double Gather = TerMulePrivate::JumpGather(SlamRiseFraction);
		Height = SlamAirBodyLift;
		// Unwind the takeoff offset at constant speed so the visible hull also travels linearly.
		Back = -SlamTravelFraction * (TerMulePrivate::JumpBraceTravelFraction * SlamMaxDistance + SlamFullRangeDrive) * (1.0 - AirAlpha);
		const double FlightPitch = 10.0 - 19.0 * FMath::SmoothStep(0.29, 0.94, GetSlamAirPoseProgress(AirAlpha));
		Pitch = FMath::DegreesToRadians(FMath::Lerp(TerMulePrivate::JumpReleasePitch * SlamTravelFraction, FlightPitch, Gather));
		Roll = 0.0;
	}
	else if (SlamPhase == ETerMuleSlamPhase::Recover)
	{
		// 착지 충격으로 몸이 확 눌렸다가 천천히 돌아온다.
		const double Time = SlamElapsed / FMath::Max(SlamRecoverTime, 0.1f);
		const double Catch = 1.0 - FMath::Square(1.0 - FMath::Clamp(Time / 0.13, 0.0, 1.0));
		const double Settle = 1.0 - FMath::SmoothStep(0.13, 1.0, Time);
		Height = -SlamLandDrop * Catch * Settle;
		Pitch = FMath::DegreesToRadians((-9.0 - 3.0 * Catch) * Settle);
		Roll = 0.0;
	}
	else if (SlamPhase == ETerMuleSlamPhase::StompRaise)
	{
		// 네 발로 눌러 뒷다리에 하중을 옮긴 뒤, 앞발보다 가슴이 조금 먼저 들린다.
		const double Time = SlamElapsed / FMath::Max(StompRaiseTime, 0.05f);
		const double Brace = FMath::SmoothStep(0.0, 0.20, Time);
		const double Rise = FMath::SmoothStep(0.16, 0.94, Time);
		Height = FMath::Lerp(Height, -14.0, Brace) + 38.0 * Rise;
		Pitch = FMath::Lerp(Pitch, FMath::DegreesToRadians(-2.5), Brace) + FMath::DegreesToRadians((StompRaisePitch + 2.5) * Rise);
		Roll *= 1.0 - Brace;
		Back = 19.0 * Brace + 16.0 * Rise;
	}
	else if (SlamPhase == ETerMuleSlamPhase::StompStrike)
	{
		// 발끝이 닿을 때도 차체는 하강 중이다. 앞 관절이 충격을 받은 뒤에 최저점에 도달한다.
		const double Strike = FMath::Square(FMath::Clamp(SlamElapsed / FMath::Max(StompStrikeTime, 0.05f), 0.0f, 1.0f));
		Height = FMath::Lerp(24.0, -6.0, Strike);
		Pitch = FMath::DegreesToRadians(FMath::Lerp(static_cast<double>(StompRaisePitch), -2.0, Strike));
		Roll = 0.0;
		Back = FMath::Lerp(35.0, -9.0, Strike);
	}
	else if (SlamPhase == ETerMuleSlamPhase::StompRecover)
	{
		const double Time = SlamElapsed / FMath::Max(StompRecoverTime, 0.05f);
		const double Compress = 1.0 - FMath::Square(1.0 - FMath::Clamp(Time / 0.14, 0.0, 1.0));
		const double Rebound = FMath::SmoothStep(0.14, 0.38, Time);
		const double Settle = FMath::SmoothStep(0.38, 0.52, Time);
		const double Stand = FMath::SmoothStep(0.52, 1.0, Time);
		Height = FMath::Lerp(-6.0 - 28.0 * Compress + 26.0 * Rebound - 4.0 * Settle, Height, Stand);
		// 발목이 충격을 받은 뒤에 어깨와 전면 장갑의 무게가 두 앞발 위로 넘어간다.
		const double Shoulder = FMath::SmoothStep(0.025, 0.21, Time) * (1.0 - FMath::SmoothStep(0.21, 0.48, Time));
		Pitch = FMath::Lerp(FMath::DegreesToRadians(-2.0 - 4.0 * Compress - 4.5 * Shoulder + 5.0 * Rebound - 1.5 * Settle), Pitch, Stand);
		Back = (-9.0 - 10.0 * Compress - 9.0 * Shoulder + 12.0 * Rebound - 2.0 * Settle) * (1.0 - Stand);
		Roll *= Stand;
	}
	if (bEngaged && WakeProgress < 1.0f)
	{
		const double Weight = FMath::Sin(UE_PI * WakeProgress);
		Height += 1.5 * Weight * FMath::Sin(WakeElapsed * 48.0);
		Pitch += FMath::DegreesToRadians(0.8 * Weight * FMath::Sin(WakeElapsed * 43.0));
		Roll += FMath::DegreesToRadians(0.6 * Weight * FMath::Sin(WakeElapsed * 51.0));
	}
	if (IsFlinching() && SlamPhase != ETerMuleSlamPhase::Air)
	{
		// 두 앞발을 LegDamageFlinchRaiseTime 동안 들어 올렸다가 LegDamageFlinchLowerTime 동안 내려놓는다. 내려놓을 때 바닥 효과·판정은 없다.
		LegDamageFlinchElapsed += DeltaSeconds;
		const float RaiseTime = FMath::Max(LegDamageFlinchRaiseTime, 0.05f);
		const float LowerTime = FMath::Max(LegDamageFlinchLowerTime, 0.05f);
		const double Lift = FMath::Clamp(LegDamageFlinchElapsed < RaiseTime
			? 1.0 - FMath::Square(1.0 - static_cast<double>(LegDamageFlinchElapsed / RaiseTime))
			: 1.0 - FMath::SmoothStep(0.0, 1.0, static_cast<double>((LegDamageFlinchElapsed - RaiseTime) / LowerTime)), 0.0, 1.0);
		if (LegDamageFlinchElapsed >= RaiseTime + LowerTime)
		{
			LegDamageFlinchElapsed = -1.0f;
			RigLeapTuck = -1.0;
			RigFrontLift = 0.0;
		}
		else
		{
			RigLeapTuck = 0.0;
			RigFrontLift = Lift * FMath::Clamp(LegDamageFlinchLift, 0.0f, 2.0f);
			// 앞발 찍기를 들 때처럼 가슴을 들고 몸을 조금 뒤로 뺀다.
			Height += 15.0 * Lift;
			Pitch += FMath::DegreesToRadians(StompRaisePitch * Lift);
			Back += 30.0 * Lift;
		}
	}
	UpdateSteam(DeltaSeconds);
	BodyPresentation = FTransform(FQuat(FVector::UpVector, FMath::DegreesToRadians(BodyAimYaw))
		* FQuat(FVector::ForwardVector, Pitch) * FQuat(FVector::RightVector, Roll), FVector(0, -Back, Height));
	if (IsBulldozerPhase())
	{
		if (SlamPhase == ETerMuleSlamPhase::BulldozerWindup)
			BodyPresentation = Ter::MuleRig::GetBulldozerPreparationBody(SlamElapsed / FMath::Max(BulldozerWindupTime, 0.05f));
		else
		{
			BodyPresentation = GetBulldozerSurfaceBody(RigBulldozerPose);
		}
	}
	else if (SlamPhase == ETerMuleSlamPhase::ComboStomp) BodyPresentation = Ter::MuleRig::ComboStomp::BodyPose(SlamElapsed);
	else if (SlamPhase == ETerMuleSlamPhase::StompSweep) BodyPresentation = Ter::MuleRig::Sweep::BodyPose(SlamElapsed);
	else if (SlamPhase == ETerMuleSlamPhase::HeavyPlant)
	{
		using namespace Ter::MuleRig::HeavyPlant;
		BodyPresentation = BodyPose(MotionTime(SlamElapsed));
	}
	if ((BrokenLegMask & 3) == 3)
	{
		// 두 앞다리를 잃은 채 다시 섰다: 그루터기에 맞춰 앞으로 숙이고 몸을 낮춘다(일어서기의 끝 자세와 같다).
		BodyPresentation.SetRotation((FQuat(FVector::ForwardVector, FMath::DegreesToRadians(BrokenStancePitch))
			* BodyPresentation.GetRotation()).GetNormalized());
		BodyPresentation.AddToTranslation(FVector(0, 0, -BrokenStanceDrop));
		if (!bDowned && !bRecovering)
		{
			// 그루터기로 걸으면 절뚝인다: 걸음마다 한쪽으로 기우뚱하고, 아픈 쪽을 디딜 때 몸이 내려앉는다.
			const double Walk = FMath::Clamp(GetVelocity().Size2D() / FMath::Max(static_cast<double>(FollowSpeed), 1.0), 0.0, 1.0);
			LimpPhase = FMath::Fmod(LimpPhase + DeltaSeconds * LimpCycleRate * Walk, 1.0);
			const double Step = FMath::Sin(2.0 * UE_PI * LimpPhase);
			BodyPresentation.SetRotation((FQuat(FVector::RightVector, FMath::DegreesToRadians(LimpRollDegrees * Step * Walk))
				* BodyPresentation.GetRotation()).GetNormalized());
			BodyPresentation.AddToTranslation(FVector(0, 0, -LimpDip * FMath::Max(Step, 0.0) * Walk));
		}
		if (RearKickLeg != INDEX_NONE)
		{
			const double Brace = FMath::SmoothStep(0.0, 0.25, RearKickElapsed) * (1.0 - FMath::SmoothStep(RearKickPlant, RearKickEnd, RearKickElapsed));
			const double Side = RearKickLeg == 2 ? 1.0 : -1.0;
			const double Recoil = FMath::Clamp(-RearKickOffset.Y / 190.0, 0.0, 1.0);
			BodyPresentation.AddToTranslation(FVector(-19.0 * Side * Brace, 14.0 * Recoil, -9.0 * Brace + 6.0 * Recoil));
			BodyPresentation.SetRotation((FQuat(FVector::RightVector, FMath::DegreesToRadians(-6.0 * Side * Brace))
				* FQuat(FVector::ForwardVector, FMath::DegreesToRadians(-4.0 * Recoil)) * BodyPresentation.GetRotation()).GetNormalized());
		}
		// 발 목표는 유지하고, 기울어진 몸통의 위쪽으로 들어 올려 접힌 앞다리와의 간격을 벌린다.
		BodyPresentation.AddToTranslation(BodyPresentation.GetRotation().RotateVector(FVector::UpVector) * EmergencyBodyLift);
	}
	if (LegBreakReactionElapsed < 1.2f)
	{
		LegBreakReactionElapsed = FMath::Min(LegBreakReactionElapsed + DeltaSeconds, 1.2f);
		const double Weight = FMath::SmoothStep(0.0f, 0.12f, LegBreakReactionElapsed)
			* (1.0 - FMath::SmoothStep(0.28f, 1.2f, LegBreakReactionElapsed));
		const FVector Push = GetMesh()->GetComponentTransform().InverseTransformVectorNoScale(LegBreakPushWorld);
		const FVector Axis = FVector::CrossProduct(FVector::UpVector, Push).GetSafeNormal();
		BodyPresentation.SetRotation((FQuat(Axis, FMath::DegreesToRadians(9.0) * Weight)
			* BodyPresentation.GetRotation()).GetNormalized());
		BodyPresentation.AddToTranslation((Push * 35.0 - FVector::UpVector * 8.0) * Weight);
	}

}

bool ATerMuleCarrier::CanEmitSteam() const
{
	return bEngaged && !bDestroyed && !bDowned && !bExecutionActive && WakeProgress >= 1.0f
		&& SlamPhase == ETerMuleSlamPhase::None && DeploymentPhase == ETerMuleDeploymentPhase::Idle
		&& !IsDeployingArmorSpiders() && GetCharacterMovement()->IsMovingOnGround();
}

void ATerMuleCarrier::UpdateSteam(const float DeltaSeconds)
{
	const float Yaw = GetActorRotation().Yaw;
	const float TurnDelta = FMath::Abs(FMath::FindDeltaAngleDegrees(PreviousSteamYaw, Yaw));
	PreviousSteamYaw = Yaw;
	if (!bEngaged || bDestroyed || !RiseSteamFX || GetNetMode() == NM_DedicatedServer || DeltaSeconds <= 0.0f) return;
	SteamPulseCooldown = FMath::Max(0.0f, SteamPulseCooldown - DeltaSeconds);
	if (!CanEmitSteam())
	{
		bSteamMotionActive = false;
		return;
	}
	const bool bAfterAttack = GetWorld()->GetTimeSeconds() < AttackIdleUntil;
	if (!bAfterAttack && GetVelocity().SizeSquared2D() < 25.0 && TurnDelta < 0.05f)
	{
		bSteamMotionActive = false;
		return;
	}
	if (!bSteamMotionActive)
	{
		for (float& Delay : MotionSteamDelays) Delay = FMath::FRandRange(bAfterAttack ? 3.0f : 0.05f, bAfterAttack ? 6.0f : 1.8f);
		if (bAfterAttack)
		{
			// One staggered exhaust pulse per leg during the one-second recovery.
			for (int32 Leg = 0; Leg < 4; ++Leg)
			{
				const int32 Joint = FMath::RandRange((BrokenLegMask & (1 << Leg)) ? 1 : 0, 2);
				MotionSteamDelays[Leg * 3 + Joint] = 0.03f + Leg * 0.23f;
			}
			SteamPulseCooldown = 0.0f;
		}
		bSteamMotionActive = true;
	}
	const int32 FirstOutlet = bDowned ? 6 : 0;
	int32 NextOutlet = FirstOutlet;
	for (int32 Index = FirstOutlet; Index < 12; ++Index)
	{
		MotionSteamDelays[Index] -= DeltaSeconds;
		if (MotionSteamDelays[Index] < MotionSteamDelays[NextOutlet]) NextOutlet = Index;
	}
	if (SteamPulseCooldown > 0.0f || MotionSteamDelays[NextOutlet] > 0.0f) return;
	EmitSteamOutlet(NextOutlet);
	MotionSteamDelays[NextOutlet] = FMath::FRandRange(3.0f, 6.0f);
	SteamPulseCooldown = bAfterAttack ? 0.18f : FMath::FRandRange(0.18f, 0.3f);
}

void ATerMuleCarrier::EmitSteamOutlet(const int32 OutletIndex)
{
	if (!CanEmitSteam()) return;
	const int32 LegIndex = OutletIndex / 3;
	const int32 JointIndex = OutletIndex % 3;
	// The surviving knee/hip still carry an amputated leg; only the missing ankle is excluded.
	if (JointIndex == 0 && (BrokenLegMask & (1 << LegIndex))) return;
	const FName Bone = TerMulePrivate::SteamBones[LegIndex][JointIndex];
	if (!GetMesh()->DoesSocketExist(Bone)) return;
	const FTransform Outlet = GetMesh()->GetSocketTransform(Bone);
	FVector Direction = (Outlet.GetLocation() - GetActorLocation()).GetSafeNormal2D();
	// Each pulse keeps pointing out of the chassis, but varies in both azimuth and elevation.
	Direction = Direction.RotateAngleAxis(FMath::FRandRange(-65.0f, 65.0f), FVector::UpVector);
	static constexpr float Elevations[] = {10.0f, 25.0f, 45.0f};
	const float Elevation = FMath::DegreesToRadians(Elevations[JointIndex] + FMath::FRandRange(-30.0f, 30.0f));
	Direction = Direction * FMath::Cos(Elevation) + FVector::UpVector * FMath::Sin(Elevation);
	const FQuat Rotation = FRotationMatrix::MakeFromZ(Direction).ToQuat();
	static constexpr double Scales[] = {1.0, 0.7, 0.65};
	if (TrackMuleEffect(UNiagaraFunctionLibrary::SpawnSystemAttached(RiseSteamFX, GetMesh(), Bone,
		FVector::ZeroVector, (Outlet.GetRotation().Inverse() * Rotation).Rotator(), FVector(Scales[JointIndex]),
		EAttachLocation::KeepRelativeOffset, true, ENCPoolMethod::AutoRelease, true)))
		PlaySteamSound(Outlet.GetLocation());
}

void ATerMuleCarrier::PlaySteamSound(const FVector& Location)
{
	const double Now = GetWorld()->GetTimeSeconds();
	// Outlet bursts share one voice; skipped hisses are never queued or played late.
	if (Now < NextSteamSoundTime || (SteamVoice.IsValid() && SteamVoice->IsPlaying())) return;
	if (UTerSoundSubsystem* Sound = UTerSoundSubsystem::Get(this))
	{
		SteamVoice = Sound->SpawnAtLocation(TerEnemyNativeGameplayTags::Sound_Enemy_Mule_Steam, Location);
		if (SteamVoice.IsValid()) NextSteamSoundTime = Now + 0.65;
	}
}

void ATerMuleCarrier::UpdateDeployment(const float DeltaSeconds)
{
	if (DeploymentPhase == ETerMuleDeploymentPhase::Idle) return;
	PhaseElapsed += DeltaSeconds;
	if (DeploymentPhase == ETerMuleDeploymentPhase::MineRecovery) ReleasePendingMines(PhaseElapsed);
	if (DeploymentPhase == ETerMuleDeploymentPhase::MineWindup && PhaseElapsed >= FMath::Max(MineWindupTime, 0.05f))
	{
		LaunchMines();
		DeploymentPhase = ETerMuleDeploymentPhase::MineRecovery;
		PhaseElapsed = 0;
	}
	else if (DeploymentPhase == ETerMuleDeploymentPhase::MineRecovery && PhaseElapsed >= FMath::Max(MineRecoveryTime, 0.4f))
	{
		DeploymentPhase = bQueueSpiders ? ETerMuleDeploymentPhase::SpiderWindup : ETerMuleDeploymentPhase::Idle;
		if (bQueueSpiders) MulticastAttackSound(WindupSound, GetActorLocation());
		PhaseElapsed = 0;
	}
	else if (DeploymentPhase == ETerMuleDeploymentPhase::SpiderWindup && PhaseElapsed >= FMath::Max(SpiderWindupTime, 0.05f))
	{
		LaunchSpiders();
		DeploymentPhase = ETerMuleDeploymentPhase::SpiderRecovery;
		PhaseElapsed = 0;
	}
	else if (DeploymentPhase == ETerMuleDeploymentPhase::SpiderRecovery && PhaseElapsed >= FMath::Max(SpiderRecoveryTime, 0.1f))
	{
		DeploymentPhase = ETerMuleDeploymentPhase::Idle;
		PhaseElapsed = 0;
	}
	if (DeploymentPhase == ETerMuleDeploymentPhase::Idle)
	{
		bQueueSpiders = false;
		bMineRefillPending = false;
		bWaitingForWaveEnd = HasLiveTraps();
		NextDeploymentTime = GetWorld()->GetTimeSeconds() + FMath::Max(DeploymentCooldown, 0.1f);
	}
}

FVector ATerMuleCarrier::GetJumpTravelTo(const AActor& Target, const FVector& Heading) const
{
	const TConstArrayView<FVector> Contacts = GetBakedJumpContacts();
	const FVector Forefeet = Contacts.IsEmpty()
		? (Ter::MuleRig::GetToeTipRest(0) + Ter::MuleRig::GetToeTipRest(1)) * 0.5
		: (Contacts[0] + Contacts[1]) * 0.5;
	const FVector Offset = GetMesh()->GetComponentTransform().TransformPosition(Forefeet) - GetActorLocation();
	const FVector ToTarget = Target.GetActorLocation() - GetActorLocation();
	const double Clearance = GetCapsuleComponent()->GetScaledCapsuleRadius() + Target.GetSimpleCollisionRadius() + 20.0;
	const double Forward = FMath::Max(FVector::DotProduct(Offset, GetActorForwardVector()), Clearance);
	const double Travel = FMath::Max(FVector::DotProduct(ToTarget, Heading) - Forward, 0.0);
	// The baked feet are asymmetric. Offset the landing sideways in the takeoff heading's frame.
	const double Side = FMath::Clamp(FVector::DotProduct(Offset, GetActorRightVector()), -Travel, Travel);
	return Heading * Travel - FVector::CrossProduct(FVector::UpVector, Heading) * Side;
}

void ATerMuleCarrier::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(ATerMuleCarrier, JumpPlaybackStart);
}

float ATerMuleCarrier::SetJumpPlaybackTime(float Elapsed)
{
	if (!JumpAttackAnimation) return 0.0f;
	// The authored takeoff and first ground contact delimit the three gameplay phases.
	constexpr float Takeoff = 35.0f / 60.0f;
	constexpr float Contact = TerMulePrivate::JumpContactTime;
	const float AirTime = FMath::Max(SlamAirTime, 0.2f);
	float Time;
	if (Elapsed < SlamCrouchTime)
		Time = Takeoff * Elapsed / SlamCrouchTime;
	else if (Elapsed < SlamCrouchTime + AirTime)
		Time = FMath::Lerp(Takeoff, Contact, (Elapsed - SlamCrouchTime) / AirTime);
	else
		Time = FMath::Lerp(Contact, JumpAttackAnimation->GetPlayLength(), FMath::Clamp(
			(Elapsed - SlamCrouchTime - AirTime) / FMath::Max(SlamRecoverTime, 0.1f), 0.0f, 1.0f));

	if (!bShowingJumpPose)
	{
		bRestoreJumpRig = false;
		JumpBodyReturnRemaining = 0.0;
		ProceduralRig->SetComponentTickEnabled(false);
		GetMesh()->PlayAnimation(JumpAttackAnimation, false);
		GetMesh()->Stop();
		bShowingJumpPose = true;
	}
	GetMesh()->SetPosition(Time, false);
	return Time;
}

void ATerMuleCarrier::StopJumpPlayback()
{
	if (!bShowingJumpPose) return;
	bRestoreJumpRig = true;
	ProceduralRig->SetComponentTickEnabled(true);
	bShowingJumpPose = false;
	if (HasAuthority())
	{
		JumpPlaybackStart = -1.0;
		ForceNetUpdate();
	}
}

void ATerMuleCarrier::BeginSlam(AActor* Target)
{
	// Allow more time for the longer fall and match the curvature of the two halves at the crest.
	const double FallHeight = SlamApexHeight + FRigUnit_MuleGait::JumpCrestBodyLift;
	const double RiseHeight = FallHeight - FRigUnit_MuleGait::JumpReleaseHeight;
	const double Rise = FMath::Sqrt(RiseHeight);
	const double Fall = FMath::Sqrt(FallHeight);
	SlamAirApexAlpha = Rise / (Rise + Fall);
	const FRichCurve* Curve = SlamHeightCurve.GetRichCurveConst();
	constexpr float Sample = 0.001f;
	const double InitialSlope = (4.0 * Curve->Eval(Sample) - Curve->Eval(2.0f * Sample) - 3.0 * Curve->Eval(0.0f)) / (2.0 * Sample);
	SlamTakeoffSpeed = SlamAirApexAlpha > 0.0
		? 0.5 * InitialSlope * RiseHeight / (SlamAirApexAlpha * FMath::Max(SlamAirTime, 0.2f)) : 0.0;
	// Match the quartic ground push's release speed (4 * Drive / PushTime)
	// to the remaining hull travel divided by flight time.
	const double AirTime = FMath::Max(SlamAirTime, 0.2f);
	const double PushTime = TerMulePrivate::JumpGroundPushTime(SlamCrouchTime);
	SlamFullRangeDrive = SlamMaxDistance * (1.0 - TerMulePrivate::JumpBraceTravelFraction) * PushTime / (4.0 * AirTime + PushTime);
	SlamTravelFraction = 0.0;
	SlamAimStartYaw = GetActorRotation().Yaw;
	bTurningWithLegs = false;
	bStompFollowUpPending = false;
	SlamTarget = Target;
	SlamPhase = ETerMuleSlamPhase::Crouch;
	SlamElapsed = 0.0f;
	if (JumpAttackAnimation)
	{
		JumpPlaybackStart = GetWorld()->GetTimeSeconds();
		SetJumpPlaybackTime(0.0f);
		ForceNetUpdate();
	}
	MulticastAttackSound(WindupSound, GetActorLocation());
	StartAttackWarning();
	bSlamPendingDown = false;
	SlamSettleEndTime = 0.0;
	StopNavigationFollow();
}

void ATerMuleCarrier::UpdateSlam(const float DeltaSeconds)
{
	if (IsBulldozerPhase())
	{
		UpdateBulldozer(DeltaSeconds);
		return;
	}
	const float Previous = SlamElapsed;
	if (SlamPhase == ETerMuleSlamPhase::HeavyPlant)
	{
		using namespace Ter::MuleRig::HeavyPlant;
		SlamElapsed += DeltaSeconds * PlayRate;
		const double Time = MotionTime(SlamElapsed);
		const double PreviousTime = MotionTime(Previous);
		// 앞발이 지면을 박차는 동안 살짝 틀기 시작해, 두 앞발이 뜬 뒤 정점 직후까지 대상 쪽으로 돌아선다.
		// 정점 뒤에는 회전이 잦아들어 멈추고, 나머지 낙하는 그 방향으로 내려찍는다.
		const double FollowThroughEnd = ApexPlayback + AimFollowThrough * PlayRate;
		if (Time >= PushTurnStart && SlamElapsed < FollowThroughEnd)
		{
			const bool bPushing = Time < FrontPushEnd;
			const double Scale = bPushing ? FMath::SmoothStep(PushTurnStart, FrontPushEnd, Time)
				: 1.0 - FMath::SmoothStep(ApexPlayback, FollowThroughEnd, static_cast<double>(SlamElapsed));
			UpdateMeleeAim(DeltaSeconds, Scale, bPushing ? HeavyPlantPushTurn : HeavyPlantMaxTurn, HeavyPlantTurnSpeed, GetRestHindMidpoint());
		}
		if (PreviousTime < Loaded && Time >= Loaded) MulticastJointStroke(ETerMuleMotorPattern::Plant, 0.68f, 0.57f, 0.0f);
		if (PreviousTime < Apex && Time >= Apex) MulticastJointStroke(ETerMuleMotorPattern::Plant, 0.98f, 0.66f, 1.64f);
		if (Time < Apex) UpdateAttackWarning(DeltaSeconds);
		else if (PreviousTime < Apex) StopAttackWarning();
		if (PreviousTime < Impact && Time >= Impact)
		{
			StompImpact();
			if (SlamPhase != ETerMuleSlamPhase::HeavyPlant) return;
		}
		if (Time >= End)
		{
			FinishAttack();
		}
		return;
	}
	SlamElapsed += DeltaSeconds;
	if (SlamPhase == ETerMuleSlamPhase::StompSweep)
	{
		using namespace Ter::MuleRig::Sweep;
		UpdateAttackWarning(DeltaSeconds);
		if (SlamElapsed < Launch)
		{
			// 2연타는 한 타마다 대상 쪽으로 한 걸음 내딛으며 돌아선다.
			UpdateSweepStep(1, Previous);
			UpdateSweepStep(2, Previous);
			// 왼다리 후리기 자세부터 뛰어들기 직전까지 디딘 오른 앞발을 축으로 대상 쪽으로 돈다.
			if (Previous < RaiseLeft && SlamElapsed >= RaiseLeft)
			{
				MeleeAimStartYaw = GetActorRotation().Yaw;
				MeleeAimTurnRate = 0.0;
			}
			if (SlamElapsed >= RaiseLeft)
				UpdateMeleeAim(DeltaSeconds, 1.0 - FMath::SmoothStep(Launch - 0.15, Launch, static_cast<double>(SlamElapsed)),
					SweepMaxTurn, SweepTurnSpeed, ComboContacts[1]);
			PushComboContactsToRig();
		}
		// The lunge and its authored turn follow the heading the windup ended on.
		else if (Previous < Launch) SweepStartRotation = GetActorRotation();
		for (int32 Beat = 0; Beat < UE_ARRAY_COUNT(StampTimes); ++Beat)
		{
			// The second stroke includes the pause after the opener.
			const double Lift = StampTimes[Beat] - (Beat == 1 ? 0.50 : 0.36);
			if (Beat > 0 && Previous < Lift && SlamElapsed >= Lift) MulticastAttackSound(DriveSound, GetActorLocation());
			constexpr float StampLead[] = {0.48f, 0.39f, 0.36f};
			constexpr float StampGain[] = {0.65f, 0.70f, 0.78f};
			const double Stroke = StampTimes[Beat] - StampLead[Beat];
			if (Previous < Stroke && SlamElapsed >= Stroke)
				MulticastJointStroke(ETerMuleMotorPattern::Sweep, StampGain[Beat], StampLead[Beat], Beat * 1.64f);
			if (Previous >= StampTimes[Beat] || SlamElapsed < StampTimes[Beat]) continue;
			const int32 Side = Ter::MuleRig::ComboStomp::IsRight(Beat) ? 1 : 0;
			const FVector& Contact = ComboContacts[Side];
			StampGroundCrater(Contact, ComboFloorNormals[Side], TerMulePrivate::LightCraterExtent, false, Beat * 67.0);
			SweepGroundImpact(Contact, false);
			TriggerImpactMines(MakeArrayView(&Contact, 1), StompRadius, Side);
			if (SlamPhase != ETerMuleSlamPhase::StompSweep) return;
		}
		if (Previous < RaiseLeft && SlamElapsed >= RaiseLeft) MulticastAttackSound(WindupSound, GetActorLocation());
		const double ShoulderDrive = RaiseLeft + 0.14;
		if (Previous < ShoulderDrive && SlamElapsed >= ShoulderDrive)
			MulticastJointStroke(ETerMuleMotorPattern::Sweep, 0.65f, 0.69f, 4.92f);
		if (Previous < Launch && SlamElapsed >= Launch)
		{
			MulticastJointStroke(ETerMuleMotorPattern::Sweep, 1.0f, static_cast<float>(StrikeEnd - Launch + 0.05), 6.56f);
			MulticastAttackSound(DriveSound, GetActorLocation());
			DiveCollider->BeginDive(*this);
		}
		if (Previous < SlideEnd && SlamElapsed >= SlideEnd) MulticastAttackSound(nullptr, GetActorLocation());
		if (Previous >= SlideEnd || SlamElapsed >= End) DiveCollider->EndDive(*this);
		if (SlamElapsed > Launch && Previous < SlideEnd)
		{
			FRotator Facing = SweepStartRotation;
			Facing.Yaw += Turn(SlamElapsed);
			const FVector Forward = SweepStartRotation.Vector().GetSafeNormal2D();
			SetActorLocationAndRotation(GetActorLocation() + Forward * (Travel(SlamElapsed) - Travel(Previous)), Facing, true);
		}
		if (SlamElapsed >= End)
		{
			StopAttackWarning();
			FinishAttack();
		}
		return;
	}
	if (SlamPhase == ETerMuleSlamPhase::ComboStomp)
	{
		using namespace Ter::MuleRig::ComboStomp;
		UpdateAttackWarning(DeltaSeconds);
		// 초반 2연타는 후려치기 2연타와 같은 걸음으로 대상 쪽에 내딛으며 돈다.
		for (int32 Beat = 0; Beat < Finisher; ++Beat)
			UpdateStrikeStep((Beat == 0 ? 0.0 : ImpactTimes[Beat - 1]) + WeightTransfer, ImpactTimes[Beat], IsRight(Beat) ? 1 : 0, Previous,
				SweepStepAdvance);
		// 3타(오른발 헤비)도 대상 쪽으로 한 걸음 내딛으며 돈다. 왼발을 딛고 있어 반시계로는 덜 돈다.
		UpdateStrikeStep(ImpactTimes[1] + WeightTransfer, HeavyImpact, 1, Previous, ComboStepAdvance);
		PushComboContactsToRig();
		for (int32 Beat = 0; Beat < UE_ARRAY_COUNT(ImpactTimes); ++Beat)
		{
			if (Beat > 0)
			{
				const double Lift = ImpactTimes[Beat - 1] + WeightTransfer;
				if (Previous < Lift && SlamElapsed >= Lift) MulticastAttackSound(DriveSound, GetActorLocation());
			}
			constexpr float StrikeLead[] = {0.50f, 0.36f, 0.57f};
			constexpr float StrikeGain[] = {0.67f, 0.74f, 0.98f};
			const double Stroke = ImpactTimes[Beat] - StrikeLead[Beat];
			if (Previous < Stroke && SlamElapsed >= Stroke)
				MulticastJointStroke(ETerMuleMotorPattern::Combo, StrikeGain[Beat], StrikeLead[Beat], Beat * 1.64f);
			if (Previous < ImpactTimes[Beat] && SlamElapsed >= ImpactTimes[Beat])
			{
				ComboStompImpact(Beat);
				if (SlamPhase != ETerMuleSlamPhase::ComboStomp) return;
			}
		}
		if (SlamElapsed >= End)
		{
			StopAttackWarning();
			FinishAttack();
		}
		return;
	}
	AActor* Target = SlamTarget.Get();
	const double Now = GetWorld()->GetTimeSeconds();
	if (SlamPhase == ETerMuleSlamPhase::StompRaise)
	{
		const float RaiseTime = FMath::Max(StompRaiseTime, 0.05f);
		const double Time = SlamElapsed / RaiseTime;
		// 들기 중반에 조준을 마쳐, 뒷발을 버팀점으로 삼은 뒤에는 타점이 돌지 않는다.
		const float AimTime = FMath::Clamp(0.55f * RaiseTime - Previous, 0.0f, DeltaSeconds);
		if (IsValid(Target) && AimTime > 0.0f)
			UpdateFacing((Target->GetActorLocation() - GetActorLocation()).GetSafeNormal2D(), AimTime, true);
		RigFrontLift = FMath::SmoothStep(0.20, 0.92, Time);
		RigStompClosure = FMath::Max(static_cast<double>(UE_KINDA_SMALL_NUMBER), FMath::SmoothStep(0.30, 0.88, Time));
		UpdateAttackWarning(DeltaSeconds);
		if (SlamElapsed >= StompRaiseTime)
		{
			SlamPhase = ETerMuleSlamPhase::StompStrike;
			SlamElapsed = 0.0f;
			StopAttackWarning();
		}
		return;
	}
	if (SlamPhase == ETerMuleSlamPhase::StompStrike)
	{
		const float Strike = FMath::Clamp(SlamElapsed / FMath::Max(StompStrikeTime, 0.05f), 0.0f, 1.0f);
		RigFrontLift = 1.0 - Strike * Strike;
		if (SlamElapsed >= StompStrikeTime)
		{
			// 회복으로 먼저 넘긴다: 앞발 아래 지뢰로 두 앞다리가 부서지면 StompImpact 안에서 엎드리며 공격을 끝낸다.
			SlamPhase = ETerMuleSlamPhase::StompRecover;
			SlamElapsed = 0.0f;
			RigLeapTuck = -1.0;
			RigFrontLift = 0.0;
			StompImpact();
		}
		return;
	}
	if (SlamPhase == ETerMuleSlamPhase::StompRecover)
	{
		RigStompClosure = FMath::Max(static_cast<double>(UE_KINDA_SMALL_NUMBER),
			1.0 - FMath::SmoothStep(0.40, 1.0, static_cast<double>(SlamElapsed / FMath::Max(StompRecoverTime, 0.05f))));
		if (SlamElapsed >= StompRecoverTime)
		{
			RigStompClosure = 0.0;
			FinishAttack();
		}
		return;
	}
	if (SlamPhase == ETerMuleSlamPhase::Crouch)
	{
		if (!IsValid(Target))
		{
			CancelSlam();
			return;
		}
		const float LegDrive = SlamCrouchTime * 0.43f;
		if (Previous < LegDrive && SlamElapsed >= LegDrive)
			MulticastJointStroke(ETerMuleMotorPattern::Jump, 0.71f, SlamCrouchTime - LegDrive, 0.0f);
		// Finish turning before the rear feet take the load.
		const double AimTime = FMath::Max(0.4 * SlamCrouchTime, double(UE_SMALL_NUMBER));
		if (Previous < AimTime)
		{
			const FVector ToTarget = (Target->GetActorLocation() - GetActorLocation()).GetSafeNormal2D();
			if (!ToTarget.IsNearlyZero())
			{
				const double Turn = FMath::FindDeltaAngleDegrees(SlamAimStartYaw, ToTarget.Rotation().Yaw);
				const double Alpha = FMath::SmoothStep(0.0, AimTime, double(SlamElapsed));
				SetActorRotation(FRotator(0.0, SlamAimStartYaw + Alpha * Turn, 0.0));
			}
		}
		BodyAimYaw = FMath::FInterpConstantTo(BodyAimYaw, 0.0f, DeltaSeconds, 60.0f);
		const FVector Travel = GetJumpTravelTo(*Target, GetActorForwardVector()).GetClampedToMaxSize(SlamMaxDistance);
		SlamTravelFraction = SlamMaxDistance > 0.0f ? Travel.Size2D() / SlamMaxDistance : 0.0;
		UpdateAttackWarning(DeltaSeconds);
		if (SlamElapsed < SlamCrouchTime)
		{
			SetJumpPlaybackTime(SlamElapsed);
			return;
		}
		StopAttackWarning();
		const FVector Desired = GetActorLocation() + Travel;
		const double HalfHeight = GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
		FVector Floor;
		SlamStart = GetActorLocation();
		// FindLandingLocation은 바닥 37cm 위를 돌려준다(지뢰용) → 캡슐 중심 높이로 바꾼다.
		SlamEnd = FindLandingLocation(Desired, Floor) ? Floor + FVector(0, 0, HalfHeight - 37.0) : FVector(Desired.X, Desired.Y, SlamStart.Z);
		// 날아가는 길에 벽이 있으면 뛰지 않는다(위치를 스윕 없이 옮기므로).
		FCollisionQueryParams Query(SCENE_QUERY_STAT(MuleSlamPath), false, this);
		Query.AddIgnoredActor(Target);
		if (GetWorld()->SweepTestByObjectType(SlamStart, SlamEnd, FQuat::Identity, FCollisionObjectQueryParams(ECC_WorldStatic),
			FCollisionShape::MakeSphere(60.0f), Query))
		{
			CancelSlam();
			NextSlamTime = Now + FMath::Max(SlamCooldown, 0.0f) * 0.5;
			return;
		}
		MulticastAttackSound(DriveSound, GetActorLocation());
		MulticastJointStroke(ETerMuleMotorPattern::Jump, 0.96f, FMath::Min(0.48f, SlamAirTime * SlamAirApexAlpha), 1.64f);
		SlamPhase = ETerMuleSlamPhase::Air;
		// Use the airborne remainder of the takeoff frame so the hull never holds at full extension.
		SlamElapsed -= SlamCrouchTime;
		SlamRiseFraction = 0.0f;
		BodyAimYaw = 0.0f;
		StopNavigationFollow();
		GetCharacterMovement()->SetMovementMode(MOVE_Flying);
		RigLeapTuck = 0.0;
	}
	if (SlamPhase == ETerMuleSlamPhase::Air)
	{
		const float AirAlpha = FMath::Clamp(SlamElapsed / FMath::Max(SlamAirTime, 0.2f), 0.0f, 1.0f);
		const bool bRising = AirAlpha < SlamAirApexAlpha;
		const double CurveTime = bRising ? 0.5 * AirAlpha / SlamAirApexAlpha
			: 0.5 + 0.5 * (AirAlpha - SlamAirApexAlpha) / (1.0 - SlamAirApexAlpha);
		const float PoseTime = SetJumpPlaybackTime(SlamCrouchTime + SlamElapsed);
		static const FName HeightCurveName(TEXT("JumpRootHeight"));
		// JumpRootHeight holds the Blender travel control in cm; the pose has this travel removed.
		const float HeightRatio = JumpAttackAnimation
			? JumpAttackAnimation->EvaluateCurveData(HeightCurveName, FAnimExtractContext(double(PoseTime))) / 614.46655f
			: SlamHeightCurve.GetRichCurveConst()->Eval(CurveTime);
		SlamAirBodyLift = bRising ? FMath::Lerp(FRigUnit_MuleGait::JumpReleaseHeight, FRigUnit_MuleGait::JumpCrestBodyLift, double(HeightRatio))
			: FRigUnit_MuleGait::JumpCrestBodyLift * HeightRatio;
		FVector Location = FMath::Lerp(SlamStart, SlamEnd, AirAlpha);
		// A different landing elevation changes the fall without introducing a velocity step at takeoff.
		Location.Z = FMath::Lerp(SlamStart.Z, SlamEnd.Z, FMath::Square(double(AirAlpha))) + SlamApexHeight * HeightRatio;
		if (JumpAttackAnimation)
		{
			// Meet the walking capsule at its normal clearance so the first planted frame stays put.
			Location.Z += TerMulePrivate::JumpWalkingClearance() * FMath::SmoothStep(SlamAirApexAlpha, 1.0, double(AirAlpha));
		}
		SetActorLocation(Location);
		SlamRiseFraction = FMath::Max(SlamRiseFraction, FMath::Clamp(HeightRatio, 0.0f, 1.0f));
		RigLeapTuck = TerMulePrivate::JumpLegSpread(AirAlpha, SlamAirApexAlpha, FMath::Max(SlamAirTime, 0.2f));
		const float AirTime = FMath::Max(SlamAirTime, 0.2f);
		if (SlamElapsed >= AirTime) LandSlam(SlamElapsed - AirTime);
		return;
	}
	if (SlamPhase == ETerMuleSlamPhase::Recover)
	{
		SetJumpPlaybackTime(SlamCrouchTime + FMath::Max(SlamAirTime, 0.2f) + SlamElapsed);
		if (Previous < TerMulePrivate::JumpDustInterval * (UE_ARRAY_COUNT(TerMulePrivate::JumpDustFootOrder) - 1))
			SpawnJumpContactEffects(Previous, SlamElapsed);
		if (SlamElapsed >= FMath::Max<double>(SlamRecoverTime, FRigUnit_MuleGait::LastJumpContact))
		{
			StopJumpPlayback();
			FinishAttack();
		}
	}
}

FVector ATerMuleCarrier::GetSlamImpactDirection() const
{
	const FVector TravelDirection = (SlamEnd - SlamStart).GetSafeNormal2D();
	return TravelDirection.IsNearlyZero() ? GetActorForwardVector().GetSafeNormal2D() : TravelDirection;
}

void ATerMuleCarrier::SpawnJumpContactEffects(const double Before, const double Now)
{
	// The front soles plant at frame 86. The rear pair takes the load at frame 90.
	constexpr double RearContact = 4.0 / 60.0;
	const bool bFront = Before < 0.0 && Now >= 0.0;
	const bool bRear = Before < RearContact && Now >= RearContact;
	FVector Feet[4];
	if ((bFront || bRear) && ComboFinisherCraterMaterial && GetLandingFootprint(Feet))
	{
		const FVector Forward = GetActorForwardVector();
		const FVector Right = GetActorRightVector();
		for (int32 I = 0; I < 4; ++I)
		{
			if (!(I < 2 ? bFront : bRear)) continue;
			// Size the painted cracks against the stance; their feathered borders occupy only part of the projection.
			const double Extent = 0.74 * FMath::Abs((Feet[I] - Feet[I ^ 1]).Dot(Right));
			FVector Floor, Normal;
			if (Extent > 0.0 && FindLandingLocation(Feet[I], Floor, &Normal))
				MulticastGroundDecal(ComboFinisherCraterMaterial, Floor - FVector(0, 0, 37),
					FRotationMatrix::MakeFromXZ(-Normal, Forward).Rotator(), FVector(18, Extent, Extent), 1);
		}
	}
	if (!GroundImpactFX && !SlamFootDustFX) return;
	const FVector ImpactDirection = GetSlamImpactDirection();
	for (int32 Beat = 0; Beat < UE_ARRAY_COUNT(TerMulePrivate::JumpDustFootOrder); ++Beat)
	{
		const float BurstTime = Beat * TerMulePrivate::JumpDustInterval;
		if (BurstTime <= Before || BurstTime > Now) continue;
		const int32 FootIndex = TerMulePrivate::JumpDustFootOrder[Beat];
		FVector Foot = ProceduralRig->GetComponentTransform().TransformPosition(Ter::MuleRig::GetToeTipRest(FootIndex));
		if (bShowingJumpPose)
		{
			static const FName Soles[] = {TEXT("Leg_FL_Lower01"), TEXT("Leg_FR_Lower01"), TEXT("Leg_BL_Lower01"), TEXT("Leg_BR_Lower01")};
			const FName Sole = Soles[FootIndex];
			const FVector Tip = ProceduralRig->GetInitialBoneTransform(Sole).InverseTransformPosition(Ter::MuleRig::GetToeTipRest(FootIndex));
			Foot = GetMesh()->GetSocketTransform(Sole).TransformPosition(Tip);
		}
		FVector Floor;
		FVector FloorNormal = FVector::UpVector;
		Foot.Z = FindLandingLocation(Foot, Floor, &FloorNormal) ? Floor.Z - 37.0 : SlamEnd.Z - GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
		// The dust sizes its billboards from local X. Widen local Y across the stance.
		constexpr float LandingWidth = 1.8f;
		const FRotator LandingYaw(0.0, GetActorRotation().Yaw, 0.0);
		SpawnGroundDebris(Foot + FVector(0, 0, 37), FloorNormal, ImpactDirection, 1.0f);
		SpawnExecutionFX(SlamFootDustFX, Foot, SlamFootDustScale, LandingWidth, LandingYaw);
	}
}

bool ATerMuleCarrier::IsInJumpImpactReach(const FVector& Location) const
{
	if (FMath::Abs(Location.Z - SlamEnd.Z) >= 250.0) return false;
	// The baked forefeet land about 4.4 m ahead of the capsule. Extend only toward the forefeet.
	constexpr double FrontExtension = 220.0;
	const FVector2D Offset(Location - SlamEnd);
	const FVector2D Forward(GetActorForwardVector().GetSafeNormal2D());
	const double Along = FMath::Clamp(FVector2D::DotProduct(Offset, Forward), 0.0, FrontExtension);
	return (Offset - Along * Forward).SizeSquared() <= FMath::Square(double(SlamRadius));
}

void ATerMuleCarrier::LandSlam(const float RecoveryElapsed)
{
	SetActorLocation(SlamEnd + FVector::UpVector * (JumpAttackAnimation ? TerMulePrivate::JumpWalkingClearance() : 0.0));
	GetCharacterMovement()->SetMovementMode(MOVE_Walking);
	RigLeapTuck = -1.0;
	SlamPhase = ETerMuleSlamPhase::Recover;
	SlamElapsed = RecoveryElapsed;
	SlamSettleEndTime = GetWorld()->GetTimeSeconds() + FMath::Max(SlamRecoverTime, 0.0f) + FMath::Max(SlamSettleTime, 0.0f);
	const FVector Ground = SlamEnd - FVector(0, 0, GetCapsuleComponent()->GetScaledCapsuleHalfHeight());
	MulticastAttackSound(SlamSound, Ground);
	PlayGroundImpactShake(Ground);
	SpawnJumpContactEffects(-1.0, RecoveryElapsed);
	AActor* Target = SlamTarget.Get();
	const bool bHitTarget = IsValid(Target) && IsInJumpImpactReach(Target->GetActorLocation());
	if (bHitTarget)
	{
		FVector Closest = Target->GetActorLocation();
		UPrimitiveComponent* Component = Cast<UPrimitiveComponent>(Target->GetRootComponent());
		if (Component) Component->GetClosestPointOnCollision(Ground, Closest);
		FHitResult Hit;
		Hit.HitObjectHandle = FActorInstanceHandle(Target);
		Hit.Component = Component;
		Hit.Location = Hit.ImpactPoint = Closest;
		// 맞은 대상은 착지 중심에서 퍼지는 쪽이 아니라 뮬이 뛰어온 방향으로 밀려난다.
		const FVector SlamDirection = GetSlamImpactDirection();
		Hit.ImpactNormal = -SlamDirection;
		Hit.TraceStart = Ground;
		Hit.TraceEnd = Closest;
		FTerCombatHitDispatchParams Params;
		Params.SourceAbilitySystem = AbilitySystem;
		Params.Target = Target;
		Params.SourceObject = this;
		Params.HitResult = Hit;
		Params.HitId = SlamHitId;
		Params.AttackTag = TerCombatGameplayTags::Attack_MuleJumpSlam;
		Params.AttackDirection = SlamDirection;
		Params.bCanBeGuarded = true;
		Params.bUseAttackDirectionForGuard = true;
		Params.FixedDamage = SlamDamage;
		Params.PoiseDamage = SlamPoiseDamage;
		Params.ReactionStage = TerCombatGameplayTags::Reaction_Falldown_GuardKnockback;
		FTerCombatHitDispatcher::Dispatch(Params);
	}
	FVector Feet[4];
	if (GetLandingFootprint(Feet)) TriggerImpactMines(Feet, 0.0);
	if (bSlamPendingDown)
	{
		CancelSlam();
		EnterDownedState();
	}
}

bool ATerMuleCarrier::TryCrushPrimedBetty(ATerSilkTrapBouncingBetty* Betty, const bool bLandingPose, const bool bFrontFeetOnly)
{
	if (!HasAuthority() || bDestroyed || bExecutionActive || SlamPhase == ETerMuleSlamPhase::Air
		|| !IsValid(Betty) || !Betty->IsPrimedForCarrier()) return false;
	FVector Feet[4];
	if (bLandingPose)
	{
		if (bFrontFeetOnly)
		{
			FVector StompFeet[2];
			if (IsBulldozerPhase())
			{
				GetBulldozerFootprint(StompFeet, FMath::Max(RigBulldozerPose.Z, 0.0));
				return TryCrushImpactMine(Betty, MakeArrayView(StompFeet, 1), StompRadius, 0);
			}
			GetStompFootprint(StompFeet, SlamPhase == ETerMuleSlamPhase::HeavyPlant);
			return TryCrushImpactMine(Betty, StompFeet, StompRadius, 0);
		}
		return GetLandingFootprint(Feet) && TryCrushImpactMine(Betty, Feet, 0.0, 0);
	}
	else
	{
		static const FName Toes[] = {TEXT("Leg_FL_Lower02"), TEXT("Leg_FR_Lower02"), TEXT("Leg_BR_Lower02"), TEXT("Leg_BL_Lower02")};
		for (int32 Index = 0; Index < 4; ++Index) Feet[Index] = GetMesh()->GetSocketLocation(Toes[Index]);
	}
	const FVector Mine = Betty->GetPrimedLocation();
	for (int32 Index = 0; Index < 4; ++Index)
	{
		if ((Index < 2 && (BrokenLegMask & (1 << Index))) || FVector::DistSquared(Feet[Index], Mine) > FMath::Square(Betty->GetPrimedContactRadius())) continue;
		// 여러 발에 동시에 걸쳐도 베티 하나는 몸체 장갑을 단 한 번만 깎는다.
		Betty->DetonateIntoCarrier(this, Index < 2 ? Index : 5 - Index);
		return true;
	}
	return false;
}

bool ATerMuleCarrier::GetBettySlideTarget(FVector& Left, FVector& Right) const
{
	if (!HasAuthority() || bDestroyed || bDowned || bExecutionActive || SlamPhase == ETerMuleSlamPhase::Air
		|| (BrokenLegMask & 3) == 3) return false;
	static const FName LeftToe(TEXT("Leg_FL_Lower02"));
	static const FName RightToe(TEXT("Leg_FR_Lower02"));
	Left = GetMesh()->GetSocketLocation(LeftToe);
	Right = GetMesh()->GetSocketLocation(RightToe);
	if (BrokenLegMask & 1) Left = Right;
	if (BrokenLegMask & 2) Right = Left;
	return true;
}

bool ATerMuleCarrier::IsBettySlideInReach(const ATerSilkTrapBouncingBetty& Betty, const FVector& From, const FVector& To) const
{
	FVector Left, Right;
	if (!GetBettySlideTarget(Left, Right)) return false;
	const double Radius = Betty.GetPrimedContactRadius();
	const double GroundZ = GetActorLocation().Z - GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
	if (FMath::Min(FMath::Abs(From.Z - GroundZ), FMath::Abs(To.Z - GroundZ)) > Radius) return false;
	Left.Z = Right.Z = 0.0;
	FVector OnSlide, OnFeet;
	FMath::SegmentDistToSegmentSafe(FVector(From.X, From.Y, 0), FVector(To.X, To.Y, 0), Left, Right, OnSlide, OnFeet);
	return FVector::DistSquared(OnSlide, OnFeet) <= FMath::Square(Radius);
}

bool ATerMuleCarrier::TryHitSlidingBetty(ATerSilkTrapBouncingBetty* Betty, const FVector& From, const FVector& To)
{
	if (!IsValid(Betty) || !Betty->IsPrimedForCarrier() || !IsBettySlideInReach(*Betty, From, To)) return false;
	Betty->DetonateSlidingContact(this);
	return true;
}

void ATerMuleCarrier::TriggerImpactMines(TConstArrayView<FVector> Contacts, double Radius, int32 SingleLeg)
{
	if (!HasAuthority() || bDestroyed || bExecutionActive || SlamPhase == ETerMuleSlamPhase::Air) return;
	for (TActorIterator<ATerSilkTrapBouncingBetty> It(GetWorld()); It; ++It)
		if (It->IsPrimedForCarrier()) TryCrushImpactMine(*It, Contacts, Radius, SingleLeg);
}

bool ATerMuleCarrier::TryCrushImpactMine(ATerSilkTrapBouncingBetty* Betty, TConstArrayView<FVector> Contacts,
	double Radius, int32 SingleLeg)
{
	const FVector Mine = Betty->GetPrimedLocation();
	const FVector2D Point(Mine);
	double DistanceSq = FVector::DistSquared2D(Mine, Contacts[0]);
	if (Contacts.Num() == 2)
	{
		const FVector2D Closest = FMath::ClosestPointOnSegment2D(Point, FVector2D(Contacts[0]), FVector2D(Contacts[1]));
		DistanceSq = FVector2D::DistSquared(Point, Closest);
	}
	else if (Contacts.Num() == 4)
	{
		bool bPositive = false, bNegative = false;
		for (int32 Index = 0; Index < 4; ++Index)
		{
			const FVector2D A(Contacts[Index]), B(Contacts[(Index + 1) % 4]);
			const double Side = FVector2D::CrossProduct(B - A, Point - A);
			bPositive |= Side > UE_KINDA_SMALL_NUMBER;
			bNegative |= Side < -UE_KINDA_SMALL_NUMBER;
			DistanceSq = FMath::Min(DistanceSq, FVector2D::DistSquared(Point, FMath::ClosestPointOnSegment2D(Point, A, B)));
		}
		if (!bPositive || !bNegative) DistanceSq = 0.0;
	}
	const double MineRadius = Betty->GetPrimedContactRadius();
	if (DistanceSq > FMath::Square(Radius + MineRadius)) return false;
	FVector Floor;
	const double GroundZ = FindLandingLocation(Mine, Floor) ? Floor.Z - 37.0
		: GetActorLocation().Z - GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
	if (FMath::Abs(Mine.Z - GroundZ) > MineRadius) return false;
	int32 Closest = 0;
	for (int32 Index = 1; Index < Contacts.Num(); ++Index)
		if (FVector::DistSquared2D(Contacts[Index], Mine) < FVector::DistSquared2D(Contacts[Closest], Mine)) Closest = Index;
	const int32 Leg = Contacts.Num() == 1 ? SingleLeg : (Closest < 2 ? Closest : 5 - Closest);
	Betty->DetonateIntoCarrier(this, Leg);
	return true;
}

TConstArrayView<FVector> ATerMuleCarrier::GetBakedJumpContacts() const
{
	const USkeletalMesh* MeshAsset = GetMesh()->GetSkeletalMeshAsset();
	if (!MeshAsset || !JumpAttackAnimation || !JumpAttackAnimation->GetSkeleton()) return {};
	if (CachedJumpClip == JumpAttackAnimation.Get() && CachedJumpMesh == MeshAsset) return MakeArrayView(CachedJumpContacts);

	// Sample the touchdown frame independently of the pose displayed on this tick.
	const FReferenceSkeleton& RefSkeleton = MeshAsset->GetRefSkeleton();
	const FReferenceSkeleton& AnimRef = JumpAttackAnimation->GetSkeleton()->GetReferenceSkeleton();
	const FAnimExtractContext AtContact{static_cast<double>(TerMulePrivate::JumpContactTime)};
	static const FName Soles[] = {TEXT("Leg_FL_Lower01"), TEXT("Leg_FR_Lower01"), TEXT("Leg_BR_Lower01"), TEXT("Leg_BL_Lower01")};
	constexpr int32 RigLeg[] = {0, 1, 3, 2};
	FVector Tips[4];
	for (int32 Index = 0; Index < 4; ++Index)
	{
		const int32 MeshBone = RefSkeleton.FindBoneIndex(Soles[Index]);
		int32 Bone = AnimRef.FindBoneIndex(Soles[Index]);
		if (MeshBone == INDEX_NONE || Bone == INDEX_NONE) return {};
		const FTransform Rest = FAnimationRuntime::GetComponentSpaceTransformRefPose(RefSkeleton, MeshBone);
		FVector Tip = Rest.InverseTransformPosition(Ter::MuleRig::GetToeTipRest(RigLeg[Index]));
		for (; Bone != INDEX_NONE; Bone = AnimRef.GetParentIndex(Bone))
		{
			FTransform Local = AnimRef.GetRefBonePose()[Bone];
			JumpAttackAnimation->GetBoneTransform(Local, FSkeletonPoseBoneIndex(Bone), AtContact, false);
			Tip = Local.TransformPosition(Tip);
		}
		Tips[Index] = Tip;
	}
	for (int32 Index = 0; Index < 4; ++Index) CachedJumpContacts[Index] = Tips[Index];
	CachedJumpClip = JumpAttackAnimation;
	CachedJumpMesh = MeshAsset;
	return MakeArrayView(CachedJumpContacts);
}

bool ATerMuleCarrier::GetLandingFootprint(FVector (&OutFeet)[4]) const
{
	const USkeletalMesh* MeshAsset = GetMesh()->GetSkeletalMeshAsset();
	if (!MeshAsset) return false;
	if (bShowingJumpPose && JumpAttackAnimation && JumpAttackAnimation->GetSkeleton())
	{
		const TConstArrayView<FVector> Contacts = GetBakedJumpContacts();
		if (Contacts.IsEmpty()) return false;
		for (int32 Index = 0; Index < 4; ++Index)
			OutFeet[Index] = GetMesh()->GetComponentTransform().TransformPosition(Contacts[Index]);
		return true;
	}
	const FReferenceSkeleton& RefSkeleton = MeshAsset->GetRefSkeleton();
	const TCHAR* Toes[] = {TEXT("Leg_FL_Lower02"), TEXT("Leg_FR_Lower02"), TEXT("Leg_BR_Lower02"), TEXT("Leg_BL_Lower02")};
	for (int32 Index = 0; Index < 4; ++Index)
	{
		const int32 BoneIndex = RefSkeleton.FindBoneIndex(Toes[Index]);
		if (BoneIndex == INDEX_NONE) return false;
		OutFeet[Index] = GetMesh()->GetComponentTransform().TransformPosition(
			FAnimationRuntime::GetComponentSpaceTransformRefPose(RefSkeleton, BoneIndex).GetLocation());
	}
	return true;
}

void ATerMuleCarrier::FinishAttack()
{
	SlamPhase = ETerMuleSlamPhase::None;
	SlamElapsed = 0.0f;
	// On a completed recovery, both melee and jump become eligible after the same idle beat.
	AttackIdleUntil = GetWorld()->GetTimeSeconds() + 1.0;
	NextStompTime = AttackIdleUntil;
	NextSlamTime = AttackIdleUntil;
}

void ATerMuleCarrier::CancelAttackForArmorBreak()
{
	// 장갑이 터지며 하던 공격을 버린다. 반응(움찔·장갑 거미 배치)이 끝나도 바로 다시 공격하지 않게 대기시간을 새로 건다.
	const bool bWasAttacking = SlamPhase != ETerMuleSlamPhase::None;
	CancelSlam();
	if (!bWasAttacking) return;
	const double Now = GetWorld()->GetTimeSeconds();
	NextStompTime = FMath::Max(NextStompTime, Now + FMath::Max(StompCooldown, 0.0f));
	NextSlamTime = FMath::Max(NextSlamTime, Now + FMath::Max(SlamCooldown, 0.0f) * 0.5);
}

void ATerMuleCarrier::CancelSlam()
{
	if (HasAuthority() && SlamPhase != ETerMuleSlamPhase::None) MulticastAttackSound(nullptr, GetActorLocation());
	if (SlamPhase == ETerMuleSlamPhase::BulldozerDash) MulticastSetBulldozerRumble(0.0f);
	StopJumpPlayback();
	DiveCollider->EndDive(*this);
	FinishBulldozerSoil();
	bStompFollowUpPending = false;
	bBulldozerDashHit = false;
	RigBulldozerPose = FVector(0, 0, -1);
	if (SlamPhase == ETerMuleSlamPhase::None) return;
	if (SlamPhase == ETerMuleSlamPhase::Air)
	{
		FVector Floor;
		if (FindLandingLocation(GetActorLocation(), Floor))
			SetActorLocation(Floor + FVector(0, 0, GetCapsuleComponent()->GetScaledCapsuleHalfHeight() - 37.0));
		GetCharacterMovement()->SetMovementMode(MOVE_Walking);
	}
	// 근접 내려찍기는 시작할 때 이미 자기 대기시간을 걸었으므로 점프 대기시간을 건드리지 않는다.
	const bool bWasStomp = SlamPhase >= ETerMuleSlamPhase::StompRaise;
	StopAttackWarning();
	SlamPhase = ETerMuleSlamPhase::None;
	SlamElapsed = 0.0f;
	RigLeapTuck = -1.0;
	RigFrontLift = 0.0;
	RigStompClosure = 0.0;
	bSlamPendingDown = false;
	SlamSettleEndTime = 0.0;
	if (!bWasStomp) NextSlamTime = GetWorld()->GetTimeSeconds() + FMath::Max(SlamCooldown, 0.0f);
}

void ATerMuleCarrier::BeginStompSweep(AActor* Target)
{
	StopNavigationFollow();
	SlamTarget = Target;
	LastMeleeAttack = SlamPhase = ETerMuleSlamPhase::StompSweep;
	SlamElapsed = 0.0f;
	SweepSampleTime = 0.0;
	SweepStartRotation = GetActorRotation();
	bHasSweepArmSample = false;
	bSweepArmHit = false;
	SweepParry = {};
	CacheStompContacts();
	MulticastAttackSound(WindupSound, GetActorLocation());
	StartAttackWarning();
}

void ATerMuleCarrier::SweepGroundImpact(FVector Contact, bool bHull, const FVector* PerimeterContact)
{
	FVector Floor;
	if (FindLandingLocation(Contact, Floor)) Contact.Z = Floor.Z - 37.0;
	MulticastAttackSound(bHull ? SlamSound : StompSound, Contact);
	const float Scale = bHull ? 1.18f : 0.70f;
	SpawnGroundDebris(Contact + FVector(0, 0, 37), FVector::UpVector, GetSlamImpactDirection(), 0.8f);
	SpawnExecutionFX(SlamFootDustFX, Contact, SlamFootDustScale * Scale);
	AActor* Target = SlamTarget.Get();
	if (!IsValid(Target)) return;
	const FVector At = Target->GetActorLocation();
	// A pawn can be pushed to the hull's rim just before touchdown. Test the
	// falling hull against the pawn's near edge, as we do for the sweeping arm.
	const bool bHit = bHull
		? FVector::DistSquared2D(At, Contact) <= FMath::Square(StompRadius + 65.0f + Target->GetSimpleCollisionRadius())
			&& FMath::Abs(At.Z - Contact.Z) < 230.0
		: IsInStompFootReach(At, Contact, StompRadius * TerMulePrivate::MeleeStampRadiusScale);
	if (!bHit && !PerimeterContact) return;
	static const FName HullId(TEXT("MuleSweepHull"));
	DispatchSweepHit(Target, bHit ? Contact : *PerimeterContact, bHull ? HullId : TerMulePrivate::SweepStampId, !bHull);
}

void ATerMuleCarrier::DispatchSweepHit(AActor* Target, const FVector& Contact, FName HitId, bool bWeak)
{
	FTerCombatHitDispatchParams Hit = MakeStompHit(Target, Contact);
	Hit.HitId = HitId;
	if (HitId != TerMulePrivate::SweepStampId) Hit.HeldParryAttack = &SweepParry;
	// The flurry stamps land along the heading their steps turned to; the lunge keeps the heading it set off on.
	Hit.AttackDirection = (HitId == TerMulePrivate::SweepStampId ? GetActorRotation() : SweepStartRotation).Vector().GetSafeNormal2D();
	Hit.bUseAttackDirectionForGuard = true;
	Hit.HitResult.ImpactNormal = -Hit.AttackDirection;
	Hit.AttackType = bWeak ? ETerAttackType::Weak : ETerAttackType::Strong;
	if (bWeak)
	{
		Hit.FixedDamage *= 0.5f;
		Hit.PoiseDamage *= 0.5f;
		Hit.ReactionStage = TerCombatGameplayTags::Reaction_Light;
	}
	FTerCombatHitDispatcher::Dispatch(Hit);
}

// Sweep overlapping spheres down each rigid link against the target capsule in target-relative space.
// Clip the motion in time first so a long frame cannot turn an earlier brush into a strike.
static bool SweepLeftArmAgainstCapsule(TConstArrayView<FSphere> Arm, TConstArrayView<FVector> Previous,
	const FVector& Center, double Radius, double HalfHeight, double StartAlpha, double EndAlpha, FVector& HitPoint)
{
	const FVector Axis = FVector::UpVector * FMath::Max(0.0, HalfHeight - Radius);
	for (int32 Link = 1; Link < Arm.Num(); ++Link)
	{
		const FSphere& A = Arm[Link - 1];
		const FSphere& B = Arm[Link];
		const int32 Steps = FMath::Max(1, FMath::CeilToInt(FVector::Distance(A.Center, B.Center) / FMath::Min(A.W, B.W)));
		for (int32 I = (Link == 1 ? 0 : 1); I <= Steps; ++I)
		{
			const double U = double(I) / Steps;
			const double Reach = FMath::Lerp(A.W, B.W, U) + Radius;
			const FVector Now = FMath::Lerp(A.Center, B.Center, U) - Center;
			const FVector Before = Previous.IsEmpty() ? Now : FMath::Lerp(Previous[Link - 1], Previous[Link], U);
			FVector OnArm, OnAxis;
			FMath::SegmentDistToSegmentSafe(FMath::Lerp(Before, Now, StartAlpha), FMath::Lerp(Before, Now, EndAlpha),
				-Axis, Axis, OnArm, OnAxis);
			if (FVector::DistSquared(OnArm, OnAxis) <= FMath::Square(Reach))
			{
				HitPoint = Center + OnAxis + (OnArm - OnAxis).GetSafeNormal() * Radius;
				return true;
			}
		}
	}
	return false;
}

void ATerMuleCarrier::CheckSweepContacts(UControlRigComponent* Component)
{
	if (RearKickLeg != INDEX_NONE && HasAuthority()) CheckRearKickContact(*Component);
	if (IsInEmergency() && EscapeDeadline >= 0.0 && HasAuthority())
	{
		UpdateEmergencyFrontBlock();
		return;
	}
	using namespace Ter::MuleRig::Sweep;
	if (SlamPhase != ETerMuleSlamPhase::StompSweep || !HasAuthority() || SlamElapsed <= SweepSampleTime || SweepSampleTime >= SlideEnd) return;
	const FTransform& World = Component->GetComponentTransform();
	auto Toe = [&](FName Bone, int32 Index)
	{
		const FVector Local = Component->GetInitialBoneTransform(Bone).InverseTransformPosition(Ter::MuleRig::GetToeTipRest(Index));
		return World.TransformPosition(Component->GetBoneTransform(Bone).TransformPosition(Local));
	};
	static const FName RightToe(TEXT("Leg_FR_Lower01")), LeftToe(TEXT("Leg_FL_Lower01")), LeftAnkle(TEXT("Leg_FL_Lower08")),
		LeftElbow(TEXT("Leg_FL_Lower00"));
	if (SlamElapsed < Launch)
	{
		SweepSampleTime = SlamElapsed;
		return;
	}
	auto Joint = [&](FName Bone) { return World.TransformPosition(Component->GetBoneTransform(Bone).GetLocation()); };
	static const FName HeadBone(TEXT("Head")), BodyBone(TEXT("Body_008")), RightElbow(TEXT("Leg_FR_Lower00")),
		RightAnkle(TEXT("Leg_FR_Lower08")), RearLeftHip(TEXT("Leg_BL_Upper")), RearRightHip(TEXT("Leg_BR_Upper"));
	const FVector Head = Joint(HeadBone);
	static const FName LeftShoulder(TEXT("Leg_FL_Mid"));
	const FSphere LeftArm[] = {
		FSphere(Joint(LeftShoulder), 44), FSphere(Joint(LeftElbow), 65), FSphere(Joint(LeftAnkle), 50),
		FSphere(Joint(LeftToe), 34), FSphere(Toe(LeftToe, 0), 32)
	};
	static_assert(UE_ARRAY_COUNT(LeftArm) == UE_ARRAY_COUNT(SweepPreviousArmRelative));
	// Front armor and rear hip mounts define the footprint. The trailing hind feet stay outside it.
	const FSphere ArmorBounds[] = {
		FSphere(Joint(BodyBone), 100), FSphere(Head, 85), FSphere(Joint(RearLeftHip), 48), FSphere(Joint(RearRightHip), 48),
		LeftArm[1], LeftArm[2], LeftArm[4],
		FSphere(Joint(RightElbow), 65), FSphere(Joint(RightAnkle), 50), FSphere(Toe(RightToe, 1), 32)
	};
	const double Expansion = FMath::SmoothStep(Launch, StrikeEnd, double(SlamElapsed));
	DiveCollider->FitPose(ArmorBounds, GetActorLocation().Z - GetCapsuleComponent()->GetScaledCapsuleHalfHeight(),
		GetCapsuleComponent()->GetScaledCapsuleRadius(), Expansion);
	AActor* Target = SlamTarget.Get();
	ACharacter* Character = Cast<ACharacter>(Target);
	double Enter = 0.0, Leave = 0.0;
	FVector Push = FVector::ZeroVector;
	FVector Contact = FVector::ZeroVector;
	bool bTouches = false;
	const bool bTargetCollidable = IsValid(Target) && (!Character || (!Character->GetAttachParentActor() && Character->GetCapsuleComponent()->IsQueryCollisionEnabled()));
	const double Dt = SlamElapsed - SweepSampleTime;
	if (bTargetCollidable)
	{
		float Radius, HalfHeight;
		Target->GetSimpleCollisionCylinder(Radius, HalfHeight);
		const FVector Center = Target->GetActorLocation();
		bTouches = DiveCollider->ClipContact(Center, Radius, HalfHeight, Enter, Leave, Push);
		Contact = Center - (Push.IsNearlyZero() ? SweepStartRotation.Vector() : Push.GetSafeNormal()) * Radius;
		if (!bSweepArmHit && SlamElapsed >= StrikeContactStart && SweepSampleTime < Crash)
		{
			const double StartAlpha = FMath::Max(0.0, (StrikeContactStart - SweepSampleTime) / Dt);
			const double EndAlpha = FMath::Min(1.0, (Crash - SweepSampleTime) / Dt);
			const TConstArrayView<FVector> Previous(SweepPreviousArmRelative, bHasSweepArmSample ? UE_ARRAY_COUNT(LeftArm) : 0);
			FVector ArmContact;
			if (SweepLeftArmAgainstCapsule(LeftArm, Previous, Center, Radius, HalfHeight, StartAlpha, EndAlpha, ArmContact))
			{
				bSweepArmHit = true;
				static const FName SweepId(TEXT("MuleSweepArm"));
				DispatchSweepHit(Target, ArmContact, SweepId, false);
				if (SlamPhase != ETerMuleSlamPhase::StompSweep) return;
				// Landing starts a separate parry sequence, even when both contacts resolve this frame.
				SweepParry.bRequiresNewPress = SweepParry.Defender.IsValid();
			}
		}
	}
	const double FirstContact = FMath::Lerp(SweepSampleTime, static_cast<double>(SlamElapsed), Enter);
	const double LastContact = FMath::Lerp(SweepSampleTime, static_cast<double>(SlamElapsed), Leave);
	if (SweepSampleTime < Crash && SlamElapsed >= Crash)
	{
		const FVector AtHead = SweepSampleTime < Launch ? Head : FMath::Lerp(SweepPreviousHead, Head, (Crash - SweepSampleTime) / Dt);
		BeginGroundScrape(AtHead + (LeftArm[1].Center - Head) * 0.55, SweepStartRotation.Vector(), LeftArm[1], LeftArm[3]);
		const bool bContactAtLanding = bTouches && FirstContact <= Crash && LastContact >= Crash;
		SweepGroundImpact(AtHead, true, bContactAtLanding ? &Contact : nullptr);
		if (SlamPhase == ETerMuleSlamPhase::StompSweep && SlamElapsed < SlideEnd)
			MulticastAttackSound(SlideDirtSound, LeftArm[1].Center);
		if (SlamPhase != ETerMuleSlamPhase::StompSweep) return;
	}
	if (SlamElapsed >= Crash)
	{
		const FVector Drag = FMath::Lerp(Head, LeftArm[1].Center, 0.55);
		ExtendGroundScrape(Drag, SlamElapsed >= SlideEnd);
	}
	if (bTouches && SlamElapsed >= Crash)
	{
		static const FName SlideId(TEXT("MuleSweepSlide"));
		for (double Beat = Crash + 0.10; Beat < SlideEnd && Beat <= SlamElapsed; Beat += 1.0 / 3.0)
		{
			if (Beat <= SweepSampleTime || Beat < FirstContact || Beat > LastContact) continue;
			DispatchSweepHit(Target, Contact, SlideId, true);
			if (SlamPhase != ETerMuleSlamPhase::StompSweep) return;
		}
	}
	// Resolve once, horizontally, even when the player was inside the arms at takeoff.
	if (bTouches && !Push.IsNearlyZero() && IsValid(Character))
		TerMulePrivate::MovePastArmor(*Character, *this, Push);
	SweepPreviousHead = Head;
	bHasSweepArmSample = !bSweepArmHit && SlamElapsed < Crash && bTargetCollidable && IsValid(Target);
	if (bHasSweepArmSample)
	{
		const FVector CenterAfterPush = Target->GetActorLocation();
		for (int32 I = 0; I < UE_ARRAY_COUNT(LeftArm); ++I)
			SweepPreviousArmRelative[I] = LeftArm[I].Center - CenterAfterPush;
	}
	if (SlamElapsed >= SlideEnd) DiveCollider->EndDive(*this);
	SweepSampleTime = SlamElapsed;
}

void ATerMuleCarrier::BeginComboStomp(AActor* Target)
{
	LastMeleeAttack = ETerMuleSlamPhase::ComboStomp;
	bStompFollowUpPending = false;
	SlamTarget = Target;
	SlamPhase = ETerMuleSlamPhase::ComboStomp;
	SlamElapsed = 0.0f;
	StopNavigationFollow();
	NextStompTime = GetWorld()->GetTimeSeconds() + FMath::Max(StompCooldown, 0.0f);
	CacheStompContacts();
	MulticastAttackSound(WindupSound, GetActorLocation());
	StartAttackWarning();
}

void ATerMuleCarrier::CacheStompContacts()
{
	GetStompFootprint(ComboContacts);
	for (int32 Side = 0; Side < 2; ++Side)
	{
		FVector Floor;
		ComboFloorNormals[Side] = FVector::ZeroVector;
		if (FindLandingLocation(ComboContacts[Side], Floor, &ComboFloorNormals[Side])) ComboContacts[Side].Z = Floor.Z - 37.0;
		ComboContactLocal[Side] = GetActorTransform().InverseTransformPosition(ComboContacts[Side]);
	}
	PushComboContactsToRig();
}

void ATerMuleCarrier::PushComboContactsToRig()
{
	UControlRig* Rig = ProceduralRig->GetControlRig();
	if (!Rig) return;
	const FTransform& ToWorld = ProceduralRig->GetComponentTransform();
	static const FName ContactVariables[] = {TEXT("CarrierComboContactFL"), TEXT("CarrierComboContactFR")};
	for (int32 Side = 0; Side < 2; ++Side)
		Rig->SetPublicVariableValue<FVector>(ContactVariables[Side], ToWorld.InverseTransformPosition(ComboContacts[Side]));
}

void ATerMuleCarrier::UpdateSweepStep(const int32 Beat, const double Previous)
{
	using namespace Ter::MuleRig::Sweep;
	// The step rides the striking foot's existing stroke, from its lift to its impact.
	UpdateStrikeStep(StampTimes[Beat] - (Beat == 1 ? 0.50 : 0.36), StampTimes[Beat], Ter::MuleRig::ComboStomp::IsRight(Beat) ? 1 : 0,
		Previous, SweepStepAdvance);
}

void ATerMuleCarrier::UpdateStrikeStep(const double Lift, const double Impact, const int32 Side, const double Previous,
	const double MaxAdvance)
{
	if (SlamElapsed < Lift || Previous >= Impact) return;
	if (Previous < Lift)
	{
		// Turn toward the target within its caps, then step until the strike spot reaches it, at most MaxAdvance.
		SweepStepStart = GetActorTransform();
		SweepStepYaw = SweepStepDistance = 0.0;
		const double StartYaw = SweepStepStart.Rotator().Yaw;
		// A turn away from the other, planted front foot pushes that foot outward under the body, which its leg follows, so
		// the body pivots about its hind legs and swings its front toward the target. A turn toward it pulls the foot in
		// under the chest, so that turn stays small and pivots just behind the foot; pivoting farther back carries the foot
		// beyond its leg's reach.
		SweepStepPivot = ComboContacts[1 - Side] - SweepStepStart.GetRotation().GetForwardVector().GetSafeNormal2D() * StrikeStepPivotBack;
		const AActor* Target = SlamTarget.Get();
		const FVector ToTarget = IsValid(Target) ? (Target->GetActorLocation() - SweepStepStart.GetLocation()).GetSafeNormal2D() : FVector::ZeroVector;
		if (!ToTarget.IsNearlyZero())
		{
			const double Delta = FMath::FindDeltaAngleDegrees(StartYaw, ToTarget.Rotation().Yaw);
			const bool bOutside = (Delta > 0.0) == (Side == 1);
			SweepStepYaw = FMath::Sign(Delta) * FMath::Min(FMath::Abs(Delta), static_cast<double>(bOutside ? StrikeStepTurnOutside : StrikeStepTurnInside));
			if (bOutside) SweepStepPivot = GetRestHindMidpoint();
			const FTransform Pose = GetSweepStepPose(SweepStepYaw);
			const FVector Strike = Pose.TransformPosition(ComboContactLocal[Side]);
			SweepStepDistance = FMath::Clamp(FVector::DotProduct(Target->GetActorLocation() - Strike, Pose.GetRotation().GetForwardVector()),
				0.0, MaxAdvance);
		}
		SweepStepPivot.Z = SweepStepStart.GetLocation().Z;
		// The striking foot lands at its own spot under the stepped body, wherever the previous stroke left it.
		FTransform Final = GetSweepStepPose(SweepStepYaw);
		Final.AddToTranslation(Final.GetRotation().GetForwardVector() * SweepStepDistance);
		SweepStepFrom = ComboContacts[Side];
		SweepStepTo = Final.TransformPosition(ComboContactLocal[Side]);
		FVector Floor;
		ComboFloorNormals[Side] = FVector::ZeroVector;
		if (FindLandingLocation(SweepStepTo, Floor, &ComboFloorNormals[Side])) SweepStepTo.Z = Floor.Z - 37.0;
	}
	const double Step = FMath::SmoothStep(Lift, Impact, FMath::Min(static_cast<double>(SlamElapsed), Impact));
	ComboContacts[Side] = FMath::Lerp(SweepStepFrom, SweepStepTo, Step);
	const FTransform Pose = GetSweepStepPose(SweepStepYaw * Step);
	const FVector Current = GetActorLocation();
	FVector Location = Pose.GetLocation()
		+ FRotator(0.0, SweepStepStart.Rotator().Yaw + SweepStepYaw, 0.0).Vector() * (SweepStepDistance * Step);
	Location.Z = Current.Z;
	FHitResult Hit;
	GetCharacterMovement()->SafeMoveUpdatedComponent(Location - Current, Pose.Rotator(), true, Hit);
}

FTransform ATerMuleCarrier::GetSweepStepPose(const double Yaw) const
{
	const FQuat Turn(FVector::UpVector, FMath::DegreesToRadians(Yaw));
	return FTransform(FRotator(0.0, SweepStepStart.Rotator().Yaw + Yaw, 0.0),
		SweepStepPivot + Turn.RotateVector(SweepStepStart.GetLocation() - SweepStepPivot));
}

void ATerMuleCarrier::MulticastGroundDecal_Implementation(UMaterialInterface* Material, FVector_NetQuantize10 Point,
	FRotator Rotation, FVector_NetQuantize10 HalfSize, uint8 Layer, float ScrapeStart, float ScrapeEnd, bool bLast)
{
	if (GetNetMode() == NM_DedicatedServer || !Material) return;
	const bool bScrape = Material == GroundScrapeMaterial;
	const FLinearColor Span(ScrapeStart, ScrapeEnd, bLast ? 1.f : 0.f);
	if (bScrape && GroundScrapeUnderlay)
	{
		if (UDecalComponent* Underlay = UGameplayStatics::SpawnDecalAtLocation(this, GroundScrapeUnderlay, HalfSize, Point, Rotation, 3.5f))
		{
			Underlay->SetSortOrder(2);
			Underlay->SetDecalColor(Span);
			Underlay->SetFadeOut(2.5f, 1.0f, false);
		}
	}
	if (UDecalComponent* Mark = UGameplayStatics::SpawnDecalAtLocation(this, Material, HalfSize, Point, Rotation, 3.5f))
	{
		Mark->SetSortOrder(Layer);
		if (bScrape) Mark->SetDecalColor(Span);
		// Match Crunch's pound crater: hold 1.5 seconds, then fade for one second.
		Mark->SetFadeOut(bScrape ? 2.5f : 1.5f, 1.0f, false);
	}
}

void ATerMuleCarrier::StampGroundCrater(const FVector& Point, const FVector& Normal, double Extent, bool bHeavy, double Roll)
{
	UMaterialInterface* Material = bHeavy ? ComboFinisherCraterMaterial.Get() : ComboCraterMaterial.Get();
	if (!Material || Normal.IsNearlyZero()) return;
	FRotator Rotation = (-Normal).Rotation();
	Rotation.Roll = Roll;
	if (!bHeavy)
	{
		// Feather the stomp's sides while keeping the central impression unchanged.
		const FVector Across = FRotationMatrix(Rotation).GetUnitAxis(EAxis::Y);
		for (const double Side : { -1.0, 1.0 })
		{
			FRotator EdgeRotation = Rotation;
			EdgeRotation.Roll += Side * 8.0;
			MulticastGroundDecal(Material, Point + Across * (Extent * 0.73 * Side), EdgeRotation,
				FVector(18, Extent * 0.42, Extent * 0.72), 0);
		}
	}
	MulticastGroundDecal(Material, Point, Rotation, FVector(18, Extent, Extent), 1);
}

void ATerMuleCarrier::StampFrontCrater(const FVector& FootCenter, double Extent)
{
	// Use the impact depth; only the lateral offset compensates the asymmetric crater artwork.
	const FVector Forward = GetActorForwardVector().GetSafeNormal2D();
	const FVector Right = FVector::CrossProduct(FVector::UpVector, Forward);
	const FVector Origin = GetActorLocation();
	const double Depth = (FootCenter - Origin).Dot(Forward);
	FVector Point = Origin + Forward * Depth + Right * (0.14 * Extent);
	Point.Z = FootCenter.Z;
	FVector Floor, Normal;
	if (ComboFinisherCraterMaterial && FindLandingLocation(Point, Floor, &Normal))
		MulticastGroundDecal(ComboFinisherCraterMaterial, Floor - FVector(0, 0, 37),
			FRotationMatrix::MakeFromXZ(-Normal, Forward).Rotator(), FVector(18, Extent, Extent), 1);
}

void ATerMuleCarrier::BeginGroundScrape(const FVector& Start, const FVector& Direction, const FSphere& Elbow, const FSphere& Tip)
{
	const FVector Across = FVector::CrossProduct(FVector::UpVector, Direction).GetSafeNormal2D();
	const double ElbowOffset = FVector::DotProduct(Elbow.Center - Start, Across);
	const double TipOffset = FVector::DotProduct(Tip.Center - Start, Across);
	const double MinEdge = FMath::Min(ElbowOffset - Elbow.W, TipOffset - Tip.W);
	const double MaxEdge = FMath::Max(ElbowOffset + Elbow.W, TipOffset + Tip.W);
	GroundScrapeCursor = Start + Across * ((MinEdge + MaxEdge) * 0.5);
	GroundScrapeDistance = 0.0;
	// The scrape material feathers its outer edge beyond the arm's bearing surface.
	constexpr double VisibleWidthFraction = 0.82;
	GroundScrapeHalfWidth = (MaxEdge - MinEdge) * 0.5 / VisibleWidthFraction;
}

void ATerMuleCarrier::ExtendGroundScrape(const FVector& End, bool bLast)
{
	// Accumulate real contact travel so blocked motion leaves no mark beyond the obstacle.
	const FVector Direction = (SlamPhase == ETerMuleSlamPhase::StompSweep ? SweepStartRotation.Vector() : BulldozerDirection).GetSafeNormal2D();
	const double Distance = (End - GroundScrapeCursor).Dot(Direction);
	if (!GroundScrapeMaterial) return;
	if (Distance < (bLast ? 5.0 : 55.0))
	{
		if (bLast && GroundScrapeDistance > 0.0) StampGroundScrapeEdge(GroundScrapeCursor, Direction, true);
		return;
	}
	const FVector SectionStart = GroundScrapeCursor;
	const FVector Middle = GroundScrapeCursor + Direction * (Distance * 0.5);
	GroundScrapeCursor += Direction * Distance;
	GroundScrapeCursor.Z = End.Z;
	const double Start = GroundScrapeDistance;
	GroundScrapeDistance += Distance;
	FVector Floor, Normal;
	if (!FindLandingLocation(Middle, Floor, &Normal)) return;
	if (Start == 0.0) StampGroundScrapeEdge(SectionStart, Direction, false);
	if (bLast) StampGroundScrapeEdge(GroundScrapeCursor, Direction, true);
	const FVector Along = FVector::VectorPlaneProject(Direction, Normal).GetSafeNormal();
	const double Length = Distance / FMath::Max(Along.Size2D(), UE_SMALL_NUMBER);
	// Sample one continuous soil pattern in travelled metres, even across differently sized sections.
	constexpr double Overlap = 0.5;
	MulticastGroundDecal(GroundScrapeMaterial, Floor - FVector(0, 0, 37),
		FRotationMatrix::MakeFromXZ(-Normal, Along).Rotator(), FVector(24, GroundScrapeHalfWidth, Length * 0.5 + Overlap), 4,
		(Start - Overlap) * 0.01, (GroundScrapeDistance + Overlap) * 0.01, bLast);
}

void ATerMuleCarrier::StampGroundScrapeEdge(const FVector& Center, const FVector& Direction, bool bTrailing)
{
	if (!ComboCraterMaterial) return;
	const FVector Across = FVector::CrossProduct(FVector::UpVector, Direction);
	const double Facing = bTrailing ? 1.0 : -1.0;
	// Overlap three flattened dirt impressions across the contact edge, beneath the furrows.
	constexpr double AcrossOffsets[] = { -0.54, -0.02, 0.53 };
	constexpr double AlongOffsets[] = { 0.015, 0.085, -0.025 };
	constexpr double Depths[] = { 0.36, 0.43, 0.33 };
	for (int32 I = 0; I < UE_ARRAY_COUNT(AcrossOffsets); ++I)
	{
		const FVector Point = Center + (Across * AcrossOffsets[I] + Direction * AlongOffsets[I]) * (GroundScrapeHalfWidth * Facing);
		FVector Floor, Normal;
		if (!FindLandingLocation(Point, Floor, &Normal)) continue;
		const FVector Along = FVector::VectorPlaneProject(Direction * Facing, Normal).GetSafeNormal();
		MulticastGroundDecal(ComboCraterMaterial, Floor - FVector(0, 0, 37),
			FRotationMatrix::MakeFromXZ(-Normal, Along).Rotator(), FVector(24, 0.45 * GroundScrapeHalfWidth, Depths[I] * GroundScrapeHalfWidth), 3);
	}
}

void ATerMuleCarrier::ComboStompImpact(const int32 Beat)
{
	using namespace Ter::MuleRig::ComboStomp;
	const bool bHeavy = Beat == Finisher;
	const int32 Side = IsRight(Beat) ? 1 : 0;
	const FVector& Contact = ComboContacts[Side];
	MulticastAttackSound(bHeavy ? SlamSound : StompSound, Contact);
	// Keep both one-foot bursts below the jump landing, with a stronger finisher.
	SpawnExecutionFX(SlamFootDustFX, Contact, SlamFootDustScale * (bHeavy ? 0.75f : 0.45f));
	SpawnGroundDebris(Contact + FVector(0, 0, 37), ComboFloorNormals[Side], GetActorForwardVector(), 0.8f);
	StampGroundCrater(Contact, ComboFloorNormals[Side], bHeavy ? TerMulePrivate::HeavyCraterExtent : TerMulePrivate::LightCraterExtent, bHeavy, Beat * 67.0);
	const float FootRadius = StompRadius * (bHeavy ? 1.0f : 0.85f);
	if (AActor* Target = SlamTarget.Get())
	{
		const FVector Location = Target->GetActorLocation();
		const float HitRadius = FootRadius * (bHeavy ? TerMulePrivate::ComboFinisherHitRadiusScale : TerMulePrivate::MeleeStampRadiusScale);
		if (IsInStompFootReach(Location, Contact, HitRadius))
		{
			static const FName HitIds[] = {TEXT("MuleComboRight"), TEXT("MuleComboLeft"), TEXT("MuleComboFinisher")};
			static_assert(UE_ARRAY_COUNT(HitIds) == UE_ARRAY_COUNT(ImpactTimes));
			FTerCombatHitDispatchParams Hit = MakeStompHit(Target, Contact);
			Hit.HitId = HitIds[Beat];
			Hit.AttackType = bHeavy ? ETerAttackType::Strong : ETerAttackType::Weak;
			Hit.ReactionStage = bHeavy ? TerCombatGameplayTags::Reaction_Falldown : TerCombatGameplayTags::Reaction_Light;
			if (!bHeavy)
			{
				Hit.FixedDamage *= 0.5f;
				Hit.PoiseDamage *= 0.5f;
			}
			FTerCombatHitDispatcher::Dispatch(Hit);
		}
	}
	TriggerImpactMines(MakeArrayView(&Contact, 1), FootRadius, Side);
}

void ATerMuleCarrier::BeginHeavyPlant(AActor* Target)
{
	LastMeleeAttack = SlamPhase = ETerMuleSlamPhase::HeavyPlant;
	SlamTarget = Target;
	SlamElapsed = 0.0f;
	MeleeAimStartYaw = GetActorRotation().Yaw;
	MeleeAimTurnRate = 0.0;
	bStompFollowUpPending = false;
	NextStompTime = GetWorld()->GetTimeSeconds() + FMath::Max(StompCooldown, 0.0f);
	StopNavigationFollow();
	MulticastAttackSound(WindupSound, GetActorLocation());
	StartAttackWarning();
}

FVector ATerMuleCarrier::GetRestHindMidpoint() const
{
	return ProceduralRig->GetComponentTransform().TransformPosition(
		(Ter::MuleRig::GetToeTipRest(2) + Ter::MuleRig::GetToeTipRest(3)) * 0.5);
}

void ATerMuleCarrier::UpdateMeleeAim(const float DeltaSeconds, const double SpeedScale, const double MaxTurn, const double PeakSpeed,
	const FVector& Pivot)
{
	if (DeltaSeconds <= 0.0f) return;
	const double Yaw = GetActorRotation().Yaw;
	const double Turned = FMath::FindDeltaAngleDegrees(MeleeAimStartYaw, Yaw);
	// The turn still owed toward the target, kept within the cap measured from the yaw the attack started at.
	double Wanted = 0.0;
	const AActor* Target = SlamTarget.Get();
	const FVector ToTarget = IsValid(Target) ? (Target->GetActorLocation() - GetActorLocation()).GetSafeNormal2D() : FVector::ZeroVector;
	if (!ToTarget.IsNearlyZero())
		Wanted = FMath::Clamp(Turned + FMath::FindDeltaAngleDegrees(Yaw, ToTarget.Rotation().Yaw), -MaxTurn, MaxTurn) - Turned;
	// Speed up and settle smoothly: approach the owed turn at a rate eased by distance, limited by speed and acceleration.
	constexpr double SettleRate = 6.0;
	constexpr double TurnAcceleration = 600.0;
	const double MaxRate = PeakSpeed * FMath::Clamp(SpeedScale, 0.0, 1.0);
	const double DesiredRate = FMath::Clamp(Wanted * SettleRate, -MaxRate, MaxRate);
	MeleeAimTurnRate = FMath::Clamp(FMath::FInterpConstantTo(MeleeAimTurnRate, DesiredRate, DeltaSeconds, TurnAcceleration), -MaxRate, MaxRate);
	double Turn = MeleeAimTurnRate * DeltaSeconds;
	// Never pass the target or the cap; keep the rate consistent with what was actually turned.
	if (Turn * Wanted <= 0.0 && FMath::Abs(Wanted) > UE_KINDA_SMALL_NUMBER) Turn = 0.0;
	else if (FMath::Abs(Turn) > FMath::Abs(Wanted)) Turn = Wanted;
	MeleeAimTurnRate = Turn / DeltaSeconds;
	if (FMath::IsNearlyZero(Turn)) return;
	// Turn about the planted pivot so that support stays put; the rig steps the other feet when they drift from the stance.
	const FQuat Rotation(FVector::UpVector, FMath::DegreesToRadians(Turn));
	const FVector Start = GetActorLocation();
	FVector Location = Pivot + Rotation.RotateVector(Start - Pivot);
	Location.Z = Start.Z;
	// The character move resolves the resting floor contact that would otherwise block a plain actor sweep.
	FHitResult Hit;
	GetCharacterMovement()->SafeMoveUpdatedComponent(Location - Start, FRotator(0.0, Yaw + Turn, 0.0), true, Hit);
	// A bulldozer's slam travel and dash follow the turned heading; it is re-latched when the next bulldozer begins.
	BulldozerDirection = Rotation.RotateVector(BulldozerDirection).GetSafeNormal2D();
}

void ATerMuleCarrier::BeginStomp(AActor* Target)
{
	LastMeleeAttack = ETerMuleSlamPhase::StompRaise;
	bStompFollowUpPending = false;
	SlamTarget = Target;
	SlamPhase = ETerMuleSlamPhase::StompRaise;
	SlamElapsed = 0.0f;
	RigLeapTuck = 0.0;
	RigFrontLift = 0.0;
	// 양수이면 리그가 제자리 찍기의 디딘 위치를 잡는다. 처음에는 앞발 간격을 그대로 둔다.
	RigStompClosure = UE_KINDA_SMALL_NUMBER;
	MulticastAttackSound(WindupSound, GetActorLocation());
	StartAttackWarning();
	bSlamPendingDown = false;
	SlamSettleEndTime = 0.0;
	NextStompTime = GetWorld()->GetTimeSeconds() + FMath::Max(StompCooldown, 0.0f);
	StopNavigationFollow();
}

void ATerMuleCarrier::BeginBulldozer(AActor* Target)
{
	LastMeleeAttack = ETerMuleSlamPhase::BulldozerWindup;
	SlamTarget = Target;
	SlamPhase = ETerMuleSlamPhase::BulldozerWindup;
	SlamElapsed = 0.0f;
	RigBulldozerPose = FVector(0, 0, Ter::MuleRig::BulldozerWindupPose);
	bBulldozerDashHit = false;
	bStompFollowUpPending = false;
	BulldozerDirection = GetActorForwardVector().GetSafeNormal2D();
	MeleeAimStartYaw = GetActorRotation().Yaw;
	MeleeAimTurnRate = 0.0;
	// Pick the support plane once, at the future impact footprint. The solver, damage and
	// first soil burst use this same frame regardless of when the render mesh last evaluated.
	BulldozerSurface = FTransform::Identity;
	const FTransform RigWorld = ProceduralRig->GetComponentTransform();
	const FVector Advance = BulldozerDirection * Ter::MuleRig::BulldozerSlamTravel;
	const FVector Contact = Ter::MuleRig::GetBulldozerGroundContact(Ter::MuleRig::GetBulldozerBodyPose(Ter::MuleRig::GetBulldozerImpactPose(0.0)));
	FVector Floor, Normal;
	if (FindLandingLocation(RigWorld.TransformPosition(Contact) + Advance, Floor, &Normal))
	{
		const FVector Ground = RigWorld.InverseTransformPosition(Floor - FVector(0, 0, 37) - Advance);
		const FQuat Tilt = FQuat::FindBetweenNormals(FVector::UpVector, RigWorld.InverseTransformVectorNoScale(Normal));
		BulldozerSurface = FTransform(Tilt, Ground - Tilt.RotateVector(Contact));
	}
	NextBulldozerTime = GetWorld()->GetTimeSeconds() + FMath::Max(BulldozerCooldown, 0.0f);
	StopNavigationFollow();
	MulticastAttackSound(WindupSound, GetActorLocation());
	StartAttackWarning();
}

FTransform ATerMuleCarrier::GetBulldozerSurfaceBody(const FVector& Pose) const
{
	FTransform Body = Ter::MuleRig::GetBulldozerBodyPose(Pose);
	double Weight = 1.0;
	if (Pose.Z >= -3.0 && Pose.Z <= -2.0)
		Weight = FMath::SmoothStep(Ter::MuleRig::GetBulldozerCrest(), 1.0, -Pose.Z - 2.0);
	else if (Pose.Z <= -6.0)
		Weight = 1.0 - FMath::SmoothStep(0.0, Ter::MuleRig::RightPlant, -6.0 - Pose.Z);
	if (Weight > 0.0)
	{
		FTransform Surface;
		Surface.Blend(FTransform::Identity, BulldozerSurface, Weight);
		const FVector Pivot(0, -78.300017, 326.685997);
		Body.SetLocation(Surface.TransformPosition(Pivot + Body.GetLocation()) - Pivot);
		Body.SetRotation((Surface.GetRotation() * Body.GetRotation()).GetNormalized());
	}
	return Body;
}

void ATerMuleCarrier::UpdateBulldozer(const float DeltaSeconds)
{
	SlamElapsed += DeltaSeconds;
	bool bWarningUpdated = false;
	if (SlamPhase == ETerMuleSlamPhase::BulldozerWindup)
	{
		RigBulldozerPose = FVector(0, 0, Ter::MuleRig::BulldozerWindupPose);
		UpdateAttackWarning(DeltaSeconds);
		bWarningUpdated = true;
		if (SlamElapsed < FMath::Max(BulldozerWindupTime, 0.05f)) return;
		SlamElapsed -= FMath::Max(BulldozerWindupTime, 0.05f);
		SlamPhase = ETerMuleSlamPhase::BulldozerPush;
		MulticastAttackSound(WindupSound, GetActorLocation());
	}
	if (SlamPhase == ETerMuleSlamPhase::BulldozerPush || SlamPhase == ETerMuleSlamPhase::BulldozerGather || SlamPhase == ETerMuleSlamPhase::BulldozerStrike)
	{
		const float PushTime = FMath::Max(BulldozerPushTime, 0.05f);
		const float GatherTime = FMath::Max(BulldozerGatherTime, 0.05f);
		const float GatherEnd = PushTime + GatherTime;
		const float FallTime = GatherTime + FMath::Max(BulldozerStrikeTime, 0.05f);
		const float ImpactTime = PushTime + FallTime;
		const float Previous = SlamElapsed - DeltaSeconds;
		const float LiftDrive = PushTime * 0.24f;
		if (Previous < LiftDrive && SlamElapsed >= LiftDrive)
			MulticastJointStroke(ETerMuleMotorPattern::Push, 0.69f, PushTime - LiftDrive, 0.0f);
		const float StrikeLead = FMath::Min(0.47f, FallTime);
		if (Previous < ImpactTime - StrikeLead && SlamElapsed >= ImpactTime - StrikeLead)
			MulticastJointStroke(ETerMuleMotorPattern::Push, 0.94f, StrikeLead, 1.64f);
		const auto Playback = [PushTime, FallTime](double Seconds)
		{
			return Ter::MuleRig::GetBulldozerPlaybackProgress(Seconds, PushTime, FallTime);
		};
		if (SlamElapsed - DeltaSeconds < PushTime && SlamElapsed >= PushTime)
			MulticastAttackSound(DriveSound, GetActorLocation());
		const double Progress = Playback(SlamElapsed);
		const double PreviousProgress = Playback(SlamElapsed - DeltaSeconds);
		// 앞발이 지면을 박차는 동안 살짝 틀기 시작해, 앞발이 뜬 뒤 착지 직전까지 대상 쪽으로 돈다.
		// 마지막 0.15초 동안 잦아들어 착지 순간 멈춘다. 축은 슬램 이동으로 뒤에 남은 뒷발이다.
		const double Release = FMath::Clamp(Playback(BulldozerFootReleaseDelay), Ter::MuleRig::BulldozerToeOff, 1.0);
		constexpr double PushTurnLead = 0.1;
		constexpr double AimSettleSeconds = 0.15;
		if (Progress >= Release - PushTurnLead && SlamElapsed < ImpactTime)
		{
			const bool bPushing = Progress < Release;
			const double Scale = bPushing ? FMath::SmoothStep(Release - PushTurnLead, Release, Progress)
				: 1.0 - FMath::SmoothStep(ImpactTime - AimSettleSeconds, static_cast<double>(ImpactTime), static_cast<double>(SlamElapsed));
			UpdateMeleeAim(DeltaSeconds, Scale, bPushing ? BulldozerPushTurn : BulldozerMaxTurn, BulldozerTurnSpeed,
				GetRestHindMidpoint() - GetActorForwardVector().GetSafeNormal2D() * Ter::MuleRig::GetBulldozerSlamTravel(PreviousProgress));
		}
		// Expand the perimeter from the chassis crest through descent.
		const double Expansion = FMath::SmoothStep(Ter::MuleRig::GetBulldozerCrest(), 1.0, Progress);
		if (Expansion > 0.0) DiveCollider->BeginDive(*this);
		// The planted push supplies horizontal momentum; the closed bar then travels with the capsule.
		const double Travel = Ter::MuleRig::GetBulldozerSlamTravel(Progress) - Ter::MuleRig::GetBulldozerSlamTravel(PreviousProgress);
		if (Travel > 0.0)
		{
			SetActorLocation(GetActorLocation() + BulldozerDirection * Travel, true);
		}
		// One clock preserves momentum through phase boundaries, including frame overshoot.
		RigBulldozerPose = Ter::MuleRig::GetBulldozerReboundPose(Progress, Playback(BulldozerFootReleaseDelay), PushTime);
		if (Expansion > 0.0) UpdateBulldozerBlock(Expansion);
		if (SlamElapsed >= ImpactTime)
		{
			RigBulldozerPose = Ter::MuleRig::GetBulldozerImpactPose(0.0);
			SlamPhase = ETerMuleSlamPhase::BulldozerHold;
			SlamElapsed = 0.0f;
			StopAttackWarning();
			BulldozerImpact();
		}
		else if (SlamElapsed >= GatherEnd)
		{
			SlamPhase = ETerMuleSlamPhase::BulldozerStrike;
			StopAttackWarning();
		}
		else
		{
			SlamPhase = SlamElapsed >= PushTime ? ETerMuleSlamPhase::BulldozerGather : ETerMuleSlamPhase::BulldozerPush;
			if (!bWarningUpdated) UpdateAttackWarning(DeltaSeconds);
		}
	}
	else if (SlamPhase == ETerMuleSlamPhase::BulldozerHold)
	{
		UpdateBulldozerBlock(1.0);
		const float HoldTime = FMath::Max(BulldozerHoldTime, 0.05f);
		const double Pullback = FMath::Max(HoldTime * 0.5, HoldTime - Ter::MuleRig::BulldozerPullbackSeconds);
		if (SlamElapsed - DeltaSeconds < Pullback && SlamElapsed >= Pullback)
			MulticastAttackSound(WindupSound, GetActorLocation());
		RigBulldozerPose = Ter::MuleRig::GetBulldozerImpactPose(SlamElapsed, HoldTime);
		if (SlamElapsed >= HoldTime)
		{
			SlamPhase = ETerMuleSlamPhase::BulldozerDash;
			SlamElapsed = 0.0f;
			RigBulldozerPose.Z = 0.0;
			FVector Plates[2];
			GetBulldozerFootprint(Plates);
			static const FName ElbowBone(TEXT("Leg_FL_Lower00")), TipBone(TEXT("Leg_FL_Lower01"));
			const FTransform& World = ProceduralRig->GetComponentTransform();
			const FSphere Elbow(World.TransformPosition(ProceduralRig->GetBoneTransform(ElbowBone).GetLocation()), 65);
			const FSphere Tip(World.TransformPosition(ProceduralRig->GetBoneTransform(TipBone).GetLocation()), 34);
			MulticastAttackSound(DriveSound, GetActorLocation());
			MulticastJointStroke(ETerMuleMotorPattern::Push, 0.85f, FMath::Min(BulldozerDashTime, 0.50f), 3.28f);
			MulticastAttackSound(PushDirtSound, (Plates[0] + Plates[1]) * 0.5);
			BeginGroundScrape((Plates[0] + Plates[1]) * 0.5, BulldozerDirection, Elbow, Tip);
			MulticastSetBulldozerRumble(FMath::Max(BulldozerDashTime, 0.05f));
		}
	}
	else if (SlamPhase == ETerMuleSlamPhase::BulldozerDash)
	{
		RigBulldozerPose.Z = FMath::Clamp(SlamElapsed / FMath::Max(BulldozerDashTime, 0.05f), 0.0f, 1.0f);
		UpdateBulldozerDash(DeltaSeconds);
	}
	else if (SlamPhase == ETerMuleSlamPhase::BulldozerRecover)
	{
		RigBulldozerPose = Ter::MuleRig::GetBulldozerRecoveryPose(SlamElapsed / FMath::Max(BulldozerRecoverTime, 0.05f));
		if (SlamElapsed >= FMath::Max(BulldozerRecoverTime, 0.05f))
		{
			RigBulldozerPose = FVector(0, 0, -1);
			FinishAttack();
		}
	}
}

void ATerMuleCarrier::UpdateBulldozerBlock(const double Expansion)
{
	const UCapsuleComponent* Body = GetCapsuleComponent();
	const double CoreRadius = Body->GetScaledCapsuleRadius();
	const double FloorZ = GetActorLocation().Z - Body->GetScaledCapsuleHalfHeight();
	// Only the metal blocks movement. The extra reach of the ground shock is damage-only.
	static const FName RearHips[] = { TEXT("Leg_BL_Upper"), TEXT("Leg_BR_Upper") };
	FSphere ArmorBounds[9];
	ArmorBounds[0] = FSphere(GetActorLocation(), CoreRadius);
	for (int32 Side = 0; Side < 2; ++Side)
	{
		ArmorBounds[1 + Side * 4] = FSphere(GetMesh()->GetSocketLocation(RearHips[Side]), 48.0);
		ArmorBounds[2 + Side * 4] = FSphere(GetMesh()->GetSocketLocation(TerMulePrivate::SteamBones[Side][2]), 42.0);
		ArmorBounds[3 + Side * 4] = FSphere(GetMesh()->GetSocketLocation(TerMulePrivate::SteamBones[Side][1]), 45.0);
		ArmorBounds[4 + Side * 4] = FSphere(GetMesh()->GetSocketLocation(TerMulePrivate::FrontToeBones[Side]), 24.0);
	}
	DiveCollider->FitPose(ArmorBounds, FloorZ, CoreRadius, Expansion);

	ACharacter* Character = Cast<ACharacter>(SlamTarget.Get());
	if (!IsValid(Character) || Character->GetAttachParentActor() || !Character->GetCapsuleComponent()->IsQueryCollisionEnabled()) return;
	const UCapsuleComponent* Capsule = Character->GetCapsuleComponent();
	const FVector Center = Capsule->GetComponentLocation();
	const bool bUnderArms = FVector::DotProduct(Center - GetActorLocation(), BulldozerDirection) >= 0.0;
	FVector Push;
	double Enter, Leave;
	if (DiveCollider->ClipContact(Center, Capsule->GetScaledCapsuleRadius(), Capsule->GetScaledCapsuleHalfHeight(),
		Enter, Leave, Push, bUnderArms ? BulldozerDirection : FVector::ZeroVector) && !Push.IsNearlyZero())
		TerMulePrivate::MovePastArmor(*Character, *this, Push);
}

void ATerMuleCarrier::GetBulldozerFootprint(FVector (&Feet)[2], double DashProgress) const
{
	// Left plate carries the ground shock. The raised right arm still sweeps a player-sized target.
	static const FTransform Impact = Ter::MuleRig::GetBulldozerBodyPose(Ter::MuleRig::GetBulldozerImpactPose(0.0));
	FTransform Body = Impact;
	if (SlamPhase == ETerMuleSlamPhase::BulldozerDash)
		Body = Ter::MuleRig::GetBulldozerBodyPose(FVector(1, 0, FMath::Clamp(DashProgress, 0.0, 1.0)));
	else if (SlamPhase == ETerMuleSlamPhase::BulldozerHold)
		Body = Ter::MuleRig::GetBulldozerBodyPose(RigBulldozerPose);
	Feet[0] = Ter::MuleRig::GetBulldozerGroundContact(Body);
	Feet[1] = Ter::MuleRig::GetBulldozerRaisedPlate(Body);
	Feet[1].Z = Feet[0].Z;
	for (FVector& Point : Feet)
	{
		if (IsBulldozerPhase()) Point = BulldozerSurface.TransformPosition(Point);
		Point = ProceduralRig->GetComponentTransform().TransformPosition(Point);
	}
}

bool ATerMuleCarrier::IsInBulldozerReach(const FVector& Location) const
{
	FVector Feet[2];
	GetBulldozerFootprint(Feet);
	const FVector Closest = FMath::ClosestPointOnSegment(FVector(Location.X, Location.Y, Feet[0].Z), Feet[0], Feet[1]);
	// The first impact carries beyond the crossed arms in the direction of the strike.
	const FVector2D Offset(Location - Closest);
	const FVector2D Forward(GetActorForwardVector().GetSafeNormal2D());
	const double Extension = FMath::Clamp(FVector2D::DotProduct(Offset, Forward), 0.0, TerMulePrivate::BulldozerSlamForwardReach);
	return (Offset - Forward * Extension).SizeSquared() <= FMath::Square(BulldozerRadius)
		&& FMath::Abs(Location.Z - Closest.Z) < 250.0;
}

void ATerMuleCarrier::FinishBulldozerSoil()
{
	if (AStaticMeshActor* Ridge = SoilRidge.Get()) Ridge->SetLifeSpan(4.0f);
	SoilRidge.Reset();
	for (TWeakObjectPtr<UNiagaraComponent>& SoilLoop : SoilLoops)
	{
		if (UNiagaraComponent* Loop = SoilLoop.Get()) Loop->Deactivate();
		SoilLoop.Reset();
	}
}

void ATerMuleCarrier::UpdateBulldozerRidge(const FHitResult& Floor, double Width, double Growth)
{
	const FVector N = Floor.ImpactNormal;
	const FQuat Rotation = FRotationMatrix::MakeFromZX(N, BulldozerDirection).ToQuat();
	const FBox Box = BulldozerSoilHeap->GetBoundingBox();
	const FVector Scale(0.23 * Growth, Width / FMath::Max(Box.GetSize().Y, 1.0), 0.145 * Growth);
	const FVector Base(Box.GetCenter().X, Box.GetCenter().Y, Box.Min.Z);
	const FVector Position = Floor.ImpactPoint - N * 3.0 - Rotation.RotateVector(Scale * Base);
	AStaticMeshActor* Heap = SoilRidge.Get();
	if (!Heap)
	{
		FActorSpawnParameters Params;
		Params.Owner = this;
		Params.ObjectFlags |= RF_Transient;
		Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		Heap = GetWorld()->SpawnActor<AStaticMeshActor>(Position, Rotation.Rotator(), Params);
		if (Heap)
		{
			UStaticMeshComponent* HeapMesh = Heap->GetStaticMeshComponent();
			HeapMesh->SetMobility(EComponentMobility::Movable);
			HeapMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			HeapMesh->SetCanEverAffectNavigation(false);
			HeapMesh->SetStaticMesh(BulldozerSoilHeap);
			SoilRidge = Heap;
		}
	}
	if (Heap) Heap->SetActorTransform(FTransform(Rotation, Position, Scale));
}

void ATerMuleCarrier::UpdateBulldozerSoil(const FVector (&PreviousPlates)[2], const FVector (&Plates)[2], double Before, double After, bool bLanding)
{
	if (GetNetMode() == NM_DedicatedServer) return;
	const FVector Forward = BulldozerDirection.GetSafeNormal2D();
	const FVector Up = FVector::UpVector;
	FCollisionResponseParams Surfaces(ECR_Ignore);
	Surfaces.CollisionResponse.SetResponse(ECC_WorldStatic, ECR_Block);
	Surfaces.CollisionResponse.SetResponse(ECC_WorldDynamic, ECR_Block);
	const FCollisionQueryParams Query(SCENE_QUERY_STAT(MuleSoilContact), false, this);
	const auto TraceFloor = [&](const FVector& Sample, FHitResult& Hit)
	{
		return GetWorld()->LineTraceSingleByChannel(Hit, Sample + Up * 160, Sample - Up * 650, ECC_Visibility, Query, Surfaces)
			&& !Hit.bStartPenetrating && Hit.ImpactNormal.Z >= 0.55;
	};
	const double Growth = FMath::Lerp(0.14, 1.0, FMath::SmoothStep(0.0, 0.83, After));
	const FVector Center = (Plates[0] + Plates[1]) * 0.5;
	const FVector Right = FVector::CrossProduct(Up, Forward);
	const double PlateWidth = FMath::Abs(FVector::DotProduct(Plates[0] - Plates[1], Right));
	const double RidgeWidth = (PlateWidth + 155.0) * FMath::Sqrt(Growth);
	if (!bLanding && BulldozerSoilHeap)
	{
		FHitResult RidgeFloor;
		if (TraceFloor(Center + Forward * 26.0, RidgeFloor))
			UpdateBulldozerRidge(RidgeFloor, RidgeWidth, Growth);
	}
	// The low wrist strikes first. Both edges of the crossed plow gather soil during the dash.
	const int32 SideCount = bLanding ? 1 : UE_ARRAY_COUNT(Plates);
	for (int32 Side = 0; Side < SideCount; ++Side)
	{
		const FVector& Edge = Plates[Side];
		const double Lateral = FVector::DotProduct(Edge - Center, Right);
		const FVector Out = Lateral >= 0.0 ? Right : -Right;
		if (!bLanding && GroundImpactFX)
		{
			// Each pair stays on the ground at its actual travel distance, even across a long frame.
			for (const double Beat : {0.14, 0.50, 0.85})
			{
				if (Beat <= Before || Beat > After) continue;
				const double Alpha = (Beat - Before) / (After - Before);
				const FVector Tip = FMath::Lerp(PreviousPlates[Side], Edge, Alpha);
				FHitResult BreakFloor;
				if (TraceFloor(Tip + Forward * 18.0 + Out * 32.0, BreakFloor))
				{
					SpawnGroundDebris(BreakFloor.ImpactPoint, BreakFloor.ImpactNormal, Forward + Out * 0.70, 0.8f);
				}
			}
		}
		FHitResult Floor;
		// As the single ridge grows, both streams follow its outer shoulders.
		const FVector Sample = bLanding ? Edge : Edge + Out * (0.43 * RidgeWidth - FMath::Abs(Lateral));
		if (!TraceFloor(Sample, Floor)) continue;
		const FVector N = Floor.ImpactNormal;
		const FVector F = FVector::VectorPlaneProject(Forward, N).GetSafeNormal();
		const FVector At = Floor.ImpactPoint;
		if (bLanding)
		{
			const FMatrix TravelFrame = FRotationMatrix::MakeFromZX(N, F);
			// GroundBreak expels its debris along local +Y.
			SpawnGroundDebris(At, N, F, 0.8f);
			// The sand plume launches along local +Z; lean its column into the push.
			const FRotator DustRotation = FRotationMatrix::MakeFromZY(N + F * 0.75, TravelFrame.GetUnitAxis(EAxis::Y)).Rotator();
			SpawnExecutionFX(SlamFootDustFX, At + N * 4.0, SlamFootDustScale * 1.6f, 1.0f, DustRotation);
			if (UNiagaraComponent* Dust = TrackMuleEffect(UNiagaraFunctionLibrary::SpawnSystemAtLocation(GetWorld(), BulldozerLandingDust, At + N * 3,
				DustRotation, FVector(1.25, 1.25, 0.7), true, false, ENCPoolMethod::AutoRelease)))
			{
				Dust->SetVariableFloat(TEXT("User.Size"), 2.1f);
				Dust->SetVariableLinearColor(TEXT("User.Color"), FLinearColor(0.35f, 0.22f, 0.12f, 0.63f));
				Dust->Activate();
			}
			continue;
		}
		const FRotator Spray = FRotationMatrix::MakeFromXZ(F + N * 0.50, N).Rotator();
		const FVector Lip = At + F * 26.0 + N * (5.0 + 22.0 * Growth);
		// These dirt systems were authored for bullet hits. Drive their internal particle velocity and size.
		auto SpawnSpray = [&](UNiagaraSystem* System, const FVector& Location, bool bBurst)
		{
			UNiagaraComponent* Effect = TrackMuleEffect(UNiagaraFunctionLibrary::SpawnSystemAtLocation(GetWorld(), System,
				Location, Spray, FVector::OneVector, true, false, bBurst ? ENCPoolMethod::AutoRelease : ENCPoolMethod::None));
			if (Effect)
			{
				Effect->SetVariableFloat(TEXT("User.General Scale"), bBurst ? 2.8f : 1.9f);
				Effect->SetVariableFloat(TEXT("User.Velocity Multiplier"), bBurst ? 1.5f : 2.4f);
				Effect->SetVariableInt(TEXT("User.Mud Spawn Multiplier"), bBurst ? 7 : 4);
				Effect->Activate();
			}
			return Effect;
		};
		if (BulldozerSoilLoop)
		{
			if (!SoilLoops[Side].IsValid())
				SoilLoops[Side] = SpawnSpray(BulldozerSoilLoop, Lip, false);
			else SoilLoops[Side]->SetWorldLocationAndRotation(Lip, Spray);
		}
		// Burst on the same side and travel fraction as the four authored catches.
		const double First = Side == 0 ? 0.16 : 0.42;
		const double Second = Side == 0 ? 0.67 : 0.87;
		if (BulldozerSoilBurst && ((Before < First && After >= First) || (Before < Second && After >= Second)))
		{
			const FVector AtBurst = Lip + F * 10.0;
			SpawnSpray(BulldozerSoilBurst, AtBurst, true);
			MulticastSoilBurst(AtBurst);
		}
	}
}

void ATerMuleCarrier::BulldozerImpact()
{
	FVector Feet[2];
	GetBulldozerFootprint(Feet);
	MulticastAttackSound(SlamSound, Feet[0]);
	PlayGroundImpactShake(Feet[0]);
	StampFrontCrater(Feet[0], 320.0);
	UpdateBulldozerSoil(Feet, Feet, 0, 0, true);
	AActor* Target = SlamTarget.Get();
	if (IsValid(Target))
	{
		const FVector Location = Target->GetActorLocation();
		if (IsInBulldozerReach(Location)) FTerCombatHitDispatcher::Dispatch(MakeBulldozerHit(Target, Feet[0], false));
	}
	TriggerImpactMines(MakeArrayView(Feet, 1), StompRadius);
}

FTerCombatHitDispatchParams ATerMuleCarrier::MakeBulldozerHit(AActor* Target, const FVector& Ground, const bool bDash) const
{
	FTerCombatHitDispatchParams Hit;
	Hit.SourceAbilitySystem = AbilitySystem;
	Hit.SourceObject = this;
	Hit.Target = Target;
	Hit.AttackDirection = BulldozerDirection;
	Hit.HitResult.HitObjectHandle = FActorInstanceHandle(Target);
	Hit.HitResult.Component = Cast<UPrimitiveComponent>(Target->GetRootComponent());
	Hit.HitResult.Location = Hit.HitResult.ImpactPoint = Ground;
	Hit.HitResult.ImpactNormal = -BulldozerDirection;
	Hit.HitResult.TraceStart = Ground;
	Hit.HitResult.TraceEnd = Target->GetActorLocation();
	Hit.bCanBeGuarded = true;
	Hit.HitId = bDash ? FName(TEXT("MuleBulldozerDash")) : FName(TEXT("MuleBulldozerSlam"));
	Hit.AttackType = ETerAttackType::Strong;
	Hit.FixedDamage = BulldozerDamage;
	Hit.PoiseDamage = BulldozerPoiseDamage;
	Hit.ReactionStage = TerCombatGameplayTags::Reaction_Falldown_GuardKnockback;
	Hit.bUseAttackDirectionForGuard = bDash;
	return Hit;
}

void ATerMuleCarrier::MulticastSetBulldozerRumble_Implementation(float Duration)
{
	if (GetNetMode() == NM_DedicatedServer || !HeavyPlantImpactShake) return;
	if (Duration <= 0.0f)
	{
		BulldozerRumbleSource->StopAllCameraShakes(true);
		return;
	}
	FCameraShakeSourceComponentStartParams Rumble;
	Rumble.ShakeClass = HeavyPlantImpactShake;
	Rumble.Scale = 0.18f;
	Rumble.DurationOverride = Duration;
	BulldozerRumbleSource->StartCameraShake(Rumble);
}

void ATerMuleCarrier::UpdateBulldozerDash(const float DeltaSeconds)
{
	FVector BeforeFeet[2];
	const float Duration = FMath::Max(BulldozerDashTime, 0.05f);
	GetBulldozerFootprint(BeforeFeet, (SlamElapsed - DeltaSeconds) / Duration);
	const double Before = Ter::MuleRig::GetBulldozerDashDistanceAlpha((SlamElapsed - DeltaSeconds) / Duration);
	const double After = Ter::MuleRig::GetBulldozerDashDistanceAlpha(SlamElapsed / Duration);
	FHitResult Block;
	SetActorLocation(GetActorLocation() + BulldozerDirection * (FMath::Max(BulldozerDashDistance, 0.0f) * (After - Before)), true, &Block);
	FVector AfterFeet[2];
	GetBulldozerFootprint(AfterFeet, SlamElapsed / Duration);
	ExtendGroundScrape((AfterFeet[0] + AfterFeet[1]) * 0.5,
		Block.bBlockingHit || SlamElapsed >= Duration);
	const double Traveled = Block.bBlockingHit ? FMath::Lerp(Before, After, Block.Time) : After;
	UpdateBulldozerSoil(BeforeFeet, AfterFeet, Before, Traveled, false);
	AActor* Target = SlamTarget.Get();
	// Let the crossed arms visibly advance before the push can hit (48.75 cm at default travel).
	constexpr double HitStart = 0.075;
	if (!bBulldozerDashHit && IsValid(Target) && BulldozerDashDistance > 0.0f && Traveled >= HitStart)
	{
		FVector Start = (BeforeFeet[0] + BeforeFeet[1]) * 0.5;
		const FVector End = (AfterFeet[0] + AfterFeet[1]) * 0.5;
		// A long tick can straddle activation. Sweep only the part of the bar's path that can deal damage.
		if (Before < HitStart)
			Start = FMath::Lerp(Start, End, (HitStart - Before) / (Traveled - Before));
		const FVector Location = Target->GetActorLocation();
		const FVector Closest = FMath::ClosestPointOnSegment(FVector(Location.X, Location.Y, Start.Z), Start, End);
		const double Radius = BulldozerRadius + FVector::Dist2D(AfterFeet[0], AfterFeet[1]) * 0.5;
		if (FVector::DistSquared2D(Location, Closest) <= FMath::Square(Radius) && FMath::Abs(Location.Z - Closest.Z) < 250.0)
		{
			// The entire sliding bar is one hit, even while both feet keep touching the target.
			bBulldozerDashHit = true;
			FTerCombatHitDispatcher::Dispatch(MakeBulldozerHit(Target, Closest, true));
			if (SlamPhase != ETerMuleSlamPhase::BulldozerDash) return;
		}
	}
	// Keep the same blocking surface as the planted arms start moving. Resolve the dash hit before separation.
	UpdateBulldozerBlock(1.0);
	if (Block.bBlockingHit || SlamElapsed >= Duration)
	{
		MulticastAttackSound(nullptr, GetActorLocation());
		MulticastSetBulldozerRumble(0.0f);
		DiveCollider->EndDive(*this);
		FinishBulldozerSoil();
		SlamPhase = ETerMuleSlamPhase::BulldozerRecover;
		SlamElapsed = 0.0f;
		RigBulldozerPose = Ter::MuleRig::GetBulldozerRecoveryPose(0.0);
		NextStompTime = GetWorld()->GetTimeSeconds() + FMath::Max(StompCooldown, 0.0f);
	}
}

void ATerMuleCarrier::EnsureAttackWarningComponents()
{
	if (AttackWarningComponents.Num() == AttackWarningPoints.Num()) return;
	for (UNiagaraComponent* Old : AttackWarningComponents) if (Old) Old->DestroyComponent();
	AttackWarningComponents.Reset();
	const USkeletalMesh* MeshAsset = GetMesh()->GetSkeletalMeshAsset();
	const int32 HeadIndex = MeshAsset ? MeshAsset->GetRefSkeleton().FindBoneIndex(TEXT("Head")) : INDEX_NONE;
	if (HeadIndex == INDEX_NONE) return;
	// 액터 기준(기준 포즈) 자리를 Head 본 기준으로 옮겨 붙인다: 머리 본 컴포넌트 공간 → 메시 상대 변환 순으로 액터 공간이 된다.
	const FTransform HeadInActor = FAnimationRuntime::GetComponentSpaceTransformRefPose(MeshAsset->GetRefSkeleton(), HeadIndex)
		* GetMesh()->GetRelativeTransform();
	for (const FVector& Point : AttackWarningPoints)
	{
		UNiagaraComponent* Warning = NewObject<UNiagaraComponent>(this);
		Warning->SetAutoActivate(false);
		Warning->SetupAttachment(GetMesh(), TEXT("Head"));
		Warning->SetRelativeLocation(HeadInActor.InverseTransformPosition(Point));
		Warning->SetAbsolute(false, false, true);
		Warning->RegisterComponent();
		AttackWarningComponents.Add(Warning);
	}
}

void ATerMuleCarrier::MulticastSoilBurst_Implementation(FVector_NetQuantize10 Location)
{
	if (GetNetMode() == NM_DedicatedServer || !SoilBurstSound) return;
	const float Now = GetWorld()->GetTimeSeconds();
	// Keep each foot spatialized without quadrupling the level of a single landing.
	const float Gain = Now - LastSoilSoundTime < 0.10f ? 0.42f : 1.0f;
	UGameplayStatics::PlaySoundAtLocation(this, SoilBurstSound, Location, Gain);
	LastSoilSoundTime = Now;
}

void ATerMuleCarrier::MulticastJointStroke_Implementation(const ETerMuleMotorPattern Pattern, const float Gain,
	const float Duration, const float SourceOffset)
{
	if (!JointMotionSound || GetNetMode() == NM_DedicatedServer) return;
	// Each stroke has a fixed timbre, source position and gain, independent of pose jitter.
	static const FName PatternParameter(TEXT("MotorPattern"));
	JointVoice->Stop();
	JointVoice->SetSound(JointMotionSound);
	JointVoice->SetIntParameter(PatternParameter, static_cast<int32>(Pattern));
	JointVoice->FadeIn(0.025f, Gain, SourceOffset);
	GetWorldTimerManager().SetTimer(JointStopTimer, this, &ThisClass::StopJointStroke,
		FMath::Max(Duration - 0.06f, 0.01f));
}

void ATerMuleCarrier::StopJointStroke()
{
	GetWorldTimerManager().ClearTimer(JointStopTimer);
	if (JointVoice->IsPlaying()) JointVoice->FadeOut(0.06f, 0.0f);
}

void ATerMuleCarrier::MulticastAttackSound_Implementation(USoundBase* Sound, FVector_NetQuantize10 Location)
{
	if (GetNetMode() == NM_DedicatedServer) return;
	if (!Sound || Sound == SlamSound || Sound == StompSound) StopJointStroke();
	const bool bDrag = Sound && (Sound == PushDirtSound || Sound == SlideDirtSound);
	if (!bDrag && AttackMotorVoice.IsValid())
	{
		AttackMotorVoice->FadeOut(0.045f, 0.0f);
		AttackMotorVoice.Reset();
	}
	if ((bDrag || !Sound) && AttackDragVoice.IsValid())
	{
		AttackDragVoice->FadeOut(0.07f, 0.0f);
		AttackDragVoice.Reset();
	}
	if (!Sound) return;
	if (bDrag || Sound == WindupSound || Sound == DriveSound)
	{
		UAudioComponent* Voice = UGameplayStatics::SpawnSoundAttached(Sound, GetRootComponent(), NAME_None, Location,
			FRotator::ZeroRotator, EAttachLocation::KeepWorldPosition, true);
		if (bDrag) AttackDragVoice = Voice;
		else AttackMotorVoice = Voice;
	}
	else
	{
		UGameplayStatics::PlaySoundAtLocation(this, Sound, Location);
	}
}

void ATerMuleCarrier::StartAttackWarning()
{
	StopAttackWarning();
	if (!AttackWarningFX || AttackWarningPoints.IsEmpty()) return;
	EnsureAttackWarningComponents();
	AttackWarningElapsed = 0.0f;
	AttackWarningLit = 0;
	UpdateAttackWarning(0.0f);
}

void ATerMuleCarrier::UpdateAttackWarning(const float DeltaSeconds)
{
	if (AttackWarningLit < 0) return;
	AttackWarningElapsed += DeltaSeconds;
	// The head lights lead the ground push. Clients follow the replicated jump playback time.
	const bool bWarnOnBrace = SlamPhase == ETerMuleSlamPhase::HeavyPlant || SlamPhase == ETerMuleSlamPhase::Crouch || bShowingJumpPose;
	const float Delay = bWarnOnBrace ? 0.0f : FMath::Max(AttackWarningDelay, 0.0f);
	const float CascadeTime = AttackWarningElapsed - Delay;
	// NS_DroneStrafeWarning은 재생 속도 1에서 약 0.95초 뒤 다시 나오므로 그 직전에 끈다(지뢰 거미와 같은 방식).
	const float FlashTime = 0.95f / FMath::Max(AttackWarningPlayRate, KINDA_SMALL_NUMBER);
	for (int32 Index = 0; Index < AttackWarningLit; ++Index)
	{
		UNiagaraComponent* Warning = AttackWarningComponents.IsValidIndex(Index) ? AttackWarningComponents[Index].Get() : nullptr;
		if (Warning && Warning->IsActive() && CascadeTime + KINDA_SMALL_NUMBER >= Index * AttackWarningInterval + FlashTime)
			Warning->DeactivateImmediate();
	}
	while (AttackWarningLit < AttackWarningComponents.Num()
		&& CascadeTime + KINDA_SMALL_NUMBER >= AttackWarningLit * AttackWarningInterval)
	{
		if (UNiagaraComponent* Warning = AttackWarningComponents[AttackWarningLit])
		{
			Warning->SetAsset(AttackWarningFX);
			Warning->SetWorldScale3D(FVector(FMath::Max(AttackWarningScale, 0.0f)));
			Warning->SetCustomTimeDilation(AttackWarningPlayRate);
			Warning->Activate(true);
		}
		++AttackWarningLit;
	}
}

void ATerMuleCarrier::StopAttackWarning()
{
	AttackWarningLit = -1;
	for (UNiagaraComponent* Warning : AttackWarningComponents)
		if (Warning) Warning->DeactivateImmediate();
}

void ATerMuleCarrier::GetStompFootprint(FVector (&Feet)[2], const bool bHeavyPlant) const
{
	const FTransform& RigTransform = ProceduralRig->GetComponentTransform();
	for (int32 Index = 0; Index < 2; ++Index)
		Feet[Index] = RigTransform.TransformPosition(bHeavyPlant ? Ter::MuleRig::HeavyPlant::ImpactTip(Index) : Ter::MuleRig::GetStompToeTip(Index));
}

bool ATerMuleCarrier::IsInStompFootReach(const FVector& Location, const FVector& Foot, const double Radius) const
{
	// The contact extends back from the toe, so a target hugging the chest can be hit too.
	const FVector Forward = GetActorForwardVector().GetSafeNormal2D();
	const FVector ToTarget(Location.X - Foot.X, Location.Y - Foot.Y, 0.0);
	const double Back = FMath::Clamp(-FVector::DotProduct(ToTarget, Forward), 0.0, static_cast<double>(StompBodyReach));
	return (ToTarget + Forward * Back).SizeSquared() <= FMath::Square(Radius) && FMath::Abs(Location.Z - Foot.Z) < 250.0;
}

bool ATerMuleCarrier::IsInStompFootprint(const FVector& Location, const FVector (&Feet)[2]) const
{
	return IsInStompFootReach(Location, Feet[0], StompRadius) || IsInStompFootReach(Location, Feet[1], StompRadius);
}

bool ATerMuleCarrier::IsInStompReach(const FVector& Location, const bool bHeavyPlant) const
{
	FVector Feet[2];
	GetStompFootprint(Feet, bHeavyPlant);
	return IsInStompFootprint(Location, Feet);
}

FTerCombatHitDispatchParams ATerMuleCarrier::MakeStompHit(AActor* Target, const FVector& Ground) const
{
	// Use the same knockback as the jump landing.
	const FVector Forward = GetActorForwardVector().GetSafeNormal2D();
	FVector Closest = Target->GetActorLocation();
	UPrimitiveComponent* Component = Cast<UPrimitiveComponent>(Target->GetRootComponent());
	if (Component) Component->GetClosestPointOnCollision(Ground, Closest);
	FHitResult Hit;
	Hit.HitObjectHandle = FActorInstanceHandle(Target);
	Hit.Component = Component;
	Hit.Location = Hit.ImpactPoint = Closest;
	Hit.ImpactNormal = -Forward;
	Hit.TraceStart = Ground;
	Hit.TraceEnd = Closest;
	FTerCombatHitDispatchParams Params;
	Params.SourceAbilitySystem = AbilitySystem;
	Params.Target = Target;
	Params.SourceObject = const_cast<ATerMuleCarrier*>(this);
	Params.HitResult = Hit;
	Params.HitId = StompHitId;
	Params.AttackDirection = Forward;
	Params.bCanBeGuarded = true;
	Params.FixedDamage = StompDamage;
	Params.PoiseDamage = FMath::Max(StompPoiseDamage, SlamPoiseDamage);
	Params.ReactionStage = TerCombatGameplayTags::Reaction_Falldown_GuardKnockback;
	return Params;
}

void ATerMuleCarrier::PlayGroundImpactShake(const FVector& Ground) const
{
	if (HeavyPlantImpactShake)
		UGameplayStatics::PlayWorldCameraShake(this, HeavyPlantImpactShake, Ground, 480.0f, 1800.0f, 1.5f);
}

void ATerMuleCarrier::StompImpact()
{
	FVector Feet[2];
	GetStompFootprint(Feet, SlamPhase == ETerMuleSlamPhase::HeavyPlant);
	MulticastAttackSound(SlamSound, (Feet[0] + Feet[1]) * 0.5);
	// 두 앞발이 찍은 자리마다 지면이 부서지고 흙이 터진다.
	const double GroundZ = GetActorLocation().Z - GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
	for (FVector& Foot : Feet)
	{
		FVector Floor;
		Foot.Z = FindLandingLocation(Foot, Floor) ? Floor.Z - 37.0 : GroundZ;
		SpawnGroundDebris(Foot + FVector(0, 0, 37), FVector::UpVector, GetActorForwardVector(), 0.8f);
		SpawnExecutionFX(SlamFootDustFX, Foot, SlamFootDustScale);
	}
	if (SlamPhase == ETerMuleSlamPhase::HeavyPlant)
	{
		StampFrontCrater((Feet[0] + Feet[1]) * 0.5, TerMulePrivate::HeavyCraterExtent);
		PlayGroundImpactShake((Feet[0] + Feet[1]) * 0.5);
	}
	AActor* Target = SlamTarget.Get();
	const bool bHitTarget = IsValid(Target) && IsInStompFootprint(Target->GetActorLocation(), Feet);
	bool bGuarded = false;
	if (bHitTarget)
	{
		const FVector TargetLocation = Target->GetActorLocation();
		const FVector& Impact = FVector::DistSquared2D(TargetLocation, Feet[0]) <= FVector::DistSquared2D(TargetLocation, Feet[1]) ? Feet[0] : Feet[1];
		UTerDamageReceiverComponent* Receiver = Target->FindComponentByClass<UTerDamageReceiverComponent>();
		FDelegateHandle ResolvedHandle;
		if (Receiver)
		{
			ResolvedHandle = Receiver->OnCombatResolved.AddLambda([this, &bGuarded](
				const FTerGameplayEffectContext& Context, const FTerCombatHitData& Hit, const FTerDamageResolution& Resolution)
			{
				if (Context.GetSourceObject() == this && Hit.GetHitId() == StompHitId && !Resolution.bKilled)
					bGuarded = Resolution.DefenseResult == ETerDamageDefenseResult::Guarded || Resolution.DefenseResult == ETerDamageDefenseResult::PerfectGuard;
			});
		}
		FTerCombatHitDispatcher::Dispatch(MakeStompHit(Target, Impact));
		if (Receiver) Receiver->OnCombatResolved.Remove(ResolvedHandle);
	}
	TriggerImpactMines(Feet, StompRadius);
	// Resolve the mine counter first: a broken front pair must interrupt the combo.
	bStompFollowUpPending = bGuarded && !bDestroyed && !bDowned && !bExecutionActive
		&& (BrokenLegMask & 3) == 0 && SlamPhase == ETerMuleSlamPhase::StompRecover;
}

void ATerMuleCarrier::StompForCheat(AActor* Target)
{
	if (bDestroyed || bDowned || IsDeployingArmorSpiders() || !HasAuthority() || SlamPhase != ETerMuleSlamPhase::None
		|| DeploymentPhase != ETerMuleDeploymentPhase::Idle || !IsValid(Target)) return;
	BeginStomp(Target);
}

void ATerMuleCarrier::BulldozerForCheat(AActor* Target)
{
	if (bDestroyed || bDowned || IsDeployingArmorSpiders() || !HasAuthority() || SlamPhase != ETerMuleSlamPhase::None
		|| bExecutionActive || (BrokenLegMask & 3) != 0 || LegBreakReactionElapsed < 1.2f || IsFlinching()) return;
	BeginBulldozer(Target);
}

void ATerMuleCarrier::SetMeleeLoopForCheat(AActor* Target, const bool bEnable, const ETerMuleSlamPhase Pattern)
{
	if (!HasAuthority() || bDestroyed || bExecutionActive) return;
	bMeleeLoopForCheat = bEnable;
	PreviewMeleeAttack = Pattern;
	HomingLoopStep = INDEX_NONE;
	BulldozerLoopTarget = bEnable ? Target : nullptr;
	if (!bEnable) return;
	CancelSlam();
	StopNavigationFollow();
	StopArmorSpiderDeployment();
	DeploymentPhase = ETerMuleDeploymentPhase::Idle;
	bQueueSpiders = false;
	PendingMineLandings.Reset();
	BulldozerLoopStart = GetActorTransform();
	AttackIdleUntil = 0.0;
}

double ATerMuleCarrier::GetSlamAirPoseProgress(double Alpha) const
{
	const double Hang = FMath::Clamp(SlamHangStrength, 0.0f, 0.95f);
	// The hull tips over slowly around its height apex.
	const bool bRising = Alpha < SlamAirApexAlpha;
	const double Span = bRising ? SlamAirApexAlpha : 1.0 - SlamAirApexAlpha;
	const double Phase = (bRising ? Alpha : 1.0 - Alpha) / Span;
	const double Offset = Span * Hang * FMath::Sin(UE_DOUBLE_PI * Phase) / UE_DOUBLE_PI;
	return bRising ? Alpha + Offset : Alpha - Offset;
}

void ATerMuleCarrier::SlamForCheat(AActor* Target)
{
	if (bDestroyed || bDowned || IsDeployingArmorSpiders() || !HasAuthority() || SlamPhase != ETerMuleSlamPhase::None
		|| DeploymentPhase != ETerMuleDeploymentPhase::Idle || !IsValid(Target)) return;
	// A forced jump can start outside aggro range, before the standing rig has ever woken.
	WakeElapsed = FMath::Max(WakeElapsed, FMath::Max(RiseDuration, 1.0f));
	WakeProgress = 1.0f;
	BeginSlam(Target);
}

bool ATerMuleCarrier::FindLandingLocation(const FVector& Desired, FVector& OutLocation, FVector* OutFloorNormal) const
{
	FCollisionQueryParams Params(SCENE_QUERY_STAT(MuleScatterFloor), false, this);
	TArray<FHitResult> Hits;
	FCollisionObjectQueryParams FloorObjects;
	FloorObjects.AddObjectTypesToQuery(ECC_WorldStatic);
	FloorObjects.AddObjectTypesToQuery(ECC_WorldDynamic);
	GetWorld()->LineTraceMultiByObjectType(Hits, Desired + FVector(0, 0, 600),
		Desired - FVector(0, 0, 2000), FloorObjects, Params);
	for (const FHitResult& Hit : Hits)
	{
		// 감지용 Overlap 구와 피격 판정은 실제로 밟을 수 있는 바닥이 아니다.
		if (Hit.bStartPenetrating || Hit.ImpactNormal.Z < 0.65 || !Hit.Component.IsValid()
			|| Hit.Component->GetCollisionResponseToChannel(ECC_Pawn) != ECR_Block
			|| (Hit.GetActor() && Hit.GetActor()->IsA<APawn>())) continue;
		OutLocation = Hit.ImpactPoint + FVector(0, 0, 37);
		if (OutFloorNormal) *OutFloorNormal = Hit.ImpactNormal;
		return true;
	}
	return false;
}

ATerSilkTrap* ATerMuleCarrier::SpawnTrap(const TSubclassOf<ATerSilkTrap> Class, const FVector& LandingLocation, const bool bFoldAndSpin, const int32 EscapePortSide)
{
	if (!Class) return nullptr;
	const FVector Offset = EscapePortSide ? FVector(-18.0, EscapePortSide * 115.0, 6.0) : LaunchOffset;
	const FVector Origin = GetMesh()->GetSocketLocation(LaunchBone) + GetActorTransform().TransformVectorNoScale(Offset);
	const FTransform Transform(GetActorRotation(), Origin);
	ATerSilkTrap* Trap = GetWorld()->SpawnActorDeferred<ATerSilkTrap>(Class, Transform, this, this,
		ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
	if (!Trap) return nullptr;
	UGameplayStatics::FinishSpawningActor(Trap, Transform);
	// CharacterMovement 초기화의 바닥 스냅이 사출점을 옮길 수 있어 머리 위치를 다시 확정한다.
	Trap->SetActorLocation(Origin, false, nullptr, ETeleportType::TeleportPhysics);
	// AI possession makes the controller the Pawn owner; ignore the actual carrier explicitly.
	Trap->GetCapsuleComponent()->IgnoreActorWhenMoving(this, true);
	// 가까운 지뢰도 수직으로 솟지 않게 초기 궤적을 위쪽 기준 최소 25도 전방으로 기울인다.
	const float ArcHeight = bFoldAndSpin ? FMath::Min(LaunchArcHeight * FMath::FRandRange(0.8f, 1.2f), static_cast<float>(
		(FVector::Dist2D(Origin, LandingLocation) / FMath::Tan(FMath::DegreesToRadians(25.0))
			- (LandingLocation.Z - Origin.Z)) * 0.25)) : LaunchArcHeight;
	const float Duration = bFoldAndSpin ? LaunchDuration * FMath::FRandRange(0.8f, 1.2f) : LaunchDuration;
	// The side vent throws outwards with a small hop, then gravity carries the spider down beside the hull.
	const float SideArc = FMath::Max(0.0f, static_cast<float>((Origin.Z - LandingLocation.Z) * 0.25 + 14.0));
	Trap->LaunchFromCarrier(LandingLocation, EscapePortSide ? TerMulePrivate::EscapeSpiderFlightTime : Duration, EscapePortSide ? SideArc : ArcHeight, bFoldAndSpin);
	LiveTraps.Add(Trap);
	return Trap;
}

void ATerMuleCarrier::DeployTraps()
{
	DeployMines();
	if (DeploymentPhase == ETerMuleDeploymentPhase::MineWindup) bQueueSpiders = SpiderCount > 0 && SpiderClass;
}

void ATerMuleCarrier::DeployMines()
{
	if (bDestroyed || bDowned || IsDeployingArmorSpiders() || !HasAuthority() || DeploymentPhase != ETerMuleDeploymentPhase::Idle
		|| (HasLiveTraps() && !bMineRefillPending) || !UGameplayStatics::GetPlayerPawn(this, 0)) return;
	BeginEngagement();
	DeploymentPhase = ETerMuleDeploymentPhase::MineWindup;
	MulticastAttackSound(WindupSound, GetActorLocation());
	PhaseElapsed = 0;
	bQueueSpiders = false;
	StopNavigationFollow();
	ConsumeMovementInputVector();
}

void ATerMuleCarrier::DeploySpiders()
{
	if (bDestroyed || bDowned || IsDeployingArmorSpiders() || !HasAuthority() || DeploymentPhase != ETerMuleDeploymentPhase::Idle
		|| !UGameplayStatics::GetPlayerPawn(this, 0)) return;
	if (LiveTraps.ContainsByPredicate([](const TWeakObjectPtr<ATerSilkTrap>& Trap)
	{
		return Trap.IsValid() && Trap->IsA<ATerSilkTrapSpider>() && Trap->GetTrapState() != ETerSilkTrapState::Dead;
	})) return;
	DeploymentPhase = ETerMuleDeploymentPhase::SpiderWindup;
	MulticastAttackSound(WindupSound, GetActorLocation());
	PhaseElapsed = 0;
	bQueueSpiders = false;
	StopNavigationFollow();
}

FVector ATerMuleCarrier::GetMineLandingCandidate() const
{
	const double OuterRadius = FMath::Max(MineScatterOuterRadius, 1.0f);
	const double InnerRadius = FMath::Clamp(static_cast<double>(MineScatterInnerRadius), 0.0, OuterRadius);
	FVector Best = GetActorLocation();
	double BestSeparation = -1.0;
	// 리필 때는 이미 깔린 지뢰에서 가장 먼, 비어 있는 자리를 우선한다.
	TArray<FVector, TInlineAllocator<32>> Laid;
	for (const TWeakObjectPtr<ATerSilkTrap>& Trap : LiveTraps)
		if (Trap.IsValid() && !Trap->IsA<ATerSilkTrapSpider>() && Trap->GetTrapState() != ETerSilkTrapState::Dead)
			Laid.Add(Trap->IsDeployingFromCarrier() ? Trap->GetDeploymentEnd() : Trap->GetActorLocation());
	// 반경을 거리 기준으로 균등 추출한다: 바깥 띠에만 몰리지 않고 몸 가까운 쪽에도 고르게 떨어진다.
	for (int32 Attempt = 0; Attempt < 32; ++Attempt)
	{
		const double Angle = FMath::FRandRange(0.0f, 2.0f * UE_PI);
		const double Radius = FMath::Lerp(InnerRadius, OuterRadius, static_cast<double>(FMath::FRand()));
		const FVector Candidate = GetActorLocation() + FVector(FMath::Cos(Angle), FMath::Sin(Angle), 0) * Radius;
		double Separation = UE_BIG_NUMBER;
		for (const FVector& Existing : PendingMineLandings)
			Separation = FMath::Min(Separation, FVector::DistSquared2D(Candidate, Existing));
		for (const FVector& Existing : Laid)
			Separation = FMath::Min(Separation, FVector::DistSquared2D(Candidate, Existing));
		if (Laid.IsEmpty() && Separation >= FMath::Square(200.0)) return Candidate;
		if (Separation > BestSeparation)
		{
			Best = Candidate;
			BestSeparation = Separation;
		}
	}
	return Best;
}

void ATerMuleCarrier::LaunchMines()
{
	APawn* Player = UGameplayStatics::GetPlayerPawn(this, 0);
	if (!IsValid(Player)) return;
	// 리필은 남은 지뢰와 합쳐 MineCount가 되도록 채우되, 오류 베티 몫만큼은 반드시 쏜다.
	const bool bRefill = bMineRefillPending;
	bMineRefillPending = false;
	int32 LiveMines = 0;
	for (const TWeakObjectPtr<ATerSilkTrap>& Trap : LiveTraps)
		LiveMines += Trap.IsValid() && !Trap->IsA<ATerSilkTrapSpider>() && Trap->GetTrapState() != ETerSilkTrapState::Dead;
	const int32 Count = FMath::Clamp(bRefill ? FMath::Max(MineCount - LiveMines, ErrorBettyCount) : MineCount, 0, 128);
	PendingMineLandings.Reset(Count);
	NextMineIndex = 0;
	// 맵 가장자리의 허공 후보는 다시 뽑되, 검사는 한 사출당 Count*8회로 제한한다.
	for (int32 Attempt = 0; Attempt < Count * 8 && PendingMineLandings.Num() < Count; ++Attempt)
	{
		FVector Landing;
		if (FindLandingLocation(GetMineLandingCandidate(), Landing))
			PendingMineLandings.Add(Landing);
	}
	PendingErrorBetties.Reset();
	PendingTumbleBetty = INDEX_NONE;
	// 첫 살포와, 장갑이 남은 동안의 이후 살포마다 오류 베티를 섞는다. 회전하며 날아가는 오류 베티는 첫 살포에만 있다.
	if (!bErrorBettiesScattered || HasArmorLeft())
	{
		const bool bFirstScatter = !bErrorBettiesScattered;
		bErrorBettiesScattered = true;
		SelectErrorBetties(bFirstScatter);
	}
	ReleasePendingMines(0.0f);
}

bool ATerMuleCarrier::HasArmorLeft() const
{
	FBossArmorEntryState State;
	return Armor->GetArmorEntryState(TerMulePrivate::BodyArmorId, State) && State.bValid && State.CurrentArmor > 0;
}

bool ATerMuleCarrier::ShouldRefillMines() const
{
	if (!bErrorBettiesScattered || ErrorBettyCount <= 0 || !BouncingBettyClass || !HasArmorLeft()) return false;
	return !LiveTraps.ContainsByPredicate([](const TWeakObjectPtr<ATerSilkTrap>& Trap)
	{
		const ATerSilkTrapBouncingBetty* Betty = Cast<ATerSilkTrapBouncingBetty>(Trap.Get());
		return Betty && Betty->IsErrorBetty() && Betty->GetTrapState() != ETerSilkTrapState::Dead;
	});
}

void ATerMuleCarrier::SelectErrorBetties(const bool bAllowTumble)
{
	const int32 Count = FMath::Min(ErrorBettyCount, PendingMineLandings.Num());
	PendingErrorBetties.Reset();
	PendingTumbleBetty = INDEX_NONE;
	if (Count <= 0) return;
	for (const int32 Index : ErrorBettyIndices)
		if (PendingErrorBetties.Num() < Count && PendingMineLandings.IsValidIndex(Index)) PendingErrorBetties.AddUnique(Index);
	// 직접 정하지 않은 만큼은 MULE에서 본 방향이 이미 고른 것들과 가장 다른 착지점을 차례로 고른다.
	const FVector Center = GetActorLocation();
	const auto Bearing = [&Center](const FVector& At) { return FMath::Atan2(At.Y - Center.Y, At.X - Center.X); };
	const auto MinGap = [this, &Bearing](const FVector& At, const int32 Skip)
	{
		double Gap = UE_PI;
		for (const int32 Chosen : PendingErrorBetties)
			if (Chosen != Skip) Gap = FMath::Min(Gap, FMath::Abs(FMath::FindDeltaAngleRadians(Bearing(At), Bearing(PendingMineLandings[Chosen]))));
		return Gap;
	};
	if (PendingErrorBetties.IsEmpty()) PendingErrorBetties.Add(FMath::RandRange(0, PendingMineLandings.Num() - 1));
	while (PendingErrorBetties.Num() < Count)
	{
		int32 Best = INDEX_NONE;
		double BestGap = -1.0;
		for (int32 Index = 0; Index < PendingMineLandings.Num(); ++Index)
		{
			if (PendingErrorBetties.Contains(Index)) continue;
			const double Gap = MinGap(PendingMineLandings[Index], INDEX_NONE);
			if (Gap > BestGap) { BestGap = Gap; Best = Index; }
		}
		if (Best == INDEX_NONE) break;
		PendingErrorBetties.Add(Best);
	}
	if (!bAllowTumble || !PendingErrorBetties.IsValidIndex(TumblingErrorBetty)) return;
	PendingTumbleBetty = PendingErrorBetties[TumblingErrorBetty];
	// 사출구에 걸려 튕긴 궤적: 다른 오류 베티와 멀어지는 쪽으로 틀고 조금 덜 날아간다. 바닥이 없으면 원래 자리에 떨어진다.
	const FVector Original = PendingMineLandings[PendingTumbleBetty];
	const FVector Offset = (Original - Center) * FVector(1, 1, 0);
	FVector Deflected = Original;
	double DeflectedGap = -1.0;
	for (const double Sign : {1.0, -1.0})
	{
		const FVector Candidate = Center + Offset.RotateAngleAxis(Sign * TumbleDeflectYaw, FVector::UpVector) * TumbleDistanceScale;
		FVector Landing;
		if (!FindLandingLocation(Candidate, Landing)) continue;
		const double Gap = MinGap(Landing, PendingTumbleBetty);
		if (Gap > DeflectedGap) { DeflectedGap = Gap; Deflected = Landing; }
	}
	PendingMineLandings[PendingTumbleBetty] = Deflected;
}

void ATerMuleCarrier::ReleasePendingMines(const float Elapsed)
{
	// 0.4초의 짧은 연속 사출. 프레임이 길어져도 이미 도래한 슬롯은 빠짐없이 발사한다.
	const float Interval = 0.4f / FMath::Max(PendingMineLandings.Num() - 1, 1);
	while (!bDestroyed && !bDowned && NextMineIndex < PendingMineLandings.Num() && Elapsed >= NextMineIndex * Interval)
	{
		// 살포하는 지뢰는 바운싱 베티뿐이고, 폭발과 감지 범위를 키운다.
		if (ATerSilkTrap* Mine = SpawnTrap(BouncingBettyClass ? BouncingBettyClass : SpiderMineClass, PendingMineLandings[NextMineIndex], true))
		{
			Mine->ApplyCarrierScale(CarrierMineScale);
			if (ATerSilkTrapBouncingBetty* Betty = Cast<ATerSilkTrapBouncingBetty>(Mine);
				Betty && PendingErrorBetties.Contains(NextMineIndex))
			{
				Betty->SetErrorBetty(true);
				if (NextMineIndex == PendingTumbleBetty)
					Betty->SetTumbleFlight(TumbleSpeed, TumbleKick, TumbleKickTime, TumbleArcScale, TumbleDurationScale);
			}
			StopNavigationFollow();
			ConsumeMovementInputVector();
		}
		++NextMineIndex;
	}
}

void ATerMuleCarrier::LaunchSpiders()
{
	APawn* Player = UGameplayStatics::GetPlayerPawn(this, 0);
	if (!IsValid(Player)) return;
	SpiderGroup->SetTarget(Player);
	FVector Forward = (Player->GetActorLocation() - GetActorLocation()).GetSafeNormal2D();
	if (Forward.IsNearlyZero()) Forward = GetActorForwardVector();
	const int32 Robots = FMath::Clamp(SpiderCount, 0, 32);
	for (int32 Index = 0; Index < Robots; ++Index)
	{
		const float Angle = Robots > 1 ? FMath::Lerp(-30.0f, 30.0f, static_cast<float>(Index) / (Robots - 1)) : 0;
		FVector Landing;
		if (!FindLandingLocation(GetActorLocation() + Forward.RotateAngleAxis(Angle, FVector::UpVector) * SpiderLaunchDistance, Landing)) continue;
		if (ATerSilkTrapSpider* Spider = Cast<ATerSilkTrapSpider>(SpawnTrap(SpiderClass, Landing))) Spider->SetAttackGroup(SpiderGroup);
	}
}

#if !UE_BUILD_SHIPPING
namespace TerMuleCarrierCheat
{
	// 처형 연출을 바로 시험할 수 있게 깔린 지뢰를 치우고 MULE을 쓰러뜨린다.
	static FAutoConsoleCommandWithWorld MuleDownCommand(
		TEXT("Ter.Cheat.MuleDown"),
		TEXT("Detonate every placed SilkTrap mine (SpiderMine/BouncingBetty, no damage) and break both front-leg armors of every MULE."),
		FConsoleCommandWithWorldDelegate::CreateLambda([](UWorld* World)
		{
			if (!World || World->GetNetMode() == NM_Client) return;
			TArray<ATerSilkTrap*> Mines;
			for (TActorIterator<ATerSilkTrap> It(World); It; ++It)
				if (!It->IsA<ATerSilkTrapSpider>() && It->GetTrapState() != ETerSilkTrapState::Dead) Mines.Add(*It);
			for (ATerSilkTrap* Mine : Mines) Mine->DetonateForCheat();
			int32 Mules = 0;
			for (TActorIterator<ATerMuleCarrier> It(World); It; ++It)
			{
				if (It->IsDestroyed() || It->IsDowned()) continue;
				It->BreakFrontLegArmorForCheat();
				if (It->IsDowned()) ++Mules;
			}
			UE_LOG(LogTemp, Display, TEXT("Ter.Cheat.MuleDown: detonated %d mines, downed %d MULE."), Mines.Num(), Mules);
		}), ECVF_Cheat);

	// 일반 사망을 바로 시험한다: 전원 꺼짐 연출, 자기 지뢰 폭파, 시체, 거미까지 그대로 이어진다.
	static FAutoConsoleCommandWithWorld MuleKillCommand(
		TEXT("Ter.Cheat.MuleKill"),
		TEXT("Kill every living MULE through its normal death (power-down, own mines, corpse, corpse spiders). MULEs mid-execution are skipped."),
		FConsoleCommandWithWorldDelegate::CreateLambda([](UWorld* World)
		{
			if (!World || World->GetNetMode() == NM_Client) return;
			int32 Killed = 0;
			for (TActorIterator<ATerMuleCarrier> It(World); It; ++It)
			{
				if (It->IsDestroyed()) continue;
				It->KillForCheat();
				if (It->IsDestroyed()) ++Killed;
			}
			UE_LOG(LogTemp, Display, TEXT("Ter.Cheat.MuleKill: killed %d MULE."), Killed);
		}), ECVF_Cheat);
}
#endif
