<?xml version="1.0" encoding="utf-8"?>
<!DOCTYPE TS>
<TS version="2.1" language="ja" sourcelanguage="en">
<context>
    <name>AboutDialog</name>
    <message>
        <location filename="../src/window/about_dialog.cpp" line="31"/>
        <source>About KetupaView</source>
        <translation>KetupaView について</translation>
    </message>
    <message>
        <location filename="../src/window/about_dialog.cpp" line="38"/>
        <source>KetupaView logo</source>
        <translation>KetupaView ロゴ</translation>
    </message>
    <message>
        <location filename="../src/window/about_dialog.cpp" line="53"/>
        <source>Version: %1</source>
        <translation>バージョン: %1</translation>
    </message>
    <message>
        <location filename="../src/window/about_dialog.cpp" line="57"/>
        <source>Build time: %1</source>
        <translation>ビルド日時: %1</translation>
    </message>
</context>
<context>
    <name>ArchiveErrors</name>
    <message>
        <location filename="../src/archive/zip_member_reader.cpp"/>
        <source>Archive password required</source>
        <translation>アーカイブのパスワードが必要です</translation>
    </message>
    <message>
        <location filename="../src/archive/zip_member_reader.cpp"/>
        <source>Archive password required or incorrect</source>
        <translation>アーカイブのパスワードが必要か、入力されたパスワードが正しくありません</translation>
    </message>
    <message>
        <location filename="../src/archive/zip_member_reader.cpp"/>
        <source>Unsupported ZIP encryption method</source>
        <translation>サポートされていない ZIP 暗号化方式</translation>
    </message>
    <message>
        <location filename="../src/archive/zip_member_reader.cpp"/>
        <source>Unsupported compression for encrypted ZIP member</source>
        <translation>暗号化された ZIP エントリの圧縮方式はサポートされていません</translation>
    </message>
    <message>
        <location filename="../src/archive/zip_member_reader.cpp"/>
        <source>Archive entry is not a regular file</source>
        <translation>アーカイブエントリが通常のファイルではありません</translation>
    </message>
    <message>
        <location filename="../src/archive/libarchive_file_reader.cpp" line="205"/>
        <source>Cannot initialize archive reader</source>
        <translation>アーカイブリーダーを初期化できません</translation>
    </message>
    <message>
        <location filename="../src/archive/libarchive_file_reader.cpp" line="214"/>
        <location filename="../src/archive/libarchive_file_reader.cpp" line="227"/>
        <source>Cannot open archive</source>
        <translation>アーカイブを開けません</translation>
    </message>
    <message>
        <location filename="../src/archive/libarchive_file_reader.cpp" line="221"/>
        <source>Cannot initialize archive seek callback</source>
        <translation>アーカイブのシーク処理を初期化できません</translation>
    </message>
    <message>
        <location filename="../src/archive/libarchive_backend.cpp" line="235"/>
        <location filename="../src/archive/libarchive_backend.cpp" line="336"/>
        <source>Cannot allocate archive reader</source>
        <translation>アーカイブリーダーを確保できません</translation>
    </message>
    <message>
        <location filename="../src/archive/libarchive_backend.cpp" line="199"/>
        <location filename="../src/archive/libarchive_backend.cpp" line="266"/>
        <location filename="../src/archive/libarchive_backend.cpp" line="362"/>
        <location filename="../src/archive/zip_listing_backend.cpp" line="121"/>
        <location filename="../src/archive/zip_member_reader.cpp" line="192"/>
        <source>Archive has too many entries</source>
        <translation>アーカイブの項目数が多すぎます</translation>
    </message>
    <message>
        <location filename="../src/archive/libarchive_backend.cpp" line="190"/>
        <source>Encrypted RAR entries are not supported</source>
        <translation>暗号化されたRARエントリーには対応していません</translation>
    </message>
    <message>
        <location filename="../src/archive/libarchive_backend.cpp" line="193"/>
        <source>Multi-volume RAR archives are not supported</source>
        <translation>分割ボリュームRARアーカイブには対応していません</translation>
    </message>
    <message>
        <location filename="../src/archive/libarchive_backend.cpp" line="196"/>
        <location filename="../src/archive/libarchive_backend.cpp" line="201"/>
        <source>Could not validate RAR5 archive metadata</source>
        <translation>RAR5アーカイブのメタデータを検証できませんでした</translation>
    </message>
    <message>
        <location filename="../src/archive/libarchive_backend.cpp" line="275"/>
        <location filename="../src/archive/zip_listing_backend.cpp" line="163"/>
        <source>Archive has too many image entries</source>
        <translation>アーカイブ内の画像が多すぎます</translation>
    </message>
    <message>
        <location filename="../src/archive/libarchive_backend.cpp" line="288"/>
        <source>Cannot read archive listing</source>
        <translation>アーカイブの一覧を読み取れません</translation>
    </message>
    <message>
        <location filename="../src/archive/libarchive_backend.cpp" line="298"/>
        <source>Archive listing failed</source>
        <translation>アーカイブの一覧取得に失敗しました</translation>
    </message>
    <message>
        <location filename="../src/archive/libarchive_backend.cpp" line="323"/>
        <location filename="../src/archive/zip_member_reader.cpp" line="130"/>
        <source>Invalid archive entry size limit</source>
        <translation>アーカイブ項目のサイズ上限が無効です</translation>
    </message>
    <message>
        <location filename="../src/archive/libarchive_backend.cpp" line="368"/>
        <source>Cannot scan archive</source>
        <translation>アーカイブをスキャンできません</translation>
    </message>
    <message>
        <location filename="../src/archive/libarchive_backend.cpp" line="374"/>
        <location filename="../src/archive/zip_member_reader.cpp" line="242"/>
        <source>Archive entry is encrypted or not a regular file</source>
        <translation>アーカイブ項目が暗号化されているか、通常のファイルではありません</translation>
    </message>
    <message>
        <location filename="../src/archive/libarchive_backend.cpp" line="385"/>
        <location filename="../src/archive/zip_member_reader.cpp" line="301"/>
        <source>Archive image exceeds the configured size limit</source>
        <translation>アーカイブ内の画像が設定されたサイズ上限を超えています</translation>
    </message>
    <message>
        <location filename="../src/archive/libarchive_backend.cpp" line="411"/>
        <source>Archive entry read failed</source>
        <translation>アーカイブ項目の読み取りに失敗しました</translation>
    </message>
    <message>
        <location filename="../src/archive/libarchive_backend.cpp" line="416"/>
        <location filename="../src/archive/zip_member_reader.cpp" line="355"/>
        <source>Decompressed archive image exceeds the size limit</source>
        <translation>展開後のアーカイブ画像がサイズ上限を超えています</translation>
    </message>
    <message>
        <location filename="../src/archive/libarchive_backend.cpp" line="427"/>
        <source>Image entry not found</source>
        <translation>画像項目が見つかりません</translation>
    </message>
    <message>
        <location filename="../src/archive/libarchive_backend.cpp" line="429"/>
        <source>Archive scan failed</source>
        <translation>アーカイブのスキャンに失敗しました</translation>
    </message>
    <message>
        <location filename="../src/archive/zip_listing_backend.cpp" line="109"/>
        <location filename="../src/archive/zip_member_reader.cpp" line="175"/>
        <source>Cannot open ZIP archive</source>
        <translation>ZIP アーカイブを開けません</translation>
    </message>
    <message>
        <location filename="../src/archive/zip_listing_backend.cpp" line="117"/>
        <location filename="../src/archive/zip_member_reader.cpp" line="186"/>
        <source>Cannot read ZIP directory</source>
        <translation>ZIP ディレクトリを読み取れません</translation>
    </message>
    <message>
        <location filename="../src/archive/zip_listing_backend.cpp" line="141"/>
        <source>Cannot read ZIP listing</source>
        <translation>ZIP の一覧を読み取れません</translation>
    </message>
    <message>
        <location filename="../src/archive/zip_listing_backend.cpp" line="155"/>
        <source>Cannot read ZIP entry attributes</source>
        <translation>ZIP 項目の属性を読み取れません</translation>
    </message>
    <message>
        <location filename="../src/archive/zip_member_reader.cpp" line="143"/>
        <source>Archive changed since its ZIP member was listed</source>
        <translation>ZIP 項目の一覧取得後にアーカイブが変更されました</translation>
    </message>
    <message>
        <location filename="../src/archive/zip_member_reader.cpp" line="147"/>
        <source>ZIP member index is unavailable</source>
        <translation>ZIP 項目のインデックスを利用できません</translation>
    </message>
    <message>
        <location filename="../src/archive/zip_member_reader.cpp" line="153"/>
        <source>Invalid archive image path</source>
        <translation>アーカイブ画像のパスが無効です</translation>
    </message>
    <message>
        <location filename="../src/archive/zip_member_reader.cpp" line="199"/>
        <source>ZIP member index is out of range</source>
        <translation>ZIP 項目のインデックスが範囲外です</translation>
    </message>
    <message>
        <location filename="../src/archive/zip_member_reader.cpp" line="210"/>
        <source>Cannot read ZIP member metadata</source>
        <translation>ZIP 項目のメタデータを読み取れません</translation>
    </message>
    <message>
        <location filename="../src/archive/zip_member_reader.cpp" line="217"/>
        <source>ZIP member no longer matches its listed identity</source>
        <translation>ZIP 項目が一覧取得時の識別情報と一致しなくなりました</translation>
    </message>
    <message>
        <location filename="../src/archive/zip_member_reader.cpp" line="232"/>
        <source>ZIP member metadata no longer matches its listing</source>
        <translation>ZIP 項目のメタデータが一覧と一致しなくなりました</translation>
    </message>
    <message>
        <location filename="../src/archive/zip_member_reader.cpp" line="244"/>
        <source>Cannot read ZIP member attributes</source>
        <translation>ZIP 項目の属性を読み取れません</translation>
    </message>
    <message>
        <location filename="../src/archive/zip_member_reader.cpp" line="255"/>
        <source>Cannot determine ZIP member compression method</source>
        <translation>ZIP 項目の圧縮方式を判定できません</translation>
    </message>
    <message>
        <location filename="../src/archive/zip_member_reader.cpp" line="294"/>
        <source>Unsupported ZIP compression with ambiguous member identity</source>
        <translation>ZIP の圧縮方式は未対応で、項目を一意に識別できません</translation>
    </message>
    <message>
        <location filename="../src/archive/zip_member_reader.cpp" line="295"/>
        <source>Unsupported ZIP compression method</source>
        <translation>未対応の ZIP 圧縮方式です</translation>
    </message>
    <message>
        <location filename="../src/archive/zip_member_reader.cpp" line="323"/>
        <source>Cannot open ZIP image member</source>
        <translation>ZIP の画像項目を開けません</translation>
    </message>
    <message>
        <location filename="../src/archive/zip_member_reader.cpp" line="356"/>
        <source>Archive image exceeds the supported buffer size</source>
        <translation>アーカイブ画像が対応するバッファーサイズを超えています</translation>
    </message>
    <message>
        <location filename="../src/archive/zip_member_reader.cpp" line="367"/>
        <source>ZIP member integrity check failed</source>
        <translation>ZIP 項目の整合性チェックに失敗しました</translation>
    </message>
    <message>
        <location filename="../src/archive/zip_member_reader.cpp" line="375"/>
        <source>ZIP member size does not match its declared length</source>
        <translation>ZIP 項目のサイズが宣言された長さと一致しません</translation>
    </message>
    <message>
        <location filename="../src/image/image_loading_controller.cpp" line="297"/>
        <source>Archive changed while its contents were being listed</source>
        <translation>内容の一覧取得中にアーカイブが変更されました</translation>
    </message>
