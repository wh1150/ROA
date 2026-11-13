#pragma once

#include "CoreMinimal.h"
#include "AbilitySystemInterface.h"
#include "GameFramework/Character.h"
#include "Combat/Damage/TerDamageable.h"
#include "TerSilkTrap.generated.h"

class UAbilitySystemComponent;
class UAIHurtboxComponent;
class UAnimSequence;
class UNiagaraSystem;

UENUM(BlueprintType)
enum class ETerSilkTrapState : uint8
{
	Buried,
	Unburrowing,
	Active,
	Airborne,
	Dead
};

/**
 * 실크트랩(지뢰형 거미 로봇) 공통 베이스. HP 없이 한 번 맞으면 반응하는 일회성 적이다.
 * 애니메이션은 ABP 없이 메시 단일 노드 재생으로 상태별 시퀀스를 직접 튼다.
 */
UCLASS(Abstract)
class TERENEMY_API ATerSilkTrap : public ACharacter, public IAbilitySystemInterface, public ITerDamageable
{
	GENERATED_BODY()

public:
	ATerSilkTrap(const FObjectInitializer& ObjectInitializer = FObjectInitializer::Get());

	virtual UAbilitySystemComponent* GetAbilitySystemComponent() const override;
	virtual bool ReceiveCombatHit(const FTerCombatHitRequest& Request) override;

	UFUNCTION(BlueprintPure, Category="SilkTrap")
	ETerSilkTrapState GetTrapState() const { return State; }

protected:
	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;

	/** 죽지 않은 동안 매 틱(매장 중에는 BuriedTickInterval 간격) 호출된다. Player는 없을 수 있다. */
	virtual void TickTrap(float DeltaSeconds, APawn* Player) {}
	/** 플레이어 공격에 맞았을 때. HitDirection은 공격자에서 지뢰 쪽 수평 방향. 처리했으면 true. */
	virtual bool HandleCombatHit(const FVector& HitDirection, AActor* Attacker) { return false; }

	/** 폭발이 플레이어에게 주는 데미지. 기본은 ExplosionDamage이고, 맞는 쪽 상태에 따라 바꾸려면 재정의한다. */
	virtual float GetPlayerExplosionDamage(const AActor* Victim) const { return ExplosionDamage; }

	void SetState(ETerSilkTrapState NewState);
	/** 바닥에 묻힌 상태: 이동·피격 판정 끄고, 감지만 느린 틱으로 돈다. */
	void EnterBuried();
	/** 묻힌 상태에서 깨어난다: 피격 판정과 매 틱 갱신을 켠다. */
	void LeaveBuried(ETerSilkTrapState NewState);
	void SetHurtboxEnabled(bool bEnabled);
	void SetBlocksCharacters(bool bBlock);

	void PlayAnim(UAnimSequence* Anim, bool bLoop, float PlayRate = 1.0f);
	APawn* GetTargetPlayer() const;
	/** 캡슐 전체 높이. 캡슐이 없으면 180. */
	static float GetCharacterHeight(const APawn* Pawn);
	void FaceTowards(const FVector& Location, float DeltaSeconds, float InterpSpeed);

	/** 폭발하고 사라진다. 다른 실크트랩은 절대 맞히지 않는다(연쇄 없음). AtLocation이 없으면 액터 위치에서 터진다. FXOverride가 있으면 ExplosionFX 대신 쓴다. */
	void Explode(bool bDamagePlayer, bool bDamageEnemies, const FVector* AtLocation = nullptr, UNiagaraSystem* FXOverride = nullptr);
	/** 폭발 없이 쓰러진다. */
	void Kill();

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="SilkTrap")
	TObjectPtr<UAbilitySystemComponent> AbilitySystem;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="SilkTrap")
	TObjectPtr<UAIHurtboxComponent> Hurtbox;

	UPROPERTY(EditDefaultsOnly, Category="SilkTrap|Animation")
	TObjectPtr<UAnimSequence> IdleAnim;

	/** 묻혀 있는 자세. 마지막 프레임을 유지한다. */
	UPROPERTY(EditDefaultsOnly, Category="SilkTrap|Animation")
	TObjectPtr<UAnimSequence> BuriedAnim;

	UPROPERTY(EditDefaultsOnly, Category="SilkTrap|Animation")
	TObjectPtr<UAnimSequence> DeathAnim;

	UPROPERTY(EditDefaultsOnly, Category="SilkTrap|Explosion")
	TObjectPtr<UNiagaraSystem> ExplosionFX;

	UPROPERTY(EditAnywhere, Category="SilkTrap|Explosion", meta=(ClampMin="0"))
	float ExplosionRadius = 250.0f;

	/** 플레이어가 받는 폭발 피해. */
	UPROPERTY(EditAnywhere, Category="SilkTrap|Explosion", meta=(ClampMin="0"))
	float ExplosionDamage = 60.0f;

	UPROPERTY(EditAnywhere, Category="SilkTrap|Explosion", meta=(ClampMin="0"))
	float ExplosionPoiseDamage = 30.0f;

	/** 다른 적(실크트랩 제외)이 받는 폭발 피해. 플레이어가 쳐낸 지뢰에만 쓰인다. */
	UPROPERTY(EditAnywhere, Category="SilkTrap|Explosion", meta=(ClampMin="0"))
	float EnemyExplosionDamage = 300.0f;

	UPROPERTY(EditAnywhere, Category="SilkTrap|Explosion")
	bool bExplosionCanBeGuarded = false;

	UPROPERTY(EditAnywhere, Category="SilkTrap|Explosion")
	FName ExplosionHitId = TEXT("SilkTrapExplosion");

	/** 폭발 없이 쓰러진 뒤 사라지기까지의 시간. */
	UPROPERTY(EditAnywhere, Category="SilkTrap", meta=(ClampMin="0.1"))
	float DeathLifeSpan = 3.0f;

	UPROPERTY(EditAnywhere, Category="SilkTrap", meta=(ClampMin="0"))
	float BuriedTickInterval = 0.1f;

	/** 마지막으로 이 지뢰를 친 액터. 쳐낸 지뢰 폭발의 피해 출처로 쓴다. */
	TWeakObjectPtr<AActor> LastAttacker;

private:
	void Shutdown();
	void DamageInRadius(const FVector& Location, bool bPlayerSide);

	ETerSilkTrapState State = ETerSilkTrapState::Active;
	/** 비교용. 수명은 애니메이션 UPROPERTY들이 잡고 있다. */
	const UAnimSequence* CurrentLoopAnim = nullptr;
};
