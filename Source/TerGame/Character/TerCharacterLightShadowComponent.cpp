#include "Character/TerCharacterLightShadowComponent.h"

#include "Character/TerPresentationMesh.h"
#include "Components/DirectionalLightComponent.h"
#include "Components/LightComponent.h"
#include "Components/PrimitiveComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "DrawDebugHelpers.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "Camera/PlayerCameraManager.h"
#include "GameFramework/Actor.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "Materials/MaterialParameterCollection.h"
#include "Materials/MaterialParameterCollectionInstance.h"
#include "UObject/UObjectIterator.h"

DEFINE_LOG_CATEGORY_STATIC(LogTerLightShadow, Log, All);

namespace TerLightShadowPrivate
{
	TAutoConsoleVariable<int32> CVarDebug(
		TEXT("Ter.CharLightShadow.Debug"), 0,
		TEXT("1: 캐릭터 조명 그늘 감쇠의 태양 레이와 가시도를 화면에 그린다."), ECVF_Cheat);

	TAutoConsoleVariable<int32> CVarEnable(
		TEXT("Ter.CharLightShadow.Enable"), 1,
		TEXT("0: 캐릭터 조명 그늘 감쇠를 끈다(조명 스케일을 원래 값으로)."), ECVF_Default);

	TAutoConsoleVariable<int32> CVarFlattenCamera(
		TEXT("Ter.CharLightShadow.FlattenCamera"), 1,
		TEXT("0: 근접 얼굴 단축의 그림자 패스용 카메라 위치(MPC_Ellie_Face FlattenCamPos)를 무효로 둔다(그림자는 단축 전 모양)."),
		ECVF_Default);

	float Alpha(const float DeltaTime, const float Time)
	{
		return Time > 0.0f ? 1.0f - FMath::Exp(-DeltaTime / Time) : 1.0f;
	}

	// 그림자를 드리우지 않는 것(숨김, CastShadow 끔)은 태양을 가리지 않는다고 본다.
	bool CastsShadow(const UPrimitiveComponent* Component)
	{
		return Component && Component->CastShadow && Component->IsVisible() && !Component->bHiddenInGame
			&& !(Component->GetOwner() && Component->GetOwner()->IsHidden());
	}

	constexpr float SunSearchInterval = 1.0f;
	constexpr int32 MaxPassThrough = 4;
}

UTerCharacterLightShadowComponent::UTerCharacterLightShadowComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.bStartWithTickEnabled = true;
	// 애니메이션이 끝난 뒤의 소켓 위치로 잰다.
	PrimaryComponentTick.TickGroup = TG_PostUpdateWork;
	LightNamePrefixes = {TEXT("EllieRimLight"), TEXT("EllieFillLight"), TEXT("EllieHighlightLight")};
	SampleSockets = {TEXT("head"), TEXT("spine_05"), TEXT("pelvis")};
	FlattenCameraCollection = TSoftObjectPtr<UMaterialParameterCollection>(
		FSoftObjectPath(TEXT("/Game/Ter/Ellie/Material/MPC_Ellie_Face.MPC_Ellie_Face")));
}

void UTerCharacterLightShadowComponent::BeginPlay()
{
	Super::BeginPlay();
	if (GetNetMode() == NM_DedicatedServer)
	{
		SetComponentTickEnabled(false);
		return;
	}
	CollectLights();
	// 그림자 패스 단축용 카메라: 카메라 갱신(일시정지 중에는 생략됨)이 끝난 뒤, 그 프레임을 그리기 전에 불리는
	// OnWorldTickEnd에서 쓴다. 일시정지 중에도 매 프레임 불려서 화면 카메라(카메라 캐시)와 항상 같은 값이 된다.
	LoadedFlattenCollection = FlattenCameraCollection.IsNull() ? nullptr : FlattenCameraCollection.LoadSynchronous();
	if (LoadedFlattenCollection)
	{
		WorldTickEndHandle = FWorldDelegates::OnWorldTickEnd.AddUObject(this, &ThisClass::HandleWorldTickEnd);
	}
}

void UTerCharacterLightShadowComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	ApplyScale(1.0f);
	if (WorldTickEndHandle.IsValid())
	{
		FWorldDelegates::OnWorldTickEnd.Remove(WorldTickEndHandle);
		WorldTickEndHandle.Reset();
	}
	if (bWroteFlattenCamera)
	{
		WriteFlattenCamera(FLinearColor(0.0f, 0.0f, 0.0f, 0.0f));
		bWroteFlattenCamera = false;
	}
	if (bWroteSun)
	{
		WriteSun(FLinearColor(0.0f, 0.0f, 1.0f, 0.0f), 1.0f);
		bWroteSun = false;
	}
	Super::EndPlay(EndPlayReason);
}

void UTerCharacterLightShadowComponent::HandleWorldTickEnd(UWorld* World, ELevelTick TickType, float DeltaSeconds)
{
	if (World != GetWorld() || !LoadedFlattenCollection)
	{
		return;
	}
	// 로컬 플레이어가 조종하는 캐릭터만 쓴다. 다른 인스턴스는 한 번도 쓰지 않으며, 썼던 인스턴스가 조종을 잃거나
	// CVar가 꺼지면 무효(w = 0)를 한 번만 쓴다.
	const APawn* Pawn = Cast<APawn>(GetOwner());
	const APlayerController* PC = Pawn && Pawn->IsLocallyControlled() ? Cast<APlayerController>(Pawn->GetController()) : nullptr;
	if (TerLightShadowPrivate::CVarFlattenCamera.GetValueOnGameThread() != 0 && PC && PC->PlayerCameraManager)
	{
		const FVector Location = PC->PlayerCameraManager->GetCameraCacheView().Location;
		WriteFlattenCamera(FLinearColor(Location.X, Location.Y, Location.Z, 1.0f));
		bWroteFlattenCamera = true;
	}
	else if (bWroteFlattenCamera)
	{
		WriteFlattenCamera(FLinearColor(0.0f, 0.0f, 0.0f, 0.0f));
		bWroteFlattenCamera = false;
	}
}

void UTerCharacterLightShadowComponent::WriteFlattenCamera(const FLinearColor& Value)
{
	UWorld* World = GetWorld();
	if (UMaterialParameterCollectionInstance* Instance = World && LoadedFlattenCollection
		? World->GetParameterCollectionInstance(LoadedFlattenCollection) : nullptr)
	{
		Instance->SetVectorParameterValue(FlattenCameraParameter, Value);
	}
}

bool UTerCharacterLightShadowComponent::IsLocalPlayerCharacter() const
{
	const APawn* Pawn = Cast<APawn>(GetOwner());
	return Pawn && Pawn->IsLocallyControlled() && Cast<APlayerController>(Pawn->GetController()) != nullptr;
}

void UTerCharacterLightShadowComponent::WriteSun(const FLinearColor& Direction, const float Visibility)
{
	UWorld* World = GetWorld();
	UMaterialParameterCollectionInstance* Instance = World && LoadedFlattenCollection
		? World->GetParameterCollectionInstance(LoadedFlattenCollection) : nullptr;
	if (!Instance)
	{
		return;
	}
	if (!SunDirectionParameter.IsNone())
	{
		Instance->SetVectorParameterValue(SunDirectionParameter, Direction);
	}
	if (!SunVisibilityParameter.IsNone())
	{
		Instance->SetScalarParameterValue(SunVisibilityParameter, Visibility);
	}
}

void UTerCharacterLightShadowComponent::CollectLights()
{
	Lights.Reset();
	AppliedScale = -1.0f;
	const AActor* Owner = GetOwner();
	if (!Owner)
	{
		return;
	}
	TInlineComponentArray<ULightComponent*> Found(Owner);
	for (ULightComponent* Light : Found)
	{
		const FString Name = Light->GetName();
		for (const FName& Prefix : LightNamePrefixes)
		{
			if (Name.StartsWith(Prefix.ToString()))
			{
				FControlledLight& Entry = Lights.AddDefaulted_GetRef();
				Entry.Light = Light;
				Entry.BaseDiffuse = Light->DiffuseScale;
				Entry.BaseSpecular = Light->SpecularScale;
				break;
			}
		}
	}
	UE_LOG(LogTerLightShadow, Log, TEXT("%s: %d character lights under shadow control"), *GetNameSafe(Owner), Lights.Num());
}

