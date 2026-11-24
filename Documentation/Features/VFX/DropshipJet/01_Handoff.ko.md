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

## 카고 램프 보행과 낙하
기준 develop / 2a2388f4d99b9ec0785fd14d06c8b591f2b21c17 · 2026-11-24 09:38 +09:00 · 미커밋 변경 포함

BP_Dropship → Dropship → Cargo에서 Drop Offset(s)을 1번 스폰점으로, Cargo Walk Distance를 2번 램프 끝까지의 Mesh 로컬 +Y 거리로 맞춘다(기본 350cm). 램프에 Pawn을 막는 걸을 수 있는 바닥 충돌이 필요하다. PIE에서 적이 1번부터 2번까지 보행한 뒤 기존 낙하로 전환하고, 마지막 적이 나간 뒤 출발하는지 확인한다.

## 충돌 없는 드롭십의 카고 보행
기준 develop / 2a2388f4d99b9ec0785fd14d06c8b591f2b21c17 · 2026-11-24 10:16 +09:00 · 미커밋 변경 포함

카고 보행 중에만 드롭십에 붙은 임시 바닥이 생성된다. BP에서 기존 Drop Offset(s)과 Cargo Walk Distance를 조절한다. 빌드 후 테스트 레벨에서 1번 스폰, 램프 보행, 끝 낙하를 확인한다.

## 카고 보행 초기화 보정
기준 develop / 2a2388f4d99b9ec0785fd14d06c8b591f2b21c17 · 2026-11-24 10:24 +09:00 · 미커밋 변경 포함

빌드 후 테스트 레벨에서 카고가 임시 바닥에서 걷기 상태로 출발하는지 확인한다. 멈추면 LogTer의 카고 바닥·시간 초과 진단을 확인한다.

## 공용 카고 램프 충돌
기준 develop / 2a2388f4d99b9ec0785fd14d06c8b591f2b21c17 · 2026-11-24 10:31 +09:00 · 미커밋 변경 포함

BP_Dropship → SkeletalMesh → CargoRampFloor의 위치, 회전과 Box Extent를 입구에 맞춰 편집한다. 초기 위치와 반크기는 (0,1935,548), (260,215,10) cm이며 HUDTest 스폰과 램프 경로에 맞춘 값이다. 다른 배치에서 Drop Offset이 다르면 스폰점이 박스 위에 있는지 확인한다.

## 카고 실내 바닥 충돌
기준 develop / 2a2388f4d99b9ec0785fd14d06c8b591f2b21c17 · 2026-11-24 10:49 +09:00 · 미커밋 변경 포함

BP_Dropship에 사용자가 추가한 CargoBaseFloor도 CargoRampFloor와 함께 투하 중에 활성화된다. 빌드 후 실내 바닥에서 램프로 넘어가고 끝에서 낙하하는지 확인한다.

## 카고 보행 대기 시간
기준 develop / 2a2388f4d99b9ec0785fd14d06c8b591f2b21c17 · 2026-11-24 10:57 +09:00 · 미커밋 변경 포함

Cargo Launch 속성은 제거했다. Cargo Walk Timeout은 마지막 스폰 시도가 끝난 뒤 아직 보행 중인 적에게 적용된다. Drop Interval을 긴 값으로 설정해도 먼저 나온 적이 스폰 진행 중 시간 초과되지 않는지 확인한다.

## 카고 일괄 배치와 출구 소켓
기준 develop / 2a2388f4d99b9ec0785fd14d06c8b591f2b21c17 · 2026-11-24 11:15 +09:00 · 미커밋 변경 포함

BP_Dropship → Dropship → Cargo에서 Cargo Base Floor Name, Cargo Exit Sockets, Cargo Walk Timeout을 확인한다. 투하 마커에서 Cargo 클래스 프리로드가 끝나면 보행 전에 한 번에 스폰한다. CargoBaseFloor 위 캡슐 자리를 입구부터 채우고, 스폰과 이동 경로가 겹치지 않는지 확인한다. 마지막 낙하 후 Depart로 이어지며 시간 초과는 Depart 마커로 즉시 이동한다.

