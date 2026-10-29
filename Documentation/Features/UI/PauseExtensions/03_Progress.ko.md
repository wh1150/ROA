# 진행도

- [x] 현재 코드·PC BP·Extension 데이터 확인.
- [x] 컨트롤러 LockOn/Pause 속성 및 락온 직접 생성 제거.
- [x] 요청 기반 Pause Extension 태그 및 UIManager 약한 참조 조회 구현.
- [x] C++ 빌드 성공(PauseExtension_Build.log, 47.82초).
- [x] Extension 데이터/PC BP 저장·컴파일 검증.
- [x] PIE 열기/닫기, 하위 메뉴 유지, 인벤토리 전환 검증.

PauseExtension_Migration.log: PAUSE_EXTENSION_MIGRATED. PC_Character/WBP_PauseMenu 컴파일 성공, 오류 0.
Commandlet 전체 종료코드 1은 기존 무관한 에셋 로드 오류이며, 지정한 저장·검증 작업은 성공했다.
Saved/TEST_PauseExtension.json: success=true, 12개 런타임 검사 통과.
MainExperience/HUDTestExperience 모두 DA_HUDTestExtensions 참조 확인. 종료 후 미저장 패키지 없음.
키 입력 자체를 자동 주입한 검증은 아니며 동일 TogglePauseMenu/ClosePauseMenu 및 버튼 핸들러 호출로 경로를 확인했다.
락온 Extension 에셋과 렌더링은 이번 변경에서 수정하지 않았으며 화면 외형 재검증은 하지 않았다.
