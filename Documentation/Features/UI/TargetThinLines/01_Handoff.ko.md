# 타겟·아머 가는 선 조절

해당 타겟/아머 위젯 BP의 `Target Info / Appearance / Style`에서 조절한다.
`Corner Line Thickness`는 코너 마커, `Leader Line Thickness`는 리드라인과 패널 연결선이다.
최소값은 0.01px이다. 우선 0.5 또는 0.25로 비교하고 필요하면 더 낮춘다.
코너와 리드라인은 독립적이며 타겟과 아머 위젯의 값도 독립적이다.
기존 Line Thickness 저장값은 코너에 유지된다. 새 Leader Line Thickness 기본값은 1px이며,
현재 WBP_TargetInfoHUD와 WBP_ArmorInfoLayout의 이전 공통값 1px과 같다.
HUDSurface 내부에 배치한 위젯 인스턴스가 값을 재정의했다면 그 인스턴스 값도 확인한다.

리더라인 머티리얼의 Thickness는 C++이 BP 값으로 갱신하므로 MI 기본값 대신 BP 값을 조절한다.
아머 설정 대상은 UI/Hud/TargetInfo/WBP_ArmorInfoLayout이다.
코너는 1px 미만에서 커버리지를 줄인다. 현재 연결된 M_TargetInfo_LeaderLine은
두께 바깥으로 1px AA 영역을 추가하는 셰이더이며 이번 작업에서는 변경하지 않았다.
내부 점 크기와 부착 인포 박스 보더의 별도 두께 속성은 변경하지 않았다.
