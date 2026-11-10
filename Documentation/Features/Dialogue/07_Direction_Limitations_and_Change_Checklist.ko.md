# 07 — 유지할 방향성·미구현 경계·후속 변경 지침

아래는 현재 코드 계약과 사용자 의도를 구분해 기록한 것이다. **후속 후보는 자동 구현 승인이나 확정 일정이 아니다.** 요청 없이 모든 확장을 시작하지 않는다.

## 1. 유지해야 할 구현 방향

- **데이터 기반 저작:** JSON/노드 그래프는 같은 콘텐츠의 두 편집 표현이고 런타임은 compiled DataAsset이다. Editor/JSON parser를 패키지 게임에 넣지 않는다.
- **대화와 연출의 공통 흐름:** Line/Choice는 화면 대화, Action/Delay/Branch/SubDialogue/Parallel은 게임 연출 흐름이다. CinematicOnly/SetUIVisibility로 UI 없는 사용도 지원한다.
- **관리형 재생:** World Subsystem→Session→root/lane Runner. 실제 연출과 게임 자원은 Receiver. 책임을 한 거대 DialogueManager에 합치지 않는다.
- **타입 계약:** ActionTag→request/result schema, ProviderId→class/value descriptor. 임의 문자열 네임매칭으로 모든 property/function을 호출하지 않는다.
- **현대식 입력:** 아무 키/마우스로 Manual 진행, typing reveal와 advance 분리, Choice는 선택, QTE 입력은 별도 소비. 불필요한 Next 버튼을 되살리지 않는다.
- **번역 통합:** Dialogue→Source JSON→StringTable→Unreal Target/PO/LocRes. UI의 직접 StringTable/DataTable FText에는 JSON을 강요하지 않는다.
- **원본 보호:** inventory, publication transaction, source control, 백업, 실패 rollback을 유지한다. missing source를 빈 콘텐츠로 간주해 번역을 삭제하지 않는다.
- **프로젝트 명명:** Dialogue/TerUI 게임 이름은 Ter, GameplayTag는 `Ter.<도메인>...`. NKMLocalization은 현재 공용 플러그인 이름이며 요청 없이 전부 Ter로 재명명하지 않는다.
- **테스트 격리:** L_UITest/명시적 BP_TerUITestPolicy. develop 전역 기본 Policy/HUD 설정 유지, 외부 레벨 비침범.
- **도구 사용:** Computer-Use/스크린샷/직접 UI 제어 금지. NarshaMCP·파일·빌드·로그로 작업한다.

## 2. 현재 기능과 없는 기능

| 영역 | 현재 구현 | 없는 것/주의 |
|---|---|---|
| 실행 진입 | Script soft ref로 PlayDialogue, Play/Stop 메시지, owner 회수 | 일반 DialogueId/GameplayTag→Script 카탈로그 |
| Subsystem 로드 | Game/PIE World 자동 생성 | Experience에서 subsystem class를 수동 로드해야 한다는 요구 없음 |
| 프리로드 | RequiredActions 수동, Ready receiver, Prepare Pending ACK | 그래프 전체 의존성 자동 추출/manifest/bundle/receiver factory |
| 도중 로드 | Receiver가 Action 내 async load 후 Wait ACK | 전용 Load/Unload graph node, 전역 공유 residency manager |
| 병렬 | structured Parallel+Join/Merge, nested/control-only sub | 임의 DAG 멀티입력 회로/XOR join, 병렬 Line/Choice/UI owner |
| 결과/QTE | typed request/result+Outcome+Branch+Skip | 범용 production QTE HUD/입력 패턴/보상/재시도 서비스 |
| Skip | frozen request set, receiver 최종 상태+ACK, watchdog | 세션 전체 그래프 임의 점프/월드 자동 rollback |
| 저장 | stable persistent Line/Choice Snapshot v3, 완료 결과/로컬 값 | live Action/QTE/parallel 체크포인트, managed Session restore entry point |
| Provider | class descriptor dropdown + runtime instance | 클래스의 모든 property를 자동 노출/인스턴스 자동 생성하는 게임 DI |
| 음성 | optional async SoundBase 재생/오류 통지 | voice 길이 자동 Timed 동기화, lip sync/VO 자산 제작 서비스 |
| 이벤트 대사 | CinematicOnly Timed Line 자막 메시지, continueImmediately, 단일 표시·최상위 End 대기 | 자막 위젯, 자동 대사 큐, Parallel 갈래 Line, 별도 Script 시작 Action, 즉시 진행 중 snapshot |
| UI metadata | style/cue/emotion/motion 전달, Plain/RichText 타이핑 모드 | LetterBox의 모든 태그 애니메이션 자동 실행/RichTextBlock decorator 렌더링 |
| 네트워크 | 로컬 GameplayMessageSubsystem + world 필터 | RPC/replicated session authority/multiplayer choice 합의 |
| 게임 UI | primary local player 세션 Dialogue, TerUI policy/layer | 두 번째 local player managed UI(현재 거부)/여러 플레이어 presentation 공유 |

