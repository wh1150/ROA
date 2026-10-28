# 검기 Blueprint 설정

검흔 복사본의 `Shake` 이미터는 비활성화했다. `MI_SwordWaveScar_Barbar`의 `Emissive Color`와 `NS_SwordWaveScar_BarbarEffects`의 `User.MainColor`는 선형 HDR 색상 `(0.5, 10, 25, 1)`로 맞춰 내부 발광·불꽃을 검기와 비슷한 하늘색/푸른색으로 변경했다. 바바 원본은 수정하지 않았다.

PIE에서 복사본을 직접 생성해 푸른 발광·불꽃을 확인했다. SimCache에서 앞뒤 불꽃은 `(0.5, 10, 25)`, Lava 파티클은 `(0.25, 5, 12.5)`로 적용됐고 Shake는 활성 이미터 목록에 없었다. Niagara 검증은 오류 0개이며 기존 비활성 Debris Sprite의 재질 누락 경고 1개가 남는다. 결과는 `Saved/Automation/SwordWaveScarBlue/validation.json`에 있다. 실제 몽타주에서 전체 검흔 생성 경로는 이번 색상 변경에서 재검증하지 않았다.

## 바바 NumPad 0 검흔 복사본

원본 `Showcase_BarBar` 레벨의 `NumPadZero`는 `BP_BarBar_Skill_SlashHeavyProj`를 생성한다. 이 BP의 검흔 Niagara는 `NS_Decal_Crack_Ground_Projectile`이며, 추가 연출은 생성된 `BP_BarBar_Projectile`의 `NS_Projectile_Ground`가 담당한다. 원본 데칼·추가 효과가 함께 나타나는 것을 바바 PIE에서 확인했다.

프로젝트의 `/Game/Ter/Player/Combat/SwordWave/Decals` 아래에 다음 복사본을 연결했다.

- `MI_SwordWaveScar_Barbar`: 원본 `MI_Decal_crack_long_02`의 스칼라·벡터·텍스처 오버라이드를 그대로 복사했다. 부모는 기존 `M_SwordWaveScar`로 연결해 회전된 바닥/벽 POM 보정과 Brush 생성·소멸 제어를 유지한다.
- `NS_SwordWaveScar_BarbarEffects`: 원본 `NS_Projectile_Ground`의 12개 이미터와 렌더러 설정을 복사했다. 불꽃·화염/용암·연기·돌 파편 등의 원본 표현을 유지한다. 텍스처·메시·보조 재질은 원본 리소스를 공유하며 수정하지 않는다.
- `BP_SwordWaveScar_Slash_Large`: 기존 Large의 폭 400cm, 길이 배율 15, 유지 5초, 접촉 간격 40cm, 검흔 생성 간격 400cm를 이전했다. 재질은 새 MI를 사용하며 현재 `BP_SwordWave_Slash_Small/Medium/Large` 3종의 `ScarClass`가 이 BP를 공유한다. Notify의 `Leave Scars` 선택은 그대로 유지한다.

검흔 BP의 `Scar Effect`는 새 Niagara 복사본을 기본값으로 사용한다. 해당 설정이 네이티브 코드에 추가됐으므로 새 C++ 반영·에디터 재시작 후 표시된다. 초기 로드는 검흔 설정 클래스와 함께 이루어지며 접촉 쿼리에서 동기 로딩하지 않는다. 추가 효과는 검흔이 그려지는 경계를 따라 표면 진행 방향으로 이동한다. 폭은 현재 원본 기준 400cm에 대한 비율로 컴포넌트 크기에 반영한다. 접촉이 끊기거나 그리기가 완료되면 새 입자 생성을 중지하고, 검흔의 전체 수명이 끝나면 잔여 컴포넌트도 제거한다. 임시 효과는 별도 Actor 없이 생성하며 만료 타이머가 재사용된 컴포넌트에 영향을 주지 않도록 풀링하지 않는다.

기존 `ScarWidth`, `ScarLengthScale`, `ScarSampleDistance`, `ScarSpawnDistance` 계산과 `그리기 시간=길이/표면 진행 속도`, `지우기 시간=동일`, `전체 수명=그리기+유지+지우기` 계산은 유지했다. 접촉 중단 시 BrushDrawLimit과 표면 소유자 보존도 유지한다. 복사본은 기존 `Leave Scars` 체크가 켜진 검기에서만 생성한다.

검증: BP 생성·수치 이전·Large 연결 및 새 MI 오버라이드 보존을 확인했다. 복사본의 재질/효과를 직접 구성한 바바 PIE 테스트에서 800cm/1500cm/s 기준 그리기·지우기 각각 0.5333초, 유지 5초, 전체 6.0667초를 전달했다. SimCache에서 전후 불꽃 각각 18개, 용암 파편 2+1개, 연기 좌우 각각 5개, 돌 파편 3개 등을 확인하고 임시 객체 정리와 PIE 종료를 확인했다. 복사본 Niagara 구조 검사 오류는 0이며, 원본에 남은 이전 Sprite Renderer의 재질 경고 1개는 이번에 수정하지 않았다. 결과는 `Saved/Automation/SwordWaveScarBarbar/validation.json`에 있다.

이번에는 프로젝트 빌드를 실행하지 않았다. 위 테스트는 복사본의 조합 검증이며 새 C++를 통한 실제 몽타주 공격·벽/경사면·접촉 중단·반복 생성·최종 네트워크/패키징 검증은 남아 있다. 원본 ARPGVFX 에셋과 쇼케이스 맵은 저장/변경하지 않았다. 분석 중 미리 불러온 맵의 Python 참조를 유지한 채 맵을 전환해 월드 GC 오류로 에디터가 한 번 종료됐고, 바바 맵을 직접 여는 방식으로 재시작했다.

## Notify 검흔 선택과 검흔 BP

검흔 생성 여부는 Notify의 **Leave Scars**로 선택한다. 켜면 검기 BP의 **Scar Class**에 지정한 검흔 BP 설정을 사용하고, 끄면 검흔 접촉 쿼리도 실행하지 않는다. 종류 태그와 독립적인 옵션이므로 새 Notify에서는 Large 베기를 고르더라도 직접 체크해야 한다. 기존 형식의 Notify는 로드 시 Large 베기만 체크된 상태로 이전한다. 애니메이션 편집기 미리보기는 검흔을 생성하지 않는다.

검기 BP에는 검흔용 `Scar Class` 선택만 남긴다. 재질·폭·길이 배율·유지 시간·샘플/생성 간격은 `Sword Wave Scar (UTerSwordWaveScarDefinition)`를 부모로 만든 검흔 BP의 Class Defaults에서 수정한다. 이 BP는 설정만 제공하며 별도의 Actor를 생성하거나 Tick하지 않는다. 검흔 BP의 클래스/CDO 참조를 사용하므로 발사 시 동기 로딩을 추가하지 않는다. 검흔 BP의 재질이 비어 있으면 검흔을 생성하지 않는다.

### 기존 Large 설정 이전

1. 새 네이티브 코드 반영 후 에디터를 재시작한다. 이번 작업에서는 프로젝트 빌드·Blueprint 컴파일을 실행하지 않았다.
2. Python에서 `Scripts/Editor/MigrateSwordWaveScarDefinitions.py`를 실행하면 기본 dry run이다. `migrate(apply=True)`를 호출하면 현재 검흔 재질이 지정된 검기 BP만 대상으로 원본 파일을 백업하고 검흔 BP를 생성·설정·연결한다. 기존 대상 검흔 BP가 있으면 덮어쓰지 않고 중단한다.
3. 현재 dry run 대상은 `BP_SwordWave_Slash_Large` 하나이며, `Decals/BP_SwordWaveScar_Slash_Large` 생성 계획을 확인했다. 기존 재질 `MI_Decal_crack_long_02`, 폭 400cm, 길이 배율 15, 유지 5초, 접촉 샘플 간격 40cm, 생성 간격 400cm를 그대로 옮긴다. 나머지 5개 검기의 숨겨진 기존 수치는 수정하지 않는다. 다른 검기에서도 검흔이 필요하면 해당 검기 BP에 원하는 `Scar Class`를 연결하고 해당 Notify의 `Leave Scars`를 켠다.
4. 연결 후 검흔 BP 수치와 Notify 체크를 확인한다. 검흔 클래스를 다시 비우면 기존 숨겨진 재질이 되살아나지 않도록 처리했다.

이전 전 6개 검기 BP 기본값을 `Saved/Automation/SwordWaveScarNotify/before.json`에 기록했으며 당시 편집 맵에 배치된 검기 인스턴스는 없었다. 기존 저장값을 보존하기 위해 예전 검흔 필드는 숨긴 채 유지한다. 아직 `Scar Class`가 연결되지 않은 이전 BP는 기존 재질·수치를 읽어 동작하고, 이전 스크립트로 연결하면 그 BP의 숨겨진 재질을 비운다. 바바 복사본 작업에서 기존 네이티브 클래스가 반영된 것을 확인하고 실제 Large BP 이전·생성·연결을 완료했다. 비공개 이전용 필드를 Python의 일반 getter로 읽을 수 없어 이전 스크립트는 NarshaMCP의 속성 조회/설정 API를 사용하도록 수정했다. 재실행 시 이미 연결된 BP는 건너뛴다. 추가 Niagara 호출을 포함한 최신 C++의 빌드와 실제 공격 검증은 별도다.

