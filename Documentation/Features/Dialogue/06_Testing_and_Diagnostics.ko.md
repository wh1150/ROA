# 06 — 재현·자동화·Commandlet·패키징·장애 분석

이 문서의 명령은 **후속 구현 작업을 위한 실행 안내**다. 이번 인수인계 문서 작성에서 빌드/Compile/자동화/게임 실행을 새로 수행하지 않았다. 읽은 과거 로그를 새 검증 결과로 보고하지 않는다.

## 1. 작업 시작 시 확인

```powershell
git -c safe.directory=C:/Ter status --short
git -c safe.directory=C:/Ter log -5 --oneline
rg --files Source/TerGame/Dialogue Source/TerDialogueEditor
Get-Process UnrealEditor,UnrealEditor-Cmd -ErrorAction SilentlyContinue
```

현재 세션의 사용자/저장소 owner가 달라 Git dubious ownership 오류가 나면 위처럼 **명령 단위** safe.directory를 쓸 수 있다. 사용자 전역 Git 설정을 불필요하게 변경하지 않는다.

NarshaMCP의 현재 도구 인터페이스를 발견하고 `ue_check_health(project_root=...)`로 상태를 확인한다. indexed symbol/PDB가 오래됐으면 소스/직접 빌드로 검증을 좁힌다. 이 문서 작성 중 health는 10초 timeout이었으므로 live 에디터 검증 완료를 주장하지 않는다.

UI를 직접 조작하거나 캡처하지 않는다. 도구가 열린 창/PIE 때문에 차단되면 해당 상태를 사용자에게 알리고 닫기/정지를 요청한다. DLL 재빌드가 필요하면 사용자가 저장 후 에디터를 종료해야 한다. 강제 종료하지 않는다.

## 2. 에디터 타깃 빌드

예시는 C:/Ter 체크아웃이다. 다른 PC에서는 실제 프로젝트/엔진 경로로 대체한다. 로그명은 매 실행 고유하게 만든다.

```powershell
& 'C:/Program Files/Epic Games/UE_5.8/Engine/Build/BatchFiles/Build.bat' `
  TerGameEditor Win64 Development '-Project=C:/Ter/TerGame.uproject' `
  -NoHotReloadFromIDE '-Log=C:/Ter/Saved/Logs/DialogueBuild_<run>.log'
```

native USTRUCT/UPROPERTY/클래스 구조 또는 Commandlet을 바꾼 뒤 Live Coding만으로 성공 판정하지 않는다. 새 Commandlet 프로세스는 **디스크 DLL**을 읽는다. 에디터를 닫은 정상 빌드가 필요하다. exit code, UHT/UBT 오류, `Result: Succeeded`를 함께 확인한다.

### 2026-10-08 머지의 ISequencer 캐시 문제

TerEditor의 Sequencer/CurveEditor 의존성이 소스에는 있었지만 UBT의 이전 Rules/makefile/response include가 남아 ISequencer.h 오류가 발생한 사례가 있다. `-ForceRulesCompile -NoUBTMakefiles`만으로 해당 상황이 해결되지 않았고, **TerEditor.Build.cs의 mtime만 갱신**해 UBT makefile 무효화를 유도한 재빌드가 성공했다. 코드 내용은 변경하지 않았다.

이 증상을 만났다고 즉시 include의 절대 경로를 추가하거나 유효한 모듈 의존성을 중복 추가하지 않는다. 먼저 Build.cs, actual response/include, cached makefile invalidation 로그를 대조한다. 광범위 Intermediate/Saved 삭제나 모든 사용자 파일 원복은 금지한다.

## 3. Native/Editor 자동화

관련 최소 머지 회귀 필터:

