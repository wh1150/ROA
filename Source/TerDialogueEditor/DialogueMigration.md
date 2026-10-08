# Dialogue 스키마 마이그레이션과 회귀 검증

에디터 작업을 저장하고 종료한 뒤 최신 `TerGameEditor` DLL로 실행한다.
Computer-Use 없이 Commandlet과 로그로 검증한다.

## 읽기 전용 감사

```powershell
& 'C:/Program Files/Epic Games/UE_5.8/Engine/Binaries/Win64/UnrealEditor-Cmd.exe' C:/Ter/TerGame.uproject -run=TerDialogueCompile -MigrateSources -MigrationReport=Saved/DialogueMigration/DryRun.json -unattended -NoCrashDialog -nop4 -NullRHI -nosound
```

기본은 dry run이다. 등록 원본과 inventory를 확인하고, 이전/현재 스키마로 각각
파싱한 실행 흐름·Presentation·번역 식별자가 같은 경우만 후보로 인정한다.
원본, 레이아웃, 생성 에셋과 PO를 변경하지 않는다. 보고서만 Saved에 저장한다.
원본이 없거나 식별자가 충돌하면 중단하며 생성 에셋에서 원본을 추정하지 않는다.

## 명시적 적용

위 명령에 `-Apply`를 추가한다. 보고서 경로는 `Saved/DialogueMigration` 아래만 허용한다.
스키마 번호를 9로 변경하고 재컴파일 및 번역 JSON/StringTable 동기화를 같은
publication transaction으로 처리한다. 계획 이후 원본이 바뀌면 쓰기 전에 거부한다.
컴파일·동기화·보고서·commit 실패 시 캡처한 파일과 에셋을 롤백한다.

노드 ID, Text ID, 원문, 미지정 JSON 메타데이터는 유지한다. PO와 layout sidecar는
수정하지 않는다. 보고서의 `recoveryJournal`에는 commit 후에도 기존 바이트의
백업이 남는다. 성공한 migration의 수동 복구는 저널의 경로/해시를 확인하고
원본과 생성 에셋 및 번역 데이터 전체를 함께 복구해야 한다. 진행 중인 다른
작업이 만든 파일을 저널로 덮어쓰지 않는다. 이전 체크포인트는 자동 변환하지
않고 버전 검증으로 거부한다. 대화를 처음부터 다시 시작한다.

## 검증

```powershell
# 자동화 테스트 보고서의 failed / notRun도 확인한다.
& 'C:/Program Files/Epic Games/UE_5.8/Engine/Binaries/Win64/UnrealEditor-Cmd.exe' C:/Ter/TerGame.uproject '-ExecCmds=Automation RunTests Ter.Dialogue' '-TestExit=Automation Test Queue Empty' -ReportExportPath=C:/Ter/Saved/Tests/DialogueMigration -unattended -NoCrashDialog -nop4 -NullRHI -nosound

# Experience 준비 후 기존 실시간 left/right/default/wait/forget/timeout/sub-dialogue suite.
# 120초 제한, 결과 Saved/Tests/DialogueSmoke.txt, 성공 exit 0 / 실패 exit 1.
& 'C:/Program Files/Epic Games/UE_5.8/Engine/Binaries/Win64/UnrealEditor-Cmd.exe' C:/Ter/TerGame.uproject /Game/Ter/Map/Tests/L_UITest -game -TerDialogueSmoke -unattended -NoCrashDialog -nop4 -NullRHI -nosound
```

실시간 suite는 기존 UI 노드 시나리오이며 Parallel/Join/Merge는 별도 native
자동화 테스트로 검증한다. NullRHI 결과는 화면 렌더링 검증을 의미하지 않는다.
Dialogue Scripts는 AssetManager의 AlwaysCook 규칙으로 포함된다. 패키징된 실행 파일
검증은 editor DLL 또는 editor `-game` 테스트와 별개로 수행해야 한다.

Experience의 instanced Action은 Blueprint 에디터 객체가 아닌 **generated class CDO**를
Outer로 생성해야 한다. UBlueprint 아래에 만든 Action은 에디터에서 실행돼도 Cook에서
제거될 수 있다. `PublishedMigration` 테스트는 UI 테스트 Experience의 소유 관계도 검사한다.
런타임 StringTable 탐색은 초기 비동기 Asset Registry 검색 완료를 기다린다.
