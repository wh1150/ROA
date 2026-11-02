#pragma once

#include "NiagaraComponent.h"
#include "TerBulletTimeNiagaraComponent.generated.h"

class AActor;
class UNiagaraSystem;
class USceneComponent;

UCLASS()
class TERGAME_API UTerBulletTimeNiagaraComponent : public UNiagaraComponent
{
	GENERATED_BODY()

public:
	/** 자동 파괴 이펙트 생성 및 불릿타임 등록. 부착 시 Transform은 소켓 기준입니다. */
	static UTerBulletTimeNiagaraComponent* Spawn(UNiagaraSystem* System, AActor* SourceActor,
		const FTransform& Transform, USceneComponent* AttachParent = nullptr,
		FName SocketName = NAME_None, bool bAbsoluteScale = true);
};