UDirectionalLightComponent* UTerCharacterLightShadowComponent::FindSun()
{
	// 대기 태양(Atmosphere Sun)을 먼저, 없으면 가장 밝은 것. 소유 액터의 라이트(캐릭터 조명)와 채널 0을 비추지 않는 것,
	// 그림자를 드리우지 않는 것은 태양이 아니다.
	const UWorld* World = GetWorld();
	const AActor* Owner = GetOwner();
	UDirectionalLightComponent* Best = nullptr;
	bool bBestAtmosphere = false;
	for (TObjectIterator<UDirectionalLightComponent> It; It; ++It)
	{
		UDirectionalLightComponent* Light = *It;
		if (!IsValid(Light) || Light->GetWorld() != World || Light->GetOwner() == Owner || !Light->IsVisible()
			|| (Light->GetOwner() && Light->GetOwner()->IsHidden()) || !Light->bAffectsWorld || !Light->CastShadows || !Light->LightingChannels.bChannel0 || Light->Intensity <= 0.0f)
		{
			continue;
		}
		const bool bAtmosphere = Light->IsUsedAsAtmosphereSunLight();
		if (!Best || (bAtmosphere && !bBestAtmosphere) || (bAtmosphere == bBestAtmosphere && Light->Intensity > Best->Intensity))
		{
			Best = Light;
			bBestAtmosphere = bAtmosphere;
		}
	}
	return Best;
}

float UTerCharacterLightShadowComponent::MeasureVisibility(const UDirectionalLightComponent& Sun) const
{
	const AActor* Owner = GetOwner();
	const USkeletalMeshComponent* Mesh = TerPresentationMesh::Find(Owner);
	UWorld* World = GetWorld();
	if (!Mesh || !World)
	{
		return 1.0f;
	}
	const FVector ToSun = -Sun.GetDirection();
	FCollisionQueryParams Params(SCENE_QUERY_STAT(TerCharLightShadow), false, Owner);
	TArray<AActor*> Attached;
	Owner->GetAttachedActors(Attached, true, true);
	Params.AddIgnoredActors(Attached);
	const bool bDebug = TerLightShadowPrivate::CVarDebug.GetValueOnGameThread() != 0;

	int32 Samples = 0;
	int32 Lit = 0;
	for (const FName& Socket : SampleSockets)
	{
		if (!Mesh->DoesSocketExist(Socket))
		{
			continue;
		}
		const FVector Start = Mesh->GetSocketLocation(Socket);
		const FVector End = Start + ToSun * TraceDistance;
		FCollisionQueryParams Query = Params;
		bool bBlocked = false;
		FHitResult Hit;
		for (int32 Pass = 0; Pass < TerLightShadowPrivate::MaxPassThrough; ++Pass)
		{
			if (!World->LineTraceSingleByChannel(Hit, Start, End, ECC_Visibility, Query))
			{
				break;
			}
			if (TerLightShadowPrivate::CastsShadow(Hit.GetComponent()))
			{
				bBlocked = true;
				break;
			}
			Query.AddIgnoredComponent(Hit.GetComponent());
		}
		++Samples;
		Lit += bBlocked ? 0 : 1;
		if (bDebug)
		{
			DrawDebugLine(World, Start, bBlocked ? FVector(Hit.ImpactPoint) : Start + ToSun * 300.0f,
				bBlocked ? FColor::Red : FColor::Yellow, false, 0.0f, 0, 0.5f);
		}
	}
	if (Samples == 0 && !bWarnedNoSockets)
	{
		bWarnedNoSockets = true;
		UE_LOG(LogTerLightShadow, Warning, TEXT("%s: none of the sample sockets exist on %s; lights are not shadowed"),
			*GetNameSafe(Owner), *GetNameSafe(Mesh));
	}
	return Samples > 0 ? static_cast<float>(Lit) / Samples : 1.0f;
}

