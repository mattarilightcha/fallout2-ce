Fallout 2 日本語CE + Unofficial Patch Updated v34
Windows用セットアップ 0.1.0

これからニューゲームを始める方へ。Steam版 Fallout 2 の購入・インストールが必要です。

1. 配布ZIPを展開して Fallout2UpuSetup.exe を起動します。
2. 最初の画面で Fallout 2 のゲームフォルダを選びます。Steamライブラリで対象ゲームを右クリックし、「管理」→「ローカルファイルを閲覧」で確認できます。master.dat と critter.dat があるフォルダです。
3. 次の画面で新しいゲームフォルダを置きたい場所を選びます。日本語CE 1.12、日本語化UI 1.01、UPU v34、日本語の追加・修正テキストをまとめて導入します。取得にはインターネット接続が必要です。
4. 作成された Fallout2-UPU-JA フォルダの fallout2-ce.exe を起動し、ニューゲームを選びます。

セーブは新しいフォルダに保存されます。従来の日本語版を続けるときは、これまで使っていたフォルダの fallout2-ce.exe を起動してください。
この版にはUPUのクエスト用スクリプトが入ります。単体エンディング修正MODの導入手順は飛ばしてください。Restoration Project Updated（RPU）にはUPUが含まれています。併用は想定していません。
ゴリスがローブを脱ぐ速度と一部のNPCの歩行速度は原作どおりです。UPUの速度変更に必要な機能を日本語CE 1.12が実装していないため、設定で無効にしています。

セットアップは空き容量のある場所で実行してください。作成先に同名のフォルダがある場合は停止します。
オフラインで導入するには、公式配布の upu_v34.zip、fallout2-japanese-1.12.zip、fallout2-japanese-ui-1.01.zip をセットアップと同じ場所に置いてください。セットアップは3ファイルともSHA-256を照合します。
コマンドラインでは Fallout2UpuSetup.exe "元のゲームフォルダ" "新しく作るフォルダのフルパス" でも導入できます。

UPUの開発はkillapおよびBGforgeの開発者・貢献者の皆さんによるものです。セットアップはUPUを開発元から取得します。Steamのゲームデータはご自身のインストールからコピーします。
UPU v34 https://github.com/BGforgeNet/Fallout2_Unofficial_Patch/releases/tag/v34
日本語化本体とUI https://github.com/mattarilightcha/fallout2-ce/releases/tag/ja-1.12
導入記事 https://nettoge.com/fallout2-japanese/#fallout2-upu
フォントの作者・ライセンスは新しいゲームフォルダの「ライセンス」にあります。

ソースはこのリリースのGitタグの tools/upu-v34-ja にあります。Windowsの.NET Frameworkコンパイラで System.IO.Compression.dll、System.IO.Compression.FileSystem.dll、System.Windows.Forms.dll を参照し、overlay.zip を JapaneseOverlay の名前でリソースとして埋め込んでビルドします。