## 검기 종류 태그

Notify의 `Thrust`와 `Strength` 대신 **Sword Wave Tag** 한 개로 종류를 선택한다. 태그 선택기는 `Ter.Combat.SwordWave` 하위로 제한한다.

| 종류 | 소 | 중 | 대 |
|---|---|---|---|
| 베기 | `Ter.Combat.SwordWave.Slash.Small` | `Ter.Combat.SwordWave.Slash.Medium` | `Ter.Combat.SwordWave.Slash.Large` |
| 찌르기 | `Ter.Combat.SwordWave.Thrust.Small` | `Ter.Combat.SwordWave.Thrust.Medium` | `Ter.Combat.SwordWave.Thrust.Large` |

신규 Notify의 기본값은 베기·중이다. 6개 말단 태그만 BP에 매핑하며, `None`이나 상위 태그를 선택하면 발사·미리보기를 하지 않는다. 모듈 DA의 기존 BP 6칸과 비동기 프리로드는 유지하며 게임 발사와 에디터 미리보기가 같은 태그 매핑을 사용한다.

기존 몽타주는 저장된 `bThrust`·`Strength`를 읽어 커스텀 버전 기반으로 로드 시 태그로 자동 이전한다. 이전용 필드는 원래 이름으로 남기되 편집 항목에서는 숨겼다. 이미 태그 형식으로 저장된 에셋은 다시 변환하지 않으므로 명시적으로 비운 태그도 유지한다. 새 C++ 반영·에디터 재시작 후 몽타주를 다시 열고 선택값을 확인한 뒤 저장한다. 이번 작업에서는 프로젝트 빌드·Blueprint 컴파일·몽타주 재저장을 실행하지 않았다. 이전 전 10개 몽타주 19개 Notify의 종류·각도·오프셋 조회는 `Saved/Automation/SwordWaveTags/before.json`에 보관했다. 이전 코드와 6개 매핑은 정적으로 확인했으며 실제 역직렬화·재저장·발사 검증은 남아 있다.

## 몽타주에서 검기 미리보기

`Ter Sword Wave` Notify는 애니메이션 에디터의 `EditorPreview` 월드에서 검기 BP를 직접 미리보기로 생성한다. 모듈 장착이나 GA가 필요하지 않으며 실제 게임의 모듈·슬롯 검사는 그대로 유지한다. 미리보기는 BP의 외형·크기·속도·거리를 사용해 이동하고 연기 잔류 후 제거되지만, 피해·벽 충돌 쿼리·표면 흉터는 실행하지 않는다.

1. 새 네이티브 코드를 반영하고 에디터를 재시작한 뒤 몽타주를 연다. 이번 작업에서는 프로젝트 빌드·Live Coding·Blueprint 컴파일을 실행하지 않았다.
2. 검기 Notify를 선택하고 고급 항목 **Should Fire in Editor**를 켠다. 새 Notify의 기본값은 켜짐이지만 기존 저장값이 꺼져 있으면 직접 켜야 한다. 몽타주 미리보기에서 Notify 재생도 허용해야 한다.
3. **Sword Wave → Preview → Preview Module**은 기본 `DA_SwordWaveModule`을 사용한다. 다른 모듈 설정을 보고 싶으면 이 미리보기용 참조만 바꾼다. 선택한 종류·세기의 BP가 비어 있으면 표시하지 않는다.
4. Notify 이전부터 재생하면서 `SpawnOffset`, `RotationOffset`, `SwordWaveTag`를 조절하고 다시 재생해 확인한다. 일시정지 중 이미 생성된 검기에 대한 실시간 갱신이나 타임라인 스크럽에 맞춘 역재생은 지원하지 않는다.

기본 `Preview Origin Offset=(0,0,88)`, `Preview Facing Yaw Offset=90`은 현재 `BP_PlayerCharacter`와 `BP_PlayerCharacter_SchoolGirl`의 메시 상대 위치 `(0,0,-88)`·Yaw `-90`을 보정한다. 다른 리그의 미리보기는 이 에디터 전용 보정값을 맞춘다. 실제 공격에 적용할 위치·각도는 기존 `SpawnOffset`·`RotationOffset`에 입력한다. 미리보기 에셋 로드는 에디터 전용 동기 로딩이며, 게임 발사 경로의 비동기 프리로드는 변경하지 않았다.

검증은 현재 BP 기본값·몽타주 Notify 옵션 조회, 엔진의 Persona 월드 Tick/수명 타이머 구현 확인, C++ 분기 및 `git diff --check`까지다. 변경된 네이티브 코드의 컴파일과 몽타주에서 실제 생성·이동·정리, 게임 회귀 확인은 수행하지 않았다.

## 버스트 강화 모듈 장착

검기는 이제 **검기 모듈을 장착한 버스트의 Notify에서만** 발사한다. 평타, 모듈이 없는 버스트, 협공 등 다른 모듈을 장착한 버스트에서는 같은 Notify가 있어도 발사하지 않는다.

협공과 같은 장비 패시브 GA 경로를 사용한다.

```text
번호 BurstModule 슬롯에 아이템 장착
  → BurstSlotUpgradeModule 프래그먼트의 TerSwordWaveModuleData
  → GrantedAbility: TerGameplayAbility_SwordWave 부여·활성화
버스트 실행 → 공격 시작 시 모듈 확정
  → Ter Sword Wave Notify → Ter.Player.Event.Attack.SwordWave
  → 검기 GA가 장착 슬롯 번호·모듈 일치 확인
  → 검기 GA가 모듈에서 검기 BP를 선택하고 직접 생성
아이템 해제·교체 → 기존 EquipmentManager가 해당 GA 제거
```

요청 이벤트의 `Instigator`는 공격 캐릭터, `EventMagnitude`는 버스트 번호, `OptionalObject`는 읽기 전용 Notify 설정, `OptionalObject2`는 공격 시작 시 확정한 모듈이다. 같은 모듈 DA를 여러 슬롯에서 사용해도 번호가 일치하는 GA 하나만 처리한다. Notify에 실행 상태를 저장하거나 매번 슬롯을 검색하지 않는다.

버스트 본 동작과 후속타에서 기존 검기 Notify의 타이밍·세기·찌르기 여부·회전·위치 설정을 그대로 사용한다. 후속타에 Notify가 없으면 검기도 나가지 않는다. 이미 발사한 검기는 공격 취소나 모듈 해제 후에도 기존 수명·충돌 규칙으로 마무리된다. 검기 대미지는 기존 검기 BP의 `Damage`를 사용하며, 이번 변경은 버스트의 수치 배율을 검기에 추가 적용하지 않는다.

### 에디터 연결 순서

새 C++ 클래스를 포함한 일반 빌드와 에디터 재시작 후 설정한다. 이번 작업에서는 빌드·Live Coding·Blueprint 컴파일을 실행하지 않았다.

1. Data Asset을 만들고 클래스는 **Sword Wave Module (`UTerSwordWaveModuleData`)**을 선택한다. 예: `/Game/Ter/Player/Combat/SwordWave/DA_SwordWaveModule`. `GrantedAbility` 기본값은 `TerGameplayAbility_SwordWave`다. 협공 액터가 필요하지 않으므로 `EquipmentActors`는 비워둔다.
2. 기존 버스트 모듈 아이템과 같은 `UTerItemDefinition`을 만들고 고유한 아이템 공통 데이터 행을 연결한다. `Equippable` 프래그먼트의 `SlotType`을 `Ter.Item.Equipment.Slot.BurstModule.1`~`.4` 중 해당 번호 또는 `Ter.Item.Equipment.Slot.BurstModule.Common`으로 지정한다. `BurstSlotUpgradeModule` 프래그먼트의 `Module`에 1번에서 만든 DA를 연결한다. 번호별 아이템은 하나의 검기 모듈 DA를 공유할 수 있다. Common 아이템은 장착한 칸의 번호로 조회한다. 기존 번호별 아이템은 그대로 사용할 수 있다. 배율도 필요하면 같은 프래그먼트의 선택 항목 `ModifierRow`를 지정한다.
3. 검기 모듈 DA의 **Sword Wave → Slash / Thrust**에 아래 6개 검기 BP를 연결한다. 모듈을 참조하는 아이템을 저장해 `Equipped` 번들을 갱신한다. 모듈의 BP 연결을 변경했을 때도 관련 아이템을 다시 저장해야 한다. 기존 몽타주의 `Ter Sword Wave` Notify를 재사용한다. 평타의 테스트 Notify는 제거하지 않아도 실행 조건에서 차단된다.
4. 아이템을 인벤토리에 획득한 뒤 기존 장비 장착 API/UI로 해당 번호 슬롯에 장착한다. 검기 GA를 별도로 직접 부여하지 않는다.

