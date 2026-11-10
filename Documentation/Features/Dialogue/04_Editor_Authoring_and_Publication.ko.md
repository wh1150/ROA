# 04 — Dialogue Editor 저작·컴파일·경로·공개 계약

진입점은 `Source/TerDialogueEditor/Private/TerDialogueEditorModule.cpp`가 등록하는 **Ter Dialogue Editor** 탭이다. 실제 저작 UI는 `STerDialogueGraphEditor`다. 그래프는 임시 UObject 모델이며 저장 권위는 원본 JSON이다. 생성 DataAsset의 Details를 직접 수정해도 다음 컴파일에서 덮어쓸 수 있다.

## 1. 저작 작업 순서

1. `Path Settings`에서 현재 RuleSet의 원본/출력/화자/번역 원문 경로를 확인한다.
2. `New JSON`으로 등록된 원본 루트 아래 `*.dialogue.json`을 만든다. 초기 그래프는 Entry→End다.
3. 노드를 배치하고 FLOW IN에 출력 연결, Details에서 대사·선택지·Action·분기를 설정한다.
4. `Save JSON`으로 원본/레이아웃을 저장한다. 런타임 에셋 갱신까지 하려면 `Save + Compile`을 사용한다.
5. 번역/PO가 필요하면 **NKM Localization의 Build All**을 실행한다. Dialogue 컴파일 자체가 PO/LocRes 완성을 뜻하지 않는다.
6. PlayPolicy·Receiver·UI가 준비된 테스트 월드에서 컴파일된 Script를 재생한다.

현재 테스트 데이터가 예제다. 사용자 초안 `NodeExample.dialogue.json`이나 다른 미완성 원본을 임의 삭제/수정하여 Compile All을 성공시키지 않는다.

## 2. 파일 목록·그래프·Details

| 영역/기능 | 현행 동작 |
|---|---|
| 좌측 Source tree | Rule/하위 폴더를 접고 펼친다. 파일명 중심 표기, 실제 경로는 tooltip |
| 파일 검색 | 공백으로 나눈 단어 AND, 대소문자 무시. 검색 결과 조상 폴더 임시 확장; 해제 시 이전 확장 상태 복원 |
| 검색 범위 | 목록 필터일 뿐. 현재 그래프·Compile All의 원본 범위를 바꾸지 않는다 |
| Node Palette | 드래그로 생성. 신규 병렬은 Parallel만 제공, Fork는 레거시 호환 |
| 선택/Details | 노드 선택 시 노드 데이터, 미선택 시 Script 설정. Source Text가 노드 본문에도 표시됨 |
| Choice 추가/삭제 | stable ChoiceId를 기준으로 출력 핀 재구성. 기존 연결은 ID 기준 보존 |
| Branch | case 순서가 실행 우선순위. CASE/DEFAULT는 자동 분기, Choice 출력은 플레이어 선택 |
| Jump | 같은 그래프의 유효 대상 NodeId dropdown. 자기 자신/중복 ID 제외; 실제 jump 연결과 함께 Undo 기록 |
| SubDialogue 이동 | 생성 Script의 `GeneratedSourcePath/GeneratedRuleId`와 등록 원본으로 찾는다. 이름 추측으로 임의 JSON을 열지 않는다 |
| Find Next | NodeId/TextId/화자/원문/Action/SubDialogue 검색·이동 |
| Preview Path | 저작 경로 확인 도구. Parallel을 실제 동시 실행하는 시뮬레이터가 아니며 첫 lane 중심 안내 |
| Localization / Copy Key | 대응 번역 항목으로 이동하거나 키 복사 |
| Refresh Status / Next Issue | 선택 culture의 번역 상태/다음 문제 노드 탐색 |
| Copy/Paste/Cut/Duplicate | 새 NodeId/저작 텍스트 ID 생성, 연결/레이아웃 처리. 복사본이 원본 번역 identity를 무조건 공유하게 하지 않는다 |
| Undo/Redo | 그래프 편집 transaction. 이미 디스크에 공개한 파일/에셋 전체의 Git rollback은 아님 |

