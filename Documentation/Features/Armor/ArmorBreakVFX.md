# 장갑 파괴 이펙트

> 현재 설정은 `ArmorVFX` 컴포넌트와 DA로 이관됐다. 위치·회전·크기는 각 `DA_WalkerArmorVFX_*`의 Parts에서 편집하고, 테스트 표시는 `ArmorVFX → Show Damage While Intact`를 사용한다. 자세한 현재 구조는 [ArmorVFXComponentMigration.md](ArmorVFXComponentMigration.md)를 참고한다. 아래의 기존 화살표/자식 Niagara 편집 절차와 `ArmorDamageVFXTestEnabled`는 이관 전 기록이다. 폭발 미리보기 컴포넌트는 남아 있지만 배치 DA에서 값을 읽는다.

소드·스피어 A/B의 부위별 장갑이 0이 될 때 `NS_Crunch_MissileImpact`를 생성한다. 기존 `Armor.OnArmorEntryChanged` 이벤트를 사용하며 초기화·회복 시에는 생성하지 않는다. 추가 Tick은 없다.

각 몬스터 BP의 컴포넌트 트리에서 다음 화살표 컴포넌트를 선택해 Transform을 편집한다.

- `ArmorBreakVFX_Head`
- `ArmorBreakVFX_Body`
- `ArmorBreakVFX_Left_Arm` / `ArmorBreakVFX_Right_Arm`
- `ArmorBreakVFX_Left_Leg` / `ArmorBreakVFX_Right_Leg`

**Rotation**과 **Scale**을 조절하면 해당 부위의 폭발에 적용된다. 기본 Scale은 `(1, 1, 1)`이며 비균일 스케일도 지원한다. Location으로 생성 위치도 보정할 수 있다. 각 컴포넌트는 해당 부위 HurtBox 아래에 있어 본의 움직임을 따라간다. Transform 값은 부모 HurtBox 기준이다.

파괴 순간의 월드 위치·회전·스케일로 Niagara를 생성하므로, 생성된 폭발은 몬스터가 움직여도 함께 따라가지 않는다. 위치용 화살표는 게임에서 표시하지 않는다. 실제 Niagara 시스템은 `/Game/Ter/VFX/Boss_Crunch/Missile/NS_Crunch_MissileImpact`다.

머리·몸통·양팔·양다리의 생성 이벤트, 정상 장갑 값에서 미생성, 회전과 비균일 스케일 전달을 네 BP의 시험용 액터에서 검증했다. 실제 PIE 공격으로 파괴하는 장면의 시각 검증은 별도다.

## BP 뷰포트 미리보기

각 `ArmorBreakVFX_부위명` 아래의 `ArmorBreakPreview_부위명` Niagara 컴포넌트가 폭발의 0.15초 시점을 고정해 표시한다. 기본으로 몸통만 Visible을 켜두었다. 다른 부위는 해당 Preview 컴포넌트의 Rendering → Visible을 켜서 확인한다. 뷰포트의 실시간 표시를 켜야 시뮬레이션이 갱신된다.

실제 생성 위치·회전·크기를 맞출 때는 **부모 `ArmorBreakVFX_부위명`의 Transform**을 조절한다. Preview 자식의 Transform은 기본값을 유지한다. 미리보기는 외장 메시의 파괴나 파편 이동을 시뮬레이션하지 않는다.

Preview는 Editor Only이고 Auto Activate를 꺼두었다. Construction Script는 GameInstance가 없는 에디터 월드에서만 미리보기를 초기화한다. 게임에서는 기존 부위 파괴 이벤트가 별도로 Niagara를 생성한다. 네 BP의 컴파일·에셋 검증과 에디터 시험 액터의 6부위 설정을 확인했고, BP 뷰포트에서 표시도 확인했다. 이 변경 후 PIE는 실행하지 않았다.

## 파괴 후 잔류 장갑의 연기·스파크

크런치의 `DA_CrunchDamageVFX`에서 HP 35% 단계가 사용하는 연기·스파크 시스템을 다음 몬스터 전용 에셋으로 복제했다. 네 몬스터 BP가 같은 두 복사본을 공유한다. 원본 시스템과 크런치 프로필은 수정하지 않는다.

