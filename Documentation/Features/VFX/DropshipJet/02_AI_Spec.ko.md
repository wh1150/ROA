# 드롭십 전방 부스터 분사
기준 develop / 475b47e565ed0395d6f1749ee25e468195723b02 · 2026-11-21 14:33 +09:00 · 미커밋 변경 포함

/Game/Ter/Dropship/SK_Dropship_Skeleton의 Boost_Front_L/R 부모를 root에서 def_booster_L/R로 바꿨다. 스켈레탈 메시 기준 자세에서 소켓의 컴포넌트 공간 Transform을 보존하도록 새 부모 기준으로 변환했다. /Game/Ter/Dropship/FX/BP_DropshipJet의 NinjaLiveComponent는 DirectVelocityInWorldSpace=false, DirectVelocityZ=0을 사용한다. 기존 속도 텍스처가 분사 흐름을 공급한다. BP_Dropship의 Child Actor 설정은 기존 소켓 이름을 그대로 사용한다. C++ 변경과 추가 Tick/로드 없음.


## 이동에 따른 전면 부스터 기울기
기준 develop / 475b47e565ed0395d6f1749ee25e468195723b02 · 2026-11-21 15:18 +09:00 · 미커밋 변경 포함

UTerDropshipBoosterAnimInstance는 SkeletalMesh의 위치 차분을 사용해 Sequencer 이동도 읽는다. 수평 가속 반대 방향이 분사축 목표이므로 감속 시에는 이동 방향으로 기울어진다. 등속은 이동 방향 5도, 정지는 입력 자세로 복귀한다. 수평 가속도 크기로 최대 25도까지 계산하며 두 본에 공통 컴포넌트 공간 추가 회전을 제공한다. 기존 업데이트를 쓰고 별도 Tick/타이머/로딩은 없다. 스켈레톤과 FX의 기존 연결을 사용한다.