연결 설명: NEXT=순차 진행, CASE/DEFAULT=조건 분기, CHOICE=사용자 선택, JUMP TARGET=같은 Script 내 즉시 이동. 핀 색상·표시는 `TerDialogueGraphEditorTypes.cpp`에 있다.

외부 JSON 변경은 watcher로 감지한다. 미저장 semantic/layout/key migration 변경이 있으면 Save/Discard/Cancel로 충돌을 해결한다. Refresh/새 파일 열기/Path 적용에서 사용자의 편집을 조용히 버리지 않는다.

## 3. 원본 JSON 계약

현재 작성 버전은 `schemaVersion: 11`, 런타임/컴파일러 지원 범위는 4–11이다. `Config/Dialogue/TerDialogue.schema.json`은 프로젝트 메타데이터·노드 타입·태그 루트·enum 계약을 제공한다. **임의 JSON Schema 기능 전체를 실행하는 엔진이 아니다.** 실제 검증 권위는 `ParseSource` + `ValidateDialogue` + 프로젝트 schema 검사다.

R8: Line의 `Continue Immediately`는 JSON `continueImmediately` boolean으로 입출력한다(기본 false). schema 11의 `CinematicOnly` + `Timed`에만 true를 허용한다. Writer는 새 schema를 사용하며 CompilerVersion은 10이다. 기존 4–10 원문도 읽지만 컴파일 결과는 최신 schema가 되므로 기존 snapshot은 graph fingerprint 변경으로 거부될 수 있다. 원본 JSON·generated asset의 실제 재컴파일/저장은 사용자가 수행한다.

최소 대사 예:

```json
{
  "schemaVersion": 11,
  "dialogueId": "Example.Greeting",
  "entryNodeId": "Entry",
  "nodes": [
    { "nodeId": "Entry", "type": "Entry", "next": "Greeting" },
    {
      "nodeId": "Greeting", "type": "Line", "speakerId": "Guide",
      "text": { "textId": "Example.Greeting.Line", "source": "안녕하세요." },
      "advancePolicy": "Manual", "next": "End"
    },
    { "nodeId": "End", "type": "End" }
  ]
}
```

이는 형식 예제이지 자동으로 프로젝트에 추가된 파일이 아니다. 등록된 Rule을 통해 컴파일하면 필요한 Speaker를 생성/확인하고 텍스트를 동기화한다. Presentation 블록은 **선택 사항**이다. Dialogue/Line presentation tag를 비워도 다른 계약이 유효하면 컴파일된다.

| JSON 영역 | 대표 필드/의미 |
|---|---|
| Script | schemaVersion, dialogueId, entryNodeId, executionMode, nodes, 선택적 presentation |
| 공통 노드 | nodeId, type; 해당 타입에서 지원하는 next/target 등 |
| Line | speakerId, text(textId/source/arguments), advancePolicy, minimumDisplaySeconds, voiceAsset, presentation |
| Choice | choices 배열: choiceId, text(textId/source/arguments), target |
| Branch | cases(caseId/condition/target), default; ActionResult는 condition.result |
| Jump | target (같은 Script의 NodeId) |
| Action | actionTag, payloadVersion, payload, waitPolicy, timeoutSeconds, resultKey, executionFailureTarget, allowSkip, skipFireAndForget |
| SubDialogue | asset(Script soft object path), 복귀 next, resultExports(자식 키→부모 키) |
| Delay / UI | seconds / visible |
| Parallel | lanes(시작 NodeId 배열), join(Join 또는 Merge NodeId) |
| Join/Merge | next. 독립된 임의 AND/OR 입력 회로가 아닌 Parallel boundary |

외부 도구로 원본을 생성할 때 필드명/지원 버전을 추측하지 않는다. `UITest*.dialogue.json`, `FTerDialogueCompiler::ParseSource`, `STerDialogueGraphEditor::BuildJson`의 읽기/쓰기 왕복을 대조한다. Action payload의 내부 키는 UPROPERTY 이름이고 FVector 등 중첩 타입의 필드 표현은 반사 변환 계약을 따른다.

