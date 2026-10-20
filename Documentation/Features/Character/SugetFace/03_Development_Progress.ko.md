# 스게봇 SDF 표정 — 개발 진행도 및 페이즈

기준일: 2026-10-07

> 2026-10-19: 아래 Python 스크립트 언급은 개발 당시 기록이다. 해당 도구는 제거했으며, 저장된 에셋은 에디터에서 관리한다.
신규 구현 기준: P5 시선·도착 바운스 구현 및 회귀 검증 완료. 실제 연기 감상은 확인 대상이다.
백업의 빌드 성공이나 문서 작성 완료를 SDF 기능 완료로 집계하지 않는다.

## 1. 현재 상태

| 대상 | 상태 | 증거 및 한계 |
|---|---|---|
| 기존 아틀라스 백업 | 분리 기록 있음 | 기존 진행 기록에 클래스 이전·BP 저장·빌드 확인이 남아 있음 |
| 신규 SDF 기본 눈 제어 | P1 구현 | 좌우 설정·MID·보간 API 및 시뮬레이션 검증 |
| 감정 윤곽 | P2 구현·검증 | 최종 형태 승인 대기 |
| 수동 시간차 깜빡임 | 구현·런타임 검증 | P3, 최종 움직임은 사용자 확인 대상 |
| 감정 전환 | P4 구현·검증 | 자동화 및 실제 바이저 MID 검증 통과, 연기는 BP 직접 호출 |
| 자동 깜빡임 | 구현·검증 | 주기적 무작위, Expressions별 자동 허용값 연결 |
| 시선 연출 | P5 구현·검증 | 좌우 독립 방향/추적·도착 바운스, 실제 속도 감상 확인 대상 |
| 신규 기획 문서 3개 | 재작성 | 기획·AI 명세·진행도를 신규 기준으로 분리 |
| P0 정적 좌표·기본 배치 검증 | 완료 | 별도 바이저의 에디터 캡처와 Reload 확인 |
| 런타임 기본 눈 제어 검증 | 수행 | 독립 MID·설정 변경·보간·재요청·Tick 정지 검사 |
| 구현 범위 | 확정 | 눈만 구현, 입 제외, 아이콘 후속 |
| 감정 전환의 깜빡임 간격 정책 | 확정 | 마지막 종료 이후 간격 충족 시 깜빡임 후 전환, 미충족 시 직접 보간 |
| 첫 요청·동시 요청·간격 공유 | 확정 | 첫 요청 허용·진행 중 유지 후 최신 표정·감정 전환 깜빡임만 계산 |

초기 기획 정리는 문서 작업이었다. 이후 P0에서 독립 검증 맵·머티리얼·Python 스크립트를 추가했다.
이후 P1에서 C++ 기본 눈 제어를 구현하고 시뮬레이션에서 검증했다.
수동·자동 깜빡임·얼굴 애니메이션·감정 전환과 P5 시선을 구현했다. 다음은 P6 플레이 통합이다.
현재 소스 확인과 과거 진행 기록에 적힌 검증 결과를 구분한다.

## 2. 신규 SDF 페이즈

아래 단계 번호는 신규 SDF 전용이다. 아틀라스의 과거 P0/P1과 연결하지 않는다.

| 단계 | 목표 | 현재 상태 | 완료 기준 |
|---|---|---|---|
| SDF P0 | 바이저 연결·좌표·기준 눈 확정 | 완료 | 라이브 슬롯·UV0 데이터·정면 색상 캡처·단일 머티리얼 검증 |
| SDF P1 | 좌우 기본 눈 렌더링 | 완료 | 실제 바이저·MID 독립 제어·보간·근/원거리 캡처 확인 |
| SDF P2 | 감정과 레퍼런스 윤곽 | 구현, 형태 승인 대기 | A~F 및 감정별 정지 포즈 비교, 자연스러운 윤곽 보간 |
| SDF P3 | 수동 시간차 깜빡임 | 구현·검증 | 8포즈·보간·감정 복귀 통과, 시각 승인 대기 |
| SDF P4 | 감정 전환과 짧은 연기 | 구현·검증 | 첫 요청·간격·중간 요청·완료 알림 통과, BP 연기 직접 호출 |
| SDF P5 | 독립 시선과 바운스 | 구현·검증 | 시선 모드·좌우 독립·방향 변형·대상 소멸·감정 유지 확인 |
| SDF P6 | BP 통합·실제 플레이 검증 | 예정 | 사용법, 저장/Reload/PIE, 다수 봇·거리별 가독성과 비용 확인 |

### 얼굴 편집기 페이즈

SDF 렌더링/연출 단계와 별도로 관리한다. E2 종합 UI/저장 검증은 P4 이후에도 남은 확인 항목이다.

| 단계 | 목표 | 상태 | 완료 기준 |
|---|---|---|---|
| 편집기 E1 | 포즈 라이브러리·독립 미리보기·좌우 키 편집 | 구현·검증 | 빌드, 런타임 평가, Slate 드롭/이동/편집 테스트 통과 |
| 편집기 E2 | 언리얼 기본 Sequencer 전환 | 구현·자동 검증 완료 | 기본 UI·변환·Undo/Redo 통과, 종합 수동 조작 및 저장/재시작 검증 남음 |

E2 순서는 기본 Sequencer 삽입 → 포즈 트랙/드롭 → 저장 및 기본 편집 기능 → 회귀 검증이다.
기존 Blink/Sad/Smile 에셋과 BP 재생 흐름을 보존하는 방식을 우선한다.
기본 Sequencer와 전용 포즈 트랙을 구현했다. 전체 수동 조작/재시작 검증은 별도 완료 기준이다.

### SDF P0

백업 에셋을 유지하고 신규 테스트에서 사용할 바이저·슬롯·머티리얼을 정한다.
화면 좌우와 바이저 UV 대응, 얼굴 전방 축, 상하 방향, 기본 눈 중심·간격을 기록한다.
같은 슬롯에 백업과 SDF가 동시에 MID를 적용하지 않도록 구성한다.
백업의 기존 표정 복귀 버그 수정을 신규 개발의 선행 완료 조건으로 두지 않는다.

### SDF P1 / P2

먼저 정적인 기본 눈을 맞추고, 물방울·곡선 눈·눈꺼풀로 표현 범위를 늘린다.
이미 제공된 설구 캡처·사용자 도식의 위치를 연결하고 실제 바이저의 정지 이미지와 비교한다.
B/E의 물방울을 균일 축소한 같은 모양으로 대체하지 않는다.
형태 승인과 수학 계산·컴파일 성공을 구분한다.

### SDF P3 / P4

전체 길이 기본 0.2초로 확정했다. 수동 Blink의 8포즈 평가와 표정 복귀를 검증했다.
감정 요청 시 마지막 깜빡임 종료 이후 간격을 판정하고, 충족 시 깜빡임 후 전환·미충족 시 직접 보간을 검증한다.
전환 도중 새 요청이 들어와도 현재 눈에서 이어지고, 종료 후 요청한 감정이 유지되는지 확인한다.
웃음 오른쪽 눈도 제공된 캡처에 맞춘다. 캡처로 확인되지 않는 연출 타이밍을 임의로 정하지 않는다.

### SDF P5 / P6

시선 이동과 눈 회전을 분리하고 정면 복귀·대상 소멸·좌우 독립성을 검증한다.
바운스는 시각적 눌림/퍼짐이며 지속 추적에서 반복 발동하지 않는다.
신규 BP 공개 API·설정·테스트 방법을 인수인계 문서에 반영한다.
아틀라스 렌더 모드 재통합은 신규 P6 범위에 포함하지 않는다.

## 3. 미정 사항과 차단 범위

| 미정 사항 | 영향받는 단계 | 먼저 진행 가능한 작업 |
|---|---|---|
| 시간 설정 기준 | 확정 | 전체 길이 Blink Duration 기본 0.2초, BP 조절 |
| 슬픔 동작 타이밍 | SDF P4 | 제공된 설구 캡처의 두 윤곽 비교 |
| 웃음 타이밍·반복 | SDF P4 | 오른쪽 눈 포함 제공된 설구 캡처 형태 비교 |
| 첫 요청·진행 중 깜빡임·간격 공유 | 확정 | 첫 요청 허용·진행 중 유지·감정 전환 깜빡임만 간격 계산 |
| 이미 제공된 캡처의 저장 위치 연결 | 시각적 승인 | 기존 첨부·파일 위치 확인, 기본 눈 연결 |

미정 사항은 사람용 문서에서 결정 상태를 관리한다.
답변을 받으면 관련 명세와 이 표를 함께 갱신하며 임의 수치로 완료 처리하지 않는다.

## 4. 신규 변경 기록

### 2026-10-05 — 신규 기획 기준으로 문서 재작성

- 백업과 SDF의 역할·현재 구현 상태를 분리했다.
- 신규 클래스 이름에 남아 있던 아틀라스 사용법을 백업 설명으로 정리했다.
- 신규 아틀라스 모드와 백업 버그 수정을 SDF 필수 단계에서 제외했다.
- 기존 감정·6형태·8프레임·독립 시선·바운스 요구를 보존했다.
- 깜빡임 시간 방식은 미정 계약과 제안으로 구분했다.
- 사용자 답변으로 눈만 구현·입 제외·아이콘 후속을 확정했다.
- 깜빡임 속도는 미정으로 두고 BP 조절 대상으로 정리했다.
- 이미 제공된 설구 캡처를 형태 기준으로 확정하고 문서에서 저장 위치를 연결할 필요를 기록했다.
- 이번 작업의 검증 범위는 문서 내용·링크·diff이며 기능 검증이 아니다.

