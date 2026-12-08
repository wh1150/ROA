# 지역 배경음악 배치 안내

기준 `develop` / `97e3bdebd`. 갱신 2026-12-08 KST. 미커밋 변경 포함.

요청 범위는 지역 BGM 액터, 위치에 따른 페이드, 일반 전투곡 중지, 보스 전투곡 우선 처리다.

1. `TerGameEditor`를 빌드하고 에디터를 다시 연다.
2. 대상 월드의 Persistent Level에 `TerMusicRegion`을 배치한다. BP가 필요하면 `ATerMusicRegion`을 부모로 사용한다.
3. Details의 `Bounds` 컴포넌트에서 **Box Extent**를 지정한다. 값은 각 축의 절반 길이(cm)다. 액터 위치와 회전으로 경계를 맞춘다.
   BP에 경계를 더 만들려면 **Box Collision**을 추가하고 각 박스의 **Component Tags**에 `MusicBounds`를 넣는다. 부모의 `Bounds`는 기본으로 적용된다. 플레이어 충돌 컴포넌트가 리전의 박스 하나 이상에 겹치면 음악이 유지된다.
4. **Music**에 루프가 설정된 SoundWave, SoundCue 또는 MetaSound Source를 지정한다. 옵션의 배경음악 슬라이더를 따르게 하려면 음원의 Sound Class를 `/Game/Ter/Audio/UserSettings/SC_TerMusic`으로 설정한다.
5. **Priority**의 기본값은 0이다. 더 높은 값이 이긴다. 기본곡이 필요한 맵에서는 플레이 구역을 덮는 큰 박스에 낮은 우선순위를 준다. **Fade In Seconds** 기본값은 1초, **Fade Out Seconds** 기본값은 2초다.
6. World Partition의 **Is Spatially Loaded**가 꺼져 있는지 확인하고, 런타임에 꺼지는 Data Layer에는 넣지 않는다.

지역 안에서 스폰, 지역 밖으로 이동, 다른 곡 영역끼리 겹치기, 같은 곡 영역 사이 이동을 차례로 확인한다. 일반 전투 중에는 지역곡 유지, 보스 전투 중에는 보스곡, 보스 종료 후에는 종료 시점의 현재 지역곡이 기대 결과다. 모든 영역 밖에서는 페이드아웃 후 무음이다. 보스 종료 유예와 기존 보스 페이드 설정은 계속 적용된다.

복수 박스를 겹쳐 하나의 BP 영역을 만든 뒤 첫 박스에서만 나갈 때 음악이 유지되는지, 마지막 박스를 나가면 페이드아웃하는지 확인한다. 안전한 테스트 맵에서 영역 안으로 순간이동하거나 리스폰할 때도 현재 영역곡이 선택되는지 확인한다.

이 작업에서 실제 레벨에 액터를 배치하거나 음원을 지정하지 않았다. 기존 보스 음원의 Sound Class 설정은 별도로 검증한다.
