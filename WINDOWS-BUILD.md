# Juggluco auf Windows bauen (Stand 14.09.2026, Basis 11.0.2 = upstream 23ebeaa8)

Jaap baut auf Linux; auf Windows sind einmalig diese Schritte noetig. Ergebnis-Variante:
`:Common:assembleMobileLibre3SiDexNogoogleDebug` (Handy, Libre 2/3 + Sibionics + Dexcom,
Debug = eigene App-ID `tk.glucodata.debug`, laeuft NEBEN dem offiziellen Juggluco).

## Toolchain
- JDK: Android Studio JBR (`JAVA_HOME=C:\Program Files\Android\Android Studio\jbr`)
- NDK: Pin `ndkver` in `Common/build.gradle` (NICHT gradle.properties — die wird von der
  lokalen `def ndkver` ueberschattet). Stand 11.0.2: **30.0.16138531**. Fehlt das Pin-NDK,
  installiert AGP es beim ersten Build selbst (SDK-Lizenz muss akzeptiert sein).
- CMake **4.1.2** (Pin `CMAKEVERSION` in `Common/build.gradle`), per SDK Manager
- `local.properties`: NUR `sdk.dir=C:/Users/<user>/AppData/Local/Android/Sdk`
  (Vorwaertsschraegstriche! Jaaps eingecheckte Version traegt seine Linux-Pfade;
  lokal ueberschreiben, per `git update-index --skip-worktree local.properties` stillgelegt)

## Einmalige Repo-Reparaturen (nicht committet, nach frischem Clone wiederholen)
1. **Symlinks**: das Repo enthaelt ~75 Git-Symlinks (mode 120000), die Windows ohne
   Developer Mode als Textdateien auscheckt -> Build bricht mit "file name must end
   with .xml" o.ae. Fix: jede Symlink-Datei durch Kopie ihres Ziels ersetzen:
   ```bash
   git ls-files -s | awk '$1=="120000"{print $4}' > /tmp/links.txt
   while read -r f; do t=$(cat "$f"); d=$(dirname "$f");
     [ -e "$d/$t" ] && rm "$f" && cp -r "$d/$t" "$f"; done < /tmp/links.txt
   ```
   (Einige Ziele fehlen — alle nur fuer wear/small-Flavors, fuer mobile egal.)
2. **Submodul**: `git submodule update --init --recursive` (libjuice).

## Committete Windows-Anpassung (dieser Branch)
`Common/src/main/cpp/CMakeLists.txt` + `cmake/skip_rtlpp.cmake`: das rtlpp-Hostwerkzeug
(braucht Host-Ninja/Compiler/ICU) wird auf Windows-Hosts uebersprungen; die arabische
Textdatei wird stattdessen mit Identitaets-Makros (`RTL`/`RTLFMT`) und `u8`/`u8R`-
Prefix-Strip durchgereicht. Einzige Folge: arabische UI-Labels rendern in Lese- statt
Darstellungsreihenfolge. Alle anderen Sprachen unberuehrt.

Der Build schreibt dabei `Common/src/main/cpp/curve/arjugglucotextgen.cpp` (eingecheckte,
upstream generierte Datei) lokal neu; sie steht deshalb auf skip-worktree. Aendert upstream
diese Datei, blockiert sie einen Merge: vorher
`git update-index --no-skip-worktree <datei>` + `git checkout -- <datei>`, nach dem Merge-
Commit wieder `git update-index --skip-worktree <datei>`.

## Eigener Release-Kanal (stabile Signatur, seit 30.08.2026)
Upstream signiert ALLE Buildtypen (auch debug) mit `signingConfigs.alg`; ohne eigene
Konfiguration faellt das auf den eingecheckten `everyone.keystore` mit oeffentlich
bekanntem Passwort zurueck — fuer den Produktivkanal ungeeignet (jeder koennte ein
"Update" bauen). Der Upstream-Mechanismus liest stattdessen vier Properties aus
`~/.gradle/gradle.properties`:
```
thepassword = <secret>
thekeyalias = jugglucotoni
thekeypassword = <secret>
thekeyfile = C:/Users/toniu/keystores/juggluco-toni.jks
```
- Keystore: `C:\Users\toniu\keystores\juggluco-toni.jks` (RSA 4096, Alias `jugglucotoni`,
  Zert-SHA256 `EE:50:82:A0:AD:B8:A3:71:87:CF:CC:B4:3F:AA:74:53:BE:93:CB:31:BC:8B:32:EE:9F:F8:B8:E8:DF:3A:D4:05`).
