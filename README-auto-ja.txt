# 初回起動で自動導入する版

Windows 10/11 64ビット、Steam版 Full Throttle Remastered 1.1.891868 用です。

1. ゲームを終了します。以前の日本語化を入れている場合は、既存の version.dll、fonts、localization をゲームフォルダの外へ退避します。
2. ZIPを展開し、version.dll と ftr-ja-setup フォルダを Throttle.exe と同じ場所に置きます。
3. 通常どおりゲームを起動します。初回は日本語用データを生成するため、ゲーム画面が出るまで時間がかかります。
4. ゲーム設定のテキスト言語を英語にして、字幕をオンにします。

初回起動時に full.data を読み、fonts と localization を生成します。ゲーム本体やセーブの上書きは不要です。日本語化を外す場合は、ゲームを終了して、追加した version.dll、ftr-ja-setup、生成された fonts と localization、ftr-ja-generated-v2 を取り外してください。退避したファイルがあれば戻せます。

エラー時はゲームフォルダの ftr-ja-setup-error.log を確認してください。日本語字形は同梱のBIZ UDPゴシックを使用します。ライセンスは OFL-BIZ-UDPGothic.txt と licenses フォルダにあります。
