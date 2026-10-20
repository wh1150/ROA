# 복호화 투명도 누락 원인과 수정

UpdateGlyphBlink는 GlyphAlphas에 미복원 0.5, 복원 1.0을 계산했으나,
UCommonTextBlock인 경우 GlyphLayout을 없애고 원본을 PaintAlpha로 표시했다.
따라서 계산 결과가 실제 그리기에 반영되지 않았다. 기존 테스트도 이 우회를 정상으로 검증하고 있었다.

FSlateTextLayout::Create는 SWidget 소유자만 필요하며 STextBlock 강제 변환을 하지 않는다.
CommonTextBlock은 스타일 동기화 시 UTextBlock의 Font/Color/Margin 등을 갱신한다.
따라서 타입에 따른 무조건적인 제외를 제거하고 기존 글자별 렌더링을 재사용한다.
소유자/레이아웃 컨테이너/위젯 계층을 새로 생성하거나 재구성하지 않는다.

변경: TerTargetInfoWidget.cpp의 CommonTextBlock 예외와 미사용 include 제거.
테스트: TerTargetTextRevealTest.cpp의 스타일 사용 Common Text 회귀 검사 수정.
검사 항목은 미복원 글자 0.5, 먼저 복원된 글자 1.0, 중복 원문 숨김, 완료 후 임시 레이아웃 해제와 원문 복귀다.
전체 타겟·아머가 공유하는 경로이고 별도 BP 디자인 변경은 없다.

Common Text의 자동 스크롤/모바일 폰트 배율은 이 변경의 신규 지원 범위가 아니다.
이번 수정은 기존 복호화 글자 페인트의 타입별 누락을 제거한다.
