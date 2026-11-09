# Ter Dialogue — Codex 작업 진입점

이 디렉터리는 **이전 Codex 대화/메모리 없이 현재 다이얼로그·연출 시스템을 수정할 수 있게 하는 인수인계 문서**다. 코드 계약, 저작 도구, 콘텐츠 경로, 테스트, 유지할 설계 의도, 아직 없는 기능을 함께 기록한다.

기준일: **2026-10-08 (Asia/Seoul)**. 조사 기준 커밋: `0c6c5702` (`origin/develop` → `feat/DialogueSystem` 머지). 이 문서 작성 시 기존 `Config/Dialogue/DialogueRules.json.inventory.json`의 미커밋 변경이 있었으며 수정하지 않았다. 문서의 경로·버전·완료 여부는 이후 작업 시 반드시 재확인한다.

## 1. 새 Codex가 먼저 읽을 것

2026-11-09 R8 계약 추가: CinematicOnly Timed Line의 선택적 자막 메시지와 `Continue Immediately`(schema 11, CompilerVersion 10)를 지원한다. 대기/즉시 진행·종료·저장은 [02](02_Runtime_Nodes_and_Save.ko.md), 메시지·위젯 계약은 [05](05_Providers_Presentation_UI_and_Localization.ko.md), 저작은 [WorldEvent](../WorldEvent/README.md)를 따른다. 자동화/PIE 검증 상태는 shared design handoff의 최신 R8 인계와 별도 Claude review로 확인한다.

1. 프로젝트 루트 [AGENTS.md](../../../AGENTS.md)와 이 폴더의 [작업 지침](AGENTS.md).
2. [01 — 구조와 소스 지도](01_Architecture_and_Source_Map.ko.md).
3. [02 — 런타임·노드·저장 계약](02_Runtime_Nodes_and_Save.ko.md).
4. 요청과 관련된 상세 문서. 변경 후 [06 — 검증 절차](06_Testing_and_Diagnostics.ko.md)로 확인한다.

| 작업 | 읽을 상세 문서 |
|---|---|
| 메시지 Action, Wait, QTE, Skip, 프리로드, Receiver | [03 — Receiver/결과/로드 계약](03_Receivers_Actions_Results_and_Loading.ko.md) |
| 노드·핀·JSON·Path Settings·컴파일·삭제·이전 | [04 — 에디터와 공개 파이프라인](04_Editor_Authoring_and_Publication.ko.md) |
| 대사 인자, Provider, UI, 화자, 번역, Experience | [05 — 포맷/UI/Localization 연동](05_Providers_Presentation_UI_and_Localization.ko.md) |
| 테스트 추가, 빌드, Commandlet, 장애 분석 | [06 — 검증과 진단](06_Testing_and_Diagnostics.ko.md) |
| 새로운 설계, 미구현 기능, 기존 크래시 재발 방지 | [07 — 방향성과 주의사항](07_Direction_Limitations_and_Change_Checklist.ko.md) |

전체 범위는 `TerGame`의 Dialogue 런타임, `TerDialogueEditor`, Dialogue UI/테스트, TerUI·Experience·NKMLocalization과의 접점이다. 게임 전체 GAS/HUD/Localization 구현을 이 기능이 소유한다고 해석하지 않는다.

## 2. 가장 중요한 사실