Dialogues를 다른 콘텐츠 ID나 태그로 재생하는 확장을 요청받으면 Unreal AssetManager의 PrimaryAssetId/catalog를 활용할 수 있다. 단, 현재 asset 기본 이름과 DialogueId가 다르다. 태그는 실행 요청 도메인/기능 분류, content ID는 특정 Script identity로 분리하는 설계가 가능하다. **이는 후속 설계 후보**이며 현재 Cheat의 파일명 규칙을 production registry로 승격하지 않는다.

## 3. 리시버 종속성/로드 확장 시 기준

기존 OnDemand/PreloadBeforePlay를 먼저 활용한다. Dialogue Editor에서 특정 animation/material/sequence를 직접 소유하게 만들기보다 Receiver 계약에 soft asset/resource descriptor를 둔다.

요청 범위에 따라 추가 설계를 검토할 지점:

1. root/child/control-only sub에서 필요한 ActionTag/자원 계약을 안전하게 수집하는 compiler manifest.
2. Receiver가 자신의 태그·payload로 정확한 자원 목록/bundle을 결정하는 preflight contract.
3. Experience preload와 dialogue lifetime의 명시적 acquire/release, 여러 세션 공유 자원의 수명.
4. OnDemand 중 로드 실패/timeout/cancel/world end와 stale callback 처리.
5. cook에서 soft dependency 누락을 막는 검증과 비용/진행률 노출.

`PrepareDialogue` 메시지를 새로 만드는 것이 필수는 아니다. 현재 interface+ready registry+completion API가 준비 장벽이다. 이벤트 버스로 중복 preload 프로토콜을 추가하면 소유권/타임아웃/결과를 두 경로에서 관리하게 되는 위험이 있다. 실제 요구를 먼저 확인한다.

## 4. 크래시 재발 방지 경계

### FString ArgumentName의 typed property getter

사용자가 Format 인자를 추가할 때 `CastFieldChecked` assertion이 난 원인은 `FTerDialogueFormatBinding::ArgumentName`(FString)을 customization이 FName으로 읽는 타입 불일치였다. 현재 `CustomizeHeader`는 `FString Name`, `GetValue(Name)`, 유효 property handle 검사로 수정됐다. 테스트 `Ter.Dialogue.Authoring.FormatBindingHeaderReadsStringArgument`가 이를 커버한다.

표시 label을 구현할 때 reflected property의 실제 C++ 타입을 확인한다. FName/FString 표시 결과가 비슷하다는 이유로 getter를 바꾸지 않는다. Slate lambda는 그리기 때 반복 호출되므로 invalidate된 handle도 확인한다.

### FInstancedStruct와 Details lifetime

ActionTag/type 변경, source reload/delete, graph rebuild가 기존 Details의 구조체 메모리를 폐기하면 StructUtilsEditor/PropertyEditor/Slate가 오래된 주소를 읽을 수 있다.

현재 방어 방향:

- 같은 payload 타입은 기존 storage를 유지하여 기본값을 적용한다.
- 타입 변경 시 property editing을 끝내고 deferred ActiveTimer/ForceRefresh로 Details를 재구성한다.
- Graph/대상 UObject를 교체·삭제하기 전에 Details selection 참조를 비운다.
- custom option/dropdown에서도 invalid property handle/객체 상태를 검사한다.

기존 AV의 모든 클릭 경로가 live 에디터로 재현·검증된 것은 아니다. 이 조치만으로 StructUtils 관련 크래시가 전부 해결됐다고 단정하지 않는다. 새 증상이면 minidump/전체 call stack/Action schema 구조/발생 조작을 먼저 확보하고 현재 수명 처리를 확인한다. GC keep-alive나 예외 무시로 잘못된 구조체 주소를 숨기지 않는다.

## 5. 버전·identity·호환성 정책

| 버전 | 현재 | 바뀔 때 필요한 작업 |
|---|---|---|
| RuleSet version | 1 | 경로/Rule parser·migration 계약 |
| source schema | 11 (지원 4–11) | source parser/writer/schema/migration/generated validator |
| CompilerVersion | 10 | 출력 의미 변경 시 증분 캐시 무효화 |
| Snapshot | 3 | serializer/fingerprint/game save 호환·명시 restart/migration |
| Action request/result | schema별 독립 version | Settings/Receiver/parser/result serializer/기존 콘텐츠 |

일반 schema 확장을 compiler version 숫자만 올려 처리하지 않는다. 반대로 모든 필드 추가마다 원문 번역 키를 재발급하지 않는다. v5=format bindings, v6=typed action, v7=Delay/Cinematic, v8=UI visibility, v9=structured parallel, v10=results/skip, v11=Timed Line 즉시 진행 확장의 구분을 고려한다.

Fork는 legacy JSON/enum 호환을 위해 남아 있다. 팔레트에서는 제거됐다. 기존 UITestExpandedNodes에 Fork JSON이 있다고 신규 팔레트에 다시 추가하지 않는다. enum을 삭제/순서 변경하여 기존 uasset serialization을 깨뜨리지 않는다. 레거시 Fork 원본 정리는 별도 source migration 요청에서 수행한다.

