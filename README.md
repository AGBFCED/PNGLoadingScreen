# PNG Loading Screen 0.10.1

스카이림에서 직접 찍은 스크린샷이나 좋아하는 GIF를 로딩 화면으로 쓸 수 있는 SKSE 플러그인입니다. PNG와 GIF를 변환 없이 해상도별 폴더에 넣으면 캐릭터를 불러올 때부터 무작위로 표시합니다. 이미지마다 짧은 이야기나 플레이 팁을 붙여 보세요.

**[처음 설치하는 분용 전체 ZIP](https://github.com/AGBFCED/PNGLoadingScreen/releases/download/v0.10.1/PNGLoadingScreen-Steam-1.5.97-1.6.1170-v0.10.1.zip)** · **[기존 사용자용 DLL 업데이트 ZIP](https://github.com/AGBFCED/PNGLoadingScreen/releases/download/v0.10.1/PNGLoadingScreen-Steam-1.5.97-1.6.1170-v0.10.1-Update.zip)** · [MO2 설치 안내](#mo2-설치와-업데이트)

## 0.10.1 변경 사항

Skyrim Upscaler를 사용할 때 이미지가 로딩 끝에 잠깐만 보이는 문제를 줄이기 위해 UI가 표시되는 해상도에 맞춰 배경을 출력합니다. GIF는 첫 화면 이후 이미지 영역만 갱신합니다. 기존 INI와 XML은 그대로 사용할 수 있습니다.

## 주요 특징

- **최대 1,000개**의 PNG와 움직이는 GIF를 섞어 쓸 수 있습니다. 파일명은 `001.png`, `999.gif`, `1000.png`처럼 지정합니다.
- **기존 화면과 커스텀 화면**이 나올 확률을 조절할 수 있습니다. 기본 설정은 각각 50%입니다. 커스텀 화면만 사용할 때는 기존 3D 모델 렌더링을 줄이는 옵션도 있습니다.
- **이미지별 툴팁**을 여러 개 등록하고 표시 확률을 따로 정할 수 있습니다. 레벨과 진행도는 그대로 보이고, 툴팁은 설치한 UI의 설명 칸과 페이드 효과를 따릅니다.
- **QHD와 FHD** 폴더를 따로 관리합니다. 이미지마다 화면에 맞추거나 크기, 9방향 위치, 여백을 직접 지정할 수 있습니다.
- **SKSE Menu Framework 3**를 설치하면 게임 안에서 이미지를 미리 보고 드래그로 배치할 수 있습니다. INI 설정과 XML 이미지 편집은 별도 메뉴로 제공하며, 저장할 때 이전 설정을 백업합니다.

## 지원 환경

Windows x64 Steam용 DLL 하나가 아래 두 버전을 지원합니다. 이 플러그인 자체에는 ESP, ESL, 추가 SWF, Address Library가 필요하지 않습니다. 다른 1.6.x 버전과 GOG, VR은 지원하지 않습니다. 게임 버전에 맞는 SKSE와 선택 사항인 메뉴 프레임워크는 별도로 설치하세요.

| Steam 실행 파일 | SKSE64 | 이번 빌드에서 확인한 범위 |
| --- | --- | --- |
| 1.5.97.0 | 2.0.20 | 로컬 실행 파일의 로딩 메뉴 위치, DLL 진입점, 모의 테스트 |
| 1.6.1170.0 | 2.2.6 | 버전별 SKSE 소스 대조, DLL 진입점과 모의 메모리 구조 검사. 실제 게임 실행은 미확인 |

게임을 시작하면 해당 런타임의 로딩 메뉴 구조를 확인합니다. 일치하는 메뉴를 하나로 특정할 수 없으면 후킹을 건너뛰고 로그에 `Unexpected LoadingMenu vtable`을 남깁니다.

## MO2 설치와 업데이트

1. 게임을 종료합니다. 기존 이미지와 직접 편집한 `Tooltips.xml`은 먼저 별도 폴더에 보관하세요. 같은 이름의 XML은 병합 설치 때 덮어쓸 수 있습니다.
2. 기존 사용자라면 MO2에서 [업데이트 ZIP](https://github.com/AGBFCED/PNGLoadingScreen/releases/download/v0.10.1/PNGLoadingScreen-Steam-1.5.97-1.6.1170-v0.10.1-Update.zip)을 기존 모드에 **병합**하세요. 이 ZIP은 DLL만 갱신합니다. **교체**를 선택하면 기존 이미지, INI, XML이 사라질 수 있습니다. 기존 INI에 `TooltipRenderer=OVERLAY`가 남아 있어도 게임의 기본 설명 칸을 사용합니다. 처음 설치할 때만 [전체 ZIP](https://github.com/AGBFCED/PNGLoadingScreen/releases/download/v0.10.1/PNGLoadingScreen-Steam-1.5.97-1.6.1170-v0.10.1.zip)을 사용하세요.
3. MO2에서 모드 폴더를 열고 아래 경로에 이미지를 넣습니다. 기존 `Images\001.png`는 `Images\QHD\001.png`로 복사하세요. 루트에 남은 파일은 읽지 않습니다.
4. SKSE로 실행하고 저장 불러오기, 실내외 이동, 빠른 이동을 확인합니다. 텍스트 편집기로 INI를 바꾼 뒤에는 게임을 다시 시작하세요. 이미지와 XML은 메뉴에서 다시 읽을 수 있습니다.

| 출력 해상도 | INI 설정 | MO2 모드 폴더 기준 경로 |
| --- | --- | --- |
| QHD 2560×1440 | `Resolution=QHD` (기본값) | `SKSE\Plugins\PNGLoadingScreen\Images\QHD\` |
| FHD 1920×1080 | `Resolution=FHD` | `SKSE\Plugins\PNGLoadingScreen\Images\FHD\` |

한 번에 한 폴더만 읽습니다. DLSS 등으로 게임 내부 렌더링 해상도가 낮아져도 선택한 폴더는 유지됩니다.

- 선택한 해상도 폴더에서 **PNG와 GIF를 합쳐 최대 1,000개**까지 사용합니다. `001`부터 `999`까지는 세 자리, `1000`만 네 자리로 씁니다. 예를 들어 `001.png`, `101.gif`, `999.png`, `1000.gif`를 함께 넣을 수 있습니다. 번호는 건너뛰어도 되고 확장자 대소문자는 구분하지 않습니다. 같은 번호로 두 파일이 있으면 PNG를 우선하므로 서로 다른 번호를 권장합니다.
- `1.png`, `000.gif`, `0001.png`, `1001.png`, `풍경.gif`, 하위 폴더, BSA 내부, 확장자만 바꾼 파일은 무시합니다.
- 커스텀 화면이 선택된 로딩마다 한 파일을 무작위로 고릅니다. 여러 파일이 있으면 직전 파일과 다른 이미지를 미리 준비합니다. 다음 로딩이 준비보다 빠르면 이전 이미지를 재사용할 수 있습니다.
- GIF는 매 로딩마다 처음부터 반복 재생합니다. 원본 프레임 간격을 따르며 최소 20ms, 지연 시간이 0이면 100ms를 적용합니다. 프레임을 순차적으로 디코딩하므로 고해상도 GIF는 재생 속도가 낮아질 수 있습니다. 다음 프레임을 읽지 못하면 마지막 정상 프레임을 유지합니다.
- PNG는 한 변 16,384픽셀, 전체 33,554,432픽셀 이하를 지원합니다. GIF는 한 변 8,192픽셀, 전체 8,388,608픽셀 이하의 캔버스를 지원합니다. 투명 영역과 여백은 검은색입니다. 첫 화면을 준비할 수 있는 파일이 없으면 기본 로딩 화면을 유지합니다.

## 게임에서 설정하기

[SKSE Menu Framework 3](https://github.com/QTR-Modding/SKSE-Menu-Framework-3/blob/master/Usage.md)을 사용하면 **PNG Loading Screen** 아래에 **INI 설정**과 **XML 이미지 편집** 두 페이지가 추가됩니다. 프레임워크가 없거나 필요한 함수가 빠져 있으면 기존 DLL과 XML 방식으로 동작합니다. 프레임워크 자체는 ZIP에 포함하지 않습니다.

### INI 설정

- `PNGLoadingScreen.ini`의 활성화, 로딩 방식, 커스텀 화면 확률, 출력 해상도와 이미지 상위 폴더를 편집합니다. 이미지 폴더는 Data 기준 또는 절대 경로입니다. QHD와 FHD는 자동으로 덧붙입니다.
- **INI 저장**을 눌러야 파일에 반영됩니다. OFF와 RANDOM 사이 전환과 커스텀 화면 확률만 바꾸면 다음 로딩에 반영됩니다. 모드 활성화, ON 모드로 전환하거나 해제, 해상도 또는 폴더 변경이 포함되면 게임을 재시작하세요. 재시작 전 XML 페이지에는 기존 폴더가 표시됩니다.
- **변경 취소 / 다시 읽기**는 편집 중인 값을 버리고 디스크의 INI로 되돌립니다. 이전 파일은 `PNGLoadingScreen.ini.bak`에 백업합니다. 외부에서 파일이 바뀌면 덮어쓰지 않습니다. INI 저장은 XML이나 이미지를 변경하지 않습니다.
- RANDOM의 화면 확률이 100%이면 커스텀 배경이 매번 선택됩니다. 툴팁 확률은 XML에서 별도로 설정합니다.

### XML 이미지 편집

1. 프레임워크의 메뉴 열기 키를 사용합니다. `SKSEMenuFramework.ini`가 `ToggleKey=F2`, `ToggleMode=HOLD`이면 F2를 길게 누릅니다. 한글이 깨지면 한글을 지원하는 글꼴과 `EnableKorean=true`를 확인합니다.
2. 현재 해상도 폴더에 있는 `001`~`1000`번 파일을 자동으로 찾습니다. 목록이나 좌우 화살표로 선택하세요. 파일이 두 개 이상이면 **번호**에 숫자를 입력하고 **이동**을 눌러 해당 파일을 바로 열 수 있습니다. GIF는 미리보기에서 일시정지할 수 있습니다. 그림 영역은 INI에 지정한 출력 해상도 기준입니다. 실제 게임 레벨 UI와 툴팁 페이드는 로딩 중에만 보입니다.
3. **화면 맞춤**을 끄고 원본 대비 크기, 9방향 위치, 여백을 조절하세요. 화면이 꽉 차면 크기를 줄인 뒤 드래그하세요. 드래그는 왼쪽 위 기준의 여백으로 변환됩니다.
4. **XML 공통 확률 사용**을 해제하면 선택한 번호의 툴팁 확률을 0~100%로 바꿀 수 있습니다. 문구를 추가하거나 삭제하고 여러 줄로 편집할 수 있습니다. 새 입력란은 UTF-8 4095바이트까지 받습니다. 빈 문구는 저장에서 제외합니다.
5. **XML 저장**을 누릅니다. 편집 중 파일을 바꾸려면 먼저 저장하거나 **변경 취소**를 누릅니다. 저장한 문구와 배치는 다음 커스텀 로딩부터 적용하며 이미 다른 이미지를 준비 중이면 한 번 더 걸릴 수 있습니다. 파일을 추가하거나 XML을 외부에서 바꾸면 **다시 읽기**를 누르세요. MO2의 가상 폴더가 갱신되지 않으면 게임을 재시작하세요.

저장 시 해당 번호의 `Image` 요소만 다시 작성합니다. 그 요소 안의 사용자 주석이나 지원하지 않는 속성은 사라질 수 있습니다. 다른 번호와 바깥 주석은 유지합니다. 직전 파일은 같은 폴더의 `Tooltips.xml.bak`에 남깁니다. MO2에서는 Overwrite나 우선순위가 높은 모드 폴더에 파일이 생길 수 있습니다. XML이 깨졌거나 번호가 중복되면 저장을 막습니다. 편집 중 외부에서 수정했다면 먼저 변경 내용을 따로 보관하고 취소 후 다시 읽으세요.

## PNG와 GIF별 화면 맞춤과 위치

`SKSE\Plugins\PNGLoadingScreen\Tooltips.xml`에서 같은 번호의 **기존 Image 시작 태그**에 속성을 추가하세요. 한 번호에 한 번만 작성합니다. 편집기에서 다시 읽거나 게임을 재시작하면 적용됩니다. 툴팁 확률은 배치 설정의 영향을 받지 않습니다.

```xml
<Tooltips chance="100">
  <Image id="001" fit="ON"/>
  <Image id="002" fit="OFF" position="center" margin="40"/>
  <Image id="003" chance="50" fit="OFF" position="bottom-right"
         marginRight="80" marginBottom="180">
    <Tip>해가 지기 전에 여관을 찾아두세요.</Tip>
  </Image>
</Tooltips>
```

- `fit="ON"`이 기본값입니다. 실제 출력 영역에 맞춰 비율을 유지하며 가능한 크게 중앙에 표시합니다. 잘림과 늘어짐을 방지하며 남는 영역은 검은색입니다. 위치와 여백은 무시합니다.
- `fit="OFF"`에서 `scale="100"`은 원본 크기입니다. 1~400의 정수로 크기를 조절합니다. 예를 들어 `scale="50"`은 가로와 세로 길이를 절반으로 줄입니다. 여백을 제외한 영역보다 크면 비율을 유지해 축소합니다. 프레임이 바뀌어도 위치는 유지됩니다.
- `position`은 아래 아홉 값 중 하나입니다. 생략하면 `center`입니다. 여백을 제외한 사각형을 기준으로 배치합니다.

| 왼쪽 | 가운데 | 오른쪽 |
| --- | --- | --- |
| `top-left` 좌측 상단 | `top` 상단 | `top-right` 우측 상단 |
| `left` 좌측 | `center` 정중앙 | `right` 우측 |
| `bottom-left` 좌측 하단 | `bottom` 하단 | `bottom-right` 우측 하단 |

- `margin`은 공통 여백이고 `marginLeft`, `marginRight`, `marginTop`, `marginBottom`이 각 방향에서 우선합니다. 단위는 출력 픽셀이고 기본값은 0입니다. 0~16384의 정수로 입력하세요. 양쪽 여백 합이 너비 또는 높이 이상이면 해당 화면에서 여백 전체를 무시합니다.
- 위 예시에서 498×373 GIF의 왼쪽 위 좌표는 QHD에서 (1982, 887), FHD에서 (1342, 527)입니다. 화면 왼쪽 위가 (0, 0)입니다.
- 문구가 필요 없으면 002처럼 한 줄로 닫습니다. `chance="0"`이어도 이미지 배치는 적용됩니다. 잘못된 위치, 맞춤 값, 여백은 해당 번호만 기본 맞춤으로 처리합니다. XML 자체가 깨지면 모든 번호가 기본 배치와 게임 설명으로 돌아갑니다.

## 이미지별 하단 툴팁

MO2에서 설치한 모드의 `SKSE\Plugins\PNGLoadingScreen\Tooltips.xml`을 UTF-8로 저장하고 다시 읽거나 게임을 재시작합니다. QHD와 FHD, PNG와 GIF 모두 확장자를 제외한 번호를 공유합니다. 예를 들어 `1000.gif`에는 `<Image id="1000">`을 사용합니다. 이미지 선택 확률은 바뀌지 않습니다.

```xml
<?xml version="1.0" encoding="UTF-8"?>
<Tooltips chance="100">
  <Image id="001" chance="50">
    <Tip>눈길에는 어제 지나간 여행자의 발자국이 남아 있습니다.</Tip>
    <Tip>해가 지기 전에 여관을 찾아두세요.</Tip>
  </Image>
  <Image id="002">
    <Tip>강을 건너면 마을의 불빛이 보입니다.</Tip>
  </Image>
</Tooltips>
```

- `001`이 선택되면 50% 확률로 커스텀 문구가 나옵니다. 이때 두 문구 중 하나를 동일한 확률로 고릅니다. 나머지 50%에는 게임의 기존 설명이 나옵니다. 한 로딩 동안 추첨은 한 번만 합니다.
- `002`처럼 개별 확률을 생략하면 `Tooltips`의 공통 확률을 사용합니다. 공통 확률도 생략하면 100입니다. 설치용 예시에는 001번만 활성화되어 있습니다.
- `chance`에는 % 기호 없이 0~100의 정수를 씁니다. 0은 기본 설명만, 100은 커스텀 문구만 표시합니다. 다른 번호를 추가할 때는 별도의 `Image`를 만드세요. 한 번호에 여러 문구를 넣으려면 같은 `Image` 안에 `Tip`을 추가합니다.
- `&`는 `&amp;`, `<`는 `&lt;`로 적습니다. XML은 8MiB 이하의 일반 텍스트만 지원하며 DTD와 외부 엔티티는 허용하지 않습니다. 줄바꿈과 표시 길이는 설치된 UI에 따릅니다.
- 파일이 없거나 XML 형식이 깨지면 기본 설명을 유지합니다. 해당 번호가 없거나 문구가 비었거나 개별 확률이 범위를 벗어난 경우에도 기본 설명을 유지합니다. 이미지 표시는 계속 동작합니다.
- 바닐라와 Loading Menu Overhaul의 Nordic UI에서 확인한 메뉴 함수 `SetLoadingText`를 먼저 사용합니다. 이 함수가 없으면 지원하는 설명 칸에 문구만 씁니다. 별도의 글꼴이나 자막 배경을 그리지 않습니다. 레벨, 위치, 진행도와 로딩 아이콘은 기존 메뉴가 처리합니다.
- 다음 프레임에서 문구가 유지되는지 확인하고, 덮어쓰면 다시 적용합니다. 다음 로딩에서 같은 메뉴에 이전 커스텀 문구가 남아 있다면 보관한 원문을 복원합니다. 게임의 새 설명이 있으면 그대로 둡니다. 설명 칸이 없거나 페이드 중이면 문구가 안 보일 수 있습니다.

## 설정

`SKSE\Plugins\PNGLoadingScreen.ini`를 UTF-8로 저장하세요.

```ini
[General]
Enabled=ON
MinimizeRendering=RANDOM
CustomScreenChance=50
Resolution=QHD
ImageDirectory=SKSE\Plugins\PNGLoadingScreen\Images
```

- `Enabled=OFF`는 로딩 화면 후킹과 모델 변경을 끕니다. 메뉴 프레임워크가 있으면 설정 편집은 계속 가능합니다.
- `MinimizeRendering=RANDOM`은 이번 배포 INI의 기본값입니다. 로딩마다 `CustomScreenChance`에 따라 기존 화면과 커스텀 화면 중 하나를 고릅니다. 매번 독립적으로 추첨하므로 같은 종류가 연속으로 나올 수 있습니다. 원래 화면이 선택되면 이 DLL은 배경과 문구를 바꾸지 않고 GIF도 재생하지 않습니다. 기존 모델 참조는 전체 세션 동안 보존합니다.
- `CustomScreenChance`는 RANDOM에서만 사용하며 0~100 사이의 정수를 입력합니다. 0은 항상 기존 화면, 50은 각각 절반, 100은 항상 커스텀 화면입니다.
- `MinimizeRendering=ON`은 항상 커스텀 화면을 표시하고 메모리에서 로딩 레코드의 3D 모델 참조를 해제합니다. `OFF`는 항상 커스텀 화면을 표시하되 모델 처리를 유지합니다. 구버전 INI의 ON/OFF 값도 그대로 지원합니다.
- 커스텀 화면에서만 XML 확률로 툴팁을 따로 추첨합니다. 예를 들어 화면 확률이 50%이고 모든 이미지의 개별 문구 확률이 50%이면 전체 로딩 중 커스텀 문구가 뽑힐 확률은 25%입니다. 커스텀 화면에서 항상 해당 문구를 보려면 각 `Image`에 `chance="100"`을 지정하세요. 원래 화면에는 이 XML이 적용되지 않습니다.
- 커스텀 배경은 네이티브 로딩 메뉴의 레벨, 진행도, 설명보다 먼저 그립니다. 게임 기본 설명의 페이드와 위치는 설치한 UI 모드의 설정을 따릅니다.
- `ImageDirectory`는 게임 Data 기준 경로나 절대 경로입니다. QHD 또는 FHD 부분은 DLL이 덧붙입니다.

## 표시 시점과 호환성

게임 시작 직후와 캐릭터를 불러오기 전에는 사용자 배경을 표시하지 않습니다. SKSE의 저장 불러오기 신호(`PreLoadGame`) 또는 새 게임 생성 신호(`NewGame`)가 오고 로딩 메뉴가 열린 동안에만 표시합니다. 이후 실내외 이동과 빠른 이동에서도 적용됩니다. 메인 메뉴로 돌아가거나 불러오기에 실패하면 다시 대기합니다. ON 모드의 모델 참조 변경은 게임 데이터 초기화 시 적용됩니다.

DLL은 스왑 체인의 Present, ResizeBuffers, FPS 제한, VSync 설정을 변경하지 않습니다.

SSE Display Tweaks에서 로딩 레코드를 모두 차단하면 게임이 표시할 설명이 없을 수 있습니다. 설명을 유지하려면 `LoadScreenFilter = false`인지 확인하세요. 실게임에서 Skyrim Upscaler, ENB, Loading Menu Overhaul의 조합에 따라 표시 결과가 달라질 수 있습니다.

로그는 `문서\My Games\Skyrim Special Edition\SKSE\PNGLoadingScreen.log`에 생성됩니다.

- RANDOM 모드의 `Screen: game`은 기존 화면, `Screen: custom`은 커스텀 화면을 뜻합니다. `roll`이 `custom chance` 이하이면 커스텀을 선택합니다. 로그의 `Tooltips.xml` 항목에서 설정을 읽은 번호 수를 확인하세요. 기록이 `Tooltip for 001.png: custom`이면 커스텀 문구가 뽑혔고 `game`이면 기본 설명을 유지합니다.
- `SetLoadingText: matching readback`은 메뉴에 전달한 문구와 다시 읽은 문자열이 일치했다는 뜻입니다. `Native tip writes`는 확인된 쓰기 횟수이고 `matching reads`는 문구가 일치한 프레임 수입니다. 실제 가시성은 게임에서 확인하세요.
- `Native hint fader`는 UI가 해당 정보를 제공할 때 숨김(`hidden`), 완전 투명(`zero alpha`), 불투명도 0 초과(`positive alpha`) 상태 변화를 기록합니다. 상위 UI나 화면 전체가 가려진 경우까지는 알 수 없습니다.
- `Image fit`은 GPU 경로의 화면 맞춤 설정과 출력 좌표, 크기입니다. `invalid image layouts`는 잘못된 배치 설정으로 기본값을 사용한 번호 수입니다.
- 버전 0.10.1, 선택한 폴더, 내부 버퍼 크기와 `Active.`를 확인합니다.
- `SKSE PreLoadGame`은 저장 불러오기 알림이고 `Loading Menu open`은 메뉴 열림 알림입니다. `Drew ... before UI`는 배경 그리기를 제출한 시점입니다. 실제 모니터에 표시된 시점까지 측정하지는 않습니다.
- 로딩 종료 시 `Background draws`에 그리기 횟수가 기록됩니다. 캐릭터를 불러오기 전이나 기존 화면이 선택된 경우에는 0이 정상입니다. `No PNG/GIF in slots 001..1000`은 선택한 폴더에 허용된 파일명이 없다는 뜻입니다.
- 일반적인 GPU 크기 조절을 사용할 수 없는 장치에서는 Windows WIC로 내부 버퍼에 맞추며 해상도 변경 후 재시작이 필요할 수 있습니다.

## 세이브 영향 점검

- DLL은 SKSE 알림을 받으며 저장 파일명과 내용을 사용하지 않습니다. SKSE 직렬화 인터페이스나 세이브 콜백도 등록하지 않습니다. 진단 로그 외에는 편집기에서 직접 저장할 때 INI 또는 XML과 해당 백업, 임시 파일을 씁니다.
- 최소화가 켜져 있으면 실행 중 메모리의 로딩 모델 참조가 바뀝니다. 저장용 변경 표시를 요청하지 않습니다. 끄면 해당 변경도 생략합니다. 모든 모드에서 로딩 메뉴 그리기 함수에 연결하므로 타 모드와의 충돌이나 실행 중 오류 가능성은 남습니다.
- 모의 저장, 삭제, 불러오기 알림 테스트에서 임시 `.ess`와 `.skse` 파일의 내용과 수정 시각이 유지됐습니다. 실제 Skyrim에서 장기 저장과 재불러오기까지 검증한 결과는 아닙니다. 첫 검증 때 기존 수동 저장은 남겨 두고 새 슬롯을 이용하는 편이 안전합니다.

## 개발용 검증

### 0.10.1 업스케일러 호환성 테스트

Steam 1.5.97에서 릴리즈 후보판으로 진행한 로딩 5회 모두 2560×1440 출력을 선택했고 출력 대상 검사에서 건너뛴 프레임은 없었습니다. 로딩 후 눈동자가 사라지는 현상과 이 플러그인의 인과관계는 확인되지 않았습니다.

- Skyrim Upscaler의 내부 해상도가 선택한 출력 해상도보다 작고 RGBA8 형식이면 로딩 메뉴에 연결된 출력 대상의 크기, 형식, 개수, 공유 속성과 뷰포트를 검사합니다. 조건을 충족하는 화면이 없으면 그 프레임을 건너뛰고 다음 프레임에 다시 확인합니다. 내부 버퍼에 뒤늦게 그리지 않습니다.
- 이 경로에서는 Windows WIC가 이미지를 배치하고 DLL이 완성된 배경을 UI보다 먼저 복사합니다. GIF는 첫 화면 이후 이미지 영역만 갱신합니다. 다른 환경에서는 스왑 체인의 백버퍼를 사용합니다.
- 로그에서 `0.10.1`, `UI-copy accepted`, `UI-copy skipped frames`와 `Background draws`를 확인하세요. 출력 대상이 계속 거부되면 커스텀 배경이 보이지 않을 수 있습니다. 그리기 기록만으로 실제 표시 여부를 판단할 수 없습니다.
- `.\build\Tests.exe proxy`는 1706×960 내부 버퍼와 2560×1440 출력에서 연속 로딩 8회, 첫 프레임, GIF 부분 갱신, 잘못된 대상 건너뛰기와 재시도를 검사합니다. 게임에서는 동일한 저장으로 캐릭터 불러오기와 실내외 이동을 반복해 로딩 이미지와 로딩 후 눈동자를 각각 확인하세요.

### 빌드 및 테스트

Visual Studio 2022 C++ 데스크톱 개발 도구, Windows SDK의 fxc.exe, Windows tar.exe가 필요합니다. 프로젝트 루트에서 `.\build.cmd`를 실행하면 셰이더와 DLL을 빌드하고 ON, OFF, RANDOM 테스트를 통과한 후 전체 ZIP과 업데이트 ZIP을 만듭니다. `.\build.cmd compile`은 빌드만 합니다.

테스트는 모의 메뉴를 통한 파일 선택, PNG·GIF 미리보기와 설정 저장, 외부 변경 감지와 백업 복원용 파일 확인, 한국어 XML 읽기, 0/50/100% 확률 추첨, 모의 Scaleform 텍스트 표시와 복원, 설명 칸 지연 생성과 연속 로딩, GIF 9방향 배치 및 여백의 GPU·WIC 픽셀 일치, 캐릭터 로드 전후 표시, 실패 및 메인 메뉴 복귀, GIF 프레임 합성과 재생, DLL 버전, 1,000개 파일의 정렬과 XML 저장, 번호 이동, 무작위 선택 시 연속 중복 방지, Direct3D 11 WARP 버퍼의 PNG와 모의 UI 그리기 순서, 1706×960 내부 버퍼와 QHD 출력, FHD, 렌더링 상태 복구, 크기 변경을 확인합니다. `.\build\Tests.exe image "파일 경로"`로 QHD PNG의 GPU 출력과 직접 복사 경로를 검사할 수 있습니다. 명령 끝에 `Tooltips.xml` 경로를 추가하면 선택한 PNG 또는 GIF 번호에 등록된 모든 문구를 QHD 모의 메뉴에서 검사합니다. 실제 게임에서의 UI와 로딩 시점은 별도 확인이 필요합니다. [GFxMovie 변수 접근 방식](https://ng.commonlib.dev/GFxMovie_8h_source.html)과 로컬 SKSE의 ScaleformValue.h를 참고했습니다.

실행 파일의 로딩 메뉴 위치를 읽기 전용으로 확인하려면 `.\build\Tests.exe runtime "SkyrimSE.exe 경로"`를 사용합니다. 이 검사는 게임을 실행하지 않습니다.

게임 구조는 로컬 SKSE64 2.0.20 헤더와 Skyrim SE 1.5.97 실행 파일, [SKSE 2.2.6 런타임 정의](https://github.com/ianpatt/skse64/blob/v2.2.6/skse64_common/skse_version.h), [플러그인 API](https://github.com/ianpatt/skse64/blob/v2.2.6/skse64/PluginAPI.h), [메뉴](https://github.com/ianpatt/skse64/blob/v2.2.6/skse64/GameMenus.h), [RTTI](https://github.com/ianpatt/skse64/blob/v2.2.6/skse64/GameRTTI.inl), [렌더러](https://github.com/ianpatt/skse64/blob/v2.2.6/skse64/NiRenderer.cpp), [Scaleform](https://github.com/ianpatt/skse64/blob/v2.2.6/skse64/ScaleformValue.h)을 참고했습니다. [IMenu](https://ng.commonlib.dev/IMenu_8h_source.html), [TESLoadScreen](https://ng.commonlib.dev/TESLoadScreen_8h_source.html), [Renderer](https://ng.commonlib.dev/Renderer_8h_source.html), [SSE Display Tweaks 렌더링 코드](https://github.com/SlavicPotato/SSEDisplayTweaks/blob/master/SSETweaks/render.cpp)를 참고했습니다. [SKSE 저장 및 로드 알림](https://github.com/ianpatt/skse64/blob/master/skse64/Hooks_SaveLoad.cpp)과 [WIC GIF 메타데이터](https://learn.microsoft.com/en-us/windows/win32/wic/-wic-native-image-format-metadata-queries)도 확인했습니다.
