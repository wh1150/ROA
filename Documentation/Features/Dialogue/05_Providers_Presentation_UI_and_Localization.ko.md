# 05 — Provider·Presentation·UI·Experience·Localization

핵심 분리: Provider는 **런타임 텍스트 값 공급**, Receiver는 **게임 연출 실행**, PresentationController는 **화면 표현**, Runner는 **플로**, Localization은 **번역 identity와 문화권별 FText**를 담당한다.

## 1. 포맷 인자와 Provider

Line/Choice 원문에는 Unreal FText 포맷 패턴을 작성한다. 원문과 번역 모두 같은 인자 계약을 지켜야 한다.

```text
{PlayerName}님, 아이템 {Count}개를 획득했습니다.
{Count}|plural(one=item,other=items)
{Gender}|gender(he,she,they)
```

복수형의 culture별 필수 형태, modifier/type 조합, escape, 인자 누락은 NKM format validator가 검사한다. 한글에서 불필요한 plural 사용은 경고일 수 있다. 단순 FString::Replace를 새 번역 경로로 만들지 않는다.

| 에디터 Argument Type 표시 | enum 저장 값 | 실제 값 |
|---|---|---|
| FText | Text | 번역된 텍스트/플레이어 입력 등 FText |
| int64 | Integer | 정수 |
| double | Number | 실수 |
| ENKMTextGender | Gender | Masculine/Feminine/Neuter |

표시명은 개발자가 읽을 자료형 이름으로 변경됐지만 enum 식별자/레거시 직렬화 계약은 유지한다. JSON parser는 `FText/Text`, `int64/Integer`, `double/Number`, `ENKMTextGender/Gender`를 각각 같은 타입으로 읽는다. `number` 표시명으로 임의 되돌리거나 `float`와 `double`을 같은 선언으로 섞지 않는다.

JSON 바인딩 예(등록된 PlayerData의 descriptor에 키/타입이 있어야 함):

```json
"text": {
  "textId": "Example.Reward",
  "source": "{PlayerName}님, 아이템 {Count}개를 획득했습니다.",
  "arguments": [
    { "name": "PlayerName", "type": "FText", "provider": "PlayerData", "key": "DisplayName" },
    { "name": "Count", "type": "int64", "provider": "PlayerData", "key": "ItemCount" }
  ]
}
```

이는 노드의 text 필드 조각이며 독립 JSON 문서가 아니다. 원문 인자 집합과 arguments가 정확히 일치해야 하고 중복/불필요한 binding도 거부한다. Choice의 text에도 같은 구조를 사용한다.

`FTerDialogueFormatBinding`은 다음을 가진다.

- `ArgumentName` **FString**, 포맷의 이름과 대소문자까지 일치해야 함.
- `ArgumentType` 위 타입.
- `ProviderId` **FName**, 프로젝트 catalog의 안정 식별자.
- `ValueKey` **FName**, 그 Provider가 명시적으로 노출한 안정 값 키.

`ProviderId/ValueKey`는 클래스의 모든 변수를 자동 노출하는 reflection path가 아니다. 예: `PlayerData / DisplayName` 또는 `DialogueLocal / Count`. 해당 값은 실행 중인 인스턴스가 공급한다.

### 개발자 구현과 저작자의 선택

1. UObject/Actor/Component가 `ITerDialogueContextProvider`를 구현하거나 `UTerDialogueValueMapProvider`를 상속한다.
2. `GetDialogueValueDescriptors`로 ValueKey/ValueType/DisplayName/Description을 선언한다. 에디터는 **클래스 기본 객체(CDO)의 값 schema**를 읽는다.
3. `ResolveDialogueArgument(ValueKey, ExpectedType, OutValue, OutError)`가 게임 상태를 읽어 같은 타입을 반환한다. NotFound/TypeMismatch/Failed를 성공으로 숨기지 않는다.
4. `Project Settings → Game → Ter Dialogue → Providers`에 ProviderId→ProviderClass를 등록한다.
5. 저작자는 Line/Choice FormatBindings에서 ArgumentName/Type/Provider/ValueKey를 선택한다.
6. 게임 재생자는 실제 Provider 인스턴스를 `UTerDialogueContext::RegisterProvider`에 등록하여 PlayDialogue에 전달한다.

