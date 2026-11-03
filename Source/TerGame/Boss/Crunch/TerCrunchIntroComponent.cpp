#include "Boss/Crunch/TerCrunchIntroComponent.h"

#include "Animation/AnimInstance.h"
#include "Animation/AnimMontage.h"
#include "Boss/TerBossAIController.h"
#include "Boss/TerBossBaseCharacter.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/SkeletalMeshComponent.h"
#include "DefaultLevelSequenceInstanceData.h"
#include "Dialogue/TerDialoguePlaybackSubsystem.h"
#include "Dialogue/TerDialogueRunner.h"
#include "Dialogue/TerDialogueScriptDataAsset.h"
#include "Engine/AssetManager.h"
#include "Engine/PostProcessVolume.h"
#include "Engine/StreamableManager.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "LevelSequence.h"
#include "LevelSequenceActor.h"
#include "LevelSequencePlayer.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "NativeGameplayTags.h"
#include "UI/TargetInfo/TerTargetInfoMessages.h"
#include "UObject/UObjectIterator.h"

UE_DEFINE_GAMEPLAY_TAG_STATIC(TAG_PlayCrunchIntro, "Ter.Dialogue.Action.PlayBossIntro");
UE_DEFINE_GAMEPLAY_TAG_STATIC(TAG_RequestCrunchIntro, "Ter.Dialogue.Message.CrunchIntro.Request");

UTerCrunchIntroComponent::UTerCrunchIntroComponent()
{
	IntroDialogue = TSoftObjectPtr<UTerDialogueScriptDataAsset>(FSoftObjectPath(
		TEXT("/Game/Ter/Localization/Dialogue/Scripts/Crunch/PDA_TerDialogue_CrunchStartCombat.PDA_TerDialogue_CrunchStartCombat")));
	IntroSequence = TSoftObjectPtr<ULevelSequence>(FSoftObjectPath(
		TEXT("/Game/Ter/Cinematic/LS_Crunch_CombatStart.LS_Crunch_CombatStart")));
	IntroMontage = TSoftObjectPtr<UAnimMontage>(FSoftObjectPath(TEXT(
		"/Game/ParagonCrunch/Characters/Heroes/Crunch/Animations/LevelStart_Montage.LevelStart_Montage")));
	DesaturationMaterial = TSoftObjectPtr<UMaterialInterface>(FSoftObjectPath(TEXT(
		"/Game/Ter/Cinematic/M_CrunchIntroDesaturation.M_CrunchIntroDesaturation")));
}

bool UTerCrunchIntroComponent::TryStart(AActor* Target)
{
	if (PendingTarget.IsValid())
	{
		return true;
	}
	if (bIntroRequested || !EncounterListener.IsValid() || IntroMontage.IsNull())
	{
		return false;
	}

	const APawn* Pawn = Cast<APawn>(Target);
	APlayerController* Controller = Pawn ? Cast<APlayerController>(Pawn->GetController())
		: Cast<APlayerController>(Target);
	if (!Controller || !Controller->IsLocalController())
	{
		return false;
	}

	// The combat-start broadcast stays at the actual start of combat, after the intro.
	PendingTarget = Target;
	FTerBossEncounterMessage Message;
	Message.BossActor = GetOwner();
	Message.PlayerController = Controller;
	UGameplayMessageSubsystem::Get(this).BroadcastMessage(TAG_RequestCrunchIntro, Message);
	if (!bIntroRequested)
	{
		PendingTarget.Reset();
	}
	return bIntroRequested;
}

void UTerCrunchIntroComponent::CancelIntro()
{
	PendingTarget.Reset();
	ResetSequence();
	if (auto* Playback = GetWorld()->GetSubsystem<UTerDialoguePlaybackSubsystem>())
	{
		Playback->StopDialoguesForOwner(this);
	}
}