2026-10-26 이전 전 에디터 조회에서 `BP_PlayerCharacter`와 `BP_PlayerCharacter_SchoolGirl` CDO의 검기 클래스 6칸은 모두 비어 있었고, 현재 맵에 검기 컴포넌트를 가진 배치 인스턴스는 없었다. 6개 검기 BP의 대미지·속도·거리·크기·Niagara 설정을 확인했으며 해당 에셋은 변경하지 않았다. 코드에서는 캐릭터의 컴포넌트 생성·프로퍼티·Getter와 컴포넌트 클래스를 제거했다. `BP_PlayerCharacter_SchoolGirl` 바이너리에 이전 컴포넌트 이름이 남아 있어 새 네이티브 코드 반영 후 두 플레이어 BP의 컴파일·저장 및 이전 컴포넌트 참조 정리를 확인해야 한다. 바이너리 문자열 검색은 Blueprint 그래프 검증을 대신하지 않는다. 플레이어 BP는 컴파일하거나 저장하지 않았다. 새 모듈 DA·아이템 생성 결과는 아래에 기록했다.

6개 클래스는 모듈의 소프트 참조다. 아이템 저장 시 이 경로들을 `Equipped` 번들에 넣고 기존 장착 비동기 로딩으로 준비한다. 장착된 검기 GA도 기존 장비 스크립트의 비동기 프리로드 핸들로 클래스를 유지한다. 해제 시 GA가 모듈 참조를 비우고 기본 스크립트가 핸들을 정리한다. 발사 시에는 `.Get()`으로 로드된 클래스만 사용하고 동기 로딩하지 않는다. 비어 있거나 로드되지 않은 칸은 발사하지 않는다. 다른 참조나 이미 발사된 검기가 있을 수 있으므로 해제 즉시 에셋 메모리가 반환된다는 의미는 아니다.

### 확인할 동작

2026-10-26 생성·저장 완료:

- `/Game/Ter/Player/Combat/SwordWave/DA_SwordWaveModule`: 기존 검기 BP 6개를 연결하고 검기 GA 기본값 유지.
- `/Game/Ter/Item/Definition/Equipment/Burst_Module/DA_BurstModule_1_SwordWave`~`DA_BurstModule_4_SwordWave`: 대응 번호 슬롯과 위 모듈을 연결.
- `DT_Item_Common`: `BurstModule_1_SwordWave`~`BurstModule_4_SwordWave` 행 추가. 기존 13개 행의 내용 보존 확인.
- 테이블·모듈·아이템 4개 모두 데이터 검증 Valid, 오류·경고 0 및 저장 성공. PrimaryAssetId 등록 경로도 확인.
- `L_Test_Suget`의 새 PIE에서 `Test-SwordWave` 실행 후 1~4번 슬롯 모두 검기 모듈이 장착된 것을 조회했다. 실제 공격 Notify·발사·피해 및 패키징은 이번 검증에 포함하지 않았다.

생성 스크립트는 `Scripts/Editor/CreateSwordWaveModuleAssets.py`이며 기본값은 dry run이다. 기존 대상 에셋이 있으면 덮어쓰지 않고 중단한다. 생성 전 공통 테이블 백업과 검증 결과는 `Saved/Automation/SwordWaveModules/20261026-114800`에 있다.

개발용 콘솔에서 `Test-SwordWave`를 실행하면 협공의 `Test-CoopAttack`과 같은 방식으로 검기 모듈 4개를 획득하고 버스트 슬롯에 일괄 장착한다. Exec 함수 이름인 `TestSwordWave`로도 호출할 수 있다. 보유 아이템을 재사용하고 이미 같은 아이템이 장착된 슬롯은 그대로 둔다. 다른 모듈이 장착된 슬롯은 검기 모듈로 교체한다. 권한이 있는 플레이어와 활성 CheatManager가 필요하며 Shipping에서는 동작하지 않는다.

치트가 찾는 아이템 이름은 `DA_BurstModule_1_SwordWave`, `DA_BurstModule_2_SwordWave`, `DA_BurstModule_3_SwordWave`, `DA_BurstModule_4_SwordWave`다. 위 연결 순서대로 해당 번호의 `Equippable`과 검기 모듈 프래그먼트를 지정하고 AssetManager에 등록해야 한다. 치트는 에셋을 생성하지 않으며, 누락되거나 잘못 설정된 아이템은 메시지를 출력하고 건너뛴다. 결과의 `accepted`는 비동기 장착 요청 수이며 장착 완료를 뜻하지 않는다. 검기 BP 6칸은 플레이어 대신 모듈 DA에 연결한다.

- 모듈 없음 / 평타 / 다른 슬롯 버스트 / 협공 모듈: 검기 미발사.
- 검기 모듈 슬롯의 버스트 본 동작·후속타: 해당 Notify마다 지정한 종류·세기의 검기 발사.
- 같은 검기 모듈 DA를 두 번호 슬롯에서 사용: 공격한 슬롯에서 한 번씩만 발사.
- 해제·교체 후 다음 공격: 검기 미발사. 이미 발사한 검기는 기존 방식으로 종료.
- 공격 종료 후 Notify 요청: 미발사. 컴포넌트 직접 호출 API는 제거했다.

검기 GA는 협공과 같은 서버 전용 장비 스크립트다. 검기 액터의 클라이언트 복제·표현은 이번 범위에 추가하지 않았다. 위 항목의 실제 장착·전투 검증은 새 네이티브 코드 반영과 에셋 연결 후 필요하다.

## 구조

```text
검기 모듈 버스트 몽타주 → Ter Sword Wave Notify → 장착 검기 GA
                SwordWaveTag / RotationOffset / SpawnOffset
                  → GA가 모듈의 소프트 클래스 참조에서 BP 선택
                      → GA가 선택한 검기 BP 직접 생성
                      Damage / Speed / Distance / Size / WaveEffect
```

검기는 베기·찌르기 각각 소·중·대로 나눈 **6개의 BP**로 관리한다. BP는 `ATerSwordWaveActor`를 상속하며 별도 Event Graph 로직 없이 Class Defaults에 설정을 보관한다. 검기 모듈 DA에 6개 BP를 연결하고, Notify는 검기 종류 태그·각도·오프셋만 전달한다. 캐릭터에 상시 검기 컴포넌트를 생성하지 않는다.

## 6개 BP 경로

콘텐츠 브라우저의 `/Game/Ter/Player/Combat/SwordWave` 폴더에 있다.

| 구분 | 소 | 중 | 대 |
|---|---|---|---|
| 베기 | `BP_SwordWave_Slash_Small` | `BP_SwordWave_Slash_Medium` | `BP_SwordWave_Slash_Large` |
| 찌르기 | `BP_SwordWave_Thrust_Small` | `BP_SwordWave_Thrust_Medium` | `BP_SwordWave_Thrust_Large` |

검기별 투사체 수치는 DA 대신 BP에서 관리한다. 장착 기능은 위의 검기 모듈 DA를 사용한다. 이전 `DA_SwordWave_Default`의 저장된 수치를 먼저 백업하고 BP 기본값으로 옮긴 뒤, 참조가 없음을 확인하고 기존 투사체 DA 에셋과 C++ 데이터 클래스를 제거했다.

## BP에서 조절하기

### 모듈 DA의 BP 연결

`UTerSwordWaveModuleData`로 만든 DA를 열고 Details의 **Sword Wave → Slash / Thrust**에서 `SlashSmall`, `SlashMedium`, `SlashLarge`, `ThrustSmall`, `ThrustMedium`, `ThrustLarge`에 대응하는 BP를 지정한다. 모듈 DA와 이를 참조하는 아이템을 저장한다. 플레이어 BP에는 연결하지 않는다. 선택한 칸이 비어 있으면 해당 종류·세기는 발사하지 않는다.

### 검기별 수치와 외형

BP를 열고 **Class Defaults → Sword Wave**에서 수정한다. Compile / Save 후 새로 발사되는 검기에 적용된다.

| 항목 | 의미 |
|---|---|
| `Damage` | 검기 한 개의 고정 대미지. 최종 피해는 기존 방어·피해 수신 규칙 적용 |
| `Speed` | 이동 속도, cm/s |
| `Distance` | 최대 이동 거리, cm |
| `Size` | 적 명중 박스의 전체 크기, cm. X 전후 길이 / Y 폭 / Z 두께. Niagara에도 같은 축의 크기 배율을 적용 |
| `WaveEffect` | 사용할 Niagara System. 기본값은 Ter 내부의 `NS_Projectile_Slash`. 지정하면 메시를 숨김 |
| `Mesh` | `WaveEffect`가 없을 때 사용할 Static Mesh. 크기에 맞춰 자동 스케일하고 바운드 중심을 맞춤 |
| `Material` | 메시를 사용할 때의 재질. 비워두면 엔진 기본 Surface 재질 |

네이티브 `WaveNiagara` 컴포넌트가 검기 루트에 붙어 이동·회전을 따라간다. 기본 Niagara의 주 렌더링 형상 550cm를 기준으로 `Size / 550` 배율을 적용한다. 텍스처의 빈 영역과 연기·불꽃은 실제 표시 범위에 영향을 주므로 보이는 윤곽과 명중 박스가 정확히 일치하는 것은 아니다. 충돌은 Niagara와 별도로 기존 박스 Sweep을 사용한다.

