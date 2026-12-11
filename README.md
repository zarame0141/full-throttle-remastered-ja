# Full Throttle Remastered 日本語化パッチ

このリポジトリでは、ゲーム『Full Throttle Remastered』の Windows Steam版 1.1.891868 を日本語で遊ぶための非公式日本語化ファイルとソースコードを公開しています。本編の台詞と字幕3,030件、開発者コメンタリー520件の校正済み訳文と、日本語UIを収録しています。ゲーム本体のデータは利用者のインストール先から読み取ります。

[ゲーム紹介・導入ガイド](https://zarame0141.github.io/full-throttle-remastered-ja/) · [日本語化パッチのダウンロード](https://github.com/zarame0141/full-throttle-remastered-ja/releases/latest)

## 組み立て

Windows環境に Python 3.10以上、32ビットWindows向けの llvm-mingw（i686-w64-mingw32-clang.exe）、BIZ UDPGothic Regular のTTFを用意してください。フォントのOFLライセンスは同梱しています。

```powershell
python -m pip install -r requirements.txt
python build.py --game "C:\Games\Full Throttle Remastered" --font "C:\Fonts\BIZUDPGothic-Regular.ttf" --compiler "C:\llvm-mingw\bin\i686-w64-mingw32-clang.exe" --output "Full-Throttle-Remastered-ja.zip"
```

パスは手元の環境に合わせて変更してください。パッチZIPはゲームフォルダの外に生成します。

## 導入

ゲームを終了し、生成したZIPを展開します。展開した version.dll、ftr-unicode-mode.txt、fonts、localization を、Throttle.exe があるフォルダへコピーしてください。同名の項目がある場合は事前に控えを取ってください。Steamから起動し、ゲーム設定でテキスト言語を英語、字幕をオンにします。

元に戻すには、ゲームを終了し、追加したファイルを取り外して控えを戻します。画像に描かれた文字とクラシック表示は対象外です。組み立て時にゲームの実行ファイル、full.data、セーブデータへの書き込みは行いません。

## ソースの構成

- build.py、archive.py、fonts.py はパッチの組み立てに使います。
- ftr_unicode.c はゲーム内の日本語描画を補助するDLLのソースです。
- speech-editorial.tsv は台詞・字幕の校正原稿です。speech.json と uitext.json は配布版の表示用エンコード済み差し替えデータです。
- OFL-BIZ-UDPGothic.txt はフォント用のライセンスです。コードと訳文のライセンスは未指定です。

## 初回起動で自動導入するZIP

GitHubの Releases で、Windows 10/11 64ビット向けの初回起動用ZIPを配布します。
展開して version.dll と ftr-ja-setup を Throttle.exe のフォルダに置き、ゲームを起動します。
以前の日本語化がある場合は、先に同梱の README-auto-ja.txt の手順で退避してください。
初回に手元の full.data からフォントと翻訳データを生成します。

配布用ZIPのビルドには、上記のビルド環境と PyInstaller が必要です。

    python -m pip install PyInstaller
    python package_auto.py --compiler "C:\llvm-mingw\bin\i686-w64-mingw32-clang.exe" --font "C:\Fonts\BIZUDPGothic-Regular.ttf" --output Full-Throttle-Remastered-ja-auto-setup.zip