```powershell
& 'C:/Program Files/Epic Games/UE_5.8/Engine/Binaries/Win64/UnrealEditor-Cmd.exe' `
  'C:/Ter/TerGame.uproject' -nullrhi -unattended -nosound -nop4 `
  '-ExecCmds=Automation RunTests Ter.FrontEnd.ExperienceIsolation+Ter.Dialogue.LetterBox.TerUILayerPipeline+Ter.Dialogue.Authoring' `
  '-TestExit=Automation Test Queue Empty' `
  '-ReportExportPath=C:/Ter/Saved/Tests/DialogueRegression_<run>' `
  '-abslog=C:/Ter/Saved/Logs/DialogueRegression_<run>.log'
```

`+`는 복수 필터다. 전체 Dialogue 회귀는 ExecCmds를 `Automation RunTests Ter.Dialogue`로 바꾸고 필요하면 FrontEnd/Experience/NKMLocalization 관련 필터를 추가한다. **테스트 일부는 파일·패키지를 생성/변경**할 수 있다. 실제 project source 검사와 migration/publication 테스트 범위를 먼저 읽고 기존 dirty 데이터와 충돌하지 않게 한다.

exit 0만 보지 말고 `index.json`의 succeeded/succeededWithWarnings/failed/notRun, 각 test error와 process log를 확인한다. 다른 실패를 제외하려고 filter를 좁혔다면 좁힌 범위를 보고한다.

| 필터/소스 | 다루는 계약 |
|---|---|
| `Ter.Dialogue.Runtime` / TerDialogueRuntimeTests.cpp | Provider/형식/choice/subdialogue/태그/메시지/Timed |
| `Ter.Dialogue.Playback` / TerDialoguePlaybackTests.cpp | deferred lifecycle, owner/world/readiness, preload, delay, parallel, visibility, 취소·재진입 |
| `Ter.Dialogue.Results` | typed QTE/상관관계, skip frozen requests/watchdog, scopes/exports, checkpoint 결과, editor field 후보 |
| `Ter.Dialogue.Presentation` / TerDialoguePresentationTests.cpp | grapheme, Timed, stale token, voice, detach·재시작 |
| `Ter.Dialogue.LetterBox` | Blueprint binding, input, layer pipeline, choice branch, UI 복원/이전 대사 |
| `Ter.Dialogue.Save` / TerDialogueSnapshotTests.cpp | nested save/serialize, fingerprint, rollback, async disk reload, hidden Timed |
| `Ter.Dialogue.Compiler` / Editor Tests | source/schema/parser/semantic/hash/경로 |
| `Ter.Dialogue.Editor` | 초기 JSON, Provider BP 발견, path/inventory, source tree, jump, migration |
| `Ter.Dialogue.Authoring` | FString header 안전 읽기, palette/parallel/delay/visibility |
| `Ter.Dialogue.Actions` | reflected typed payload roundtrip/검증/에디터 |
| `Ter.Dialogue.Localization` | 원본↔번역 JSON, 노드 번역 상태 |
| `Ter.Dialogue.Hardening` | publication/ownership, legacy correlation, strict text/대소문자 인자 |
| `Ter.Dialogue.UITest` | 실제 저작 테스트 그래프의 노드·경로 coverage |
| `Ter.FrontEnd.ExperienceIsolation` | 외부 main menu 보존/테스트 policy 분리 |

`PalettePreservesForkAndParallel`이라는 테스트 이름이 남아 있지만 현재 assertion은 **팔레트에서 Fork 제외 + legacy Fork 호환 + Parallel 생성**을 검증한다. 이름만 보고 Fork를 다시 노출하지 않는다.

## 4. DialogueCompile Commandlet

다음은 **콘텐츠 변경 작업**이며 에셋/번역 JSON/StringTable을 갱신한다. 검토 없이 진단용 read-only 명령처럼 실행하지 않는다. 닫힌 에디터, 원본/백업/소스 컨트롤, RuleSet 전체 원본 상태를 먼저 확인한다.

```powershell
& 'C:/Program Files/Epic Games/UE_5.8/Engine/Binaries/Win64/UnrealEditor-Cmd.exe' `
  'C:/Ter/TerGame.uproject' -run=TerDialogueCompile `
  '-RuleSet=Config/Dialogue/DialogueRules.json' -unattended -nullrhi -nosound -nop4 `
  '-abslog=C:/Ter/Saved/Logs/DialogueCompile_<run>.log'
```