void UTerCrunchIntroComponent::BeginPlay()
{
	Super::BeginPlay();

	auto* Playback = GetWorld()->GetSubsystem<UTerDialoguePlaybackSubsystem>();
	if (!Playback || !UGameplayMessageSubsystem::HasInstance(this)
		|| IntroDialogue.IsNull() || IntroSequence.IsNull()
		|| !Playback->RegisterReadyReceiver(this, GetOwner(), FGameplayTagContainer(TAG_PlayCrunchIntro)))
	{
		return;
	}

	auto& Messages = UGameplayMessageSubsystem::Get(this);
	EncounterListener = Messages.RegisterListener<FTerBossEncounterMessage>(
		TAG_RequestCrunchIntro, this, &ThisClass::HandleEncounter);
	ActionListener = Messages.RegisterListener<FTerDialogueActionRequest>(
		TAG_PlayCrunchIntro, this, &ThisClass::HandleAction);
}

void UTerCrunchIntroComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	EncounterListener.Unregister();
	ActionListener.Unregister();
	CancelIntro();
	if (auto* Playback = GetWorld()->GetSubsystem<UTerDialoguePlaybackSubsystem>())
	{
		Playback->UnregisterReceiver(this);
	}
	Super::EndPlay(EndPlayReason);
}

void UTerCrunchIntroComponent::HandleEncounter(FGameplayTag Channel,
	const FTerBossEncounterMessage& Message)
{
	if (!PendingTarget.IsValid() || bIntroRequested || Message.BossActor != GetOwner()
		|| !IsValid(Message.PlayerController)
		|| !Message.PlayerController->IsLocalController())
	{
		return;
	}

	FTerDialoguePlayRequest Request;
	Request.World = GetWorld();
	Request.Script = IntroDialogue;
	Request.TargetActor = GetOwner();
	Request.Player = Message.PlayerController;
	Request.Owner = this;
	auto* Playback = GetWorld()->GetSubsystem<UTerDialoguePlaybackSubsystem>();
	if (auto* Session = Playback->PlayDialogue(Request))
	{
		bIntroRequested = true;
		CameraManager = Message.PlayerController->PlayerCameraManager;
		Session->OnFinished.AddDynamic(this, &ThisClass::HandleDialogueFinished);
	}
}

void UTerCrunchIntroComponent::HandleDialogueFinished(ETerDialoguePlaybackState State, FText Error)
{
	const TWeakObjectPtr<AActor> Target = PendingTarget;
	PendingTarget.Reset();
	ResetSequence();
	if (auto* Boss = Cast<ABossBaseCharacter>(GetOwner()); IsValid(Boss) && Target.IsValid())
	{
		if (auto* Controller = Cast<ABossAIController>(Boss->GetController()))
		{
			Controller->StartCombat(Target.Get());
		}
	}
}

void UTerCrunchIntroComponent::HandleAction(FGameplayTag Channel,
	const FTerDialogueActionRequest& Request)
{
	if (Request.CompletionOwner != this || Request.TargetActor != GetOwner() || !Request.bWaitForCompletion)
	{
		return;
	}

	if (ActionRequestId.IsValid())
	{
		GetWorld()->GetSubsystem<UTerDialoguePlaybackSubsystem>()->CompleteReceiverAction(
			Request.SessionId, Request.RequestId, this, false,
			NSLOCTEXT("TerCrunchIntro", "AlreadyPlaying", "Crunch intro is already playing."));
		return;
	}

	SessionId = Request.SessionId;
	ActionRequestId = Request.RequestId;
	TArray<FSoftObjectPath> Assets = {IntroSequence.ToSoftObjectPath(), IntroMontage.ToSoftObjectPath()};
	if (!DesaturationMaterial.IsNull())
	{
		Assets.Add(DesaturationMaterial.ToSoftObjectPath());
	}
	SequenceLoad = UAssetManager::GetStreamableManager().RequestAsyncLoad(
		Assets,
		FStreamableDelegate::CreateUObject(this, &ThisClass::PlayLoadedSequence, ActionRequestId));
	if (!SequenceLoad)
	{
		PlayLoadedSequence(ActionRequestId);
	}
}