- **BACKUP-PFLICHT: Keystore-Datei UND `~/.gradle/gradle.properties` extern sichern.**
  Ohne den Schluessel ist kein In-place-Update der installierten App mehr moeglich
  (Neuinstallation = Bonding-/Datenverlust). Keystore und Passwoerter gehoeren NIE ins Repo.
- Der debug-Buildtype traegt das Versionssuffix `DEBUG-toni+<commit8>`
  (+ `BuildConfig.GIT_COMMIT`): App-Info am Geraet zeigt damit den exakten Quellstand.
- APK pruefen: `build-tools/36.0.0/apksigner verify --print-certs <apk>` (Signatur),
  `build-tools/36.0.0/aapt2 dump badging <apk>` (Paket, versionCode, versionName).

### Rueckwechsel (Rollback)
Gleiche Signatur ist NOTWENDIG, aber nicht hinreichend. Der versionCode kommt aus der
Upstream-Basis: 10.10.0-Staende = 901, 11.0.2-Staende = 907.
- Vorwaerts (901 -> 907): `adb install -r <apk>`.
- Rueckwaerts (907 -> 901): `adb install -r -d <apk>`. Das ist ein Downgrade; Android
  erlaubt ihn nur, weil die Debug-Builds debuggable sind. Ohne `-d` wird abgelehnt.

Datenkompatibilitaet (am Code geprueft, 14.09.2026):
- `settings.dat` wird von keinem Stand gekuerzt: Mmap vergroessert nur, der Mirror-Empfang
  schreibt per `pwrite` an Offsets. Aeltere Staende ignorieren Bytes hinter ihrem
  `Tings`-Ende; die Primaer-Epochen ueberleben einen Rueckwechsel und sind beim erneuten
  Vorwaertswechsel unveraendert da.
- `Tings`-Layout der 11.0.2-Integration ist byteidentisch zu 738f12aa (Offset-Probe per
  NDK-Clang, arm64 + arm32); alle gemeinsamen Felder liegen wie in 10.10.0.
- Die Mirror-Settings-Synchronisation (`datbackup.cpp`) kopiert nur benannte Teilbereiche,
  nie den Epochen-Block: jedes Geraet fuehrt seine Epochen selbst.
- 11.0.2 speichert den BLE-Mirror-Transport in bisher reservierten Bits von `passhost_t`;
  10.10.0 ignoriert sie -> nach einem Rueckwechsel laeuft ein Bluetooth-Mirror nicht,
  ein TCP-Mirror weiter. Die neuen Rotations-Bits in `Tings` ignoriert 10.10.0 ebenfalls.