주 검격 3개 이미터는 평면 Sprite 대신 `Resources/Meshes/SM_SwordWave_SlashVolume` 메시를 출력한다. 이전 곡면과 교차 단면 조합은 제거하고, 앞·뒤·옆면이 연결된 하나의 닫힌 초승달 형상으로 교체했다. 메시의 Z 빌드 배율을 0.5로 줄여 전체 크기는 550 × 550 × 412.5cm이며, 실제 검기의 두께는 `Size.Z × 0.75`다. 베기 소·중·대 기준 최대 13.5 / 18 / 22.5cm로 직전 두께의 절반이다. 끝으로 갈수록 얇아지고 모서리는 비스듬하게 이어진다. Notify 각도와 판정 크기는 유지한다.

입체 검격의 재질은 `Resources/Materials/MI_SwordWave_SlashVolume`이다. 기존 재질을 복사하고 2D 초승달 윤곽 마스크 대신 흐르는 노이즈와 입체 메시 형상으로 표면을 표현한다. 기존 Sprite Renderer는 비활성 상태로 보존한다.

`Smoke_Cylinder`와 기존 실선 파티클 `Spark_Glow`는 비활성 상태다. 현재 잔류 파티클은 일반 공격 `NS_Slash_L`의 `NE_Sparks_Ring`을 복사한 `NE_SwordWave_AttackFragments`다. `Emitter Update → SpawnRate`에서 초당 150개를 연속 생성하며 Infinite / World Space로 설정했다. 이전 입자는 지나온 위치에 남아 흩어지고 새 입자는 이동 중인 검기 위치에서 생성된다. 검기 Actor가 제거되면 해당 Niagara 컴포넌트도 함께 제거된다.

새 파편의 `ShapeLocation`은 Ring Radius=275, Disc Coverage=1, Non Uniform Scale=(1, 1, 0.1), Yaw/Pitch/Roll=(0, 0, 0)으로 검기의 폭 전체에 분포시킨다. 원본 파편의 `M_FX_Debris` 재질·SubUV·색상/크기/수명 곡선·노이즈·드래그·페이드를 복사했고, 생성 영역·빈도·반복 방식만 이동 검기에 맞게 변경했다. 독립 복사본은 `Resources/Emitters/NE_SwordWave_AttackFragments`에 있으며 검기 System 안의 인스턴스에 생성 설정을 적용했다. 일반 검격 Niagara·재질 원본은 수정하지 않았다.

검기가 남기는 파편 수명은 이후 요청으로 복사 당시의 3배로 늘렸다. System 내부 `NE_SwordWave_AttackFragments → InitializeParticle → Lifetime`의 `FloatFromCurve`는 입력 시각 0.1 / 0.2 / 1의 값을 각각 1.4 / 0.5 / 0.3초에서 4.2 / 1.5 / 0.9초로 변경했다. 시각·선형 보간·랜덤 입력·생성 빈도·페이드는 유지하고 System 인스턴스만 수정했다. 일반 공격과 독립 이미터 원본은 그대로다. Niagara 재컴파일 후 Spawn/GPU의 수명 곡선 및 저장 후 재로드를 확인했다. 이번 조정에서는 PIE 실측·프로젝트 빌드를 실행하지 않았다. 검기 Actor 제거 시 컴포넌트와 잔류 입자가 함께 제거되는 기존 동작은 유지한다. 백업과 확인 자료는 `Saved/Automation/SwordWaveNiagara/FragmentLifetime3x`에 있다.

전용 입체 재질의 TopColor는 (1, 20, 55), BottomColor는 (0.005, 0.08, 0.26), ColorBias는 0.16, Opacity_Str는 0.45, Opacity_Pow는 1.4다. 이전 (20, 55, 90) / (0.15, 2.5, 8)은 넓은 면이 흰색으로 날아가 일반 검격의 푸른 발광과 달랐다. 안쪽 면의 발광·불투명도를 낮추고, 전용 마스터에 초승달 외곽을 따르는 좁은 발광선을 더했다. 메시의 평면 UV에서 `pow(saturate(length(float2(U*2-1, 1-V))), 48)`로 외곽을 구하고 (1.5, 35, 80)의 발광과 입자 알파를 반영한 불투명도를 더한다. 일반 검격처럼 밝은 중심광과 푸른 가장자리가 남도록 맞췄으며 본체 두께·충돌·별도 굴절층·공격 파편은 유지한다.

이번 색상 조정은 검기 전용 MI와 전용 마스터만 수정했다. 일반 공격 VFX 원본은 읽기만 했다. PIE의 동일 SceneCapture 안에서 검기와 `NS_Slash_L`을 함께 배치해 색상·발광 분포를 비교했다. 자료와 작업 전 두 재질 백업은 `Saved/Automation/SwordWaveNiagara/ColorMatch2`에 있다. 고정 나이의 비교이며 실제 공격 몽타주·이동 중 외형, 패키징은 검증하지 않았다. 프로젝트 C++ 빌드는 실행하지 않았다.

발광/파편 교체 검증 자료는 `Saved/Automation/SwordWaveNiagara/AttackMatch`에 있다. PIE에서 일반 공격과 검기를 각각 렌더링했고, 새 파편 40개와 중형 검기 주변 Y 분포 약 366cm를 확인했다. 위치를 3000cm/s 기준으로 갱신한 이동 검사에서 파편 35개가 지나온 위치에 남는 것과 발광 렌더링을 확인했다. 활성 이미터 스크립트는 UpToDate / 오류 이벤트 0이며, 비활성 Spark_Glow·Smoke_Cylinder의 Unknown 상태는 별도다. 프로젝트 C++ 빌드, 실제 몽타주 통합, 패키징·네트워크 및 GPU 성능 측정은 실행하지 않았다.

색상·폭 조정 검증 자료는 `Saved/Automation/SwordWaveNiagara/WhiteBlue`에 있다. 메시 바운드의 Z 전체 크기가 825→412.5cm로 줄었고 X/Y는 550cm로 유지됨을 확인했다. PIE의 임시 Niagara에 중형 배율을 적용해 정지 상태에서 40개 입자의 Y 범위 약 -169.4~182.3cm(폭 약 351.7cm)를 확인했으며, 3000cm/s의 위치 갱신으로 넓은 잔류 입자가 남는 것을 상단 SceneCapture로 확인했다. 일반 검격 `NS_Slash_L`도 별도로 렌더링해 색감을 비교했다. 활성 이미터의 Niagara 스크립트 상태는 UpToDate / 오류 이벤트 0이며, 비활성 Smoke의 Unknown 상태는 별도로 남아 있다. 임시 객체와 PIE를 정리했고 프로젝트 C++ 빌드는 실행하지 않았다. 실제 공격 몽타주·피해 판정·패키징·네트워크는 이번 검증에 포함하지 않았다.

베기·찌르기 6개 BP 모두 새 네이티브 기본값인 `/Game/Ter/Player/Combat/SwordWave/Niagara/NS_Projectile_Slash`를 사용한다. 각 BP의 기존 수치·메시·재질·검흔 설정은 보존하며, 필요하면 `WaveEffect`를 BP별로 교체할 수 있다. 메시를 다시 쓰려면 `WaveEffect`를 비운다. Niagara는 BeginPlay에서 재생하고 검기 Actor가 사라질 때 함께 제거된다. 주 검격의 자체 수명은 현재 2초이므로, 이동 시간을 2초보다 길게 조절하면 Niagara 수명도 함께 조정해야 한다.

Niagara의 재질 인스턴스 3개·부모 재질 3개·텍스처 9개는 `SwordWave/Niagara/Resources` 아래 복사본을 참조한다. 이 Niagara의 재귀 의존성에는 `/Game/ARPGVFX` 참조가 없다.

`WaveEffect`와 `WaveNiagara`는 네이티브 선언이므로 C++ 변경을 직접 빌드한 뒤 에디터를 다시 열어야 반영된다. 이 변경에서는 프로젝트 빌드나 Live Coding을 실행하지 않았다.

### 검기 주변 굴절

`Red` 이미터의 왜곡 전용 Mesh Renderer 하나와 `/Engine/BasicShapes/Sphere`를 유지한다. 메시 배율은 (1, 1, 1), MeshBoundsScale은 (7, 6.06, 20), SortOrderHint는 -100이다. 구의 정점을 WPO로 변형해 검기 전체를 감싸는 닫힌 초승달 외피를 만든다. 위쪽뿐 아니라 옆·앞·뒤에서도 굴절면이 남는다. 본체의 위치·크기·회전·색상·나이 바인딩을 공유하며 추가 이미터나 입자는 없다. 사용자가 확인한 기준인 **검기 밖의 여유 폭만 이전의 약 1/3**을 X/Y에 유지하고, Z 외피는 새로 넓힌 꼬리를 감싸도록 확장했다. Medium의 본체 뒤쪽 전체 두께는 약 39.6cm이며, 굴절 외피는 대략 (153, 397, 77)cm 범위 안에 있다. 화면에서 보이는 굴절 범위는 부드러운 마스크와 시점에 따라 이보다 작다.

본체 전용 마스터의 WPO는 날에서 꼬리까지의 비율 k에 대해 `0.04 + 2.16 * pow(k, 0.85)`로 두께를 늘린다. Medium 기준 날은 약 0.72cm로 얇게 남기고 뒤쪽을 넓게 벌린다. 원본 메시의 정점·UV는 유지하고 Z 바운드만 양쪽으로 247.5씩 늘렸다. 기존 흐르는 노이즈를 재사용해 꼬리 쪽에 푸른 발광과 알파를 보강하므로 추가 텍스처 샘플은 없다. 피해·이동·충돌 크기는 변경하지 않았다.