</context>
<context>
    <name>CommandLine</name>
    <message>
        <location filename="../src/main.cpp" line="51"/>
        <source>%1 requires a value.</source>
        <translation>%1 には値が必要です。</translation>
    </message>
    <message>
        <location filename="../src/main.cpp" line="79"/>
        <source>KetupaView manual navigation diagnostics (opt-in):
  ketupaview --perf-log &lt;absolute-local-jsonl-path&gt; [--perf-scenario &lt;label&gt;] [source]
  --perf-log creates a new file and refuses to overwrite an existing file.
  Choose a local destination yourself; source paths and names are not logged.
  --perf-scenario accepts 1-48 ASCII letters, digits, &apos;_&apos; or &apos;-&apos;.
  Qt canvas paint is measured; native compositor presentation is unmeasured.</source>
        <translation>KetupaView 手動ナビゲーション診断（オプトイン）:
  ketupaview --perf-log &lt;absolute-local-jsonl-path&gt; [--perf-scenario &lt;label&gt;] [source]
  --perf-log は新しいファイルを作成し、既存ファイルを上書きしません。
  保存先はローカルで指定してください。入力元のパスや名前は記録されません。
  --perf-scenario には ASCII 英数字、&apos;_&apos;、&apos;-&apos; を 1～48 文字指定できます。
  Qt のキャンバス描画を計測します。ネイティブコンポジターの表示は計測しません。</translation>
    </message>
    <message>
        <location filename="../src/main.cpp" line="89"/>
        <source>KetupaView performance logging</source>
        <translation>KetupaView のパフォーマンス記録</translation>
    </message>
    <message>
        <location filename="../src/main.cpp" line="100"/>
        <source>KetupaView could not start</source>
        <translation>KetupaView を起動できませんでした</translation>
    </message>
    <message>
        <location filename="../src/main.cpp" line="108"/>
        <source>--perf-log requires a non-empty absolute file path.</source>
        <translation>--perf-log には空でない絶対パスが必要です。</translation>
    </message>
    <message>
        <location filename="../src/main.cpp" line="113"/>
        <location filename="../src/main.cpp" line="277"/>
        <source>--perf-scenario must be 1-48 ASCII letters, digits, &apos;_&apos; or &apos;-&apos;.</source>
        <translation>--perf-scenario は ASCII 英数字、&apos;_&apos;、&apos;-&apos; の 1～48 文字で指定してください。</translation>
    </message>
    <message>
        <location filename="../src/main.cpp" line="177"/>
        <source>KetupaView image viewer with optional private navigation timing logs.</source>
        <translation>KetupaView 画像ビューアー（ナビゲーション時間の非公開ログ機能付き）。</translation>
    </message>
    <message>
        <location filename="../src/main.cpp" line="181"/>
        <source>Record an opt-in JSONL navigation trace to a new, explicitly selected local file.</source>
        <translation>任意で JSONL 形式のナビゲーショントレースを新規のローカルファイルに記録します。</translation>
    </message>
    <message>
        <location filename="../src/main.cpp" line="187"/>
        <source>Attach a sanitized scenario label to the trace.</source>
        <translation>サニタイズしたシナリオラベルをトレースに付加します。</translation>
    </message>
    <message>
        <location filename="../src/main.cpp" line="191"/>
        <source>Show privacy and usage information for performance logging.</source>
        <translation>パフォーマンス記録のプライバシーと使用方法を表示します。</translation>
    </message>
    <message>
        <location filename="../src/main.cpp" line="205"/>
        <source>Optional image, folder, or archive paths; only the first is opened.</source>
        <translation>画像、フォルダー、またはアーカイブのパスを指定できます。開くのは最初のパスのみです。</translation>
    </message>
    <message>
        <location filename="../src/main.cpp" line="222"/>
        <location filename="../src/main.cpp" line="272"/>
        <source>--perf-scenario requires --perf-log.</source>
        <translation>--perf-scenario を使うには --perf-log も必要です。</translation>
    </message>
    <message>
        <location filename="../src/main.cpp" line="195"/>
        <source>Open a zero-based image index from the archive source.</source>
        <translation>アーカイブ内の0始まりの画像インデックスを開きます。</translation>
    </message>
    <message>
        <location filename="../src/main.cpp" line="200"/>
        <source>Open this exact image member from the archive source.</source>
        <translation>アーカイブ内の指定した画像ファイルを開きます。</translation>
    </message>
    <message>
        <location filename="../src/main.cpp" line="233"/>
        <source>Use either --archive-index or --archive-entry, not both.</source>
        <translation>--archive-index または --archive-entry のどちらか一方を指定してください。</translation>
    </message>
    <message>
        <location filename="../src/main.cpp" line="239"/>
        <source>Archive image options require an archive source path.</source>
        <translation>アーカイブ画像オプションにはアーカイブのパスが必要です。</translation>
    </message>
    <message>
        <location filename="../src/main.cpp" line="248"/>
        <source>--archive-index requires a non-negative integer.</source>
        <translation>--archive-index には0以上の整数が必要です。</translation>
    </message>
    <message>
        <location filename="../src/main.cpp" line="257"/>
        <source>--archive-entry requires a non-empty member path.</source>
        <translation>--archive-entry には空でないメンバーのパスが必要です。</translation>
    </message>
</context>
<context>
    <name>ImageCanvas</name>
    <message>
        <location filename="../src/image/image_canvas.cpp" line="26"/>
        <source>Open an image to begin</source>
        <translation>開始するには画像を開いてください</translation>
    </message>
</context>
<context>
    <name>ImageDecoder</name>
    <message>
        <location filename="../src/image/image_decoder.cpp"/>
        <source>Image decoding was cancelled</source>
        <translation>画像のデコードがキャンセルされました</translation>
    </message>
    <message>
        <location filename="../src/image/image_decoder.cpp" line="81"/>
        <source>Archive changed since its images were listed</source>
        <translation>画像の一覧作成後にアーカイブが変更されました</translation>
    </message>
    <message>
        <location filename="../src/image/image_decoder.cpp" line="97"/>
        <source>Archive changed while an image was being read</source>
        <translation>画像の読み取り中にアーカイブが変更されました</translation>
    </message>
    <message>
        <location filename="../src/image/image_decoder.cpp" line="113"/>
        <source>Invalid WebP image</source>
        <translation>WebP 画像が無効です</translation>
    </message>
    <message>
        <location filename="../src/image/image_decoder.cpp" line="125"/>
        <source>Cannot initialize WebP animation decoder</source>
        <translation>WebP アニメーションデコーダーを初期化できません</translation>
    </message>
    <message>
        <location filename="../src/image/image_decoder.cpp" line="131"/>
        <source>Cannot decode WebP animation</source>
        <translation>WebP アニメーションをデコードできません</translation>
    </message>
    <message>
        <location filename="../src/image/image_decoder.cpp" line="152"/>
        <source>Cannot decode WebP animation frame</source>
        <translation>WebP アニメーションのフレームをデコードできません</translation>
    </message>
    <message>
        <location filename="../src/image/image_decoder.cpp" line="164"/>
        <location filename="../src/image/image_decoder.cpp" line="170"/>
        <source>Cannot decode WebP image</source>
        <translation>WebP 画像をデコードできません</translation>
    </message>
    <message>
        <location filename="../src/image/image_decoder.cpp" line="261"/>
        <source>Archive WebP entry is empty</source>
        <translation>アーカイブ内の WebP 項目が空です</translation>
    </message>
    <message>
        <location filename="../src/image/image_decoder.cpp" line="298"/>
        <source>Archive image entry is empty</source>
        <translation>アーカイブ内の画像項目が空です</translation>
    </message>
</context>
<context>
    <name>ImageLoadingController</name>
    <message>
        <location filename="../src/image/image_loading_controller.cpp" line="198"/>
        <source>Image source changed while loading</source>
        <translation>読み込み中に画像の入力元が変更されました</translation>
    </message>
</context>
<context>
    <name>ImageNavigation</name>
    <message>
        <location filename="../src/image/image_source_catalog.cpp" line="52"/>
        <source>The parent folder is unavailable.</source>
        <translation>親フォルダーを利用できません。</translation>
    </message>
    <message>
        <location filename="../src/image/image_source_catalog.cpp" line="56"/>
        <source>The parent folder cannot be read.</source>
        <translation>親フォルダーを読み取れません。</translation>
    </message>
