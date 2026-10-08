#include "VFX/TerFluidSlamTestActor.h"

#include "Components/SceneComponent.h"
#include "Engine/TextureRenderTarget2D.h"
#include "GameFramework/PlayerController.h"
#include "InputCoreTypes.h"
#include "Kismet/GameplayStatics.h"
#include "Kismet/KismetRenderingLibrary.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "NiagaraComponent.h"
#include "NiagaraDataChannelPublic.h"
#include "NiagaraDataChannelAccessor.h"
#include "UObject/UnrealType.h"

namespace TerFluidSlam
{
	template<typename T> T Read(UObject* Object, FName Name, T Default)
	{
		if (const FProperty* Property = Object ? Object->GetClass()->FindPropertyByName(Name) : nullptr)
		{
			if constexpr (std::is_floating_point_v<T>)
			{
				if (const FNumericProperty* Numeric = CastField<FNumericProperty>(Property))
				{
					return static_cast<T>(Numeric->GetFloatingPointPropertyValue(Property->ContainerPtrToValuePtr<void>(Object)));
				}
				return Default;
			}
			else
			{
				return *Property->ContainerPtrToValuePtr<T>(Object);
			}
		}
		return Default;
	}

	void SetDensityFilter(UNiagaraComponent* Component, int32 Value)
	{
		if (FIntProperty* Property = FindFProperty<FIntProperty>(Component->GetClass(), TEXT("SelectivelyKillBrushDensityKeepVelocity")))
		{
			Property->SetPropertyValue_InContainer(Component, Value);
		}
		Component->SetVariableInt(TEXT("Painter.SelectivelyKillBrushDensityKeepVelocity"), Value);
	}
}

ATerFluidSlamTestActor::ATerFluidSlamTestActor()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.TickGroup = TG_PrePhysics;
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("TerSlamRoot"));
	PushComponent = CreateDefaultSubobject<UNiagaraComponent>(TEXT("TerSlamPush"));
	PushComponent->SetupAttachment(RootComponent);
	PushComponent->SetAutoActivate(false);
}

void ATerFluidSlamTestActor::BeginPlay()
{
	Super::BeginPlay();
	NextSlamTime = InitialDelay;
}

bool ATerFluidSlamTestActor::InitializeFluid()
{
	if (!NinjaLiveActor || !DensityInputMaterial || !InputChannel)
	{
		return false;
	}
	TArray<UNiagaraComponent*> Components;
	NinjaLiveActor->GetComponents(Components);
	for (UNiagaraComponent* Component : Components)
	{
		if (Component->GetClass()->FindPropertyByName(TEXT("VelocityDensityInputTexture")))
		{
			NinjaComponent = Component;
			break;
		}
	}
	if (!NinjaComponent)
	{
		return false;
	}
	OriginalInputTexture = TerFluidSlam::Read<UTexture*>(NinjaComponent, TEXT("VelocityDensityInputTexture"), nullptr);
	if (!OriginalInputTexture)
	{
		return false;
	}
	SimCenter = NinjaComponent->GetComponentLocation();
	SimSize = TerFluidSlam::Read<FVector>(NinjaComponent, TEXT("ExtentsXYZ"), FVector(32,32,4)) * 100.0;
	OriginalDensityFilter = TerFluidSlam::Read<int32>(NinjaComponent, TEXT("SelectivelyKillBrushDensityKeepVelocity"), 2);
	DensityRenderTarget = UKismetRenderingLibrary::CreateRenderTarget2D(this, 512, 512, RTF_RGBA16f);
	DensityMID = UMaterialInstanceDynamic::Create(DensityInputMaterial, this);
	DensityMID->SetTextureParameterValue(TEXT("DensitySource"), OriginalInputTexture);
	DensityMID->SetVectorParameterValue(TEXT("SimCenterSize"), FLinearColor(SimCenter.X, SimCenter.Y, SimSize.X, SimSize.Y));
	UpdateDensityInput(0.0f, 0.0f);
	ApplyInputBindings();
	PushComponent->SetAsset(PushSystem);
	PushComponent->SetVariableFloat(TEXT("User.LifeTime"), ExpansionTime);
	PushComponent->SetVariableFloat(TEXT("User.VeloMultiplier"), 3.0f);
	PushComponent->SetVariableFloat(TEXT("User.SpriteSize"), 25.0f);
	UE_LOG(LogTemp, Display, TEXT("TerFluidSlam initialized: %s, source=%s, extent=%s"), *NinjaComponent->GetPathName(), *OriginalInputTexture->GetName(), *SimSize.ToString());
	return true;
}

void ATerFluidSlamTestActor::ApplyInputBindings()
{
	// Ninja's Blueprint also uses this texture DI for RenderTarget inputs.
	if (FObjectPropertyBase* Property = FindFProperty<FObjectPropertyBase>(NinjaComponent->GetClass(), TEXT("VelocityDensityInputRenderTarget")))
	{
		Property->SetObjectPropertyValue_InContainer(NinjaComponent, DensityRenderTarget);
	}
	NinjaComponent->SetVariableTexture(TEXT("VelocityDensityInputTexture"), DensityRenderTarget);
	TerFluidSlam::SetDensityFilter(NinjaComponent, 0);
}

