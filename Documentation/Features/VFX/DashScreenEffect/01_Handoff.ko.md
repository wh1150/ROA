# 대쉬 타원 블러·색수차

대쉬 성공 시 플레이어 메시의 화면 렌더 bounds 중심을 기준으로 선명한 타원을 만든다. 타원 내부는 원본 화면을 유지하고 외부는 Feather 범위에 걸쳐 블러·색수차가 증가한다. 카메라 포스트 프로세스이므로 HUD는 포함하지 않는다.

## 연결과 조절

플레이어 BP의 CharacterMovement → Locomotion Data에 지정된 `DA_PlayerMovmentProfile`을 연다. `Dash Screen Effect` 카테고리에서 설정한다.

- Dash Screen Material: `MI_TerDashEllipsePP`.
- Horizontal Dash Ellipse: 좌우 대쉬의 Size, Player Offset, Feather.
- Vertical Dash Ellipse: 전후 대쉬의 Size, Player Offset, Feather.
- Dash Screen Effect: 일반 대쉬의 Blur / Chromatic.
- Perfect Dodge Screen Effect: 저스트 회피 성공 시의 Blur / Chromatic.

Size는 전체 가로·세로 길이이며 뷰포트 높이=1 기준이다. Player Offset도 같은 단위이며 타원 중심에서 플레이어 중심까지의 거리다. 과도한 오프셋은 해당 축 반지름의 95%로 제한한다. 실제 기하학적 초점과 독립적인 위치 조절이라는 사용자 선택을 따른다.

카메라 수평 방향을 기준으로 좌우·전후를 결정한다. 대각선은 더 큰 축을 선택한다. 왼쪽 대쉬는 플레이어가 타원 중심의 왼쪽, 오른쪽은 오른쪽, 전진은 위쪽, 후진은 아래쪽이다. 가로/세로 모양은 각 Size를 직접 편집한다.

각 Blur / Chromatic에는 Duration(월드 초), Strength(렌더 픽셀), Curve가 있다. X=정규화 시간 0~1, Y=강도 0~1 커브로 생성·유지·소멸을 조절한다. 끝점은 0을 권장한다. 커브를 비우면 초반 15%에 부드럽게 생성되고 남은 시간 동안 사라진다. Duration 또는 Strength=0이면 해당 채널을 끈다.

기존 저스트 회피 화면 효과·FOV·슬로모션은 유지하고 함께 재생한다. 새 효과 시간은 월드 정지와 시간 배율을 따른다. 진행 중 저스트 회피가 성립하면 현재 세기에서 강화되고, 강화 연출 중 일반 대쉬는 덮어쓰지 않는다.

## 에셋

`/Game/Ter/VFX/Movement/Dash/Materials/M_TerDashEllipsePP`

`/Game/Ter/VFX/Movement/Dash/Materials/MI_TerDashEllipsePP`

머테리얼 Runtime 매개변수는 C++이 설정하므로 게임플레이 강도·타원 설정은 이동 프로필에서 수정한다. Effect가 재생되지 않을 때 별도 화면 패스는 없다.