**FormatBindings는 C++/Details 필드명**이다. JSON은 `text.arguments[]`에 `name/type/provider/key`로 저장한다. node 최상위에 `formatBindings`를 추가해도 같은 계약이 아니다. 예제와 타입 alias는 [05](05_Providers_Presentation_UI_and_Localization.ko.md)에 있다.

### Presentation과 레거시 Parameters

Script presentation은 `styleTag/enterCueTag/exitCueTag`, Line presentation은 선택적 `emotion/presentationCue/enterMotion/textFormat`을 갖는다. textFormat은 `Plain/RichText`; emotion/cue/motion은 프로젝트 schema 태그 루트와 등록된 GameplayTag를 검사한다. EnterMotion/TextFormat은 런타임 PresentationData로 전달된다. 이 선언만으로 카메라/위젯 애니메이션이 자동 재생되는 것은 아니다.

레거시 Action의 두 문자열 입력은 `FieldId`(파라미터 이름)와 `NameValue`(값)이며 JSON의 `parameters: { "Target": "Cube" }`처럼 이름→문자열로 저장한다. 별도 Handler/Receiver가 Parameters를 읽어 의미를 해석한다. 새 연출은 등록된 ActionTag+typed payload를 사용한다. 레거시 `parameters`를 typed payload로 자동 추측·변환하지 않으며 두 표현이 같은 값 계약이라고 설명하지 않는다.

`*.dialogue.layout.json`은 NodeId→좌표 등 **에디터 전용 레이아웃**이다. 런타임 플로/번역 원문/실행 상태 파일이 아니다. Dialogue 원본과 함께 버전 관리하되 원본 include에 잡혀 Script로 컴파일되지 않게 한다.

## 4. NodeId·TextId·ChoiceId

번역 키는 NKM의 **ASCII segmented identifier** 규칙을 따른다. dot으로 구분된 각 segment는 ASCII letter/underscore로 시작하고 이후 letter/digit/underscore를 허용한다. `Node.453...`나 `Node.<GUID>.Text.01`의 숫자로 시작하는 segment는 실패할 수 있다.

현재 자동 생성 규칙:

- NodeId: `Node.G<GUID>`.
- Line TextId: `Text.G<GUID>`.
- Choice TextId: `<안전한 NodeId>.Text_01`, `.Text_02` 등. **`.Text.01`이 아니다.**
- 과거 숫자 선두 segment는 안전한 접두사(`_` 등)로 정규화한다.
- 이미 사용자 지정한 정상 키는 새 생성 규칙으로 임의 변경하지 않는다.

NodeId는 그래프 연결/저장 fingerprint에도 쓰이고 TextId는 번역 identity에 쓰인다. 원문 변경은 같은 TextId를 유지할 수 있지만 키 변경은 번역 연결을 바꾼다. node/choice 순서나 원문으로 매번 새 키를 만들어 기존 PO를 잃게 하지 않는다.

`Migrate Legacy Keys`는 인식 가능한 레거시 자동 생성 패턴만 변환한다. `FNKMTextIdentityMigration`을 경유해 원본, 번역 JSON, PO/archive/manifest identity를 백업·이전하고 번역/fuzzy 상태를 보존한다. 이후 Build All로 LocRes를 재생성한다. JSON에서 키 문자열만 치환하는 우회는 금지한다.

## 5. 저장·컴파일·번역 동기화 단계

```text
RuleSet/Schema/Inventory 확인 + 공개 잠금
 → 원본 파싱(임시 DataAsset; 기존 패키지 변경 전 검증)
 → 전체 RuleSet의 DialogueId/출력 경로 충돌 검사
 → Speaker 참조 해결/필요한 생성 + 번역 이름 record 수집
 → Script runtime validation
 → 파일·에셋 캡처 → 생성 패키지 저장
 → Dialogue LocalizationAdapter.Sync
      → 없으면 번역용 Dialogue.json 초기 생성
      → dialogue-owned text 갱신/정리 + 기존 번역 보존
      → 프로젝트 StringTable 동기화
 → write journal 기록 + Commit
```