</context>
<context>
    <name>MainWindow</name>
    <message>
        <location filename="../src/window/viewer_text.cpp"/>
        <source>Loading image…</source>
        <translation>画像を読み込み中…</translation>
    </message>
    <message>
        <location filename="../src/main_window.cpp"/>
        <source>Archive password entry cancelled</source>
        <translation>アーカイブのパスワード入力をキャンセルしました</translation>
    </message>
    <message>
        <location filename="../src/window/window_chrome.cpp" line="112"/>
        <location filename="../src/window/window_chrome.cpp" line="314"/>
        <source>Enter fullscreen</source>
        <translation>全画面表示にする</translation>
    </message>
    <message>
        <location filename="../src/window/window_chrome.cpp" line="119"/>
        <location filename="../src/window/window_chrome.cpp" line="311"/>
        <source>Maximize</source>
        <translation>最大化</translation>
    </message>
    <message>
        <location filename="../src/window/window_chrome.cpp" line="126"/>
        <location filename="../src/window/window_chrome.cpp" line="253"/>
        <source>Minimize</source>
        <translation>最小化</translation>
    </message>
    <message>
        <location filename="../src/window/window_chrome.cpp" line="130"/>
        <location filename="../src/window/window_chrome.cpp" line="254"/>
        <location filename="../src/window/viewer_actions.cpp" line="207"/>
        <location filename="../src/window/viewer_context_menu.cpp" line="127"/>
        <source>Close</source>
        <translation>閉じる</translation>
    </message>
    <message>
        <location filename="../src/window/window_chrome.cpp" line="311"/>
        <source>Restore</source>
        <translation>元に戻す</translation>
    </message>
    <message>
        <location filename="../src/window/window_chrome.cpp" line="313"/>
        <location filename="../src/window/viewer_actions.cpp" line="297"/>
        <source>Leave fullscreen</source>
        <translation>全画面表示を終了</translation>
    </message>
    <message>
        <location filename="../src/window/viewer_actions.cpp" line="98"/>
        <location filename="../src/window/viewer_actions.cpp" line="309"/>
        <source>Show the image filename, file size, modification date, and image type.</source>
        <translation>画像のファイル名、サイズ、更新日時、種類を表示します。</translation>
    </message>
    <message>
        <location filename="../src/window/viewer_actions.cpp" line="103"/>
        <location filename="../src/window/viewer_actions.cpp" line="321"/>
        <source>When unchecked, move the pointer over the top title/menu area to reveal the menu bar and any auto-hidden title or status bars.</source>
        <translation>オフの場合、ウィンドウ上部のタイトルバーまたはメニューバーの位置にポインターを移動すると、メニューバーと自動的に隠されたタイトルバーやステータスバーが表示されます。</translation>
    </message>
    <message numerus="yes">
        <location filename="../src/window/viewer_actions.cpp" line="110"/>
        <location filename="../src/window/viewer_actions.cpp" line="135"/>
        <source>%n second(s)</source>
        <translation>
            <numerusform>%n 秒</numerusform>
        </translation>
    </message>
    <message>
        <location filename="../src/window/viewer_actions.cpp" line="118"/>
        <source>&amp;Slideshow</source>
        <translation>スライドショー(&amp;S)</translation>
    </message>
    <message>
        <location filename="../src/window/viewer_actions.cpp" line="124"/>
        <source>Stop Slideshow</source>
        <translation>スライドショーを停止</translation>
    </message>
    <message>
        <location filename="../src/window/viewer_actions.cpp" line="158"/>
        <source>Repeat</source>
        <translation>繰り返す</translation>
    </message>
    <message>
        <location filename="../src/window/viewer_actions.cpp" line="165"/>
        <source>Random</source>
        <translation>ランダム</translation>
    </message>
    <message>
        <location filename="../src/window/viewer_actions.cpp" line="189"/>
        <source>&amp;File</source>
        <translation>ファイル(&amp;F)</translation>
    </message>
    <message>
        <location filename="../src/window/viewer_actions.cpp" line="191"/>
        <source>&amp;Open…</source>
        <translation>開く(&amp;O)…</translation>
    </message>
    <message>
        <location filename="../src/window/viewer_actions.cpp" line="197"/>
        <location filename="../src/window/viewer_context_menu.cpp" line="111"/>
        <source>Open folder…</source>
        <translation>フォルダーを開く…</translation>
    </message>
    <message>
        <location filename="../src/window/viewer_actions.cpp" line="212"/>
        <location filename="../src/window/viewer_context_menu.cpp" line="241"/>
        <source>Delete current file…</source>
        <translation>現在のファイルを削除…</translation>
    </message>
    <message>
        <location filename="../src/window/viewer_actions.cpp" line="217"/>
        <source>Preferences…</source>
        <translation>設定…</translation>
    </message>
    <message>
        <location filename="../src/window/viewer_actions.cpp" line="222"/>
        <location filename="../src/window/viewer_context_menu.cpp" line="259"/>
        <source>Exit</source>
        <translation>終了</translation>
    </message>
    <message>
        <location filename="../src/window/viewer_actions.cpp" line="232"/>
        <source>&amp;Navigate</source>
        <translation>移動(&amp;N)</translation>
    </message>
    <message>
        <location filename="../src/window/viewer_actions.cpp" line="235"/>
        <source>Previous image/page</source>
        <translation>前の画像／ページ</translation>
    </message>
    <message>
        <location filename="../src/window/viewer_actions.cpp" line="240"/>
        <source>Next image/page</source>
        <translation>次の画像／ページ</translation>
    </message>
    <message>
        <location filename="../src/window/viewer_actions.cpp" line="246"/>
        <location filename="../src/window/viewer_context_menu.cpp" line="149"/>
        <source>Previous folder/archive</source>
        <translation>前のフォルダー／アーカイブ</translation>
    </message>
    <message>
        <location filename="../src/window/viewer_actions.cpp" line="251"/>
        <location filename="../src/window/viewer_context_menu.cpp" line="155"/>
        <source>Next folder/archive</source>
        <translation>次のフォルダー／アーカイブ</translation>
    </message>
    <message>
        <location filename="../src/window/viewer_actions.cpp" line="259"/>
        <source>&amp;View</source>
        <translation>表示(&amp;V)</translation>
    </message>
    <message>
        <location filename="../src/window/viewer_actions.cpp" line="269"/>
        <location filename="../src/window/viewer_context_menu.cpp" line="191"/>
        <source>Fit to window</source>
        <translation>ウィンドウに合わせる</translation>
    </message>
    <message>
        <location filename="../src/window/viewer_actions.cpp" line="271"/>
        <location filename="../src/window/viewer_context_menu.cpp" line="194"/>
        <source>Fit to width</source>
        <translation>幅に合わせる</translation>
    </message>
    <message>
        <location filename="../src/window/viewer_actions.cpp" line="273"/>
        <location filename="../src/window/viewer_context_menu.cpp" line="197"/>
        <source>Actual size</source>
        <translation>実際のサイズ</translation>
    </message>
    <message>
        <location filename="../src/window/viewer_actions.cpp" line="275"/>
        <location filename="../src/window/viewer_context_menu.cpp" line="181"/>
        <source>Zoom in</source>
        <translation>拡大</translation>
    </message>
    <message>
        <location filename="../src/window/viewer_actions.cpp" line="278"/>
        <location filename="../src/window/viewer_context_menu.cpp" line="184"/>
        <source>Zoom out</source>
        <translation>縮小</translation>
    </message>
    <message>
        <location filename="../src/window/viewer_actions.cpp" line="281"/>
        <location filename="../src/window/viewer_context_menu.cpp" line="210"/>
        <source>Rotate clockwise</source>
        <translation>右に回転</translation>
    </message>
    <message>
        <location filename="../src/window/viewer_actions.cpp" line="284"/>
        <location filename="../src/window/viewer_context_menu.cpp" line="212"/>
        <source>Rotate counter-clockwise</source>
        <translation>左に回転</translation>
    </message>
    <message>
        <location filename="../src/window/viewer_actions.cpp" line="288"/>
        <location filename="../src/window/viewer_context_menu.cpp" line="215"/>
        <source>Flip horizontally</source>
        <translation>左右反転</translation>
    </message>
    <message>
        <location filename="../src/window/viewer_actions.cpp" line="291"/>
        <location filename="../src/window/viewer_context_menu.cpp" line="217"/>
        <source>Flip vertically</source>
        <translation>上下反転</translation>
    </message>
    <message>
        <location filename="../src/window/viewer_actions.cpp" line="294"/>
        <source>Fullscreen</source>
        <translation>全画面表示</translation>
    </message>
    <message>
        <location filename="../src/window/viewer_actions.cpp" line="303"/>
        <source>Show EXIF information</source>
        <translation>EXIF 情報を表示</translation>
    </message>
    <message>
        <location filename="../src/window/viewer_actions.cpp" line="316"/>
        <source>Keep menu bar visible</source>
        <translation>メニューバーを常に表示</translation>
    </message>
    <message>
        <location filename="../src/window/viewer_actions.cpp" line="331"/>
        <source>&amp;Help</source>
        <translation>ヘルプ(&amp;H)</translation>
    </message>
    <message>
        <location filename="../src/window/viewer_actions.cpp" line="335"/>
        <source>Check for updates</source>
        <translation>更新を確認</translation>
    </message>
    <message>
        <location filename="../src/window/viewer_actions.cpp" line="340"/>
        <source>About KetupaView</source>
        <translation>KetupaView について</translation>
    </message>
    <message>
        <location filename="../src/window/viewer_context_menu.cpp" line="105"/>
        <source>Open file…</source>
        <translation>ファイルを開く…</translation>
    </message>
    <message>
        <location filename="../src/window/viewer_context_menu.cpp" line="138"/>
        <location filename="../src/main_window.cpp" line="144"/>
        <location filename="../src/main_window.cpp" line="509"/>
        <source>First image</source>
        <translation>最初の画像</translation>
    </message>
    <message>
        <location filename="../src/window/viewer_context_menu.cpp" line="143"/>
        <location filename="../src/main_window.cpp" line="144"/>
        <location filename="../src/main_window.cpp" line="509"/>
        <source>Last image</source>
        <translation>最後の画像</translation>
    </message>
    <message>
        <location filename="../src/window/viewer_context_menu.cpp" line="163"/>
        <source>Zoom</source>
        <translation>ズーム</translation>
    </message>
    <message>
        <location filename="../src/window/viewer_context_menu.cpp" line="187"/>
        <source>Reset zoom</source>
        <translation>ズームをリセット</translation>
    </message>
    <message>
        <location filename="../src/window/viewer_context_menu.cpp" line="200"/>
        <source>Rotate</source>
        <translation>回転</translation>
    </message>
    <message>
        <location filename="../src/window/viewer_context_menu.cpp" line="222"/>
        <source>Open containing folder</source>
        <translation>親フォルダーを開く</translation>
    </message>
    <message>
        <location filename="../src/window/viewer_context_menu.cpp" line="231"/>
        <source>Show in folder</source>
        <translation>フォルダーに表示</translation>
    </message>
    <message>
        <location filename="../src/window/viewer_context_menu.cpp" line="234"/>
        <source>Open the containing folder and select the current file or archive.</source>
        <translation>親フォルダーを開き、現在のファイルまたはアーカイブを選択します。</translation>
    </message>
    <message>
        <location filename="../src/window/viewer_context_menu.cpp" line="250"/>
        <source>Copy image to clipboard</source>
        <translation>画像をクリップボードにコピー</translation>
    </message>
    <message>
        <location filename="../src/navigation/image_page_sequence_controller.cpp" line="148"/>
        <location filename="../src/navigation/image_page_sequence_controller.cpp" line="181"/>
        <location filename="../src/navigation/image_page_sequence_controller.cpp" line="215"/>
        <source>Loading image list…</source>
        <translation>画像一覧を読み込み中…</translation>
    </message>
    <message>
        <location filename="../src/navigation/image_page_sequence_controller.cpp" line="155"/>
        <source>Last image in collection</source>
        <translation>コレクションの最後の画像</translation>
    </message>
    <message>
        <location filename="../src/navigation/image_page_sequence_controller.cpp" line="156"/>
        <source>First image in collection</source>
        <translation>コレクションの最初の画像</translation>
    </message>
    <message>
        <location filename="../src/navigation/image_navigation_controller.cpp" line="180"/>
        <source>Indexing archive %1…</source>
        <translation>アーカイブを索引付け中: %1…</translation>
    </message>
    <message>
        <location filename="../src/navigation/image_navigation_controller.cpp" line="194"/>
        <source>Could not open archive: %1</source>
        <translation>アーカイブを開けませんでした: %1</translation>
    </message>
    <message>
        <location filename="../src/navigation/image_navigation_controller.cpp" line="202"/>
        <source>No supported images in archive: %1</source>
        <translation>アーカイブに対応画像がありません: %1</translation>
    </message>
    <message>
        <location filename="../src/navigation/image_navigation_controller.cpp" line="451"/>
        <location filename="../src/navigation/image_navigation_controller.cpp" line="463"/>
        <location filename="../src/navigation/image_navigation_controller.cpp" line="508"/>
        <source>Opening collection…</source>
        <translation>コレクションを開いています…</translation>
    </message>
    <message>
        <location filename="../src/navigation/image_navigation_controller.cpp" line="503"/>
        <source>Finding neighboring collections…</source>
        <translation>隣接するコレクションを検索中…</translation>
    </message>
    <message>
        <location filename="../src/navigation/image_navigation_controller.cpp" line="515"/>
        <source>Cannot find neighboring collections; the parent folder is unavailable.</source>
        <translation>隣接するコレクションが見つかりません。親フォルダーを利用できません。</translation>
    </message>
    <message>
        <location filename="../src/navigation/image_navigation_controller.cpp" line="524"/>
        <source>Cannot find neighboring collections; the current location is not in the catalog.</source>
        <translation>隣接するコレクションが見つかりません。現在の場所はカタログにありません。</translation>
    </message>
    <message>
        <location filename="../src/navigation/image_navigation_controller.cpp" line="563"/>
        <source>Collection discovery returned a different source location</source>
        <translation>コレクション検索で別の入力元の場所が返されました</translation>
    </message>
    <message>
        <location filename="../src/navigation/image_navigation_controller.cpp" line="580"/>
        <source>The parent folder cannot be accessed to find neighboring collections. The selected file may be available without permission to its containing folder.</source>
        <translation>隣接するコレクションを検索するために親フォルダーへアクセスできません。選択したファイルは利用できても、その親フォルダーへの権限がない可能性があります。</translation>
    </message>
    <message>
        <location filename="../src/navigation/image_navigation_controller.cpp" line="603"/>
        <source>Cannot find the current collection in its parent folder</source>
        <translation>親フォルダー内に現在のコレクションが見つかりません</translation>
    </message>
    <message>
        <location filename="../src/navigation/image_navigation_controller.cpp" line="632"/>
        <location filename="../src/navigation/image_navigation_controller.cpp" line="649"/>
        <source>Last image collection</source>
        <translation>コレクションの最後の画像</translation>
    </message>
    <message>
        <location filename="../src/navigation/image_navigation_controller.cpp" line="634"/>
        <location filename="../src/navigation/image_navigation_controller.cpp" line="651"/>
        <source>First image collection</source>
        <translation>コレクションの最初の画像</translation>
    </message>
    <message>
        <location filename="../src/navigation/image_navigation_controller.cpp" line="636"/>
        <location filename="../src/navigation/image_navigation_controller.cpp" line="653"/>
        <location filename="../src/navigation/image_navigation_controller.cpp" line="794"/>
        <location filename="../src/navigation/image_navigation_controller.cpp" line="805"/>
        <source>No readable collection in that direction</source>
        <translation>この方向に読み取り可能なコレクションはありません</translation>
    </message>
    <message>
        <location filename="../src/navigation/image_navigation_controller.cpp" line="831"/>
        <source>Skipping a collection with unreadable images…</source>
        <translation>読み取れない画像を含むコレクションをスキップ中…</translation>
    </message>
    <message>
        <location filename="../src/main_window.cpp" line="119"/>
        <location filename="../src/main_window.cpp" line="1085"/>
        <source>KetupaView</source>
        <translation>KetupaView</translation>
    </message>
    <message>
        <location filename="../src/main_window.cpp" line="238"/>
        <source>Open an image to start a slideshow.</source>
        <translation>スライドショーを開始するには画像を開いてください。</translation>
    </message>
    <message>
        <location filename="../src/main_window.cpp" line="268"/>
        <source>Slideshow finished.</source>
        <translation>スライドショーが終了しました。</translation>
    </message>
    <message>
        <location filename="../src/main_window.cpp" line="283"/>
        <location filename="../src/main_window.cpp" line="427"/>
        <location filename="../src/main_window.cpp" line="429"/>
        <location filename="../src/main_window.cpp" line="612"/>
        <location filename="../src/main_window.cpp" line="624"/>
        <location filename="../src/main_window.cpp" line="1015"/>
        <source>Open an image to begin</source>
        <translation>開始するには画像を開いてください</translation>
    </message>
    <message>
        <location filename="../src/main_window.cpp" line="333"/>
        <source>Cannot read folder: %1</source>
        <translation>フォルダーを読み取れません: %1</translation>
    </message>
    <message>
        <location filename="../src/main_window.cpp" line="337"/>
        <source>Finding images in %1…</source>
        <translation>%1 内の画像を検索中…</translation>
    </message>
    <message>
        <location filename="../src/main_window.cpp" line="348"/>
        <source>No supported images in folder: %1</source>
        <translation>フォルダーに対応画像がありません: %1</translation>
    </message>
    <message>
        <location filename="../src/main_window.cpp" line="426"/>
        <location filename="../src/main_window.cpp" line="428"/>
        <location filename="../src/main_window.cpp" line="960"/>
        <source>Loading…</source>
        <translation>読み込み中…</translation>
    </message>
    <message>
        <location filename="../src/main_window.cpp" line="433"/>
        <location filename="../src/main_window.cpp" line="913"/>
        <location filename="../src/main_window.cpp" line="991"/>
        <source>Could not open image: %1</source>
        <translation>画像を開けませんでした: %1</translation>
    </message>
    <message>
        <location filename="../src/main_window.cpp" line="535"/>
        <source>The current file no longer exists: %1</source>
        <translation>現在のファイルはもう存在しません: %1</translation>
    </message>
    <message>
        <location filename="../src/main_window.cpp" line="543"/>
        <source>The current image is inside an archive. Delete the entire archive file?

%1</source>
        <translation>現在の画像はアーカイブ内にあります。アーカイブファイル全体を削除しますか？

%1</translation>
    </message>
    <message>
        <location filename="../src/main_window.cpp" line="545"/>
        <source>Delete this image file?

%1</source>
        <translation>この画像ファイルを削除しますか？

