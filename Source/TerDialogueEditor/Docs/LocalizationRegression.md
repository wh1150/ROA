# Localization 통합 회귀 검증

## 실행 결과 — 2026-10-03

Unreal Editor를 닫은 상태에서 UE 5.8 Commandlet과 자동화 테스트로 검증했습니다. Computer-Use나 화면 조작은 사용하지 않았습니다.

- 실제 `TerText` Build All (`-run=NKMLocalization -Mode=OneClick`) 성공: JSON 원본 2개, 문구 8개, String Table 3개.
- 기존 PO Import → Compile → Gather → Export → Import → Compile 모두 종료 코드 0, 파이프라인 진단 0개.
- 수동 `ST_Test` 1개 문구, Dialogue 생성 테이블 1개 문구, `ItemLocalizationProfile` 6개 문구가 같은 Target에 포함됩니다.
- Localization Editor 모듈 빌드 성공. 자동화 테스트 41개 통과, 실패/미실행 0개. 4개 테스트에는 의도적 복구 실패·임시 에셋 저장/삭제 과정의 경고가 있습니다.
- 백업과 SHA-256 비교: Localization 저작 JSON, Dialogue 원본/레이아웃 JSON, 수동 `ST_Test.uasset` 보존. 자동 생성 Localization INI, 번역 산출물, PO ledger는 빌드에 따라 갱신됩니다.

## 추가된 읽기 전용 감사

`NKM.Localization.Project.CurrentBuildOutputs`는 **실제 Build All 이후** 실행합니다. 현재 프로젝트 설정과 데이터를 읽으며, 파일을 저장하거나 원본을 동기화하지 않습니다.

1. 인덱스 생성 및 설정된 레코드 공급자의 Binding Profile 커버리지 검사.
2. 인덱스에 연결된 String Table의 존재, 키, 네임스페이스, 원문 일치 검사.
3. 테이블을 명시적으로 로드한 뒤 런타임 `FNKMTextRef` 및 `TryResolveBoundText`의 원문 조회 검사.
4. 지원 문화권별 LocRes 로드, 원어 및 번역 완료 문구의 현재 원문 해시와 PO 문구 일치 검사. 미번역 문구는 정상 상태로 허용하고 개수를 기록.

일반 회귀 테스트에서는 UI FText → JSON 없는 standalone 테이블 이전, DataTable 원문 열 가져오기, 발행/이전 실패 롤백, 번역 키 복사 및 충돌 거부, Dialogue 소스·번역 원본 일치와 런타임 흐름을 별도 테스트 데이터로 검증합니다.

## 재실행

먼저 작업을 저장하고 에디터를 닫습니다. `UnrealEditor-Cmd.exe`에 `C:/Ter/TerGame.uproject`와 다음 인수를 전달합니다.

```text
-run=NKMLocalization -Mode=OneClick -Report=C:/Ter/Saved/NKMLocalization/FinalRegressionBuildAll.json -unattended -NoCrashDialog -nop4 -NullRHI -nosound
```

그다음 별도 프로세스로 다음 테스트를 실행합니다.

```text
-ExecCmds="Automation RunTests NKM.Localization.Authoring+NKM.Localization.Migration+NKM.Localization.Index+NKM.Localization.Source+NKM.Localization.Pipeline+NKM.Localization.Binding+NKM.Localization.StringTable+NKM.Localization.Gameplay+NKM.Localization.Translation+NKM.Localization.Project+Ter.Dialogue" -TestExit="Automation Test Queue Empty" -ReportExportPath=C:/Ter/Saved/NKMLocalization/FinalRegressionTests1 -unattended -NoCrashDialog -nop4 -NullRHI -nosound
```

프로세스 종료 코드뿐 아니라 보고서의 `failed`, `notRun`, 개별 테스트 결과도 확인합니다. 테스트 실행 전 설정·Localization 폴더를 백업하세요. 실제 Build All은 생성 설정·테이블·PO·LocRes·상태 파일을 갱신합니다.

## 증거와 한계

- Build All 보고서: `Saved/NKMLocalization/FinalRegressionBuildAll.json`
- 자동화 보고서: `Saved/NKMLocalization/FinalRegressionTests1/index.json`
- 실행 전 전체 Config/Localization 백업: `Saved/NKMLocalization/FinalRegressionBackup_1517c4687d584370b14219739a237a40/`
- 현재 실제 영어 문구 8개는 모두 미번역입니다. 이 데이터에서 영어 번역의 화면 표시를 검증한 것은 아닙니다. 실제 UI의 PIE 표시, 비동기 테이블 로드 완료 시점, 문화권 전환 후 화면 갱신도 이번 헤드리스 검증 범위 밖입니다.
- 사용자 Widget의 바인딩이나 운영 데이터 소유권을 일괄 변경하지 않았습니다. UI 이전/소유권 이전은 사용자가 Preview를 확인한 후 명시적으로 실행합니다.