### 2026-10-05 — 감정 전환의 깜빡임 간격 정책 확정

- 마지막 깜빡임 종료 시점부터 최소 간격을 계산한다.
- 가능 간격에 들어온 감정 요청은 깜빡임 완료 후 감정 보간을 시작한다.
- 너무 빠른 감정 요청은 새 깜빡임 없이 현재 형태에서 새 감정으로 보간한다.
- 최소 간격은 BP 조절 대상이며 동작 길이와 분리한다. 기본 수치는 미정이다.
- 첫 요청·진행 중 깜빡임 처리·자동/수동 간격 공유 범위는 추가 확인 대상으로 남겼다.
- 문서 3개에 반영했다. SDF 상태 평가 코드나 연출 구현은 아직 수행하지 않았다.

## 5. 백업 및 기존 작업의 보존 기록

아래는 재작성 전 진행도에 기록된 과거 결과다.
이번 문서 작업에서 해당 빌드·에디터·PIE 결과를 다시 검증하지 않았다.

### 2026-10-05 — 백업 이전과 독립 클래스 생성

- 아틀라스 클래스/파일명을 TerSugetFaceBackupComponent로 변경.
- BP_SugetBot과 L_HUDTest의 기존 참조를 백업으로 이전하여 저장.
- BP_SugetBot 컴파일 오류 0개 기록.
- TerSugetFaceComponent를 백업과 별개 클래스로 생성. 생성자와 BP 추가 기능만 제공.
- 에셋 저장 후 이전용 ClassRedirect를 제거한 기록.
- 백업 코드가 클래스/표시명 외에는 원본과 동일함을 비교한 기록.
- 백업 이전 및 신규 클래스 포함 TerGameEditor 빌드 성공 기록.
- 최종 DLL 재실행 후 두 클래스 별도 등록·테스트 맵 백업 유지 확인 기록.
- PIE 얼굴 애니메이션은 미검증.

### 2026-10-04 — 아틀라스 기능과 연결 수정

- 4×2 아틀라스 표정, 선택 가능한 전환 표정, 자동/수동 깜빡임, 개별 MID 구현 기록.
- InitialExpression을 CurrentExpression으로 변경하고 BP setter와 적용 완료 델리게이트 추가.
- 동일 요청으로 전환 타이머가 재시작되지 않도록 처리.
- PIE Details 편집 시 재등록/Construction Script 영향 방지 처리 기록.
- 전환 표정 기본값 Closed, 기존 흰 띠 Transition 선택 지원.
- 슬롯을 가진 메시 탐색으로 몸/바이저 분리 시 초기화 실패 수정.
- BP의 컴포넌트 Get → Set Eye Expression 연결 추가. 실행 입력은 사용자 이벤트용으로 비워둠.
- 머티리얼에 아틀라스 파라미터·발광 연결 추가, 저장 후 Reload 확인 기록.
- UHT/C++ 컴파일 및 DLL 링크 성공 기록.
- 별도 Python commandlet 검증은 Slate 초기화 assertion으로 실패한 기록.
- 실제 얼굴 UV·시간 동작·Details 변경·델리게이트 수신의 PIE 검증에는 한계가 남음.

### 기존 이슈 및 후속 범위

- 기본 표정으로 복귀한다는 증상: 미해결/미검증. 백업 이슈로 유지.
- 기존 Tick에서 상수 표정을 요청하면 속성 제어와 충돌할 수 있다는 기록.
- 기존 아틀라스 입 제어·아이콘·게임 상태 연동·네트워크는 미구현.
- 과거 문서의 입·아이콘 단계는 신규 SDF 완료 상태로 이월하지 않는다.

## 6. 다음 개발자가 남길 증거

각 단계 완료 시 수정 파일, 실제 API/파라미터, 사용 BP 설정, 검증 절차와 결과를 기록한다.
빌드 로그만으로 감정 형태와 연출을 승인하지 않는다.
정지 이미지·포즈별 비교·PIE 동작·프레임 레이트·GPU 측정 등 실제 수행한 증거만 추가한다.
진행 중/완료/미검증 상태를 구분하고 이력 추가가 현재 상태 표를 대신하지 않도록 갱신한다.

### 2026-10-05 — SDF P0 실행 및 완료

- 에디터 미실행 상태를 확인하고 프로젝트 설정의 UE 5.8.3으로 L_HUDTest를 열었다.
- 기존 봇의 몸/바이저 분리, 얼굴 슬롯, 백업 클래스 연결을 라이브 Python으로 확인했다.
- UV0 데이터와 바이저 로컬 축을 읽고 독립 맵에서 좌우·상하 색상 캡처로 검증했다.
- M_SugetFaceCalibration 및 L_SugetFaceCalibration을 생성·저장했다.
- 초기 카메라 API와 회전 인자 문제를 수정하고 정면 캡처를 확인했다.
- 캡처로 좌우 매핑을 확인하여 LeftEyeCenter 낮은 U / RightEyeCenter 높은 U로 정정했다.
- 바이저 외곽의 발광을 관찰하고 AA 경계 폭 상한 적용 후 사라짐을 확인했다.
- 머티리얼 Reload 성공, 8개 노드·좌표·텍스처 미사용 assert 통과.
- 맵 Reload 성공, 슬롯 머티리얼 및 얼굴 제어 컴포넌트 없음 assert 통과.
- 기본 중심·크기·반경은 사람용 문서와 AI 명세에 기록했다.
- 스크립트 Python 문법 및 git diff --check를 확인했다.
- 기존 BP·맵·백업·아틀라스는 저장/수정하지 않았다. C++ 빌드는 수행하지 않았다.
- P1의 최종 눈 함수·컴포넌트 MID 연결·독립 파라미터 제어·거리별 AA 검증은 아직 남아 있다.

### 2026-10-05 — SDF P1 기본 눈 및 런타임 제어

- 신규 컴포넌트에 메시·슬롯·머티리얼 연결, 좌우 눈 구조체, BP 설정 함수와 MID 적용을 구현했다.
- 각 눈의 위치·크기·회전·모서리·색·발광을 독립 보간하며 재요청과 동일 목표 반복을 처리한다.
- 별도 MF_SugetEyeShape / M_SugetFaceProcedural을 생성하고 텍스처 없이 SDF 눈을 그렸다.
- 별도 BP_SugetFaceTest / L_SugetFaceP1을 생성했다. 기존 봇과 P0 에셋은 이번 작업에서 수정하지 않았다.
- 처음 빌드는 Live Coding 활성 상태로 차단됐다. 사용자 에디터 종료 후 DLL 빌드에 성공했다.
- 첫 Reload 요청은 자동 검토가 미저장 P0 변경 손실 우려로 거부하여 실행되지 않았다.
- 종료 후 새 에디터에서 P1 디스크 에셋의 6 Vector / 7 Scalar 및 텍스처 미사용을 검증했다.
- 시뮬레이션 검사 10개 통과: 독립 MID, 우측 단독 변경, 초기 점프 없음, 초기화 재호출 보존,
  중간 보간, 진행 중 재요청, 반복 요청 후 완료, 최종 파라미터, Tick 정지, 다른 봇 상태 보존.
- PIE 눈 구조체 편집으로 MID를 재생성하지 않고 목표값에 도달함을 확인했다.
- 실제 바이저의 기본 눈, 좌우 크기/회전/색 변경, 카메라 Y=250/450/900 캡처를 확인했다.
- 근거리에서 곡면 UV에 따른 윤곽 왜곡은 남는다. 비선형 UV를 완전히 보정했다는 의미는 아니다.
- verify_face_runtime.py는 실제 Tick으로 검사하며 결과를 Saved/SugetFace/P1_RuntimeReport.json에 저장한다.
- 감정·깜빡임·시선·바운스는 P2 이후 범위로 남겼다. 최종 감정 형태 승인은 아직 수행하지 않았다.
- Vector2D/LinearColor 세부값 편집 보호를 추가한 최종 DLL 빌드도 성공했다.
- 최종 에디터 재실행 후 BP 컴파일 오류 0개, 저장된 테스트 맵의 두 컴포넌트 연결을 확인했다.
- 최종 DLL에서도 런타임 검사 10개를 다시 통과했다. 종료 후 dirty 맵/에셋이 없음을 확인했다.
- 세부 필드의 실제 Details UI 클릭 검증은 하지 않았다. 구조체 전체 변경 경로는 PIE에서 확인했다.

검증 캡처는 Saved/Screenshots/MCP 아래에 저장했다.
기본 눈: capture_editor_viewport_result_20261005_185330_371.png.
좌우/상하: capture_editor_viewport_result_20261005_185232_793.png.
Saved 경로의 캡처는 Git 공유 파일이 아니다. 다른 환경에서는 테스트 맵과 DebugUV로 재현한다.

### 2026-10-05 — P2 윤곽 옵션 및 정지 포즈