%1</translation>
    </message>
    <message>
        <location filename="../src/main_window.cpp" line="546"/>
        <source>Confirm deletion</source>
        <translation>削除の確認</translation>
    </message>
    <message>
        <location filename="../src/main_window.cpp" line="580"/>
        <source>Could not delete file</source>
        <translation>ファイルを削除できませんでした</translation>
    </message>
    <message>
        <location filename="../src/main_window.cpp" line="581"/>
        <source>Could not delete the file:

%1

%2</source>
        <translation>ファイルを削除できませんでした:

%1

%2</translation>
    </message>
    <message>
        <location filename="../src/main_window.cpp" line="596"/>
        <source>Deleted file: %1</source>
        <translation>ファイルを削除しました: %1</translation>
    </message>
    <message>
        <location filename="../src/main_window.cpp" line="719"/>
        <location filename="../src/main_window.cpp" line="721"/>
        <source>All files (*)</source>
        <translation>すべてのファイル (*)</translation>
    </message>
    <message>
        <location filename="../src/main_window.cpp" line="722"/>
        <source>Open image</source>
        <translation>画像を開く</translation>
    </message>
    <message>
        <location filename="../src/main_window.cpp" line="739"/>
        <source>Open image folder</source>
        <translation>画像フォルダーを開く</translation>
    </message>
    <message>
        <location filename="../src/main_window.cpp" line="905"/>
        <source>Use the mouse wheel to zoom; drag to move the window or pan the image after zooming</source>
        <translation>マウスホイールでズームし、ドラッグでウィンドウを移動します。ズーム後は画像をパンできます。</translation>
    </message>
    <message>
        <location filename="../src/main_window.cpp" line="906"/>
        <source>Use the mouse wheel to zoom; drag to move the window</source>
        <translation>マウスホイールでズームし、ドラッグでウィンドウを移動します。</translation>
    </message>
    <message>
        <location filename="../src/main_window.cpp" line="907"/>
        <source>Use the mouse wheel to zoom; drag to pan</source>
        <translation>マウスホイールでズームし、ドラッグで画像をパンします。</translation>
    </message>
    <message>
        <location filename="../src/main_window.cpp" line="915"/>
        <source>
Increase the archive image limit in Preferences to open it.</source>
        <translation>
開くには、設定でアーカイブ画像の上限を増やしてください。</translation>
    </message>
    <message>
        <location filename="../src/main_window.cpp" line="962"/>
        <source>Loading %1…</source>
        <translation>%1 を読み込み中…</translation>
    </message>
    <message>
        <location filename="../src/main_window.cpp" line="1055"/>
        <source>Opened archive: %1</source>
        <translation>アーカイブを開きました: %1</translation>
    </message>
    <message>
        <location filename="../src/main_window.cpp" line="1056"/>
        <source>Opened folder: %1</source>
        <translation>フォルダーを開きました: %1</translation>
    </message>
    <message>
        <location filename="../src/main_window.cpp" line="1087"/>
        <source>%1 — %2 — KetupaView</source>
        <translation>%1 — %2 — KetupaView</translation>
    </message>
    <message>
        <location filename="../src/main_window.cpp" line="1091"/>
        <source>%1 — KetupaView</source>
        <translation>%1 — KetupaView</translation>
    </message>
    <message>
        <location filename="../src/main_window.cpp" line="1126"/>
        <source>All supported (%1)</source>
        <translation>対応するすべての形式 (%1)</translation>
    </message>
    <message>
        <location filename="../src/main_window.cpp" line="1130"/>
        <source>Supported images (%1)</source>
        <translation>対応画像 (%1)</translation>
    </message>
    <message>
        <location filename="../src/main_window.cpp" line="1133"/>
        <source>ZIP / CBZ / 7z / RAR / CBR archives (*.zip *.cbz *.7z *.rar *.cbr)</source>
        <translation>ZIP / CBZ / 7z / RAR / CBR アーカイブ (*.zip *.cbz *.7z *.rar *.cbr)</translation>
    </message>
    <message>
        <location filename="../src/window/window_status_display.cpp" line="166"/>
        <source>Image</source>
        <translation>画像</translation>
    </message>
    <message>
        <location filename="../src/window/window_status_display.cpp" line="216"/>
        <source>%1 × %2</source>
        <translation>%1 × %2</translation>
    </message>
    <message>
        <location filename="../src/window/window_status_display.cpp" line="220"/>
        <source>%1%</source>
        <translation>%1%</translation>
    </message>
    <message>
        <location filename="../src/window/window_status_display.cpp" line="223"/>
        <source>%1/%2</source>
        <translation>%1/%2</translation>
    </message>
    <message>
        <location filename="../src/window/viewer_actions.cpp" line="203"/>
        <location filename="../src/window/viewer_context_menu.cpp" line="118"/>
        <source>Open as new instance</source>
        <translation>新しいインスタンスで開く</translation>
    </message>
    <message>
        <location filename="../src/main_window.cpp" line="647"/>
        <source>Could not open a new KetupaView instance.</source>
        <translation>新しい KetupaView インスタンスを開けませんでした。</translation>
    </message>
    <message>
        <location filename="../src/navigation/image_navigation_controller.cpp" line="231"/>
        <source>Could not find the requested image in archive: %1</source>
        <translation>アーカイブ内に指定された画像が見つかりません: %1</translation>
    </message>
    <message>
        <location filename="../src/navigation/image_navigation_controller.cpp" line="242"/>
        <source>Archive image index is out of range: %1</source>
        <translation>アーカイブ画像のインデックスが範囲外です: %1</translation>
    </message>
</context>
<context>
    <name>MediaControlPanel</name>
    <message>
        <location filename="../src/window/media_control_panel.cpp" line="343"/>
        <source>Click or drag to seek through images</source>
        <translation>クリックまたはドラッグして画像を移動</translation>
    </message>
    <message>
        <location filename="../src/window/media_control_panel.cpp" line="348"/>
        <location filename="../src/window/media_control_panel.cpp" line="493"/>
        <source>Open image</source>
        <translation>画像を開く</translation>
    </message>
    <message>
        <location filename="../src/window/media_control_panel.cpp" line="351"/>
        <location filename="../src/window/media_control_panel.cpp" line="494"/>
        <source>Open folder</source>
        <translation>フォルダーを開く</translation>
    </message>
    <message>
        <location filename="../src/window/media_control_panel.cpp" line="354"/>
        <location filename="../src/window/media_control_panel.cpp" line="495"/>
        <source>Zoom out</source>
        <translation>縮小</translation>
    </message>
    <message>
        <location filename="../src/window/media_control_panel.cpp" line="356"/>
        <location filename="../src/window/media_control_panel.cpp" line="496"/>
        <source>Zoom in</source>
        <translation>拡大</translation>
    </message>
    <message>
        <location filename="../src/window/media_control_panel.cpp" line="358"/>
        <location filename="../src/window/media_control_panel.cpp" line="497"/>
        <source>Rotate left</source>
        <translation>左に回転</translation>
    </message>
    <message>
        <location filename="../src/window/media_control_panel.cpp" line="360"/>
        <location filename="../src/window/media_control_panel.cpp" line="498"/>
        <source>Rotate right</source>
        <translation>右に回転</translation>
    </message>
    <message>
        <location filename="../src/window/media_control_panel.cpp" line="364"/>
        <location filename="../src/window/media_control_panel.cpp" line="499"/>
        <source>Previous image</source>
        <translation>前の画像</translation>
    </message>
    <message>
        <location filename="../src/window/media_control_panel.cpp" line="367"/>
        <location filename="../src/window/media_control_panel.cpp" line="500"/>
        <source>Next image</source>
        <translation>次の画像</translation>
    </message>
    <message>
        <location filename="../src/window/media_control_panel.cpp" line="371"/>
        <location filename="../src/window/media_control_panel.cpp" line="501"/>
        <location filename="../src/window/media_control_panel.cpp" line="602"/>
        <source>Keep controls visible</source>
        <translation>コントロールを常に表示</translation>
    </message>
    <message>
        <location filename="../src/window/media_control_panel.cpp" line="405"/>
        <location filename="../src/window/media_control_panel.cpp" line="503"/>
        <source>Current image and image count</source>
        <translation>現在の画像と画像数</translation>
    </message>
    <message>
        <location filename="../src/window/media_control_panel.cpp" line="465"/>
        <location filename="../src/window/media_control_panel.cpp" line="505"/>
        <source>Image %1 of %2 — click or drag to seek</source>
        <translation>画像 %1/%2 — クリックまたはドラッグして移動</translation>
    </message>
    <message>
        <location filename="../src/window/media_control_panel.cpp" line="468"/>
        <location filename="../src/window/media_control_panel.cpp" line="508"/>
        <source>Open a collection to seek through images</source>
        <translation>画像を移動するにはコレクションを開いてください</translation>
    </message>
    <message>
        <location filename="../src/window/media_control_panel.cpp" line="601"/>
        <source>Controls pinned — click to auto-hide</source>
        <translation>コントロールを固定中 — クリックして自動非表示</translation>
    </message>
</context>
<context>
    <name>NavigationTraceWriter</name>
    <message>
        <location filename="../src/performance/navigation_trace_writer.cpp" line="222"/>
        <source>Could not create the selected log file (it may already exist or the folder may not be writable).</source>
        <translation>選択したログファイルを作成できませんでした（既に存在するか、フォルダーに書き込めない可能性があります）。</translation>
    </message>
    <message>
        <location filename="../src/performance/navigation_trace_writer.cpp" line="232"/>
        <source>Timed out opening the selected log file.</source>
        <translation>選択したログファイルを開くときにタイムアウトしました。</translation>
    </message>