catalog 등록은 인스턴스 생성/값 초기화가 아니다. 에디터 dropdown에 클래스가 보인다고 플레이어 인스턴스가 자동으로 준비된 것은 아니다. gameplay-owned Actor/Component의 생성/수명은 게임 시스템이 관리한다.

```cpp
// 클래스 계약과 DeclaredValues를 갖춘 실제 Provider 인스턴스를 사용한다.
UTerDialogueContext* Context = NewObject<UTerDialogueContext>(Owner);
Context->SetTargetActor(Target);
if (!Context->RegisterProvider(TEXT("PlayerData"), PlayerDataProvider))
{
    // 등록 실패를 처리하고 재생을 시작하지 않는다.
}
FTerDialoguePlayRequest Request;
Request.Script = ScriptSoftRef;
Request.Policy = Policy;
Request.TargetActor = Target;
Request.Context = Context;
Request.Owner = Owner;
// Context/Provider/Session은 UObject 소유 변수에서 GC 추적한다.
```

기본 가변 Provider API는 `SetText`, `SetInteger`, `SetNumber(double)`, `SetGender`, `RemoveValue`다. BP의 `DeclaredValues`를 선언하고 실제 값은 플레이어 입력/게임 데이터를 받아 채운다. `SetNumber`라는 기존 API 이름은 표시명이 double이라는 이유만으로 제거하지 않는다.

### Provider 검색 구현

`TerDialogueProviderDiscovery` + `TerDialogueFormatBindingCustomization`이 등록된 catalog와 `/Game`의 호환 Blueprint를 검색한다. loaded/unloaded BP, interface 구현, ValueMap 파생 타입을 고려한다. 발견된 Blueprint를 선택하면 안정 ProviderId로 **명시 등록**하여 DefaultGame.ini에 저장한다. 같은 이름 충돌은 별도 ID로 구분한다.

ValueKey 후보는 descriptor 중 선택 타입과 일치하는 것만 제공한다. Provider/type 변경으로 기존 키가 무효가 되면 그대로 남겨 성공 처리하지 않는다. 인자가 없으면 CDO의 runtime value를 fallback으로 쓰지 않는다.

현재 테스트 Provider: `/Game/Ter/UI/Dialogue/BP_TestProvider.BP_TestProvider_C`, ID `BP_TestProvider`. 옛 `/Game/NetKarma/...` 경로를 복원하지 않는다. 발견 오류는 Blueprint interface/class metadata, compile/save, AssetRegistry 업데이트, descriptor 반환을 단계별로 확인한다.

## 2. 텍스트 해결은 UI보다 먼저

```text
FNKMTextRef(TableId + Key)
 → culture별 StringTable FText
 → Context.ResolveArguments(Provider 인스턴스)
 → FText::Format / typed modifier 검증
 → Runner의 LineViewData/ChoiceViewData
 → PresentationController → UI
```

UI 제작자는 `{PlayerName}`를 다시 치환하거나 타입 meta를 보고 Provider를 만들지 않는다. 잘못된 Provider/인자 계약은 Runner 진단으로 처리한다. `FNKMTextRef`, `FNKMTextFormatArgument`, `FNKMTextFormatValidator`는 NKMLocalization 공용 계약이다.

`SpeakerId`는 화자 에셋 식별자이고 표시명은 `UTerDialogueSpeakerDataAsset::DisplayNameText`를 해결한다. 표시명을 해결하지 못하면 ID fallback을 사용할 수 있다. 다른 화자의 이름을 하드코딩해 대사마다 채우지 않는다.

## 3. PresentationController와 입력

`UTerDialoguePresentationController`는 흐름/시간 제한 소유자가 아니다. `BindRunner`는 현재 표시 중인 Line/Choice까지 복원하지만 Runner를 시작하지 않는다. `Detach`는 타이핑/음성을 중단·언바인드하고 Runner를 Stop하지 않는다.