void ATerFluidSlamTestActor::TriggerSlam()
{
	if (!bInitialized)
	{
		return;
	}
	SlamCenter = GetActorLocation();
	SlamAge = 0.0f;
	NextSlamTime = Elapsed + FMath::Max(RepeatInterval, ExpansionTime + HoldTime + RecoveryTime + 1.0f);
	PushComponent->SetWorldLocation(SlamCenter);
	if (PushSystem)
	{
		PushComponent->ReinitializeSystem();
		PushComponent->Activate(true);
	}
	UE_LOG(LogTemp, Display, TEXT("TerFluidSlam trigger center=%s radius=%.1f"), *SlamCenter.ToString(), MaxRadius);
}

void ATerFluidSlamTestActor::UpdateDensityInput(float Radius, float Strength)
{
	DensityMID->SetVectorParameterValue(TEXT("SlamCenterRadius"), FLinearColor(SlamCenter.X, SlamCenter.Y, Radius, EdgeWidth));
	DensityMID->SetScalarParameterValue(TEXT("Suppression"), Strength);
	UKismetRenderingLibrary::DrawMaterialToRenderTarget(this, DensityRenderTarget, DensityMID);
}

void ATerFluidSlamTestActor::WriteEraser(float Radius, float Strength, float DeltaSeconds)
{
	if (Radius <= 1.0f || Strength <= 0.01f)
	{
		return;
	}
	FNiagaraDataChannelSearchParameters Search;
	Search.Location = SlamCenter;
	Search.bOverrideLocation = true;
	UNiagaraDataChannelWriter* Writer = UNiagaraDataChannelLibrary::WriteToNiagaraDataChannel(this, InputChannel, Search, 1, true, true, true, TEXT("TerSlamDensityEraser"));
	if (!Writer)
	{
		return;
	}
	// A broad negative brush clears existing density. Tiny motion keeps the brush above
	// Ninja's stationary-brush cutoff without adding an appreciable directional impulse.
	const FVector Previous = SlamCenter - FVector(DeltaSeconds * 2.0f, 0, 0);
	Writer->WritePosition(TEXT("Position"), 0, SlamCenter);
	Writer->WritePosition(TEXT("PositionPrevious"), 0, Previous);
	const float ParticleSize = Radius * 2.0f / FMath::Max(TerFluidSlam::Read<float>(NinjaComponent, TEXT("ParticleBrushSize"), 1.0f), 0.01f);
	const FNiagaraTypeDefinition ColorType = FNiagaraTypeDefinition::GetColorDef();
	for (const FNiagaraDataChannelVariable& Variable : InputChannel->Get()->GetVariables())
	{
		if (Variable.GetName() == TEXT("VelocityAndSize"))
		{
			if (Variable.GetType() == ColorType)
			{
				Writer->WriteLinearColor(TEXT("VelocityAndSize"), 0, FLinearColor(2.0f, 0, 0, ParticleSize * Strength));
			}
			else
			{
				Writer->WriteVector4(TEXT("VelocityAndSize"), 0, FVector4(2.0f, 0, 0, ParticleSize * Strength));
			}
			break;
		}
	}
}

void ATerFluidSlamTestActor::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	Elapsed += DeltaSeconds;
	// FluidNinja initializes its preset and texture bindings during BeginPlay.
	if (!bInitialized && Elapsed >= 1.0f)
	{
		bInitialized = InitializeFluid();
	}
	if (!bInitialized)
	{
		return;
	}
	if (APlayerController* PC = UGameplayStatics::GetPlayerController(this, 0))
	{
		if (PC->WasInputKeyJustPressed(EKeys::G))
		{
			TriggerSlam();
		}
	}
	if (bAutoRepeat && Elapsed >= NextSlamTime)
	{
		TriggerSlam();
	}
	if (SlamAge < 0.0f)
	{
		return;
	}
	SlamAge += DeltaSeconds;
	const float Expansion = FMath::Clamp(SlamAge / ExpansionTime, 0.0f, 1.0f);
	const float Radius = MaxRadius * (1.0f - FMath::Square(1.0f - Expansion));
	const float Recovery = FMath::Clamp((SlamAge - ExpansionTime - HoldTime) / RecoveryTime, 0.0f, 1.0f);
	Suppression = 1.0f - FMath::SmoothStep(0.0f, 1.0f, Recovery);
	UpdateDensityInput(Radius, Suppression);
	if (SlamAge <= ExpansionTime + HoldTime)
	{
		WriteEraser(Radius, 1.0f, DeltaSeconds);
	}
	if (Recovery >= 1.0f)
	{
		SlamAge = -1.0f;
	}
}

void ATerFluidSlamTestActor::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (NinjaComponent)
	{
		NinjaComponent->SetVariableTexture(TEXT("VelocityDensityInputTexture"), OriginalInputTexture);
		TerFluidSlam::SetDensityFilter(NinjaComponent, OriginalDensityFilter);
		if (FObjectPropertyBase* Property = FindFProperty<FObjectPropertyBase>(NinjaComponent->GetClass(), TEXT("VelocityDensityInputRenderTarget")))
		{
			Property->SetObjectPropertyValue_InContainer(NinjaComponent, nullptr);
		}
	}
	Super::EndPlay(EndPlayReason);
}