</context>
<context>
    <name>OsIntegration</name>
    <message>
        <location filename="../src/platform/os_integration/integration_manager.cpp" line="99"/>
        <source>Available</source>
        <translation>利用可能</translation>
    </message>
    <message>
        <location filename="../src/platform/os_integration/integration_manager.cpp" line="100"/>
        <source>Enabled</source>
        <translation>有効</translation>
    </message>
    <message>
        <location filename="../src/platform/os_integration/integration_manager.cpp" line="101"/>
        <source>Managed by package</source>
        <translation>パッケージ管理</translation>
    </message>
    <message>
        <location filename="../src/platform/os_integration/integration_manager.cpp" line="102"/>
        <source>Permission required</source>
        <translation>アクセス許可が必要</translation>
    </message>
    <message>
        <location filename="../src/platform/os_integration/integration_manager.cpp" line="103"/>
        <source>Repair needed</source>
        <translation>修復が必要</translation>
    </message>
    <message>
        <location filename="../src/platform/os_integration/integration_manager.cpp" line="104"/>
        <source>Unsupported</source>
        <translation>非対応</translation>
    </message>
    <message>
        <location filename="../src/platform/os_integration/integration_manager.cpp" line="105"/>
        <source>Registration conflict</source>
        <translation>登録の競合</translation>
    </message>
    <message>
        <location filename="../src/platform/os_integration/linux_integration.cpp" line="242"/>
        <source>A file with that name is not owned by KetupaView.</source>
        <translation>同じ名前のファイルはKetupaViewの所有物ではありません。</translation>
    </message>
    <message>
        <location filename="../src/platform/os_integration/linux_integration.cpp" line="249"/>
        <source>The KetupaView integration ownership marker is invalid.</source>
        <translation>KetupaView統合の所有者マーカーが無効です。</translation>
    </message>
    <message>
        <location filename="../src/platform/os_integration/linux_integration.cpp" line="255"/>
        <source>A KetupaView integration file was edited; it was left unchanged.</source>
        <translation>KetupaViewの統合ファイルが編集されているため、変更しませんでした。</translation>
    </message>
    <message>
        <location filename="../src/platform/os_integration/linux_integration.cpp" line="275"/>
        <source>This integration file belongs to a different KetupaView installation.</source>
        <translation>この統合ファイルは別のKetupaViewインストールに属しています。</translation>
    </message>
    <message>
        <location filename="../src/platform/os_integration/linux_integration.cpp" line="288"/>
        <source>Cannot create the user integration directory.</source>
        <translation>ユーザー統合用フォルダーを作成できません。</translation>
    </message>
    <message>
        <location filename="../src/platform/os_integration/linux_integration.cpp" line="299"/>
        <source>Cannot set integration file permissions.</source>
        <translation>統合ファイルのアクセス許可を設定できません。</translation>
    </message>
    <message>
        <location filename="../src/platform/os_integration/linux_integration.cpp" line="317"/>
        <source>Cannot remove the owned integration file.</source>
        <translation>所有する統合ファイルを削除できません。</translation>
    </message>
    <message>
        <location filename="../src/platform/os_integration/linux_integration.cpp" line="360"/>
        <source>KetupaView needs a local file or folder selection.</source>
        <translation>KetupaViewを使うにはローカルのファイルまたはフォルダーを選択してください。</translation>
    </message>
    <message>
        <location filename="../src/platform/os_integration/linux_integration.cpp" line="376"/>
        <source>This selection type is not enabled.</source>
        <translation>この選択タイプは有効になっていません。</translation>
    </message>
    <message>
        <location filename="../src/platform/os_integration/linux_integration.cpp" line="425"/>
        <source>The user desktop-entry cache could not be refreshed; restart the desktop session if Open With does not show KetupaView.</source>
        <translation>ユーザーのデスクトップエントリーキャッシュを更新できませんでした。「アプリで開く」にKetupaViewが表示されない場合は、デスクトップセッションを再起動してください。</translation>
    </message>
    <message>
        <location filename="../src/platform/os_integration/linux_integration.cpp" line="487"/>
        <source>The moved AppImage icon changed; it was left untouched.</source>
        <translation>移動したAppImageのアイコンが変更されているため、そのまま残しました。</translation>
    </message>
    <message>
        <location filename="../src/platform/os_integration/linux_integration.cpp" line="492"/>
        <source>Cannot remove the moved AppImage icon.</source>
        <translation>移動したAppImageのアイコンを削除できません。</translation>
    </message>
    <message>
        <location filename="../src/platform/os_integration/linux_integration.cpp" line="518"/>
        <source>The registered icon changed; it was left untouched.</source>
        <translation>登録済みのアイコンが変更されているため、そのまま残しました。</translation>
    </message>
    <message>
        <location filename="../src/platform/os_integration/linux_integration.cpp" line="523"/>
        <source>Cannot remove the registered icon.</source>
        <translation>登録済みのアイコンを削除できません。</translation>
    </message>
    <message>
        <location filename="../src/platform/os_integration/linux_integration.cpp" line="539"/>
        <source>An icon already exists at this integration path and is not owned by KetupaView.</source>
        <translation>この統合パスにはKetupaViewが所有していないアイコンが既にあります。</translation>
    </message>
    <message>
        <location filename="../src/platform/os_integration/linux_integration.cpp" line="166"/>
        <location filename="../src/platform/os_integration/linux_integration.cpp" line="544"/>
        <source>The KetupaView application icon is unavailable.</source>
        <translation>KetupaViewのアプリアイコンを利用できません。</translation>
    </message>
    <message>
        <location filename="../src/platform/os_integration/linux_integration.cpp" line="552"/>
        <source>A different icon already uses this integration name.</source>
        <translation>別のアイコンがこの統合名を使用しています。</translation>
    </message>
    <message>
        <location filename="../src/platform/os_integration/linux_integration.cpp" line="608"/>
        <source>No Flatpak application ID or package-exported handler metadata has been approved for this build.</source>
        <translation>このビルドではFlatpakアプリIDおよびパッケージが提供するハンドラーメタデータが未承認です。</translation>
    </message>
    <message>
        <location filename="../src/platform/os_integration/linux_integration.cpp" line="609"/>
        <source>Snap package metadata is not shipped; this build does not claim a confined Snap handler.</source>
        <translation>Snapパッケージのメタデータは含まれていません。このビルドではSnapのハンドラーをサポートしません。</translation>
    </message>
    <message>
        <location filename="../src/platform/os_integration/linux_integration.cpp" line="643"/>
        <source>Host metadata paths and narrow writable permissions have not been verified for Flatpak.</source>
        <translation>Flatpakでのホストメタデータのパスと限定的な書き込み権限は未検証です。</translation>
    </message>
    <message>
        <location filename="../src/platform/os_integration/linux_integration.cpp" line="644"/>
        <source>Strict Snap confinement does not grant host menu writes; personal-files access needs store approval.</source>
        <translation>Snapの厳格な隔離ではホストメニューへの書き込みは許可されません。personal-filesアクセスにはストアの承認が必要です。</translation>
    </message>
    <message>
        <location filename="../src/platform/os_integration/linux_integration.cpp" line="615"/>
        <source>The package owns the Open With desktop entry; KetupaView does not change the default app.</source>
        <translation>Open Withのデスクトップエントリーはパッケージが管理します。KetupaViewは既定のアプリを変更しません。</translation>
    </message>
    <message>
        <location filename="../src/platform/os_integration/linux_integration.cpp" line="176"/>
        <source>A different icon already uses the KetupaView context-menu icon path; it was left unchanged.</source>
        <translation>KetupaViewのコンテキストメニュー用アイコンパスは別のアイコンが使用しているため、変更しませんでした。</translation>
    </message>
    <message>
        <location filename="../src/platform/os_integration/linux_integration.cpp" line="181"/>
        <source>Cannot create the user icon directory.</source>
        <translation>ユーザーアイコンフォルダーを作成できません。</translation>
    </message>
    <message>
        <location filename="../src/platform/os_integration/linux_integration.cpp" line="193"/>
        <source>Cannot set context-menu icon permissions.</source>
        <translation>コンテキストメニューアイコンのアクセス許可を設定できません。</translation>
    </message>
    <message>
        <location filename="../src/platform/os_integration/linux_integration.cpp" line="211"/>
        <source>The KetupaView context-menu icon was changed; it was left untouched.</source>
        <translation>KetupaViewのコンテキストメニューアイコンが変更されているため、そのまま残しました。</translation>
    </message>
    <message>
        <location filename="../src/platform/os_integration/linux_integration.cpp" line="217"/>
        <source>Cannot remove the KetupaView context-menu icon.</source>
        <translation>KetupaViewのコンテキストメニューアイコンを削除できません。</translation>
    </message>
    <message>
        <location filename="../src/platform/os_integration/linux_integration.cpp" line="630"/>
        <location filename="../src/platform/os_integration/linux_integration.cpp" line="733"/>
        <location filename="../src/platform/os_integration/linux_integration.cpp" line="742"/>
        <source>The application launcher could not be located.</source>
        <translation>アプリケーションランチャーが見つかりません。</translation>
    </message>
    <message>
        <location filename="../src/platform/os_integration/linux_integration.cpp" line="632"/>
        <source>A moved AppImage registration was found; enabling this entry will replace only its stale owned files.</source>
        <translation>移動前のAppImage登録が見つかりました。この項目を有効にすると、古い所有ファイルのみを置き換えます。</translation>
    </message>
    <message>
        <location filename="../src/platform/os_integration/linux_integration.cpp" line="633"/>
        <source>Registers an Open With candidate only; it never sets the default app.</source>
        <translation>Open Withの候補として登録するだけで、既定のアプリには設定しません。</translation>
    </message>
    <message>
        <location filename="../src/platform/os_integration/linux_integration.cpp" line="664"/>
        <source>One file-manager registration is missing; use repair by toggling this option off and on.</source>
        <translation>ファイルマネージャーの登録が一部欠けています。このオプションを一度オフにしてからオンにし、修復してください。</translation>
    </message>
    <message>
        <location filename="../src/platform/os_integration/linux_integration.cpp" line="665"/>
        <source>Adds per-user Dolphin and Nautilus menu actions; Nautilus actions appear under Scripts.</source>
        <translation>ユーザーごとのDolphinおよびNautilusメニュー項目を追加します。Nautilusでは「スクリプト」内に表示されます。</translation>
    </message>
    <message>
        <location filename="../src/platform/os_integration/linux_integration.cpp" line="731"/>
        <source>File-handler metadata is managed by the package or sandbox policy.</source>
        <translation>ファイルハンドラーのメタデータはパッケージまたはサンドボックスポリシーが管理します。</translation>
    </message>
    <message>
        <location filename="../src/platform/os_integration/linux_integration.cpp" line="740"/>
        <source>Host file-manager integration is not available for this sandbox package.</source>
        <translation>このサンドボックスパッケージではホストファイルマネージャーとの統合を利用できません。</translation>
    </message>
    <message>
        <location filename="../src/platform/os_integration/windows_integration.cpp" line="75"/>
        <source>Windows registration failed (registry status %1).</source>
        <translation>Windowsへの登録に失敗しました（レジストリ状態: %1）。</translation>
    </message>
    <message>
        <location filename="../src/platform/os_integration/windows_integration.cpp" line="419"/>
        <source>A Windows context-menu entry is not owned by this KetupaView installation.</source>
        <translation>Windowsのコンテキストメニュー項目はこのKetupaViewインストールの所有物ではありません。</translation>
    </message>
    <message>
        <location filename="../src/platform/os_integration/windows_integration.cpp" line="430"/>
        <source>A Windows context-menu entry already exists and was left unchanged.</source>
        <translation>Windowsのコンテキストメニュー項目が既にあるため、変更しませんでした。</translation>
    </message>
    <message>
        <location filename="../src/platform/os_integration/linux_integration.cpp" line="147"/>
        <location filename="../src/platform/os_integration/linux_integration.cpp" line="332"/>
        <location filename="../src/platform/os_integration/windows_integration.cpp" line="433"/>
        <source>View with KetupaView</source>
        <translation>KetupaViewで表示</translation>
    </message>
    <message>
        <location filename="../src/platform/os_integration/windows_integration.cpp" line="458"/>
        <source>Could not verify ownership of the Windows context-menu entry.</source>
        <translation>Windowsのコンテキストメニュー項目の所有者を確認できませんでした。</translation>
    </message>
    <message>
        <location filename="../src/platform/os_integration/windows_integration.cpp" line="492"/>
        <source>A stale portable registration contains a modified ProgID; it was left untouched.</source>
        <translation>古いポータブル登録のProgIDが変更されているため、そのまま残しました。</translation>
    </message>
    <message>
        <location filename="../src/platform/os_integration/windows_integration.cpp" line="502"/>
        <source>Could not remove a stale portable image-handler entry.</source>
        <translation>古いポータブル画像ハンドラー項目を削除できませんでした。</translation>
    </message>
    <message>
        <location filename="../src/platform/os_integration/windows_integration.cpp" line="508"/>
        <source>Could not remove stale portable application capabilities.</source>
        <translation>古いポータブルアプリの機能登録を削除できませんでした。</translation>
    </message>
    <message>
        <location filename="../src/platform/os_integration/windows_integration.cpp" line="582"/>
        <location filename="../src/platform/os_integration/windows_integration.cpp" line="586"/>
        <source>A stale Explorer verb was modified; it was left untouched.</source>
        <translation>古いExplorerコマンドが変更されているため、そのまま残しました。</translation>
    </message>
    <message>
        <location filename="../src/platform/os_integration/windows_integration.cpp" line="590"/>
        <source>Could not remove a stale owned Explorer verb.</source>
        <translation>所有する古いExplorerコマンドを削除できませんでした。</translation>
    </message>
    <message>
        <location filename="../src/platform/os_integration/windows_integration.cpp" line="600"/>
        <source>Image, CBZ and CBR handlers are managed by the KetupaView installer.</source>
        <translation>画像、CBZ、CBRのハンドラーはKetupaViewインストーラーが管理します。</translation>
    </message>
    <message>
        <location filename="../src/platform/os_integration/windows_integration.cpp" line="614"/>
        <source>The registered application value changed; it was left untouched.</source>
        <translation>登録済みアプリケーションの値が変更されているため、そのまま残しました。</translation>
    </message>
    <message>
        <location filename="../src/platform/os_integration/windows_integration.cpp" line="621"/>
        <source>A KetupaView ProgID was modified by another owner; it was left untouched.</source>
        <translation>KetupaViewのProgIDが別の所有者によって変更されているため、そのまま残しました。</translation>
    </message>
    <message>
        <location filename="../src/platform/os_integration/windows_integration.cpp" line="631"/>
        <source>Could not remove an owned Windows image-handler entry.</source>
        <translation>所有するWindows画像ハンドラー項目を削除できませんでした。</translation>
    </message>
    <message>
        <location filename="../src/platform/os_integration/windows_integration.cpp" line="649"/>
        <source>The registered application name belongs to another registration.</source>
        <translation>登録済みアプリケーション名は別の登録に使われています。</translation>
    </message>
    <message>
        <location filename="../src/platform/os_integration/windows_integration.cpp" line="656"/>
        <source>A KetupaView ProgID name is already owned by another registration.</source>
        <translation>このKetupaView ProgID名は別の登録が既に所有しています。</translation>
    </message>
    <message>
        <location filename="../src/platform/os_integration/windows_integration.cpp" line="662"/>
        <source>Could not record the portable registration owner.</source>
        <translation>ポータブル登録の所有者を記録できませんでした。</translation>
    </message>
    <message>
        <location filename="../src/platform/os_integration/windows_integration.cpp" line="680"/>
        <source>Could not add an Open With image-handler entry.</source>
        <translation>Open Withの画像ハンドラー項目を追加できませんでした。</translation>
    </message>
    <message>
        <location filename="../src/platform/os_integration/windows_integration.cpp" line="751"/>
        <source>Image, CBZ and CBR Open With registration is managed by the installer.</source>
        <translation>画像、CBZ、CBRのOpen With登録はインストーラーが管理します。</translation>
    </message>
    <message>
        <location filename="../src/platform/os_integration/windows_integration.cpp" line="759"/>
        <source>A moved portable registration was found; enabling this entry will remove only stale records whose executable is missing.</source>
        <translation>移動前のポータブル登録が見つかりました。この項目を有効にすると、実行ファイルが存在しない古い登録のみを削除します。</translation>
    </message>
    <message>
        <location filename="../src/platform/os_integration/windows_integration.cpp" line="760"/>
        <source>Registers an Open With candidate only; the user&apos;s default and UserChoice are never written.</source>
        <translation>Open Withの候補として登録するだけで、既定のアプリやUserChoiceは変更しません。</translation>
    </message>
    <message>
        <location filename="../src/platform/os_integration/windows_integration.cpp" line="796"/>
        <source>A moved portable Explorer verb was found; enabling this group will remove only stale entries whose executable is missing.</source>
        <translation>移動前のExplorerコマンドが見つかりました。このグループを有効にすると、実行ファイルが存在しない古い項目のみを削除します。</translation>
    </message>
    <message>
        <location filename="../src/platform/os_integration/windows_integration.cpp" line="797"/>
        <source>Uses a per-user legacy Explorer verb. Windows 11 shows it under Show more options; multi-selection behavior still needs VM verification.</source>
        <translation>ユーザーごとの従来型Explorerコマンドを使用します。Windows 11では「その他のオプションを表示」にあります。複数選択の動作はVMでの確認が必要です。</translation>
    </message>
