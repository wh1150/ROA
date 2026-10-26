# 가는 선 지원 설계

## 2026-10-26 두께 분리

MarkerThickness의 이름과 저장값은 유지하고 Details 표시명만 Corner Line Thickness로 변경한다.
새 LeaderThickness(기본 1px)는 Leader Line Thickness로 노출한다. 둘 다 최소 0.01px이다.
코너 렌더링과 마커 회피 여백은 기존 GetLineThickness를 사용한다.
리드라인 MID Thickness, 리드라인 bounds 여백, 패널 연결선 MakeBox만 GetLeaderThickness를 사용한다.
기존 MID 출력 캐시의 변경 시 setter 전송 정책은 유지한다. BP 레이아웃·머테리얼은 변경하지 않는다.
현재 연결된 MI_TargetInfo_LeaderLine_Armor의 부모는 M_TargetInfo_LeaderLine이며,
아래 과거 가는 선 지원 기록의 M_TargetInfoLeader와 다르다. 셰이더 동작을 동일하다고 가정하지 않는다.

## 기존 가는 선 지원 기록

MarkerThickness의 BP ClampMin/UIMin과 GetLineThickness의 런타임 하한을 0.1에서 0.01로 낮춘다.
기본값 2.0은 유지한다. 디자인 값이나 BP 인스턴스 값은 변경하지 않는다.

코너 MakeLines는 max(Thickness, 1)로 래스터화하고 색 알파에 min(Thickness, 1)을 곱한다.
리더라인 M_TargetInfoLeader의 SDF도 같은 정책으로 max(width, 1)와 saturate(width)를 사용한다.
기존 AA 꼬리가 두께 0에서도 남는 문제를 줄이며 1px 이상에서 이전 수식을 그대로 유지한다.
일반 패널 가장자리 MakeBox는 기존의 실제 소수점 두께를 그대로 사용한다.

관련 코드: TerTargetInfoWidget.h/.cpp, M_TargetInfoLeader.
에셋 변경 스크립트: Scripts/Editor/UpdateTargetInfoThinLines.py.
기존 셰이더 본문이 예상과 다르면 중단하고, 이미 적용된 경우 반복 변경하지 않는다.