## Flight 및 카고 스폰 마커
기준 develop / 2a2388f4d99b9ec0785fd14d06c8b591f2b21c17 · 2026-11-24 11:17 +09:00 · 미커밋 변경 포함

LS_Ch0_Dropship_Delivery의 마커를 Flight → Arrival → Drop → Depart 순서로 둔다. Flight는 재생 시작이고 Arrival은 카고 일괄 스폰, Drop은 출구 보행 및 낙하 시작, Depart는 출발 시작이다. 기존 첫 Arrival 마커를 Flight로 바꾸고 원하는 스폰 프레임에 새 Arrival을 추가한다. 에셋 타이밍은 사용자가 지정한다.

## 카고 바닥 트레이스 빌드 수정
기준 develop / 2a2388f4d99b9ec0785fd14d06c8b591f2b21c17 · 2026-11-24 11:19 +09:00 · 미커밋 변경 포함

카고 바닥 트레이스의 C2663 빌드 오류를 수정했다. 에디터 빌드 후 기존 투하 검증 절차를 진행한다.

## 카고 스폰 재시도와 램프 경유
기준 develop / 2a2388f4d99b9ec0785fd14d06c8b591f2b21c17 · 2026-11-24 11:28 +09:00 · 미커밋 변경 포함

HUDTest에서 Cargo에 등록된 14마리의 스폰과 램프 경유 여부를 확인한다. 실내 바닥과 램프 이음새의 높이 및 소켓 위치가 재생 중 보행 가능 범위에 있는지도 확인한다.

## 카고 SpawnCollisionBox 배치
기준 develop / 2a2388f4d99b9ec0785fd14d06c8b591f2b21c17 · 2026-11-24 11:33 +09:00 · 미커밋 변경 포함

BP_Dropship에 배치한 SpawnCollisionBox를 카고 배치 영역으로 사용한다. Cargo의 Spawn Collision Box Name 기본값은 SpawnCollisionBox다. 캡슐 전체가 들어가는 위치가 있어야 하고, 박스는 보행 바닥과 겹치는 높이에 맞춘다. Arrival에서 적끼리 겹침 없이 배치되고 Drop에서 램프를 거쳐 소켓으로 이동하는지 확인한다.

## HUDTest 카고 박스 검증
기준 develop / 2a2388f4d99b9ec0785fd14d06c8b591f2b21c17 · 2026-11-24 11:42 +09:00 · 미커밋 변경 포함

SpawnCollisionBox는 수평 캡슐 범위와 중심 높이 배치에 사용하고 발은 실제 바닥에 맞춘다. 기존 Drop Offset/Offsets, Spacing, Spread는 제거했다. HUDTest에서 14마리 스폰은 검증했으며 일부 램프 보행의 시간 초과가 남아 있다.

## 카고 소켓 출발 간격과 이동 제한
기준 develop / 2a2388f4d99b9ec0785fd14d06c8b591f2b21c17 · 2026-11-24 11:49 +09:00 · 미커밋 변경 포함

BP_Dropship → Dropship → Cargo에서 Cargo Socket Start Interval(기본 0.35초)과 Cargo Socket Walk Timeout(기본 2초)을 설정한다. 소켓별 값은 Cargo Socket Walk Timeout Overrides에 지정한다. 앞 적이 막혀도 간격 뒤 같은 출구의 다음 적이 출발하는지 확인한다.

## 카고 재충전 투하
기준 develop / 2a2388f4d99b9ec0785fd14d06c8b591f2b21c17 · 2026-11-24 12:22 +09:00 · 미커밋 변경 포함

좁은 SpawnCollisionBox로 카고를 배치하면 현재 배치가 투하된 뒤 대기 중인 적을 박스 뒤쪽부터 다시 배치한다. Cargo Walk Timeout은 여러 배치가 완료될 만큼 설정한다. PIE에서 빈자리 부족 시 재배치 및 전체 타임아웃 동작을 확인한다.

## 카고 스폰 간격 강화
기준 develop / 2a2388f4d99b9ec0785fd14d06c8b591f2b21c17 · 2026-11-24 12:34 +09:00 · 미커밋 변경 포함

