#if WITH_EDITOR && WITH_DEV_AUTOMATION_TESTS
#include "Editor.h"
#include "Camera/TerPlayerCameraManager.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Kismet/GameplayStatics.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "HAL/PlatformMemory.h"
#include "RHI.h"
#include "RHIStats.h"
#include "NiagaraComponent.h"
#include "NiagaraSystem.h"
#include "VFX/Hit/TerHitColorActor.h"
#include "VFX/Hit/TerHitColorProfile.h"

namespace TerHitOverlapBenchmark
{
 TWeakObjectPtr<AActor> Owner;
 TWeakObjectPtr<ACameraActor> FixedCamera;
 TWeakObjectPtr<AActor> OldTarget;
 void Run(const TArray<FString>& Args)
 {
  UWorld* World = GEditor ? GEditor->PlayWorld : nullptr;
  if (!World || Args.IsEmpty()) return;
  auto* PC = UGameplayStatics::GetPlayerController(World, 0);
  auto* Camera = Cast<ATerPlayerCameraManager>(UGameplayStatics::GetPlayerCameraManager(World, 0));
  if (!PC || !Camera) return;
  if (Args[0] == TEXT("memory"))
  {
   FTextureMemoryStats GPU; RHIGetTextureMemoryStats(GPU);
   const FPlatformMemoryStats CPU = FPlatformMemory::GetStats();
   UE_LOG(LogTemp, Display, TEXT("HIT_BENCH_MEMORY physical=%llu virtual=%llu texture_streaming=%llu texture_nonstreaming=%llu"),
    uint64(CPU.UsedPhysical), uint64(CPU.UsedVirtual), GPU.StreamingMemorySize, GPU.NonStreamingMemorySize);
   return;
  }
  if (Args[0] == TEXT("stop"))
  {
   Camera->ScreenEffectStop(TEXT("Ter.ScreenEffect.Player.Dodge.Just"));
   ATerHitColorActor::SetPreservationActive(World, false);
   if (Owner.IsValid()) Owner->Destroy();
   if (OldTarget.IsValid()) PC->SetViewTarget(OldTarget.Get());
   if (FixedCamera.IsValid()) FixedCamera->Destroy();
   return;
  }
  if (Owner.IsValid()) return;
  auto* Profile = LoadObject<UTerHitColorProfile>(nullptr, TEXT("/Game/Ter/VFX/HitColor/DA_HitColorPreservation.DA_HitColorPreservation"));
  auto* Capture = ATerHitColorActor::GetOrCreate(World, Profile);
  if (!Capture) return;
  FActorSpawnParameters Spawn; Spawn.ObjectFlags |= RF_Transient;
  Owner = World->SpawnActor<AActor>(Spawn);
  const FVector Origin = Camera->GetCameraLocation();
  const FRotator Rotation = Camera->GetCameraRotation();
  OldTarget = PC->GetViewTarget();
  FixedCamera = World->SpawnActor<ACameraActor>(Origin, Rotation, Spawn);
  FixedCamera->GetCameraComponent()->SetFieldOfView(Camera->GetFOVAngle());
  PC->SetViewTarget(FixedCamera.Get());
  int32 LayerCount = 0;
  const TCHAR* Sizes[] = { TEXT("Small"), TEXT("Medium"), TEXT("Large") };
  for (int32 Hit = 0; Hit < 6; ++Hit)
  {
   const FVector Location = Origin + Rotation.RotateVector(FVector(420, (Hit % 3 - 1) * 45, (Hit / 3) * 35 - 15));
   const FString Names[] = {
    FString::Printf(TEXT("NS_TerHit_%s_%s"), Hit < 3 ? TEXT("Unarmored") : TEXT("Armor"), Sizes[Hit % 3]),
    FString::Printf(TEXT("NS_TerWeaponHit_Slash_%s"), Sizes[Hit % 3]) };
   for (const FString& Name : Names)
   {
    for (const auto& Pair : Profile->Systems)
    {
     if (!Pair.Key || Pair.Key->GetName() != Name) continue;
     for (int32 Layer = 0; Layer < 2; ++Layer)
     {
      UNiagaraSystem* System = Layer == 0 ? Pair.Value.ColorSystem.Get() : Pair.Value.SceneSystem.Get();
      if (!System) continue;
      auto* Effect = NewObject<UNiagaraComponent>(Owner.Get());
      Effect->SetAsset(System); Effect->SetForceSolo(true); Effect->SetRandomSeedOffset(100 + Hit);
      Effect->RegisterComponentWithWorld(World);
      Effect->SetWorldLocationAndRotation(Location, Rotation.RotateVector(FVector(0,1,0.3)).Rotation());
      Effect->SetVariableFloat(TEXT("User.SlashRotationDegrees"), 65.f);
      Effect->Activate(true); Effect->AdvanceSimulation(6 + Hit % 3, 1.f/60.f); Effect->SetPaused(true);
      if (Layer == 0) Capture->RegisterEffect(Effect);
      ++LayerCount;
     }
    }
   }
  }
  Camera->ScreenEffectPlay(TEXT("Ter.ScreenEffect.Player.Dodge.Just"), 600.f);
  UE_LOG(LogTemp, Display, TEXT("HIT_BENCH_READY impacts=6 layers=%d frozen_particle_age=0.10-0.133s camera=%s rotation=%s"), LayerCount, *Origin.ToString(), *Rotation.ToString());
 }
 FAutoConsoleCommand Command(TEXT("Ter.HitColor.OverlapBench"), TEXT("PIE-only frozen six-impact comparison: begin/stop/memory."), FConsoleCommandWithArgsDelegate::CreateStatic(&Run));
}
#endif
