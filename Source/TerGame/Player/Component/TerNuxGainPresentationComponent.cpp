#include "Player/Component/TerNuxGainPresentationComponent.h"

#include "Components/SkeletalMeshComponent.h"
#include "Currency/TerCurrencyMessages.h"
#include "Currency/TerCurrencyTags.h"
#include "Engine/World.h"
#include "GameFramework/Character.h"
#include "Items/TerItemMessages.h"
#include "Items/TerItemTags.h"
#include "NiagaraComponent.h"
#include "NiagaraFunctionLibrary.h"
#include "Player/Component/TerNuxGainPresentationSettings.h"
#include "Player/TerPlayerState.h"
#include "TerLogChannels.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(TerNuxGainPresentationComponent)

UTerNuxGainPresentationComponent::UTerNuxGainPresentationComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.bStartWithTickEnabled = false;
}

void UTerNuxGainPresentationComponent::BeginPlay()
{
	bEndingPlay = false;
	Super::BeginPlay();

	const ACharacter* Character = GetOwner<ACharacter>();
	if (!Character || !Character->HasAuthority() || !UGameplayMessageSubsystem::HasInstance(this))
	{
		return;
	}

	NuxGainedListener = UGameplayMessageSubsystem::Get(this).RegisterListener(
		TerCurrencyTags::Message_NuxGained, this, &ThisClass::HandleNuxGained);
}

void UTerNuxGainPresentationComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	bEndingPlay = true;
	NuxGainedListener.Unregister();
	SetComponentTickEnabled(false);

	for (const FFlight& Flight : Flights)
	{
		if (UNiagaraComponent* Effect = Flight.Effect.Get())
		{
			Effect->DestroyComponent();
		}
	}
	Flights.Reset();

	for (const TWeakObjectPtr<UNiagaraComponent>& Burst : BurstEffects)
	{
		if (UNiagaraComponent* Effect = Burst.Get())
		{
			Effect->DestroyComponent();
		}
	}
	BurstEffects.Reset();

	Super::EndPlay(EndPlayReason);
}

void UTerNuxGainPresentationComponent::HandleNuxGained(FGameplayTag Channel, const FTerNuxGainedMessage& Message)
{
	const ACharacter* Character = GetOwner<ACharacter>();
	ATerPlayerState* PlayerState = Character ? Character->GetPlayerState<ATerPlayerState>() : nullptr;
	if (bEndingPlay || !IsValid(PlayerState) || PlayerState != Message.PlayerState)
	{
		return;
	}

	static bool bLoggedMissingVisuals = false;
	if (!bLoggedMissingVisuals && (!Settings || !Settings->FlightSystem || !Settings->BurstSystem))
	{
		bLoggedMissingVisuals = true;
		UE_LOG(LogTer, Warning, TEXT("NUX gain presentation on '%s' is missing settings or a Niagara system."),
			*GetNameSafe(Character));
	}

	if (Message.Presentation == ETerNuxGainPresentation::BurstOnly || !Settings || !Settings->FlightSystem)
	{
		PresentArrival(*PlayerState, Message.Amount);
		return;
	}

	const FVector TargetLocation = GetTargetLocation(*Character);
	const double Distance = FVector::Dist(Message.SourceLocation, TargetLocation);
	const double FlightSpeed = FMath::Max(Settings->FlightSpeed, 1.0f);
	const double MinFlightTime = FMath::Max(Settings->MinFlightTime, 0.01f);
	const double MaxFlightTime = FMath::Max(static_cast<double>(Settings->MaxFlightTime), MinFlightTime);
	const float FlightTime = static_cast<float>(FMath::Clamp(Distance / FlightSpeed, MinFlightTime, MaxFlightTime));
	const double ArrivalTime = GetWorld()->GetTimeSeconds() + FlightTime;

	UNiagaraComponent* Effect = UNiagaraFunctionLibrary::SpawnSystemAtLocation(
		this, Settings->FlightSystem, Message.SourceLocation,
		FRotator::ZeroRotator, FVector::OneVector, /*bAutoDestroy=*/true, /*bAutoActivate=*/false);
	if (IsValid(Effect))
	{
		Effect->SetVariableVec3(Settings->TargetLocationParameter, TargetLocation);
		Effect->SetVariableFloat(Settings->FlightTimeParameter, FlightTime);
		Effect->SetVariableFloat(Settings->AmountParameter, static_cast<float>(Message.Amount));
		Effect->Activate();
	}

	FFlight& Flight = Flights.AddDefaulted_GetRef();
	Flight.PlayerState = PlayerState;
	Flight.Effect = Effect;
	Flight.ArrivalTime = ArrivalTime;
	Flight.Amount = Message.Amount;
	SetComponentTickEnabled(true);
}

