# xops : Remastered

[English](README.md) · [한국어](README.ko.md) · **日本語** · Webサイト: <https://xops.coldlapse.dev>

フリーゲームの名作 FPS **X operations** を、今の PC 向けに手直ししたリマスター版です。ネイティブ解像度、16:9、フレームレート無制限、HD テクスチャに対応しています。

> **本プロジェクトは [OpenXOPS](https://openxops.net/) 1.080 のフォークです。**
> OpenXOPS は OpenXOPS Project / [-_-;](mikan) による X operations のオープンソース再実装で、BSD 3-Clause ライセンス（修正BSDライセンス）で公開されています。
> xops : Remastered は OpenXOPS Project および X operations の作者である team MITEI とは無関係であり、公認を受けたものでもありません。

## 主な変更点

| | X operations / OpenXOPS | xops : Remastered |
|---|---|---|
| 解像度 | 640×480 | ネイティブ解像度。640×480〜3840×2160 のプリセット（4:3, 16:9, 16:10, 21:9）とカスタム |
| 画面比 | 4:3 | 16:9 以上で広い視野。HUD とメニューは元の配置のまま拡大 |
| フレームレート | 約 33fps | 無制限または上限指定。ゲームロジックは元と同じ 33.3Hz で動き、描画のみ補間するのでゲーム速度は変わりません |
| テクスチャ | オリジナル | waifu2x で拡大したテクスチャ（`hdtex/`、任意）、異方性フィルタリング |
| マウス | カーソル座標 | Raw Input。高フレームレート時の視点のブレを解消 |
| カメラ | 固定 | 歩行時の揺れ。一人称で手に持った銃を表示（HOME キーで切り替え） |
| ゲーム中のメニュー | ESC でミッション終了 | ESC で一時停止し、オプション画面を表示。音量、言語、感度、明るさ、FPS 上限、各種切り替え |
| 死亡時 | mission failure の前に一瞬止まる | HP が 0 になった時点で即座に失敗判定。カメラが体と一緒に倒れる |
| 言語 | 日本語 | 日本語／韓国語のフォント文字セット。ゲーム中に切り替え可能 |
| 設定 | 設定ツールで `config.dat` を作成する必要あり | `config.dat` と `config-openxops.ini` を自動生成 |
| マルチプレイ | なし | 無料コミュニティサーバーでチームデスマッチ、ボット込みの 6 対 6、自動チームバランス |

## インストール

**本プロジェクトが配布するのは実行ファイル（exe）のみです。** 元のゲームデータは、各自で公式の入手先から入手してください。

1. **X operations 0.96 を入手します。** 無料です。
   - 公式サイト：<https://rucsgames.net/se/xops/>
   - Vector：<https://www.vector.co.jp/soft/win95/game/se284467.html>
2. **書き込み可能なフォルダーに展開します。** 例：`C:\Games\xops\`。`Program Files` は避けてください。
   展開したフォルダーに `data\` フォルダーがあることを確認します。
3. **[Releases](../../releases/latest) から `xopsHD.exe` をダウンロードします。**
   `data\` フォルダーと同じ場所に置きます。
4. **`xopsHD.exe` を起動します。**
   - 初回起動時に設定ファイルが自動で作られます。
   - Windows SmartScreen が表示されたら「詳細情報」を押し、「実行」を押します。
   - `d3dx9_43.dll` のエラーが出る場合は、[DirectX エンド ユーザー ランタイム](https://www.microsoft.com/ja-jp/download/details.aspx?id=35) をインストールしてください。

```
C:\Games\xops\
├─ data\              ← X operations 0.96 から
├─ xopsHD.exe         ← 本プロジェクトから
├─ config.dat             （自動生成）
└─ config-openxops.ini    （自動生成）
```

### 任意：HD テクスチャ

拡大したテクスチャはゲームデータから作るものなので、**配布していません。** GPU があれば数分で自分で生成できます。

1. [Python 3](https://www.python.org/downloads/) をインストールします。
2. [FFmpeg](https://ffmpeg.org/download.html) をインストールし、PATH に追加します。
3. [waifu2x-ncnn-vulkan](https://github.com/nihui/waifu2x-ncnn-vulkan/releases) を入手します。
4. [`tools/upscale_textures.py`](tools/upscale_textures.py) をダウンロードし、次のように実行します。

   ```
   python tools/upscale_textures.py C:\Games\xops C:\path\to\waifu2x-ncnn-vulkan.exe
   ```

`C:\Games\xops\hdtex\` に拡大版が保存され、元のファイルは変更しません。このフォルダーを削除すると元のテクスチャに戻ります。

### 韓国語テキストについて

**言語** オプションで切り替わるのは、フォントの文字セット（日本語 ↔ 韓国語）だけです。ミッションやブリーフィングの文章はゲームデータから読み込まれます。そのため韓国語で表示するには韓国語に翻訳されたデータが別途必要で、本プロジェクトには含まれていません。オリジナルの日本語データを使う場合は、言語を日本語のままにしてください。

## マルチプレイ

メインメニューの **< MULTIPLAYER (COLDLAPSE SERVER) >** をクリックし、注意書きを読んでから **CONNECT** をクリックします。

> **Coldlapse サーバーは無料・善意で運営しています。予告なく、いつでも運営を終了する場合があります。**

- **DUEL** マップのチームデスマッチ（BLUE 対 GREEN）で、常に 6 対 6 です。空き枠はボットが埋め、参加したプレイヤーがボットの枠に入ります。
- チームは自動で調整されます。両チームのプレイヤー数の差は最大 1 人なので、ボットが片方のチームに偏りません。移動が必要なプレイヤーは次に倒れたとき、または 10 秒後に移動します。
- 先に 50 キルしたチーム、または 10 分経過時にリードしているチームの勝ちです。倒れると 3 秒後に復活し、復活後 2 秒間は無敵です（射撃すると解除）。
- TAB でスコアボードを表示します。ESC でオプションと **DISCONNECT** ボタンを開きます。ゲームは止まりません。
- [Releases](../../releases/latest) の公式 `xopsHD.exe` でのみ接続できます。サーバーが exe とマップファイルの SHA-256 ハッシュを確認します。常に最新版を使ってください。
- 名前は `config.dat` のプレイヤー名を使います。サーバーのアドレスは `config-openxops.ini` の `[Multiplayer]` にある `Server` です。
- まだクライアント予測がないため、自分の移動は ping + 約 60ms 遅れて反映されます。

### サーバーを立てる

**公式リリース**の `xopsHD.exe` を `-server` オプション付きで起動します。試合の様子を表示するウィンドウが開きます（左右キーで観戦対象を切り替え）。ウィンドウを閉じるとサーバーが止まります。

```
xopsHD.exe -server
```

`-console` を付けるとゲームウィンドウなしで動きます。コンソールにログと 1 分ごとの状態が表示され、`status`、`players`、`kick <スロット>`、`restart`、`quit` コマンドが使えます。コンソールを閉じるか Ctrl+C でサーバーが正常に止まります。

```
xopsHD.exe -server -console
```

- ルーターで **UDP 27150** をこの PC へ転送し、Windows ファイアウォールで許可してください。
- 初回起動時に `xopsHD-server.ini` が作られます。ポート、目標キル数、制限時間、exe ハッシュ確認を設定できます。サーバーと同じ exe のクライアントは常に許可され、`AllowedHashes` で追加もできます。
- `xopsHD-server.log` に参加、退出、拒否、キル、試合結果が記録されます。
- 別のサーバーにつなぐには、クライアントの `config-openxops.ini` の `[Multiplayer]` で `Server = アドレス:27150` に変更します。
- ハッシュ確認は、改造版や古いクライアントがうっかり参加するのを防ぎます。改造したクライアントから公式のハッシュを送る、意図的なチーターまでは防げません。

## 設定

ほとんどの設定は、メインメニューの **OPTIONS → EXTRA OPTIONS**、またはミッション中に ESC で開く一時停止メニューで変更できます。`config-openxops.ini` を直接編集することもでき、各項目の説明はファイル内に書かれています。

| キー | 意味 |
|---|---|
| `Language` | `0` = 日本語、`1` = 韓国語 |
| `WindowSize` | `99` = ネイティブ、`10`〜`14` = 16:9 プリセット、`-1` = `CustomWidth` / `CustomHeight` |
| `MaxFPS` | `-1` = 元の 33fps、`0` = 無制限、それ以外 = 上限 |
| `VSync`, `HDTexture`, `Anisotropy`, `UIScale` | グラフィック |
| `ShowArm`, `HeadBob`, `HeadBobScale` | 一人称視点 |
| `RawMouse` | `1` = Raw Input（既定）、`0` = カーソル座標 |
| `MasterVolume` | `0.0`〜`1.0` |

解像度を変更した場合は、ゲームの再起動が必要です。

## ソースからのビルド

[llvm-mingw](https://github.com/mstorsjo/llvm-mingw/releases)（i686）でビルドします。Git Bash で次を実行すると `xopsHD.exe` が生成されます。

```
TC=/path/to/llvm-mingw/bin ./build.sh
```

リポジトリの履歴は、無改変の OpenXOPS 1.080 ソース（Shift-JIS から UTF-8 に変換）から始まります。最初のコミットと `git diff` で比較すると、すべての変更点を確認できます。

## ライセンス

- ソースコードは **BSD 3-Clause ライセンス** に従います。[LICENSE](LICENSE) を参照してください。
- オリジナルのコード：Copyright (c) 2014-2023, OpenXOPS Project / [-_-;](mikan)。
- 変更部分：Copyright (c) 2026, xops : Remastered contributors。同じライセンスに従います。
- X operations のゲームデータ（モデル、テクスチャ、サウンド、マップ）の著作権は team MITEI に帰属します（Copyright (c) 2003-2011 team MITEI. All rights reserved.）。本リポジトリには含まれておらず、このライセンスの対象でもありません。
