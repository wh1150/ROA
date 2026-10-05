# DataTable FText 파이프라인 검증 — 2026-10-03

## 구현 범위

- 등록된 DataTable 폴더에서 저장된 FText를 직접 인덱싱/Gather합니다. Binding Profile과 Localization JSON은 불필요합니다.
- Texts에 DataTable의 Row/필드 위치 및 번역 상태를 표시합니다.
- 아이템 시트 파서에 DisplayName, Description, HelpText를 추가하고 기존 숫자 전용 시트를 유지합니다.
- GoogleSheet 적용과 에디터의 기본 CSV 재임포트에서 기존 식별자를 보존합니다. 시트 적용 후보의 콜백 실패는 행과 식별자를 복구합니다.
- 등록된 DataTable Cook 경로와 커스텀 Target UFS staging 경로를 관리합니다.

## 실행 결과

- 전체 Editor 빌드 및 관련 모듈 증분 빌드 성공. 이후 런타임 검증 코드의 NSLOCTEXT 수정은 아직 재빌드되지 않았습니다.
- 실제 프로젝트 Build All 성공: 2 sources, 8 texts, 3 String Tables. Import/Compile/Gather/Export/Import/Compile 모두 exit 0. 로그: Saved/NKMLocalization/DataTableBuildAll1.log.
- Saved/NKMLocalization/DataTableRegression2/index.json: 44개 중 43개 성공(경고 포함), 1개 실패.
- 실패는 재임포트 테스트의 반환 오류 메시지 검사입니다. 실제 중복 ID 거부, 변경 전 테이블/dirty 상태 보존, 커스텀 키 보존, 콜백 실패 복구 검사는 통과했습니다. 파서는 상세 메시지 대신 오류 개수 요약을 반환하므로 검사를 비어 있지 않은 진단으로 수정했습니다. 수정 후 재실행은 아직 하지 않았습니다.
- DataTable만 있고 JSON/프로필이 없는 테스트의 Gather → PO → Import → LocRes 통과. 일부 미번역 상태에서도 번역된 항목을 포함한 LocRes 생성 통과.
- 실제 Item 에셋의 Build All 전후 파일 해시가 동일했습니다. 백업: Saved/NKMLocalization/DataTableRegressionBackup_8404f416c8e548248e140d6f70ccbda6.

## 미완료 검증

에디터 Live Coding이 활성화되어 마지막 빌드가 거부되었습니다. 에디터 종료 후 TerGame/TerEditor 증분 빌드와 수정된 테스트 재실행이 필요합니다. 게임 실행용 비동기 로드/언어 전환/fallback 테스트 소스는 추가했지만 실행하지 않았고, 실제 BuildCookRun 및 패키지 검증도 아직 수행하지 않았습니다. UI는 컴퓨터 제어/캡처 없이 소스 수준에서만 확인했습니다.

현재 실제 아이템의 새 텍스트 열은 비어 있습니다. 시트에서 원문을 채운 뒤 재임포트해야 해당 DataTable 문구가 프로젝트 PO에 추가됩니다. 운영 영어 번역의 표시 검증은 번역된 원문 데이터가 준비된 뒤 별도로 확인해야 합니다.
