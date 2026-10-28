# 설계

확정 요구: 플레이어 추종 바닥 동심원 3/6/10m 순차 등장→동시 유지→공통 블링크 소멸. 주변 모든 적 방향에 빨간 인디케이터, 끝점은 적 발밑. 거리가 먼 링만 어두워지며 월드 전체 밝기를 낮추지 않는다.

## 연결

기존 `FTerCombatDefenseMessage` / `Ter.Combat.Message.Defense`의 Defender와 Dodged 결과를 CameraManager에서 받는다. 입력·회피 시전·일반 피격으로 시작하지 않는다. PlayerCombatComponent가 저스트 회피 성공을 확정한 시점에 이미 발행하므로 새 메시지나 전투 판정 변경을 추가하지 않는다.

MovementProfile의 FTerDodgeRadarSettings가 MI/타이밍/색상/거리/커브를 소유한다. CameraManager는 로컬 카메라당 Modifier 하나와 Listener를 소유하고, EndPlay/시네마틱 차단 때 정리한다. Modifier는 활성 구간만 실행하며 종료 시 Disable, MID/텍스처/커브/Pawn 참조를 해제한다. UMG 생성·배치·레이어 변경은 없다.

## 수명과 표현

RingProgress는 인덱스별 RingInterval 지연 후 RevealDuration/Curve로 0→1, 완료 후 1로 고정한다. 마지막 링 완성+HoldDuration 후 UTerUIEffectLibrary::GetToggleBlink를 사용하고, 마지막 종료값은 명시적으로 0이다. 재요청은 현재 등장 단계 또는 완성 상태에서 유지 시간을 갱신한다. 시간은 월드 초다.

링/인디케이터는 SceneTexture의 월드 좌표와 바닥 노멀을 사용하는 카메라 PP다. 링은 XY 거리, 반지름은 BP m→cm로 변환하고 표면 높이 허용량으로 다른 층을 제한한다. 각 링의 색에만 Brightness를 곱한다. AA는 거리의 화면 미분을 사용한다. 방향 표시의 말단은 각 적의 실제 바닥 Z를 사용하고 플레이어와 적 사이 높이를 보간해 단차를 허용한다. 적의 방향 영역은 늘어난 타원형이며 끝은 적 발밑이다.

## 대상 수집/업로드 비용

활성 동안 기본 0.2 월드 초마다 기본 Pawn과 프로젝트 전용 TerObjectType::Enemy 채널의 공간 Overlap을 수행한다. 실제 보스 캡슐/피격 영역은 Enemy 채널이므로 Pawn만 검색하면 누락된다. 기존 ITerLockOnTarget 판정으로 후보를 확인하고 중복을 제거한다. 월드 전체 Actor 순회나 프레임별 정렬은 없다. 찾은 Pawn/CombatComponent는 weak 참조로 소유하며 매 프레임 캡슐 바닥 또는 CurrentFloor를 사용한다. 소켓 검색·적마다 바닥 Trace는 하지 않는다.

가변 대상 위치는 1행 PF_A32B32G32R32F 텍스처에 전달한다. 용량은 필요한 수를 담는 2의 제곱으로 확장하며 고정 N개로 잘라내지 않는다. 이벤트 시작 위치를 좌표 원점으로 사용한다. 사망/삭제 대상은 alpha=0으로 지운다. CPU 배열 용량은 재사용하고 출력이 달라진 프레임만 업로드한다. 비동기 업로드 1회당 region+데이터를 단일 할당으로 복사하고 렌더 완료 콜백에서 해제한다. 콜백은 UObject에 접근하지 않는다. 활성 중 움직이는 적이 있으면 이 복사 비용이 발생한다.

셰이더는 바닥/영향 범위 밖을 조기 반환하고 유효 대상 수만 루프한다. GPU 비용은 표시 대상 수·화면 바닥 면적에 비례하며 실측하지 않았다. 매 프레임 MID setter는 최종 값이 변한 항목만 수행한다. 비활성 효과에 PP 패스는 없다. 새 세션/재생/MID·원점 변경 때 상태를 초기화한다.

종료 블링크의 꺼진 구간에는 시간/종료 확인만 수행하고 공간 검색·발 위치 업로드·PP 합성도 생략한다. 다음 켜진 구간에 현재 위치로 갱신한다. Native 테스트는 별도 WorldContext를 만들어 사용하고 비동기 업로드를 Flush한 뒤 정리하므로 테스트 World 경고/참조가 남지 않는다.

인디케이터 길이 그라데이션: 각 대상 루프의 shape/floorMask에 1-saturate((along-start)/max(targetDistance-start,1))를 곱한 후 대상 간 max로 합성한다. 플레이어 쪽→적 발밑 방향의 알파만 변경하고 색상·끝점·타원 외곽 AA·기존 블링크는 유지한다. 추가 텍스처 샘플이나 C++ 갱신은 없다.

