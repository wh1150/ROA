# 상세 기획 및 구현

## 하늘 보완 (2026-10-29)

기존 셰이더는 월드 반경/유효 깊이 마스크를 탈색·색상에도 적용하여 하늘을 제외했다.
M_TerDodgeWorldScanPP에 하늘/원거리용 화면 아래→위 마스크를 적용했다.
초기 가장자리→중앙 비네팅은 사용자 수정 요청으로 제거했다.
Viewport UV.y의 위0/아래1을 이용하여 지연을 정하므로 화면 위쪽이 마지막에 덮인다.
진행도는 기존 Progress를 재사용하고 SkyFadeStartProgress(기본0.375) 이후 시작하여 1에서 완료한다.
SkyFadeSoftness(기본0.6)는 MI에서 조절한다. 새 타이머·MID 런타임 전송·C++ 변경은 없다.

월드 표면 처리와 하늘/원거리 색상 처리를 분리한다. 후자는 기존 월드 마스크의 반대 영역에만
Opacity를 곱하여 합성하며 그리드·흰 전선은 추가하지 않는다. 하늘은 큰 월드 좌표의 그리드를 계산하기
전에 반환한다. Custom Depth 제외는 최상단에서 그대로 수행하므로 양 경로에 동일하게 적용된다.
하늘 색은 FrontColor에서 CenterColor로 이동하고 전체 소멸은 기존 Opacity를 따른다.

## 확정 요구
- 새 PP로 이전 바닥 동심원/방향 인디케이터/거리 표기 효과를 대체.
- 인벤토리와 같은 월드 표면 투영 십자 그리드 + 탈색.
- 캐릭터 발동 순간 위치에 고정된 확산 중심. 확산→유지→전체 페이드.
- 전선은 흰색, 안쪽으로 갈수록 진청색. 타이밍/커브/반경/색상은 BP 조절.
- 플레이어/부착 무기/스겟/모든 적은 제외.

## 구조
FTerDodgeWorldScanSettings가 Material, On/Off, 반경, 세 타이밍, 확산/페이드 커브, 두 색상을 소유한다. World 시간 기반 GetProgress/GetOpacity로 평가하며 양끝값과 0초 분모를 보호한다. UTerCharacterMovementProfile.DodgeWorldScan에 배치했다. 이전 DodgeRadar는 UPROPERTY 직렬화만 유지한다.
ATerPlayerCameraManager의 기존 Defense 메시지 핸들러가 로컬 Defender/Dodged 검증 후 새 Modifier를 지연 생성한다. 이벤트 발행부/메시지 스키마 변경 없음. EndPlay/시네마틱 차단에서 Stop. 대쉬/기존 보상 연출은 별도 유지한다.
UTerCameraModifier_DodgeWorldScan은 카메라당 하나이며 Idle Disable. 이벤트 때 Origin/Radius/색상/마스크 번호를 전달하고 Tick에서는 변한 Progress/Opacity만 보낸다. 중심은 재생 중 바꾸지 않는다. 재회피 시 같은 Material/Pawn이면 기존 MID/마스크를 재사용하고 타임라인만 새 위치에서 재시작한다.

## 마스크
최초 진입에 사용 중인 Custom Depth 번호를 조사하여 1..254 중 미사용 번호를 선택한다(255 예약 제외). 플레이어/활성 스겟 및 APawn 순회에서 ITerLockOnTarget 또는 ATerSuget 식별. TryGetLockOnLocation으로 상태 필터를 하지 않는다. 각 Actor와 부착 Actor의 메인 패스 Mesh를 약하게 캐시하고 기존 bRenderCustomDepth/Stencil/WriteMask를 저장한 후 임시 번호를 적용한다.
월드 ActorSpawned delegate는 새 Actor를 약한 pending 큐에 넣고 다음 카메라 갱신에서 소유/부착 관계를 포함해 분류한다. 매 프레임 전체 Pawn/메시 수집 없음. BP가 기존 Actor에 재생 중 직접 Mesh Component만 새로 추가하는 경우 별도의 구성 변경 알림은 현재 제공하지 않는다. 종료 시 delegate 제거 및 아직 소유 번호인 Mesh만 복원한다. 다른 효과와 동시에 같은 실제 Mesh의 Custom Depth를 제어할 때는 마지막 번호 소유권을 존중하며 범용 마스크 소유권 시스템은 새로 만들지 않는다.

