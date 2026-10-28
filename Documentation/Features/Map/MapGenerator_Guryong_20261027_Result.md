# 구룡마을 지도 생성 — 2026-10-27

- 원본: `G:/Download/naver_map (2).png` (2497×1283).
- 내장 ImageGen으로 RGB 마스크 생성: `Saved/MapGeneration/Guryong_20261027_v1/Guryong_RGB_AI.png` (1750×899).
- 최종 프롬프트: `Saved/MapGeneration/Guryong_20261027_v1/imagegen_prompt.txt`.
- 맵: `/Game/Ter/Map/Generated/L_Guryong_RGB_20261027_v1`.
- 텍스처: `/Game/Ter/Map/Generated/T_Guryong_RGB_20261027_v1`.

## 축척과 방향

원본 분홍색 100m 측정선의 양 끝 원 중심을 `(2212.5, 201)`, `(2204.5, 412)` 픽셀로 읽었다. 이를 마스크 해상도로 환산해 Generator의 두 보정점으로 입력했다. 적용 축척은 `67.58844503266279 cm/px`, 전체 범위는 약 `1182.80×607.62 m`다. 전체 화면 영역이 보존됐다는 가정이며 AI 변환의 국소적인 경계 왜곡까지 보정한 값은 아니다.

이미지 오른쪽은 Generator 로컬 `-X`, 위쪽은 `+Y`다. 이전에 수정한 이미지/스플라인/건물 공통 좌표 변환을 그대로 사용했다.

## 결과 및 검증

- 건물 폴리곤 306개, 실제 건물 Actor 303개, 건물 높이 500cm.
- 도로 경계 폴리곤 20개, 전체 내부 구멍 22개.
- 좌상단 건물의 방향 검사 통과.
- 반복 생성 후 Actor 수와 위치가 동일함을 확인.
- 저장 후 Entry 맵으로 전환하고 결과 맵을 재로드해 모든 건물의 이름·위치가 동일함을 확인.
- 결과 데이터: `Saved/MapGeneration/Guryong_20261027_v1/generation_result.json`.
- 실행 로그: `Saved/MapGeneration/Guryong_20261027_v1/editor_generation.log`.
- 현재 에디터의 미저장 맵은 보존했고 자동 전환하지 않았다. 뷰포트 비교와 PIE 검증은 수행하지 않았다.

## 제한

AI 마스크는 측량 데이터가 아니며 개별 건물 경계·도로 폭에 오차가 있을 수 있다. 산 지형은 생성하지 않았고 모든 건물 높이는 동일하다. 도로는 표면 메시가 아닌 경계 Spline이다. 초기화 중 기존 `AutomationTest: Condition failed` 로그가 있었으나 생성 스크립트는 완료됐고 저장·재로드 검사를 통과했다. 전체 프로젝트 자동화 테스트가 통과했다는 의미는 아니다.
