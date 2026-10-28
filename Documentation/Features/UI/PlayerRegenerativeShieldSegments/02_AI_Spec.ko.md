# 설계

요청: 플레이어 재생 쉴드 10마다 HUD SegmentCount 1, 소수 부분은 내림.
기존 GAS -> 소유 PlayerState의 UI health 메시지 -> TerPlayerHealthViewModel 구조를 유지한다.
기존 MaxRegenerativeArmor FieldNotify를 BP ApplyShieldMaximum에 추가 바인딩한다.
함수는 최대값 / 10 -> Floor(int) -> float 변환 -> Image_76 MID SegmentCount 설정만 수행한다.
새 C++ 변수/메시지/라우터/위젯 계층/매프레임 계산은 추가하지 않는다.
기존 Percent 바인딩과 0.2초 보간 경로는 유지한다.
원본 MI의 디자이너 설정은 수정하지 않는다. MID 수명은 기존 Image가 소유한다.
BP 백업은 Saved/PlayerShieldSegments_Backup에 보관한다.
