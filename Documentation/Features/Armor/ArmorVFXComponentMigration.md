# 장갑 VFX 컴포넌트·DA 이관

> 2026-11-03 표현 예산·파편 제작·사망 처리를 추가한 현재 구조는 [ArmorPresentationOptimization.md](ArmorPresentationOptimization.md)를 따른다. 아래 초기 이관 당시의 수명·반복 타이머 설명과 차이가 있다. 기존 배치 DA의 위치·회전·스케일은 보존했다.

## 현재 상태

2026-11-02 에디터에 새 클래스가 로드된 것을 확인한 뒤 dry run과 시험용 BP 검증을 거쳐 네 몬스터 BP의 이관을 완료했다. 공통 Effects DA와 네 배치 DA가 생성되었고, 기존 배치 72개를 보존했다. 살아 있는 몬스터의 `Show Damage While Intact`는 모두 False다. 이 작업에서 C++ 빌드/UBT/Live Coding은 실행하지 않았다.

현재 네 BP에서 72개 연출 배치(4몬스터 × 6부위 × 폭발·연기·스파크)를 `ArmorVFXMigrationSnapshot.json`으로 추출했다. 본 기준 좌표로 재구성했을 때 원래 월드 위치·회전·스케일이 보존되는 것을 확인했다. 이관 시에는 이 JSON을 맹목적으로 덮어쓰지 않고 BP의 최신 값을 다시 읽는다.

## 구조

- `UTerArmorVFXComponent`: 장갑 상태 이벤트 구독, 파괴 순간의 폭발, 손상 연기·스파크 시작/복구/종료, 테스트 표시, 종료 시 정리.
- `UTerArmorVFXEffects`: 네 몬스터가 공유하는 Niagara와 방출량·색상 파라미터.
- `UTerArmorVFXProfile`: 각 몬스터의 부위 ID, 부착 본/소켓, 폭발·연기·스파크별 위치·회전·크기.
- `UTerArmorVFXEditorLibrary`: 이관용 BP의 기존 VFX 노드·컴포넌트·테스트 변수만 제거하는 에디터 도구.

이관 후 생성되는 DA:

| 에셋 | 사용 대상 |
|---|---|
| `DA_WalkerArmorVFX_Effects` | 네 몬스터 공통 연출 |
| `DA_WalkerArmorVFX_Sword_A` | 소드 A 배치 |
| `DA_WalkerArmorVFX_Sword_B` | 소드 B 배치 |
| `DA_WalkerArmorVFX_Spear_A` | 스피어 A 배치 |
| `DA_WalkerArmorVFX_Spear_B` | 스피어 B 배치 |

위치는 `/Game/Ter/VFX/Enemy/ArmoredWalker/`이다. 연기·스파크의 배치는 소드/스피어끼리 같지만, 기존 순간 폭발 위치와 크기에 차이가 있어 배치 DA를 각각 보존한다. 모든 배치 DA는 동일한 Effects DA를 참조한다. 스파크의 0.2초 방출/0.5~1.2초 시작 주기는 기존 몬스터용 Niagara에 유지된다.

런타임 Tick, 반복 타이머, 동기 에셋 로드는 추가하지 않는다. 손상 연출은 필요한 부위에서만 생성하고, 복구 시 Deactivate 후 재사용하며, 액터 종료 시 파괴한다. 첫 상태 동기화에서는 이미 파괴된 부위의 연기·스파크만 복원하고 과거 폭발을 다시 재생하지 않는다. 테스트 표시를 켜도 장갑 수치/외장을 바꾸거나 순간 폭발을 발생시키지 않는다.

## 이관 완료 후 편집

이관은 완료됐으며, 커밋 정리 시 작업용 Python 파일은 삭제했다. 게임 실행이나 이후 DA 편집에 Python은 필요하지 않다. 이관 전 BP 백업은 `Saved/CodexBackups/ArmorVFXComponentMigration_날짜/`에 있다.

완료 후 몬스터 BP의 `ArmorVFX → Profile`에서 배치 DA를 선택하고, DA의 `Parts → 각 부위 → Smoke/Sparks/Break → Offset`으로 위치·회전·크기를 편집한다. 공통 방출량·색상·Niagara 교체는 Effects DA에서 한다. 테스트 표시는 `ArmorVFX → Show Damage While Intact`로 옮긴다. 기존 순간 폭발 미리보기 컴포넌트는 에디터 전용으로 남기고 Construction Script에서 배치 DA를 읽는다. DA 수정 후 BP를 다시 구성하거나 `Refresh Editor Preview`를 실행한다.

## 남은 검증

네 BP와 다섯 DA의 에디터 에셋 검증은 오류·경고 없이 통과했다. 실제 공격에 따른 부위파괴·복구·제거의 전체 PIE 검증은 남아 있다. 사망 시험에서는 공통 컴포넌트의 테스트 표시를 사망 이벤트에서 켜는 연결을 확인했다.
