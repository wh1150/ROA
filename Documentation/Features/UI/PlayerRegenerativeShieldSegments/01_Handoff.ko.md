# 플레이어 재생 쉴드 게이지 칸 수

WBP_PlayerStateWidget의 ApplyShieldMaximum BP 함수에서
SegmentCount = Floor(MaxRegenerativeArmor / 10)으로 설정한다.
최대 쉴드 50은 5칸, 59도 5칸, 60은 6칸이다.
현재 쉴드량은 기존 Percent 비율과 보간으로 채움량을 표시한다.
칸 수의 기준 10을 수정하려면 ApplyShieldMaximum의 ShieldUnits 나누기 노드 B 값을 바꾼다.
View Bindings에서 TerPlayerHealthViewModel.MaxRegenerativeArmor -> ApplyShieldMaximum을 확인할 수 있다.
MI 원본을 덮어쓰지 않으며 BP의 Image_76에서 얻은 Dynamic Material에 SegmentCount를 적용한다.
