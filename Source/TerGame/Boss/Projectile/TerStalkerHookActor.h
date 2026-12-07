#pragma once

#include "GameFramework/Actor.h"
#include "TerStalkerHookActor.generated.h"

class AStalkerHookActor;
class UInstancedStaticMeshComponent;
class UStaticMeshComponent;

// Contact with a pawn while flying. Return false to fly on and ignore that actor (e.g. it was dodging).
DECLARE_DELEGATE_RetVal_ThreeParams(bool, FStalkerHookContact, AStalkerHookActor*, AActor*, const FHitResult&);
// The hook stopped without a pawn contact (hit the ground or ran out of chain).
DECLARE_DELEGATE_OneParam(FStalkerHookSpent, AStalkerHookActor*);

// 스토커 갈고리: 포트 소켓에서 사슬(고리 인스턴스)로 이어진 채 날아가는 발사체. 맞으면 대상에 붙어 끌려가고,
// 쳐내지면 튕겨 돌아가고, 빗나가면 바닥에 떨어졌다가 감겨 돌아간다. 판정·결과 처리는 소유 Ability가 한다.
UCLASS(Blueprintable)
class TERGAME_API AStalkerHookActor : public AActor
{
	GENERATED_BODY()

public:
	AStalkerHookActor();

	// SocketOffset is in the socket's space (the chain end and the reel-in point).
	void Launch(USceneComponent* Anchor, FName Socket, const FVector& SocketOffset, const FVector& Direction, float Speed, float MaxRange);
	// Stick to the hooked body (snapped onto Socket of Parent, e.g. the chest bone; the chain stays on the port) until
	// Retract / Snap. The hook keeps pointing along the chain.
	void Latch(USceneComponent* Parent, FName Socket);
	// Knocked back by a parry: flies back up and away for a moment, then reels in.
	void Deflect();
	// Reel back to the port, then destroy.
	void Retract();
	// Chain broken: the hook drops free and disappears.
	void Snap();

	bool IsFlying() const { return State == EState::Flying; }

	FStalkerHookContact OnContact;
	FStalkerHookSpent OnSpent;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Hook")
	TObjectPtr<USceneComponent> Root;

	// Mesh/material are set in the Blueprint subclass.
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Hook")
	TObjectPtr<UStaticMeshComponent> HookMesh;

	// Chain links laid in a straight, taut line from the port to the hook's back (user 2026-12-02: real links, not a
	// tube). Link mesh/material are set in the Blueprint; the link's length runs along its X axis.
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Hook")
	TObjectPtr<UInstancedStaticMeshComponent> ChainLinks;

	// Distance between neighbouring link centres (interlocked links).
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Hook", meta=(ClampMin="1", Units="cm"))
	float LinkPitch = 19.5f;

	// Where the chain meets the hook, along the hook's forward axis from the actor origin (the gripper's back eye).
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Hook", meta=(Units="cm"))
	float ChainAttachOffset = -86.0f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Hook", meta=(ClampMin="1", Units="cm"))
	float ContactRadius = 45.0f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Hook", meta=(ClampMin="1", Units="cm/s"))
	float RetractSpeed = 2200.0f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Hook", meta=(ClampMin="0", Units="s"))
	float DeflectTime = 0.35f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Hook", meta=(ClampMin="0", Units="s"))
	float SpentLingerTime = 0.25f;

protected:
	virtual void Tick(float DeltaSeconds) override;

private:
	enum class EState : uint8 { Idle, Flying, Latched, Deflected, Lying, Retracting, Snapped };

	FVector GetPortLocation() const;
	void TickFlying(float DeltaSeconds);
	void SetSpent();
	void UpdateChain();

	EState State = EState::Idle;
	TWeakObjectPtr<USceneComponent> PortAnchor;
	FName PortSocket;
	FVector PortOffset = FVector::ZeroVector;
	FVector Velocity = FVector::ZeroVector;
	float RangeLeft = 0.0f;
	float StateTime = 0.0f;
	TArray<TWeakObjectPtr<AActor>> Ignored;
	TArray<FTransform> LinkTransforms;
	bool bChainBroken = false;
};
