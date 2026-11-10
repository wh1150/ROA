# 설계

## 공통 노이즈 프로필 — 현재 구현

모든 FTerHUDNoiseProfile에 Strength(BP 표시명 Start Strength), EndStrength, Duration, Curve를 둔다. 사망 전용 EndStrength/GrowthDuration/GrowthCurve는 제거했다. Strength의 기존 직렬화 이름은 유지해 사용자 시작값을 보존한다. 일반 피격·파괴는 EndStrength=0, 사망은 EndStrength=2를 기본값으로 한다. 기존 사용자 Duration은 보존하며 하나의 Duration이 전체 보간 시간을 제어한다.

StartNoise가 활성 프로필을 복사해 Curve의 수명을 유지한다. GetNoiseStrength는 Elapsed/Duration → 공통 UIEffectLibrary.EvaluateProgress → 시작/종료 Lerp 한 경로만 사용한다. UpdateNoise는 패턴용 NoiseAge 및 변경된 NoiseStrength만 전송한다. 셰이더는 전달된 현재 강도를 사용하며 숨겨진 감쇠 envelope·사망 분기·중복 진행률 입력은 없다. Dropout의 최종 0~1 제한은 유지한다.

시작0→종료양수도 지원하도록 활성 판단은 ActiveDuration을 사용한다. 일반 이벤트의 겹침 우선순위는 프로필 시작/종료 중 큰 값으로 비교한다. 사망 이벤트 수신은 기존 노이즈를 정리한 후 동일 StartNoise를 호출한다. 이 이벤트 우선권과 HUD 숨김 처리는 강도 보간 알고리즘과 별개다. StopNoise에서 활성 프로필/Curve 참조를 해제한다. 새 Tick·타이머·레이아웃 변경은 없다.

2026-10-29 요구 정정: 사망 소멸 속도 조정 대신 별도 DeathBlinkDelay=0.5초를 추가했다. DeathElapsed에서 대기 시간을 뺀 BlinkElapsed로 기존 공통 블링크를 평가한다. 지연 중 HUD 불투명도는 유지하며, 블링크 시간이 0이어도 지연 뒤에 숨긴다. DeathBlinkDuration은 원래 0.45초로 복원한다. 메시지 경로·노이즈 프로필·점멸 횟수는 유지하고 타이머는 추가하지 않는다. 기존 월드 델타 및 리셋 경로를 재사용한다.

요구: Wind처럼 얇은 가로 조각이 찢기고, 주변 HUD는 강하게 왜곡되며 중앙은 3~5개 얇은 줄을 제외하면 선명하다. 공격 입력이 아니라 실제 피해/사망 결과를 기준으로 라우터 트리거를 사용한다.

FTerHUDNoiseMessage(Avatar, Event)를 Ter.Player.UI.HUD.Noise로 발행한다. UTerPlayerCombatComponent::HandleDamageResolved에서 실제 체력/쉴드 피해만 발행하고 회피/무피해는 제외한다. 치명타는 Hit를 생략하고 EnterDeath가 Death를 한 번 발행한다. 쉴드 파괴는 재생 예약 전에 실제 남은 수치로 판별한다. 현재 전투 경로의 로컬 플레이어 모델을 따른다. GameplayMessageSubsystem은 네트워크 복제 시스템이 아니다.

UTerHUDNoiseSurfaceWidget은 공통 TerHUDSurfaceWidget을 상속한다. WBP_TerUIRootLayout은 기본 TerUIRootLayout을 사용하고 HUDGroup을 WBP_HUDNoiseSurface의 HUDContent에 탑재한다. Surface 내부 HUDRetainer만 왜곡하며 Menu/Modal은 바깥에 유지한다. 기존 Experience 등록·레이어 태그·BP 그래프는 유지하고 C++ 계층 생성은 없다.

머티리얼은 캡처된 premultiplied RGBA를 한 번 샘플링해 가로로 이동시키고 필요시 색과 알파를 함께 줄인다. 배경 월드는 샘플하지 않는다. 추가 AA/블러를 넣지 않고 기존 HUDSurface가 만든 결과를 처리한다.