</context>
<context>
    <name>OsIntegrationPage</name>
    <message>
        <location filename="../src/preferences/os_integration_page.cpp" line="42"/>
        <location filename="../src/preferences/os_integration_page.cpp" line="142"/>
        <source>File associations</source>
        <translation>ファイルの関連付け</translation>
    </message>
    <message>
        <location filename="../src/preferences/os_integration_page.cpp" line="59"/>
        <location filename="../src/preferences/os_integration_page.cpp" line="61"/>
        <location filename="../src/preferences/os_integration_page.cpp" line="63"/>
        <source>Context menu</source>
        <translation>コンテキストメニュー</translation>
    </message>
    <message>
        <location filename="../src/preferences/os_integration_page.cpp" line="63"/>
        <location filename="../src/preferences/os_integration_page.cpp" line="144"/>
        <source>Folders</source>
        <translation>フォルダー</translation>
    </message>
    <message>
        <location filename="../src/preferences/os_integration_page.cpp" line="35"/>
        <source>Make KetupaView available for images, CBZ and CBR</source>
        <translation>画像、CBZ、CBRでKetupaViewを使用可能にする</translation>
    </message>
    <message>
        <location filename="../src/preferences/os_integration_page.cpp" line="59"/>
        <location filename="../src/preferences/os_integration_page.cpp" line="143"/>
        <source>Images, CBZ and CBR</source>
        <translation>画像、CBZ、CBR</translation>
    </message>
    <message>
        <location filename="../src/preferences/os_integration_page.cpp" line="61"/>
        <location filename="../src/preferences/os_integration_page.cpp" line="144"/>
        <source>ZIP, 7z and RAR</source>
        <translation>ZIP、7z、RAR</translation>
    </message>
    <message>
        <location filename="../src/preferences/os_integration_page.cpp" line="68"/>
        <source>File associations make KetupaView an available Open With choice; they do not change the default app. ZIP, 7z and RAR are context-menu-only.</source>
        <translation>ファイルの関連付けによりKetupaViewが「アプリで開く」の候補になりますが、既定のアプリは変更しません。ZIP、7z、RARはコンテキストメニューのみです。</translation>
    </message>
    <message>
        <location filename="../src/preferences/os_integration_page.cpp" line="99"/>
        <source>Integration status is unavailable.</source>
        <translation>統合状態を取得できません。</translation>
    </message>
    <message>
        <location filename="../src/preferences/os_integration_page.cpp" line="108"/>
        <source>%1 — %2</source>
        <translation>%1 — %2</translation>
    </message>
    <message>
        <location filename="../src/preferences/os_integration_page.cpp" line="145"/>
        <source>%1: %2</source>
        <translation>%1: %2</translation>
    </message>
    <message>
        <location filename="../src/preferences/os_integration_page.cpp" line="150"/>
        <source>Some integration changes were not applied. Current OS state was re-read; partial changes may already be active.
%1</source>
        <translation>一部の統合設定を適用できませんでした。OSの現在の状態を再確認しました。一部の変更は既に有効な場合があります。
%1</translation>
    </message>
