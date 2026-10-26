# 장비 어빌리티 수명 관리

## 소유권과 부여

- 장착 상태와 장비 인스턴스, ASC는 PlayerState에 유지된다. 캐릭터는 ASC의 Avatar다.
- 버스트 모듈의 `GrantedAbility`는 장착 커밋 시 장비 매니저가 부여한다. SourceObject는 해당 `UTerEquipmentInstance`이며 슬롯별 핸들을 보관한다.
- 일반 장비·세트의 `PassiveAbilities`는 기존 `UTerEquipmentEffectRuntime`이 부여·회수한다. 버스트 모듈 부여 경로와 구분한다.
- 해제·교체 시 소유한 핸들로 취소하고 회수한다. 동일 클래스라도 서로 다른 장착 슬롯의 GA는 별개다.

## 캐릭터 초기화

`ATerCharacter::InitializeAbilitySystem()`은 ASC 아바타 연결과 전투 컴포넌트 초기화 후 `UTerEquipmentManagerComponent::InitializeEquipmentForAvatar(this)`를 호출한다.

1. 전달된 캐릭터가 ASC의 현재 아바타인지 확인한다.
2. 기존 장비의 무기 표시를 재적용한다.
3. 캐릭터의 EquipmentActorComponent를 연결하고 필요한 장비 액터를 동기화한다.
4. 서버에서 기존 장비 패시브 GA 중 비활성 Spec만 활성화한다. SourceObject가 현재 장착 인스턴스 또는 이 매니저에 등록된 활성 효과 런타임인 경우만 처리한다.

부모 `EquipmentPassive`의 `OnGiveAbility`·`OnAvatarSet` 자동 활성화는 유지한다. 최종 초기화는 이전 사망 태그 정리 전에 거절됐던 비활성 GA도 다시 활성화할 수 있게 한다. 사망 태그 등 기존 발동 조건을 우회하지 않는다.

## 중복 방지

- 캐릭터 초기화는 `GiveAbility`, 장비 효과 재적용, 장비 해제·재장착을 하지 않는다. 사라진 Spec을 새로 부여하는 복구 기능도 아니다.
- 활성 Spec과 회수 예정 Spec은 건너뛰며, 활성화 직전에 핸들과 장착 소유권을 다시 확인한다.
- 장비 액터는 태그별 기존 유효 액터를 재사용하고 없는 경우만 생성한다. 캐릭터 BeginPlay 전에는 생성을 보류하고 컴포넌트 BeginPlay에서 동기화한다.
- 같은 초기화를 반복해도 GA Spec이나 장비 효과를 추가하지 않는다. 무기 표시는 기존 재적용 동작을 따른다.

## 범위와 확인 항목

부활·체력 복구·재스폰·레벨 재시작 자체는 이 기능에 포함하지 않는다. PlayerState/ASC까지 새로 생성되면 기존 세이브 장착 복원 경로에서 새 ASC에 부여한다.

- 장착 후 초기화 반복: Spec 수와 장비 효과가 증가하지 않고 협공 액터는 태그당 하나인지 확인.
- 동일 PlayerState의 새 캐릭터: 기존 Spec 핸들을 유지하면서 장비 표시·액터·패시브 실행이 새 아바타에 연결되는지 확인.
- 해제·교체 후 초기화: 이전 장비의 GA가 재활성화되지 않는지 확인.
- 협공: 버스트 종료·취소는 추가 요청만 중단하며, 진행 중 연출은 액터가 자연스럽게 마무리한다.
