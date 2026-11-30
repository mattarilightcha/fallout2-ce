Fallout 2 日本語CE + Unofficial Patch Updated v34
Windows用セットアップ 0.1.3

UPU日本語版0.1.0～0.1.2を更新する方へ
ゲームを終了し、このZIPを展開して Fallout2UpuSetup.exe を起動します。最初の画面で、これまで遊んでいたUPU版の fallout2-ce.exe があるフォルダを選んでください。更新が終われば、同じ実行ファイルから今のセーブを再開できます。

今回のクエスト修正
・ゲッコーのハロルドの机から「黄色のパスキー」を入手できます。原子力発電所の黄色い扉に使うと解錠できます。旧版で「黄色のリアクター・キーカード」を取った方も、更新後に街へ入り直して同じ机を調べてください。

パッチ0.1.2で修正したクエスト
・ブロークン・ヒルズで、知能2・3の主人公がビルから2日目以降も掃除の仕事を引き受けられます。すでに1日働いたセーブでも、もう一度ビルに話しかければ続きます。
・NCRで、先にゼータスキャンを受けた主人公も、マークから暗殺を頼まれたあと、昼間に教団の指導者に危険を知らせられます。

これからニューゲームを始める方へ。Steam版 Fallout 2 の購入・インストールが必要です。

1. 配布ZIPを展開して Fallout2UpuSetup.exe を起動します。
2. 最初の画面で Fallout 2 のゲームフォルダを選びます。Steamライブラリで対象ゲームを右クリックし、「管理」→「ローカルファイルを閲覧」で確認できます。master.dat と critter.dat があるフォルダです。
3. 次の画面で新しいゲームフォルダを置きたい場所を選びます。日本語CE 1.12、日本語化UI 1.01、UPU v34、日本語の追加・修正テキストをまとめて導入します。取得にはインターネット接続が必要です。
4. 作成された Fallout2-UPU-JA フォルダの fallout2-ce.exe を起動し、ニューゲームを選びます。

セーブは新しいフォルダに保存されます。従来の日本語版を続けるときは、これまで使っていたフォルダの fallout2-ce.exe を起動してください。
この版にはUPUのクエスト用スクリプトが入ります。単体エンディング修正MODの導入手順は飛ばしてください。Restoration Project Updated（RPU）にはUPUが含まれています。併用は想定していません。
ゴリスのローブの動作は50 FPSに、対象のNPCの歩行はUPU v34の歩調に合わせました。必要な画像はお持ちのゲームデータからセットアップが生成します。アロヨ、Vault 15、サンフランシスコの後日談5本の日本語字幕も修正しました。
アロヨやゲッコー、レディングの後日談で長い字幕が途中までしか出ない不具合も直しました。長い文は何回かに分けて、元の文の最後まで表示します。

セットアップは空き容量のある場所で実行してください。作成先に同名のフォルダがある場合は停止します。
オフラインで導入するには、公式配布の upu_v34.zip、fallout2-japanese-1.12.zip、fallout2-japanese-ui-1.01.zip をセットアップと同じ場所に置いてください。セットアップは3ファイルともSHA-256を照合します。
コマンドラインでは Fallout2UpuSetup.exe "元のゲームフォルダ" "新しく作るフォルダのフルパス" でも導入できます。
既存のUPU日本語版を更新するコマンドは Fallout2UpuSetup.exe --update "UPU版のゲームフォルダ" です。

UPUの開発はkillapおよびBGforgeの開発者・貢献者の皆さんによるものです。セットアップはUPUを開発元から取得します。Steamのゲームデータはご自身のインストールからコピーします。
UPU v34 https://github.com/BGforgeNet/Fallout2_Unofficial_Patch/releases/tag/v34
日本語化本体とUI https://github.com/mattarilightcha/fallout2-ce/releases/tag/ja-1.12
導入記事 https://nettoge.com/fallout2-japanese/#fallout2-upu
フォントの作者・ライセンスは新しいゲームフォルダの「ライセンス」にあります。

ソースはこのリリースのGitタグの tools/upu-v34-ja にあります。Windowsの.NET Frameworkコンパイラで System.IO.Compression.dll、System.IO.Compression.FileSystem.dll、System.Windows.Forms.dll を参照し、overlay.zip を JapaneseOverlay の名前でリソースとして埋め込んでビルドします。