void UTerNuxGainPresentationComponent::TickComponent(
	float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);

	const ACharacter* Character = GetOwner<ACharacter>();
	if (bEndingPlay || Flights.IsEmpty() || !Character)
	{
		SetComponentTickEnabled(false);
		return;
	}

	const TWeakObjectPtr<ATerPlayerState> PlayerState = Character->GetPlayerState<ATerPlayerState>();
	const bool bHasPlayerState = PlayerState.IsValid();
	const double Now = GetWorld()->GetTimeSeconds();
	const FVector TargetLocation = GetTargetLocation(*Character);
	const FName TargetLocationParameter = Settings->TargetLocationParameter;
	TArray<int32, TInlineAllocator<4>> ArrivedAmounts;

	Flights.RemoveAll([&](const FFlight& Flight)
	{
		UNiagaraComponent* Effect = Flight.Effect.Get();
		const bool bSamePlayer = bHasPlayerState && Flight.PlayerState == PlayerState;
		if (bSamePlayer && Now < Flight.ArrivalTime)
		{
			if (Effect)
			{
				Effect->SetVariableVec3(TargetLocationParameter, TargetLocation);
			}
			return false;
		}

		if (Effect)
		{
			Effect->DestroyComponent();
		}

		if (bSamePlayer)
		{
			ArrivedAmounts.Add(Flight.Amount);
		}
		return true;
	});

	if (Flights.IsEmpty())
	{
		SetComponentTickEnabled(false);
	}

	// Arrival listeners can start another flight or end play, so dispatch after updating the list.
	for (const int32 Amount : ArrivedAmounts)
	{
		ATerPlayerState* ArrivingPlayerState = PlayerState.Get();
		if (bEndingPlay || !ArrivingPlayerState || Character->GetPlayerState() != ArrivingPlayerState)
		{
			break;
		}

		PresentArrival(*ArrivingPlayerState, Amount);
	}
}

FVector UTerNuxGainPresentationComponent::GetTargetLocation(const ACharacter& Character) const
{
	const USkeletalMeshComponent* Mesh = Character.GetMesh();
	return Mesh ? Mesh->GetSocketLocation(Settings->TargetSocket) : Character.GetActorLocation();
}

void UTerNuxGainPresentationComponent::PresentArrival(ATerPlayerState& PlayerState, const int32 Amount)
{
	FTerItemAcquiredMessage Acquisition;
	Acquisition.PlayerState = &PlayerState;
	Acquisition.Nux = Amount;
	UGameplayMessageSubsystem::Get(this).BroadcastMessage(TerItemTags::Message_Acquired, Acquisition);

	if (bEndingPlay)
	{
		return;
	}

	const ACharacter* Character = GetOwner<ACharacter>();
	USkeletalMeshComponent* Mesh = Character->GetMesh();
	if (Mesh && Settings && Settings->BurstSystem)
	{
		BurstEffects.RemoveAll([](const TWeakObjectPtr<UNiagaraComponent>& Effect)
		{
			return !Effect.IsValid();
		});

		UNiagaraComponent* Burst = UNiagaraFunctionLibrary::SpawnSystemAttached(
			Settings->BurstSystem, Mesh, Settings->BurstSocket, FVector::ZeroVector, FRotator::ZeroRotator,
			EAttachLocation::SnapToTarget, /*bAutoDestroy=*/true);
		if (IsValid(Burst))
		{
			BurstEffects.Add(Burst);
		}
	}

	OnNuxArrived(Amount);
}