- 위/아래 좁힘, 타원 보간, 초승달 변형·휘어짐·두께, 윗눈꺼풀 높이·기울기·곡률 추가.
- 모든 옵션을 좌우 독립 BP 구조체와 MID 출력·동일 목표 판정·보간에 연결했다.
- P2 전용 함수/머티리얼과 11포즈 맵을 생성했다. P0/P1 에셋과 메인 봇 BP는 보존했다.
- C++ 전체 빌드 성공, BP 컴파일 실행, P2 scalar 25개 확인, 셰이더 컴파일 통계 확인.
- Simulate에서 A~F·비대칭 웃음·슬픔 두 형태를 실제 바이저 캡처로 확인했다.
- 최종 수치는 조절 시작점이며 사용자 레퍼런스 일치/형태 승인은 아직 받지 않았다.
- 첫 보간 검사는 백그라운드 에디터 3Hz 때문에 중간 프레임을 놓쳐 실패했다.
  검사 길이를 늘려 재검증을 통과했다. 제품 보간 기본값은 그대로 유지한다.
- 자동 깜빡임·감정 요청·시선·바운스는 P3 이후다.

- P2 런타임 검사 12항목 통과: 새 필드 9개의 중간값·반복 요청 완료·Tick 정지 및 좌우/봇 독립성.
- P2 맵 재로드 후 물방울 설정과 머티리얼 연결 보존을 확인했다. P2 에셋 저장 후 dirty 항목 없음.

### 2026-10-05 — 이름 프리셋 목록 생성기

- 이름을 키로 하는 좌우 눈 설정 목록과 저장 이름 입력을 추가했다.
- 현재 목표 설정 캡처 버튼, 이름 적용 BP 함수, 같은 이름 갱신을 구현했다.
- 감정 상태 머신/깜빡임을 추가하지 않고 기존 좌우 독립 보간을 사용한다.
- 에디터 BP/맵 저장과 PIE 임시 목록의 차이를 사람용 문서에 기록했다.
- 빌드 및 실제 저장/적용 검증 결과는 아래에 기록한다.

- PC 종료 뒤 재빌드 성공을 다시 확인했다.
- 복제 월드를 바로 로드하는 방식은 에디터 GC 오류로 실패했다. 원본 값을 읽고 새 빈 맵에
  설정만 옮기는 생성기로 교체했으며 원본 P2 맵을 보존했다.
- 별도 L_SugetFacePresets 맵에 11개 프리셋 생성·저장을 확인했다.
- 에디터 저장 버튼의 실제 UFUNCTION 호출, None 거부, 대소문자 동일 이름 갱신을 확인했다.

- 런타임 이름 적용 검사 10항목 통과. 저장 목록 재로드 후 11개 유지 및 PIE 임시 항목 미전송 확인.
- 검증 결과: Saved/SugetFace/Presets_RuntimeReport.json. 프리셋은 초기화 이후 이름으로 좌우 보간한다.

### 2026-10-05 — 프리셋 선택과 에디터 실시간 적용

- Preset Name을 현재 목록 키의 드롭다운으로 변경하고 BP Setter와 Details 변경을 연결했다.
- New Preset Name은 새 이름 저장용으로 분리했다. 비우면 선택한 이름을 갱신한다.
- On Expression Preset Changed 델리게이트는 유효한 목표 변경을 알리며 반복 요청은 생략한다.
- 저장된 선택은 BeginPlay에 적용한다. 정지된 에디터의 배치 액터도 MID로 미리보기한다.
- Expression Presets에서 현재 선택한 항목의 값을 수정하면 바로 재적용한다.
- 프리셋/저장 이름 편집에서 컴포넌트 재생성을 막아 MID와 보간 상태를 유지한다.
- TerGameEditor Win64 Development 빌드 성공. 정지 에디터 4항목 및 런타임 13항목 통과.
- 검증: Saved/SugetFace/Presets_EditorReport.json, Presets_RuntimeReport.json.
- 에디터 테스트는 배치 액터 기준이다. 원본 테스트 맵과 BP 에셋은 저장하거나 덮어쓰지 않았다.

### 2026-10-05 — P3 시간차 깜빡임

- Blink Duration 전체 길이 방식, 기본 0.2초 승인 및 구현.
- Blink Poses의 A~F를 Expression Presets 이름으로 연결하고 좌우 8포즈 순서를 평가한다.
- 형태를 Smoothstep 보간하며 현재 표정의 위치·크기·회전·색상을 기준으로 적용한다.
- Blink/Is Blinking BP API 추가. 진행 중 재호출과 누락된 포즈는 false로 거부한다.
- 현재 감정 보간과 깜빡임을 독립 평가하며 종료 후 최신 표정으로 복귀한다.
- TerGameEditor Win64 Development 빌드 및 런타임 검증 12항목 통과.
- Saved/SugetFace/P3_RuntimeReport.json: 8포즈 구간을 3.2초로 확대해 순서/보간 평가,
  0.2초 및 큰 DeltaTime 종료, 최신 감정 복귀, 전체 프리셋 불변성 확인.
- 원본 맵과 사용자 프리셋은 저장하거나 덮어쓰지 않았다. 실제 속도의 시각 승인은 사용자 확인 대상.
- 시퀀서 Event Track/Anim Notify에서 Blink 호출 가능. 실제 트랙/Notify 연결은 아직 만들지 않았다.
- 정지 에디터 시퀀서 스크럽용 진행도 트랙과 자동 타이머는 후속 범위다.

### 2026-10-05 — F 입력 테스트 수정

- BP_SugetFaceTest의 F Pressed → Blink 연결은 유효했으나 Auto Receive Input이 Disabled였다.
- 테스트 BP 기본값을 Player 0으로 변경하고 컴파일·저장 및 배치 액터 전파를 확인했다.
- 실제 F 키 입력에 따른 동작 관찰은 사용자 Play 테스트로 확인해야 한다.

### 2026-10-05 — 얼굴 편집 프레임워크

- 기존 P2/P3와 사용자 프리셋을 ed18f5f로 로컬 커밋했다. 사용자 지시에 따라 푸시하지 않았다.
- 공유 포즈 라이브러리와 좌우 키 기반 얼굴 애니메이션 Data Asset을 추가했다.
- 기존 TerEditor 모듈에 전용 편집 창·독립 3D 미리보기·포즈 복제/가져오기·에셋 저장을 추가했다.
- 좌우 키 추가·8포즈 깜빡임 키 생성·재생·스크럽과 Duration 변경의 키 비례 조절을 구현했다.
- 게임 컴포넌트는 공유 라이브러리 포즈와 얼굴 애니메이션 재생/정지를 지원한다.
- TerGameEditor 빌드와 Ter.SugetFace.AnimationEvaluation 자동화 테스트 통과.
- 편집 창 열기 및 독립 미리보기 렌더링 확인. 작은 바이저의 미리보기 크기를 정규화했다.
- 전체 길이 편집의 키 비례 조절과 Framework_RuntimeReport.json 런타임 9항목 통과.
- 기존 11개 포즈를 새 DA_SugetFacePoses에 복사하고 DA_SugetBlink에 8포즈 좌우 트랙을 저장했다.
- 원본 BP/맵/프리셋은 덮어쓰지 않았다. 개발 중 사용자가 저장한 맵 변경도 그대로 보존했다.
- 키/윤곽 드래그 UI와 시퀀서 전용 트랙은 아직 구현하지 않았다.

### 2026-10-05 — 포즈 배치 타임라인과 전체 애니메이션 목록

- 사용자 승인: 좌우 눈 트랙과 양쪽 동시 배치. 라이브러리 구분 없이 모든 얼굴 애니메이션 표시.
- 포즈 목록 드래그 → 시간축 배치, 키 이동·우클릭 포즈/보간 편집·Delete 삭제 구현.
- 양쪽 배치는 같은 시간의 독립 키 두 개를 추가하며 이후 각각 이동할 수 있다.
- 빈 시간축 클릭/드래그 스크럽, 편집 후 미리보기, Undo/Redo 갱신 연결.
- 모든 SugetFaceAnimation 에셋 목록과 수동 새로고침, 선택 시 연결 라이브러리 로딩 구현.
- 원본 봇/프리셋·런타임 셰이더 변경 없음. 편집기 코드와 사용 문서만 수정한다.
- TerGameEditor Win64 Development 최종 빌드 성공.
- Ter.SugetFace.TimelineEditing 자동화 테스트 통과: 실제 Slate 드롭으로 좌우/양쪽 배치,
  시간 변환·경계 제한·포즈/보간 변경·삭제·누락 포즈 거부 확인.
- 숨긴 테스트 창의 실제 마우스 캡처로 키 시간 이동, 반대 눈 유지, 캡처/트랜잭션 종료 확인.
- 전용 패널에서 포즈 목록·애니메이션 목록·좌우/양쪽 시간축과 독립 얼굴 미리보기 표시 확인.
- Undo/Redo 미리보기 갱신은 연결했으나 전체 UI를 사람이 조작하는 종합 검증은 미실시.
- 에디터 DLL 잠금은 에디터 종료 후 재빌드로 해소했다. 커밋/푸시는 실행하지 않았다.

### 2026-10-06 — 작업 스냅샷과 다음 단계 정리