## 머테리얼
고유 M_TerDodgeWorldScanPP + MI 하나. 인벤토리 머테리얼은 수정하지 않는다. 동일한 지배 표면 노멀 기반 XY/YZ/XZ 투영, 월드100cm 주기 십자 SDF/fwidth AA 사용. 중심거리/현재반경의 거듭제곱으로 청색→흰색 분포. 외곽 페더의 안쪽에 흰 전선 배치. SceneColor/Depth/CustomDepth/Stencil/WorldNormal/WorldPosition 입력. 현재 보이는 마스크 깊이가 SceneDepth와 일치할 때만 원래 SceneColor를 반환하여 벽 너머 대상이 월드를 가리지 않게 한다. 루프/RT/텍스처 생성은 없다. 비용 및 셰이더 실제 시간은 측정 전 확정하지 않는다.

## 검증
Timing: 확산/유지/전체 페이드/커브/0초 경계. Runtime: 비활성 무자원, 플레이어/부착 무기/스겟/재생 중 생성된 실제 보스 마스크, 중심 고정, 재시작 MID 재사용, 이전 상태 복원, 다른 번호 소유권 보존, delegate/참조 정리.
실제 화면 검수에서는 캐릭터·무기·스겟·여러 적의 원래 색 유지, 벽 뒤 마스크 누수, 흰 경계/진청색 그라데이션, 카메라 이동 시 그리드 고정 여부를 구분해 확인한다.


## 메시 태그 제외 및 미사일 변경
사용자 확정: 데칼 영역 전체 바닥 제외 대신 메시형 인디케이터로 전환하여 아이콘 표시 영역만 제외한다.
Modifier 초기 스텐실 조사 루프에서 태그 메시도 함께 수집한다. 추가 전체 World 순회를 만들지 않는다. MaskMesh가 저장/적용 중복 제거/복원을 공통 처리한다. Actor Tag는 IsMaskActor에 추가하며, 생성된 일반 Actor가 해당하지 않아도 Component Tag 메시를 한 번 검사한다. 기존 형제 메시를 불필요하게 제외하지 않는다. 태그는 native FName 상수, GameplayTag 설정이나 특정 보스 클래스 참조가 필요 없다.
Missile은 CameraModifier/Subsystem을 직접 호출하지 않는다. BP가 authored한 Missile.ImpactIndicator 태그 Static Mesh를 Launch에서 찾고 배치/반경만 계산한다. ImpactIndicator(UStaticMeshComponent)는 transient 참조이며 구성은 BP 책임. Native에서 새 시각 컴포넌트를 생성하지 않는다. Clear는 숨김/참조 해제이며 Actor 파괴가 BP 컴포넌트 수명을 정리한다.
투명 Surface는 Custom Depth를 쓰지만 SceneDepth는 바닥을 유지할 수 있다. PP 제외 판정은 CustomDepth <= SceneDepth + tolerance로 보정하여 바닥 위의 투명 표시도 제외하고, 벽 뒤(CustomDepth > SceneDepth)는 제외하지 않는다. 투명 재질의 알파 절단0.001로 사각 메시 바깥은 스텐실을 기록하지 않는다. 원래 데칼 master는 변경하지 않는다.
Runtime 테스트에 일반 Actor Tag, 특정 Component Tag와 비태그 형제의 독립성, 효과 중 생성된 태그 메시, 실제 미사일 BP의 크기/노멀/위치 고정/스캔 제외를 추가했다.

## 다층 미사일 경고 후속 변경 (2026-10-28)
새 BP_MissileImpactIndicator가 메시/문구를 소유하며 Actor Tag로 제외한다.
최초 stencil 조사와 태그 후보 수집을 UPrimitiveComponent 기준으로 공유하고,
MaskPrimitive에서 UMeshComponent 또는 UTextRenderComponent만 허용한다.
기존 소유권/약한 참조/복원 정책과 이벤트 기반 추가 대상 수집을 유지한다.
현재 미사일 BP는 별도 Indicator Class를 사용하며 이전 단일 메시 경로는 fallback으로만 남는다.
