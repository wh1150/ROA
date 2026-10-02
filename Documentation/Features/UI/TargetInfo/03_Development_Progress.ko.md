# 락온 대상 정보 HUD — 개발 진행도

## 2026-10-02 P0

| 단계 | 상태 | 근거 |
|---|---|---|
| P0 | 완료 | 대상 정보 컴포넌트·HUD 기반 클래스·3종 문서, 빌드 및 데이터 검증 통과 |
| P1 | 미착수 | 화면 바운드·실제 정보 WBP 없음 |
| P2 | 미착수 | 표식 머티리얼·리드라인·상태 연출 없음 |
| P3 | 미착수 | 장갑 데이터·본 추적·배치 없음 |
| P4 | 미착수 | 이탈·화살표·복귀 없음 |
| P5 | 미착수 | 파괴·삭제 자동 처리·러프 락온 없음 |

### P0 완료한 소스

- `TerTargetInfoComponent.h/.cpp`: 이름, 러프 체력, 명시적 추적 메시, BP 변경 이벤트.
- `TerTargetInfoWidget.h/.cpp`: 대상 설정·해제, 약한 참조, 데이터 구독과 BP 갱신 이벤트.
- 기존 모듈 의존성을 그대로 사용한다. 기존 TerUI·Experience 에셋은 변경하지 않았다.
- HUD 표시용 WBP와 UI 머티리얼은 후속 단계에서 제작한다.

### 검증

- 기존 TerUI 클래스·전체 화면 확장 태그·모듈 의존성을 소스로 확인했다.
- UE 5.8 `TerGameEditor Win64 Development` 전체 빌드 성공. 최종 소스의 UHT/C++/DLL 링크 통과.
- Python commandlet에서 실제 컴포넌트 객체를 생성해 체력 상한·음수·최대값 보정,
  이름 변경, 변경 이벤트 3회, 구독 해제 후 추가 호출 없음, 빈 메시 목록을 검증했다.
- HUD 클래스가 TerUI 기반 위젯을 상속하는 것도 Python 반영 정보로 확인했다.
- 검증 스크립트: `Saved/Automation/TargetInfoP0Smoke.py`.
- 성공 로그: `Saved/Logs/TargetInfoP0SmokeVerified.log`의 `TARGET_INFO_P0_SMOKE_PASS`, 종료 코드 0.
- PIE에서의 BP 연결·화면 표시 검증은 아직 실행하지 않았다.
- 현재 `.uproject`의 엔진 연결은 5.8이다. 사용자 일반 지침의 5.7과 다르며 연결을 변경하지 않는다.

### 발견한 별도 문제

첫 commandlet은 기존 ViewportValue 플러그인의 `RegisterShortcut`에서
Slate가 초기화되지 않은 상태로 접근해 실패했다. 락온 HUD 코드 실행 전의 오류다.
검증 실행 인수에만 `-DisablePlugins=ViewportValue`를 지정해 검증을 완료했다.
해당 플러그인 소스와 프로젝트 활성화 설정은 변경하지 않았다.
NarshaMCP 의존성 경고와 기존 TerPlayerSpec Python 이름 충돌 경고도 이번 수정 범위에서 제외했다.

### 다음 작업

P1: 테스트 대상과 HUD WBP를 구성하고, 명시적 메시 화면 바운드와 오른쪽 이름·체력을 표시한다.
기존 플레이어·전투·UI 에셋의 사용자 변경은 보존한다.