- Manual 평문: 기본 초당 30 **grapheme**. 첫 진행 입력은 전체 표시, 다음 입력은 노드 진행.
- GraphemesPerSecond=0: 즉시 표시.
- Timed/RichText: 즉시 표시. Timed는 Runner의 MinimumDisplaySeconds deadline으로 진행하며 클릭 Advance를 거부한다.
- 모든 Advance/Choice는 생성 당시 `PresentationId`를 전달한다. 이전 화면의 늦은 입력은 거부한다.
- 동일 세션의 직전 Line/화자를 기억하므로 Choice가 떠도 대사 박스에 이전 대사와 이름이 남는다.
- `voiceAsset`은 선택적 SoundBase soft reference. async load/재생 실패는 `OnVoiceFailed`로 알리되 플로를 실패시키거나 자동 표시 시간을 연장하지 않는다.
- 타이핑은 UI 표시만 바꾼다. 이미 번역·포맷된 전체 FText나 Runner 결과를 수정하지 않는다.

세션 시작 전에 Runner 이벤트를 연결하려면 Session.OnStarted를 쓴다. 기존 세션의 Controller를 위젯마다 새로 생성하여 타이핑/음성/입력을 중복 처리하지 않는다.

대체 UI용 `UTerDialoguePresentationWidget`은 `SetPresentationController`, `ReceivePresentationChanged`, `RequestAdvance(DisplayedPresentationId)`, `ChooseChoice(DisplayedPresentationId, ChoiceId)`를 제공한다. layout은 BP가 만들고 생성/파괴는 자신의 구독만 관리한다. 현재 managed PlayPolicy의 WidgetClass는 LetterBox 파생 타입을 요구하므로 다른 native UI를 넣으려면 API 타입·소유권 변경 범위를 확인한다.

### 이벤트 자막 메시지 (R8)

Session이 자기 Controller의 `OnPresentationChanged`를 구독한다. `bPublishSubtitles=true`인 `CinematicOnly`의 Timed Line만 로컬 플레이어에게 발행하며 일반 `Dialogue`에서는 옵션을 무시하고 준비 시 Warning을 남긴다. 위젯과 입력 전환은 만들지 않는다.

| 태그 | payload / 의미 |
|---|---|
| `Ter.Dialogue.Message.Subtitle.Show` | `FTerDialogueSubtitleMessage`: World, Player, SessionId, PresentationId, SpeakerDisplayName, Text, MinimumDisplaySeconds |
| `Ter.Dialogue.Message.Subtitle.Clear` | 같은 타입의 World, Player, SessionId, PresentationId. 나머지 값은 비어 있다. |

위젯은 World/Player를 필터링하고 최신 Show로 표시를 교체한다. Clear는 **현재 표시와 SessionId 및 PresentationId가 모두 같을 때만** 적용한다. 이전 세션 자막을 되살리지 않는다. 위젯 자체의 만료 타이머를 쓴다면 표시 ID가 일치하는지 검사하고 구독을 파괴 시 해제한다. 메시지는 상태 저장/재전송 서비스가 아니므로 테스트 위젯은 이벤트 시작 전에 구독한다.

Timed Line은 즉시 전체 텍스트를 표시한다. `MinimumDisplaySeconds`를 음성 길이와 비슷하게 저작하며, 음성 비동기 로드 지연이나 자연 종료를 기다려 deadline을 늘리지 않는다. 같은 세션의 새 Line은 자막·이전 음성을 교체한다. 서로 다른 세션의 음성 중재는 추가하지 않는다.

Phase None·정상 완료·Stop·실패·취소·월드 종료는 Clear와 음성/로드 정리로 연결된다. 호스트는 시작 플레이어 ASC의 `State_Dead`를 관찰해 실행·준비 중 세션을 즉시 취소한다. 기본 TerPlayerController의 시네마틱 입력 활성화 시작 시 동일 플레이어의 자막 발행 세션에 `ClearTimedLine()`을 호출해 현재 자막·음성을 지운다. 이는 시작 시점의 정리이며 시네마틱 중 새 대사 요청을 전역 차단하는 기능은 아니다. 일반 대화 위젯 세션은 이 정리 대상이 아니다.

