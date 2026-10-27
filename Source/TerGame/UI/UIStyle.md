# Ter UI 스타일 시스템 (Pragmata 스타일)

옵션 UI를 기준으로 만든 공용 스타일 구조입니다. 메인 메뉴, 일시정지, 시스템 설정, 세이브 슬롯, 확인 팝업이 같은 부품을 씁니다. 새 UI(HUD 패널, 인벤토리, 상점, 팝업)도 자식 클래스를 늘리지 않고 아래 부품과 스타일 에셋을 조합해 만듭니다.

## 구성 요소

| 계층 | 에셋/코드 | 역할 |
|---|---|---|
| 팔레트 | `/Game/Ter/UI/Style/MPC_UI_Global` | `Color_Primary`(흰색), `Color_Surface`(짙은 남색 0.75), `Color_Muted`(흰색 0.25), `Color_Accent_Warn`(산업용 주황), `Global_GlitchIntensity`. 머티리얼은 MPC를 직접 읽고, C++는 `TerUIPalette`로 같은 기본값을 읽습니다. |
| 마스터 머티리얼 | `/Game/Ter/UI/Style/Materials/` | `M_UI_SDF_Box`(45도 모서리, 픽셀 두께 외곽선, 채움, 호버 스윕, ㄱ자 브래킷), `M_UI_Procedural_Pattern`(도트 매트릭스, 사선, 스캔라인, 점선, 글리치 띠), `M_UI_Tech_Gauge`(분할 게이지), `M_UI_Glyph_Cross`(십자 마커). SDF 거리 계산만 작은 Custom 노드이고, 팔레트, 반전, 호버, 브래킷 합성은 일반 노드라 그래프에서 바로 고칠 수 있습니다. |
| 스타일 프리셋 | `Materials/Instances/Common/MI_UI_*`, `/Game/Ter/UI/Style/Skins/` | 역할마다 MI 하나와 `UTerUISkinStyle` 데이터 에셋 하나: `BTN_Style_CategoryTab`, `BTN_Style_OptionRow`, `BTN_Style_Action`, `BS_Panel_Main`, `BS_Panel_SubGroup`(구분선은 `MI_UI_Divider_Tech`). 스타일 에셋은 머티리얼, 콘텐츠 여백, 기존 CommonTextStyle(`CTS_Body`, `CTS_BodySmall`, `CTS_H2`, `CTS_H3`), 포커스 바, 강조 시 글자 반전 여부를 정합니다. |
| 공용 위젯 | `/Game/Ter/UI/Foundation/Components/` | `WBP_Panel_Frame`(`UTerUIPanelFrame`), `WBP_Button_Base`(`UTerUIButtonSkin`), `WBP_Option_Row_Container`(`UTerUIRowSkin`). C++는 `Plugins/TerUI/Source/TerUI/.../UI/Style/`에 있습니다. |
| 토글 | `Materials/Instances/Common/MI_UI_Toggle_Frame`, `MI_UI_Toggle_Check` | 체크박스 모양. 둘 다 `M_UI_SDF_Box` 인스턴스입니다. Frame은 채움 없는 헤어라인 상자이고, Check는 체크됐을 때 그 안에 그리는 채운 사각형입니다(`Inset`). |
| 프로젝트 설정 | Project Settings > Ter UI Style (`DefaultGame.ini`) | 팔레트 MPC, 코드가 만드는 스킨 클래스, 역할별 스타일 에셋, 토글 머티리얼. |

## 규칙