void UTerCrunchIntroComponent::PlayLoadedSequence(FGuid RequestId)
{
	if (RequestId != ActionRequestId)
	{
		return;
	}

	ALevelSequenceActor* NewSequenceActor = nullptr;
	FMovieSceneSequencePlaybackSettings Settings;
	Settings.bPauseAtEnd = true;
	Settings.FinishCompletionStateOverride = EMovieSceneCompletionModeOverride::ForceRestoreState;
	ULevelSequencePlayer* Player = IntroSequence.IsValid()
		? ULevelSequencePlayer::CreateLevelSequencePlayer(this, IntroSequence.Get(), Settings, NewSequenceActor)
		: nullptr;
	SequenceActor = NewSequenceActor;
	if (!Player || !SequenceActor)
	{
		FinishAction(false, NSLOCTEXT("TerCrunchIntro", "MissingSequence", "Could not open Crunch intro sequence."));
		return;
	}

	// Author the camera in local coordinates so the same shot works in each arena.
	auto* InstanceData = NewObject<UDefaultLevelSequenceInstanceData>(SequenceActor);
	InstanceData->TransformOrigin = FTransform(FRotator(0.0, GetOwner()->GetActorRotation().Yaw, 0.0),
		GetOwner()->GetActorLocation());
	SequenceActor->bOverrideInstanceData = true;
	SequenceActor->DefaultInstanceData = InstanceData;
	static const FName BossBindingTag(TEXT("Boss"));
	if (!SequenceActor->FindNamedBindings(BossBindingTag).IsEmpty())
	{
		SequenceActor->SetBindingByTag(BossBindingTag, {GetOwner()});
	}
	auto* Boss = CastChecked<ABossBaseCharacter>(GetOwner());
	UAnimInstance* Anim = Boss->GetMesh() ? Boss->GetMesh()->GetAnimInstance() : nullptr;
	UAnimMontage* Montage = IntroMontage.Get();
	if (!Anim || !Montage || Anim->Montage_Play(Montage) <= 0.0f)
	{
		FinishAction(false, NSLOCTEXT("TerCrunchIntro", "MissingMontage", "Could not play Crunch intro montage."));
		return;
	}
	bOwnsMontage = true;
	ApplyCinematicAA();
	ApplyDesaturation();
	Player->OnFinished.AddDynamic(this, &ThisClass::HandleSequenceFinished);
	Player->Play();
}

void UTerCrunchIntroComponent::HandleSequenceFinished()
{
	// Sequencer supplies the outgoing fade. Release it after its final evaluation has completed.
	ReturnTimer = GetWorld()->GetTimerManager().SetTimerForNextTick(
		this, &ThisClass::RestoreGameplayCamera);
}

void UTerCrunchIntroComponent::RestoreGameplayCamera()
{
	ClearScene();
	if (APlayerCameraManager* Camera = CameraManager.Get())
	{
		const float FadeTime = FMath::Max(ReturnFadeDuration, 0.01f);
		bOwnsFade = true;
		Camera->StartCameraFade(1.0f, 0.0f, FadeTime, FLinearColor::Black);
		GetWorld()->GetTimerManager().SetTimer(ReturnTimer, this, &ThisClass::FinishReturn, FadeTime);
		return;
	}
	FinishReturn();
}

void UTerCrunchIntroComponent::FinishReturn()
{
	FinishAction(true, FText::GetEmpty());
}

void UTerCrunchIntroComponent::FinishAction(bool bSucceeded, FText Error)
{
	const FGuid FinishedSession = SessionId;
	const FGuid FinishedRequest = ActionRequestId;
	ResetSequence();
	GetWorld()->GetSubsystem<UTerDialoguePlaybackSubsystem>()->CompleteReceiverAction(
		FinishedSession, FinishedRequest, this, bSucceeded, MoveTemp(Error));
}

void UTerCrunchIntroComponent::CancelDialogueAction_Implementation(const FTerDialogueActionRequest& Request)
{
	if (Request.SessionId == SessionId && Request.RequestId == ActionRequestId)
	{
		ResetSequence();
	}
}

void UTerCrunchIntroComponent::ResetSequence()
{
	SessionId.Invalidate();
	ActionRequestId.Invalidate();
	GetWorld()->GetTimerManager().ClearTimer(ReturnTimer);
	if (bOwnsFade && CameraManager.IsValid())
	{
		CameraManager->StopCameraFade();
	}
	bOwnsFade = false;
	CameraManager.Reset();
	if (SequenceLoad)
	{
		SequenceLoad->CancelHandle();
		SequenceLoad.Reset();
	}
	ClearScene();
}

