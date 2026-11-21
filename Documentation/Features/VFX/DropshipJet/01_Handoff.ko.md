# 드롭십 전방 부스터 분사
기준 develop / 475b47e565ed0395d6f1749ee25e468195723b02 · 2026-11-21 14:33 +09:00 · 미커밋 변경 포함

앞쪽 좌우 분사가 부스터 회전을 따라가도록 SK_Dropship_Skeleton과 BP_DropshipJet을 저장했다. 사용자가 공유 스켈레톤과 Jet의 미저장 변경 동시 저장을 승인했다. BP_Dropship에 이미 연결된 Boost_Front_L/R 소켓을 사용한다. 추가 연결은 없다. 시퀀서에서 드롭십 본체를 고정하고 def_booster_L/R을 움직여 노즐과 분사 시작점 및 방향이 함께 회전하는지 확인한다.


## 이동에 따른 전면 부스터 기울기
기준 develop / 475b47e565ed0395d6f1749ee25e468195723b02 · 2026-11-21 15:18 +09:00 · 미커밋 변경 포함

빌드 후 /Game/Ter/Dropship에 ABP_DropshipBooster를 추가한다. 대상 Skeleton은 SK_Dropship_Skeleton, 부모 클래스는 TerDropshipBoosterAnimInstance다. AnimGraph에서 Input Pose → Local To Component → Transform (Modify) Bone(def_booster_L) → Transform (Modify) Bone(def_booster_R) → Component To Local → Output Pose로 연결한다. 두 노드의 Rotation Mode는 Add to Existing, Rotation Space는 Component Space, Translation/Scale은 Ignore로 두고 BoosterTilt를 Rotation 핀에 연결한다. BP_Dropship의 SkeletalMesh 컴포넌트 Post Process Anim BP Override에 지정한다. 입력 포즈의 양쪽 노즐은 부유 중 수직이 되도록 저작한다. 기존 소켓은 각 본을 따라간다. 같은 Sequencer 샷에서 가속, 등속, 감속, 정지 순서로 확인한다.