벌어진 꼬리의 뒤쪽 입구는 막지 않는다. 기존 UV에서 계산한 k가 0.998 이상인 끝면의 발광·불투명도를 0으로 만들어 윗면·아랫면 사이가 열린 형태로 보이게 한다. 원본 메시 토폴로지와 굴절 외피는 유지한다. Medium 고정 나이 PIE SceneCapture의 뒤쪽·뒤 사선에서 확인했으며 비교 자료는 `Saved/Automation/SwordWaveNiagara/OpenRear`에 있다.

날개 그라데이션은 하얀 날(k=0)에서 파란 면을 거쳐 투명한 꼬리(k=1)로 이어진다. 뒤쪽에 몰렸던 발광 보강을 날 다음 구간으로 옮기고 꼬리 방향으로 감쇠시켰다. 최종 발광·불투명도에는 공통으로 `1 - smoothstep(0.06, 1, k)`를 곱해 뒤쪽에 밝고 불투명한 띠가 남지 않게 한다. 열린 끝면·벌어진 단면·굴절은 유지한다. Medium 고정 나이 PIE의 위쪽·뒤 사선 SceneCapture로 확인했으며 자료는 `Saved/Automation/SwordWaveNiagara/BladeToTailFade`에 있다. 실제 이동 몽타주 및 프로젝트 빌드는 이번 조정에서 실행하지 않았다.

전용 재질 `Resources/Materials/M_SwordWave_Refraction`은 Index of Refraction 대신 **2D Offset**을 사용한다. 검기 중심에서 픽셀까지의 벡터를 View 좌표로 바꾸고 깊이로 나눈 뒤, 배경 샘플 좌표를 시계 방향으로 역회전시켜 화면의 배경이 반시계 방향으로 휘감겨 보이도록 한다. 샘플 반경을 바깥쪽으로 늘려 표시되는 배경이 안쪽으로 끌려드는 변형도 더한다. 중심에서 멀어질수록 회전량을 줄여 균일한 회전판 대신 곡선 흐름을 만들고, 입자의 상대 나이에 따라 회전각이 증가하며 입자 알파로 소멸한다. CPU의 매 프레임 재질 갱신은 추가하지 않았다. 범위는 WorldPosition-ParticlePosition을 World→Local로 바꿔 계산한다. Niagara에서는 PreSkinnedPosition 보간값이 비교용 StaticMesh와 달라 이 경로를 사용하지 않는다.

회전각은 `(1.5 + Age * 1.8)`, 안쪽으로 끌리는 반경 배율은 `1 + 0.28 * Coverage * Curl`, 출력 배율은 1.8로 이전보다 강화했다. 과도한 화면 이동은 `Offset / (1 + length(Offset) / 0.07)`로 부드럽게 제한한다. 위에서는 초승달 본체, 옆·앞·뒤에서는 카메라 방향에 투영한 본체 영역을 보호해 넓어진 푸른 꼬리가 굴절에 가려지지 않도록 했다. 외피 가장자리와 시점 전환은 연속 페이드한다. 굴절 재질의 발광·불투명도는 0이다. 이전 IOR/Refine/NormalStrength 경로는 출력에 사용하지 않는다. 본체 전용 마스터는 기존 AFTER_DOF 패스를 유지하고 자체 굴절 모드를 NONE으로 두어 별도 굴절층만 왜곡을 담당한다. 검은 보조 이미터의 RGB가 발광을 검게 곱하지 않도록 전용 청백색 팔레트를 직접 사용하며 입자 알파는 유지한다. 원본 일반 공격 재질·텍스처·함수는 수정하지 않았다.

이번 전방위·꼬리 변경의 백업과 진단 캡처는 `Saved/Automation/SwordWaveNiagara/TailFlareAllViews`에 있다. Medium 배율의 실제 Niagara를 고정 나이로 두고 위·뒤·옆·앞·캐릭터 뒤쪽 사선에서 PIE SceneCapture로 확인했다. 이전 굴절 작업 자료는 `Saved/Automation/SwordWaveNiagara/VortexRefraction`에 있다. 화면 공간 굴절 특성상 밝은 윤곽의 휘어진 잔상이 주변에 보일 수 있다. 실제 공격 몽타주에서 이동하는 검기, 모든 크기·회전 조합, 패키징·네트워크 및 다수 검기의 GPU 비용은 검증하지 않았다. 프로젝트 C++ 빌드는 실행하지 않았다.

### 옮긴 현재 수치

기존에 작업자가 조절한 속도 3000과 크기 배율 1.5 / 2 / 2.5를 보존했다. 이제 배율 대신 최종 `Size`를 직접 저장한다. 베기와 찌르기가 아래에서 같은 대미지·속도로 시작하더라도, 이후 각 BP에서 별도로 조절한다.

| BP | 대미지 | 속도 | 거리 | Size (X, Y, Z) |
|---|---:|---:|---:|---|
| Slash Small | 20 | 3000 | 1000 | 90, 270, 18 |
| Slash Medium | 35 | 3000 | 1300 | 120, 360, 24 |
| Slash Large | 50 | 3000 | 1600 | 150, 450, 30 |
| Thrust Small | 20 | 3000 | 1000 | 210, 36, 36 |
| Thrust Medium | 35 | 3000 | 1300 | 280, 48, 48 |
| Thrust Large | 50 | 3000 | 1600 | 350, 60, 60 |

## 몽타주 Notify 설정

1. 원하는 발사 시점에 **Add Notify → Ter Sword Wave**를 추가한다.
2. `Sword Wave Tag`에서 위 표의 베기·찌르기 × 소·중·대 태그 하나를 고른다.
3. `RotationOffset`과 `SpawnOffset`으로 해당 공격의 기울기·생성 위치를 지정한다.
4. 구조물에 검흔을 남길 공격이면 `Leave Scars`를 켠다. 사용할 검흔 BP는 선택된 검기 BP의 `Scar Class`에서 정한다.

`Roll`은 진행 방향 X를 중심으로 베기 면을 기울인다. 0도는 수평, 90도는 수직이다. 일반적인 베기에서는 Pitch/Yaw를 0으로 두고 Roll만 조절한다. Pitch/Yaw는 메시의 전후·좌우 방향까지 회전시킨다.

생성 위치는 캐릭터 중심 기준이다. 기본 `SpawnOffset`은 `(100, 0, 20)` cm이며 X 전방 / Y 오른쪽 / Z 위다. 발사 방향은 생성 순간 캐릭터의 보이는 수평 전방으로 확정하고 직진한다. 이후 캐릭터의 이동·회전이나 공격 취소를 따라가지 않는다.

Notify는 검기 종류 태그·회전·오프셋을 장착 검기 GA 경로로 전달한다. GA가 모듈 DA의 태그에 대응하는 BP를 골라 Deferred Spawn / 초기화를 처리한다. 검기의 Owner와 Instigator는 캐릭터다. 애니메이션 편집기에서는 별도 미리보기 경로를 사용한다.

### 기존 몽타주 연결

태그 변경 전 현재 Player/Montages 조회에서는 10개 몽타주의 검기 Notify 19개를 확인했다. Sting은 찌르기·Medium, Charged_Strong_Slash는 베기·Large, 나머지는 베기·Medium이었다. 종류의 로드 시 이전만 추가했으며 기존 시각·트랙·각도·오프셋은 편집하지 않았다. 새 종류 선택은 각 Notify의 `SwordWaveTag`를 수정한다.

| 공격 | 타격 순서별 Roll (도) |
|---|---|
| 기본 1타 | -46.255 |
| 기본 2타 | 0 |
| 기본 3타 | 33.690, -28.341 |
| 기본 4타 | 0 |
| 1타 버스트 Sting | 0 (찌르기) |
| 2타 버스트 SwingSmash | 0, 14.132 |
| 2타 버스트 추가타 SwingSmashFollow | 90 |
| 3타 버스트 BladeFlurry | -48, 17, -19, -14, -53, -32, 23, -11 |
| 4타 버스트 JumpSmash | 90 |

기본 각도는 실제 Niagara 베기 메시의 방향을 캐릭터 전방 기준으로 환산한 값이며, VFX 숫자를 직접 복사한 값이 아니다. BladeFlurry는 반복 검기의 겹침을 줄이기 위해 아래처럼 수동 변주했다. 현재 VFX 대상 메시에는 `soc_fx_root` 소켓이 없어 메시 컴포넌트 회전이 기준이 되고, 메시 컴포넌트에는 전방 대비 Yaw -90도가 적용되어 있다. 기존 확인에서는 Niagara `NE_Slash_Main`의 실제 `MeshOrientation`을 읽고 베기 면 법선을 YZ에 투영하여 Roll을 맞췄다. 검의 본 회전을 런타임에 추적하거나 VFX와 자동 연동하는 기능은 없다. 원하면 Notify에서 수동으로 수정할 수 있다.

### BladeFlurry 검기 위치 변주

