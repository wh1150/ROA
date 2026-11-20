# 스킬 시스템과 스킬 UI

스킬은 **GameplayEffect(GE)** 로 구현된다. 스킬을 배우면 GE가 플레이어 ASC에 적용되고, 스킬 태그가 함께 붙는다.
게임 코드는 어트리뷰트 값이나 스킬 태그를 읽어 효과를 낸다. UI는 이 상태를 보여 주고 습득을 요청할 뿐이다.

---

## 1. 스킬 데이터

| 에셋 / 클래스 | 위치 | 역할 |
|---|---|---|
| `UTerSkillDefinition` (`DA_Skill_*`) | `/Game/Ter/UI/Skill/Data` | 스킬 1개: 태그, 이름, 설명, 가격, 아이콘, GE, 파라미터 |
| `UTerSkillSet` (`DA_SkillSet_Player`) | `/Game/Ter/UI/Skill` | 배울 수 있는 스킬 목록(Skills)과 기본 습득 스킬(Default Skills). PlayerState의 스킬 컴포넌트가 참조한다 |
| `TerSkillTags` | `Source/TerGame/Skill/TerSkillTags.*` | `Ter.Skill.*` 스킬 태그, 파라미터 태그 `Ter.Skill.Data.Value` |

### 스킬 정의 필드
| 필드 | 설명 |
|---|---|
| Skill Tag | 스킬 식별자. 트리 노드 연결과 습득 판정이 모두 이 태그로 이뤄진다 |
| Display Name / Description | 표시 이름과 설명. 설명의 `{0}`, `{1}`은 Parameter Values 순서대로 채워진다 |
| Price | N.U.X 가격 |
| Icon | 아이콘(소프트 참조, 비동기 로드) |
| Effect Class | 습득 시 적용할 GE |
| Parameter Values | GE의 SetByCaller 값. GE의 `ParameterOrder` 순서와 같다 |

### 구글 시트로 갱신
`UTerSkillSheetParser`(에디터 전용)가 시트를 읽어 `DA_Skill_{RowName}`을 만들거나 갱신하고, Target Skill Set의 Skills에 등록한다(Default Skills는 건드리지 않는다).
필수 열: `RowName`, `SkillTag`, `DisplayName`, `Description`, `Price`, `Effect`, `Parameters`, `Icon`
- `Parameters`: `1, 0, 2`처럼 쉼표로 구분한다
- `Icon`: 아이콘 폴더(`/Game/Ter/UI/Skill/Icons`) 기준 이름 또는 `/Game/...` 전체 경로

---

## 2. 스킬 효과(GE)

모든 스킬 GE는 `UTerSkillGameplayEffect`를 상속한다(`Source/TerGame/Skill/TerSkillGameplayEffects.*`).
- `ParameterOrder`: SetByCaller 태그 순서. 시트의 `Parameters` 값이 이 순서로 들어간다.
- 지속형(Infinite)이라 습득 상태가 유지되는 동안 계속 적용된다.
- `OnSkillLearned`: 처음 배울 때만 한 번 실행된다(세이브 복원 때는 실행되지 않음).

| GE | 바꾸는 어트리뷰트 / 동작 |
|---|---|
| `SkillDashCharge` | `DashMaxChargesBonus` (대쉬 횟수) |
| `SkillJustDodgeBulletTime` | `JustDodgeBulletTime` (저스트 회피 불릿타임, 0이면 저스트 회피 없음) |
| `SkillPerfectGuardDuration` | `PerfectGuardDurationBonusPercent` (퍼펙트 가드 판정 시간 %) |
| `SkillShieldRecoveryRate` | `RegenerativeArmorRecoveryRateBonusPercent` (실드 재생률 %p, 기본값에 합연산) |
| `SkillMaxShield` | `MaxRegenerativeArmor` (습득 시 실드를 새 최대치까지 채움) |
| `SkillMaxPower` | `MaxPower` (전력량 최대치) |
| `SkillShieldFirstRecovery` | `RegenerativeArmorFirstRecoveryBonusPercent` (실드 첫 회복량 %) |
| `SkillUnlock` | 아무 값도 바꾸지 않는다. **스킬 태그만 부여**하고, 게임 코드가 그 태그로 기능을 연다(예: `Ter.Skill.Burst.Unlock2`, `Ter.Skill.StrongAttack.Unlock`) |

