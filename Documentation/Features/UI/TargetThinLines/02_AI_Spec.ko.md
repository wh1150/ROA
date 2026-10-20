# 가는 선 지원 설계

MarkerThickness의 BP ClampMin/UIMin과 GetLineThickness의 런타임 하한을 0.1에서 0.01로 낮춘다.
기본값 2.0은 유지한다. 디자인 값이나 BP 인스턴스 값은 변경하지 않는다.

코너 MakeLines는 max(Thickness, 1)로 래스터화하고 색 알파에 min(Thickness, 1)을 곱한다.
리더라인 M_TargetInfoLeader의 SDF도 같은 정책으로 max(width, 1)와 saturate(width)를 사용한다.
기존 AA 꼬리가 두께 0에서도 남는 문제를 줄이며 1px 이상에서 이전 수식을 그대로 유지한다.
일반 패널 가장자리 MakeBox는 기존의 실제 소수점 두께를 그대로 사용한다.

관련 코드: TerTargetInfoWidget.h/.cpp, M_TargetInfoLeader.
에셋 변경 스크립트: Scripts/Editor/UpdateTargetInfoThinLines.py.
기존 셰이더 본문이 예상과 다르면 중단하고, 이미 적용된 경우 반복 변경하지 않는다.