- 정상 완료 로그: `Dialogue compile completed: compiled=... up-to-date=... total=...`.
- 실패는 Rule/source/compile/localization/publication 각각의 오류로 기록되고 1 반환.
- rule source inventory 검사를 우회하지 않는다.
- `-NoStringTableSync`는 table 공개를 생략하는 옵션이지 전체 runtime/번역 검증을 완료하는 옵션이 아니다.
- CompileCommandlet은 PO Export/LocRes 완료를 대신하지 않는다.

### Schema 원본 이전

```powershell
# 원본/에셋을 바꾸지 않는 계획. Saved audit 파일은 생성한다.
& 'C:/Program Files/Epic Games/UE_5.8/Engine/Binaries/Win64/UnrealEditor-Cmd.exe' `
  'C:/Ter/TerGame.uproject' -run=TerDialogueCompile -MigrateSources `
  '-RuleSet=Config/Dialogue/DialogueRules.json' `
  '-MigrationReport=Saved/DialogueMigration/Audit_<run>.json' `
  -unattended -nullrhi -nosound -nop4
```

계획/원본 보존을 확인하고 **사용자에게 필요한 변경 범위가 승인된 경우** 같은 명령에 `-Apply`를 추가한다. Apply는 백업·schema 이전·컴파일·번역 sync·publication commit을 묶는다. Git commit은 아니다. `-Apply`만 단독 사용하면 오류다. report는 `Saved/DialogueMigration` 아래여야 한다.

구버전 Snapshot은 이 명령이 자동 변환하지 않는다. 보고서의 checkpoint policy를 확인하고 게임 Save 호환 정책을 별도로 결정한다.

## 5. 실제 UI 테스트 레벨과 치트

PIE/Game은 `/Game/Ter/UI/L_UITest`를 사용한다. 현재 Script 원본은 `Content/Ter/Localization/Dialogue/Source/Test/`, 생성 에셋은 `Scripts/Test/` 아래다. 테스트 Actor가 Receiver/SubSystem/Session/Runner/Controller 관계와 큐브·라이트 이벤트를 검증한다.

원본 fixture는 `UITestAllNodes`, `UITestChild`, `UITestNested`, `UITestTimeout`, `UITestExpandedNodes`, `UITestResult`, `UITestQTE`, `UITestSkip`, `UITestQTEAndSkip`다. Child/Nested는 부모 호출·복귀용이다. 기본 Actor는 START의 `StartInCurrentLevel` 메시지를 구독해 시작하며 smoke flag에서는 UI 준비 후 해당 자동 suite를 실행한다. Actor/레벨/Experience 연결을 함께 확인한다.

| 명령 | 목적 |
|---|---|
| `TerDialoguePlay UITestAllNodes` | 기본 전체 노드 수동 경로 |
| `TerDialoguePlay UITestExpandedNodes` | Delay/Hidden/Parallel/Join/Merge |
| `TerDialoguePlay UITestResult` | 반환 결과 분기 |
| `TerDialoguePlay UITestQTE` | 성공/실패/입력 만료/명시 Skip 선택 |
| `TerDialoguePlay UITestSkip` | 큐브 endpoint 적용 후 skip ACK |
| `TerDialoguePlay UITestQTEAndSkip` | 통합 결과/스킵 회귀 |
| `TerDialoguePlay /Game/.../PDA_Name.PDA_Name` | compiled Script 직접 경로 |
| `TerDialogueTestAll`, `TerDialogueTestAllAuto` | 기본 suite 수동 시작/자동 검증 |
| `TerDialogueTestExpandedAuto` | 확장 suite 자동 검증 |
| `TerDialogueTestQTEAuto` | 통합 결과/스킵 5경로 자동 검증 |
| `TerDialogueQTEInput true/false` | 테스트 QTE 성공/실패 입력 주입 |
| `TerDialogueSkip` | 현재 테스트/세션 명시적 skip |
| `TerDialogueNext`, `TerDialogueChoose <ChoiceId>` | 진행/선택 명령 |
| `TerDialogueStatus`, `TerDialogueStop` | 상태/중지 |

