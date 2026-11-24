# 드롭십 시퀀스 전용 제어
기준 develop / e18e56be271277646f297e48082b3d2a679231a4 · 2026-11-23 17:00 +09:00 · 미커밋 변경 포함

TerDropshipComponent는 Arrive/Depart만 사용하고 기존 BeginPlay 비동기 프리로드를 재사용한다. 둘이 준비되지 않았으면 명확한 경고와 함께 요청을 거부한다. Arrive는 Pause At End로 포즈를 유지하고 Depart 진입에서 폐기한다. Depart 정상 완료 후 시퀀스와 Tick을 정리한다. Cargo와 이벤트 ACK 정책은 기존을 유지한다. 예전 Hovering/DoorOpening/DoorClosing 열거 값은 저장된 Blueprint의 값 호환을 위해 숨김 처리했다. BP_Dropship 패키지에서 TerDropshipAnimInstance 참조가 확인돼 클래스와 팬 스핀은 유지하고 문·부스터 평가만 제거했다. 에셋은 편집하지 않았다.


## 카고 투하 시퀀스
기준 develop / e18e56be271277646f297e48082b3d2a679231a4 · 2026-11-23 17:41 +09:00 · 미커밋 변경 포함

CargoDropSequence는 선택적 soft reference다. BeginPlay의 비동기 프리로드/EndPlay 취소를 재사용한다. Arrive 완료 시 Dropping으로 진입하며 지정된 경우 CargoDrop을 같은 플레이어 경로로 재생한다. PauseAtEnd로 마지막 포즈를 유지한다. AfterDrop은 기존 지연과 시퀀스 종료가 모두 충족될 때 BeginDepart를 실행한다. Cargo ACK는 기존 투하 완료 시점이며 시퀀스만 기다리는 경우에도 바뀌지 않는다. 별도 Tick이나 로딩 핸들은 없다.


## 시퀀스 전환 상태 유지
기준 develop / e18e56be271277646f297e48082b3d2a679231a4 · 2026-11-23 17:54 +09:00 · 미커밋 변경 포함

다음 플레이어 생성 및 바인딩 준비가 끝난 뒤 이전 플레이어를 정리한다. 정상 인계에서 이전 플레이어에 ForceKeepState를 지정하고, 같은 호출 안에서 신규 시작 프레임을 Jump로 평가한다. 취소 경로의 완료 정책은 기존과 같다. 태그 바인딩은 동일 기체로 대체한다. 자동 Transform 보정 또는 본 블렌딩은 추가하지 않았다.


## 시퀀스 포즈 인계 수정
기준 develop / e18e56be271277646f297e48082b3d2a679231a4 · 2026-11-23 18:01 +09:00 · 미커밋 변경 포함

모든 시퀀스는 ForceRestoreState를 시작 전에 지정한다. 직전 플레이어를 Stop하여 애니메이션·Control Rig 상태를 복원하고 액터 Transform과 표시만 유지한다. 새 플레이어 Play 후 같은 호출에서 시작 프레임을 평가한다. Depart도 마지막 프레임에서 일시 정지하고 컴포넌트가 정리한 뒤 표시 정책을 적용한다. 이전 진단의 ForceKeepState는 이 구현으로 대체했다. 추가 Tick이나 로딩은 없다.


## 통합 타임라인과 마커
기준 develop / e18e56be271277646f297e48082b3d2a679231a4 · 2026-11-23 18:25 +09:00 · 미커밋 변경 포함

사용자 승인 범위는 방금 제작한 드롭십 시퀀스의 재사용, TerDropshipComponent 변경, BP_Dropship 연결과 PIE 검증이다. 루트 에셋은 30 fps이며 마커는 0, 362, 720이고 끝은 1083이다. 컴포넌트는 ULevelSequencePlayer 하나를 생성하고 서브시퀀스 바인딩 태그를 해당 시퀀스 ID와 함께 현재 기체에 연결한다. PlayTo로 경계에 정지한 다음 투하 완료 상태에 따라 Drop으로 점프하거나 Depart부터 재생한다. Cargo 및 다이얼로그 완료 신호는 기존 투하 흐름을 사용한다. 투하 루프의 첫·끝 키가 다른 경우 재생 헤드 점프에서 원본 포즈 차이가 보일 수 있다.

## 마커 범위 오류
기준 develop / e18e56be271277646f297e48082b3d2a679231a4 · 2026-11-23 19:45 +09:00 · 미커밋 변경 포함

이벤트 호출 로그에서 유효성 검사 실패를 확인했다. Arrival 마커는 -1 표시 프레임(-800 틱)이었고 재생 시작은 0이었다. 통합 에셋의 Arrival 마커만 0으로 옮기고 연장된 재생 구간 및 나머지 마커를 보존했다. 컴포넌트는 시작 조건, 플레이어 생성 및 재생 초기화에서 별도 진단을 남긴다.

## 배치 위치 오프셋
기준 develop / e18e56be271277646f297e48082b3d2a679231a4 · 2026-11-23 · 미커밋 변경 포함

사용자가 저작한 투하 기준의 위치와 회전은 모두 원점이다. BeginPlay에서 배치 위치와 회전을 스케일 없이 보관하고 첫 시퀀스 평가 전에 Transform Origin으로 적용한다. Sequence Authored Location의 기존 BP 속성 이름과 타입을 유지하며, 기준 위치가 0이 아니면 배치 회전으로 변환한 기준 위치를 보정한다. 첫 진입 프레임과 마커는 보존한다.

## 거리 감쇠 카메라 셰이크
기준 develop / e18e56be271277646f297e48082b3d2a679231a4 · 2026-11-23 · 미커밋 변경 포함

승인 범위는 BP_Dropship, TerDropshipComponent, 전용 BP_CameraShake_Dropship이다. BP의 SkeletalMesh 아래 엔진 CameraShakeSourceComponent를 배치했다. 소스가 지속형 Perlin 패턴 Blueprint를 참조하며 자동 시작은 끈다. 기존 소스의 Camera Shake 클래스 속성을 통해 에디터 미리보기와 엔진 감쇠를 사용한다. 컴포넌트가 시작 시 소스를 캐시하고 시퀀스 시작 성공 후 재생하며 ClearSequence에서 정리한다. 별도 거리 Tick은 없다.

## 카고 투하 점프
기준 develop / e18e56be271277646f297e48082b3d2a679231a4 · 2026-11-23 · 미커밋 변경 포함

승인 범위는 드롭십 카고 스폰이다. SpawnNextCargo에서 컨트롤러 할당 뒤 ACharacter에 LaunchCharacter를 한 번 호출한다. 수평 방향은 기존 스폰 Yaw(+Y 기수 방향)를 재사용하고 수직은 월드 +Z다. 두 속도가 0이면 호출을 생략한다. 캐릭터가 아닌 APawn은 기존 투하를 유지한다.

## 드롭십 자동 시작
기준 develop / b7159152eee8a184a9e03af960aa0c25ce3cc628 · 2026-11-24 · 미커밋 변경 포함

승인 범위는 드롭십 컴포넌트의 자동 시작이다. BeginPlay의 기존 비동기 프리로드에 UObject 완료 콜백을 붙이고 권한 있는 인스턴스만 기존 StartDelivery를 한 번 호출한다. 카고 로드 실패는 경고를 남기고 자동 시작을 중단한다. 수동 시작, 취소, EndPlay는 대기 중인 자동 시작을 무효화한다.