- `Save JSON`은 원본+layout 저장이다. `Save + Compile`은 원본 공개와 컴파일/번역 동기화까지 묶는다.
- `FTerDialogueCompiler::CompileFile/CompileSource/CompileRuleSet`은 편집기와 Commandlet이 공유한다.
- raw compiler 호출만 하고 adapter를 생략하면 Script는 존재해도 StringTable이 최신이 아닐 수 있다.
- UpToDate는 source/schema hash, compiler version, RuleId, 출력 경로, 테이블, 화자 메타데이터 등 조건이 맞고 대상 패키지가 dirty가 아닐 때만 성립한다.
- 생성 경로에 다른 클래스 에셋이 있거나 생성 에셋이 미저장 상태면 실패한다. 사용자의 dirty 패키지를 덮어쓰지 않는다.
- Speaker 이름은 처음 기본값을 만들되, 이후 번역 저작에서 수정한 이름을 매 컴파일마다 SpeakerId로 덮어쓰거나 대사 제거와 함께 자동 삭제하지 않는다.
- 단일 원본 컴파일도 프로젝트 전체 출력 충돌을 검사한다. 파일명만 같다고 출력 경로가 유일하다고 가정하지 않는다.

생성 Script의 editor-only 메타데이터: `GeneratedSourcePath`, `GeneratedRuleId`, `GeneratedSourceHash`, `GeneratedSchemaHash`, `GeneratedAssetPath`, `GeneratedCompilerVersion`, `LastCompileResult`. 이는 원본 탐색/캐시/진단 정보이며 런타임 세이브 데이터가 아니다. 새 필드명은 해당 헤더를 확인한다.

## 6. 공개 트랜잭션·복구·소스 컨트롤

공용 `FNKMLocalizationPublishTransaction`을 사용한다. Dialogue 전용의 별도 불완전 rollback을 만들지 않는다.

| 작업 | 계약 |
|---|---|
| Begin | Localization target의 프로세스 간 잠금/복구 상태 검사 |
| CaptureFile / CaptureAsset | 기존/새 파일·패키지를 쓰기 전에 기록. 외부 수정 보호 포함 |
| RecordFileWrite(s) | 우리가 실제 변경한 내용을 journal에 기록 |
| parent transaction | 여러 compile/sync 결과를 최상위 공개에 묶는다 |
| Commit | 모두 성공할 때만 완료. Git commit이 아니다 |
| Rollback / 미Commit 소멸 | 캡처한 변경 복구. 실패 원인을 숨기거나 성공 처리하지 않는다 |

Build All 실행 중 Dialogue 공개는 거부된다. 파일 쓰기 실패/checkout 실패/lock·journal 오류를 무시하고 DataAsset만 갱신하지 않는다. commandlet의 자식 프로세스도 공개 수명과 연동되어야 한다.

readonly 또는 source-controlled 파일은 기존 provider를 통해 checkout한다. 소스 컨트롤을 임의 해제하거나 chmod로 모든 파일을 쓰기 가능하게 바꾸지 않는다. `.git/index.lock`은 Dialogue 공개 잠금과 별개다.

## 7. Path Settings와 원본 누락 보호

`Project Settings → Game → Ter Dialogue Authoring`에는 RuleSet 파일 위치가 있다. Dialogue Editor의 `Path Settings`는 각 rule의 네 경로를 직접 편집한다.

| UI 필드 | 입력 예 | 종류 |
|---|---|---|
| Source JSON folder | `Content/Ter/Localization/Dialogue/Source` | 프로젝트 상대 디스크 폴더 |
| Dialogue assets | `/Game/Ter/Localization/Dialogue/Scripts` | Unreal long package root |
| Speaker assets | `/Game/Ter/Localization/Dialogue/Speakers/Test` | Unreal long package root |
| Localization JSON file | `Content/Ter/Localization/Source/Dialogue.json` | 프로젝트 상대 디스크 파일 |