- 프레임워크·커스텀 타임라인·테스트·생성 도구·사용자 작성 얼굴 에셋을 로컬 커밋 대상으로 묶었다.
- 사용자 저장 맵과 DA_SugetSad/DA_SugetSmile도 현재 디스크 상태로 보존한다.
- 마지막 코드 빌드와 TimelineEditing 검증은 2026-10-05에 통과했다. 이번에는 코드 변경 없이 문서만 갱신했다.
- 에디터가 종료된 상태여서 사용자가 후속 저장한 얼굴 에셋의 런타임 재생 검증은 이번 턴에 수행하지 않았다.
- 다음 단계 E2 계획을 인수인계·AI 명세·진행도 세 문서에 기록했다.
- 사용자 지시대로 원격 푸시는 하지 않는다.

### 2026-10-06 — 편집기 E2 기본 Sequencer

- 기존 시간축을 기본 ISequencer 위젯으로 교체했다. 좌우 포즈 구간과 양쪽 드롭 트랙을 추가했다.
- 저장은 기존 Data Asset을 유지하며 작업용 시퀀스를 에셋으로 만들지 않는다. 런타임 코드는 변경하지 않았다.
- 구간 시작 시간·PoseName·Blend를 기존 키와 왕복하고 커서 시각을 독립 얼굴 미리보기에 연결했다.
- SequencerEditing 자동화 테스트 통과: 왕복·빈 트랙·보간 유지·이동·삭제·Undo/Redo·양쪽 배치·누락 포즈 거부.
- 실제 전용 탭에서 기본 Sequencer의 툴바·포즈 구간·재생 커서와 얼굴 미리보기 표시 확인.
- 초기 구간 로딩에서 UE 5.8 AddSection 가상 API 누락을 확인해 엔진 래퍼 호출로 수정했다.
- 커스텀 시간축 구현/테스트를 제거하고 드래그 항목은 STerSugetPoseTile로 유지한다.
- TerGameEditor Win64 Development 최종 빌드 성공.
- 사용자 Blink/Sad/Smile 에셋의 복사본으로 왕복 변환 후 키 개수·이름·보간·시간 정밀도 유지 확인.
- 기본 Sequencer 트랙 이름과 독립 얼굴 미리보기 화면 확인. GC 후에도 미리보기 액터 유지 확인.
- 미리보기의 약한 참조를 FGCObject 참조로 교체해 에셋 로딩 중 사라지는 문제를 수정했다.
- 전체 드래그/복사/스냅/Properties 조작의 종합 수동 검증과 실제 저장 후 재시작 검증은 남아 있다.

### 2026-10-06 — P4 감정 전환

- 첫 요청 깜빡임 허용, 진행 중 동작 유지 후 최신 목표 전환, 감정 깜빡임만 간격 계산으로 확정했다.
- ExpressionBlinkInterval 기본 0.5초, 요청별 Blink Before Change 우회, 완료 델리게이트를 추가했다.
- 기존 눈 보간·8포즈 깜빡임·애니메이션 평가를 재사용한다. 연기는 BP에서 직접 호출한다.
- TerGameEditor Win64 Development 빌드 통과. ExpressionTransition/AnimationEvaluation 자동화 통과.
- 실제 바이저 PIE에서 7항목 통과: 첫 요청 깜빡임·Smile/Sad 도달·간격 내 직접 보간·반복 요청 억제·연기·MID 유지.
- Saved/SugetFace/P4_RuntimeReport.json에 샘플과 결과를 기록했다. 실제 속도의 감상은 사용자 확인 대상이다.
- 테스트 전용 월드의 중복 초기화 오류를 수정했다. 원본 맵/얼굴 에셋에는 저장하지 않았다.
- 최종 빌드와 ExpressionTransition 재검증 통과. BP_SugetFaceTest 컴파일 오류 0개 확인.
- 사용자 얼굴 에셋과 E2 편집기 변경을 보존한다. 자동 깜빡임과 P5 시선은 추가하지 않았다.

## 컴포넌트 작성 UI 정리 — 2026-10-06

- 생성 이름·저장 함수·저장 버튼 제거, 로컬 목록과 좌우 눈 모양 Details 숨김.
- 전용 에디터 작성 / BP 라이브러리 선택·런타임 제어로 역할 분리.
- 이전 프리셋 데이터와 에디터 가져오기, 런타임 좌우 눈 Setter 보존.
- 검증: TerGameEditor Win64 Development 빌드 성공.
- BP_SugetBot / BP_SugetFaceTest 컴파일 오류 0개.
- Ter.SugetFace.ExpressionTransition 통과: 작성용 속성/함수 제거와 런타임 전환 검증.
- 정지 에디터 표정 선택 검사 통과. 라이브러리 연결 없이 이전 저장 포즈 11개 유지 확인.
- 관련 Python 스크립트 문법 검사 통과. 원본 BP·맵·라이브러리 에셋은 재저장하지 않았다.
- 사람용·AI 구현·진척 문서 3종 갱신 완료.

## 감정 블링크 복귀 수정 — 2026-10-06

감정 전환은 기존 표정 → 블링크 → 다음 표정으로 이어진다.
좌우 눈의 닫힘 프레임 이후 최신 목표로 Smoothstep 보간하며, 다시 뜬 포즈와 종료 시 목표가 일치한다.
블링크가 끝난 뒤 기존 표정으로 돌아가 별도 보간하는 단계는 제거했다.
수동 블링크만 현재 표정으로 복귀한다. 진행 중 새 요청은 블링크를 재시작하지 않고 목표만 갱신한다.
깜빡임 없는 전환은 기존 Interpolation Duration을 사용한다.

검증 완료: TerGameEditor 빌드, Ter.SugetFace.ExpressionTransition 회귀 테스트 통과.
실제 PIE/MID 8항목 통과: 종료 후 이전 표정 보간 없음, 다음 표정 정확 적용, 반복 요청 및 연기 재생 유지.
결과: Saved/SugetFace/P4_RuntimeReport.json. 원본 BP·맵·얼굴 에셋에 검사 변경을 저장하지 않았다.

## 랜덤 자동 깜빡임 — 2026-10-06

Face > Blink > Auto의 Auto Blink Enabled는 기본 켜짐이다.
Auto Blink Min Interval / Max Interval은 기본 2~5초이며 매 예약마다 균등 무작위로 선택한다.
간격은 깜빡임을 마친 뒤부터 계산한다. 시작 시에도 무작위 시간을 기다린다.
최소 0.1초로 제한하고 역전된 범위는 정렬한다. 같은 값이면 고정 간격이 된다.
대기는 단발 월드 타이머로 처리하며 컴포넌트 Tick은 대기 때문에 켜지지 않는다.
표정 전환·좌우 눈 보간·얼굴 애니메이션 중에는 자동 깜빡임을 건너뛰고 다음 시점을 예약한다.
수동/감정 깜빡임이 시작하면 기존 자동 예약을 취소하고 종료 시 새 간격을 예약한다.
자동 깜빡임은 현재 표정으로 복귀하며 감정 전환의 Expression Blink Interval을 갱신하지 않는다.
BP의 Set Auto Blink Enabled로 런타임에 켜고 끈다. 끄더라도 진행 중 깜빡임은 마친다.
BP로 간격만 바꾸면 다음 예약부터 적용하며, 런타임 Details 편집은 즉시 새로 예약한다.
EndPlay에서 타이머를 해제한다. 정지 에디터에서는 자동 깜빡임을 실행하지 않는다.

검증 완료: TerGameEditor 빌드 성공, BP_SugetBot / BP_SugetFaceTest 컴파일 오류 0개.
ExpressionTransition 회귀 테스트에서 랜덤 범위·재예약·연출/보간 중 회피·비활성화·EndPlay 해제 통과.
실제 PIE 자동 깜빡임 검사 6항목과 기존 감정 전환 8항목 통과.
검사 범위 0.25~0.4초에서 실제 대기 간격 0.300 / 0.383 / 0.350초 확인.
결과: Saved/SugetFace/AutoBlink_RuntimeReport.json 및 P4_RuntimeReport.json.

## 애니메이션 이후 동일 표정 요청 수정 — 2026-10-06

재현: 저장 표정 A_Basic → 얼굴 애니메이션 재생·교체 → A_Basic 보간 요청.
기존 코드는 저장된 이름과 목표 눈이 같으면 성공을 반환하며 재생 중 애니메이션을 유지했다.
실제 화면 CurveBlend=1인데 목표는 0이며, 요청 후 전환 상태도 false로 남는 것을 PIE에서 확인했다.
SetExpressionByName의 동일 목표 조기 종료는 PlayingAnimation이 없을 때만 적용하도록 수정한다.
재생 중 요청은 실제 표시 포즈를 시작값으로 복사하고 애니메이션을 중단해 요청 표정으로 전환한다.
SetPresetName도 같은 경로를 사용한다. 연기 중이 아닌 반복 요청의 재시작 방지는 유지한다.
동일 목표 복귀는 목표 변경 알림을 반복하지 않으며 실제 전환 완료 알림은 발생한다.

검증 완료: 수정 전 PIE/MID에서 동일 이름 요청이 무시되는 원인 재현.
수정 후 TerGameEditor 빌드·두 BP 컴파일·ExpressionTransition 회귀 테스트 통과.
실제 PIE/MID 8항목 통과: 애니메이션 교체, 동일 이름 복귀, BP Setter, 다른 표정, 잘못된 이름, MID 유지.
결과: Saved/SugetFace/AnimationExpression_RuntimeReport.json. 에디터 포즈/애니메이션 에셋은 수정하지 않았다.

