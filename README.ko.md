# xops : Remastered

[English](README.md) · **한국어** · [日本語](README.ja.md) · 웹사이트: <https://xops.coldlapse.dev>

추억의 무료 FPS **X operations(엑스 오퍼레이션)** 를 요즘 PC에 맞게 다듬은 리마스터입니다. 모니터 네이티브 해상도와 16:9, 무제한 프레임, HD 텍스처를 지원합니다.

> **이 프로젝트는 [OpenXOPS](https://openxops.net/) 1.080의 포크(fork)입니다.**
> OpenXOPS는 OpenXOPS Project / [-_-;](mikan)가 만든 X operations의 오픈소스 재구현이며, BSD 3-Clause 라이선스로 배포됩니다.
> xops : Remastered는 OpenXOPS Project나 X operations 원작자인 team MITEI와 관계가 없으며, 그들의 승인을 받은 프로젝트도 아닙니다.

## 달라진 점

| | X operations / OpenXOPS | xops : Remastered |
|---|---|---|
| 해상도 | 640×480 | 네이티브 해상도. 640×480~3840×2160 프리셋(4:3, 16:9, 16:10, 21:9)과 사용자 지정 |
| 화면비 | 4:3 | 16:9 이상에서 넓은 시야. HUD와 메뉴는 원래 배치 그대로 확대 |
| 프레임 | 약 33fps | 무제한 또는 상한 지정. 게임 로직은 원본과 같은 33.3Hz로 돌고 화면만 보간하므로 게임 속도는 그대로 |
| 텍스처 | 원본 | waifu2x 업스케일 텍스처(`hdtex/`, 선택 사항)와 이방성 필터링 |
| 마우스 | 커서 좌표 | Raw Input. 고프레임에서 시점이 튀는 문제 해결 |
| 카메라 | 고정 | 걷기 흔들림. 1인칭에서 들고 있는 총 표시(HOME 키로 켜고 끔) |
| 게임 중 메뉴 | ESC를 누르면 미션 종료 | ESC를 누르면 일시정지 후 옵션 창. 음량, 언어, 감도, 밝기, FPS 상한, 각종 토글 |
| 사망 | mission failure 전에 잠깐 멈춤 | HP가 0이 되면 즉시 실패 판정. 카메라가 몸을 따라 쓰러짐 |
| 언어 | 일본어 | 일본어/한국어 폰트 문자셋. 게임 중에 전환 가능 |
| 설정 | 설정 툴로 `config.dat`를 만들어야 함 | `config.dat`와 `config-openxops.ini` 자동 생성 |
| 멀티플레이 | 없음 | 무료 커뮤니티 서버에서 팀 데스매치, 봇 포함 6대6, 자동 팀 밸런스 |

## 설치

**이 프로젝트는 실행 파일(exe)만 배포합니다.** 원본 게임 데이터는 직접 공식 경로에서 받아야 합니다.

1. **X operations 0.96을 받습니다.** 무료입니다.
   - 공식 사이트: <https://rucsgames.net/se/xops/>
   - Vector 미러: <https://www.vector.co.jp/soft/win95/game/se284467.html>
2. **쓰기 가능한 폴더에 압축을 풉니다.** 예: `C:\Games\xops\`. `Program Files` 아래는 피하세요.
   압축을 푼 폴더 안에 `data\` 폴더가 있어야 합니다.
3. **[Releases](../../releases/latest)에서 `xopsHD.exe`를 받습니다.**
   `data\` 폴더와 같은 위치에 넣습니다.
4. **`xopsHD.exe`를 실행합니다.**
   - 처음 실행할 때 설정 파일이 자동으로 만들어집니다.
   - Windows SmartScreen이 뜨면 *추가 정보*를 누른 뒤 *실행*을 누릅니다.
   - `d3dx9_43.dll` 오류가 나면 [DirectX 최종 사용자 런타임](https://www.microsoft.com/ko-kr/download/details.aspx?id=35)을 설치합니다.

```
C:\Games\xops\
├─ data\              ← X operations 0.96에서
├─ xopsHD.exe         ← 이 프로젝트에서
├─ config.dat             (자동 생성)
└─ config-openxops.ini    (자동 생성)
```

### 선택 사항: HD 텍스처

업스케일한 텍스처는 게임 데이터를 바탕으로 만든 것이라 **배포하지 않습니다.** GPU가 있으면 몇 분이면 직접 만들 수 있습니다.

1. [Python 3](https://www.python.org/downloads/)을 설치합니다.
2. [FFmpeg](https://ffmpeg.org/download.html)을 설치하고 PATH에 등록합니다.
3. [waifu2x-ncnn-vulkan](https://github.com/nihui/waifu2x-ncnn-vulkan/releases)을 받습니다.
4. [`tools/upscale_textures.py`](tools/upscale_textures.py)를 받아서 다음과 같이 실행합니다.

   ```
   python tools/upscale_textures.py C:\Games\xops C:\경로\waifu2x-ncnn-vulkan.exe
   ```

결과는 `C:\Games\xops\hdtex\`에 저장되며 원본 파일은 건드리지 않습니다. 이 폴더를 지우면 원본 텍스처로 돌아갑니다.

### 한국어 텍스트

**언어** 옵션은 폰트 문자셋(일본어 ↔ 한국어)만 바꿉니다. 미션과 브리핑 문구는 게임 데이터에서 읽어 옵니다. 그래서 한국어로 보려면 한국어로 번역된 데이터가 따로 필요하며, 이 프로젝트에는 들어 있지 않습니다. 원본 일본어 데이터를 쓴다면 언어를 일본어로 두세요.

## 멀티플레이

메인 메뉴에서 **< MULTIPLAYER (COLDLAPSE SERVER) >**를 누르고, 안내문을 읽은 뒤 **CONNECT**를 누르세요.

> **Coldlapse 서버는 무료로, 선의로 운영됩니다. 예고 없이 언제든지 운영이 중단될 수 있습니다.**

- **DUEL** 맵 팀 데스매치(BLUE 대 GREEN)이며, 항상 6대6입니다. 빈 자리는 봇이 채우고, 플레이어가 들어오면 봇 자리를 대신합니다.
- 팀은 자동으로 맞춰집니다. 양 팀 플레이어 수 차이는 최대 1명이라서 봇이 한쪽 팀에 몰리지 않습니다. 팀을 옮겨야 하는 플레이어는 다음에 죽을 때, 또는 10초 뒤에 옮겨집니다.
- 먼저 50킬을 한 팀이 이기고, 10분이 지나면 앞선 팀이 이깁니다. 죽으면 3초 뒤에 부활하고, 부활 후 2초간 무적입니다(사격하면 풀림).
- TAB으로 점수판을 봅니다. ESC는 옵션과 **DISCONNECT** 버튼을 엽니다. 게임은 멈추지 않습니다.
- [Releases](../../releases/latest)의 공식 `xopsHD.exe`로만 접속할 수 있습니다. 서버가 exe와 맵 파일의 SHA-256 해시를 확인합니다. 항상 최신 버전을 쓰세요.
- 이름은 `config.dat`의 플레이어 이름을 씁니다. 서버 주소는 `config-openxops.ini`의 `[Multiplayer]` 아래 `Server`입니다.
- 아직 클라이언트 예측이 없어서, 내 움직임이 핑 + 약 60ms만큼 늦게 반영됩니다.

### 서버 열기

**공식 릴리즈** `xopsHD.exe`를 `-server` 옵션으로 실행하세요. 경기 화면을 보여 주는 창이 열립니다(좌우 화살표로 관전 대상 변경). 창을 닫으면 서버가 꺼집니다.

```
xopsHD.exe -server
```

`-console`을 붙이면 게임 창 없이 실행됩니다. 콘솔 창에 로그와 1분마다 상태 한 줄이 표시되고, `status`, `players`, `kick <슬롯>`, `restart`, `quit` 명령을 쓸 수 있습니다. 콘솔 창을 닫거나 Ctrl+C를 누르면 서버가 정상 종료됩니다.

```
xopsHD.exe -server -console
```

- 공유기에서 **UDP 27150** 포트를 이 PC로 포워딩하고, Windows 방화벽에서 허용하세요.
- 처음 실행하면 `xopsHD-server.ini`가 만들어집니다. 포트, 목표 킬 수, 제한 시간, exe 해시 검사를 설정합니다. 서버와 같은 exe를 쓰는 클라이언트는 항상 허용되고, `AllowedHashes`로 더 추가할 수 있습니다.
- `xopsHD-server.log`에 접속, 퇴장, 거부, 킬, 경기 결과가 기록됩니다.
- 다른 서버에 접속하게 하려면 클라이언트의 `config-openxops.ini`에서 `[Multiplayer]` 아래 `Server = 주소:27150`으로 바꾸면 됩니다.
- 해시 검사는 수정되거나 오래된 클라이언트가 실수로 들어오는 것을 막습니다. 수정한 클라이언트가 공식 해시를 그대로 보내는 작정한 치터까지 막지는 못합니다.

## 설정

대부분의 설정은 메인 메뉴의 **OPTIONS → EXTRA OPTIONS**나, 미션 중 ESC를 눌러 여는 일시정지 메뉴에서 바꿀 수 있습니다. `config-openxops.ini`를 직접 고쳐도 되며, 각 항목의 설명은 파일 안에 적혀 있습니다.

| 키 | 의미 |
|---|---|
| `Language` | `0` = 일본어, `1` = 한국어 |
| `WindowSize` | `99` = 네이티브, `10`~`14` = 16:9 프리셋, `-1` = `CustomWidth` / `CustomHeight` |
| `MaxFPS` | `-1` = 원본 33fps, `0` = 무제한, 그 밖의 값 = 상한 |
| `VSync`, `HDTexture`, `Anisotropy`, `UIScale` | 그래픽 |
| `ShowArm`, `HeadBob`, `HeadBobScale` | 1인칭 시점 |
| `RawMouse` | `1` = Raw Input(기본값), `0` = 커서 좌표 |
| `MasterVolume` | `0.0` ~ `1.0` |

해상도를 바꾼 뒤에는 게임을 다시 시작해야 적용됩니다.

## 소스에서 빌드하기

[llvm-mingw](https://github.com/mstorsjo/llvm-mingw/releases)(i686)로 빌드합니다. Git Bash에서 다음을 실행하면 `xopsHD.exe`가 만들어집니다.

```
TC=/path/to/llvm-mingw/bin ./build.sh
```

저장소 히스토리는 수정하지 않은 OpenXOPS 1.080 소스(Shift-JIS를 UTF-8로 변환)에서 시작합니다. 첫 커밋과 `git diff`로 비교하면 바뀐 내용을 모두 볼 수 있습니다.

## 라이선스

- 소스 코드는 **BSD 3-Clause 라이선스**를 따릅니다. [LICENSE](LICENSE)를 참고하세요.
- 원본 코드: Copyright (c) 2014-2023, OpenXOPS Project / [-_-;](mikan).
- 수정 사항: Copyright (c) 2026, xops : Remastered contributors. 같은 라이선스를 따릅니다.
- X operations 게임 데이터(모델, 텍스처, 사운드, 맵)의 저작권은 team MITEI에 있습니다(Copyright (c) 2003-2011 team MITEI. All rights reserved.). 이 저장소에는 들어 있지 않으며, 이 라이선스의 적용 대상도 아닙니다.