`/Game/...`를 JSON 디스크 경로에 넣거나 `/Content/...`를 프로젝트 상대 경로로 넣지 않는다. 새 빈 source directory를 설정할 수 있고 Apply 과정에서 필요한 디렉터리를 만들며, 첫 번역 JSON은 첫 성공 컴파일·동기화 때 생성한다. **존재하지 않는 번역 JSON 때문에 초기 설정을 무조건 막는 구조가 아니다.**

기존 원본이 있는 경로를 바꾸는 경우는 다르다. 파일을 먼저 복사/이동한 후 `Validate + Apply`한다. 이전 루트의 재귀 JSON(레이아웃 포함), 기존 번역 원문, 기록된 원본이 새 위치에도 있어야 한다. 설정 UI가 파일/에셋을 자동 이동하지 않는다. PO/LocRes 출력 경로는 NKM Localization 설정이 소유한다.

`<RuleSetPath>.inventory.json`은 파일 존재 기록이다. 원본/레이아웃/번역 JSON/PO 기록을 사용해 이전 폴더가 사라진 후에도 누락을 감지한다. 이전 원본이 없는 것을 빈 프로젝트로 해석하여 번역을 무더기 제거하지 않게 한다. 경로 오류를 없애려고 inventory를 삭제/비우지 않는다. 실수로 잃은 원본은 백업/소스 컨트롤에서 복구해야 하며 생성 DataAsset을 원본의 완전한 대체물로 간주하지 않는다.

경로 해석은 `TerDialogueProjectPaths::Resolve`가 UE의 상대 ProjectDir를 먼저 절대화한 뒤 Normalize/Collapse한다. 체크아웃이 이동해도 옛 PC의 `C:/Users/...`를 하드코딩하지 않는다. project-inside 검사를 비활성화하는 우회도 하지 않는다.

## 8. JSON 삭제·복구·stale 생성 에셋

- `Delete JSON`은 미저장 변경 확인 + 명시적 삭제 확인을 한다.
- `Saved/TerDialogue/Deleted/<GUID>/<파일명>`에 복구 사본을 만든다.
- 원본과 inventory 변경을 publication에 묶고 `ForgetSource`로 해당 원본 기록만 제거한다.
- **생성 Script/Speaker/StringTable/번역/레이아웃을 함께 자동 삭제하지 않는다.**
- 열린 Graph/Details 참조를 정리해 삭제된 UObject 메모리를 Slate가 읽지 않게 한다.
- `Restore Deleted JSON`은 현재 에디터 인스턴스가 기억하는 최근 사본을 복구하며 기존 파일을 덮어쓰지 않는다. 재시작 후에는 Saved 백업/소스 컨트롤로 복구한다.
- `Clean Stale Assets`는 별도 탐색·검토·확인 단계다. soft reference, 테스트 코드, Rule metadata, AssetRegistry 참조를 먼저 확인한다.

파일 목록에서 사라졌다는 이유만으로 생성 에셋과 번역을 제거하지 않는다. Source tree 필터 결과를 stale 판단 기준으로 사용하지 않는다.

## 9. 에디터 변경 시 필수 동반 검사

노드/필드 추가는 enum/데이터 → ParseSource → BuildJson → graph pin/schema/Details → runtime validator → runtime execution → source migration/cache version → 테스트 순으로 영향 범위를 확인한다. runtime-only 또는 palette-only 변경은 완성 구현이 아니다.

`FInstancedStruct` 타입 변경과 FormatBinding property customization의 크래시 경계는 [07](07_Direction_Limitations_and_Change_Checklist.ko.md), 실제 시험 명령과 스키마 이전 dry run은 [06](06_Testing_and_Diagnostics.ko.md)을 따른다.
