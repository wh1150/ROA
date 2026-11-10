# 스겟 스캔 종료 블링크

스겟 궤도 링, 플레이어 주변 띠, 스캔 오브젝트의 아웃라인과 그 위 거리 텍스트·마커에만
종료 블링크를 적용한다. 얼굴, 월드 전체 스캔 표면, 주변 장식 패널·광선·띠는 기존 페이드를 유지한다.

`BP_SugetBot`의 Scan Component를 선택하고 `Ter > Scan > Visual > Exit`에서 설정한다.

- `Suget`: `Suget Blink Start Delay`(1.4초), `Suget Blink Duration`(0.24초),
  `Suget Blink Count`(3회). 시작 지연은 스캔 시작 기준이다.
- `Player`: `Player Dots Blink Start Delay`(1.2초), `Player Lines Blink Start Delay`(1.65초),
  `Player Blink Duration`(0.24초), `Player Blink Count`(3회). 시작 지연은 플레이어 링 생성 기준이다.
- `Object`: 기존 `Scan Exit Blink Duration`(0.24초), `Scan Exit Blink Count`(3회).
  오브젝트의 표시 수명 마지막 구간에 적용한다.

링의 시작 지연은 각각 독립적이며, 설정한 가장 늦은 점멸까지 메시 수명을 유지한다.
오브젝트 아웃라인과 거리 표시는 각 타깃의
Marker Duration 마지막 구간에서 함께 블링크한다. 정상 종료 후에는 완전히 꺼지고 다음 스캔 때 재시작한다.
스캔 불가 상태·플레이어 교체·EndPlay에 의한 강제 취소는 즉시 정리한다.

시간은 기존 게임 시간 시계를 사용하므로 월드 정지와 시간 배율 정책을 유지한다.
같은 색상의 아웃라인이 MID를 공유해도 타깃별 점멸 시각은 독립적이다.

## 코드 정리 이후

스캔 입력·완료 이벤트·BP 속성 이름과 기본값은 유지한다. 새 머테리얼이나 BP 설정 작업은 없다.
직접 편집한 `BP_SugetBot`의 값도 유지한다. 내부 함수는 월드 표면, 스겟 링, 주변 장식,
얼굴, 마커 생성·공유 스타일·점멸·해제 역할로 분리했다.