동일한 수평/사선 검기가 연속으로 겹치지 않도록 8개 Notify에 서로 다른 고정값을 지정했다. 매번 무작위로 바꾸지 않으며 발사 타이밍·종류·세기와 Pitch/Yaw는 유지한다. 위치 단위는 cm, X 전방 / Y 오른쪽 / Z 위다. 기존 공격 Niagara는 수정하지 않았다.

| 순서 | Roll | SpawnOffset (X, Y, Z) |
|---|---:|---|
| 1 | -48 | 88, -24, 38 |
| 2 | 17 | 119, 27, 3 |
| 3 | -19 | 95, -32, 45 |
| 4 | -14 | 126, 18, -3 |
| 5 | -53 | 81, -16, 29 |
| 6 | -32 | 110, 34, 53 |
| 7 | 23 | 121, -11, 8 |
| 8 | -11 | 97, 22, 36 |

첫 조절보다 각도와 위치 차이를 더 키운 값이다. 에디터에서 8개 값과 이벤트 설정 보존을 확인하고 몽타주를 저장했다. 이번 조절 후 PIE에서의 시각적 결과는 확인하지 않았다. 변경 전 에셋·값과 검증 기록은 `Saved/Automation/SwordWaveFlurry/20261022-150317`에 있다.

## 명중과 소멸

- 적 명중은 이동 구간 전체를 회전된 박스로 Sweep한다. 판정 크기는 각 BP의 `Size`다.
- `Enemy` Object Type의 적 모두를 관통하며, 검기 한 개당 같은 Actor에는 한 번만 피해를 전달한다. 다른 검기는 같은 적을 다시 맞힐 수 있다.
- 기존 `FTerCombatHitDispatcher`로 고정 대미지를 전달한다. 약공격 분류·가드 가능이며 공격력 배율과 Poise 대미지는 추가하지 않는다.
- 벽 소멸 판정은 검기 **중앙의 고정 반경 10cm 구**를 사용한다. 크기와 Roll을 바꿔도 가장자리가 바닥에 닿는 것만으로 소멸하지 않는다.
- 벽 후보는 `WorldStatic`, `WorldDynamic`, 프로젝트 `Obstacle` 중 Visibility Block인 컴포넌트다. 트리거는 기존 필터로 제외한다.
- 중앙 구가 처음 벽에 닿으면 진행 방향상 검기 반길이 + 10cm만큼 더 이동한 뒤 소멸한다. 두꺼운 벽에는 파고들고, 얇은 벽은 통과한 뒤 사라질 수 있다. 최대 거리가 먼저 오면 그 지점에서 사라진다.
- 소유 캐릭터가 제거되면 다음 Tick에 정리한다. 이동은 월드 DeltaSeconds를 사용한다. 피해는 소유 캐릭터 권한에서만 전달하며 검기 Actor 네트워크 복제는 별도다.
- 버스트 모듈 장착 조건 연결은 후속 작업이다.

## 표면 검흔 데칼

외형 비교용 흔적 유지 플래그는 제거했고, 에디터 세션의 `hold_for_capture.py` 콜백도 해제해 지우기·자동 정리를 복원했다. BrushEraseDuration=0의 지우기 비활성 의미는 유지하지만 일반 생성에서는 계산한 소멸 시간을 전달한다.

검기 BP의 **Class Defaults → Sword Wave → Scar → ScarFadeDelay**에서 완전히 그린 뒤 페이드 시작 전까지 유지할 시간을 초 단위로 지정한다. 기본값 0은 기존처럼 그리기 직후 지우기를 시작하고, 2로 지정하면 그리기를 마친 뒤 2초 동안 유지한다. 페이드 속도·부드러움·생성 간격은 바꾸지 않는다. MI에는 `BrushFadeDelay`로 전달하며, 총 수명은 `그리기 시간 + ScarFadeDelay + 지우기 시간`이다. 정면 검흔은 그리기 시간이 0이므로 생성 시점부터 대기한다. 새 UPROPERTY와 생성 경로는 C++ 재빌드 후 에디터에서 사용할 수 있으며, 빌드는 실행하지 않았다. 재질 동작은 `Saved/Automation/SwordWaveFadeDelay`의 PIE 직접 생성 검사로 확인한다.

지우기는 노이즈 경계에서 알파를 즉시 0으로 자르는 대신 Smoothstep으로 연속 페이드한다. MI의 **Sword Wave Brush → BrushFadeSoftness**로 페이드 구간을 조절하며 기본값은 0.35다. 0.01~1 범위로 계산하며 값이 클수록 넓고 부드럽게 사라진다. 각 위치의 페이드 시작은 `saturate(Field + Gradient) × (1 - Softness)`이고, 이후 Softness 구간 동안 불투명도 1→0으로 변한다. 진행 방향과 전체 소멸 시간은 유지한다. 접촉 중단 시에도 부드러운 페이드가 끝나도록 최초 생성 수명(그리는 시간 + 지우는 시간)을 유지하며, 확인한 접촉 영역의 제한은 그대로 적용한다.

원본 느낌과 POM 방향 보정은 유지했다. `Saved/Automation/SwordWaveSoftFade`의 소·중형 02/대형 01/DrawLimit=0.4 렌더 캡처에서 연속 알파 페이드를 확인했다. C++ 빌드는 실행하지 않았으므로 접촉 중단 시 조기 삭제를 막는 네이티브 수명 변경은 재빌드 후 적용된다.

베기 검기의 옆부분이 바닥·벽·구조물 표면과 교차하면 검기가 붓처럼 지나간 영역만 드러낸다. 중앙의 벽 소멸 판정과 별개다. 조각의 전체 길이가 처음부터 보이지 않도록 그리는 경계와 지우는 경계를 별도로 계산한다. 한 조각을 그리는 시간 `T = 데칼 전체 길이 / 표면 진행 속도`가 지난 뒤 ScarFadeDelay만큼 유지하고, 뒤쪽부터 같은 속도로 지운다. 평평한 바닥에서는 표면 진행 속도가 BP의 `Speed`와 같고, 경사면에서는 표면에 투영한 속도다. 예를 들어 길이 420cm, 속도 3000cm/s이고 지연이 0이면 0.14초 동안 그린 뒤 0.14초 동안 지운다. 접촉이 끊기거나 검기가 사라지면 마지막 확인한 접촉점에서 그리기를 멈추고, 그어진 부분은 설정한 대기·지우기 일정을 따른다.

| 베기 BP | ScarMaterial | ScarWidth (cm) |
|---|---|---:|
| Small | 없음 (검흔 비활성) | 64 |
| Medium | 없음 (검흔 비활성) | 400 |
| Large | `/Game/Ter/Player/Combat/SwordWave/Decals/MI_Decal_crack_long_02` | 400 |

현재 검흔은 **Large 베기 검기에서만** 생성한다. Medium의 Scar 설정 전체를 Large로 복사했다: 재질 02, 폭 400cm, 길이 배율 15, 페이드 대기 5초, 접촉 검사 간격 40cm, 생성 간격 400cm. Small/Medium은 다른 수치를 남겨 두고 ScarMaterial만 비워 비활성화했으며, 찌르기 3개도 기존 비활성 상태를 유지했다. 검기 자체의 Damage/Speed/Distance/Size/Mesh/Material은 변경하지 않았다. `AM_Burst_JumpSmash`(4타 버스트)의 검기 Notify 1개는 Strength를 Medium→Large로 변경했고 시각·각도·오프셋·베기 여부는 유지했다. 설정 이전 전후와 실행 검증 자료는 `Saved/Automation/SwordWaveLargeScar`에 있다.

저장 후 BP를 다시 로드하고 PIE에서 Small/Medium의 검흔 미생성, 실제 Large 액터의 복사된 수치 및 MID의 페이드 대기 5초 전달을 확인했다. 실제 `AM_Burst_JumpSmash` 재생 중 Notify가 `BP_SwordWave_Slash_Large_C`를 생성하는 것도 확인했다. C++ 빌드는 실행하지 않았다.

검기 BP의 Class Defaults → Sword Wave → Scar에서 조절한다. `ScarSampleDistance`는 접촉 검사 간격으로 기본 40cm이며 최소 10cm다. 고정 수명 `ScarLifetime`은 제거했다. `ScarMaterial`이 비어 있으면 접촉 검사와 데칼 생성 모두 생략한다. 현재는 Large 베기에만 재질을 지정했다.

검기 전용 복사본 `MI_Decal_crack_long_01/02` → `M_SwordWaveScar` → `MF_SwordWaveScar_POM`을 위 Decals 폴더 안에 보관한다. MI의 텍스처·색상·수치 설정은 원본에서 복사했고, 텍스처 리소스 자체는 기존 ARPGVFX 에셋을 공유한다. 원본 마스터의 `pow(1-UV.x, 2) × 노이즈`와 `Gradient` 비교식을 복사본에서 사용해 나타나는 경계와 사라지는 경계를 계산한다. 노이즈 디졸브라 경계가 일정한 직선 속도로 움직이지는 않지만, 두 단계의 시간은 기존 `T = 길이 / 표면 진행 속도`를 유지한다. 접촉 종료 위치 제한은 별도로 적용한다.