Rollback-Stand bauen, ohne einen Branch zu veraendern:
```
git checkout --detach <commit>
JAVA_HOME=... ./gradlew :Common:assembleMobileLibre3SiDexNogoogleDebug
git checkout <arbeitsbranch>
```
Staende ohne toni-Suffix sind Rollback-Staende ohne Routing und daran am Geraet erkennbar.
Gebaute APKs liegen mit MANIFEST.md unter `C:\Users\toniu\JugglucoBuilds\`.

## Upstream-Sync
- `primary` ist ein unveraenderter Spiegel von j-kaltes/Juggluco. Integriert wird auf einem
  eigenen Arbeitsbranch (z.B. `integration-11.0.2-toni`); Feature-Branch und alte APKs
  bleiben erhalten.
- Versionsnummer nie kosmetisch hochsetzen: der Build traegt die Version seines
  tatsaechlichen Quellstands. (11.1.0 war am 14.09.2026 nur als APK veroeffentlicht,
  nicht als Quelle; GitHub `primary` stand auf 11.0.2, der Tag `Newest` ist alt.)
- Nach jedem Merge pruefen: `Tings`-Layout (Offset-Probe), Mirror-Sync-Bereiche in
  `datbackup.cpp` (duerfen den Epochen-Block nie einschliessen), neue Glukose-Ausgaenge
  im Upstream-Diff, Grid-Umbau in `bluediag.setPhoneSensorLayout` (Primaersensor-Zeile
  muss in beiden Modi eingetragen sein).
- App-Label: `aapt2 dump badging <apk> | grep application-label` muss in JEDER Sprache
  `Juggluco DIAG` zeigen. Definiert upstream `app_name` in einer neuen `values-xx`-Datei,
  braucht `Common/src/debug/res/values-xx/strings.xml` eine eigene Ueberschreibung, sonst
  heisst die Debug-App auf Geraeten in dieser Sprache wieder "Juggluco".
- LibreView-Pause: Ueberspringen ist ein Zeitfenster je Sensor (`libreview-skips.csv`), das
  `allhistory` beim Upload auslaesst (`inwindow`, vor dem Primaersensor-Routing); nur
  `libreviewScan` wird beim Ueberspringen weitergesetzt. Aendert upstream `allhistory`, die
  Zeiger oder den Startsensor von `sendlibre3viewdata` (gemeinsam in `libre3uploadstart`),
  `skiplibre3window`/`forpending` anpassen.
- LibreView-Wert: `allhistory`/`addcurrent` senden `historyshown`/`streamshown` (Wert wie
  Widget/AAPS: Stream-Wert derselben Minute, kalibriert wenn aktiv) und protokollieren jeden
  gesendeten Wert in `libreview-sent.csv` (`logsent` nach Erfolg), jeden in einem
  Ueberspringen-Fenster ausgelassenen in `libreview-skipped.csv` (`logskipped`). Aendert upstream die
  Werte im Upload oder `make_calibrator`/`calibrateNow`, beides nachziehen.

## Bekannte Eigenheiten
- Release-Builds definieren `NOLOG=1` + `NORAWSTREAM=1`; Debug-Builds loggen (`SCANLOG`)
  und schreiben den rohen BLE-Stream in die Sensor-Verzeichnisse (`rawstream`-Datei).
- Flavor-Kombinationen sind gefiltert: libre3 existiert nur zusammen mit si+dex.
- Ab 11.0.0 baut upstream nur noch arm64-v8a und armeabi-v7a; x86/x86_64 entfallen.

## Wechseltag-Checkliste (offiziell -> DIAG, am Sensorwechsel)
1. Neuen Sensor in **Juggluco DIAG** aktivieren (App-ID tk.glucodata.debug, laeuft parallel).
2. In DIAG konfigurieren (startet mit frischen Einstellungen!): xDrip-Broadcast an AAPS AN,
   Webserver AN (Port 17580), ggf. Mirror zum Testhandy, Einheiten/Alarme.
3. In der OFFIZIELLEN App: xDrip-Broadcast AUS und Webserver AUS — oder die App komplett
   deaktivieren (narrensicher, umkehrbar). Es darf nur EINE App an AAPS senden und nur
   EINE den Port 17580 halten, sonst liest der Viewer die falsche (tote) Quelle.
4. Gegenprobe: AAPS zeigt frische Werte; Viewer-JG == Loop-BG.
5. Diagnose-Datei bei Bedarf: adb exec-out run-as tk.glucodata.debug sh -c
   'cat files/<sensordir>/l3diag.csv'

## LibreView-Pause (Fork)
"An Libreview senden" AUS pausiert nur: Juggluco merkt sich je Sensor den naechsten noch
nicht gesendeten Wert und schickt beim Wiedereinschalten alles Zurueckgehaltene nach (auch
nach einem Sensorwechsel). Der Fork merkt sich, wann pausiert wurde, und fragt beim
Wiedereinschalten ("LibreView fortsetzen"):
- **Fortsetzen** mit **Ueberspringen ab** (Auswahl: Pausenbeginn, ein frueherer, noch
  nicht gesendeter 5-Minuten-Wert oder als letzter Eintrag "nichts - alles senden" fuer eine
  versehentliche Pause): Werte von dort bis jetzt gehen nie an LibreView, auch
  solche, die der Sensor erst spaeter liefert. Werte davor werden normal gesendet. Notizen
  (Insulin/KH), Routing und die Sensoranmeldung bleiben unberuehrt.
- **Abbrechen**: Senden bleibt aus.
Einen Knopf "Nachsenden" gibt es nicht mehr (seit 02.12.2026): ein Tipp daneben schickte am 01.12.
alle Pausenwerte; alles senden geht nur noch ueber den letzten Eintrag der Auswahl. Der Dialog nennt den Wert, den LibreView ab jetzt bekommt, und warnt,
solange er unter 70 liegt.

Zwei Eigenheiten, die das Zeitfenster noetig machen (am 30.11.2026 am Geraet gesehen): Juggluco
laedt nicht laufend hoch, sondern in Paketen mit oft ein bis zwei Stunden Abstand (ohne
"LibreCurrentOnly" nur beim Verlassen der App, hoechstens alle 20 Minuten, bei Netz-zurueck,
NFC-Scan oder "Senden"; nachts ohne App-Oeffnen oft stundenlang nichts) - "alles noch
nicht Gesendete" reicht deshalb weit vor die Pause zurueck. Und Libre 3 liefert die
5-Minuten-Werte, aus denen LibreView die Kurve zeichnet, rund 17-20 Minuten nach ihrer Zeit;
beim Fortsetzen fehlen also die letzten Werte der Pause noch.

Gilt fuer Libre-3-Sensoren (Libre 2 wird nicht uebersprungen). Ein Ueberspringen laesst sich
nicht zuruecknehmen (die Zeile in `libreview-skips.csv` wirkt weiter).
LibreView bekommt den Wert, den Juggluco zeigt und an Widget, Viewer und AAPS gibt (seit
02.12.2026, vorher der Rohwert): je 5-Minuten-Platz der Stream-Wert derselben Minute,
kalibriert wenn die Kalibrierung an ist und der Sensor Blutpunkte hat, sonst roh; ohne
Stream-Wert (Luecke) der 5-Minuten-Wert, ebenso kalibriert oder roh. Es gilt die Kalibrierung
beim Senden; eine spaetere Kalibrierung aendert Gesendetes nicht. Jeder gesendete Wert steht
in `libreview-sent.csv` im Sensorordner (`time,mgdL,kind`, kind c/s = Stream kalibriert/roh,
k/h = 5-Minuten-Wert kalibriert/roh), lesend ueber `/x/libreview-sent`
(`#libreview-sent-v1`, dann `sensorId time mgdL kind`). Ebenso jeder Wert, den ein
Ueberspringen-Fenster ausgelassen hat, so wie er gesendet worden waere: `libreview-skipped.csv`,
`/x/libreview-skipped` (`#libreview-skipped-v1`); geschrieben nach dem naechsten erfolgreichen
Upload, Fenster von vor dieser Datei (vor dem 02.12.2026 mittags) haben keine Zeilen.