- Dialogue Editor는 **JSON 저작 도구**다. 런타임은 JSON이 아니라 컴파일된 `UTerDialogueScriptDataAsset`을 실행한다.
- 공식 게임 재생 진입점은 월드의 `UTerDialoguePlaybackSubsystem::PlayDialogue`다. Runner는 UObject이고 Subsystem이 아니다.
- Subsystem은 **Game/PIE 월드에 자동 생성**된다. Experience는 UI/Receiver/콘텐츠의 준비를 담당하며 Subsystem 자체를 로드하지 않는다.
- Action은 GameplayTag 채널에 `FTerDialogueActionRequest`를 보내고 Receiver가 연출을 실행한다. 메시지 구독과 `RegisterReadyReceiver`는 별개다.
- 게임 이벤트 Receiver는 R2의 `Event.Spawn` / `Event.WaitDefeated` / `Event.StartBossCombat`을 지원한다. 스포너 옵션과 웨이브 순서는 [호스트 저작 안내](../WorldEvent/README.md), 요청 수명은 [03 §9](03_Receivers_Actions_Results_and_Loading.ko.md#9-실제-구현-예제)를 따른다. 런타임 검증 여부는 shared handoff에 별도로 기록한다.
- 완료는 `CompleteReceiverActionWithResult` 또는 bool 래퍼 API로 반환한다. **Action 완료용 공통 메시지 채널은 없다.**
- UI에는 이미 해결·포맷된 FText가 전달된다. UI 제작자가 Provider 타입을 읽어 문자열 치환을 다시 하지 않는다.
- 병렬 레인은 별도 Runner를 갖는다. Receiver는 루트 Runner 하나만 비교하지 말고 SessionId/RequestId/CompletionOwner/TargetActor로 식별한다.
- Wait와 FireAndForget, Skip과 Cancel, QTE 플레이 실패와 시스템 실패를 섞지 않는다.
- 새 병렬 노드는 **Parallel**이다. `Fork`는 기존 JSON/enum 호환용이며 팔레트에서 제거됐다. `Folk`라는 타입은 없다.
- 현재 JSON 스키마 **10**, 지원 하한 **4**, 컴파일러 캐시 버전 **9**, Snapshot **3**. 각각 다른 버전이다.
- 일반 재생 API는 **Script 소프트 에셋 참조**를 받는다. DialogueId/GameplayTag를 에셋으로 해석하는 일반 카탈로그 API는 없다. 이름 기반 치트는 테스트 편의 기능이다.
- 레벨 이벤트 진입과 역할 바인딩은 [이벤트 호스트 저작 안내](../WorldEvent/README.md)를 따른다. Dialogue 코어가 역할 액터를 검색하지 않는다.

## 3. 기본 데이터 흐름

```text
Dialogue 원본 *.dialogue.json + 그래프 *.dialogue.layout.json
    └─ Editor / TerDialogueCompile Commandlet
         ├─ PDA_TerDialogue_*.uasset + Speaker DataAsset
         └─ Localization/Source/Dialogue.json → ST_Ter_Dialogue
                                                       └─ NKM Build All → PO / LocRes

게임 재생 요청 → World PlaybackSubsystem → PlaybackSession
                                         ├─ Root Runner → Call frames / Parallel lane Runners
                                         └─ PresentationController → WBP_LetterBox (TerUI layer)
Runner → 실제 ActionTag 메시지 → Receiver (로드·연출·QTE)
Runner ← 소유권 검증된 완료 ← PlaybackSubsystem API ← Receiver
```

## 4. 현재 경로의 의미

| 역할 | 현재 설정 |
|---|---|
| 프로젝트 | `C:/Ter/TerGame.uproject` (다른 체크아웃에서는 프로젝트 루트를 사용) |
| RuleSet | `Config/Dialogue/DialogueRules.json` |
| 프로젝트 스키마 | `Config/Dialogue/TerDialogue.schema.json` |
| 원본 | `Content/Ter/Localization/Dialogue/Source/` — 재귀 탐색 |
| 테스트 원본 | 위 폴더의 `Test/` |
| 생성 Script | `/Game/Ter/Localization/Dialogue/Scripts/` — 원본 하위 폴더 보존 |
| Speaker | `/Game/Ter/Localization/Dialogue/Speakers/Test/` |
| 번역 저작 원문 | `Content/Ter/Localization/Source/Dialogue.json` |
| StringTable | `/Game/Ter/Localization/StringTables/ST_Ter_Dialogue` |
| Localization Target | `TerText`, native `ko`, cultures `ko/en` |
| PO/LocRes | `Content/Ter/Localization/Targets/TerText/<culture>/` |
| 테스트 레벨 | `/Game/Ter/UI/L_UITest` |
| 테스트 Experience | `/Game/Ter/Experiences/B_UITestExperience` |
| Dialogue UI | `/Game/Ter/UI/WBP_LetterBox` |
| Dialogue PlaybackPolicy | `/Game/Ter/UI/Dialogue/DA_DialoguePlayBackDefaultPolicy` |
| Dialogue 폰트/스타일 | `/Game/Ter/UI/Style/CTS_Dialogue`, `/Game/Ter/UI/Fonts/F_DialogueKorean` |

파일 경로 `Content/...`와 Unreal 에셋 경로 `/Game/...`는 다른 종류다. 설정을 바꾸면 이 표만 수정하지 말고 RuleSet, inventory, 생성 메타데이터, 에셋 참조, cook 설정과 검증도 함께 맞춘다.

## 5. 기존 문서와 증거의 사용

[기존 사용자 가이드](../../../Source/TerDialogueEditor/Docs/DialogueUsageGuidelines.ko.md)는 짧은 실사용 안내다. 같은 폴더의 Playback/Save/Extensions/설계 문서는 변경 이력과 이전 사양을 포함한다. 예를 들어 Snapshot 2, schema 9, Fork 팔레트, 버튼 기반 Next, 레거시 직접 Runner 완료를 설명하는 구절은 **현행 신규 구현의 지침으로 그대로 적용하지 않는다**.

우선순위: 현재 요청 및 적용되는 AGENTS → 현재 코드/설정/에셋 검증 → 이 문서 → 과거 설계/진행 기록. 문서와 코드가 다르면 불일치를 설명하고 사용자 승인 없이 코드를 과거 문서에 맞춰 되돌리지 않는다.

2026-10-08 머지 검증: 에디터 타깃 빌드 성공, 관련 자동화 7개 통과, 실제 UI 레벨 QTE/Skip 35개 체크 통과. 전체 기능/Shipping/화면 외형의 최신 보증은 아니다. 정확한 근거와 범위는 [06](06_Testing_and_Diagnostics.ko.md)에 있다.

## 6. 컨텍스트 없는 후속 작업용 요청 예

> `Documentation/Features/Dialogue/README.md`와 해당 기능의 상세 문서를 읽고 현재 코드를 확인하세요. 이전 대화는 전제하지 말고, 요청 범위만 수정하세요. Computer-Use나 화면 캡처를 사용하지 말고 NarshaMCP·소스·빌드·로그로 검증하세요. 코드와 사양이 달라지면 이 디렉터리도 갱신하세요.