새 수치형 스킬을 만들 때는 어트리뷰트를 추가하고, 그 값을 읽는 쪽 코드와 `UTerSkillGameplayEffect` 파생 GE를 하나 만든다.
기능 해금형 스킬은 `SkillUnlock`을 쓰고, 게임 코드에서 `HasMatchingGameplayTag(스킬 태그)`로 확인한다.

---

## 3. 습득과 저장

`UTerSkillComponent` (`PlayerState`에 있음, `Source/TerGame/Skill/TerSkillComponent.*`)

- **LearnSkill(태그)**: 가격 확인 → GE 적용 → N.U.X 차감 → 습득 목록 추가 → **즉시 자동 저장 요청**
- **ResetSkills**: 모든 스킬 GE 제거 후 기본 스킬만 다시 지급
- **기본 스킬**: 스킬 세트의 `Default Skills`를 BeginPlay에서 무료로 자동 지급
- **저장/복원**: 세이브 섹션 참여자(`Player/Skills`). 로드 시 저장된 스킬의 GE를 다시 적용한다
- **OnSkillsChanged**: 습득·초기화·기본 지급·세이브 복원 후 알림. 스킬 화면이 구독해 갱신한다

재화는 `UTerCurrencyComponent`(PlayerState)의 N.U.X를 쓴다. 적 처치 시 획득하고, 저장은 다른 저장 시점에 함께 기록된다.

> PlayerState(`PS_Character`, `PS_Character_Unarmed`)의 **SkillComponent → Skill Set**에 `DA_SkillSet_Player`가 지정돼 있어야 한다.
> 비어 있으면 스킬 트리에 아이콘·상태가 나오지 않고 습득도 되지 않는다.

---

## 4. 스킬 UI 구성

일시정지 메뉴의 "스킬" 탭(`WBP_PauseMenu` → `Skill Screen Class` = `WBP_SkillScreen`)으로 연다.

| WBP | C++ | 역할 |
|---|---|---|
| `WBP_SkillScreen` | `UTerSkillScreenWidget` | 화면 전체: 입력·뒤로가기, 설명창 배치, 습득 요청, N.U.X 표시, 열기/닫기 애니메이션 |
| `WBP_SkillTree` | `UTerSkillTreeWidget` | 노드 연결·배치, 연결선, 시점(Idle/Focus), 노드 이동, 습득 연출 |
| `WBP_SkillNode` | `UTerSkillNodeWidget` | 노드 1개: 육각 프레임, 아이콘, 비용 숫자, 선택 글로우, 상태 색 |
| `WBP_SkillDetail` | `UTerSkillDetailWidget` + `UTerSkillDetailViewModel`(MVVM) | 설명창: 아이콘, 이름, 설명, 가격, 길게 눌러 습득 |

### 트리 만들기
- `WBP_SkillTree`의 `NodeCanvas` 아래에 `WBP_SkillNode`를 배치하고, 노드마다 **Skill Tag**와 **Child Skill Tags**(자식 노드)를 지정한다.
- 부모는 하나만 가질 수 있다. 어느 노드의 자식도 아닌 노드가 루트다.
- 처음부터 배운 상태로 둘 노드는 노드의 **Learned By Default**를 켠다. 켠 노드의 태그가 트리의 `Skill UI|5. State → Default Skill Set`(= `DA_SkillSet_Player`)의 **Default Skills**에 디자이너에서 자동으로 등록되고, 끄거나 태그를 바꾸면 이전 값은 빠지고 새 값으로 바뀐다. 트리를 고친 뒤 스킬 세트 DA도 함께 저장한다.
- 디자이너 미리보기에서는 Learned By Default 노드가 배운 상태로 보인다.
- `Auto Layout`을 켜면 깊이(열)·분기(행)로 자동 배치하고, 끄면 디자이너에서 놓은 위치를 쓴다.