</context>
<context>
    <name>PreferencesDialog</name>
    <message>
        <location filename="../src/preferences/preferences_dialog.cpp" line="44"/>
        <source>Preferences</source>
        <translation>設定</translation>
    </message>
    <message>
        <location filename="../src/preferences/preferences_dialog.cpp" line="61"/>
        <source>Restore defaults</source>
        <translation>既定値に戻す</translation>
    </message>
    <message>
        <location filename="../src/preferences/preferences_dialog.cpp" line="71"/>
        <source>OS Integration</source>
        <translation>OS統合</translation>
    </message>
    <message>
        <location filename="../src/preferences/preferences_dialog.cpp" line="78"/>
        <source>Remember the last opened directory</source>
        <translation>最後に開いたフォルダーを記憶</translation>
    </message>
    <message>
        <location filename="../src/preferences/preferences_dialog.cpp" line="81"/>
        <source>Remember the last image when switching folders or archives</source>
        <translation>フォルダーやアーカイブを切り替えるときに最後の画像を記憶</translation>
    </message>
    <message>
        <location filename="../src/preferences/preferences_dialog.cpp" line="84"/>
        <source>When revisiting a folder or archive, reopen the image you last viewed there.</source>
        <translation>フォルダーまたはアーカイブを再度開いたとき、最後に表示した画像を開きます。</translation>
    </message>
    <message>
        <location filename="../src/preferences/preferences_dialog.cpp" line="86"/>
        <source>Keep KetupaView above other windows</source>
        <translation>KetupaView を常に最前面に表示</translation>
    </message>
    <message>
        <location filename="../src/preferences/preferences_dialog.cpp" line="90"/>
        <source>System default</source>
        <translation>システムの既定</translation>
    </message>
    <message>
        <location filename="../src/preferences/preferences_dialog.cpp" line="91"/>
        <source>English</source>
        <translation>英語</translation>
    </message>
    <message>
        <location filename="../src/preferences/preferences_dialog.cpp" line="98"/>
        <source>Exit fullscreen</source>
        <translation>全画面表示を終了</translation>
    </message>
    <message>
        <location filename="../src/preferences/preferences_dialog.cpp" line="99"/>
        <source>Close the window</source>
        <translation>ウィンドウを閉じる</translation>
    </message>
    <message>
        <location filename="../src/preferences/preferences_dialog.cpp" line="100"/>
        <source>Do nothing</source>
        <translation>何もしない</translation>
    </message>
    <message>
        <location filename="../src/preferences/preferences_dialog.cpp" line="104"/>
        <source>Stop at the first/last image</source>
        <translation>最初／最後の画像で停止</translation>
    </message>
    <message>
        <location filename="../src/preferences/preferences_dialog.cpp" line="106"/>
        <source>Wrap to the opposite image</source>
        <translation>反対側の画像に移動</translation>
    </message>
    <message>
        <location filename="../src/preferences/preferences_dialog.cpp" line="112"/>
        <source>Stop at the first/last archive page</source>
        <translation>アーカイブの最初／最後のページで停止</translation>
    </message>
    <message>
        <location filename="../src/preferences/preferences_dialog.cpp" line="114"/>
        <source>Wrap within the archive</source>
        <translation>アーカイブ内で先頭／末尾に移動</translation>
    </message>
    <message>
        <location filename="../src/preferences/preferences_dialog.cpp" line="119"/>
        <source>Stop at the first/last collection</source>
        <translation>最初／最後のコレクションで停止</translation>
    </message>
    <message>
        <location filename="../src/preferences/preferences_dialog.cpp" line="121"/>
        <source>Wrap to the opposite collection</source>
        <translation>反対側のコレクションに移動</translation>
    </message>
    <message>
        <location filename="../src/preferences/preferences_dialog.cpp" line="128"/>
        <source>Language</source>
        <translation>言語</translation>
    </message>
    <message>
        <location filename="../src/preferences/preferences_dialog.cpp" line="129"/>
        <source>Escape key</source>
        <translation>Escape キー</translation>
    </message>
    <message>
        <location filename="../src/preferences/preferences_dialog.cpp" line="130"/>
        <source>Folder image boundary</source>
        <translation>フォルダー内の画像の端</translation>
    </message>
    <message>
        <location filename="../src/preferences/preferences_dialog.cpp" line="131"/>
        <source>Archive page boundary</source>
        <translation>アーカイブページの端</translation>
    </message>
    <message>
        <location filename="../src/preferences/preferences_dialog.cpp" line="132"/>
        <source>First/last folder/archive</source>
        <translation>最初／最後のフォルダー／アーカイブ</translation>
    </message>
    <message>
        <location filename="../src/preferences/preferences_dialog.cpp" line="133"/>
        <source>General</source>
        <translation>全般</translation>
    </message>
    <message>
        <location filename="../src/preferences/preferences_dialog.cpp" line="142"/>
        <source>Dark</source>
        <translation>ダーク</translation>
    </message>
    <message>
        <location filename="../src/preferences/preferences_dialog.cpp" line="143"/>
        <source>Light</source>
        <translation>ライト</translation>
    </message>
    <message>
        <location filename="../src/preferences/preferences_dialog.cpp" line="146"/>
        <source>Borderless main window</source>
        <translation>メインウィンドウの枠線を非表示</translation>
    </message>
    <message>
        <location filename="../src/preferences/preferences_dialog.cpp" line="148"/>
        <source>Show a colored border around the main window</source>
        <translation>メインウィンドウの周囲に色付きの枠線を表示</translation>
    </message>
    <message>
        <location filename="../src/preferences/preferences_dialog.cpp" line="151"/>
        <source>Keep the border visible when unfocused</source>
        <translation>フォーカスがないときも枠線を表示</translation>
    </message>
    <message>
        <location filename="../src/preferences/preferences_dialog.cpp" line="155"/>
        <source>Blend the border into the window background when unfocused</source>
        <translation>フォーカスがないとき枠線をウィンドウの背景になじませる</translation>
    </message>
    <message>
        <location filename="../src/preferences/preferences_dialog.cpp" line="159"/>
        <source>Keeps the border&apos;s space reserved but matches the window color while unfocused.</source>
        <translation>枠線の領域を保ちつつ、フォーカスがないときはウィンドウの色に合わせます。</translation>
    </message>
    <message>
        <location filename="../src/preferences/preferences_dialog.cpp" line="165"/>
        <source> px</source>
        <translation> px</translation>
    </message>
    <message>
        <location filename="../src/preferences/preferences_dialog.cpp" line="179"/>
        <source>Keep menu bar visible</source>
        <translation>メニューバーを常に表示</translation>
    </message>
    <message>
        <location filename="../src/preferences/preferences_dialog.cpp" line="182"/>
        <source>When unchecked, move the pointer into the top title/menu area to show the menu bar.</source>
        <translation>オフの場合、ウィンドウ上部のタイトルバーまたはメニューバーの位置にポインターを移動すると、メニューバーが表示されます。</translation>
    </message>
    <message>
        <location filename="../src/preferences/preferences_dialog.cpp" line="187"/>
        <location filename="../src/preferences/preferences_dialog.cpp" line="195"/>
        <location filename="../src/preferences/preferences_dialog.cpp" line="332"/>
        <location filename="../src/preferences/preferences_dialog.cpp" line="343"/>
        <source>%</source>
        <translation>%</translation>
    </message>
    <message>
        <location filename="../src/preferences/preferences_dialog.cpp" line="190"/>
        <source>Sets the background opacity of the title, menu, and status bars. 100% is fully opaque; 0% is fully transparent.</source>
        <translation>タイトル、メニュー、ステータスバーの背景の不透明度を設定します。100% は完全に不透明、0% は完全に透明です。</translation>
    </message>
    <message>
        <location filename="../src/preferences/preferences_dialog.cpp" line="198"/>
        <source>Sets the background opacity of the compact image counter and EXIF information box. 100% is fully opaque; 0% is fully transparent.</source>
        <translation>コンパクトな画像カウンターと EXIF 情報ボックスの背景の不透明度を設定します。100% は完全に不透明、0% は完全に透明です。</translation>
    </message>
    <message>
        <location filename="../src/preferences/preferences_dialog.cpp" line="201"/>
        <source>Hide title bar when menu bar is hidden</source>
        <translation>メニューバーを隠すときにタイトルバーも隠す</translation>
    </message>
    <message>
        <location filename="../src/preferences/preferences_dialog.cpp" line="204"/>
        <source>When menu-bar auto-hide is enabled, hide the title bar too and reveal both near the top of the window.</source>
        <translation>メニューバーの自動非表示が有効な場合はタイトルバーも隠し、ウィンドウ上部にポインターを移動すると両方を表示します。</translation>
    </message>
    <message>
        <location filename="../src/preferences/preferences_dialog.cpp" line="207"/>
        <source>Hide status bar when menu bar is hidden</source>
        <translation>メニューバーを隠すときにステータスバーも隠す</translation>
    </message>
    <message>
        <location filename="../src/preferences/preferences_dialog.cpp" line="210"/>
        <source>Hide the bottom status bar while the menu bar is auto-hidden.</source>
        <translation>メニューバーの自動非表示中に下部のステータスバーを隠します。</translation>
    </message>
    <message>
        <location filename="../src/preferences/preferences_dialog.cpp" line="213"/>
        <source>Show compact image counter when status bar is hidden</source>
        <translation>ステータスバーを隠すときにコンパクトな画像カウンターを表示</translation>
    </message>
    <message>
        <location filename="../src/preferences/preferences_dialog.cpp" line="216"/>
        <source>Show only the current image and image count, for example 1/2.</source>
        <translation>現在の画像番号と総数のみを表示します（例: 1/2）。</translation>
    </message>
    <message>
        <location filename="../src/preferences/preferences_dialog.cpp" line="221"/>
        <source>Bottom left</source>
        <translation>左下</translation>
    </message>
    <message>
        <location filename="../src/preferences/preferences_dialog.cpp" line="223"/>
        <source>Bottom right</source>
        <translation>右下</translation>
    </message>
    <message>
        <location filename="../src/preferences/preferences_dialog.cpp" line="225"/>
        <location filename="../src/preferences/preferences_dialog.cpp" line="233"/>
        <source>Top left</source>
        <translation>左上</translation>
    </message>
    <message>
        <location filename="../src/preferences/preferences_dialog.cpp" line="227"/>
        <location filename="../src/preferences/preferences_dialog.cpp" line="235"/>
        <source>Top right</source>
        <translation>右上</translation>
    </message>
    <message>
        <location filename="../src/preferences/preferences_dialog.cpp" line="248"/>
        <source>Show bottom image information</source>
        <translation>下部に画像情報を表示</translation>
    </message>
    <message>
        <location filename="../src/preferences/preferences_dialog.cpp" line="250"/>
        <source>Show filename and image information</source>
        <translation>ファイル名と画像情報を表示</translation>
    </message>
    <message>
        <location filename="../src/preferences/preferences_dialog.cpp" line="252"/>
        <source>Show zoom information</source>
        <translation>ズーム情報を表示</translation>
    </message>
    <message>
        <location filename="../src/preferences/preferences_dialog.cpp" line="254"/>
        <source>Show tooltips</source>
        <translation>ツールチップを表示</translation>
    </message>
    <message>
        <location filename="../src/preferences/preferences_dialog.cpp" line="258"/>
        <source>Drag to move window instead of panning the image</source>
        <translation>画像をパンせずにドラッグでウィンドウを移動</translation>
    </message>
    <message>
        <location filename="../src/preferences/preferences_dialog.cpp" line="262"/>
        <source>Enable image panning when image zoom is used</source>
        <translation>画像をズームしたときのパンを有効にする</translation>
    </message>
    <message>
        <location filename="../src/preferences/preferences_dialog.cpp" line="269"/>
        <source>Use a custom image canvas background color</source>
        <translation>画像キャンバスにカスタム背景色を使用</translation>
    </message>
    <message>
        <location filename="../src/preferences/preferences_dialog.cpp" line="278"/>
        <source>Appearance</source>
        <translation>外観</translation>
    </message>
    <message>
        <location filename="../src/preferences/preferences_dialog.cpp" line="283"/>
        <source>Window border width</source>
        <translation>ウィンドウ枠の幅</translation>
    </message>
    <message>
        <location filename="../src/preferences/preferences_dialog.cpp" line="284"/>
        <source>Window border color (name or #RRGGBB)</source>
        <translation>ウィンドウ枠の色（名前または #RRGGBB）</translation>
    </message>
    <message>
        <location filename="../src/preferences/preferences_dialog.cpp" line="297"/>
        <source>Delay before hiding the menubar</source>
        <translation>メニューバーを隠すまでの待機時間</translation>
    </message>
    <message>
        <location filename="../src/preferences/preferences_dialog.cpp" line="191"/>
        <source>Wait this many seconds after moving away before hiding the menu bar.</source>
        <translation>ポインターを離してからメニューバーを隠すまでの待機時間を秒単位で設定します。</translation>
    </message>
    <message>
        <location filename="../src/preferences/preferences_dialog.cpp" line="286"/>
        <source>Chrome background opacity</source>
        <translation>ウィンドウ装飾の背景の不透明度</translation>
    </message>
    <message>
        <location filename="../src/preferences/preferences_dialog.cpp" line="287"/>
        <source>Image overlay opacity</source>
        <translation>画像オーバーレイの不透明度</translation>
    </message>
    <message>
        <location filename="../src/preferences/preferences_dialog.cpp" line="291"/>
        <source>Compact counter position</source>
        <translation>コンパクトカウンターの位置</translation>
    </message>
    <message>
        <location filename="../src/preferences/preferences_dialog.cpp" line="292"/>
        <source>Information overlay position</source>
        <translation>情報オーバーレイの位置</translation>
    </message>
    <message>
        <location filename="../src/preferences/preferences_dialog.cpp" line="300"/>
        <source>Image canvas color (name or #RRGGBB)</source>
        <translation>画像キャンバスの色（名前または #RRGGBB）</translation>
    </message>
    <message>
        <location filename="../src/preferences/preferences_dialog.cpp" line="301"/>
        <source>View</source>
        <translation>表示</translation>
    </message>
    <message>
        <location filename="../src/preferences/preferences_dialog.cpp" line="311"/>
        <source>Show navigation controls</source>
        <translation>ナビゲーションコントロールを表示</translation>
    </message>
    <message>
        <location filename="../src/preferences/preferences_dialog.cpp" line="315"/>
        <source>Show or hide the shared navigation panel and image sequence slider.</source>
        <translation>共通のナビゲーションパネルと画像シーケンススライダーを表示／非表示にします。</translation>
    </message>
    <message>
        <location filename="../src/preferences/preferences_dialog.cpp" line="322"/>
        <source>Immediately</source>
        <translation>すぐに</translation>
    </message>
    <message>
        <location filename="../src/preferences/preferences_dialog.cpp" line="323"/>
        <source> s</source>
        <translation> 秒</translation>
    </message>
    <message>
        <location filename="../src/preferences/preferences_dialog.cpp" line="327"/>
        <source>How long the pointer must remain outside both controls before they hide when unlocked.</source>
        <translation>ロック解除中に、両方のコントロールが隠れるまでポインターを外に置く時間です。</translation>
    </message>
    <message>
        <location filename="../src/preferences/preferences_dialog.cpp" line="335"/>
        <source>Opacity shared by the navigation controls and image sequence slider.</source>
        <translation>ナビゲーションコントロールと画像シーケンススライダーに共通の不透明度です。</translation>
    </message>
    <message>
        <location filename="../src/preferences/preferences_dialog.cpp" line="337"/>
        <source>Enable notifications</source>
        <translation>通知を有効にする</translation>
    </message>
    <message>
        <location filename="../src/preferences/preferences_dialog.cpp" line="346"/>
        <source>Sets the notification background opacity; the text remains fully opaque.</source>
        <translation>通知背景の不透明度を設定します。テキストは常に不透明です。</translation>
    </message>
    <message>
        <location filename="../src/preferences/preferences_dialog.cpp" line="359"/>
        <source>Delay before hiding both controls if unlocked</source>
        <translation>ロック解除時に両方のコントロールを隠すまでの時間</translation>
    </message>
    <message>
        <location filename="../src/preferences/preferences_dialog.cpp" line="361"/>
        <source>Media control opacity</source>
        <translation>メディアコントロールの不透明度</translation>
    </message>
    <message>
        <location filename="../src/preferences/preferences_dialog.cpp" line="363"/>
        <source>Notification opacity</source>
        <translation>通知の不透明度</translation>
    </message>
    <message>
        <location filename="../src/preferences/preferences_dialog.cpp" line="366"/>
        <source>Media Controls</source>
        <translation>メディアコントロール</translation>
    </message>
    <message>
        <location filename="../src/preferences/preferences_dialog.cpp" line="375"/>
        <location filename="../src/preferences/preferences_dialog.cpp" line="403"/>
        <source>Action</source>
        <translation>操作</translation>
    </message>
    <message>
        <location filename="../src/preferences/preferences_dialog.cpp" line="375"/>
        <source>Shortcut</source>
        <translation>ショートカット</translation>
    </message>
    <message>
        <location filename="../src/preferences/preferences_dialog.cpp" line="383"/>
        <source>Keyboard</source>
        <translation>キーボード</translation>
    </message>
    <message>
        <location filename="../src/preferences/preferences_dialog.cpp" line="389"/>
        <source>Slideshow</source>
        <translation>スライドショー</translation>
    </message>
    <message>
        <location filename="../src/preferences/preferences_dialog.cpp" line="397"/>
        <source>Back/Forward use Qt&apos;s standard BackButton/ForwardButton events. Physical X/Y labels can vary by device.</source>
        <translation>戻る／進むには Qt 標準の BackButton/ForwardButton イベントを使用します。物理的な X/Y の呼び方は機器によって異なります。</translation>
    </message>
    <message>
        <location filename="../src/preferences/preferences_dialog.cpp" line="403"/>
        <source>Mouse input</source>
        <translation>マウス入力</translation>
    </message>
    <message>
        <location filename="../src/preferences/preferences_dialog.cpp" line="408"/>
        <source>Mouse</source>
        <translation>マウス</translation>
    </message>
    <message>
        <location filename="../src/preferences/preferences_dialog.cpp" line="415"/>
        <source>Apply EXIF orientation automatically</source>
        <translation>EXIF の向きを自動適用</translation>
    </message>
    <message>
        <location filename="../src/preferences/preferences_dialog.cpp" line="419"/>
        <source>Fast (nearest neighbor)</source>
        <translation>高速（最近傍補間）</translation>
    </message>
    <message>
        <location filename="../src/preferences/preferences_dialog.cpp" line="421"/>
        <source>Smooth</source>
        <translation>スムーズ</translation>
    </message>
    <message>
        <location filename="../src/preferences/preferences_dialog.cpp" line="423"/>
        <source>High quality</source>
        <translation>高品質</translation>
    </message>
    <message>
        <location filename="../src/preferences/preferences_dialog.cpp" line="431"/>
        <source>Unlimited</source>
        <translation>無制限</translation>
    </message>
    <message>
        <location filename="../src/preferences/preferences_dialog.cpp" line="432"/>
        <location filename="../src/preferences/preferences_dialog.cpp" line="447"/>
        <location filename="../src/preferences/preferences_dialog.cpp" line="459"/>
        <location filename="../src/preferences/preferences_dialog.cpp" line="468"/>
        <location filename="../src/preferences/preferences_dialog.cpp" line="477"/>
        <source> MiB</source>
        <translation> MiB</translation>
    </message>
    <message>
        <location filename="../src/preferences/preferences_dialog.cpp" line="435"/>
        <source>Maximum uncompressed size of one image read from an archive. Unlimited may use substantial memory for very large entries.</source>
        <translation>アーカイブから読み込む画像 1 枚の最大展開サイズです。無制限にすると非常に大きな項目で大量のメモリを使用する場合があります。</translation>
    </message>
    <message>
        <location filename="../src/preferences/preferences_dialog.cpp" line="438"/>
        <source>Enable advanced cache size controls</source>
        <translation>詳細なキャッシュサイズ設定を有効にする</translation>
    </message>
    <message>
        <location filename="../src/preferences/preferences_dialog.cpp" line="442"/>
        <source>Set each cache limit separately instead of dividing the overall cache budget.</source>
        <translation>キャッシュ全体の予算を分割せず、各キャッシュの上限を個別に設定します。</translation>
    </message>
    <message>
        <location filename="../src/preferences/preferences_dialog.cpp" line="446"/>
        <location filename="../src/preferences/preferences_dialog.cpp" line="458"/>
        <location filename="../src/preferences/preferences_dialog.cpp" line="467"/>
        <location filename="../src/preferences/preferences_dialog.cpp" line="476"/>
        <source>Disabled</source>
        <translation>無効</translation>
    </message>
    <message>
        <location filename="../src/preferences/preferences_dialog.cpp" line="450"/>
        <source>Combined budget for decoded images, scaled images, and folder/archive listings. This does not limit temporary decoding memory or the image and scaled frame currently being viewed.</source>
        <translation>デコード画像、拡大縮小画像、フォルダー／アーカイブ一覧の合計予算です。一時的なデコードメモリーや、表示中の画像と拡大縮小フレームは制限しません。</translation>
    </message>
    <message>
        <location filename="../src/preferences/preferences_dialog.cpp" line="460"/>
        <source>Maximum retained decoded image pixel data.</source>
        <translation>保持するデコード済み画像ピクセルデータの最大量です。</translation>
    </message>
    <message>
        <location filename="../src/preferences/preferences_dialog.cpp" line="469"/>
        <source>Maximum retained high-quality scaled image data.</source>
        <translation>保持する高品質な拡大縮小画像データの最大量です。</translation>
    </message>
    <message>
        <location filename="../src/preferences/preferences_dialog.cpp" line="479"/>
        <source>Estimated maximum retained folder and archive image listings.</source>
        <translation>保持するフォルダー／アーカイブ画像一覧の推定最大量です。</translation>
    </message>
    <message>
        <location filename="../src/preferences/preferences_dialog.cpp" line="512"/>
        <source>Image scaling</source>
        <translation>画像の拡大縮小</translation>
    </message>
    <message>
        <location filename="../src/preferences/preferences_dialog.cpp" line="513"/>
        <source>Maximum archive image size</source>
        <translation>アーカイブ画像の最大サイズ</translation>
    </message>
    <message>
        <location filename="../src/preferences/preferences_dialog.cpp" line="515"/>
        <source>Overall cache budget</source>
        <translation>キャッシュ全体の予算</translation>
    </message>
    <message>
        <location filename="../src/preferences/preferences_dialog.cpp" line="516"/>
        <source>Decoded image cache</source>
        <translation>デコード済み画像キャッシュ</translation>
    </message>
    <message>
        <location filename="../src/preferences/preferences_dialog.cpp" line="517"/>
        <source>Scaled image cache</source>
        <translation>拡大縮小画像キャッシュ</translation>
    </message>
    <message>
        <location filename="../src/preferences/preferences_dialog.cpp" line="518"/>
        <source>Folder/archive listing cache</source>
        <translation>フォルダー／アーカイブ一覧キャッシュ</translation>
    </message>
    <message>
        <location filename="../src/preferences/preferences_dialog.cpp" line="520"/>
        <source>Image Processing</source>
        <translation>画像処理</translation>
    </message>
    <message>
        <location filename="../src/preferences/preferences_dialog.cpp" line="694"/>
        <source>Shortcut conflict: %1 is assigned more than once.</source>
        <translation>ショートカットの競合: %1 が複数回割り当てられています。</translation>
    </message>
</context>
<context>
    <name>SlideshowPreferencesPage</name>
    <message>
        <location filename="../src/preferences/slideshow_preferences_page.cpp" line="13"/>
        <source>Repeat slideshow at the end</source>
        <translation>最後まで再生したらスライドショーを繰り返す</translation>
    </message>
    <message>
        <location filename="../src/preferences/slideshow_preferences_page.cpp" line="15"/>
        <source>Choose images in random order</source>
        <translation>画像をランダムな順序で選択</translation>
    </message>
    <message>
        <location filename="../src/preferences/slideshow_preferences_page.cpp" line="20"/>
        <source>Additional menu intervals</source>
        <translation>追加のメニュー間隔</translation>
    </message>
    <message>
        <location filename="../src/preferences/slideshow_preferences_page.cpp" line="23"/>
        <source>Select which longer intervals to show in the Slideshow menu. No additional intervals are enabled by default.</source>
        <translation>スライドショーメニューに表示する長い間隔を選択します。既定では追加の間隔は無効です。</translation>
    </message>
    <message>
        <location filename="../src/preferences/slideshow_preferences_page.cpp" line="28"/>
        <source>%1 seconds</source>
        <translation>%1 秒</translation>
    </message>
</context>
<context>
    <name>ViewerPreferences</name>
    <message>
        <location filename="../src/core/viewer_preferences.cpp" line="444"/>
        <source>Left button</source>
        <translation>左ボタン</translation>
    </message>
    <message>
        <location filename="../src/core/viewer_preferences.cpp" line="446"/>
        <source>Middle button</source>
        <translation>中ボタン</translation>
    </message>
    <message>
        <location filename="../src/core/viewer_preferences.cpp" line="448"/>
        <source>Right button</source>
        <translation>右ボタン</translation>
    </message>
    <message>
        <location filename="../src/core/viewer_preferences.cpp" line="450"/>
        <source>Back / X button</source>
        <translation>戻る／X ボタン</translation>
    </message>
    <message>
        <location filename="../src/core/viewer_preferences.cpp" line="452"/>
        <source>Forward / Y button</source>
        <translation>進む／Y ボタン</translation>
    </message>
    <message>
        <location filename="../src/core/viewer_preferences.cpp" line="454"/>
        <source>Wheel up</source>
        <translation>ホイール上</translation>
    </message>
    <message>
        <location filename="../src/core/viewer_preferences.cpp" line="456"/>
        <source>Wheel down</source>
        <translation>ホイール下</translation>
    </message>
    <message>
        <location filename="../src/core/viewer_preferences.cpp" line="458"/>
        <source>Double-click</source>
        <translation>ダブルクリック</translation>
    </message>
    <message>
        <location filename="../src/core/viewer_preferences.cpp" line="460"/>
        <source>Left screen-side click</source>
        <translation>画面左側をクリック</translation>
    </message>
    <message>
        <location filename="../src/core/viewer_preferences.cpp" line="462"/>
        <source>Right screen-side click</source>
        <translation>画面右側をクリック</translation>
    </message>
    <message>
        <location filename="../src/core/viewer_preferences.cpp" line="464"/>
        <source>Unknown input</source>
        <translation>不明な入力</translation>
    </message>
    <message>
        <location filename="../src/core/viewer_preferences.cpp" line="471"/>
        <location filename="../src/core/viewer_preferences.cpp" line="507"/>
        <source>No action</source>
        <translation>何もしない</translation>
    </message>
    <message>
        <location filename="../src/core/viewer_preferences.cpp" line="473"/>
        <source>Pan image</source>
        <translation>画像をパン</translation>
    </message>
    <message>
        <location filename="../src/core/viewer_preferences.cpp" line="475"/>
        <location filename="../src/core/viewer_preferences.cpp" line="513"/>
        <source>Open image</source>
        <translation>画像を開く</translation>
    </message>
    <message>
        <location filename="../src/core/viewer_preferences.cpp" line="477"/>
        <location filename="../src/core/viewer_preferences.cpp" line="516"/>
        <source>Open folder</source>
        <translation>フォルダーを開く</translation>
    </message>
    <message>
        <location filename="../src/core/viewer_preferences.cpp" line="479"/>
        <location filename="../src/core/viewer_preferences.cpp" line="534"/>
        <source>Previous image/page</source>
        <translation>前の画像／ページ</translation>
    </message>
    <message>
        <location filename="../src/core/viewer_preferences.cpp" line="481"/>
        <location filename="../src/core/viewer_preferences.cpp" line="537"/>
        <source>Next image/page</source>
        <translation>次の画像／ページ</translation>
    </message>
    <message>
        <location filename="../src/core/viewer_preferences.cpp" line="483"/>
        <location filename="../src/core/viewer_preferences.cpp" line="540"/>
        <source>Previous folder/archive</source>
        <translation>前のフォルダー／アーカイブ</translation>
    </message>
    <message>
        <location filename="../src/core/viewer_preferences.cpp" line="485"/>
        <location filename="../src/core/viewer_preferences.cpp" line="543"/>
        <source>Next folder/archive</source>
        <translation>次のフォルダー／アーカイブ</translation>
    </message>
    <message>
        <location filename="../src/core/viewer_preferences.cpp" line="487"/>
        <location filename="../src/core/viewer_preferences.cpp" line="564"/>
        <source>Zoom in</source>
        <translation>拡大</translation>
    </message>
    <message>
        <location filename="../src/core/viewer_preferences.cpp" line="489"/>
        <location filename="../src/core/viewer_preferences.cpp" line="567"/>
        <source>Zoom out</source>
        <translation>縮小</translation>
    </message>
    <message>
        <location filename="../src/core/viewer_preferences.cpp" line="491"/>
        <location filename="../src/core/viewer_preferences.cpp" line="555"/>
        <source>Fit to window</source>
        <translation>ウィンドウに合わせる</translation>
    </message>
    <message>
        <location filename="../src/core/viewer_preferences.cpp" line="493"/>
        <location filename="../src/core/viewer_preferences.cpp" line="558"/>
        <source>Fit to width</source>
        <translation>幅に合わせる</translation>
    </message>
    <message>
        <location filename="../src/core/viewer_preferences.cpp" line="495"/>
        <location filename="../src/core/viewer_preferences.cpp" line="561"/>
        <source>Actual size</source>
        <translation>実際のサイズ</translation>
    </message>
    <message>
        <location filename="../src/core/viewer_preferences.cpp" line="497"/>
        <location filename="../src/core/viewer_preferences.cpp" line="570"/>
        <source>Toggle fullscreen</source>
        <translation>全画面表示を切り替え</translation>
    </message>
    <message>
        <location filename="../src/core/viewer_preferences.cpp" line="499"/>
        <location filename="../src/core/viewer_preferences.cpp" line="573"/>
        <source>Rotate clockwise</source>
        <translation>右に回転</translation>
    </message>
    <message>
        <location filename="../src/core/viewer_preferences.cpp" line="501"/>
        <location filename="../src/core/viewer_preferences.cpp" line="576"/>
        <source>Rotate counter-clockwise</source>
        <translation>左に回転</translation>
    </message>
    <message>
        <location filename="../src/core/viewer_preferences.cpp" line="503"/>
        <location filename="../src/core/viewer_preferences.cpp" line="579"/>
        <source>Flip horizontally</source>
        <translation>左右反転</translation>
    </message>
    <message>
        <location filename="../src/core/viewer_preferences.cpp" line="505"/>
        <location filename="../src/core/viewer_preferences.cpp" line="582"/>
        <source>Flip vertically</source>
        <translation>上下反転</translation>
    </message>
    <message>
        <location filename="../src/core/viewer_preferences.cpp" line="525"/>
        <source>Preferences</source>
        <translation>設定</translation>
    </message>
    <message>
        <location filename="../src/core/viewer_preferences.cpp" line="528"/>
        <source>Delete current file</source>
        <translation>現在のファイルを削除</translation>
    </message>
    <message>
        <location filename="../src/core/viewer_preferences.cpp" line="531"/>
        <source>Show EXIF information</source>
        <translation>EXIF 情報を表示</translation>
    </message>
    <message>
        <location filename="../src/core/viewer_preferences.cpp" line="546"/>
        <source>Stop slideshow</source>
        <translation>スライドショーを停止</translation>
    </message>
    <message numerus="yes">
        <location filename="../src/core/viewer_preferences.cpp" line="550"/>
        <source>Slideshow: %n second(s)</source>
        <translation>
            <numerusform>スライドショー: %n 秒</numerusform>
        </translation>
    </message>
    <message>
        <location filename="../src/core/viewer_preferences.cpp" line="585"/>
        <source>Escape / close action</source>
        <translation>Esc／閉じる操作</translation>
    </message>
    <message>
        <location filename="../src/core/viewer_preferences.cpp" line="519"/>
        <source>Open as new instance</source>
        <translation>新しいインスタンスで開く</translation>
    </message>
    <message>
        <location filename="../src/core/viewer_preferences.cpp" line="522"/>
        <source>Close</source>
        <translation>閉じる</translation>
    </message>
</context>
<context>
    <name>ArchivePasswordDialog</name>
    <message>
        <location filename="../src/window/archive_password_dialog.h"/>
        <source>Archive password</source>
        <translation>アーカイブのパスワード</translation>
    </message>
    <message>
        <location filename="../src/window/archive_password_dialog.h"/>
        <source>The previous password did not unlock this archive. Try another one.</source>
        <translation>前のパスワードではアーカイブを開けませんでした。別のパスワードを試してください。</translation>
    </message>
    <message>
        <location filename="../src/window/archive_password_dialog.h"/>
        <source>Enter the password for %1.</source>
        <translation>%1 のパスワードを入力してください。</translation>
    </message>
    <message>
        <location filename="../src/window/archive_password_dialog.h"/>
        <source>Password</source>
        <translation>パスワード</translation>
    </message>
    <message>
        <location filename="../src/window/archive_password_dialog.h"/>
        <source>Password:</source>
        <translation>パスワード:</translation>
    </message>
    <message>
        <location filename="../src/window/archive_password_dialog.h"/>
        <source>Show password</source>
        <translation>パスワードを表示</translation>
    </message>
    <message>
        <location filename="../src/window/archive_password_dialog.h"/>
        <source>Remember password until the application closes</source>
        <translation>アプリを終了するまでパスワードを記憶する</translation>
    </message>
    <message>
        <location filename="../src/window/archive_password_dialog.h"/>
        <source>Try this password for following archives</source>
        <translation>以降のアーカイブでもこのパスワードを試す</translation>
    </message>
</context>
<context>
    <name>LoadingIndicator</name>
    <message>
        <location filename="../src/window/loading_indicator.cpp"/>
        <source>%1 (%2 s)</source>
        <translation>%1（%2 秒）</translation>
    </message>
</context>
</TS>