## Skeletal Mesh Details 변경 후 표정 복원 — 2026-10-06

사용자 오류는 얼굴 애니메이션이 아니라 PIE/Simulate 중 Skeletal Mesh의 Animation 값 변경이다.
실제 BP_SugetBot에서 AnimationData 변경으로 Face Component가 재생성되는 것을 확인했다.
Smile 이름은 유지됐지만 LeftEye 목표와 MID CurveBlend가 1에서 Basic의 0으로 초기화됐다.
엔진 경로: SkeletalMeshComponent::PostEditChangeProperty → ActorComponent의
ConsolidatedPostEditChange → RerunConstructionScripts → BeginPlay → 캐시 속성 복원.
PresetName은 나중에 복원되고 MID·비공개 보간값은 앞서 BP 기본값으로 초기화되어 서로 어긋났다.
PostApplyToComponent에서 복원된 PresetName으로 목표 눈과 표시값을 즉시 맞추고 자동 타이머를 재예약한다.
재생성 복원은 감정 변경/완료 알림을 발생시키지 않는다. 정지 에디터에는 실행하지 않는다.
스켈레탈 애니메이션·엔진 코드·BP 그래프는 수정하지 않는다.
이전 동일 이름/얼굴 애니메이션 수정은 별도 재현된 문제이며 이번 사용자 오류 원인과 구분한다.

추가 원인: FaceMaterial도 BeginPlay 뒤 인스턴스 값으로 복원된다.
실제 오류 상태에서 FaceMaterial=M_SugetFaceShapes인데 MID.Parent=M_SugetFaceProcedural이었다.
CurveBlend=1 기록만으로는 곡선 셰이더가 사용되는지 증명할 수 없어 이전 검증이 불충분했다.
InitializeFace는 MID 존재뿐 아니라 Parent가 현재 FaceMaterial과 일치하는지 확인한다.
다르면 MID를 다시 생성하고 복원된 눈 설정을 적용한다. 기존 머티리얼 에셋은 수정하지 않는다.
회귀 검증에는 MID.Parent 일치와 곡선 파라미터의 실제 존재 여부, 화면 검사를 추가한다.

추가 수정 검증 완료: TerGameEditor 빌드·두 BP 컴파일·ExpressionTransition 통과.
실제 Skeletal AnimationData 2회 변경 후 MID.Parent 일치·표정 전환 회귀 4항목 통과.
오류 PIE에서 같은 Smile 입력의 MID 부모만 바꾸자 초승달 눈이 화면에 나타났다.
수정 DLL 재시작 후에는 실제 바이저 MID를 RenderTarget으로 렌더링하여 곡선 눈을 확인했다.
이미지: Saved/SugetFace/SmileShader_AfterReconstruction.png.

검증 완료: TerGameEditor 빌드, BP_SugetBot·BP_SugetFaceTest 컴파일,
Ter.SugetFace.ExpressionTransition 자동화 회귀 테스트 통과.
L_HUDTest의 실제 BP_SugetBot에서 PIE AnimationData 변경을 두 번 수행했다.
Smile·Sad_Curve 유지와 변경 후 Details·BP Setter 표정 전환의 4항목이 통과했다.
검증 스크립트: Tools/SugetFace/verify_face_skeletal_animation_runtime.py.
실제 MID 값과 바이저 슬롯 연결을 검사했으며 결과는
Saved/SugetFace/SkeletalAnimation_RuntimeReport.json에 기록한다.
재생성 중 깜빡임·연기의 중간 진행도는 보존하지 않고 선택된 표정으로 복원한다.

## Lower Lid 추가 — 2026-10-06

좌우 Eye Settings의 Eye|Lid에 LowerLidHeight, LowerLidTilt, LowerLidCurve를 추가한다.
높이는 1에서 아랫끝으로 열리고 -1로 낮추면 아래에서 위로 가린다.
기울기는 양수일 때 오른쪽으로 내려가며 곡률은 양수일 때 중앙이 아래로 휜다.
기본값 1/0/0은 기존 포즈의 모양을 유지한다. Upper Lid와 독립적으로 함께 적용한다.
공통 BlendEyes·동일 목표 비교·MID 전달에 포함하여 표정 전환과 애니메이션에서 보간한다.
기존 표정 에디터의 구조체 Details에 자동 노출되어 라이브러리 포즈로 저장한다.
MF_SugetEyeShapeP2와 M_SugetFaceShapes에 입력과 좌우 파라미터만 추가한다.
기존 그래프 연결과 포즈 에셋을 유지하며 원본 머티리얼은 Saved/SugetFace/LowerLidBackup에 보관한다.
검증 스크립트: Tools/SugetFace/verify_face_lower_lid_runtime.py.
검증 완료: 최종 TerGameEditor 빌드·BP 2개 컴파일·ExpressionTransition 회귀 통과.
PIE에서 Lower Lid 3개 값의 중간 보간, 동일 요청 반복 후 완료, 우측 눈 불변을 확인했다.
실제 MID 렌더링의 아래쪽 곡선 잘림을 LowerLid_Clipped.png로 확인했다.
기존 12개 포즈의 좌우 LowerLidHeight 기본값이 모두 1로 로드되는 것도 확인했다.
결과: Saved/SugetFace/LowerLid_RuntimeReport.json.

## 점형 포즈 타임라인 — 2026-10-06

포즈마다 길이를 가진 섹션 바를 만들던 UI를 점형 Sequencer 키로 교체한다.
좌우 눈마다 무한 섹션 하나와 FTerSugetPoseChannel을 두고 배경 바·길이 핸들을 숨긴다.
각 키는 시각과 포즈 이름·Blend를 가진다. 양쪽 배치는 두 눈에 같은 시각의 키를 추가한다.
같은 시각의 드롭은 기존 키를 교체한다. 포즈 목록 드래그, 기본 키 이동·삭제·Undo를 유지한다.
기존 Data Asset의 LeftKeys/RightKeys 형식과 런타임 보간은 변경하지 않는다.
기존 애니메이션을 열 때 자동으로 점형 키에 변환하며 저장은 기존 배열로 되돌린다.
점 사이에 공간이 충분하면 포즈 이름을 표시한다. 키 속성은 기본 Sequencer 키 메뉴로 편집한다.
검증 완료: TerGameEditor 최종 빌드 및 Ter.SugetFace.SequencerEditing 회귀 통과.
기본 키 속성 생성, 키 이동·삭제·Undo/Redo, 양쪽 동시 배치를 확인했다.
Blink/Sad/Smile 에셋의 포즈·Blend·타이밍과 편집하지 않은 배열 순서가 유지된다.
초↔내부 프레임 변환의 반 틱 이하 오차는 변경으로 보지 않는다.
실제 얼굴 편집기 화면에서 구간 바 대신 마름모 키와 포즈 이름을 확인했다.

## 얼굴 편집기 배치 정리 — 2026-10-06

STerSugetFaceEditor의 Slate 배치만 변경한다. 상단은 PoseDetails / Preview 두 영역이다.
하단 300px은 AnimationList / NativeTimeline / PoseList 순서의 가로 Splitter다.
AnimationDetails 생성·바인딩·갱신·멤버를 제거한다. 원본 키 데이터 및 평가기는 유지한다.
상단 선택값에 포즈 라이브러리·편집할 애니메이션·미리볼 포즈 라벨을 붙이고 버튼 툴팁을 제공한다.
Duration은 타임라인 위의 숫자 입력으로 유지한다. 확정 시 에셋의 Pre/PostEditChange를 호출해
기존 비례 키 조절 및 Undo 규칙을 사용하고 Sequencer를 다시 로드한다.
검증 완료: TerGameEditor 빌드 통과. 실제 편집기 화면에서 상단 라벨,
왼쪽 전체 포즈 편집, 하단 좌측 애니메이션/중앙 타임라인/우측 포즈 목록,
애니메이션 Details 제거 및 재생 길이 입력 표시를 확인했다.
화면: Saved/Screenshots/MCP_20261006_144403.png.

## 점형 타임라인 드롭·키 포즈 선택 수정 — 2026-10-06

드래그 중 SequencerCore의 STrackAreaView::OnPaint가 열린 FrameRange의 끝점을 읽어
RangeBound.h의 Type != Open assert로 종료되었다. OnAllowDrop에서 허용 여부와 별도로
FrameNumber~FrameNumber+1의 유한 범위를 제공하여 점형 드롭 미리보기를 안전하게 그린다.

기본 키 Edit는 UObject Details가 아닌 독립 구조체 Details다. GetOptions는 OuterObjects로
함수를 찾으므로 섹션의 WeakOwningObject만 지정해도 포즈 목록을 얻지 못한다.
FTerSugetPoseValue에 원천 애니메이션 참조를 담고 전용 구조체 속성 선택기로 해당 라이브러리의
포즈와 None을 제공한다. 선택값은 PropertyHandle로 변경하여 기본 키 저장·Undo를 유지한다.
시퀀스 로드/포즈 드롭 모두 원천을 설정한다. 런타임 Data Asset의 키 형식은 변경하지 않는다.
회귀 테스트에 실제 트랙 편집기의 OnAllowDrop/OnDrop과 유한 범위, 키 목록 원천을 추가한다.
검증 완료: TerGameEditor 빌드 및 Ter.SugetFace.SequencerEditing 통과.
실제 TrackEditor OnAllowDrop/OnDrop 호출, 열린 입력 범위의 유한화,
로드·드롭 키의 라이브러리 포즈 목록, 이동·삭제·Undo/Redo 및 기존 에셋 보존 확인.
실제 마우스 드래그 및 우클릭 선택기 클릭은 미검증이며 코드 경로 회귀 검증 결과와 구분한다.

