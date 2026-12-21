#!/usr/bin/env python3
"""Restore maintained integration/archive translations after Qt lupdate."""

from __future__ import annotations

from html import unescape
from pathlib import Path
import re
from xml.sax.saxutils import escape


LANGUAGES = ("hu", "ja", "de", "it")
TRANSLATIONS: dict[tuple[str, str], tuple[str, str, str, str]] = {
    ("CommandLine", "Optional image, folder, or archive paths; only the first is opened."):
        ("Opcionális kép-, mappa- vagy archívumútvonalak; csak az első nyílik meg.",
         "画像、フォルダー、またはアーカイブのパスを指定できます。開くのは最初のパスのみです。",
         "Optionale Bild-, Ordner- oder Archivpfade; nur der erste wird geöffnet.",
         "Percorsi facoltativi di immagini, cartelle o archivi; viene aperto solo il primo."),
    ("OsIntegration", "Available"): ("Elérhető", "利用可能", "Verfügbar", "Disponibile"),
    ("OsIntegration", "Enabled"): ("Engedélyezve", "有効", "Aktiviert", "Attivo"),
    ("OsIntegration", "Managed by package"): ("A csomag kezeli", "パッケージ管理", "Vom Paket verwaltet", "Gestito dal pacchetto"),
    ("OsIntegration", "Added by another tool"):
        ("Egy másik eszköz hozzáadta", "別のツールで追加済み", "Von einem anderen Werkzeug hinzugefügt", "Aggiunto da un altro strumento"),
    ("OsIntegration", "Another tool already added this AppImage to the applications menu (%1), so KetupaView does not add a second entry."):
        ("Egy másik eszköz már felvette ezt az AppImage-et az alkalmazásmenübe (%1), ezért a KetupaView nem ad hozzá második bejegyzést.",
         "別のツールがこのAppImageをすでにアプリケーションメニューに追加しているため（%1）、KetupaViewは2つ目の項目を追加しません。",
         "Ein anderes Werkzeug hat dieses AppImage bereits zum Anwendungsmenü hinzugefügt (%1), daher fügt KetupaView keinen zweiten Eintrag hinzu.",
         "Un altro strumento ha già aggiunto questa AppImage al menu delle applicazioni (%1), quindi KetupaView non aggiunge una seconda voce."),
    ("OsIntegration", "Another tool also added this AppImage to the applications menu (%1). Turn this off to keep only one entry."):
        ("Egy másik eszköz is felvette ezt az AppImage-et az alkalmazásmenübe (%1). Kapcsolja ki ezt, hogy csak egy bejegyzés maradjon.",
         "別のツールもこのAppImageをアプリケーションメニューに追加しています（%1）。項目を1つだけにするには、これをオフにしてください。",
         "Ein anderes Werkzeug hat dieses AppImage ebenfalls zum Anwendungsmenü hinzugefügt (%1). Schalten Sie dies aus, damit nur ein Eintrag bleibt.",
         "Anche un altro strumento ha aggiunto questa AppImage al menu delle applicazioni (%1). Disattiva questa opzione per tenere una sola voce."),
    ("OsIntegration", "Another tool already added this AppImage to the applications menu."):
        ("Egy másik eszköz már felvette ezt az AppImage-et az alkalmazásmenübe.",
         "別のツールがこのAppImageをすでにアプリケーションメニューに追加しています。",
         "Ein anderes Werkzeug hat dieses AppImage bereits zum Anwendungsmenü hinzugefügt.",
         "Un altro strumento ha già aggiunto questa AppImage al menu delle applicazioni."),
    ("OsIntegration", "Opening folders from the file manager menu is turned off."):
        ("A mappák megnyitása a fájlkezelő menüjéből ki van kapcsolva.",
         "ファイルマネージャーのメニューからフォルダーを開く機能はオフになっています。",
         "Das Öffnen von Ordnern über das Dateimanager-Menü ist ausgeschaltet.",
         "L'apertura delle cartelle dal menu del file manager è disattivata."),
    ("OsIntegration", "Opening ZIP, 7z and RAR archives from the file manager menu is turned off."):
        ("A ZIP-, 7z- és RAR-archívumok megnyitása a fájlkezelő menüjéből ki van kapcsolva.",
         "ファイルマネージャーのメニューからZIP、7z、RARアーカイブを開く機能はオフになっています。",
         "Das Öffnen von ZIP-, 7z- und RAR-Archiven über das Dateimanager-Menü ist ausgeschaltet.",
         "L'apertura degli archivi ZIP, 7z e RAR dal menu del file manager è disattivata."),
    ("OsIntegration", "Opening images, CBZ and CBR files from the file manager menu is turned off."):
        ("A képek, CBZ- és CBR-fájlok megnyitása a fájlkezelő menüjéből ki van kapcsolva.",
         "ファイルマネージャーのメニューから画像、CBZ、CBRファイルを開く機能はオフになっています。",
         "Das Öffnen von Bildern, CBZ- und CBR-Dateien über das Dateimanager-Menü ist ausgeschaltet.",
         "L'apertura di immagini e file CBZ e CBR dal menu del file manager è disattivata."),
    ("OsIntegration", "The file manager shows “View with KetupaView” for every selection. You can turn this group on in Preferences → OS Integration."):
        ("A fájlkezelő minden kijelölésnél megjeleníti a „Megtekintés a KetupaView alkalmazással” menüpontot. Ezt a csoportot a Beállítások → Operációs rendszer integráció oldalon kapcsolhatja be.",
         "ファイルマネージャーは、どの選択に対しても「KetupaViewで表示」を表示します。このグループは［設定］→［OS統合］でオンにできます。",
         "Der Dateimanager zeigt „Mit KetupaView anzeigen“ für jede Auswahl. Sie können diese Gruppe unter Einstellungen → Betriebssystemintegration einschalten.",
         "Il file manager mostra «Visualizza con KetupaView» per ogni selezione. Puoi attivare questo gruppo in Preferenze → Integrazione sistema operativo."),
    ("OsIntegration", "Open anyway"):
        ("Megnyitás mégis", "このまま開く", "Trotzdem öffnen", "Apri comunque"),
    ("OsIntegration", "Permission required"): ("Engedély szükséges", "アクセス許可が必要", "Berechtigung erforderlich", "Autorizzazione richiesta"),
    ("OsIntegration", "Repair needed"): ("Javítás szükséges", "修復が必要", "Reparatur erforderlich", "Riparazione necessaria"),
    ("OsIntegration", "Unsupported"): ("Nem támogatott", "非対応", "Nicht unterstützt", "Non supportato"),
    ("OsIntegration", "Registration conflict"): ("Regisztrációs ütközés", "登録の競合", "Registrierungskonflikt", "Conflitto di registrazione"),
    ("OsIntegration", "This integration file belongs to a different KetupaView installation."):
        ("Ez az integrációs fájl egy másik KetupaView-telepítéshez tartozik.", "この統合ファイルは別のKetupaViewインストールに属しています。", "Diese Integrationsdatei gehört zu einer anderen KetupaView-Installation.", "Questo file di integrazione appartiene a un'altra installazione di KetupaView."),
    ("OsIntegration", "The KetupaView integration ownership marker is invalid."):
        ("A KetupaView-integráció tulajdonosi jelölője érvénytelen.", "KetupaView統合の所有者マーカーが無効です。", "Die KetupaView-Eigentumsmarkierung der Integration ist ungültig.", "Il contrassegno di proprietà dell'integrazione KetupaView non è valido."),
    ("OsIntegration", "A file with that name is not owned by KetupaView."):
        ("Az ilyen nevű fájl nem a KetupaView tulajdona.", "同じ名前のファイルはKetupaViewの所有物ではありません。", "Eine Datei mit diesem Namen gehört nicht KetupaView.", "Un file con questo nome non appartiene a KetupaView."),
    ("OsIntegration", "A KetupaView integration file was edited; it was left unchanged."):
        ("A KetupaView integrációs fájlt módosították; változatlanul maradt.", "KetupaViewの統合ファイルが編集されているため、変更しませんでした。", "Eine KetupaView-Integrationsdatei wurde bearbeitet und unverändert gelassen.", "Un file di integrazione di KetupaView è stato modificato; è stato lasciato invariato."),
    ("OsIntegration", "Cannot create the user integration directory."):
        ("Nem hozható létre a felhasználói integrációs mappa.", "ユーザー統合用フォルダーを作成できません。", "Das Integrationsverzeichnis des Benutzers kann nicht erstellt werden.", "Impossibile creare la cartella di integrazione dell'utente."),
    ("OsIntegration", "Cannot set integration file permissions."):
        ("Nem állíthatók be az integrációs fájl engedélyei.", "統合ファイルのアクセス許可を設定できません。", "Die Berechtigungen der Integrationsdatei können nicht gesetzt werden.", "Impossibile impostare i permessi del file di integrazione."),
    ("OsIntegration", "A different icon already uses the KetupaView context-menu icon path; it was left unchanged."):
        ("Egy másik ikon használja a KetupaView helyi menüjének ikonjához tartozó útvonalat; változatlanul maradt.", "KetupaViewのコンテキストメニュー用アイコンパスは別のアイコンが使用しているため、変更しませんでした。", "Ein anderes Symbol verwendet bereits den Pfad des KetupaView-Kontextmenüsymbols und blieb unverändert.", "Un'altra icona usa già il percorso dell'icona del menu contestuale di KetupaView; è stata lasciata invariata."),
    ("OsIntegration", "Cannot create the user icon directory."):
        ("Nem hozható létre a felhasználói ikonmappa.", "ユーザーアイコンフォルダーを作成できません。", "Das Symbolverzeichnis des Benutzers kann nicht erstellt werden.", "Impossibile creare la cartella delle icone dell'utente."),
    ("OsIntegration", "Cannot set context-menu icon permissions."):
        ("Nem állíthatók be a helyi menü ikonjának engedélyei.", "コンテキストメニューアイコンのアクセス許可を設定できません。", "Die Berechtigungen des Kontextmenüsymbols können nicht gesetzt werden.", "Impossibile impostare i permessi dell'icona del menu contestuale."),
    ("OsIntegration", "The KetupaView context-menu icon was changed; it was left untouched."):
        ("A KetupaView helyi menüjének ikonja megváltozott; érintetlenül maradt.", "KetupaViewのコンテキストメニューアイコンが変更されているため、そのまま残しました。", "Das KetupaView-Kontextmenüsymbol wurde geändert und blieb unangetastet.", "L'icona del menu contestuale di KetupaView è cambiata; è stata lasciata intatta."),
    ("OsIntegration", "Cannot remove the KetupaView context-menu icon."):
        ("Nem távolítható el a KetupaView helyi menüjének ikonja.", "KetupaViewのコンテキストメニューアイコンを削除できません。", "Das KetupaView-Kontextmenüsymbol kann nicht entfernt werden.", "Impossibile rimuovere l'icona del menu contestuale di KetupaView."),
    ("OsIntegration", "A different icon already uses the KetupaView context-menu icon path; it was left unchanged."):
        ("Egy másik ikon használja a KetupaView helyi menüjének ikonjához tartozó útvonalat; változatlanul maradt.", "KetupaViewのコンテキストメニュー用アイコンパスは別のアイコンが使用しているため、変更しませんでした。", "Ein anderes Symbol verwendet bereits den Pfad des KetupaView-Kontextmenüsymbols und blieb unverändert.", "Un'altra icona usa già il percorso dell'icona del menu contestuale di KetupaView; è stata lasciata invariata."),
    ("OsIntegration", "Cannot create the user icon directory."):
        ("Nem hozható létre a felhasználói ikonmappa.", "ユーザーアイコンフォルダーを作成できません。", "Das Symbolverzeichnis des Benutzers kann nicht erstellt werden.", "Impossibile creare la cartella delle icone dell'utente."),
    ("OsIntegration", "Cannot set context-menu icon permissions."):
        ("Nem állíthatók be a helyi menü ikonjának engedélyei.", "コンテキストメニューアイコンのアクセス許可を設定できません。", "Die Berechtigungen des Kontextmenüsymbols können nicht gesetzt werden.", "Impossibile impostare i permessi dell'icona del menu contestuale."),
    ("OsIntegration", "The KetupaView context-menu icon was changed; it was left untouched."):
        ("A KetupaView helyi menüjének ikonja megváltozott; érintetlenül maradt.", "KetupaViewのコンテキストメニューアイコンが変更されているため、そのまま残しました。", "Das KetupaView-Kontextmenüsymbol wurde geändert und blieb unangetastet.", "L'icona del menu contestuale di KetupaView è cambiata; è stata lasciata intatta."),
    ("OsIntegration", "Cannot remove the KetupaView context-menu icon."):
        ("Nem távolítható el a KetupaView helyi menüjének ikonja.", "KetupaViewのコンテキストメニューアイコンを削除できません。", "Das KetupaView-Kontextmenüsymbol kann nicht entfernt werden.", "Impossibile rimuovere l'icona del menu contestuale di KetupaView."),
    ("OsIntegration", "Cannot remove the owned integration file."):
        ("Nem távolítható el a saját integrációs fájl.", "所有する統合ファイルを削除できません。", "Die eigene Integrationsdatei kann nicht entfernt werden.", "Impossibile rimuovere il file di integrazione di KetupaView."),
    ("OsIntegration", "The registered icon changed; it was left untouched."):
        ("A regisztrált ikon megváltozott; érintetlenül maradt.", "登録済みのアイコンが変更されているため、そのまま残しました。", "Das registrierte Symbol wurde geändert und bleibt unangetastet.", "L'icona registrata è cambiata; è stata lasciata intatta."),
    ("OsIntegration", "Cannot remove the registered icon."):
        ("Nem távolítható el a regisztrált ikon.", "登録済みのアイコンを削除できません。", "Das registrierte Symbol kann nicht entfernt werden.", "Impossibile rimuovere l'icona registrata."),
    ("OsIntegration", "The moved AppImage icon changed; it was left untouched."):
        ("Az áthelyezett AppImage ikonja megváltozott; érintetlenül maradt.", "移動したAppImageのアイコンが変更されているため、そのまま残しました。", "Das Symbol des verschobenen AppImage wurde geändert und blieb unangetastet.", "L'icona dell'AppImage spostata è cambiata; è stata lasciata intatta."),
    ("OsIntegration", "Cannot remove the moved AppImage icon."):
        ("Nem távolítható el az áthelyezett AppImage ikonja.", "移動したAppImageのアイコンを削除できません。", "Das Symbol des verschobenen AppImage kann nicht entfernt werden.", "Impossibile rimuovere l'icona dell'AppImage spostata."),
    ("OsIntegration", "An icon already exists at this integration path and is not owned by KetupaView."):
        ("Az integrációs útvonalon már van egy nem KetupaView-tulajdonú ikon.", "この統合パスにはKetupaViewが所有していないアイコンが既にあります。", "An diesem Integrationspfad gibt es bereits ein Symbol, das nicht KetupaView gehört.", "Nel percorso di integrazione esiste già un'icona non appartenente a KetupaView."),
    ("OsIntegration", "The KetupaView application icon is unavailable."):
        ("A KetupaView alkalmazásikon nem érhető el.", "KetupaViewのアプリアイコンを利用できません。", "Das KetupaView-Anwendungssymbol ist nicht verfügbar.", "L'icona dell'applicazione KetupaView non è disponibile."),
    ("OsIntegration", "A different icon already uses this integration name."):
        ("Másik ikon használja ezt az integrációs nevet.", "別のアイコンがこの統合名を使用しています。", "Ein anderes Symbol verwendet bereits diesen Integrationsnamen.", "Un'altra icona usa già questo nome di integrazione."),
    ("OsIntegration", "The user desktop-entry cache could not be refreshed; restart the desktop session if Open With does not show KetupaView."):
        ("Nem sikerült frissíteni a felhasználói asztali bejegyzések gyorsítótárát; ha a Megnyitás ezzel menüben nem jelenik meg a KetupaView, indítsa újra az asztali munkamenetet.", "ユーザーのデスクトップエントリーキャッシュを更新できませんでした。「アプリで開く」にKetupaViewが表示されない場合は、デスクトップセッションを再起動してください。", "Der Desktop-Eintrag-Cache des Benutzers konnte nicht aktualisiert werden. Starten Sie die Sitzung neu, falls KetupaView nicht unter „Öffnen mit“ erscheint.", "Impossibile aggiornare la cache delle voci desktop dell'utente; riavviare la sessione desktop se KetupaView non appare in Apri con."),
    ("OsIntegration", "Host menu writes are not enabled for this sandbox package."):
        ("Ehhez a sandboxcsomaghoz nincs engedélyezve a gazdarendszer menüinek írása.", "このサンドボックスパッケージではホストメニューへの書き込みは有効ではありません。", "Für dieses Sandbox-Paket sind Schreibzugriffe auf Hostmenüs nicht aktiviert.", "Per questo pacchetto sandbox non sono abilitati i permessi di scrittura nei menu dell'host."),
    ("OsIntegration", "Snap host menu writes require unapproved personal-files access."):
        ("A Snap gazdamenüinek írásához nem jóváhagyott personal-files hozzáférés kellene.", "Snapからホストメニューへ書き込むには未承認のpersonal-filesアクセスが必要です。", "Schreibzugriff auf Snap-Hostmenüs würde einen nicht genehmigten personal-files-Zugriff erfordern.", "La scrittura nei menu host da Snap richiederebbe un accesso personal-files non approvato."),
    ("OsIntegration", "The package owns the Open With desktop entry; KetupaView does not change the default app."):
        ("Az Open With asztali bejegyzést a csomag kezeli; a KetupaView nem módosítja az alapértelmezett alkalmazást.", "Open Withのデスクトップエントリーはパッケージが管理します。KetupaViewは既定のアプリを変更しません。", "Der Open-With-Desktophinweis gehört zum Paket; KetupaView ändert die Standardanwendung nicht.", "La voce desktop Open With è gestita dal pacchetto; KetupaView non cambia l'app predefinita."),
    ("OsIntegration", "The application launcher could not be located."):
        ("Az alkalmazásindító nem található.", "アプリケーションランチャーが見つかりません。", "Der Anwendungsstarter wurde nicht gefunden.", "Impossibile trovare il launcher dell'applicazione."),
    ("OsIntegration", "Registers an Open With candidate only; it never sets the default app."):
        ("Csak Open With lehetőségként regisztrálja; nem állítja be alapértelmezettnek.", "Open Withの候補として登録するだけで、既定のアプリには設定しません。", "Registriert KetupaView nur als Open-With-Auswahl und legt es nicht als Standard fest.", "Registra KetupaView solo tra le opzioni Open With e non la imposta come predefinita."),
    ("OsIntegration", "A moved AppImage registration was found; enabling this entry will replace only its stale owned files."):
        ("A rendszer áthelyezett AppImage-regisztrációt talált; a bejegyzés engedélyezése csak az elavult, saját fájlokat cseréli le.", "移動前のAppImage登録が見つかりました。この項目を有効にすると、古い所有ファイルのみを置き換えます。", "Eine Registrierung eines verschobenen AppImage wurde gefunden. Beim Aktivieren werden nur dessen veraltete eigene Dateien ersetzt.", "È stata trovata la registrazione di un'AppImage spostata; abilitando questa voce verranno sostituiti solo i suoi file obsoleti."),
    ("OsIntegration", "This package cannot safely write the required host file-manager metadata."):
        ("Ez a csomag nem írhatja biztonságosan a szükséges gazdafájlrendszer-kezelő metaadatokat.", "このパッケージから必要なホストファイルマネージャーのメタデータへ安全に書き込めません。", "Dieses Paket kann die erforderlichen Host-Dateimanager-Metadaten nicht sicher schreiben.", "Questo pacchetto non può scrivere in sicurezza i metadati richiesti del file manager host."),
    ("OsIntegration", "Missing menu entries: %1. Turn this option off and on to repair them."):
        ("Hiányzó menübejegyzések: %1. A javításhoz kapcsolja ki, majd be ezt a beállítást.", "不足しているメニュー項目: %1。修復するには、このオプションを一度オフにしてからオンにしてください。", "Fehlende Menüeinträge: %1. Schalten Sie diese Option aus und wieder ein, um sie zu reparieren.", "Voci di menu mancanti: %1. Disattivare e riattivare questa opzione per ripararle."),
    ("OsIntegration", "Adds per-user Dolphin, Nemo, Nautilus and Caja menu actions; Nautilus and Caja list them under Scripts."):
        ("Felhasználónkénti Dolphin-, Nemo-, Nautilus- és Caja-műveleteket ad hozzá; a Nautilus és a Caja a Parancsfájlok alatt jeleníti meg őket.", "ユーザーごとのDolphin、Nemo、Nautilus、Cajaメニュー項目を追加します。NautilusとCajaでは「スクリプト」内に表示されます。", "Fügt benutzerspezifische Aktionen für Dolphin, Nemo, Nautilus und Caja hinzu; Nautilus und Caja zeigen sie unter „Skripte“.", "Aggiunge azioni per utente a Dolphin, Nemo, Nautilus e Caja; Nautilus e Caja le elencano in Script."),
    ("OsIntegration", "Optional host Dolphin, Nemo, Nautilus and Caja actions; they launch the Flatpak via file forwarding. Removing this Flatpak does not automatically remove these files."):
        ("Választható Dolphin-, Nemo-, Nautilus- és Caja-műveletek a gazdarendszeren; a Flatpakot fájltovábbítással indítják. A Flatpak eltávolítása nem törli automatikusan ezeket a fájlokat.", "ホスト側の Dolphin／Nemo／Nautilus／Caja に追加する任意のアクションです。ファイル転送を使って Flatpak を起動します。この Flatpak を削除しても、これらのファイルは自動的には削除されません。", "Optionale Dolphin-, Nemo-, Nautilus- und Caja-Aktionen auf dem Hostsystem; sie starten das Flatpak per Dateiweiterleitung. Beim Entfernen dieses Flatpaks werden diese Dateien nicht automatisch gelöscht.", "Azioni facoltative di Dolphin, Nemo, Nautilus e Caja sul sistema host; avviano il Flatpak tramite l'inoltro dei file. La rimozione di questo Flatpak non elimina automaticamente questi file."),
    ("OsIntegration", "File-handler metadata is managed by the package or sandbox policy."):
        ("A fájltársítási metaadatokat a csomag vagy a sandbox szabályzata kezeli.", "ファイルハンドラーのメタデータはパッケージまたはサンドボックスポリシーが管理します。", "Die Dateizuordnungsmetadaten werden vom Paket oder der Sandbox-Richtlinie verwaltet.", "I metadati dell'associazione file sono gestiti dal pacchetto o dai criteri sandbox."),
    ("OsIntegration", "Host file-manager integration is not available for this sandbox package."):
        ("A gazdagép fájlkezelő-integrációja nem érhető el ehhez a sandboxcsomaghoz.", "このサンドボックスパッケージではホストファイルマネージャーとの統合を利用できません。", "Die Host-Dateimanager-Integration ist für dieses Sandbox-Paket nicht verfügbar.", "L'integrazione con il file manager host non è disponibile per questo pacchetto sandbox."),
    ("OsIntegration", "No Flatpak application ID or package-exported handler metadata has been approved for this build."):
        ("Ehhez a buildhez nincs jóváhagyva Flatpak-alkalmazásazonosító vagy csomag által exportált kezelő-metaadat.", "このビルドではFlatpakアプリIDおよびパッケージが提供するハンドラーメタデータが未承認です。", "Für diesen Build wurden weder eine Flatpak-Anwendungs-ID noch paketexportierte Handler-Metadaten freigegeben.", "Per questa build non sono stati approvati un ID applicazione Flatpak né metadati del gestore esportati dal pacchetto."),
    ("OsIntegration", "Snap package metadata is not shipped; this build does not claim a confined Snap handler."):
        ("Snap-csomagmetaadat nem része ennek a buildnek; ez a build nem állítja, hogy támogatott a Snap-kezelő.", "Snapパッケージのメタデータは含まれていません。このビルドではSnapのハンドラーをサポートしません。", "Snap-Paketmetadaten sind nicht enthalten; dieser Build beansprucht keinen Handler für ein eingeschränktes Snap.", "I metadati del pacchetto Snap non sono inclusi; questa build non dichiara un gestore Snap confinato."),
    ("OsIntegration", "Host metadata paths and narrow writable permissions have not been verified for Flatpak."):
        ("A gazdagép metaadatútvonalait és a szűk írási engedélyeket nem ellenőriztük Flatpak alatt.", "Flatpakでのホストメタデータのパスと限定的な書き込み権限は未検証です。", "Host-Metadatenpfade und eng begrenzte Schreibberechtigungen wurden für Flatpak nicht geprüft.", "I percorsi dei metadati host e i permessi di scrittura limitati non sono stati verificati per Flatpak."),
    ("OsIntegration", "Strict Snap confinement does not grant host menu writes; personal-files access needs store approval."):
        ("A szigorú Snap-elkülönítés nem engedélyezi a gazdamenük írását; a personal-files hozzáféréshez áruházi jóváhagyás kell.", "Snapの厳格な隔離ではホストメニューへの書き込みは許可されません。personal-filesアクセスにはストアの承認が必要です。", "Die strikte Snap-Abschirmung erlaubt keine Schreibzugriffe auf Hostmenüs; personal-files-Zugriff benötigt eine Store-Freigabe.", "Il confinamento rigoroso di Snap non consente di scrivere nei menu host; l'accesso personal-files richiede l'approvazione dello store."),
    ("OsIntegration", "Windows registration failed (registry status %1)."):
        ("A Windows-regisztráció nem sikerült (a rendszerleíró adatbázis állapota: %1).", "Windowsへの登録に失敗しました（レジストリ状態: %1）。", "Die Windows-Registrierung ist fehlgeschlagen (Registrierungsstatus %1).", "Registrazione Windows non riuscita (stato del registro %1)."),
    ("OsIntegration", "A Windows context-menu entry is not owned by this KetupaView installation."):
        ("A Windows helyi menü bejegyzése nem ehhez a KetupaView-telepítéshez tartozik.", "Windowsのコンテキストメニュー項目はこのKetupaViewインストールの所有物ではありません。", "Ein Windows-Kontextmenüeintrag gehört nicht zu dieser KetupaView-Installation.", "Una voce del menu contestuale di Windows non appartiene a questa installazione di KetupaView."),
    ("OsIntegration", "A Windows context-menu entry already exists and was left unchanged."):
        ("Már létezik Windows helyi menü bejegyzés; változatlanul maradt.", "Windowsのコンテキストメニュー項目が既にあるため、変更しませんでした。", "Ein Windows-Kontextmenüeintrag ist bereits vorhanden und blieb unverändert.", "Una voce del menu contestuale di Windows esiste già ed è stata lasciata invariata."),
    ("OsIntegration", "Could not verify ownership of the Windows context-menu entry."):
        ("Nem sikerült ellenőrizni a Windows helyi menü bejegyzésének tulajdonosát.", "Windowsのコンテキストメニュー項目の所有者を確認できませんでした。", "Der Eigentümer des Windows-Kontextmenüeintrags konnte nicht überprüft werden.", "Impossibile verificare il proprietario della voce del menu contestuale di Windows."),
    ("OsIntegration", "View with KetupaView"):
        ("Megtekintés a KetupaView alkalmazással", "KetupaViewで表示", "Mit KetupaView anzeigen", "Visualizza con KetupaView"),
    ("OsIntegration", "KetupaView needs a local file or folder selection."):
        ("A KetupaView használatához helyi fájlt vagy mappát kell kijelölni.", "KetupaViewを使うにはローカルのファイルまたはフォルダーを選択してください。", "KetupaView benötigt eine lokale Datei- oder Ordnerauswahl.", "KetupaView richiede la selezione di un file o una cartella locale."),
    ("OsIntegration", "Image, CBZ and CBR handlers are managed by the KetupaView installer."):
        ("A kép-, CBZ- és CBR-kezelőket a KetupaView telepítője kezeli.", "画像、CBZ、CBRのハンドラーはKetupaViewインストーラーが管理します。", "Bild-, CBZ- und CBR-Zuordnungen werden vom KetupaView-Installationsprogramm verwaltet.", "Le associazioni per immagini, CBZ e CBR sono gestite dal programma di installazione di KetupaView."),
    ("OsIntegration", "The registered application value changed; it was left untouched."):
        ("A regisztrált alkalmazás értéke megváltozott; érintetlenül maradt.", "登録済みアプリケーションの値が変更されているため、そのまま残しました。", "Der Wert der registrierten Anwendung wurde geändert und blieb unangetastet.", "Il valore dell'applicazione registrata è cambiato; è stato lasciato intatto."),
    ("OsIntegration", "A KetupaView ProgID was modified by another owner; it was left untouched."):
        ("Egy másik tulajdonos módosította a KetupaView ProgID-t; érintetlenül maradt.", "KetupaViewのProgIDが別の所有者によって変更されているため、そのまま残しました。", "Eine KetupaView-ProgID wurde von einem anderen Eigentümer geändert und blieb unangetastet.", "Un ProgID di KetupaView è stato modificato da un altro proprietario; è stato lasciato intatto."),
    ("OsIntegration", "Could not remove an owned Windows image-handler entry."):
        ("Nem távolítható el a saját Windows képkezelő-bejegyzés.", "所有するWindows画像ハンドラー項目を削除できませんでした。", "Ein eigener Windows-Bildhandler-Eintrag konnte nicht entfernt werden.", "Impossibile rimuovere una voce del gestore immagini Windows di KetupaView."),
    ("OsIntegration", "The registered application name belongs to another registration."):
        ("A regisztrált alkalmazás neve egy másik regisztrációhoz tartozik.", "登録済みアプリケーション名は別の登録に使われています。", "Der Name der registrierten Anwendung gehört zu einer anderen Registrierung.", "Il nome dell'applicazione registrata appartiene a un'altra registrazione."),
    ("OsIntegration", "A KetupaView ProgID name is already owned by another registration."):
        ("Egy másik regisztráció már birtokolja ezt a KetupaView ProgID-nevet.", "このKetupaView ProgID名は別の登録が既に所有しています。", "Dieser KetupaView-ProgID-Name gehört bereits zu einer anderen Registrierung.", "Il nome ProgID di KetupaView è già utilizzato da un'altra registrazione."),
    ("OsIntegration", "Could not add an Open With image-handler entry."):
        ("Nem sikerült hozzáadni az Open With képkezelő-bejegyzést.", "Open Withの画像ハンドラー項目を追加できませんでした。", "Der Open-With-Bildhandler-Eintrag konnte nicht hinzugefügt werden.", "Impossibile aggiungere l'associazione immagini a Open With."),
    ("OsIntegration", "Could not record the portable registration owner."):
        ("Nem sikerült rögzíteni a hordozható regisztráció tulajdonosát.", "ポータブル登録の所有者を記録できませんでした。", "Der Eigentümer der portablen Registrierung konnte nicht gespeichert werden.", "Impossibile registrare il proprietario della registrazione portatile."),
    ("OsIntegration", "A stale portable registration contains a modified ProgID; it was left untouched."):
        ("Az elavult hordozható regisztráció módosított ProgID-t tartalmaz; érintetlenül maradt.", "古いポータブル登録のProgIDが変更されているため、そのまま残しました。", "Eine veraltete portable Registrierung enthält eine geänderte ProgID und blieb unangetastet.", "Una registrazione portatile obsoleta contiene un ProgID modificato; è stata lasciata intatta."),
    ("OsIntegration", "A stale portable ProgID command was modified; it was left untouched."):
        ("Az elavult hordozható ProgID parancsot módosították; érintetlenül maradt.", "古いポータブルProgIDのコマンドが変更されているため、そのまま残しました。", "Der Befehl einer veralteten portablen ProgID wurde geändert und blieb unangetastet.", "Il comando di un ProgID portatile obsoleto è stato modificato; è stato lasciato intatto."),
    ("OsIntegration", "Could not remove a stale portable image-handler entry."):
        ("Nem távolítható el az elavult hordozható képkezelő-bejegyzés.", "古いポータブル画像ハンドラー項目を削除できませんでした。", "Ein veralteter portabler Bildhandler-Eintrag konnte nicht entfernt werden.", "Impossibile rimuovere una voce obsoleta del gestore immagini portatile."),
    ("OsIntegration", "Could not remove stale portable application capabilities."):
        ("Nem távolíthatók el az elavult hordozható alkalmazás-képességek.", "古いポータブルアプリの機能登録を削除できませんでした。", "Veraltete portable Anwendungskapazitäten konnten nicht entfernt werden.", "Impossibile rimuovere le funzionalità dell'applicazione portatile obsolete."),
    ("OsIntegration", "A moved portable registration was found; enabling this entry will remove only stale records whose executable is missing."):
        ("Áthelyezett hordozható regisztráció található; a bejegyzés bekapcsolása csak a hiányzó futtatható fájlhoz tartozó elavult adatokat távolítja el.", "移動前のポータブル登録が見つかりました。この項目を有効にすると、実行ファイルが存在しない古い登録のみを削除します。", "Eine verschobene portable Registrierung wurde gefunden. Beim Aktivieren werden nur veraltete Einträge entfernt, deren Programmdatei fehlt.", "È stata trovata una registrazione portatile spostata; abilitando questa voce verranno rimossi solo i record obsoleti con eseguibile mancante."),
    ("OsIntegration", "A moved portable Explorer verb was found; enabling this group will remove only stale entries whose executable is missing."):
        ("Áthelyezett hordozható Explorer-művelet található; a csoport bekapcsolása csak a hiányzó futtatható fájlhoz tartozó elavult bejegyzéseket távolítja el.", "移動前のExplorerコマンドが見つかりました。このグループを有効にすると、実行ファイルが存在しない古い項目のみを削除します。", "Ein verschobener portabler Explorer-Befehl wurde gefunden. Beim Aktivieren der Gruppe werden nur Einträge mit fehlender Programmdatei entfernt.", "È stato trovato un verbo Explorer portatile spostato; abilitando il gruppo verranno rimossi solo gli elementi con eseguibile mancante."),
    ("OsIntegration", "A stale Explorer verb was modified; it was left untouched."):
        ("Az elavult Explorer-műveletet módosították; érintetlenül maradt.", "古いExplorerコマンドが変更されているため、そのまま残しました。", "Ein veralteter Explorer-Befehl wurde geändert und blieb unangetastet.", "Un verbo Explorer obsoleto è stato modificato; è stato lasciato intatto."),
    ("OsIntegration", "Could not remove a stale owned Explorer verb."):
        ("Nem távolítható el az elavult, saját Explorer-művelet.", "所有する古いExplorerコマンドを削除できませんでした。", "Ein eigener veralteter Explorer-Befehl konnte nicht entfernt werden.", "Impossibile rimuovere un verbo Explorer obsoleto di KetupaView."),
    ("OsIntegration", "Image, CBZ and CBR Open With registration is managed by the installer."):
        ("A képek, CBZ és CBR Open With-regisztrációját a telepítő kezeli.", "画像、CBZ、CBRのOpen With登録はインストーラーが管理します。", "Die Open-With-Registrierung für Bilder, CBZ und CBR wird vom Installationsprogramm verwaltet.", "La registrazione Open With per immagini, CBZ e CBR è gestita dal programma di installazione."),
    ("OsIntegration", "Registers an Open With candidate only; the user's default and UserChoice are never written."):
        ("Csak Open With lehetőségként regisztrálja; a felhasználói alapértelmezett beállítást és a UserChoice értéket nem írja.", "Open Withの候補として登録するだけで、既定のアプリやUserChoiceは変更しません。", "Registriert nur eine Open-With-Auswahl; Standardanwendung und UserChoice werden nie geändert.", "Registra solo un'opzione Open With; non modifica mai l'app predefinita né UserChoice."),
    ("OsIntegration", "Uses a per-user legacy Explorer verb. Windows 11 shows it under Show more options; multi-selection behavior still needs VM verification."):
        ("Felhasználónkénti régi Explorer-műveletet használ. Windows 11 alatt a További lehetőségek menüben látható; a többes kijelölés működését még virtuális gépen kell ellenőrizni.", "ユーザーごとの従来型Explorerコマンドを使用します。Windows 11では「その他のオプションを表示」にあります。複数選択の動作はVMでの確認が必要です。", "Verwendet einen benutzerspezifischen klassischen Explorer-Befehl. Unter Windows 11 erscheint er bei „Weitere Optionen anzeigen“; Mehrfachauswahl muss noch in einer VM geprüft werden.", "Usa un verbo Explorer classico per utente. In Windows 11 appare in Mostra altre opzioni; il comportamento con selezioni multiple va ancora verificato in una VM."),
    ("OsIntegrationPage", "Make KetupaView available for images, CBZ and CBR"):
        ("A KetupaView legyen elérhető képekhez, CBZ- és CBR-fájlokhoz", "画像、CBZ、CBRでKetupaViewを使用可能にする", "KetupaView für Bilder, CBZ und CBR verfügbar machen", "Rendi KetupaView disponibile per immagini, CBZ e CBR"),
    ("OsIntegrationPage", "File associations"):
        ("Fájltársítások", "ファイルの関連付け", "Dateizuordnungen", "Associazioni file"),
    ("OsIntegrationPage", "Context menu"):
        ("Helyi menü", "コンテキストメニュー", "Kontextmenü", "Menu contestuale"),
    ("OsIntegrationPage", "Images, CBZ and CBR"):
        ("Képek, CBZ és CBR", "画像、CBZ、CBR", "Bilder, CBZ und CBR", "Immagini, CBZ e CBR"),
    ("OsIntegrationPage", "ZIP, 7z and RAR"):
        ("ZIP, 7z és RAR", "ZIP、7z、RAR", "ZIP, 7z und RAR", "ZIP, 7z e RAR"),
    ("OsIntegrationPage", "Folders"):
        ("Mappák", "フォルダー", "Ordner", "Cartelle"),
    ("OsIntegrationPage", "File associations make KetupaView an available Open With choice; they do not change the default app. ZIP, 7z and RAR are context-menu-only."):
        ("A fájltársításokkal a KetupaView választható lesz a Megnyitás ezzel menüben; az alapértelmezett alkalmazás nem változik. A ZIP, 7z és RAR csak a helyi menüben érhető el.", "ファイルの関連付けによりKetupaViewが「アプリで開く」の候補になりますが、既定のアプリは変更しません。ZIP、7z、RARはコンテキストメニューのみです。", "Dateizuordnungen machen KetupaView unter „Öffnen mit“ verfügbar, ändern aber nicht die Standardanwendung. ZIP, 7z und RAR sind nur im Kontextmenü verfügbar.", "Le associazioni rendono KetupaView disponibile in Apri con senza cambiare l'app predefinita. ZIP, 7z e RAR sono disponibili solo nel menu contestuale."),
    ("MainWindow", "ZIP / CBZ / 7z / RAR / CBR archives (*.zip *.cbz *.7z *.rar *.cbr)"):
        ("ZIP / CBZ / 7z / RAR / CBR-archívumok (*.zip *.cbz *.7z *.rar *.cbr)", "ZIP / CBZ / 7z / RAR / CBR アーカイブ (*.zip *.cbz *.7z *.rar *.cbr)", "ZIP-/CBZ-/7z-/RAR-/CBR-Archive (*.zip *.cbz *.7z *.rar *.cbr)", "Archivi ZIP / CBZ / 7z / RAR / CBR (*.zip *.cbz *.7z *.rar *.cbr)"),
    ("ImageDecoder", "Archive changed since its images were listed"):
        ("Az archívum megváltozott a képek listázása óta", "画像の一覧作成後にアーカイブが変更されました", "Das Archiv wurde geändert, seit die Bilder aufgelistet wurden", "L'archivio è stato modificato dopo l'elenco delle immagini"),
    ("ImageDecoder", "Archive changed while an image was being read"):
        ("Az archívum megváltozott a kép olvasása közben", "画像の読み取り中にアーカイブが変更されました", "Das Archiv wurde während des Lesens eines Bildes geändert", "L'archivio è cambiato durante la lettura di un'immagine"),
    ("ArchiveErrors", "Encrypted RAR entries are not supported"):
        ("A titkosított RAR-bejegyzések nem támogatottak", "暗号化されたRARエントリーには対応していません", "Verschlüsselte RAR-Einträge werden nicht unterstützt", "Le voci RAR cifrate non sono supportate"),
    ("ArchiveErrors", "Multi-volume RAR archives are not supported"):
        ("A többkötetes RAR-archívumok nem támogatottak", "分割ボリュームRARアーカイブには対応していません", "RAR-Archive mit mehreren Volumes werden nicht unterstützt", "Gli archivi RAR multi-volume non sono supportati"),
    ("ArchiveErrors", "Could not validate RAR5 archive metadata"):
        ("A RAR5-archívum metaadatait nem sikerült ellenőrizni", "RAR5アーカイブのメタデータを検証できませんでした", "Die RAR5-Archivmetadaten konnten nicht überprüft werden", "Impossibile convalidare i metadati dell'archivio RAR5"),
    ("OsIntegrationPage", "Integration status is unavailable."):
        ("Az integráció állapota nem érhető el.", "統合状態を取得できません。", "Der Integrationsstatus ist nicht verfügbar.", "Lo stato dell'integrazione non è disponibile."),
    ("OsIntegrationPage", "%1 — %2"):
        ("%1 — %2", "%1 — %2", "%1 — %2", "%1 — %2"),
    ("OsIntegrationPage", "%1: %2"):
        ("%1: %2", "%1: %2", "%1: %2", "%1: %2"),
    ("OsIntegrationPage", "Checking the current integration state…"):
        ("Az integráció aktuális állapotának ellenőrzése…", "現在の統合状態を確認しています…", "Der aktuelle Integrationsstatus wird geprüft…", "Verifica dello stato attuale dell'integrazione…"),
    ("OsIntegrationPage", "Applying the integration changes…"):
        ("Az integrációs módosítások alkalmazása…", "統合の変更を適用しています…", "Die Integrationsänderungen werden angewendet…", "Applicazione delle modifiche all'integrazione…"),
    ("OsIntegrationPage", "Some integration changes were not applied. Current OS state was re-read; partial changes may already be active.\n%1"):
        ("Nem minden integrációs módosítás alkalmazható. Az aktuális operációsrendszer-állapot újbóli lekérdezése megtörtént; részleges módosítások már aktívak lehetnek.\n%1", "一部の統合設定を適用できませんでした。OSの現在の状態を再確認しました。一部の変更は既に有効な場合があります。\n%1", "Einige Integrationsänderungen wurden nicht angewendet. Der aktuelle Betriebssystemstatus wurde erneut gelesen; Teiländerungen können bereits aktiv sein.\n%1", "Alcune modifiche all'integrazione non sono state applicate. Lo stato attuale del sistema è stato riletto; alcune modifiche potrebbero essere già attive.\n%1"),
    ("PreferencesDialog", "OS Integration"):
        ("Operációs rendszer integráció", "OS統合", "Betriebssystemintegration", "Integrazione sistema operativo"),
}