## 4. WBP_LetterBox 계약

native parent는 `UTerDialogueLetterBoxWidget : UTerUIActivatableWidget`다. Blueprint는 `/Game/Ter/UI/WBP_LetterBox`.

| 위젯 이름 | 타입/필수 | 역할 |
|---|---|---|
| DialogueText | UTextBlock / BindWidget | Lower 대사 본문 |
| DialogueSpeakerName | UTextBlock / BindWidgetOptional | Lower 좌측 상단 이름 |
| DialogueChoices | UVerticalBox / BindWidget | Lower 위쪽·화면 오른쪽 선택지 컨테이너 |

배치는 Blueprint의 WidgetTree가 소유한다. native 클래스가 Lower 위치를 계산하는 것은 아니다. Choice 버튼은 동적으로 생성되며 label은 `ChoiceViewData` FText로 채워지고 오른쪽 정렬/자동 줄바꿈을 적용한다. 생성 버튼은 Controller+PresentationId+ChoiceId를 보유한다.

현재 UX는 불필요한 Next 버튼이 없는 **아무 키/마우스 진행**이다. Escape/콘솔/수정 키는 일반 Advance에서 제외하고 key repeat는 처리하되 반복 노드 진행을 하지 않는다. 선택지 상태는 클릭/포커스로 선택하며 일반 Advance가 선택을 대신하지 않는다.

Action skip scope에서는 허용된 진행 입력을 `RequestActionSkip(false)`로 전달한다. QTE의 `bConsumesAdvanceInput`을 존중한다. UI 또는 게임 입력 코드에서 같은 키를 QTE와 일반 Advance 양쪽에 보내지 않는다. 명시 Skip 버튼은 세션 `RequestSkip(true)`로 별도 연결할 수 있다.

위젯 NativeDestruct는 공유 Controller를 임의 Stop하지 않는다. 소유권/Stop은 Subsystem/Session 계약을 따른다. Hidden UI는 stack에서 제거하고 다시 Visible 시 같은 세션 Controller에 새 Widget을 연결한다.

`StyleTag/EnterCueTag/ExitCueTag/Emotion/PresentationCue/EnterMotion`은 ViewData/metadata다. 기본 LetterBox C++가 모든 태그를 해석해 연출을 실행하지 않는다. 필요하면 해당 UI/연출 adapter가 소비하도록 구현한다. `RichText`는 현재 Controller의 즉시 표시 모드를 바꾸지만 LetterBox 본문/선택지는 **UTextBlock**이므로 RichTextBlock decorator/마크업 렌더링이 자동 지원된다고 설명하지 않는다.

### 스타일과 한국어

- 스타일: `/Game/Ter/UI/Style/CTS_Dialogue`.
- 한국어 폰트: `/Game/Ter/UI/Fonts/F_DialogueKorean`.
- Speaker/본문/동적 Choice는 모두 별도로 확인한다. native에서 만든 UTextBlock에 Blueprint 본문 스타일이 자동 전파된다고 가정하지 않는다.
- `.uasset` 내부 폰트 참조를 텍스트 치환하지 않는다. NarshaMCP 구조 조회로 현재 font/style/size/wrapping/clipping을 확인한다.
- 본 문서 작성 시 live MCP health timeout으로 폰트·WidgetTree의 최신 내부 속성을 다시 조회하지 못했다. 에셋 존재와 코드 계약/기존 연결을 확인한 상태이며 화면 외형 보증은 아니다.

## 5. Experience·TerUI 로딩

`UTerDialoguePlaybackSubsystem`은 Game/PIE world에 자동 생성된다. 별도 GameFeature로 Subsystem을 켜는 구현이 아니다. Experience는 **언제 UI Policy/Root/Screen/Receiver가 준비되어 있는지**를 결정한다.