Schnellzugriff: Schnelleinstellungs-Kachel **LibreView** (Benachrichtigungsleiste ganz
herunterziehen, Stift, Kachel hineinziehen). Antippen pausiert (auch auf dem Sperrbildschirm,
ohne Entsperren) bzw. setzt fort, mit derselben Rueckfrage (verlangt Entsperren); Untertitel
"Sendet"/"Pausiert". Ohne eingetragene LibreView-Zugangsdaten ist die Kachel ausgegraut.

Jedes Ueberspringen wird je Sensor an `libreview-skips.csv` im Sensorordner angehaengt
(`skippedAt,firstTime,lastTime,count`: Zeitpunkt des Fortsetzens, Fensterbeginn, Fensterende =
gewaehltes "bis" oder Zeitpunkt des Fortsetzens, Anzahl der dabei schon bekannten Werte).
Die Rueckfrage beim Fortsetzen hat dafuer "Ueberspringen ab" und "bis" (seit 03.12.2026): "bis"
steht auf "jetzt" oder auf einem noch nicht gesendeten Wert ab dem Beginn; mit einem frueheren
Ende gehen die Werte danach an LibreView (kurzes Tief in der Nacht, ohne die restliche Nacht). Die Datei ist zugleich die Liste der
Fenster, die der Upload auslaesst, und Quelle fuer die LibreView-Sicht im Viewer. Lesend
abrufbar ueber `/x/libreview-state`
(`#libreview-state-v1`, `#sending=`, `#pending=first,last,count`, dann je Ueberspringen
`sensorId skippedAt firstTime lastTime count`). Die gesendeten Werte liefert
`/x/libreview-sent`, die davor `/x/history` (5-Minuten-Werte, roh, nach Primaersensor
gefiltert = was LibreView bis 02.12.2026 bekam). Ueberspringen
vor dieser Datei und ein nach vorn verschobenes "Anfang aendern" sind dort nicht erfasst.
