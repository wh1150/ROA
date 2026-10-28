# 설계·역할

사용자 요구: 플레이어 렌더박스 중심에서 방향별 타원 선명 영역을 만들고 바깥을 점진적 블러/색수차로 처리한다. 일반 대쉬와 저스트 회피는 별도 강도/속도/커브. 확인된 선택은 실제 초점의 제약 없이 가로·세로 크기/플레이어 오프셋 독립 조절, 기존 저스트 회피 효과와 병행이다.

## 이벤트 경로

`GA_Dash::BroadcastDashState(true)`는 StartDash 성공 후 기존 `Ter.Player.Message.ActionStateChanged` 메시지를 발행한다. CameraManager는 소유 Pawn의 Dash 상태 진입만 받는다. 실패한 입력·종료 메시지로는 재생하지 않는다.

저스트 회피는 기존 CombatComponent의 실제 Dodged 성공 처리에서 발행하는 `Ter.Camera.Message.Effect.Play`의 `Effect_FOV_Player_Slow`를 사용한다. 자신의 Instigator인지 확인한 뒤 강화 효과를 재생하고 기존 FOV/PP 처리도 계속한다. 새 입력 바인딩이나 메시지 종류를 만들지 않는다.

## 책임

MovementProfile에는 새 MI와 방향별 타원/일반·강화 프로필을 노출한다. Channel마다 시간·픽셀 강도·UCurveFloat가 있다. 기존 필드와 효과는 변경하지 않는다. MovementComponent는 확정된 마지막 월드 대쉬 방향의 읽기 전용 getter만 제공한다.

CameraManager는 로컬 카메라당 Modifier 하나를 지연 생성하고 메시지/시네마틱 차단/종료 수명을 소유한다. Modifier는 미재생 시 Disable 상태로 카메라 업데이트를 받지 않으며 종료 시 MID/프로필 커브/Pawn 참조를 해제한다. UI 위젯 생성·계층·레이아웃 코드는 없다.

## 화면 투영과 합성

활성 구간에서 현재 Modifier의 POV로 투영 행렬을 만들고, 플레이어 CharacterMesh의 Bounds 8개 꼭짓점을 투영한 화면 bounds 중심을 사용한다. 메시 수집/정렬/소켓 검색을 반복하지 않는다. 프레임마다 움직이는 bounds를 갱신하며 화면 뒤/유효하지 않은 투영은 그 프레임 합성을 생략한다. 레터박스/로컬 뷰포트 영역과 종횡비를 고려한다. 스테레오 VR 전용 투영은 범위 밖이다.

타원 좌표는 뷰포트 높이 단위로 계산한다. centerUV=playerUV-axis*(offset/aspect, offset). 마스크는 length((UV-center)*aspect/radii), 반경 1 내부는 선명, 외부는 smoothstep으로 증가한다.

머테리얼은 SceneTexture PostProcessInput0를 사용한다. 5탭 블러에 RGB 분리를 결합하며 색수차 활성 시 최대 15회 샘플링한다. 내부 선명 영역/두 강도 0은 원본을 반환한다. SceneTexture 버퍼 UV와 Viewport UV를 구분하고 각 샘플을 ClampSceneTextureUV로 제한한다. 실제 GPU 시간은 미측정이다.

강도는 현재 월드 시간으로 채널별 Curve를 평가한다. 현재 세기에서 강화 전환을 시작하고 남은 초기 세기는 정규화 시간에 따라 소멸시켜 종료 시 잔여가 남지 않는다. 강한 연출 중 일반 대쉬는 무시하며 재시작으로 MID/타이머를 누적하지 않는다. 파라미터는 최종 값이 달라질 때만 전송하고 FName을 재사용한다. 0강도 구간은 bounds 투영/PP 합성을 생략한다.