## 윤곽 기반 제작 페이즈 — 2026-10-06

기존 작업 로컬 커밋: 45eb09b. 이번 윤곽 개발은 해당 커밋 이후 변경으로 남긴다.
C0: 단일 눈 고정 8점·베지어 핸들 편집, UI 근사 SDF, 저장/Undo (구현 완료).
C1: 공통 점 개수/번호를 가진 좌우 포즈 라이브러리 (구현 완료).
C2: 기존 점형 타임라인에 포즈별 점/핸들 보간 연결 (구현 완료).
C3: 실제 바이저·감정·깜빡임/시선 합성 및 렌더링 비용 검증 (예정).
P5 시선 개발보다 먼저 윤곽 제작 규격을 검증한다. 기존 얼굴 시스템은 보존한다.

C0 검증: TerGameEditor 빌드와 ContourGeometry/ContourEditing 자동 테스트 모두 통과.
닫힌 곡선, 점/핸들 보간, 잘못된 점 개수 거부, 점 이동, 대칭/독립 핸들,
MID 값 갱신과 Undo/Redo를 코드 경로에서 확인했다. 실제 마우스 드래그는 미검증이다.
새 윤곽·머티리얼 저장 후 재시작하여 8점과 머티리얼 참조가 유지됨을 확인했다.
실제 화면에서 청록색 눈과 윤곽/핸들의 일치를 확인했다.
화면: Saved/Screenshots/MCP_20261006_152659.png.
최초 화면 검증의 TArray 자기 참조 Add assert는 첫 점을 값으로 복사하여 해결했다.
고곡률 형태 품질과 여러 봇의 렌더링 비용은 아직 검증하지 않았다.

## 윤곽 포즈·타임라인 C1/C2 — 2026-10-06

C1: 기존 포즈 라이브러리에 선택적인 좌우 8점 윤곽 저장, 같은 편집 캔버스 재사용 구현.
C2: 기존 네이티브 점형 Sequencer 키를 유지하고 위치/핸들 보간 및 UI SDF 미리보기 연결.
9종 샘플 포즈와 시간차 Blink/Smile/Sad 예제를 독립 폴더에 생성·저장했다.
기존 수치 포즈/애니메이션 에셋은 자동 변환하거나 덮어쓰지 않는다.
C3 실제 바이저·FaceComponent·감정/깜빡임 통합과 렌더링 비용 검증은 예정이다.
검증 진행 중: 빌드, 기존 평가/Sequencer 회귀, 윤곽 평가/편집/프레임워크 테스트.

검증: 빌드 통과. ContourGeometry/Editing/Animation/Framework와 기존
AnimationEvaluation/SequencerEditing 등 6개 자동 테스트 통과.
프레임워크 테스트는 포즈 생성/중복 거부/복제, 오른눈 키 배치와 스크럽 경로를 검사한다.
샘플 3개 애니메이션을 각각 121시각(총 363시각) 평가하여 좌우 8점 유지를 확인했다.
0.05초에 왼눈은 닫힘 물방울, 오른눈은 닫힌 눈으로 시간차가 평가됨을 확인했다.
기존 Blink/Smile/Sad 라이브러리의 윤곽 배열은 빈 상태이며 원본 에셋 변경도 없다.
실제 화면의 편집 가이드/좌우 SDF 눈/기존 점형 타임라인을 확인했다.
화면: Saved/Screenshots/MCP_20261006_154033.png.
실제 마우스 드래그/키 메뉴 클릭과 모든 예제의 미적 조형 검수는 미검증이다.
Undo 이후 타임라인 미리보기 시각/상태와 포즈 편집 상태를 각각 유지하도록 마지막 보정했다.

최종 링크 중 종료 코드 0인 UnrealEditor 프로세스가 DLL 이미지 잠금을 유지했다.
정상 종료 로그/Windows 종료 코드/디버거 미연결을 확인했고 Stop-Process/taskkill은 실행 중
인스턴스가 없다고 응답했다. 잠긴 TerEditor/NarshaMCP DLL을 exit-193768.dll로 보관한 뒤
정상 파일명으로 재링크하여 빌드를 완료했다. 원본 에셋/프로젝트 설정은 변경하지 않았다.

최종 Undo 보정 빌드 후 ContourFramework/SequencerEditing 재검증 모두 통과.
새 에디터에서 저장된 9개 윤곽 포즈/미리보기 머티리얼/좌우 8개 깜빡임 키를 다시 읽었다.
정상 DLL은 새로 빌드되어 로드됐다. 임시 exit-193768.dll 2개는 Windows 잠금으로 삭제하지
못해 보관 중이다. 잠금 해제 후 이 두 임시 파일만 정리할 수 있으며 정상 DLL은 유지한다.

## 다중 선택·좌우 미러링 — 2026-10-06

사각 영역 선택, Shift 추가 선택, 선택점 그룹 이동, 현재 편집 눈→반대 눈 중앙 미러링 구현.
ContourEditing 회귀에 역방향 사각 선택, 추가 선택, 선택점/비선택점 이동, 상대 핸들 보존,
그룹 Undo, 우측→좌측 반사·점 순서·핸들 교환·원본 보존·Undo 검사를 추가했다.
검증 완료: TerGameEditor 빌드 통과. ContourEditing/ContourFramework/ContourAnimation/
ContourGeometry 자동 회귀 4개 통과. 실제 마우스 조작의 시각 검수는 별도다.

## C3 컨투어 BP 표시 연결 — 2026-10-06

기존 BP 선택 속성으로 컨투어 포즈를 읽고 바이저 MID에 점·핸들을 전달하도록 구현했다.
M_SugetFaceContours Surface를 생성·저장했고 셰이더 통계의 compiled 경로로 컴파일 확인했다.
기존 수치 Surface/UI 머티리얼은 유지했다. 테스트에 이름 선택·동일 이름 윤곽 보간·
MID 파라미터·컨투어 깜빡임 복귀·수치 포즈 전환 시 분기 해제를 추가했다.
C++ 빌드 통과. ExpressionTransition 및 기존 윤곽/Sequencer 포함 얼굴 자동 테스트 7개 통과.
실제 BP_SugetBot 임시 인스턴스의 SugetBotVisor 슬롯 0에 MID 적용을 확인했다.
컨투어 Smile을 적용한 실제 MID의 RenderTarget 출력에서 좌우 웃음 윤곽을 확인했다.
화면: Saved/SugetFace/ContourRuntimeSmile.png. 전투 PIE 종합 조작 검증과 다수 봇 비용 측정은 미실행.
수치↔컨투어 모핑과 다수 봇 성능 측정은 이번 범위에 포함하지 않았다.

## 라이브러리별 크기 불일치 수정 — 2026-10-06

기본 HalfSize가 같은데 컨투어 출력만 작았던 원인은 Surface의 local→캔버스 좌표 척도였다.
좌우 Custom 코드와 생성 스크립트를 수정하고 머티리얼 재컴파일·저장했다. C++ 변경은 없다.
실제 BP_SugetBot 임시 인스턴스/MID의 512×256 RenderTarget을 픽셀 측정했다.
수치 기본 좌우 96×64, 컨투어 기본 좌우 96×67/96×66, 컨투어 닫힘 좌우 154×4 확인.
높이 2~3px 차이는 사용자가 편집한 기본 윤곽 상하 돌출이며 원본 포즈는 유지했다.
검증 스크립트 Saved/SugetFace/verify_contour_scale.py, 결과 ContourScaleVerification.json.

## 표정별 진입 연출 프레임워크 — 2026-10-06

Expressions/FinalPose/EntryAnimation 데이터와 0.5초 요청 간격 규칙 구현.
Face Editor의 게임 표정 추가·선택, 최종 포즈 연결, 진입 생성/연결/타임라인 열기,
연결 에셋 함께 저장 구현. 기존 포즈·컨투어·좌우 눈 키 편집을 재사용한다.

UE 5.8 Development Editor 빌드 성공. Ter.SugetFace 자동 테스트 7개 모두 통과.
ExpressionTransition에 전용 진입 선택, 동일 요청 재시작 방지, 빠른 요청 생략,
현재 표시 기준 중단 보간, 마지막 중간 포즈→최종 포즈 유지, 표정 전용 드롭다운 회귀 추가.
ContourFramework에 표정 추가/중복 보존/최종 포즈 변경/동일 라이브러리 연결 검증 추가.
새 UI의 실제 마우스 드래그 전체 흐름과 다수 봇 성능 측정은 미실행.

실행 에디터에서 기존 11개 포즈의 export_text 일치(수정 없음)를 확인하고 Surprise만 추가했다.
Base/Smile/Sad/Surprise 연결과 전용 진입 에셋 4개 저장 완료. 각각 같은 라이브러리와
존재하는 최종 포즈를 참조하며 마지막 시각 Evaluate가 성공함을 확인했다.
새 에디터에서 컨투어 라이브러리/Smile 진입 타임라인을 열어 두었다.