수명/설정은 HUD Noise Surface BP, 패턴은 MI에 노출한다. NativeTick은 기존 루트 업데이트를 유지하며 활성 효과에서만 한 개 NoiseAge를 월드 DeltaSeconds로 갱신한다. 정지 때 setter/RequestRender 없음. 완료/NativeDestruct 시 Retainer 우회, Listener 해제, MID 해제. 동일 강도 갱신, 약한 중복 무시, 타 플레이어 메시지 필터.

RequestNoise는 BP 연출/미리보기용 진입점이며 직접 HandleNoise를 호출하지 않고 동일 메시지 라우터를 사용한다. 실제 전투 발행자는 UI 구현을 참조하지 않는다.

색수차는 활성 노이즈의 tearMask를 이용해 R/B를 좌우로 추가 샘플링한다. RGB와 최대 coverage alpha를 함께 합성해 premultiplied alpha를 유지하며, UV 범위 밖은 0으로 처리한다. ChromaticPixels=0 또는 strength=0이면 추가 두 샘플 경로를 우회한다. 기존 중앙 선명 구역과 sparse tear 정책을 유지한다.

ETerHUDNoiseEvent의 기존 Hit=0/ShieldBreak=1/Death=2 순서는 보존하고 UnshieldedHit를 뒤에 추가했다. Hit의 표시 이름만 Shielded Hit로 변경했다. HitNoise 속성도 이름을 유지하고 DisplayName만 Shielded Hit Noise로 바꿔 기존 BP 튜닝값을 보존한다. 실제 남은 RegenerativeArmor>0은 Hit, 0이며 쉴드 피해가 있는 타격은 ShieldBreak, 0에서 체력 피해는 UnshieldedHit. 치명타는 기존 EnterDeath 경로만 발행한다. 추가 Tick/수집/배열 할당 없음.

사망 종료는 기존 Noise 채널의 Death 메시지로 시작하며 MI 유효성과 독립적이다. 위젯 생성/계층 변경 없이 BP Retainer 부모에 GetToggleBlink를 적용한다. DeathBlinkDuration 완료 후 한 번만 Collapsed하며 입력·락온 게임플레이 상태를 직접 제어하지 않는다. 중복 Death는 재시작하지 않고, 월드 정지 중 진행하지 않는다. 별도 Pawn 참조는 weak이며 소유 Pawn 교체/NativeConstruct 시 초기화한다. 완료 후 반복 setter가 없다.

정리된 실행 경로: HandleNoise는 소유자 확인/사망 상태 전환, GetNoiseProfile은 이벤트별 설정 선택, StartNoise는 MID/프로필 적용, UpdateNoise는 시간 갱신, UpdateDeathBlink는 그룹 종료만 담당한다. NativeTick은 부모 갱신 및 Pawn 교체 확인 후 활성 연출이 없으면 월드 시간 조회 전에 반환한다. 활성 구간의 월드/정지/DeltaSeconds는 한 번만 조회한다. Retainer MID는 이벤트 시 현재 Slate 인스턴스에서 다시 얻어 Slate 재생성 후 오래된 MID 참조를 재사용하지 않는다. BP 외형·계층을 변경하지 않는다.


## 이관 후 책임과 비용

공통 Surface는 BP Retainer/NamedSlot과 기본 효과 API를 제공하고, Noise Surface 파생 클래스만 Noise 채널을 구독한다.
기존 이벤트 필터·강도 우선순위·시작/끝/기간/커브·사망 점멸·Pawn 교체 복귀를 같은 로직으로 이관했다.
HUD 전체 캡처 하나를 교체했으므로 노이즈용 Retainer를 중첩 추가하지 않는다. 정지/완료 시 시간 갱신과 capture 요청을 멈춘다.
Surface는 기존 root와 달리 world-time UI 부모를 사용한다. NativeTick의 원래 world delta/일시정지 가드는 유지한다.
이관 시 BP CDO뿐 아니라 루트 WidgetTree의 배치 인스턴스에도 값을 적용해야 한다. 실제 PIE 프로필 값으로 검증한다.