def replace_context(text: str, context_name: str, language_index: int) -> tuple[str, int]:
    context_pattern = re.compile(r"<context>.*?<name>" + re.escape(context_name) +
                                 r"</name>.*?</context>", re.DOTALL)
    block_match = context_pattern.search(text)
    if block_match is None:
        return text, 0
    block = block_match.group(0)
    changed = 0
    message_pattern = re.compile(r"<message>.*?</message>", re.DOTALL)

    def update_message(match: re.Match[str]) -> str:
        nonlocal changed
        message = match.group(0)
        source_match = re.search(r"<source>(.*?)</source>", message, re.DOTALL)
        if source_match is None:
            return message
        source = unescape(source_match.group(1))
        translations = TRANSLATIONS.get((context_name, source))
        if translations is None:
            return message
        safe = escape(translations[language_index])
        updated, count = re.subn(r'<translation(?: type="unfinished")?></translation>',
                                 f"<translation>{safe}</translation>", message, count=1)
        if count:
            changed += 1
            return updated
        return message

    block = message_pattern.sub(update_message, block)
    return text[:block_match.start()] + block + text[block_match.end():], changed


def main() -> int:
    root = Path(__file__).resolve().parents[1] / "translations"
    total = 0
    for index, language in enumerate(LANGUAGES):
        path = root / f"ketupaview_{language}.ts"
        with path.open("r", encoding="utf-8", newline="") as catalog:
            text = catalog.read()
        changed_for_language = 0
        for context in {key[0] for key in TRANSLATIONS}:
            text, changed = replace_context(text, context, index)
            changed_for_language += changed
        path.write_text(text, encoding="utf-8", newline="")
        total += changed_for_language
        print(f"{language}: filled {changed_for_language} maintained translations")
    if total == 0:
        print("No unfinished OS-integration translations needed filling.")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