void UTerCrunchIntroComponent::ApplyDesaturation()
{
	auto* Mesh = CastChecked<ABossBaseCharacter>(GetOwner())->GetMesh();
	if (!Mesh || !DesaturationMaterial.IsValid())
	{
		return;
	}
	TBitArray<> Used(false, 256);
	Used[0] = true;
	for (TObjectIterator<UPrimitiveComponent> It; It; ++It)
	{
		if (It->GetWorld() == GetWorld() && It->bRenderCustomDepth)
		{
			Used[FMath::Clamp(It->CustomDepthStencilValue, 0, 255)] = true;
		}
	}
	// Reserve a stencil only for this shot, preserving the mesh's prior settings.
	IntroStencil = Used.Find(false);
	if (IntroStencil <= 0)
	{
		return;
	}
	MaskedMesh = Mesh;
	PreviousStencil = Mesh->CustomDepthStencilValue;
	bPreviousCustomDepth = Mesh->bRenderCustomDepth;
	Mesh->SetCustomDepthStencilValue(IntroStencil);
	Mesh->SetRenderCustomDepth(true);

	static const FName DesaturationBindingTag(TEXT("IntroDesaturation"));
	Desaturation = GetWorld()->SpawnActor<APostProcessVolume>();
	if (!Desaturation)
	{
		return;
	}
	Desaturation->bUnbound = true;
	const bool bHasTrack = !SequenceActor->FindNamedBindings(DesaturationBindingTag).IsEmpty();
	Desaturation->BlendWeight = bHasTrack ? 0.0f : 1.0f;
	auto* Material = UMaterialInstanceDynamic::Create(DesaturationMaterial.Get(), Desaturation);
	Material->SetScalarParameterValue(TEXT("BossStencil"), IntroStencil);
	Material->SetScalarParameterValue(TEXT("DesaturationStrength"), 1.0f);
	Desaturation->Settings.AddBlendable(Material, 1.0f);
	if (bHasTrack)
	{
		SequenceActor->SetBindingByTag(DesaturationBindingTag, {Desaturation});
	}
}

void UTerCrunchIntroComponent::ClearScene()
{
	RestoreAntiAliasing();
	if (auto* Boss = Cast<ABossBaseCharacter>(GetOwner()); bOwnsMontage && Boss)
	{
		UAnimInstance* Anim = Boss->GetMesh() ? Boss->GetMesh()->GetAnimInstance() : nullptr;
		if (Anim && IntroMontage.IsValid() && Anim->Montage_IsActive(IntroMontage.Get()))
		{
			Anim->Montage_Stop(0.15f, IntroMontage.Get());
		}
	}
	bOwnsMontage = false;
	if (IsValid(SequenceActor))
	{
		if (ULevelSequencePlayer* Player = SequenceActor->GetSequencePlayer())
		{
			Player->OnFinished.RemoveDynamic(this, &ThisClass::HandleSequenceFinished);
			Player->Stop();
		}
		SequenceActor->Destroy();
	}
	SequenceActor = nullptr;
	if (Desaturation)
	{
		Desaturation->Destroy();
		Desaturation = nullptr;
	}
	if (USkeletalMeshComponent* Mesh = MaskedMesh.Get(); Mesh && Mesh->CustomDepthStencilValue == IntroStencil)
	{
		Mesh->SetRenderCustomDepth(bPreviousCustomDepth);
		Mesh->SetCustomDepthStencilValue(PreviousStencil);
	}
	MaskedMesh.Reset();
}

void UTerCrunchIntroComponent::ApplyCinematicAA()
{
	if (!bEnableCinematicFXAA || PreviousAntiAliasingMethod.IsSet())
	{
		return;
	}
	IConsoleVariable* Method = IConsoleManager::Get().FindConsoleVariable(TEXT("r.AntiAliasingMethod"));
	if (Method)
	{
		PreviousAntiAliasingMethod = Method->GetInt();
		Method->SetWithCurrentPriority(1);
	}
}

void UTerCrunchIntroComponent::RestoreAntiAliasing()
{
	if (!PreviousAntiAliasingMethod.IsSet())
	{
		return;
	}
	if (IConsoleVariable* Method = IConsoleManager::Get().FindConsoleVariable(TEXT("r.AntiAliasingMethod")))
	{
		Method->SetWithCurrentPriority(PreviousAntiAliasingMethod.GetValue());
	}
	PreviousAntiAliasingMethod.Reset();
}