BP_Dropship → Dropship → Cargo의 Cargo Spawn Clearance 기본값은 40cm다. HUDTest에서 스폰된 적 사이 여유와, 자리 부족 시 다음 차수로 넘어가는지 확인한다.

## ActivateZone 착지 판정과 정렬
기준 develop / 2a2388f4d99b9ec0785fd14d06c8b591f2b21c17 · 2026-11-24 12:49 +09:00 · 미커밋 변경 포함

BP_Dropship에서 ActivateZone 박스를 카고가 내릴 지점과 정렬 바닥에 맞춘다. Cargo Activate Zone Name 기본값은 ActivateZone이다. Drop 시작 시점 기준으로 박스 위치가 고정된다. PIE에서 구역 접촉 시 투하로 집계되고 소켓 이동에서 정렬 이동으로 바뀌며, 목적지 도착 후 AI가 재개되는지 확인한다.

## 카고 정렬 지면 높이
기준 develop / 2a2388f4d99b9ec0785fd14d06c8b591f2b21c17 · 2026-11-24 12:57 +09:00 · 미커밋 변경 포함

ActivateZone은 정렬 가로 범위와 투하 접촉에 사용하고, 정렬 높이는 캐릭터가 착지한 뒤 지면으로 확인한다. PIE에서 램프와 구역이 겹쳐도 기존 낙하로 지면까지 내려온 뒤 걷기 및 AI 복귀가 일어나는지 확인한다.

## 출발 종료 위치 보존
기준 develop / 2a2388f4d99b9ec0785fd14d06c8b591f2b21c17 · 2026-11-24 13:01 +09:00 · 미커밋 변경 포함

정상 투하와 전체 시간 초과를 각각 재현해 Depart 마지막과 정리 후 드롭십 좌표가 유지되는지 확인한다. 숨김 옵션을 끈 경우도 같은 위치에 있어야 한다.

## 드롭십 코드 정리
기준 develop / 2a2388f4d99b9ec0785fd14d06c8b591f2b21c17 · 2026-11-24 13:07 +09:00 · 미커밋 변경 포함

드롭십 C++ 구현을 실행 상태, 시퀀서, 카고, 다이얼로그 소스로 나눴다. 기존 BP 노드와 에셋 연결을 그대로 사용한다. 이후 HUDTest에서 자동·수동 진입, 카고 보충과 ActivateZone 정렬, 정상 출발·강제 출발·취소를 확인한다.

## 드롭십 Pawn 부모 대응
기준 develop / 2a2388f4d99b9ec0785fd14d06c8b591f2b21c17 · 2026-11-24 14:15 +09:00 · 미커밋 변경 포함

BP_Dropship Pawn에서도 CargoBaseFloor와 CargoRampFloor Box의 기존 배치를 편집한다. 런타임에 이 Box를 따라가는 충돌이 생성된다. HUDTest에서 카고의 스폰·램프 보행·지면 정렬과 출발 종료 후 숨김을 확인한다.

## ActivateZone 정렬 간격 설정
기준 develop / 2a2388f4d99b9ec0785fd14d06c8b591f2b21c17 · 2026-11-24 14:19 +09:00 · 미커밋 변경 포함

BP_Dropship → Dropship → Cargo에서 Cargo Alignment Clearance를 조절한다. 캡슐 표면 사이 수평 간격이며 기본값은 40cm다. 스폰 간격은 Cargo Spawn Clearance에서 따로 설정한다.

## 드롭십 BP 클래스 회전 오프셋
기준 develop / 2a2388f4d99b9ec0785fd14d06c8b591f2b21c17 · 2026-11-24 14:37 +09:00 · 미커밋 변경 포함

BP_Dropship을 열어 Dropship 컴포넌트 → Flight → Sequence Rotation Offset을 수정한다. Offset Sequence From Placement가 켜져 있으면 동일 BP의 모든 인스턴스에 적용된다. Yaw 90도를 설정하고 진입·출발 경로와 기체 방향이 투하점을 기준으로 돌며 투하 좌표가 유지되는지 확인한다.