외곽 페더는 shapeSoftness=max(shapeAA,saturate(IndicatorEdgeFeather)), shape=1-smoothstep(1-shapeSoftness,1+shapeAA,shapeDistance)로 계산한다. 기본값은 부모 M의 0.35이며 MI에서 덮어쓸 수 있다. 별도 블러 샘플/렌더 패스 없이 알파만 감쇠한다. 기존 길이 감쇠/발밑 끝점/윤곽 크기는 유지한다.

## 거리 표기

확정 배치: 플레이어의 정면/후면 방향으로 각 링 위에 두 개, 총 6개. 표기 지점 바닥+300cm에 수직으로 서고, 플레이어 방향의 Yaw만 사용해 Pitch/Roll을 0으로 유지한다. 카메라를 향해 회전하는 빌보드로 바꾸지 않는다.

DistanceLabelClass는 BP Text Render Actor이며 네이티브 ATerDodgeRadarLabelActor는 컴포넌트를 생성하지 않고 BP의 Text Render를 한 번 찾아 문자열만 전달한다. BP가 폰트/크기/색/정렬을 소유한다. 문자열 포맷은 Play마다 3번 계산해 정면/후면에 공유한다. 표기 자체의 Tick은 없다.

Modifier가 최대 6개 Actor를 소유/재사용하고 종료/차단/World 종료 때 Destroy한다. 클래스 변경이나 Actor 유효성 상실 시 재생성한다. 위치는 각 링의 최종 반지름이며 링 등장 완료 후 보이게 하여 표시 거리와 링 반지름을 일치시킨다. 블링크 꺼짐 구간에도 표기의 숨김 상태를 갱신한 뒤 나머지 PP 계산은 생략한다.

정면/후면 위치는 현재 PlayerPawn ActorForwardVector의 XY 성분을 사용한다. 바닥 높이는 WorldStatic/WorldDynamic/Obstacle만 Trace하여 Pawn 캡슐을 바닥으로 잡지 않는다. 위치/기준 높이가 변하면 즉시, 정지 중에는 0.2월드 초 간격으로 다시 조회하여 동적 지형도 반영한다. 바닥이 없으면 숨긴다. 위치 0.01cm/회전 0.001도 허용 오차 내에서는 같은 Transform setter를 반복하지 않는다. 캐시는 Play마다 초기화하며 Actor 참조는 weak이고 Actor 수명은 World와 명시적 Destroy로 관리한다.


## 거리 표기 배치 수정 (2026-10-28)
사용자 확정: 중앙선은 가상선, 링의 정면/후면 기준점마다 짧은 연결선과 옆·위 오프셋 텍스트를 배치한다. 총 6개 유지. 3m 높이 배치는 폐기한다. 사용자 프로필 높이 0.2cm, Text World Size 15 및 색상을 유지했다.
기존 native Actor 위치 계산을 재사용하므로 C++ 변경/새 Tick/새 델리게이트가 필요 없다. BP 텍스트 상대 위치 Y78/Z20, 3개의 충돌 없는 Cube 기반 선과 Unlit 공통 MI를 사용한다. BP 외형을 C++ setter로 덮어쓰지 않는다. 재요청/종료 및 블링크는 기존 Actor 표시 제어를 그대로 공유한다. 변경 전 사용자 저장값은 Saved/DodgeRadar_RingLabels_Backup에 보존했다.


## 수직선으로 단순화 (2026-10-28, 최신 기준)
이전 가로 연결선/끝 눈금을 제거하고 RingLabelStem 하나만 유지. BP 컴포넌트 Scale Z로 길이(100cm Cube), Location으로 선 중심 오프셋을 조절한다. 기본 길이40cm/중심Z20cm. 텍스트는 별도 컴포넌트 Location Y18/Z40으로 선과 독립적으로 배치한다. 전체 기준점의 프로필 높이0.2cm, 사용자 텍스트 크기15/색상은 유지했다.
BP 컴파일 오류0, 최종 구성 Root + DistanceText + RingLabelStem 및 변환 확인. C++/새 Tick 없음, 충돌/그림자 없음. 3개 선에서 1개 선으로 줄였다. 실제 화면 가독성 검수는 별도. 수정 전 현재 BP는 Saved/DodgeRadar_VerticalLeader_Backup에 보존.


## 수직선 분석적 AA (2026-10-28)
Cube 불투명 실루엣을 AA 처리하기 위해 2삼각형 YZ 평면 SM_DodgeRadarLabelAA로 교체. GeometryScript는 에디터 에셋 작성에만 사용하고 런타임 의존 경로를 추가하지 않았다. Y/Z 200cm의 중앙50% 영역만 표시하므로 기존100cm 기준 ScaleY 두께/ScaleZ 길이를 보존한다. X는 더 이상 두께가 아니다.
M_DodgeRadarLabelLine을 Unlit Translucent Two Sided/Responsive AA로 변경. 기존 LineColor Emissive 연결과 MI 사용자 색 유지. TexCoord 미분으로 계산한 픽셀 범위와 사각형의 겹침량을 Opacity로 출력한다. EdgeAA 기본1, 그룹 Anti Aliasing. 추가 텍스처/PP/CPU Tick 없음. 얇은 서브픽셀 선은 커버리지에 따라 옅어진다. 일반 깊이 검사 유지.
사용자 BP 위치/Scale 및 MI 색을 먼저 저장·백업(Saved/DodgeRadar_LineAA_Backup) 후 보존. BP 컴파일 오류0, 메시UV0..1/YZ bounds, Custom Float1 Opacity 연결, 셰이더 통계 조회 및 오류 로그 없음 확인. 실제 게임 화면의 거리별 시각 검수는 미완료이며 성능 시간 개선은 측정하지 않았다.