void UTerCharacterLightShadowComponent::ApplyScale(const float Scale)
{
	// 1(원래 값)은 정확히 되돌린다. SetDiffuseScale/SetSpecularScale은 0~1로 자르므로 BP 기본값이 1을 넘으면 잘린다
	// (리그 루프는 0 또는 1만 쓴다).
	if (FMath::Abs(Scale - AppliedScale) < 1.0e-3f && (Scale != 1.0f || AppliedScale == 1.0f))
	{
		return;
	}
	AppliedScale = Scale;
	for (const FControlledLight& Entry : Lights)
	{
		if (ULightComponent* Light = Entry.Light.Get())
		{
			Light->SetDiffuseScale(Entry.BaseDiffuse * Scale);
			Light->SetSpecularScale(Entry.BaseSpecular * Scale);
		}
	}
}

void UTerCharacterLightShadowComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	const bool bWriteSun = LoadedFlattenCollection && IsLocalPlayerCharacter();
	if (!bEnabled || TerLightShadowPrivate::CVarEnable.GetValueOnGameThread() == 0)
	{
		SunVisibility = 1.0f;
		ApplyScale(1.0f);
		if (bWroteSun)
		{
			WriteSun(FLinearColor(0.0f, 0.0f, 1.0f, 0.0f), 1.0f);
			bWroteSun = false;
		}
		return;
	}
	// 캐릭터 조명이 없거나 꺼져 있어도(2026-11-28 재질 재구성), 재질용 태양 값을 쓰는 로컬 플레이어 캐릭터는 계속 잰다.
	if (!bWriteSun && bWroteSun)
	{
		// 조종을 잃었거나 MPC가 없어짐: 남은 값을 기본값(태양 없음, 가시도 1)으로 한 번 되돌린다.
		WriteSun(FLinearColor(0.0f, 0.0f, 1.0f, 0.0f), 1.0f);
		bWroteSun = false;
	}
	if (Lights.Num() == 0 && !bWriteSun)
	{
		return;
	}
	SunSearchCooldown -= DeltaTime;
	if (!CachedSun.IsValid() || SunSearchCooldown <= 0.0f)
	{
		CachedSun = FindSun();
		SunSearchCooldown = TerLightShadowPrivate::SunSearchInterval;
	}
	const UDirectionalLightComponent* Sun = CachedSun.Get();
	const float Target = Sun ? MeasureVisibility(*Sun) : 1.0f;
	const float Time = Target < SunVisibility ? FadeIntoShadowTime : FadeOutOfShadowTime;
	SunVisibility = FMath::Lerp(SunVisibility, Target, TerLightShadowPrivate::Alpha(DeltaTime, Time));
	if (FMath::Abs(Target - SunVisibility) < 1.0e-3f)
	{
		SunVisibility = Target;
	}
	ApplyScale(FMath::Lerp(InShadowScale, 1.0f, SunVisibility));
	if (bWriteSun)
	{
		const FVector ToSun = Sun ? -Sun->GetDirection() : FVector::UpVector;
		WriteSun(FLinearColor(ToSun.X, ToSun.Y, ToSun.Z, Sun ? 1.0f : 0.0f), SunVisibility);
		bWroteSun = true;
	}
	else if (bWroteSun)
	{
		WriteSun(FLinearColor(0.0f, 0.0f, 1.0f, 0.0f), 1.0f);
		bWroteSun = false;
	}
	if (TerLightShadowPrivate::CVarDebug.GetValueOnGameThread() != 0 && GEngine)
	{
		GEngine->AddOnScreenDebugMessage(reinterpret_cast<uint64>(this), 0.0f, FColor::Yellow,
			FString::Printf(TEXT("CharLightShadow sun=%s target=%.2f visibility=%.2f scale=%.2f"),
				*GetNameSafe(Sun ? Sun->GetOwner() : nullptr), Target, SunVisibility, AppliedScale));
	}
}