## 컨투어 전용화와 Face Editor 통합 — 2026-10-06

수치 모양 렌더 분기·파라미터 전송·보간 제거. 수치 작성 필드는 역직렬화 보관값으로 숨김.
기본 눈은 8점 컨투어. 머티리얼 Custom은 컨투어 전용 코드로 교체하고 수치 파라미터 노드 제거.
별도 Contour Editor의 클래스/탭/메뉴/콘솔 명령 제거. 점 편집기는 Face Editor에 통합.
Face Editor는 컨투어 편집과 Details, 실제 바이저와 좌우 눈 미리보기를 함께 표시한다.

BP_SugetBot과 로드된 L_HUDTest 봇의 머티리얼·라이브러리·선택 표정 연결 변경 및 저장.
퇴역한 수치 에셋 5개는 Face/Legacy로 이동. 기존 시험 맵은 복구용 참조를 유지한다.
이전 BP와 컨투어 머티리얼 파일은 Saved/SugetFace/BeforeContourOnly에 백업.
기존 컨투어 포즈와 진입 연출 키는 수정하지 않았다.

## Face 코드·주석 정리 — 2026-10-06

공개 BP 설정·주요 API 우선, 내부 보조와 이전 저장 데이터 하단 배치.
핵심 흐름 주석과 BP 툴팁 정리. Allman/100열/단일 방어문 규칙 적용.
중복 보간 래퍼·잔여 임포트 제거. Pose Undo 재적용은 스크럽 콜백의 부작용 복원에 필요하여 유지.
점 편집 위젯 파일은 STerSugetFaceContourCanvas로 명명했다.
UE Development Editor 최종 소스 빌드 성공. 회귀 테스트 결과는 아래에 기록한다.

최종 정리 빌드 성공. Ter.SugetFace 자동 테스트 7개 모두 통과.
포즈 Undo의 시간 복원 콜백 부작용을 직접 추적해 선택 포즈 재적용을 유지했고, 회귀로 확인했다.
관련 .h/.cpp의 100자 초과 행 없음, git diff --check 통과.

실행 에디터의 실제 BP_SugetBot 임시 인스턴스에서 기본 연결과 MID 출력을 확인했다.
512×256 렌더 결과 Base 11963 / Smile 3167 / Sad 3052 / Surprise 12232 발광 픽셀.
Custom 노드에 수치 입력/UseContour 분기가 없음을 검사했고 잘못된 윤곽의 Emission=0도 확인했다.
결과 Saved/SugetFace/ContourOnly/Verification.json 및 표정별 PNG. 통합 Face Editor를 열어 두었다.
실제 마우스로 전체 제작 과정을 반복하는 UI 조작 검증과 다수 봇 성능 측정은 미실행.

## 표정별 자동 깜빡임 — 2026-10-06

Expressions에 Allow Auto Blink를 추가하고 자동 타이머 실행 경로에 연결했다.
비허용 표정은 화면을 유지하고 다음 예약에서 설정을 재확인한다. 수동 Blink는 제한하지 않는다.
Base·Surprise 허용, Smile·Sad 비허용. 신규 샘플 생성기도 같은 설정을 사용한다.
Development Editor 빌드 성공, Ter.SugetFace 테스트 7개 통과.
자동 차단·화면 유지·런타임 허용값 재변경·수동 Blink 유지 회귀를 확인했다.
로그: Saved/SugetFace/build-expression-blink.log, test-expression-blink.log.
실행 에디터에서 Expressions 허용값을 저장·재조회했고 기존 모든 포즈가 유지됨을 확인했다.
BP_SugetBot의 자동 깜빡임 활성화와 해당 컨투어 라이브러리 연결도 확인했다.

## P5 시선과 도착 바운스 — 2026-10-07

Set Gaze(Request, Eye), Get Gaze Offset와 BP 요청 구조체·6가지 모드를 추가했다.
시선 구현은 TerSugetFaceGaze.cpp로 모으고 컴포넌트 Tick/최종 MID 출력에 합성했다.
표정 캡처는 시선이 없는 원본 평가를 유지하여 표정 변경 때 이동이 중복 적용되지 않는다.
도착 눌림은 윤곽과 핸들을 화면 이동 축으로 변형하며 종료하면 원래 형태로 복귀한다.
기존 포즈·타임라인·BP 이벤트 그래프·머티리얼 에셋은 이번 구현에서 변경하지 않았다.

Development Editor 빌드 성공, Ter.SugetFace 자동 테스트 8개 통과.
Gaze 회귀: 좌우 독립, 네 시계 방향, 중간 목표 변경, 반복 요청 억제, 모임/벌어짐,
도착 눌림과 복원, 실제 MID 반영, 표정/깜빡임 유지, 추적·대상 소멸·Tick 정지·EndPlay 확인.
실행 에디터의 실제 BP 임시 인스턴스에서 네 방향 우측 눈 출력과 정면 복귀를 검증했다.
512×256 머티리얼 렌더 이미지와 결과: Saved/SugetFace/P5/Verification.json 및 RightClock*.png.
빌드/회귀 로그: Saved/SugetFace/build-p5-gaze.log, test-p5-gaze.log.
실제 봇 로컬 축 조율, 실시간 움직임의 감상과 다수 봇 성능은 P6/사용자 확인 대상으로 남긴다.

## 얼굴 시스템 주석 정리 — 2026-10-07

런타임 표정·컨투어·시선과 Face Editor의 점 편집·대칭·Sequencer 저장 설명을 정리했다.
P5 이전 Tick/표시값 설명을 갱신하고 BP 툴팁 및 내부 시선 상태의 단위·수명을 보완했다.
에셋 반영과 디스크 저장을 구분했다. 기존 포즈·BP 호출과 동작 코드는 변경하지 않았다.
주석·공백을 제외한 C++ 토큰 비교에서 관련 런타임/에디터 16개 파일이 모두 동일했다.
Development Editor 빌드 및 git diff --check 통과. 로그: Saved/SugetFace/build-comment-cleanup.log.
실행 코드가 동일한 주석 작업이므로 새 테스트는 추가하지 않았다.


## 2026-10-07 기존 데모 얼굴 메시 제거

사용자가 제거한 얼굴 메시 선언에 맞춰 cpp의 생성·에셋 로드·가시성 제어를 제거했다. 사용처가 사라진 Emotion 설정과 SetEmotionIndex/SetMouthSpeaking도 제거했다. 검증 결과는 아래 기록한다.

- TerGameEditor Win64 Development 빌드 성공.
- 새 DLL로 BP_SugetBot 로드 및 컴파일 확인: 오류 로그 없음. 기존 TerSugetFace와 DA_SugetContourPoses 연결 유지, 기존 Eyes/Mouth/Speach 하위 컴포넌트 없음. BP 에셋은 저장하거나 수정하지 않았다.
- PIE에서 실제 표정과 몸체 애니메이션 동시 재생은 이번 확인에 포함하지 않았다.


## 2026-10-07 상황별 표정 이름 연결

숫자 Emotion 대신 BP 편집 가능한 ExpressionName으로 상황과 새 Face를 연결했다. None은 표정 요청을 생략한다. Face 컴포넌트는 새로 생성하지 않는다.

- 최종 TerGameEditor 빌드 성공. BP_SugetBot 컴파일 오류 없음, 9개 상황 모두 Expression Name 속성 등록 확인(None). BP 에셋의 표정 이름 배정과 PIE 상황별 시각 확인은 수행하지 않았다.


## 2026-10-07 아틀라스 얼굴과 감정 루프

구현: 아틀라스 파라미터 및 Surface 셰이더, 라이브러리 렌더 선택, 좌우 프레임 키, 감정 LoopAnimation, 고정 기준 포즈·긴 프레임 래핑·깜빡임 병행, Face Editor 루프 선택/타임라인 연결을 추가했다. 회귀 테스트에 Entry→최종→Loop, 같은 감정 요청, 루프 깜빡임, 수동 Stop/재생, Loop 미지정 감정, 프레임 교체 경계를 추가했다.

- 최종 TerGameEditor Win64 Development 빌드 성공 (`Saved/SugetFace/build-atlas-loop-final.log`).
- 최종 DLL에서 `Ter.SugetFace` 자동화 테스트 8/8 성공. 초기 저장 표정의 Loop 시작, Entry/Loop 전환, 반복 요청·깜빡임·수동 중단, 편집기의 Loop 연결·다른 라이브러리 거부·해제를 포함한다 (`test-atlas-loop-final.log`).
- 실제 봇에 임시 라이브러리를 연결한 MID를 GPU 렌더 타깃으로 검증했다. 좌우 프레임 0/0, 0/1, 1/0, 2/4 출력 성공. 열린 눈 높이 64px, 닫힌 눈 10px이며 좌우 독립 선택을 확인했다 (`render-atlas.log`, `AtlasVerification/Verification.json`).
- 명령줄에서는 텍스처 비동기 컴파일의 대체 리소스가 검게 출력될 수 있어 검증 스크립트가 엔진의 `Editor.AsyncAssetCompilationFinishAll` 완료 후 렌더한다. 런타임 코드에 동기 컴파일 대기는 추가하지 않았다.
- 신규 샘플은 `Face/Atlas`의 M_SugetFaceAtlas, DA_SugetAtlasPoses, DA_SugetAtlasBaseLoop 3개다. 기존 BP·컨투어 라이브러리·원본 텍스처는 수정하지 않았다.
- PIE에서 몸체 애니메이션과 함께 재생하는 시각 검증은 수행하지 않았다. 시작 로그의 기존 TargetInfoWidget 머티리얼 경로 오류는 얼굴 작업과 별개이며 수정하지 않았다.