`Source/TerGame/GameModes/TerGameFeatureAction_ActivateTerUI.*`가 Experience Action으로 TerUI를 활성화한다. Localization 준비, UI asset async load, Policy 준비를 완료 장벽에 묶고 RootLayout과 초기 Screen/layer widget을 배치한다. Dialogue의 managed UI 재생도 TerUI 준비를 기다린다.

UI 테스트 구성:

- 레벨 `/Game/Ter/UI/L_UITest`.
- Experience `/Game/Ter/Experiences/B_UITestExperience`.
- Policy `/Game/Ter/UI/Tests/BP_TerUITestPolicy`.
- Root `/Game/Ter/UI/WBP_TerUIRootLayout`, FrontEnd/MainMenu 초기 연결.
- Menu layer의 MainMenu/Options. START는 같은 테스트 레벨을 유지하고 Dialogue 실험으로 넘어간다.
- Dialogue widget은 PlayPolicy의 soft class/layer로 push한다. 임의 AddToViewport로 Experience/TerUI stack을 우회하지 않는다.

develop 머지 이후 프로젝트 전역 기본은 `BP_TerDefaultPolicy`와 HUD `DA_HUDTestExtensions`다. 테스트 Experience는 명시적 테스트 Policy를 선택한다. **전역 Policy를 비워야 UI 테스트가 동작한다는 과거 전제를 복원하지 않는다.** 외부 `L_MainMenu` 등 레벨을 테스트에 재연결하거나 변경하지 않는다.

현재 managed Dialogue UI는 `GameInstance->GetFirstGamePlayer()`에 해당하는 **primary local player만 지원**한다. 두 번째 local player는 명시적으로 거부한다. UI를 숨긴 세션도 해당 UI ownership을 예약하므로 같은 Player의 다른 Dialogue UI와 충돌할 수 있다. `bReplaceExisting`의 취소 정책을 유지한다.

GameFeature Action 인스턴스 Outer는 해당 클래스 CDO/런타임 export 구조를 보존한다. Blueprint 에디터 객체를 Outer로 잡아 cook에서 Action을 누락시킨 이전 결함을 되살리지 않는다.

Receiver BeginPlay/GameFeature 활성화에서 listener + registry 준비를 하고 Experience 종료 시 소유 세션/Receiver/listener를 해제한다. OnDemand를 receiver 생성까지 자동 기다리는 기능으로 설명하지 않는다.

## 6. Dialogue와 Localization의 두 JSON

| 파일 | 역할 | 실행/번역 |
|---|---|---|
| `Dialogue/Source/**/*.dialogue.json` | 노드/연결/원문/Action/인자 저작 | DataAsset으로 컴파일, 런타임 직접 읽지 않음 |
| `Localization/Source/Dialogue.json` | domain/key/native source/culture별 번역·인자 계약 통합 원문 | StringTable/PO 파이프라인 입력, 그래프 파일 아님 |
| `StringTables/ST_Ter_Dialogue.uasset` | runtime FText identity/원문 | Gather→PO→LocRes, 런타임 FNKMTextRef 해결 |
| `Targets/TerText/<culture>/TerText.po` | 번역자 편집/교환 | Import 후 Compile이 있어야 runtime translation 반영 |

Rule의 논리 domain `Ter.Dialogue`는 `FNKMTextRef::ResolveTableId`가 실제 `/Game/Ter/Localization/StringTables/ST_Ter_Dialogue.ST_Ter_Dialogue` 참조로 해석한다. prefix/root 변경은 참조·cook·검증까지 같은 기준으로 맞춘다.

첫 성공 Dialogue compile/sync에서 번역용 JSON이 없으면 native/culture 설정으로 만든다. 이후 dialogue-owned 항목을 갱신하되 기존 번역을 identity로 유지한다. 잘못된 번역 인자/중복 identity/잃어버린 원본을 무시하지 않는다. 원문 재작성만으로 PO 번역을 새 것으로 확정하지 않는다.

## 7. NKM Build All과 Unreal Target