1. **로직과 그리기 분리.** 버튼과 행의 클릭, 포커스, 내비게이션 로직은 기존 `UButton`과 C++에 그대로 있습니다. 스킨은 그 안(버튼의 콘텐츠, 행의 컨테이너)에 들어가 그리기만 합니다. 스킨은 감싼 버튼의 브러시를 지우고 항상 버튼 전체를 채웁니다.
2. **입력 통합.** 마우스 호버, 키보드·패드 포커스, 눌림이 모두 `UpdateHighlightState(bool)` 하나로 모입니다(BlueprintNativeEvent). 기본 구현은 `Anim_Highlight`를 정방향 또는 역방향으로 재생합니다.
3. **반전.** 강조된 스킨은 `Color_Primary`로 채워지고, 내용(텍스트, 아이콘 틴트)은 `Color_Surface`로 바뀝니다. 강조된 행 안의 위젯은 행의 반전을 물려받습니다:
   - 중첩 스킨은 반전 위에서 다시 반전합니다.
   - 텍스트와 체크박스는 반전 색을 씁니다.
   - `ITerUIInvertible`(스텝 슬라이더 게이지)은 직접 다시 그립니다.

   액션 스타일은 반전하지 않습니다(키 힌트 아이콘 보호).
4. **역할은 데이터.** 같은 WBP에 다른 `Style` 에셋을 지정해 카테고리 탭, 옵션 행, 액션 버튼, 패널, 서브 그룹을 만듭니다. 새 역할이 필요하면 MI와 스타일 에셋을 하나씩 추가합니다.
5. **간격.** 8의 배수(여백 16/24/32, 행 높이 64, 카테고리 높이 64)를 씁니다.
6. **부모 탐색은 스킨 경계를 넘습니다.** 행 내용은 행 스킨의 NamedSlot 안에 있어서 `GetParent()`가 스킨 내부 루트에서 끊깁니다. 가시성처럼 바깥 트리까지 올라가야 하는 검사는 루트에서 `GetTypedOuter<UUserWidget>()`(스킨)으로 이어서 올라가야 합니다(예: 옵션의 `IsEffectivelyVisible`).

## 토글 (체크박스)

옵션의 체크박스(수직 동기화, 시점 반전, 진동)는 `UCheckBox`와 옵션 로직을 그대로 쓰고, 그리기만 스타일 시스템이 맡습니다.

- `TerUIPalette::StyleCheckBox`가 엔진 체크박스 이미지를 토글 머티리얼로 바꿉니다.
  - 배경(`BackgroundImage`): `ToggleFrameMaterial` 헤어라인 상자. 체크 여부와 상관없이 그립니다.
  - 체크(`CheckedImage`): `ToggleCheckMaterial` 채운 사각형. 체크 해제 이미지는 그리지 않습니다.
- 브러시 크기는 각 MI의 `Size` 파라미터(기본 24×24)를 따릅니다. 모양(두께, 모서리, 안쪽 여백)은 MI에서 고칩니다.
- 체크박스마다 MID를 하나씩 만들어 두고, 행이 반전될 때는 `Invert`만 바꿉니다. 강조된 행에서는 상자와 사각형이 `Color_Surface`로 바뀝니다.
- 행 스킨 안의 체크박스는 행이 알아서 스타일을 입힙니다. 행 밖에 둔 체크박스는 코드에서 `TerUIPalette::StyleCheckBox(CheckBox)`를 한 번 부릅니다.

## UI 사운드

`UTerUISkinStyle`에 선택 항목 `HighlightSound`, `ClickSound`(`USoundBase`)가 있습니다. 비워 두면 소리가 나지 않습니다.

- `HighlightSound`: 스킨의 강조가 켜질 때(마우스 호버, 키보드·패드 포커스) 한 번 재생합니다. `UpdateHighlightState`를 BP에서 덮어써도 재생됩니다.
- `ClickSound`: 버튼 스킨(`UTerUIButtonSkin`)을 감싼 `UButton`의 `OnClicked`에서 재생합니다. 행 스킨에는 클릭 소리가 없습니다.
- 재생은 2D UI 사운드(일시정지 중에도 재생)이고, Project Settings > Ter UI Style의 `UISoundClass`(`SC_TerEffects`)를 사운드 클래스로 씌웁니다. 그래서 옵션의 효과음 음량을 따릅니다. 역할마다 다른 소리를 쓰려면 스타일 에셋마다 다르게 지정합니다. 버튼과 그 버튼을 담은 행에 둘 다 `HighlightSound`를 넣으면 두 번 울리므로 한쪽에만 지정합니다.

## 애니메이션 (타이밍 편집 위치)