## 2026-10-07 렌더 방식별 Details 분리

모드별 Details 표시 조건과 중첩 눈 속성 표시를 추가했다. 기존 사용자 표정·애니메이션 에셋 변경은 유지했다. TerGameEditor Development 빌드 성공(`Saved/SugetFace/build-mode-details.log`), 기존 Face Editor ContourFramework 테스트 통과(`test-mode-details.log`). 테스트 로그에 EditCondition 오류 없음. 실제 에디터 화면에서 모드 전환 후 표시 항목의 시각 확인은 수행하지 않았다.


## 2026-10-07 전환·눈 수치 커브 편집

구현: 포즈 키 전환 CurveFloat 선택, 좌우 독립 수치 커브 5개, 기본 Sequencer Curve Editor 채널 등록, 초/프레임·탄젠트 변환, 저장/Undo 연동, Duration 비례 조절, 전환 커브 에셋 동반 저장.

검증 항목: 사용자 전환 비율과 빈 커브 fallback, 키 없는 채널 보존, 좌우 독립 수치 덮어쓰기, 크기 하한, 원본 포즈 불변, 아틀라스의 실제 키 시각 교체, 가중 탄젠트의 native/runtime 일치, 수치 키 편집/Undo, 기존 얼굴 회귀 테스트.

- 최종 TerGameEditor Win64 Development 빌드 성공(`Saved/SugetFace/build-face-curves.log`).
- 최종 DLL에서 `Ter.SugetFace` 자동화 테스트 8/8 통과(`Saved/SugetFace/test-face-curves.log`).
- 초기 테스트에서 Sequencer 기본 옵션이 수치 커브의 마지막 키까지 재생 길이를 줄이는 문제를 발견했다. 얼굴 편집기의 전용 설정에서 자동 범위 조정을 끄고, 수치 편집 후 Duration 유지와 뒤쪽 포즈 키 배치를 재검증했다.
- PIE에서 실제 봇의 커브 연출을 눈으로 확인하는 검증은 수행하지 않았다.


## 2026-10-08 편집기 레이아웃과 커브 접근성

요청한 네 열 배치와 하단 타임라인/고정 커브 창을 구현했다. 중복 상단 컨트롤 및 전용 콜백과 하단 개별 눈 미리보기를 제거하고, 기존 Details 및 오른쪽 목록으로 편집 경로를 정리했다. ToolkitHost 부재로 기본 커브 창이 생성되지 않는 엔진 경로를 확인하고 네이티브 채널 모델/패널을 연결했다.

실제 패널 캡처에서 네 열 배치·목록·타임라인·커브 창을 확인했다. 커브 트리 선택이 없는 상태에서 안내 오버레이가 그래프 입력을 막는 문제를 발견해, 드롭다운 선택 모델을 PinCurve로 활성화했다. 전체 보기는 애니메이션 Duration에 맞춰 X축을 표시한다. 최종 빌드·회귀 테스트 결과는 아래 기록한다. 사용자 포즈/애니메이션 데이터는 이번 화면 정리에서 수정하지 않았다.

- 최종 TerGameEditor Win64 Development 빌드 성공(`Saved/SugetFace/build-editor-layout.log`).
- 최종 DLL의 `Ter.SugetFace` 자동화 테스트 8/8 통과(`Saved/SugetFace/test-editor-layout.log`). 고정 모델 표시/활성화, 10개 채널 선택, 실제 네이티브 모델의 키 수정→원본 저장/Undo, 현재 포즈 기반 첫 키, 좌우 독립성, 애니메이션 해제 시 모델 제거를 확인했다.
- 실제 편집기 캡처에서 요청 레이아웃과 안내 오버레이 제거를 확인했다(`Saved/Screenshots/MCP/capture_editor_panel_result_20261008_002307_694.png`). 검사 당시 선택한 레벨 봇이 없어 3D 뷰포트의 실제 얼굴 출력은 확인하지 않았다. PIE 연출 검증은 이번 UI 작업에 포함하지 않았다.

## 2026-10-08 포즈 전환 속도 커브로 수정

사용자 확인: 커브의 목적은 포즈 to 포즈의 전환 속도다. 오른쪽 고정 패널을 포즈 키 선택 기반 전환 그래프로 변경하고, 키별 내장 커브 저장과 기존 외부 커브 호환을 추가했다. 수치 채널 선택 UI는 제거했으며 사용자 수치 커브/포즈 에셋 데이터는 삭제하지 않았다.

검증: 구간 선택·선택만으로 변경 없음·자동 Curve 전환·키별 저장·런타임 중간값·Undo/Redo·재로드·마지막 키 제외·기존 수치 데이터 보존을 확인 중이다. 최종 빌드와 테스트 결과는 아래 기록한다.

- 최종 TerGameEditor Win64 Development 빌드 성공(`Saved/SugetFace/build-pose-transition.log`).
- 최종 DLL의 `Ter.SugetFace` 테스트 8/8 통과(`Saved/SugetFace/test-pose-transition.log`). 실제 FKeySelection.Select 이벤트에서 그래프 활성화를 확인했고, 내장 전환 커브 편집→원본/런타임 반영, Undo/Redo, 외부 에셋 보존/참조 복원, 재로드, 마지막 키 제외 및 기존 수치 커브 보존을 검증했다.
- PIE에서 실제 봇의 전환 연출을 눈으로 확인하는 검증은 수행하지 않았다.
## 2026-10-08 포즈·애니메이션 이름 정리

- 두 라이브러리의 포즈 24개, 애니메이션 11개를 새 규칙으로 변경하고 에셋 저장 완료.
- 에디터에 있던 미저장 LoopSurprise 애니메이션도 DAC_SugetLoopSurprise로 저장했다.
- BP_SugetBot 깜빡임 설정과 Expressions 최종 포즈 및 애니메이션 키 참조 갱신.
- Surprise의 없는 포즈 참조를 사용자 승인에 따라 Surprise_Basic_1로 수정.
- 포즈 export_text 비교로 모양·크기·아틀라스 프레임 보존 확인. 이름을 제외한 전체 키
  export_text 비교로 시간·보간 방식·전환 커브 보존 확인.
- 애니메이션별 21시점, 총 231회 Evaluate 성공. 실제 BP에서 표정 6개 호출 결과와
  깜빡임 포즈 이름 6개 해석을 확인했다. PIE의 자동 깜빡임 시각 검증은 수행하지 않았다.
- 백업: Saved/SugetFace/rename-backup-20261008-081913. 계획/결과: rename-plan.json, rename-result.json.
- C++ 기본 이름과 회귀 테스트 참조 갱신. 새 소스의 DLL 빌드·자동화 테스트는 아직 미실행.
- 현재 L_Test_Suget 맵에는 기존 미저장 변경이 있어 자동 승인 검토가 저장을 차단했다.
  맵은 저장하지 않았으며, 별도 사용자 응답 또는 직접 저장이 필요하다.

- 별도 UnrealEditor-Cmd 프로세스로 저장된 에셋을 재로드하여 24개 포즈 보존과 231회 평가를 재검증했다. 명령렛 종료 코드 0, 로그: Saved/SugetFace/verify-renamed-assets.log.

## 2026-10-20 얼굴 MID 파라미터 출력 최적화

- 구현 완료: 파라미터 이름 1회 생성, 속성별 최종 출력 비교, MID/라이브러리/모드별 캐시 무효화.
- 구현 완료: 아틀라스 고정 설정 변경 감지, 좌우 프레임 독립 갱신, 미사용 윤곽 경로 제외.
- 구현 완료: TEST.MaterialOutput 회귀 테스트 추가. 기존 표정/애니메이션/시선 테스트와 함께 검증한다.
- 검증 진행 중: 에디터 타깃 빌드 및 Ter.SugetFace 자동화 테스트.
- 미측정: 실제 게임의 동시 봇 수별 CPU/GPU 시간. setter 호출 감소를 프레임 시간 개선으로 단정하지 않는다.
- 검증 완료: TerGameEditor Win64 Development 빌드 성공(80.26초), Saved/Logs/SugetFaceMaterialOutput-build.log.
- 검증 완료: 별도 UnrealEditor-Cmd NullRHI 프로세스에서 Ter.SugetFace 9/9 성공, 종료 코드 0. 신규 TEST.MaterialOutput과 기존 AnimationEvaluation/ExpressionTransition/Gaze/Contour/Sequencer 테스트 포함.
- 출력 검증: 컨투어 최초 43회→동일 출력 0회, 왼쪽 시선/오른쪽 핸들/왼쪽 색상 각각 1회. 아틀라스 최초 18회→동일 출력 0회, 프레임 변경 1회. 설정 변경·프레임 클램프·MID/라이브러리/모드 교체 재초기화 통과.
- 로그: Saved/Logs/SugetFaceMaterialOutput-tests.log. 보고서: Saved/SugetFace/MaterialOutputTestReport.
- 미검증: 실제 PIE 화면 비교 및 패키징. BP/머티리얼 에셋은 수정하지 않았다.