실제 순서(`NKMLocalizationOneClickPipeline.cpp`):

```text
설정 경로 적용 → 바인딩 검증 → 통합 인덱스
 → 인덱스 저장/기존 산출물 상태 검사
 → 기존 PO Import → 기존 번역 Compile (완전한 기존 산출물이 있을 때)
 → StringTable 동기화 → Gather → PO Export
 → 번역 PO Import → LocRes Compile → Verify → 인덱스 재조회
```

기존 번역을 먼저 보호하고 새 원문을 반영한다. 신규 프로젝트처럼 완전한 기존 산출물이 없으면 초기 Import/Compile을 생략하는 경로가 있다. 부분/깨진 산출물은 명시적으로 진단한다. “새 JSON이라 Import exit code 3이어도 무조건 성공” 같은 우회는 금지한다.

UI 수동/자동 StringTable과 직접 수집 DataTable FText는 **별도 JSON 없이** 같은 Target/PO에 들어갈 수 있다. 전체 시스템을 Dialogue식 Source JSON 필수로 강제하지 않는다. 통합 index는 NKM 원문뿐 아니라 Unreal 수집 텍스트도 포함한다. Texts/Setup Wizard/Advanced는 NKMLocalizationEditor 소유이며 Dialogue Editor가 중복 Localization Dashboard 백엔드를 만들지 않는다.

PO 누락/23% 인덱싱 실패/38% 기존 Import 실패는 서로 다른 원인이다. 실제 stage/log/검사 경로를 확인한다. 설정 후 Target 객체·선택·파일 상태 재조회, Missing 행 tooltip 경로는 기존 hardening을 유지한다. No PO를 LocRes 누락/불완전한 번역과 혼동하지 않는다.

한 항목 untranslated라고 전체 culture 전환이 막히는 정책은 아니다. 번역 가능한 항목은 해당 culture로, 미번역 항목은 원문 fallback이 될 수 있다. 이미 화면에 보관한 FText/표시 상태를 언제 다시 적용하는지는 presentation/UI 갱신도 확인한다.

## 8. Cook·패키징 접점

현재 DefaultGame.ini:

- PrimaryAsset type `TerDialogueScriptDataAsset`, Script root 스캔, AlwaysCook.
- StringTables/Item/UI root AlwaysCook.
- InternationalizationPreset=All, ko/en stage.
- LocalizationPaths=`%GAMEDIR%Content/Ter/Localization/Targets/TerText`.

UPrimaryDataAsset의 기본 PrimaryAssetId 이름은 에셋 이름이다. 별도 override/catalog 없이 DialogueId를 AssetManager lookup key로 간주하지 않는다. root 변경 후 옛 폴더만 cook되거나 soft class/Provider/child Script/receiver resource가 누락되지 않게 확인한다.

원본 JSON/레이아웃/Editor module을 게임 실행 의존성으로 만들지 않는다. 패키징의 실제 에셋 로드·culture fallback·한글 렌더링 검증 범위는 [06](06_Testing_and_Diagnostics.ko.md)에 있다.

### 시네마틱 HUD 숨김

관리형 `CinematicOnly` 세션은 PlaybackPolicy의 `bHideHUDDuringSession`이 true일 때 실행 시작과 종료에 `Ter.UI.Message.GameplayHUD.Suppression`을 발행한다. 기본값은 true이며 Policy를 생략한 요청도 기존 숨김 동작을 유지한다. 이벤트 호스트는 자체 런타임 Policy에서 이 값을 false로 두어 이벤트 그래프 전체가 HUD를 숨기지 않게 한다. 시네마틱 구간만 숨기는 Receiver는 후속 R3 범위다.

TerUI가 월드와 요청 ID를 확인해 기존 HUD 레이어를 즉시 숨기고, 마지막 요청 해제 시 기존 HUD 표시 상태와 복귀 페이드를 적용한다. HUD Full에 등록된 상호작용 힌트도 함께 숨겨진다. Menu와 Modal 레이어는 별도로 관리된다.
