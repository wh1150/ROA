# 드롭십 시퀀스 전용 제어
기준 develop / e18e56be271277646f297e48082b3d2a679231a4 · 2026-11-23 17:00 +09:00 · 미커밋 변경 포함

공유 스켈레톤의 전면 소켓 연결은 이전 승인 범위다. 이번에는 드롭십 컴포넌트의 포인트 이동, 부유, 문/부스터 자동 제어와 화염 생성/크기 조정을 제거했다. /Game/Ter/Dropship/BP_Dropship (Actor)의 TerDropshipComponent에 Arrive Sequence와 Depart Sequence를 반드시 지정한다. 기존 후보는 /Game/Ter/Cinematic/Sequence/Ch0/LS_Ch0_Dropship_Arrive 및 LS_Ch0_Dropship_Departure다. 동일 드롭십 바인딩을 사용하고 Binding Tag가 설정돼 있으면 시퀀스의 바인딩 태그와 일치시킨다. 시퀀서에서 def_porte 및 def_booster_L/R을 저작하고 Entry 끝과 Departure 시작 포즈를 맞춘다. 기존 화염 에셋을 사용하려면 BP 컴포넌트 또는 시퀀서에서 배치한다. 빌드 후 진입, 투하 중 포즈 유지, 출발, 숨김, 취소·재시작을 확인한다.


## 카고 투하 시퀀스
기준 develop / e18e56be271277646f297e48082b3d2a679231a4 · 2026-11-23 17:41 +09:00 · 미커밋 변경 포함

BP_Dropship(Actor)의 TerDropshipComponent → Dropship → Flight → Cargo Drop Sequence에 투하용 Level Sequence를 지정한다. 예시 이름은 /Game/Ter/Cinematic/Sequence/Ch0/LS_Ch0_Dropship_CargoDrop이다. 새 에셋은 생성하지 않았다. 두 기존 시퀀스와 같은 기체 바인딩/태그를 설정하고 Arrive 마지막 → Cargo Drop 처음, Cargo Drop 마지막 → Depart 처음의 자세를 맞춘다. 투하 시퀀스 미지정 시 Arrive 포즈가 유지된다. 빌드 후 짧고 긴 투하 시퀀스로 적 투하와 출발을 확인한다.


## 시퀀스 전환 상태 유지
기준 develop / e18e56be271277646f297e48082b3d2a679231a4 · 2026-11-23 17:54 +09:00 · 미커밋 변경 포함

Arrive, Drop, Depart가 같은 레벨 BP_Dropship을 바인딩하는지 확인한다. Sequence Binding Tag를 쓴다면 세 시퀀스에 같은 태그를 설정한다. 이어지는 구간에서 Hidden/Visibility 키 또는 각 시퀀스의 별도 Spawnable을 사용하지 않는다. 기체와 본의 끝·첫 포즈는 저작 시 맞춘다. 빌드 후 두 전환 프레임에서 기체가 사라지지 않는지, 출발이 끝나면 기존 설정대로 숨는지 확인한다.


## 시퀀스 포즈 인계 수정
기준 develop / e18e56be271277646f297e48082b3d2a679231a4 · 2026-11-23 18:01 +09:00 · 미커밋 변경 포함

빌드 후 Entry → Drop → Depart를 연속 재생하고, 출발 후 다시 시작해 전 회차 Drop 포즈가 남는지 확인한다. 두 전환에서 본이 떨리지 않는지, 종료 시 기존 설정대로 숨는지 확인한다. WBP/BP 추가 설정은 없다. 각 시퀀스의 동일 기체 바인딩과 첫·끝 포즈는 기존 저작 기준을 따른다.


## 통합 투하 시퀀스
기준 develop / e18e56be271277646f297e48082b3d2a679231a4 · 2026-11-23 18:25 +09:00 · 미커밋 변경 포함

/Game/Ter/Dropship/BP_Dropship의 Dropship 컴포넌트에 Delivery Sequence로 /Game/Ter/Cinematic/Sequence/Ch0/LS_Ch0_Dropship_Delivery를 지정한다. Sequence Binding Tag는 Dropship이며 마커 이름은 Arrival, Drop, Depart를 사용한다. 원본 Arrive, Drop, Departure의 문과 부스터 트랙을 서브시퀀스로 재사용한다. 투하가 한 구간보다 긴 경우 Drop부터 반복되는지, 마지막 적 투하 후 현재 구간을 끝까지 재생하고 Depart부터 이어지는지, 취소와 재호출 시 기체와 재생 상태가 복구되는지 확인한다.

## 통합 시퀀스 시작 수정
기준 develop / e18e56be271277646f297e48082b3d2a679231a4 · 2026-11-23 19:45 +09:00 · 미커밋 변경 포함

BP_Dropship 연결은 저장했다. 통합 시퀀스의 재생 범위가 0부터 시작하도록 유지하고 Arrival 마커를 0에 둔다. Drop 362, Depart 720, 재생 종료 1261은 현재 에셋의 값이다.

## 배치 위치 오프셋
기준 develop / e18e56be271277646f297e48082b3d2a679231a4 · 2026-11-23 · 미커밋 변경 포함

BP_Dropship의 Dropship → Flight에서 Offset Sequence From Placement를 켜고(기본값 켬), Sequence Authored Location은 (0, 0, 0)으로 둔다. 이전 Old City 기준값을 수동으로 입력했다면 0으로 되돌린다. 레벨에서 BP_Dropship의 위치와 회전을 투하 기준으로 설정한다. PIE에서는 배치 위치와 투하 위치가 일치하고, Yaw를 90도 변경했을 때 진입과 출발 경로도 같은 기준으로 돌아가는지 확인한다.

## 거리 감쇠 카메라 셰이크
기준 develop / e18e56be271277646f297e48082b3d2a679231a4 · 2026-11-23 · 미커밋 변경 포함

BP_Dropship의 DeliveryCameraShakeSource에서 Inner/Outer Attenuation Radius, Attenuation, Camera Shake를 조정한다. 기본값은 20 m 이내 최대, 100 m 밖 0, Quadratic이다. 빌드 후 Old City PIE에서 카메라를 20 m, 60 m, 100 m 이상 떨어뜨려 비교하고 출발 종료와 취소 직후 잔류 셰이크가 없는지 확인한다.

## 카고 투하 점프
기준 develop / e18e56be271277646f297e48082b3d2a679231a4 · 2026-11-23 · 미커밋 변경 포함

BP_Dropship → Dropship → Cargo에서 Cargo Launch Forward Speed와 Cargo Launch Up Speed를 조정한다. 기본값은 250/120 cm/s다. Old City PIE에서 적이 문 바깥쪽으로 짧게 뛰어 나온 뒤 낙하하는지 확인하고, 드롭십 Yaw를 바꿔도 방향이 함께 돌아가는지 확인한다.

## 드롭십 자동 시작
기준 develop / b7159152eee8a184a9e03af960aa0c25ce3cc628 · 2026-11-24 · 미커밋 변경 포함

레벨에 배치된 BP_Dropship에서 Dropship → Flight → Auto Start를 켠다. Delivery Sequence와 Cargo를 지정하고 PIE를 시작해 진입, 적 투하, 출발 순서를 확인한다. 체크를 끈 배치 인스턴스는 기존 이벤트 호출을 기다린다.
