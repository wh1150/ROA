#pragma once

#include "CoreMinimal.h"
#include "Character/SilkTrap/TerSilkTrap.h"
#include "TerSilkTrapSpiderMine.generated.h"

class UNiagaraComponent;
class UTerScannableComponent;

/**
 * 스파이더마인: 묻혀 있다가 넓은 범위에 플레이어가 들어오면 땅에서 일어나 달려온다.
 * 플레이어 옆 StopDistance에서 멈춰 WindupTime 동안 등에서 경고 이펙트를 띄운 뒤 그 순간의 플레이어 쪽으로 뛰어들어
 * 몸에 닿으면 폭발한다(가드·패링·저스트 회피 가능). 빗나가면 제자리에서 플레이어 쪽으로 돌아 다시 뛰어든다.
 * 플레이어 공격에 한 번이라도 맞으면 그 자리에서 뒤로 넘어져 달아오르다가 주변 적에게만 피해를 주며 터진다.
 */
UCLASS()
class TERENEMY_API ATerSilkTrapSpiderMine : public ATerSilkTrap
{
	GENERATED_BODY()

public:
	ATerSilkTrapSpiderMine(const FObjectInitializer& ObjectInitializer = FObjectInitializer::Get());
	/** DetectRadius는 쫓아가는 범위라 너무 넓다: 몸에 닿으면 터지는 범위를 쓴다. */
	virtual float GetCarrierCrushRadius() const override { return ContactRadius; }

protected:
	virtual void BeginPlay() override;
	virtual void TickTrap(float DeltaSeconds, APawn* Player) override;
	virtual bool HandleCombatHit(const FVector& HitDirection, AActor* Attacker) override;
	virtual void Landed(const FHitResult& Hit) override;

	/** 뛰어들기 직전 등의 X자 부분에서 재생하는 경고 이펙트. body 본에 붙어 있으니 위치·크기는 BP에서 맞춘다. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="SilkTrap|SpiderMine")
	TObjectPtr<UNiagaraComponent> WarningEffect;

	/** 스겟 스캔에 적으로 잡힌다(묻혀 있어도). 터지거나 죽으면(Shutdown) 꺼진다. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Scan")
	TObjectPtr<UTerScannableComponent> ScannableComponent;

	/** 경고 이펙트(NS_DroneStrafeWarning). */
	UPROPERTY(EditDefaultsOnly, Category="SilkTrap|SpiderMine")
	TObjectPtr<UNiagaraSystem> WarningFX;

	/** 경고 이펙트 재생 속도 배율. 드론 기총소사 경고와 같은 2.5배. */
	UPROPERTY(EditDefaultsOnly, Category="SilkTrap|SpiderMine", meta=(ClampMin="0.01"))
	float WarningFXPlayRate = 2.5f;

	/** 준비를 시작하고 경고 이펙트를 띄우기까지의 시간. */
	UPROPERTY(EditDefaultsOnly, Category="SilkTrap|SpiderMine", meta=(ClampMin="0"))
	float WarningFXDelay = 0.1f;

	UPROPERTY(EditAnywhere, Category="SilkTrap|SpiderMine", meta=(ClampMin="0"))
	float DetectRadius = 700.0f;

	UPROPERTY(EditAnywhere, Category="SilkTrap|SpiderMine", meta=(ClampMin="0"))
	float ChaseSpeed = 950.0f;

	/** 플레이어와 이 수평 거리 안이 되면 멈춰서 뛰어들 준비를 한다. */
	UPROPERTY(EditAnywhere, Category="SilkTrap|SpiderMine", meta=(ClampMin="0"))
	float StopDistance = 300.0f;

	/** 멈춰서 뛰어들기 전까지 준비하는 시간. 이 동안 경고 이펙트가 나온다. */
	UPROPERTY(EditAnywhere, Category="SilkTrap|SpiderMine", meta=(ClampMin="0.05"))
	float WindupTime = 0.5f;

	/** 뛰어드는 점프의 수평 거리. 이만큼 날아가 착지할 때까지 닿지 않으면 빗나간 것이다. */
	UPROPERTY(EditAnywhere, Category="SilkTrap|SpiderMine", meta=(ClampMin="1"))
	float LungeDistance = 450.0f;

	/** 뛰어드는 점프의 최고 높이(시작 위치 기준). */
	UPROPERTY(EditAnywhere, Category="SilkTrap|SpiderMine", meta=(ClampMin="1"))
	float LungeHeight = 50.0f;

	/** 뛰어드는 점프의 중력 배수. 클수록 같은 거리·높이를 더 빠르게 뛴다. */
	UPROPERTY(EditAnywhere, Category="SilkTrap|SpiderMine", meta=(ClampMin="0.1"))
	float LungeGravityScale = 3.0f;