키 migration은 original/translation/PO/archive/manifest를 함께 이전한다. source hash/editor layout/runtime fingerprint/translation identity는 목적이 다르므로 하나의 hash나 이름으로 통일하지 않는다.

## 6. 비동기·재진입·수명 불변식

- UObject/GameplayMessage/완료 API는 게임 스레드. worker 결과를 main thread에 돌린다.
- dispatch 전에 pending tracking/timer/result slot을 준비해 동기 Receiver ACK를 허용한다.
- 외부 delegate/message/interface 호출 후 세션 상태/generation을 다시 확인한다.
- SessionId/ActionRequestId/SkipRequestId/PresentationId를 서로 대체하지 않는다.
- Receiver registry generation이 바뀌면 이전 작업의 ACK는 새 계약이 아니다.
- Stop/Merge 패자/World end 이후 stale timer/load/callback은 새 노드를 실행하지 않는다.
- payload borrowed pointer를 비동기 보관하지 않고 GC 추적 가능한 owned 값으로 복사한다.
- 정상 Release가 Forget를 임의 중단하지 않도록 job이 resource handle을 보유한다.
- Session은 terminal map에서 제거되므로 호출자가 보관하지 않으면 terminal 조회가 불가능하다.
- shared Context/Provider를 lane들이 같이 읽는다. game-state mutation 경쟁은 Receiver 계약으로 해결한다.

## 7. 변경 유형별 완료 조건

| 요청 | 구현/검증에 포함할 것 |
|---|---|
| 새 노드 | enum/data, schema parser/writer, palette/pins/Details, validator/flow, migration/cache, runtime/authoring/smoke |
| 새 payload/result 필드 | reflected 지원 범위·타입/finite/version, editor dropdown, receiver ACK, Branch option/validator, Snapshot serializer |
| 새 Branch 조건 | source selection, required-state/type validation, runtime eval, ordered output, negative tests |
| UI/폰트 변경 | native BindWidget/Controller ownership, BP WidgetTree/style, dynamic Choice labels, input/focus/tokens, localization/cook |
| 경로 이전 | discovery/dependencies/dry run, source/layout/translation/PO copy, Rule/inventory/meta/reference/cook, reload/compile/verify |
| 저장 확장 | stable capture boundary, plain result/value serialization, fingerprint/version, sync rejection rollback·async failure, no-live-job rule |
| 재생 catalog | stable ID uniqueness, redirect/migration, AssetManager/cook, Experience lifecycle, async loading, missing-ID diagnostic |
| load/receiver 확장 | readiness exact owner, prepare cancellation/deadline/generation, registration vs listener, release/Forget lifetime |
| QTE/Skip 변경 | gameplay outcome vs technical fail, duplicate/late/wrong-owner ACK, frozen set, consumes input, paused watchdog, Join/Merge/exports |

기능 추가 후 실제 저작 원본을 통한 **JSON→DataAsset→StringTable→managed play** 한 경로를 확인한다. 순수 transient Runner 테스트만 통과하고 실제 compiler/Experience/asset 연결을 빠뜨리지 않는다.

## 8. 미확인 사항과 임의 정리 금지 대상

- 현행 모든 test/Shipping/package/platform을 이 문서 작성에서 재실행하지 않았다. 기존 7 tests/35 smoke checks와 전체 검증을 혼동하지 않는다.
- 폰트/WidgetTree 최신 속성은 live MCP 재확인이 필요하다. nullrhi는 시각 검증이 아니다.
- 사용자가 보유한 초안/옛 source layout/루트의 중복 생성 에셋은 반드시 reference/metadata 검사 후 판단한다. 파일명만 보고 stale로 삭제하지 않는다.
- 현재 dirty inventory는 사용자의 기존 변경이다. 누락 오류를 없애려고 원복·재생성하지 않는다.
- TargetInfo material 누락 등 unrelated develop 이슈는 보고만 하고 Dialogue 범위에서 임의 수정하지 않는다.
- 옛 Docs의 schema9/Snapshot2/Next 버튼/Fork 팔레트 설명은 역사 기록일 수 있다. 현재 코드와 다른 설명은 이번 문서 기준으로 판단하되 code 검증을 우선한다.

## 9. 후속 Codex 작업의 최소 절차

1. README/작업 지침/요청 관련 상세 문서 읽기.
2. 현재 branch/status/코드·config·asset metadata·tool health 확인.
3. 3단계 계획과 검증 기준, 범위를 바꾸는 중요한 가정 공유.
4. 가장 작은 변경. 기존 dirty 파일/사용자 원본 보존.
5. 관련 automation + 필요 build/commandlet/game smoke. 실패/미검증 범위를 명시.
6. 변경된 계약/경로/버전/예제를 이 문서에 동기화하고 diff 검토.

추가 기능을 구현했다고 문서에 적는 시점은 코드·설정·실제 검증을 확인한 뒤다. 설계 후보와 완료 구현을 섞지 않는다.
