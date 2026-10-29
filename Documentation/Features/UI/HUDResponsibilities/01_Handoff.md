# 락온·플레이어 HUD 구조와 연출 분리

고정 구성은 BP, 시간·상태에 따라 바뀌는 연출 계산은 C++에 둔다. 이번 변경은 플레이어 리소스 HUD 및 타겟/아머 인포 경로를 대상으로 한다.

## BP에서 편집

- 코너스캔 배경: `WBP_TargetCornerScan → MarkerRoot → BackgroundBounds → BackgroundImage`.
- 기존 배경 MI/패딩: `WBP_TargetInfoHUD → Target Info → Appearance → Materials`. 기존 연결을 유지한다.
- 플레이어 Image 배치·머티리얼: 기존 `WBP_PlayerStateWidget`의 Image_shield / Image_dash.
- 재생 쉴드 연출: Class Defaults → Player HUD → Shield의 `Shield Gauge Blend Duration`, `Shield Units Per Segment`.
- 대쉬 연출: Player HUD → Dash의 `Dash Gauge Blend Duration`, `Dash Availability Blend Duration`, `Dash Availability Blend Curve`, `Dash Unavailable Desaturation`, `Dash Unavailable Brightness Scale`.

`Dash Availability Blend Curve`는 채도·밝기 저하와 복원의 속도를 함께 조절한다.
Curve Float의 X는 전체 시간의 0~1, Y는 진행률 0~1이다. None이면 기존 선형 보간이다.
전체 시간은 `Dash Availability Blend Duration`으로 조절하며, 충전/소모 게이지의 시간에는 영향을 주지 않는다.

기존 값(쉴드 .2초, 대쉬 .08초, 색상 .12초, 탈색 .5, 불가 밝기 .7)을 유지했다. 쉴드 칸수는 최대량 / 10을 내림 처리한다. Image 브러시를 런타임 교체하면 `Refresh Gauge Materials`를 호출한다.

## 데이터와 연출

메시지 라우터 → PlayerHealthViewModel → MVVM View Binding 경로는 그대로다. 게이지 바인딩의 목적지만 Native SetShieldGaugePercent/Maximum, SetDashGaugePercent/Maximum, SetDashAvailability로 변경했다. HP 텍스트·ProgressBar 바인딩은 유지한다.

BP의 Tick 보간 함수·중복 상태 변수 16개는 삭제했다. 부모 클래스는 TerPlayerStateWidget이다. C++이 Image를 생성하거나 배치하지 않는다. 월드 정지·시간 배율을 따르고 완료된 보간은 파라미터를 다시 전송하지 않는다.

아머 리드라인·코너선·내부 점·글자별 복호화·동적 정보 테두리는 좌표/연출 계산이 필요해 C++에 유지했다. 스겟 명령 휠·위치/핑 HUD와 일반 월드 스캔 위젯은 이번 이관 대상에 포함하지 않았다.
