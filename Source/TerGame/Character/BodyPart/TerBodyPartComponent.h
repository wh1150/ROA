#pragma once

#include "Components/ActorComponent.h"
#include "TerBodyPartComponent.generated.h"

class USkeletalMeshComponent;
class UTerBodyPartDefinition;
struct FStreamableHandle;

USTRUCT(BlueprintType)
struct FTerBodyPartSlot
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="BodyPart")
	FName Slot;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="BodyPart")
	TSoftObjectPtr<UTerBodyPartDefinition> Definition;

	bool operator==(const FTerBodyPartSlot& Other) const { return Slot == Other.Slot && Definition == Other.Definition; }
};

/**
 * 시각 파츠(꼬리 등)를 슬롯별로 몸 메시에 붙이고 뗀다. 서버가 Parts를 바꾸면 클라이언트는 OnRep에서, 서버는 직접 같은 비교를 돈다.
 * 정의는 비동기로 로드한 뒤 장착한다. 데디케이티드 서버는 배열만 갖고 메시 컴포넌트를 만들지 않는다. 자세와 물리는 복제하지 않는다.
 */
UCLASS(ClassGroup=(Ter), meta=(BlueprintSpawnableComponent))
class TERGAME_API UTerBodyPartComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UTerBodyPartComponent();

	// 슬롯에 정의를 장착(같은 슬롯이면 교체). 서버에서만.
	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category="Ter|BodyPart")
	void SetPart(FName Slot, TSoftObjectPtr<UTerBodyPartDefinition> Definition);

	// 슬롯을 비운다(컴포넌트 파괴). 서버에서만.
	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category="Ter|BodyPart")
	void ClearPart(FName Slot);

	// 장착된 파츠의 메시 컴포넌트(로딩 중이거나 없으면 null).
	UFUNCTION(BlueprintPure, Category="Ter|BodyPart")
	USkeletalMeshComponent* GetPartComponent(FName Slot) const;

	// 슬롯에 지금 지정된 정의(로딩 중이어도 지정돼 있으면 돌려줌, 비었으면 null).
	TSoftObjectPtr<UTerBodyPartDefinition> GetPartDefinition(FName Slot) const;

	// BeginPlay에 서버가 장착할 기본 파츠.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="BodyPart")
	TArray<FTerBodyPartSlot> DefaultParts;

	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
	UFUNCTION()
	void OnRep_Parts();

	// Parts와 장착 상태를 비교해 떼고 붙인다(서버는 Parts를 바꾼 뒤 직접, 클라이언트는 OnRep에서).
	void ApplyParts();
	void RequestEquip(const FTerBodyPartSlot& Part);
	void Equip(const FTerBodyPartSlot& Part);
	void Unequip(FName Slot);
	bool IsDesired(const FTerBodyPartSlot& Part) const;
	USkeletalMeshComponent* FindBodyMesh(const UTerBodyPartDefinition* Definition) const;

	UPROPERTY(ReplicatedUsing=OnRep_Parts)
	TArray<FTerBodyPartSlot> Parts;

	UPROPERTY(Transient)
	TMap<FName, TObjectPtr<USkeletalMeshComponent>> Spawned;

	TMap<FName, TSoftObjectPtr<UTerBodyPartDefinition>> SpawnedDefinitions;
	TMap<FName, TSharedPtr<FStreamableHandle>> Pending;
	TMap<FName, TSoftObjectPtr<UTerBodyPartDefinition>> PendingDefinitions;
	bool bStarted = false;
};