### 노드 상태
| 상태 | 조건 | 기본 색 |
|---|---|---|
| 배움(Learned) | 습득함 | 청록 테두리·선 |
| 배울 수 있음(Available) | 부모를 배움(루트는 항상) | 흰색 |
| 잠김(Locked) | 부모를 아직 안 배움 | 회색 |

### 시점과 조작
- **Idle**: 트리 전체 보기(줌아웃). 화면을 열면 Idle로 시작한다. 설명창은 숨겨진다.
- **Focus**: 선택 노드로 줌인하고 설명창이 보인다. Idle에서 방향키·확인·클릭으로 들어간다.
- **노드 이동**: 4방향 모두 거리 기반(방향 각도·옆 거리 가중치·최대 거리, 부모·자식 우대).
- **습득**: Focus 상태에서 노드(패드 확인) 또는 설명창 버튼(마우스)을 **길게 누른다**.
- **뒤로가기(Esc/B)**: Focus → Idle, Idle → 닫기.

### 습득 연출
1. 부모 → 배운 노드 선이 배움 색으로 차오른다.
2. 이어서 배운 노드 → 자식 노드로 선이 뻗어 나간다(선 끝 빛 포함).
3. 선이 75%쯤 차면 노드의 `LearnAnim` / `UnlockAnim`이 재생되고, 닿으면 노드 색이 서서히 바뀐다.

---

## 5. BP에서 조절하는 값

모든 설정은 각 WBP 디테일 패널의 **Skill UI** 카테고리에 있다.

| WBP | 주요 그룹 |
|---|---|
| `WBP_SkillTree` | 1. View(줌·전환·열기 연출), 2. Style(상태별 색·선·노드 모양), 3. Fade, 4. Layout, 5. State(테스트용), 6. Navigation, 7. Line FX(습득 연출), 8. Sound |
| `WBP_SkillNode` | 1. Skill(태그), 2. Price(비용 숫자), 3. FX(색 전환 시간) |
| `WBP_SkillDetail` | 1. Learn(길게 누르기 시간·사운드), 2. Look, 3. Text(버튼 문구) |
| `WBP_SkillScreen` | Look, Detail Panel(배치 방식), Sound, Currency |

### 위젯 애니메이션(이름만 맞추면 자동 연결, 모두 선택 사항)
| WBP | 애니메이션 | 재생 시점 |
|---|---|---|
| `WBP_SkillScreen` | `OpenAnim` / `CloseAnim` | 열 때 / 닫을 때(끝난 뒤 닫힘) |
| | `DetailShowAnim` / `DetailHideAnim` | 설명창 표시 / 숨김(끝난 뒤 숨김) |
| `WBP_SkillNode` | `SelectAnim` | 선택 시 정방향, 해제 시 역방향 |
| | `UnlockAnim` / `LearnAnim` | 습득 연출 중 노드가 열릴 때 / 배울 때 |

### 사운드
각 사운드 변수는 **Sound Tag**(사운드 카탈로그) 또는 **Sound**(에셋 직접 지정) 중 하나를 쓴다. 둘 다 일시정지 중에도 재생된다.
에셋을 직접 쓸 때는 Sound Cue에 UI 사운드 클래스(`SC_TerEffects`)를 지정해야 볼륨 옵션이 적용된다.

---

## 6. 주의 사항

- 헤더(멤버·UPROPERTY·USTRUCT) 변경 후에는 **Live Coding 대신 에디터를 끄고 빌드**한다. 레이아웃 변경을 Live Coding으로 반영하면 크래시가 날 수 있다.
- 스킬 UI 머티리얼: 육각 프레임 `M_UI_SkillHexFrame`, 선택 글로우 `M_UI_SkillHexGlow`, 선 끝 빛 `M_UI_SkillHalo`, 아이콘 마스크 `M_UI_SkillIcon`.
- 관련 소스: `Source/TerGame/Skill/`, `Source/TerGame/UI/Skill/`, `Source/TerGame/UI/Viewmodel/TerSkillDetailViewModel.*`, `Source/TerEditor/Skill/`