	/** 뛰어드는 중 플레이어 캡슐 반지름 + 이 값 안에 들어오면 몸에 닿은 것으로 보고 폭발한다. */
	UPROPERTY(EditAnywhere, Category="SilkTrap|SpiderMine", meta=(ClampMin="0"))
	float ContactRadius = 60.0f;

	/** 빗나가 착지한 뒤 다시 뛰어들 준비를 하기까지의 최소 시간. 도는 시간도 여기에 포함된다. 옆으로 피했을 때 도는 시간과 비슷하게 맞췄다. */
	UPROPERTY(EditAnywhere, Category="SilkTrap|SpiderMine", meta=(ClampMin="0"))
	float LungeRecoverTime = 0.6f;

	/** 빗나간 뒤 제자리에서 플레이어 쪽으로 도는 속도(도/초). */
	UPROPERTY(EditAnywhere, Category="SilkTrap|SpiderMine", meta=(ClampMin="1"))
	float TurnSpeed = 240.0f;

	/** 땅에서 튀어나오는 애니메이션(Anim_Bury_Step_3). 음수 재생 속도면 끝 프레임부터 역재생한다. */
	UPROPERTY(EditDefaultsOnly, Category="SilkTrap|Animation")
	TObjectPtr<UAnimSequence> UnburrowAnim;

	UPROPERTY(EditDefaultsOnly, Category="SilkTrap|Animation")
	float UnburrowPlayRate = 1.0f;

	UPROPERTY(EditDefaultsOnly, Category="SilkTrap|Animation")
	TObjectPtr<UAnimSequence> ChaseAnim;

	/** ChaseAnim에서 발이 미끄러지지 않는 이동 속도(cm/s). 재생 속도 = ChaseSpeed / 이 값. Anim_run 기준 약 185. */
	UPROPERTY(EditDefaultsOnly, Category="SilkTrap|Animation", meta=(ClampMin="1"))
	float ChaseAnimMoveSpeed = 185.0f;

	/** 뛰어들기 애니메이션(Anim_Attack_A). 준비 동안 0~WindupEndFrame, 뛰어들면서 LungeStartFrame~LungeEndFrame을 재생하고 그 자세를 유지한다. */
	UPROPERTY(EditDefaultsOnly, Category="SilkTrap|Animation")
	TObjectPtr<UAnimSequence> AttackAnim;

	UPROPERTY(EditDefaultsOnly, Category="SilkTrap|Animation", meta=(ClampMin="0"))
	int32 WindupEndFrame = 10;

	UPROPERTY(EditDefaultsOnly, Category="SilkTrap|Animation", meta=(ClampMin="0"))
	int32 LungeStartFrame = 11;

	UPROPERTY(EditDefaultsOnly, Category="SilkTrap|Animation", meta=(ClampMin="0"))
	int32 LungeEndFrame = 20;

	/** 빗나가 착지하면 AttackAnim을 이 프레임부터 끝까지 재생해 반동을 받고 서 있는 자세로 돌아온다. */
	UPROPERTY(EditDefaultsOnly, Category="SilkTrap|Animation", meta=(ClampMin="0"))
	int32 LandStartFrame = 21;

	/** 뛰어들면서 LungeStartFrame~LungeEndFrame을 재생하는 속도. */
	UPROPERTY(EditDefaultsOnly, Category="SilkTrap|Animation", meta=(ClampMin="0.05"))
	float LungePlayRate = 1.0f;

	/** 제자리에서 왼쪽/오른쪽으로 돌 때 반복 재생하는 애니메이션(Anim_turn_left_B / Anim_turn_right_B). 회전은 코드가 한다. */
	UPROPERTY(EditDefaultsOnly, Category="SilkTrap|Animation")
	TObjectPtr<UAnimSequence> TurnLeftAnim;

	UPROPERTY(EditDefaultsOnly, Category="SilkTrap|Animation")
	TObjectPtr<UAnimSequence> TurnRightAnim;

private:
	enum class EPhase : uint8 { Chase, Windup, Lunge, Turn, Knocked };

	void Unburrow();
	void StartChase();
	void StartWindup(const APawn* Player);
	void StartLunge();
	void PlayWarning();
	void StartTurn();
	void TickLunge(const APawn* Player);
	void TickTurn(float DeltaSeconds, const APawn* Player);
	/** 점프 동안 바꾼 중력·회전 설정을 되돌린다. */
	void EndLungeJump();
	float GetAttackFrameTime(int32 Frame) const;

	EPhase Phase = EPhase::Chase;
	FVector LungeDirection = FVector::ForwardVector;
	bool bLungePoseHeld = false;
	bool bLungeJumping = false;
	float TurnElapsed = 0.0f;
	float LandAnimTime = 0.0f;
	float DefaultGravityScale = 1.0f;
	FTimerHandle UnburrowTimer;
	FTimerHandle PhaseTimer;
	FTimerHandle WarningTimer;
};
