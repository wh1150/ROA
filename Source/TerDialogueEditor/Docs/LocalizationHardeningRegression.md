# Localization / Dialogue 안정성 보완 — 2026-10-03

이 문서는 이전 분석에서 확인한 9개 문제의 수정과 최신 검증 결과를 기록합니다.
검증은 소스/CLI/헤드리스 Unreal Automation으로 수행했으며 Computer-Use나 화면 캡처는 사용하지 않았습니다.

## 수정 범위

1. Dialogue 컴파일, Speaker 생성/변경, 번역 JSON 및 String Table 동기화를 하나의 publication journal로 묶었습니다. 실패하면 캡처한 파일, 에셋 내용, 소유권 메타데이터와 dirty 상태를 복구합니다.
2. 등록된 원본의 DialogueId/번역 키 소유권 충돌을 저장 전에 검사합니다. 공유 String Table을 동기화할 때 다른 JSON/CSV의 키도 병합합니다. 검색 결과의 실행 파일 기준 상대 경로를 절대 경로로 정규화하여 같은 JSON을 중복 인덱싱하지 않습니다.
3. Target 목록 새로고침은 INI를 재생성하지 않습니다. 명시적 Setup 적용만 설정 파일을 생성/갱신하고, Ter 경로의 통계와 충돌 보고서를 읽습니다.
4. 포맷 인자 이름을 FString으로 보존하고 대소문자를 정확히 비교합니다. 잘못된 번역 포맷은 Import/Compile 전에 차단하고 미번역 항목은 원문 fallback을 허용합니다.
5. Legacy Action에도 RequestId와 timeout을 적용했습니다. 이전 세션/중복 완료 알림은 다음 액션을 해제할 수 없습니다.
6. Setup 및 Build All의 실패 복구를 추가했습니다. Build All 취소는 실행 중인 단계를 마친 뒤 출력을 복구합니다.
7. Gather/Export/Import/Compile 프로세스를 비동기로 시작하고 폴링합니다. Slate tick에서 프로세스 종료를 기다리지 않으며 단계 경과 시간과 최근 출력을 표시합니다. 인덱싱과 에셋 저장은 Unreal 객체 접근 때문에 여전히 게임 스레드에서 수행합니다.
8. 존재하지 않는 String Table/키는 placeholder 성공으로 처리하지 않습니다. Alias Override와 게시된 프로필의 필수 테이블도 미리 로드합니다.
9. 패키징 receipt에는 LocRes/LocMeta만 등록합니다. Target 폴더 전체를 UFS로 복사하던 설정은 제거하여 PO/archive/manifest를 배포 대상에서 제외합니다.

## 호환성 안내

- 생성 Dialogue 에셋의 컴파일러 버전은 6입니다. 포맷 바인딩 필드 변경을 적용하려면 원본 JSON에서 다시 컴파일해야 합니다. 프로젝트의 등록된 Dialogue 2개는 재컴파일했습니다.
- 비동기 Legacy Action 핸들러는 호출 당시 `GetPendingActionRequestId()`를 보관하고 `CompleteAction(RequestId, Success, Error)`로 완료해야 합니다. 인자 없는 `CompletePendingAction`은 deprecated이며 동기 핸들러 호출 중에만 허용합니다.
- Legacy Pending Action에도 World와 유한한 양수 timeout이 필요합니다.
- 미번역 문구가 있다는 이유로 언어 전환이나 LocRes 빌드를 차단하지 않습니다. 잘못된 포맷 인자가 있는 번역은 차단합니다.

## 실행한 검증

- UE 5.8.3의 Editor 전체/수정 모듈 빌드 및 TerGame Win64 Development 빌드 성공.
- `Saved/NKMLocalization/AuditFixTests5/index.json`: 51개 성공, 실패 0, 미실행 0. 이 중 6개는 fixture의 누락/삭제 에셋 등 경고를 포함합니다.
- 추가 회귀 검사: 파일/에셋 메모리 롤백, 읽기 전용 저장 실패, downstream 실패 후 재컴파일, 중복 DialogueId/키 거부, 다른 JSON 소유 키 보존, `{Name}`/`{name}`의 서로 다른 값 치환, 오래된 Action 완료 거부 및 timeout, 비동기 Gather 폴링, Target 새로고침 시 INI 불변.
- `Saved/NKMLocalization/AuditDialogueCompile2.log`: 실제 Dialogue 2개 컴파일 및 번역 JSON/String Table 동기화 성공, exit 0.
- `Saved/NKMLocalization/AuditRuntimeGame/index.json`: 게임 실행 환경 테스트 1개 성공. ko/en 전환, 비동기 테이블 로드, compiled translation 또는 원문 fallback 검증.
- `Saved/NKMLocalization/AuditBuildAll.json`: 실제 Build All 성공. 원본 2개, 텍스트 8개, String Table 3개. Import/Compile/Gather/Export/Import/Compile 모두 exit 0.
- 실제 `DT_Item_Common.uasset`의 SHA256은 이전 검증 백업과 동일합니다. `452F1EC75E46467256FC92C25840380911A6FA6086F733D0AFCFB6372FCB2158`.
- `Binaries/Win64/TerGame.target`: TerText.locmeta 및 ko/en TerText.locres만 Localization Target의 UFS runtime dependency로 등록됨.
- Win64 Development BuildCookRun의 Cook → Stage → Pak → Archive 성공, exit 0. 결과는 `Saved/NKMLocalization/PackagedSmoke/Windows`, 보관 로그는 `Saved/NKMLocalization/AuditPackaging.log`에 있습니다.
- `Saved/NKMLocalization/AuditPakList.log`: 실제 Pak의 Target 파일은 ko/en LocRes와 LocMeta 3개뿐입니다. 원문 JSON, PO, archive, manifest는 포함되지 않았습니다.
- `Saved/NKMLocalization/AuditPackagedRuntime/index.json`: 패키지 실행 파일에서도 게임 환경 테스트 1개 성공, 실패/경고 0. ko/en 전환, 테이블 비동기 로드 및 원문 fallback 확인.

## 검증 범위의 한계

UI 레이아웃과 실제 클릭 조작은 검증하지 않았습니다. 현재 프로젝트의 영어 PO는 미번역 상태이므로 프로젝트 콘텐츠의 번역된 영어 표시 검사는 번역 데이터가 추가된 뒤 별도로 확인해야 합니다. DataTable-only 회귀 fixture에서는 실제 번역의 Import/LocRes 생성을 검증했습니다.

패키지에는 에디터의 Automation HTML 템플릿이 없으므로 HTML 보고서 템플릿 누락 메시지가 기록됩니다. JSON 결과는 정상 생성됐으며 패키지 런타임 테스트는 성공했습니다. 기존 `DefaultEngine.ini`의 EOF 공백 경고는 이 작업과 무관하여 수정하지 않았습니다.

작업 전 설정/Localization 백업은 `Saved/NKMLocalization/AuditFixBaseline_20261003_064525`에 있습니다. 기존 사용자 변경은 유지했으며 커밋하지 않았습니다.
