# 현재 진행 현황
기준 develop / 452385fe5a7a6b7ca0889bfee7ff80fc26e08ec8. 갱신 2026-11-19 KST. 이번 수정은 미커밋.

## 스킬 Confirm 홀드/해제 취소
- 최신 사용자 요청: F 전용이 아닌 IA Confirm으로 습득. 중도 해제 시 진행 바가 현재 값에서 0으로 보간 복귀.
- 완료: Focus 상태에서 TerUIInput::IsActionKey(Input_UI_Confirm)로 키보드·패드 모두 시작. Idle은 기존 확인/확대 동작 유지. 별도 Skill_Learn 판정 제거.
- 완료: 시작한 실제 키/사용자를 기록하고 PreEngine processor로 해제를 받아 EndHold 호출. 버튼이 Confirm KeyUp을 소비해 취소가 누락되는 경로 보완. 다른 키/사용자 해제 통과, 중복 시작 키 덮어쓰기 방지.
- 완료: 상세 패널 LearnHint에 현재 입력 설정의 Confirm 액션 전달, 기존 PlayerMappingName override 해제. InputAction이 바뀔 때만 액션 setter 호출. 매핑 override는 상세 데이터 갱신 시 공개 setter로 해제. 라벨/스타일/VM/View Binding 유지.
- 완료: 비활성화/파괴 시 processor 등록 해제 및 상태 정리. 기존 HoldReturnDuration/Curve와 progress bar/힌트/선 복귀 타임라인 재사용. 추가 진행 polling/타이머/동기 로딩 없음.
- 에디터 읽기(직전 턴): WBP_SkillDetail 기본값과 Screen 내 SkillDetail 모두 HoldReturnDuration=0.25초, HoldReturnCurve=None. 기본 S자 복귀 사용. 이번 턴 에디터 연결은 닫혀 있어 추가 라이브 확인 불가.
- 보존: 공유 IA/IMC/KeyHint 소스, 다른 UI, WBP 에셋, 사용자 플러그인 변경.
- 정적 확인: diff/공백, 입력·해제·취소 호출, IA 참조 전달, 기존 보간/구매 조건 검토.
- 미실행: 빌드/UHT/자동 테스트/PIE. 실행 결과 미검증.
- 다음: 사용자 빌드/재시작 후 키보드·패드 Confirm 부분 홀드 취소/0 복귀, 재입력/완료 구매/Confirm 재매핑/힌트 일치/Idle 확인 확대/재오픈 확인.
- 필수 에디터 작업 없음. 복귀 조절: WBP_SkillDetail Class Defaults → Skill UI | 1. Learn → Hold Return Duration / Curve.

- 최신 C2248 대응 완료: private PlayerMappingName 직접 접근을 제거하고 공개 SetPlayerMappingName(NAME_None)만 사용. 공유 KeyHint 변경 없음. 컴파일 재실행/PIE는 미실행.