치트는 non-Shipping 개발용이다. 이름 해석은 UITestActor에 위임하거나 `Scripts/Test/PDA_TerDialogue_<name>` 규칙을 쓴다. 전역 DialogueId/GameplayTag catalog가 아니다. 빈 Play는 코드상 NewDialogue 기본 경로를 사용하지만 현재 원본/참조가 남아 있는지는 별도로 확인한다.

`TerDialogueTestChoices`는 transient script + 별도 레거시 Choice/Action fixture다. 관리형 typed Receiver/preload/QTE 전부를 검증했다고 해석하지 않는다.

### suite의 필수 관찰

- Line→Choice에서도 이전 대사/화자가 남고 label이 버튼에 표시되는가.
- 선택 옵션별 큐브 움직임·후속 대사가 다른가.
- Wait는 실제 연출 끝 뒤 진행, Forget는 진행과 연출이 겹치는가.
- Action timeout은 기술적 실패이며 stale 완료를 받지 않는가.
- Sub/중첩 Sub의 Return/End가 정확한 부모/lane next로 복귀하는가.
- Delay 중 Stop/재시작, Hidden/CinematicOnly, Join 양쪽 완료, Merge 패자 취소·늦은 ACK 거부.
- QTE Success/Failure/Expired는 정상 Completed+결과로, technical timeout은 TimedOut으로 분리되는가.
- Skip은 endpoint 적용→Skipped ACK→결과 Branch 순서이며 QTE 일반 입력을 먹지 않는가.

## 6. Headless 게임 smoke

```powershell
& 'C:/Program Files/Epic Games/UE_5.8/Engine/Binaries/Win64/UnrealEditor-Cmd.exe' `
  'C:/Ter/TerGame.uproject' '/Game/Ter/UI/L_UITest' `
  -game -nullrhi -unattended -nosound -nop4 -TerDialogueQTESmoke `
  '-abslog=C:/Ter/Saved/Logs/DialogueQTESmoke_<run>.log'