`BrushActive / BrushStartTime / BrushDrawDuration / BrushEraseDuration / BrushDrawLimit`은 `M_SwordWaveScar`의 검기용 제어다. 검기는 생성 시 MID에 상수를 한 번 전달하고 시간 진행은 셰이더에서 처리한다. 접촉 종료 시에만 DrawLimit을 추가로 지정한다. BP에서 재질을 교체하려면 이 파라미터를 지원하는 재질을 사용해야 한다. 정면 벽의 검기 폭 방향 검흔은 즉시 드러낸 뒤 지운다. 앞서 ARPG 공용 마스터에 추가했던 제어는 이 복사본으로 옮겼으며, `M_Decal_Master`는 저장소 원본과 동일한 SHA256의 백업으로 복원하고 에디터에서도 다시 로드했다. 엔진의 원본 POM 함수도 수정하지 않았다.

### 회전된 검흔의 깊이 착시 보정

원본 POM은 카메라와 광원 방향을 World→Tangent로 변환한다. 데칼의 기본 Tangent 기준은 회전한 UV 방향을 반영하지 않아, 쇼케이스의 바닥 데칼(Yaw 0)과 달리 회전한 바닥·벽 검흔에서 시차가 다른 방향으로 움직인다. `MF_SwordWaveScar_POM`은 두 변환을 데칼의 실제 축으로 바꾼다. 데칼 UV는 Local Z/Y이므로 `U=normalize(DecalToWorld[2])`, `V=normalize(DecalToWorld[1])`, `N=-normalize(DecalToWorld[0])`에 월드 방향 벡터를 각각 내적한다. 카메라 시차와 POM 그림자가 같은 UV 기준을 사용한다. 크기의 비균일 스케일은 축 정규화로 분리하며, 기존 높이 비율과 POM 스텝 수는 유지한다.

검증 자료는 `Saved/Automation/SwordWavePOM`에 있다. 조명·디졸브를 제외하고 POM UV를 BaseColor로 출력하는 임시 재질로 데칼과 카메라를 함께 Yaw 0/90/180도로 회전하고, 카메라 위치 두 곳에서 비교했다. 중앙 128×128 영역의 회전 전후 RGB 평균 오차(8비트)는 수정 전 약 1.37~1.96, 수정 후 0.005 미만이었다. 실제 Medium의 `FireSwordWave`에서도 Ter MI를 부모로 가진 MID와 BrushActive=1을 확인했다. 이 검증은 바닥 회전에 대한 것으로, 벽·경사면 및 모든 몽타주의 시각 비교는 별도 확인 대상이다. 임시 비교 재질·카메라를 제거하고 테스트 맵 변경을 폐기했다. C++ 빌드는 실행하지 않았다. 당시 유지했던 캡처용 처리는 이후 소멸 복원 단계에서 해제했다.

이전 직선 마스크 검증 자료는 `Saved/Automation/SwordWaveBrush`에 있다. 원본 노이즈 디졸브 전환은 `Saved/Automation/SwordWaveOriginalDissolve`에 기록했다. PIE 직접 생성으로 01/02의 노이즈 생성·소멸, DrawLimit=0.4 중도 종료를 렌더 캡처로 확인했다. BrushActive=0의 변경 전후 기준 이미지도 외형을 비교했다. 현재 에디터에 로드된 네이티브 컴포넌트의 `FireSwordWave`로 실제 Medium을 발사해 원본 MI 기반 MID, BrushActive=1, 그리기·지우기 각각 0.21초(630cm/3000cm/s)가 전달됨을 확인했다. 새 C++ 빌드는 실행하지 않았고, 전체 공격 몽타주·벽·경사면의 통합 동작은 이번에 검사하지 않았다. 임시 테스트 객체는 제거했고, 시작 전부터 수정되어 있던 테스트 맵은 저장하거나 다시 로드하지 않았다. 사용하지 않는 Brush 복제 에셋 3개는 참조가 없음을 확인하고 Saved에 백업한 뒤 제거했다.

`ScarLengthScale`은 발사 방향을 따라 이어지는 데칼의 길이 배율이다. 기본값 10은 현재 길이를 유지하며 5는 현재의 절반, 20은 두 배다. 최소값은 0.01이다. 각 검기 BP에서 독립적으로 지정하며 폭·생성 간격에는 영향을 주지 않는다. 길이를 바꾸면 같은 소멸 속도를 유지하도록 소멸 시간도 비례해서 바뀐다. 정면 벽에서 검기 폭 방향으로 남기는 검흔은 기존 길이를 유지한다. 길이 배율 노출과 속도 연동 변경은 소스와 diff만 확인했으며 빌드 금지 지침에 따라 컴파일·에디터 반영·PIE 검증은 실행하지 않았다. 네이티브 변경이 반영된 에디터에서 항목을 사용할 수 있다. 아래의 0.5초 수명 검증 기록은 속도 연동 전 고정 수명을 사용하던 시점의 결과다.

표면을 스치는 데칼은 생성 시 접촉점에 뒤쪽 끝이 오고, 발사 방향으로 전체 길이만큼 뻗는다. 중심을 `접촉점 + 표면 진행 방향 × 데칼 반길이`로 옮기므로 `ScarLengthScale`을 바꾸면 위치 보정도 자동으로 비례한다. 첫 접촉과 후속 생성 모두 동일하게 끝점을 맞추며, 정면 벽의 폭 방향 검흔은 기존 중심 배치를 유지한다. 이 끝점 배치는 정적 검사만 수행했으며 빌드·PIE는 실행하지 않았다. 아래 중심 간격 측정 기록은 끝점 배치로 바꾸기 전의 결과다.

`ScarSpawnDistance`는 실제 데칼 생성 간격으로 기본 200cm다. 첫 접촉에는 즉시 생성하고, 같은 표면을 스치는 누적 이동 거리가 간격에 도달하면 다음 조각을 생성한다. 접촉 검사 간격 40cm와 분리했으므로 기존 데칼 길이·폭·수명을 유지하면서 생성 빈도만 조절할 수 있다. 생성 위치는 접촉 샘플에 맞춰지며, 접촉이 끊기거나 표면이 바뀌면 누적 간격을 새로 시작한다. 정면 벽의 연속 접촉 중 중복 생성 방지는 유지한다.

생성 간격 분리 후 일반 빌드 성공 및 소·중·대 BP의 기본 생성 간격 200cm를 확인했다. 실제 `AM_Burst_SwingSmashFollow` 몽타주 PIE에서 관찰된 데칼은 이전 13개에서 3개로 줄었으며, 중심 간격은 첫 조각 이후 약 180cm, 다음 구간 200cm였다. 첫 조각은 접촉점 중심, 이후 조각은 접촉 샘플 구간 중심이라 최초 중심 간격에 반 샘플 차이가 있다. 중형 데칼의 길이 420cm·폭 80cm, 발사 방향 축과 소멸을 확인했다. 렌더 캡처와 결과는 `Saved/Automation/SwordWaveScarSpacing`에 있다.

검흔의 지워지는 방향은 캐릭터 쪽에서 검기 진행 방향 쪽이다. 표면을 스치는 데칼의 장축을 반전하여 원본 GradientDissolve가 이 방향으로 진행하도록 맞췄다. 정면 벽의 검기 폭 방향 검흔은 기존 배치를 유지한다. 생성 위치·간격·크기·0.5초 수명과 원본 재질은 변경하지 않았다.

실제 몽타주에서 생성한 데칼 하나만 남긴 PIE 캡처에서 약 0.078초와 0.278초의 잔여 영역을 비교했다. 진행 방향이 화면 위쪽인 캡처에서 아래쪽부터 사라지고 위쪽 끝이 마지막까지 남는 것을 확인했으며, 최종 소멸도 확인했다. 결과와 배경/초기/후기/소멸 이미지는 `Saved/Automation/SwordWaveScarFade`에 있다. 빌드 금지 지침을 새로 받은 뒤 추가 컴파일·빌드는 실행하지 않았다.

바닥·옆벽을 스칠 때 발사 방향을 따라 이어지는 데칼의 길이는 최초 구현 대비 10배로 확대했다. 기본 샘플 구간 40cm에서 투영 길이는 약 42cm → 420cm다. 폭·생성 간격·0.5초 수명은 유지한다. 정면 벽에서 검기 폭 방향으로 남기는 검흔은 이 길이 확대 대상이 아니다.

길이 확대 후 일반 빌드와 실제 `AM_Burst_SwingSmashFollow` 몽타주 PIE 검사를 통과했다. 기본 구간 데칼의 반길이가 21cm → 210cm, 폭 반경은 40cm로 유지되고 긴 축이 발사 방향과 일치하는지 확인했다. 렌더링과 소멸도 확인했으며 결과는 `Saved/Automation/SwordWaveScarLength`에 있다.

검기 로컬 X·Y·Z 양끝 6방향으로 중심에서 표면을 찾는다. WorldStatic / WorldDynamic / Obstacle 중 Visibility를 막고 Receives Decals가 켜진 표면만 사용한다. 기존 적 명중 박스와 중앙 소멸 구는 변경하지 않았다. 같은 컴포넌트의 비슷한 법선을 가진 인접 접촉점만 이어 붙이며, 접촉이 끊기거나 코너를 돌면 새 조각부터 시작한다. 스치는 접촉에서는 데칼의 긴 축을 표면에 투영한 이동 방향으로 놓는다. 정면 접촉처럼 이동 방향을 표면에 투영하면 0이 되는 경우에는 검기 폭 방향의 검흔을 한 번 남긴다.

