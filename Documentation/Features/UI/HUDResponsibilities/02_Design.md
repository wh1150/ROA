# 책임 분리 설계

## 구조와 범위

배경 사각형은 가변 렌더박스를 따르더라도 BP Image로 표현 가능하다. NativePaint 배경 MakeBox를 제거하고 C++은 영역/알파 계산 및 변경 이벤트만 담당한다. BP가 사전 작성된 SizeBox와 Image에 결과를 적용한다. 위젯 컨테이너는 런타임 C++에서 만들지 않는다.

반대로 플레이어 리소스 게이지의 BP Tick·MID 조회·보간 상태 관리는 TerPlayerStateWidget으로 이관했다. 기존 BP 외형·ViewModel 생성/메시지 구독·MVVM 경로는 그대로 유지한다. HP/아머 폭 매핑은 BP 레이아웃 정책이므로 이관하지 않는다. 단순 이벤트 연결은 BP에 남긴다.

## 갱신·캐시 수명

각 게이지는 Current/Target/Start/Elapsed를 갖는 클래스 내부 FScalarBlend를 사용한다. 재요청은 현재 표시량에서 시작하고 동일 목표는 시계를 초기화하지 않는다. 끝점은 정확한 목표값으로 설정하며 완료 후 setter 호출을 중단한다. 월드 델타가 0이면 갱신하지 않는다.

대쉬 사용 가능 색상 보간은 BP의 `DashAvailabilityBlendCurve`를 선택적으로 받는다.
기존 공통 `UIEffectLibrary::EvaluateProgress`로 정규화 시간을 변환하며 None은 선형이다.
시간 끝에 목표 색상을 정확히 복원하고, 커브 정체 구간에서는 MID에 같은 값을 재전송하지 않는다.
이 커브는 대쉬 채도·밝기에만 전달하며 쉴드·대쉬 충전량은 기존 선형 보간을 유지한다.

MID는 기존 BP Image의 GetDynamicMaterial로 연결하고 NativeDestruct에서 참조를 해제한다. 초기 MVVM 데이터가 Construct보다 먼저 도착해도 목표량/최대량은 보관한다. 런타임 브러시 교체는 RefreshGaugeMaterials를 통해 명시적으로 재연결한다. 에셋 경로를 네이티브 생성자에 하드코딩하지 않는다.

BP 내부 보간 그래프와 중복 상태 변수를 제거한 뒤 새 Native 바인딩으로 교체했다. 이전 BP 백업은 Saved/Backups/HUDResponsibilitySplit에 있다. 백업은 마이그레이션 전 저장된 에셋 기준이다. 사용자 요청에 따라 종료 시 미저장 TargetInfoHUD는 저장하지 않았다.

## 점검한 그리기 경로

타겟/아머 NativePaint, CornerScan NativePaint, 공통 UIEffectLibrary 및 플레이어 HUD BP의 연출 그래프를 확인했다. 고정 배경은 BP로 이전했다. 선 길이·투영·회피·수렴·문자별 효과는 동적 연출로 분류해 C++ 유지했다. 이번 작업에서 모든 게임 UI, Niagara, 월드 VFX, 인벤토리·대화·스겟 명령 시스템을 이관했다고 주장하지 않는다.