```

flag를 `-TerDialogueSmoke`(기본), `-TerDialogueExpandedSmoke`(확장)로 바꿀 수 있다. suite report는 공통 `Saved/Tests/DialogueSmoke.txt`를 덮어쓰므로 **동시에 여러 suite를 실행하지 않는다**. 로그는 고유명으로 보존한다. 정상 pass/fail 또는 timeout 후 종료하도록 테스트 Actor가 구현되어 있다.

nullrhi/nosound는 플로·등록·결과·UI stack 구조를 검증할 수 있으나 실제 픽셀/한글 폰트 clipping/음성 출력 보증은 아니다. 테스트 코드/필터/flag 존재를 매번 현재 소스에서 확인한다.

## 7. 검증 증거의 최신 범위

다음은 문서 작성 시 **기존 파일을 읽어 확인한 결과**다. 후속 커밋에서는 다시 실행해야 한다.

| 일시/근거 | 관찰 | 보증하지 않는 범위 |
|---|---|---|
| 2026-10-08 KST, `Saved/Logs/MergeDialogueDevelopBuildRefreshed_20261008.log` | TerGameEditor build `Result: Succeeded` | Shipping/플랫폼 전체 |
| `Saved/Tests/MergeDialogueDevelop_20261008/index.json` | 관련 7 tests, warnings/failed/notRun 0 | 전체 Ter.Dialogue 회귀 |
| `Saved/Logs/MergeDialogueDevelopSmoke_20261008.log` | UI Experience의 통합 QTE/skip 실제 game smoke PASS | 한글 렌더링/외형/production QTE HUD |
| `Saved/Tests/DialogueSmoke.txt` | passed=true checks=35 failures=0 timeout=false | 보고서가 이후 suite로 덮어써질 수 있음 |
| 과거 `DialogueMigrationVerification.md` | 이전 시점 cook/package·culture 검증 기록 | 현행 모든 schema10/QTE/Skip 기능의 패키징 완료 |

엔진 로그의 UTC `2026.10.07-21:...`는 KST 2026-10-08 오전이다. 파일명 날짜와 UTC 로그를 모순으로 해석하지 않는다. Saved는 Git에 없을 수 있으므로 다른 PC에서 근거 파일이 없다면 이전 기록으로만 취급한다.

## 8. 장애 진단 표

| 증상 | 먼저 확인할 곳/계약 |
|---|---|
| Source root missing/outside / RuleSet must remain inside | 프로젝트 절대 base 정규화, 디스크 path와 /Game 구분, RuleSet·SourceRoot 실제 존재 |
| 경로 변경 후 원본 누락 | inventory 상대 파일, layout, 번역 JSON/PO 사본; 생성 에셋으로 무시하지 않음 |
| Could not save rule or backup | 실제 write 경로/parent/readonly/checkout/backup/journal/lock 오류 |
| NKMLOC_FILE_READ Dialogue.json | 첫 compile/sync 성공 여부, 번역 JSON 경로; 그래프 JSON으로 대체하지 않음 |
| NKMLOC_INDEX_EMPTY / 23% | 통합 원문 index/gather 대상 없음 또는 잘못된 source root; PO 출력 단계 이전 |
| Import exit 3 / 38% | Commandlet 상세 로그, 기존 manifest/archive/PO 완전성, 초기 Import skip 정책, 디스크 DLL 최신 여부 |
| No PO/Missing 표시만 남음 | 실제 검사 tooltip path, Target reload/선택 포인터, 파일 존재/문화 폴더 |
| ASCII segmented identifier | numeric-first segment/과거 Choice .Text.01; identity migration 필요 |
| Provider dropdown 안 보임 | interface/class/CDO descriptors/AssetRegistry/Blueprint compile·save/catalog |
| FormatBinding CastFieldChecked | ArgumentName은 FString. PropertyHandle typed getter도 FString이어야 함 |
| StructUtilsEditor AV | FInstancedStruct 재초기화로 Details가 읽는 주소를 폐기했는지; deferred refresh/수명 확인 |
| Prepare timeout | Policy.RequiredActions receiver exact owner/target 등록, Prepare Pending ACK, UI/Localization readiness |
| Action stuck | listener + registry 모두 존재, 요청 Target/CompletionOwner, RequestId/generation/타입/기한 |
| Skip 안 됨 | schema/node/receiver 허용, Skip listener, frozen ID/ACK, QTE consumes input |
| 선택지/후속 대사 잘못 진행 | PresentationId, stable ChoiceId/pin, wait/forget, line cache/session generation |
| parallel completion 잘못됨 | lane Runner/RequestId 구별, boundary 구조, payload copy, owner cleanup, late callback |
| packaged 에셋 missing | PrimaryAsset scan/cook, soft class/provider/child, LocalizationPaths/cultures, Action Outer |

현재 startup의 `/Game/Ter/UI/TargetInfo/M_TargetInfoLeader` 누락은 별도 TargetInfo/HUD 영역이다. Dialogue smoke가 통과했다고 이 문제가 해결됐다고 보고하거나 Dialogue 요청 중 해당 에셋을 임의 교체하지 않는다.

## 9. 후속 작업 보고 양식

1. 재현 증상/입력/실제 로그.
2. 원인·변경한 파일/에셋과 유지한 계약.
3. 실행한 build/filter/smoke/commandlet + 결과 경로/수치.
4. 실행하지 못한 검사와 이유, 아직 남은 위험.

검증 불가를 성공으로 바꾸지 않는다. 저장·마이그레이션·삭제는 원본 보존과 복구 경로까지 검증해야 한다.
