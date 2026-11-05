#include "Common/TerRandomMuzzleFlashComponent.h"

#include "NiagaraComponent.h"
#include "NiagaraSystem.h"

void UTerRandomMuzzleFlashComponent::BeginPlay()
{
	Super::BeginPlay();

	USceneComponent* Parent = GetAttachParent();
	if (Parent && !ParentSocket.IsNone() && Parent->DoesSocketExist(ParentSocket))
	{
		AttachToComponent(Parent, FAttachmentTransformRules::SnapToTargetNotIncludingScale, ParentSocket);
	}

	for (UNiagaraSystem* System : FlashSystems)
	{
		if (!System) continue;
		UNiagaraComponent* Flash = NewObject<UNiagaraComponent>(GetOwner());
		Flash->SetAsset(System);
		Flash->SetAutoActivate(false);
		Flash->SetupAttachment(this);
		Flash->RegisterComponent();
		FlashComponents.Add(Flash);
	}
}

void UTerRandomMuzzleFlashComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	for (UNiagaraComponent* Flash : FlashComponents)
	{
		if (Flash) Flash->DestroyComponent();
	}
	FlashComponents.Reset();
	Super::EndPlay(EndPlayReason);
}

void UTerRandomMuzzleFlashComponent::PlayFlash()
{
	const int32 Count = FlashComponents.Num();
	if (Count == 0) return;

	int32 Index = FMath::RandRange(0, Count - 1);
	if (Count > 1 && Index == LastIndex)
	{
		// 직전과 같은 번호면 나머지 중에서 고른다.
		Index = (Index + FMath::RandRange(1, Count - 1)) % Count;
	}
	LastIndex = Index;
	FlashComponents[Index]->Activate(true);
}
