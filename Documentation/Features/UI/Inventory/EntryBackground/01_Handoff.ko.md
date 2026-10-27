# 인벤토리 입장: 월드 탈색·십자 그리드

진입 순간 조종 캐릭터(Pawn)의 월드 중심 위치에서 구형 파동이 퍼지고, 닿은 벽·바닥이 탈색된 뒤 십자 그리드가 나타난다.
십자는 월드 좌표에 고정되어 원근과 카메라 이동을 따른다. 기본 간격은 100cm(1m)다.
조종 중인 캐릭터·부착된 무기·활성 스겟은 효과에서 제외하고, 완료 후 Refac 내용을 표시한다.

## BP 설정

WBP_InventoryScreen_Refac Class Defaults → Inventory / Entry:

- Material / Entry Background Material: MI_PP_InventoryEntry.
- Timing / Desaturation Duration: 탈색 확산, 기본 0.45초.
- Timing / Grid Reveal Delay: 탈색 시작 후 그리드 시작까지, 기본 0.12초.
- Timing / Grid Reveal Duration: 그리드 확산, 기본 0.45초.
- Timing / Content Reveal Delay: 완료 후 추가 대기, 기본 0초.
- Wave / Entry Wave Radius World: 구형 파동의 최종 반경(cm), 기본 10000(100m).
  그리드는 반경 안에 표시한다. 탈색 마지막 구간에 하늘·화면 가장자리부터 부드럽게 전체 탈색된다.
  중심은 진입 순간 캐릭터 위치에 고정되며 이후 캐릭터·카메라 이동을 따라다니지 않는다.

UI/Style/Materials/Instances/Inventory/MI_PP_InventoryEntry:

- GridSpacingWorld: 십자 간격(cm), 기본 100.
- CrossArmLengthWorld: 중심부터 각 팔 끝까지(cm), 기본 6.
- CrossLineWidthWorld: 십자 선 전체 두께(cm), 기본 0.8.
- GridColor / GridOpacity: 십자 색과 불투명도.
- WorldBrightness: 효과 뒤 월드 밝기 배율, 기본 0.6. 1이면 밝기를 유지한다.
- DesaturationStrength: 탈색 강도.
- WaveSoftnessWorld / GridScatter: 탈색 경계 폭(cm)과 그리드 등장 시차.
- SkyFadeDuration: 하늘·원거리 탈색이 번지는 시간(초), 기본 0.25. 기존 탈색의 마지막 구간에 적용한다.
- SkyFadeSoftness: 가장자리→중앙으로 물드는 경계의 부드러움, 기본 0.6. 전체 진입 시간은 늘어나지 않는다.

같은 MI의 Inventory Entry Scanlines에서 화면 전체 가로줄을 조절한다.
가로줄은 캐릭터를 포함한 월드 화면에 합성되며, 그 위에 그리는 UMG 위젯에는 적용되지 않는다.

- ScanlineColor: 가로줄 색상, 기본 어두운 청회색.
- ScanlineSpacingPixels: 반복 간격(px), 기본 4. 작을수록 촘촘하며 최소 2.
- ScanlineThicknessPixels: 굵기(px), 기본 1. 0이면 숨기며 간격 이하로 제한된다.
- ScanlineOpacity: 강도(0~1), 기본 0.15. 0이면 끈다.

가로줄은 탈색 진행도에 맞춰 나타나며 닫을 때 함께 역재생한다.

BP의 OnInventoryEntryStarted / Finished가 InventoryPanels 알파와 입력을 제어한다.
위젯 트리·크기·배치는 유지한다. Material을 비우면 기존 즉시 진입을 사용한다.
HUDTest의 인벤토리 확장은 Refac에 연결했다. 닫으면 위젯과 카메라는 기존 종료 동작을 사용하고,
배경은 진입 타임라인을 역재생한다. 하늘/원거리 탈색, 그리드, 월드 탈색이 역순으로 걷힌다.
종료 시간은 기존 탈색·그리드 시간 중 긴 쪽이며 ContentRevealDelay는 제외한다.
진입 중 닫으면 현재 진행 지점부터 되감는다. 역재생 완료 후 효과와 임시 스텐실을 정리한다.
반투명 헤어 등 CustomDepth를 쓰지 않는 머테리얼은 경계 검증이 추가로 필요하다.
무기는 Pawn에 부착된 PresentationActor 계층을, 스겟은 컨트롤러의 GetActiveSuget 경로를 사용한다.
메뉴가 열린 도중 새로 생성된 무기/스겟은 다음 진입부터 마스크에 포함된다.