- `/Game/Ter/VFX/Enemy/ArmoredWalker/Damage/NS_WalkerArmorDamage_Smoke`
- `/Game/Ter/VFX/Enemy/ArmoredWalker/Damage/NS_WalkerArmorDamage_Sparks`

머리·몸통·양팔·양다리의 `ArmorDamageVFX_부위명` 화살표는 현재 잔류 장갑의 삼각형 표면에 위치하며 해당 파츠의 본을 따라간다. Transform을 조절해 발생 위치·회전·전체 크기를 보정한다. 그 아래 `ArmorDamageSmoke_부위명`, `ArmorDamageSparks_부위명`에서 **Transform → Rotation**으로 연기와 스파크의 회전을 각각 지정하고 개별 크기와 `User.SpawnRate`도 조절할 수 있다. 두 시스템 모두 초기 속도가 Local 좌표계를 사용하므로 이 회전은 실제 분출 방향에도 반영된다. 초기값은 연기 Scale 0.6 / SpawnRate 14, 스파크 Scale 0.42 / SpawnRate 40이다.

공유 스파크 복사본의 Emitter State는 Infinite / Loop Duration 0.2초 / Loop Delay Random Range Float 0.3~1.0초를 사용한다. 즉 방출 시작 간격이 매번 0.5~1.2초이고, 각 방출은 0.2초 동안이다. 이미 생성된 입자는 원래 수명이 끝날 때까지 잔광을 남길 수 있다. 액터나 BP에 반복 타이머는 추가하지 않는다.

수동 Niagara 시뮬레이션 15초에서 방출 16회, 각 방출 0.2초와 시작 간격 0.533~1.158초를 입자 Age 캐시로 확인했다. 연기·스파크 컴포넌트의 Pitch를 0도에서 90도로 바꿨을 때 입자 평균 속도의 주축이 Z에서 X로 바뀌는 것도 확인했다. 이 확인은 별도 시험 컴포넌트를 사용하며 배치된 몬스터의 Transform을 수정하지 않는다.

처음에는 비활성이고, 해당 부위의 CurrentArmor가 0 이하이며 MaxArmor가 양수일 때만 둘을 활성화한다. 장갑 초기화·복구 시에는 Deactivate하여 기존 입자가 잦아들며 종료된다. 액터 제거 시 컴포넌트도 함께 정리된다. 이벤트 기반이며 별도의 상태 확인 Tick이나 타이머는 추가하지 않는다. 기존 순간 폭발 및 미리보기와 독립적인 컴포넌트다.

네 BP의 24부위 조합에 대해 초기 비활성, 부위별 활성화·복구 후 종료, 잘못된 부위/MaxArmor 0 무시, 복사본 공유와 본 부착을 에디터 시험 액터에서 검증했다. 실제 공격으로 파괴하는 PIE 장면은 별도 확인이 필요하다.

### 임시 테스트: 장갑 파괴 전에도 표시

현재 네 BP의 `Armor|VFX|Test → Armor Damage VFX Test Enabled` (`ArmorDamageVFXTestEnabled`)는 꺼두었다. 테스트 맵의 소드 A/B 두 배치 액터에 남아 있던 True 인스턴스 값도 False로 바꾸고 저장했다. 게임 시작 시에는 연기·스파크를 활성화하지 않고, 실제 해당 부위가 파괴될 때 표시한다. 테스트가 필요하면 이 옵션을 켜서 장갑을 파괴하지 않고 미리 볼 수 있다.

파괴 후에만 표시하는 원래 동작으로 돌아가려면 이 옵션을 끄고 게임을 다시 시작한다. 실행 중 바꾸면 다음 장갑 상태 변경·복구 이벤트 때 반영된다. 테스트용 추가 Tick이나 타이머는 없다. 네 BP 모두 실제 `RestoreArmor` 초기화 경로에서 정상 장갑과 12개 연출 활성화, 옵션을 끈 뒤 복구 시 종료 및 머리 파괴 시 머리 연출만 활성화되는 것을 검증했다. PIE는 실행하지 않았다.