거리를 기준으로 샘플링하여 프레임마다 같은 위치에 중복 생성하지 않는다. 검기 하나당 한 이동 업데이트에 최대 16개 위치 × 6방향을 검사하며, 큰 hitch로 한도를 넘으면 미검사 구간을 잇지 않는다. 쿼리 결과 배열은 재사용하고, MID 생성이나 매 프레임 재질 파라미터 갱신은 하지 않는다. 데칼 조각은 접촉 컴포넌트에 붙고 수명 종료 시 자신만 제거하므로 구조물을 지우지 않는다. 다수 검기의 렌더링·생성 비용은 별도 프로파일링 대상이다.

원본 베기 BP 3개 백업과 설정·검증 기록은 `Saved/Automation/SwordWaveScar`에 있다.

검증: 에디터 종료 후 일반 `TerGameEditor Win64 Development` 빌드 성공. 베기 BP 3개 Compile / Save 및 기존 데미지·속도·거리·크기·메시·재질 보존을 확인했다. PIE에서 소·중·대 바닥 접촉, 중형 옆벽 접촉, 비접촉, 찌르기 비활성의 6가지 검사를 통과했다. 접촉 0.12초 시점에 데칼 11개가 이동 경로에 분포했고, 오래된 조각은 수명 후 제거되는 동안 새 조각은 남아 있다가 모두 정리됐다. 데칼 재질·부착 대상·페이드 0.5초·구조물 보존도 확인했다. 관찰용 시간 배율을 1로 원복하고 PIE 종료 및 임시 테스트 맵 변경을 폐기했다. 최종 시각적 이음새, 다수 검기 비용과 패키징·네트워크는 검증하지 않았다.

### 데칼이 보이지 않는 문제 보정

첫 검증은 `L_Test_Suget`의 임시 큐브를 대상으로 컴포넌트를 직접 호출한 생성·수명 검사였으며, 실제 몽타주 재생과 렌더링을 포함하지 않았다. 정면 접촉은 표면에 투영한 이동 방향이 0이어서 생성이 생략되는 문제가 있었다. 또한 원본 균열 텍스처의 투명 여백 때문에 초기 폭 12 / 16 / 24cm에서는 실제 균열이 너무 가늘었다.

정면 검기 폭 방향의 접촉 처리를 추가하고 폭을 64 / 80 / 120cm로 확대했다. 일반 빌드 및 BP 3개 Compile / Save 후 기존 6가지 검사를 다시 통과했다. 수명 검사 시 프레임 지연으로 관찰 시점이 달라질 수 있어, 관찰한 데칼의 나이를 기준으로 검사하도록 테스트 스크립트도 보정했다.

추가로 실제 `AM_Weak01` 몽타주 Notify → 컴포넌트 → 검기 경로로 임시 정면 벽에 검흔이 생성되는 것을 검사하고 SceneCapture로 생성·소멸 영상을 각각 렌더링했다. `AM_Burst_SwingSmashFollow` 몽타주는 실제 맵의 `Floor`를 대상으로 접촉 검흔 13개가 렌더링되는 것을 확인했다. 자료는 `Saved/Automation/SwordWaveScarDiagnosis`의 `montage_result.json`, `montage_floor_result.json`, `montage_wall_visible.png`, `montage_wall_gone.png`, `montage_floor_visible.png`, `montage_floor_gone.png`에 있다. 캡처는 별도 SceneCapture 카메라이며 플레이어 카메라의 화면 녹화는 아니다. 연속 조각의 시각적 이음새와 동시 다수 검기 비용은 추가 조절·프로파일링 대상이다.

## 검증 기록

아래는 이전 구현 단계의 기록이다. 현재 GA 직접 생성 구조의 빌드·Blueprint 컴파일·PIE 결과가 아니며, 당시 컴포넌트 연결 방법은 현재 사용하지 않는다.

### BP 선택 설정을 컴포넌트로 이전

- 컴포넌트에 Slash / Thrust 각각 Small / Medium / Large의 BP 클래스 6개를 지정한다. Notify의 ProjectileClass는 제거하고 Thrust와 Strength를 추가했다.
- `BP_PlayerCharacter`의 상속된 컴포넌트에 6개 BP를 연결하고 Compile / Save했다. `BP_PlayerCharacter_SchoolGirl`도 Compile / Save 후 상속값을 확인했다.
- 일반 `TerGameEditor Win64 Development` 빌드 성공. 에디터 재시작 후 두 플레이어 BP의 6개 연결과 몽타주 9개·Notify 18개의 종류·세기·타이밍·각도·오프셋 저장을 확인했다.
- PIE에서 임시 몽타주 Notify가 베기·찌르기 × 소·중·대 6개 조합에 맞는 BP를 생성하는지 확인했다. 소유자·수치·메시·재질과 실제 이동 속도도 통과했다. 비어 있는 BP 칸의 미발사는 코드에서 확인했다. PIE 인스턴스 값 변경은 EditDefaultsOnly 제한으로 거부되어 빈 칸에 대한 런타임 검증은 실행하지 못했다.
- 시간 배율 1로 복구하고 PIE 종료 후 미저장 맵·콘텐츠가 없음을 확인했다. 원본 백업과 이전 결과·PIE 결과는 `Saved/Automation/SwordWaveSelection`에 있다.
- 이번 변경에서 적 실제 피해·벽 소멸 종점·패키징·네트워크는 재검증하지 않았다.

### 생성 컴포넌트 분리

- `TerSwordWaveComponent`로 위치 계산·Deferred Spawn·초기화를 이동했다. Notify의 저장 프로퍼티와 기존 BP 설정은 변경하지 않았다.
- 일반 `TerGameEditor Win64 Development` 빌드 성공. 같은 프로젝트의 추가 에디터가 DLL을 점유해 첫 링크가 실패했으며, 정상 종료 후 재빌드로 해결했다.
- 새 DLL로 재시작한 에디터에서 `BP_PlayerCharacter`와 `BP_PlayerCharacter_SchoolGirl` 각각 `SwordWaveComponent` 한 개 상속과 Tick 비활성을 확인했다.
- PIE에서 임시 몽타주 Notify → 컴포넌트 경로로 6개 BP를 각각 발사했다. 캐릭터 소유권·설정·메시·재질과 Speed × 경과 시간에 따른 이동을 확인했다. 세로 베기의 바닥 겹침도 초기 소멸 없이 통과했다.
- 결과는 `Saved/Automation/SwordWaveComponent/runtime_result.json`에 있다. 이번 검증에서 실제 적 피해·벽 소멸 종점·네트워크 동작은 재검증하지 않았다.

이전 각도 비교 이미지는 `Saved/Automation/SwordWaveAngles`, 중앙 벽 판정 쿼리 기록은 `Saved/Automation/SwordWaveWallProbe`에 있다. 이번 이전의 원본 DA 수치·18개 Notify 설정·원본 에셋 백업과 검증 결과는 `Saved/Automation/SwordWaveBP/20261022-124058`에 보관했다.

### 이번 구조 변경에서 실행한 검증

- 에디터를 종료한 일반 `TerGameEditor Win64 Development` 빌드 성공. DA 코드 제거 후 최종 빌드도 성공했다. Live Coding은 사용하지 않았다.
- BP 6개를 각각 Compile / Save하고, Class Defaults가 백업한 수치와 일치하는지 확인했다.
- 에디터에 임시 생성해 실제 메시 바운드가 각 BP의 Size와 일치하고, 생성 위치·재질·비활성 메시 충돌이 유지되는지 확인했다. 임시 액터 제거 후 맵은 저장하지 않았다.
- 최종 네이티브 DLL로 에디터를 재시작한 뒤 9개 몽타주·18개 Notify의 클래스 연결·이벤트 설정·각도·오프셋 보존과 DA 제거를 다시 확인했다.
- PIE의 임시 몽타주 Notify로 BP 6개를 각각 발사했다. 소유자·BP별 대미지/속도/거리·메시·재질 연결을 확인하고, 실제 이동 거리가 Speed × 경과 시간과 일치하는지 확인했다.
- 세로 베기 3종은 메시 하단이 바닥 아래에 있어도 중심 높이 약 107.65cm를 유지하며 이동했다. 대형 베기의 메시 하단은 약 -117.35cm였으며 초기 바닥 접촉으로 소멸하지 않았다.
- 관찰용 시간 배율을 1로 원복하고 테스트 검기를 정리한 뒤 PIE를 종료했다. 저장되지 않은 콘텐츠 변경은 없었다.
- `git diff --check` 통과. 기존 NarshaMCP 플러그인 의존성 선언 경고와 `TerPlayerController.cpp:478`의 ProjectedPosition 초기화 경고, `TerArmorGaugeTest.cpp:109`의 Parameters 가림 경고는 이번 범위에서 수정하지 않았다.

이번 PIE 검증은 6개 클래스 선택·생성·외형·이동 확인이다. 적의 실제 피해 수신, 반복 명중 방지, 벽 소멸 종점, 패키징 및 호스트/클라이언트 네트워크 검증은 별도다.