모두 UMG Widget Animation입니다. 공용 WBP의 Animation 패널에서 키를 옮기면 모든 화면에 반영됩니다.

- `WBP_Button_Base` / `WBP_Option_Row_Container`
  - `Anim_Highlight`(0.1초): `HighlightAlpha`는 0 → 0.82(0.03초) → 1로 급가속 후 정지합니다. `BracketOffset`은 6 → 0px로 브래킷이 수축하며 조준합니다.
  - `Anim_Boot`(0.1초): `RenderOpacity`가 0 → 0.8 → 0.2 → 1로 바뀌는 계단식 깜빡임입니다.
- `WBP_Panel_Frame` `Anim_Intro`
  - Phase 1(0~0.05초): `Deco_Corners` 십자 마커가 깜빡이며 찍힙니다.
  - Phase 2(0.05~0.18초): `UnfoldAlpha`로 배경과 패턴이 세로로 펼쳐집니다.
  - 헤더 텍스트는 0.12초에 부팅 깜빡임을 합니다.
  - Phase 3: 프레임 안 스킨들이 위에서 아래로 `BootStartTime`(0.12초) + 순번 × `BootStagger`(0.02초)마다 `Anim_Boot`를 재생합니다. 두 값은 `WBP_Panel_Frame` Class Defaults에서 바꿉니다.
- 프레임은 나타날 때마다 인트로를 재생합니다. 생성될 때와, 숨겨졌다가 다시 보일 때(팝업)입니다.
- 옵션 카테고리를 바꾸면 그 페이지의 행만 Phase 3를 다시 재생합니다(`UTerUIPanelFrame::PlayBoot`).
- 애니메이션 키가 구동하는 값(`HighlightAlpha`, `BracketOffset`, `UnfoldAlpha`)은 setter가 머티리얼 파라미터(`HoverProgress`, `BracketOffset`)와 글자 반전에 바로 전달합니다.

## 새 UI에 적용하기

- **패널:** 배경 Border 대신 `WBP_Panel_Frame`을 놓고, 내용을 `Slot_PanelContent`에 넣습니다. 큰 창은 `BS_Panel_Main`, 내부 그룹은 `BS_Panel_SubGroup`을 씁니다.
- **버튼:** `UButton`의 콘텐츠로 `WBP_Button_Base`를 넣고 `LabelText`를 지정합니다. 아이콘이나 키 힌트 등은 `Slot_CustomContent`에 넣습니다. 코드에서 만드는 버튼은 `UTerUIButtonSkin::Wrap(Button, Style, Label)`을 씁니다.
- **목록 행:** `WBP_Option_Row_Container`의 `Slot_Controller`에 행 내용(라벨, 슬라이더, 선택 버튼, 체크박스)을 넣습니다. 코드에서는 `UTerUIRowSkin::Create` 후 `SetRowContent`를 씁니다. 경고 상태는 `SetWarning`입니다.
- **카테고리:** 현재 탭 표시는 `SetSelected(true)`입니다.
- **스크립트 작성:** UMG 애니메이션 트랙, 빈 WBP의 루트, NamedSlot 내용은 에디터 함수 라이브러리 `UTerUIAnimationAuthoring`으로 만들 수 있습니다(`SetFloatTrack`, `SetRootWidget`, `SetNamedSlotContent`). 만든 뒤에는 에디터에서 손으로 다듬습니다.

## 확인

`Ter.FrontEnd.RenderPreviews`가 `Saved/FrontEnd/Previews`에 다음 PNG를 저장합니다:
- `Components.png`: 공용 부품의 기본, 선택, 강조, 반전 상태(옵션 행에는 체크된 토글 포함)
- `Options_Screen.png`
- `MainMenu.png`, `PauseMenu.png`, `SystemMenu.png`, `SaveSlots.png`, `ConfirmDialog.png`

오프스크린 렌더러는 Slate 틱을 돌리지 않으므로, 테스트가 매 프레임 `OnPreTick`/`OnPostTick`을 발생시켜 UMG 애니메이션을 진행시킵니다.
