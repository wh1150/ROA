# QTE / Skip 테스트 예제

## 실행

1. `/Game/Ter/UI/L_UITest`를 열고 PIE를 실행합니다. Experience의 UI 정책과 테스트 리시버가 준비된 뒤 실행하세요.
2. 콘솔에서 아래 명령 중 하나를 실행합니다. 기존 대화가 재생 중이어도 테스트 세션을 정리하고 선택한 예제로 교체합니다.

```text
TerDialoguePlay UITestQTE
TerDialoguePlay UITestSkip
```

각 예제의 안내 대사를 진행한 뒤 선택지를 고르고, 다음 안내 대사를 진행하면 Action이 시작됩니다. 입력은 **Action 실행 중** 보내세요. 콘솔을 열었을 때 PIE가 일시정지되지 않는지도 확인하세요.

원본은 `Content/Ter/Localization/Dialogue/Source/Test/`의 동명 `.dialogue.json`입니다. Dialogue Editor에서 Refresh Sources 후 열 수 있습니다. `.dialogue.layout.json`은 그래프 배치만 저장합니다. Save + Compile은 기존 파이프라인으로 Scripts/Test의 에셋과 Localization Source/Dialogue.json 및 StringTable을 동기화합니다. PO 반영은 NKM Localization의 Build All을 실행하세요.

## QTE 결과 페이로드

`UITestQTE`는 `Ter.Dialogue.Test.Action.QTE` 요청에 `RequiredSuccesses=2`와 `Duration`을 전달합니다. 리시버는 `FTerDialogueUITestQTEResult`를 반환하고 Branch가 `QTE` ResultKey의 Score / Status / OutcomeTag를 비교합니다.

| 선택 / 입력 | 기대 결과 |
|---|---|
| 성공·실패 테스트 → `TerDialogueQTEInput true` 두 번 | 성공마다 큐브가 위로 이동. Score=100 → Success |
| 성공·실패 테스트 → `TerDialogueQTEInput false` 한 번 | Completed + QTE.Failure → Failure |
| 입력 시간 만료 테스트 → 입력 없이 3초 대기 | Completed + QTE.Expired → Expired |
| 명시적 스킵 테스트 → `TerDialogueSkip` | Skipped → Skipped |
| 성공·실패 테스트 중 `TerDialogueSkip` | 스킵 금지. QTE가 계속되고 입력 또는 8초 만료로 종료 |

성공·실패 테스트에서 입력하지 않으면 8초 후 Expired입니다. QTE 스키마는 일반 대화 진행 입력을 소비하므로 **아무 키 / 클릭이 QTE 성공 입력이나 스킵으로 연결되지는 않습니다**. 이 예제는 콘솔 또는 `SubmitQTEInput(bool)`으로 입력을 주입하며 실제 QTE HUD는 포함하지 않습니다.

`Completed + QTE.Failure/Expired`는 정상 플레이 결과입니다. 러너의 기술적 실행 오류는 `executionFailureTarget`의 TechnicalFailure 대사로 구분합니다.

## 큐브 연출 스킵

`UITestSkip`은 `Ter.Dialogue.Test.Action.SkippableCube` 요청으로 큐브를 시작 위치에서 X +250만큼 6초간 이동시킵니다.

| 선택 / 입력 | 기대 결과 |
|---|---|
| 정상 완료 기다리기 → 6초 대기 | 이동 완료 → Completed 대사 |
| 이동 중 스킵 → 아무 키 / 클릭 또는 `TerDialogueSkip` | 큐브 목적 위치 적용 → Skipped ACK → Skipped 대사 |
| 스킵 금지 → 이동 중 클릭 또는 `TerDialogueSkip` | 이동이 멈추지 않음. 6초 후 Completed 대사 |

스킵은 요청 즉시 러너를 강제 진행하는 동작이 아닙니다. 리시버가 최종 위치를 적용하고 현재 SessionId / RequestId / SkipRequestId로 완료 응답을 반환한 뒤 진행합니다. 재실행 시 큐브 위치와 세션 작업이 초기화됩니다.

## 구현 위치와 자동 회귀 검사

- 리시버 등록·세션·월드 구성: `Source/TerGame/UI/Tests/TerDialogueUITestActor.cpp`
- 요청 페이로드 / 결과 구조체: `Source/TerGame/UI/Tests/TerDialogueUITestPayload.h`
- QTE 입력·결과 응답·스킵 ACK: `Source/TerGame/UI/Tests/TerDialogueUIResultTest.cpp`
- Action 계약: `Config/DefaultGame.ini`의 Ter Dialogue ActionSchemas

기존 통합 예제를 이용한 자동 검사:

```text
TerDialogueTestQTEAuto
```

`UITestQTEAndSkip`의 성공·실패·입력 만료·QTE 스킵·큐브 스킵 경로를 순차 검사합니다. 이 명령은 위 두 개별 예제의 모든 수동 선택지를 자동 재생하는 명령은 아닙니다. Output Log의 `LogTerDialogueUITest` / `LogTerDialogueResultsTest`에서 결과를 확인합니다. UI 클릭 및 스킵 금지 경로는 위 표대로 별도 확인하세요.

에디터를 종료한 상태에서 같은 통합 예제를 화면 없이 검사하려면 PowerShell에서 실행합니다. 이 모드에서는 `Saved/Tests/DialogueSmoke.txt`도 생성합니다.

```powershell
& 'C:/Program Files/Epic Games/UE_5.8/Engine/Binaries/Win64/UnrealEditor-Cmd.exe' 'C:/Ter/TerGame.uproject' /Game/Ter/UI/L_UITest -game -nullrhi -unattended -nosound -nop4 -TerDialogueQTESmoke
```