## 카메라 기준 표기 회전 (2026-10-28, 최신)
ModifyCamera의 InOutPOV.Location을 UpdateDistanceLabels에 전달한다. 플레이어-표기 방향 대신 카메라-표기 방향의 Yaw를 사용한다. 링 위치/정면후면 배치는 플레이어 기준 유지, 수직 Pitch/Roll 0 및 기존 변경값 비교와 setter 조건 유지. 외부 카메라 조회/새 캐시/새 Tick 없음.
Runtime 회귀 테스트에 플레이어와 다른 카메라 위치 및 카메라만 이동한 상황을 추가하여 회전이 바뀌고 링 기준점이 움직이지 않는지 검사한다. BP 사용자 배치/색상/AA는 수정하지 않았다.


## 마지막 회피 대상 기준 배치와 카메라 방향 분리 (2026-10-28)
요구 확정: 마지막 저스트 회피 대상을 효과 중 계속 추적, 대상 기준 배치 + 카메라를 향한 표기. OnDefenseMessage의 기존 로컬 Defender/Dodged 필터 후 Attacker 전달. 공격 주체가 Pawn이면 그대로, 비Pawn이며 Instigator가 있으면 해당 Pawn으로 해석한다. 메시지 스키마와 발행부 변경 없음.
Modifier Play가 LastDodgeTarget 약한 참조를 교체한다. UpdateDistanceLabels가 대상 방향을 한 번 계산하여 6개 링 표기의 중심/로컬 BP 오프셋을 같은 기준으로 회전한다. 대상을 잃으면 마지막 수평 방향 유지, 종료 시 약한 참조 해제. 캐릭터 제자리 회전/카메라 이동으로 기준선을 바꾸지 않는다.
BP Actor 루트는 대상 방향 기준, BP TextRender/StaticMesh의 표시 면만 카메라 Yaw를 따른다. BP 위치/크기/계층을 덮어쓰지 않으며 원래 각도는 생성 시 캐시하여 보존한다. 기존 BP는 두 시각 컴포넌트가 루트 직속인 구조다. 루트와 표시 면 분리로 카메라 회전이 BP 오프셋 위치에 영향을 주지 않는다.
표시 컴포넌트는 생성 시만 수집하여 weak cache; Actor 교체/클래스 변경 시 재수집하고 종료 시 해제. 반복 배열 용량은 2개 inline 저장. 매 프레임 별도 컴포넌트 수집/정렬/할당이 없고 변환이 바뀐 경우에만 setter를 호출한다. 대상 움직임에 필요한 위치/바닥 갱신은 유지한다.
Runtime 테스트는 캐릭터와 다른 방향의 대상, 카메라만 이동, 캐릭터 제자리 회전, 대상 이동, 대상 교체, 대상 소멸을 검증한다. 위치 오프셋은 대상 기준이고 표시 면만 카메라를 바라보는지 분리 검사한다.


## 리베이스 후 Unity 빌드 보정 (2026-10-28)
최신 develop 리베이스 후 Unity 빌드에서 0초 BlinkDuration 테스트가 GetOpacity에 인라인되어 C4723 발생. 기존 GetEndTime 조기 종료와 별도로 FMath::Max(BlinkDuration, UE_SMALL_NUMBER)로 나눗셈 분모를 보호한다. 0초 종료 동작과 양수 시간의 기존 흐름을 유지한다.


## 레이더 전체 On/Off (2026-10-28)
FTerDodgeRadarSettings.bEnabled(EditAnywhere, BlueprintReadWrite, DisplayName Enable Dodge Radar) 기본 true. 기존 에셋 리세이브 없이 기존 동작 보존. CameraManager의 기존 Defense 메시지 핸들러에서 off면 Modifier 생성 전 반환, 기존 Modifier가 있으면 Stop. Modifier Play도 disabled 입력을 방어하여 직접 호출 경로에서 활성 자원을 정리한다.
전체 레이더 단위이며 링/인디케이터/거리 Actor 포함. 다른 대쉬/저스트 회피 효과의 메시지 경로는 변경하지 않는다. 설정은 이벤트 시 스냅샷으로 읽고 새 Tick/폴링/동기 로드를 추가하지 않는다. BP 레이아웃이나 기존 에셋/MI 값은 수정하지 않는다.
Runtime 테스트에 false 시작(자원 미생성), 활성 중 false 요청(정리), true 재시작(재생성)을 추가한다.
