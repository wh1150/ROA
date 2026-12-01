#pragma once

#include "Components/ActorComponent.h"
#include "TerBodyPartComponent.generated.h"

class ATerWingActor;
class USkeletalMeshComponent;
class UStaticMeshComponent;
class UTerBodyPartDefinition;
struct FStreamableHandle;

// 외형 스태틱 포인트(슬롯 이름 = Ter.Item.Equipment.Slot.Static.<Point>의 <Point>) -> 붙일 몸 뼈.
// 좌우가 있는 포인트도 한 칸이며 지금은 왼쪽 뼈를 쓴다(양쪽 스태틱 아이템은 이후 확장).
USTRUCT(BlueprintType)
struct FTerBodyPartPoint
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="BodyPart")
	FName Slot;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="BodyPart")
	FName Bone;
};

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

	// 슬롯의 지금 메시를 실제로 만든 정의(교체 로딩 중이면 이전 것, 비었으면 null).
	TSoftObjectPtr<UTerBodyPartDefinition> GetSpawnedPartDefinition(FName Slot) const;

	// 장착된 스태틱 파츠의 메시 컴포넌트(로딩 중이거나 없으면 null).
	UFUNCTION(BlueprintPure, Category="Ter|BodyPart")
	UStaticMeshComponent* GetStaticPartComponent(FName Slot) const;

	// BeginPlay에 서버가 장착할 기본 파츠.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="BodyPart")
	TArray<FTerBodyPartSlot> DefaultParts;

	// 외형 스태틱 포인트의 몸 뼈. 스태틱 메시 파츠가 이 슬롯에 오면 이 뼈에 붙는다.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="BodyPart")
	TArray<FTerBodyPartPoint> Points;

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
	// 스켈레탈(Spawned)이나 스태틱(SpawnedStatic) 어느 쪽이든 이 슬롯에 컴포넌트가 있는지.
	bool IsSpawned(FName Slot) const;
	USkeletalMeshComponent* FindBodyMesh(const UTerBodyPartDefinition* Definition) const;
	FName FindPointBone(FName Slot) const;
	void EquipStatic(const FTerBodyPartSlot& Part, const UTerBodyPartDefinition* Def, USkeletalMeshComponent* Body);

	UPROPERTY(ReplicatedUsing=OnRep_Parts)
	TArray<FTerBodyPartSlot> Parts;

	UPROPERTY(Transient)
	TMap<FName, TObjectPtr<USkeletalMeshComponent>> Spawned;

	UPROPERTY(Transient)
	TMap<FName, TObjectPtr<ATerWingActor>> SpawnedWings;

	UPROPERTY(Transient)
	TMap<FName, TObjectPtr<UStaticMeshComponent>> SpawnedStatic;

	TMap<FName, TSoftObjectPtr<UTerBodyPartDefinition>> SpawnedDefinitions;
	TMap<FName, TSharedPtr<FStreamableHandle>> Pending;
	TMap<FName, TSoftObjectPtr<UTerBodyPartDefinition>> PendingDefinitions;
	bool bStarted = false;
};
