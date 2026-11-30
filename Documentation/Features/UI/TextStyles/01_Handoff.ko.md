# FrontEnd 및 HUD 텍스트 스타일

기준 develop / 0670cb9cc · 2026-11-29 21:01 KST · 미커밋 변경 포함

/Game/Ter/UI/Style/Fonts 아래 Dialog, Inventory, LetterBox, Menu, HUD, DeathScreen, Common 폴더에서 해당 화면 용도의 CommonTextStyle을 선택한다. 이름 규칙은 CTS_용도_크기다. CTS_SocketInfo_Normal, CTS_ModuleInfo_Small, CTS_MenuFooter_Normal처럼 실제 쓰이는 역할을 적는다.

기존 폰트 페이스와 크기를 유지했다. 사망·재부팅 동적 로그는 WBP 클래스 기본값, 사망·가이드의 키 힌트는 각 인스턴스 Label Text Style을 수정한다. 확인할 때 옵션·인벤토리·자막 화면의 한글과 숫자, 사망 로그와 리스폰 힌트를 살펴본다.

## 분류 간 부모 스타일

기준 develop / 0670cb9cc · 2026-11-29 21:04 KST · 미커밋 변경 포함

CTS 폴더가 달라도 서식이 같은 자식은 공통 부모를 편집하면 함께 바뀐다. 개별 조정은 해당 CTS의 Class Defaults를 오버라이드하거나 부모를 분리한다.

## Base, 색상, 크기 계층

기준 develop / 0670cb9cc · 2026-11-29 22:36 KST · 미커밋 변경 포함

Fonts 루트는 CTS_<사용 카테고리>Base만 보관한다. 카테고리 폴더에 색상 부모 CTS_<역할><색상>과 최종 CTS_<역할>_<크기>가 있다. 소수점은 13p5처럼 표기한다. 폰트 계열과 머티리얼은 Base, 색은 색상 부모, 크기·자간·기울기·윤곽선은 최종 스타일의 Class Defaults를 확인한다.

## 미사용 레거시 정리

기준 develop / 0670cb9cc · 2026-11-29 22:58 KST · 미커밋 변경 포함

레거시 CTS 중 참조가 없는 항목만 정리한다. 현재 쓰이는 공용 본문 2개와 패널 제목 2개는 기존 위치에서 사용한다. 백업은 Saved/TerLegacyCTSBackup에 있다.

## 수동 정리 기준을 다른 영역에 적용

기준 develop / 0670cb9cc · 2026-11-30 00:09 KST · 미커밋 변경 포함

HUD, Inventory, LetterBox, Menu의 최종 CTS 이름은 Common에서 쓰는 표시 크기와 동일하게 표기한다. 예를 들어 실제 Font.Size 18은 이름에서 24다. 지역별 부모 이름에는 서체·색상·글리치·고정폭을 드러낸다.
