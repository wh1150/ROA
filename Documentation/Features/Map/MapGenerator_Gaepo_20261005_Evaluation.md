# 개포 지도 RGB 변환 및 Generator 사후 평가

## 생성 결과

- 원본: `G:/Download/naver_map (1).png`, 2497×1283.
- RGB 마스크: `Saved/MapGeneration/Gaepo_20261005/Gaepo_RGB_AI.png`, 1750×899.
- 에디터 맵: `/Game/Ter/Map/Generated/L_Gaepo_RGB_20261005_v1`.
- 텍스처: `/Game/Ter/Map/Generated/T_Gaepo_RGB_20261005_v1`.
- 건물 폴리곤 710개(내부 구멍 포함), 건물 Actor 700개.
- 도로 폴리곤 84개(내부 구멍 포함), 전체 내부 구멍 83개.
- 건물 높이 일괄 500cm. 도로는 경계 스플라인이며 도로 메시가 아니다.
- 최소 영역 16픽셀, 단순화 허용값 1픽셀.
- 기존 맵·코드는 수정하지 않고 새 결과만 생성했다.

## 축척

원본의 분홍색 100m 측정선 양 끝 원형 마커의 중심 Y를 약 1071, 1181로 읽었다.
원본 기준 약 110픽셀이 100m이다. AI 출력은 해상도가 달라졌으므로 전체 영역이 유지되었다는 가정으로 Y배율을 환산했다.

```
출력 기준 측정 거리 = 110 × 899 / 1283 = 77.07716px
적용 축척 = 10000 / 77.07716 = 129.74012cm/px
```

Generator의 WorldUnitsPerPixel과 AppliedWorldUnitsPerPixel이 모두 같은 값으로 확인됐다.
생성 범위는 약 2.270km × 1.166km이다. 이는 보정 수학의 결과이지 실제 지리 정확도 인증은 아니다.
원본/출력의 종횡비는 거의 같지만 완전히 동일하지 않다. 생성형 변환의 국소 경계 변형도 별도 검증해야 한다.

## 실제 수행한 검증

- Ter 전용 별도 NullRHI 에디터 실행에서 텍스처 import, CalibrateScale, ProcessImage, GenerateBuildings 실행.
- 건물 700개 생성, 메시 bounds 샘플 확인.
- 맵 저장 → Entry 로드 → 생성 맵 재로드 후 건물 700개 유지 확인.
- 생성 맵 재로드 시 엔진 MapCheck: 오류 0, 경고 0.
- 수치 및 샘플: `Saved/MapGeneration/Gaepo_20261005/generation_result.json`.
- 로그: `Saved/MapGeneration/Gaepo_20261005/editor_generation.log`.
- 초기화 중 기존 환경의 AutomationTest Condition failed 메시지가 발생했다. 별도 자동화 테스트를 실행한 것은 아니며, 이후 생성 스크립트 완료와 저장·재로드 성공을 확인했다.
- 렌더링 뷰포트, PIE, 패키징, 실제 건물별 거리 오차, 프레임 성능은 검증하지 않았다.

## 우선 개선 사항

1. **게임용 출력**: 현재 MapBuilding은 TerEditor 모듈의 에디터 전용 Actor다. Runtime 건물 또는 Static Mesh bake가 필요하다.
2. **경계 신뢰도**: AI 마스크를 지리적 정답으로 간주하지 않는다. 주요 교차로와 건물 모서리를 원본 오버레이로 대조하고 독립 거리 기준으로 검증해야 한다.
3. **해상도 보존**: 원본과 마스크의 동일 크기 보장 및 크롭/리사이즈 메타데이터 기록이 필요하다. 이번 출력은 생성 도구가 요청 해상도를 그대로 유지하지 않았다.
4. **실세계 단위의 처리 설정**: 1픽셀이 약 1.297m다. 단순화 1픽셀은 벽 경계에 큰 오차를 허용할 수 있다. 최소 영역 16픽셀은 약 26.93㎡이므로 작은 구조물은 제외될 수 있다.
5. **내부 구멍**: 건물 구멍 폴리곤 10개는 독립 건물로 생성하지 않았다. 현재 건물 메시 생성은 내부 구멍을 포함한 면 구성을 지원하지 않아 중정이 채워질 수 있다.
6. **도로 생성**: 하나의 연결된 도로 영역이 여러 경계/구멍을 포함한다. 도로 경계를 그대로 중심선으로 쓰면 안 된다. 중심선·폭·교차로 처리가 필요하다.
7. **높이/지형**: 모든 건물 5m, 평면 좌표로 생성됐다. 아파트 층수와 우측 산 지형은 복원하지 않았다.
8. **저장량과 성능**: 맵 파일 약 41MB, 건물 Actor 700개다. 편집·로드·충돌 비용을 측정한 후 필요할 때 bake/청크화를 검토한다.

## 추가하면 편한 기능

- 이미지 위 두 점 클릭과 실제 거리 입력으로 축척 계산·적용.
- 원본/RGB/생성 윤곽 오버레이 및 투명도 조절.
- 적용 축척, 실제 맵 폭·높이, 미적용 변경 경고 표시.
- 마스크 크기·종횡비·크롭 정보를 자동 점검.
- 최소 면적을 ㎡, 단순화 허용 오차를 cm/m로 입력.
- 제외된 작은 영역 및 연결/분리 의심 영역 표시.
- 건물별 높이 변경과 다중 선택 높이 적용.
- 특정 영역만 재생성하면서 사용자가 수정한 건물을 유지.
- 100m 기준선과 캐릭터 크기 기준물 표시.
- 생성·저장·재로드·수치 검증을 묶은 결과 리포트.

## RGB 변환 방식과 요청문

기본 내장 image_gen 도구를 사용했다. 이미지 변환과 Unreal 작업을 분리하고, 도구 상태 확인 후 다른 프로젝트 에디터를 건드리지 않는 별도 Ter 실행으로 진행했다.

최종 요청문:

```text
Edit target: attached Naver map screenshot. Produce a semantic RGB segmentation mask for an Unreal map generator, NOT artwork. Keep EXACT same extent, orientation, aspect ratio, object positions and contours as input; requested canvas 2497x1283. Change only colors. Pure red RGB(255,0,0) for each visible individual building footprint, pure green RGB(0,255,0) for road surfaces (yellow/orange main roads and clearly identifiable white local streets), pure blue RGB(0,0,255) for ALL other land including parks, mountain, forest, water, open lots. Buildings must remain separate and precisely follow the visible light-gray individual apartment and building footprints, NOT whole apartment blocks. Exclude text, POI icons, numbers, route symbols and the magenta 100m measuring UI near lower right; reconstruct only evident continuous surrounding class there, do not invent buildings. No text, no legend, no borders, no shading, no antialias, only three solid colors. Preserve the crossing diagonal arterial road network and left apartment footprint layout. Do not expand/crop/rescale or simplify into imaginary buildings.
```

출력에는 순수 RGB 이외의 근접 색상이 존재했다. 기존 Generator가 가장 가까운 RGB 클래스로 분류하므로 그대로 사용했다. 정확한 3색 PNG가 완성됐다고 주장하지 않는다.
