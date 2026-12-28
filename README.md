# Desktop Companion

Un compagno da scrivania che reagisce a quello che fai al PC: Claude Code, VS Code, giochi, musica, video, OpenStreetMap, meteo...

Funziona con tre dispositivi, anche collegati insieme:

- **Robot RP2040**: RP2040-Zero + OLED SSD1306 0.96" monocromatico (firmware MicroPython in `firmware/rp2040`)
- **Arduino Nesso N1**: schermo a colori 135×240, pagina **COMPANION** dentro la Nesso N1 Suite (firmware in `firmware/nesso_n1`)
- **Adafruit MacroPad RP2040**: il robot sullo schermo, più 12 tasti e la manopola per audio, microfono e app (vedi [MacroPad](#macropad))

## Installazione (Windows)

Apri **PowerShell** e incolla:

```powershell
irm https://raw.githubusercontent.com/AndreaDp271/Companion-Robot/main/install.ps1 | iex
```

Installa Python se manca, scarica l'app in `%LOCALAPPDATA%\DesktopCompanion`, installa le librerie, la fa partire con Windows, crea il collegamento **Desktop Companion** sul desktop (per riavviarla) e la avvia. Poi collega il robot o il Nesso N1 via USB.

Se l'antivirus blocca il comando (alcuni bloccano qualsiasi comando PowerShell che scarica da internet): scarica la repo con **Code → Download ZIP**, estraila, fai clic destro su `install.ps1` → **Esegui con PowerShell**.

Il Nesso N1 senza app sul PC mostra un QR code che porta qui; se è associato al PC via Bluetooth, tenendo premuto KEY2 apre questa pagina direttamente sul PC.

## Aggiornamenti

L'app controlla questa repo all'avvio e ogni 12 ore (`version.json`). Se c'è una versione nuova avvisa, e dal menu **Aggiornamenti → Aggiorna ora** scarica e installa:

- l'**app** (i tuoi file `config.json` e il registro restano), poi si riavvia da sola
- il **firmware del robot RP2040** (`firmware/rp2040/main.py`, copiato con mpremote)
- il **firmware del Nesso N1** (`firmware/nesso_n1/build/NessoN1_Suite.ino.bin`, scritto con esptool solo nella zona dell'app: le impostazioni salvate sul Nesso restano)

Per pubblicare una nuova versione: aggiorna i file, alza il numero in `version.json` (`app`, `rp2040` o `nesso`) e fai push.

### Nesso N1: compilare il firmware

Board `esp32:esp32:arduino_nesso_n1`, librerie elencate in cima a `NessoN1_Suite.ino`. Le credenziali (Wi-Fi, chiave OpenWeatherMap) vanno in `secrets.h` (copia `secrets.example.h`), che **non** va su GitHub. Il binario pubblicato qui è compilato senza credenziali: il Wi-Fi si imposta dalla pagina SETUP via Bluetooth.

Versioni provate: core esp32 **3.3.7** (con la 4.0.0 non compila: manca `mbedtls/aes.h`) e RadioLib **7.x** (la 8.0 ha cambiato `SX1262::begin`).

### Nesso N1: app Android

Dal firmware 1.5.0 il Nesso ha un servizio Bluetooth di controllo (UUID `6f6a2000-…`, descritto in `NessoN1_Suite.ino` sopra `appCtlInit()`) usato dall'app Android "Nesso N1": rete Wi-Fi (scansione, prova, ora da internet), ora del telefono, pagine, timeout dello schermo, TV via IR, "trova il Nesso", meteo e posizione dal telefono (Open-Meteo, senza chiave), chiave OpenWeatherMap e pagina COMPANION viva anche senza PC. Il Nesso accetta fino a 3 collegamenti Bluetooth insieme, quindi il telefono lo vede anche col PC collegato come mouse.

Dalla 1.6.0 l'app ha anche le schede **GPS** (mappa OpenStreetMap, viaggio, punto di ritorno, apri in Maps) e **LoRa** (chat Meshtastic con tastiera, nodi con mappa e distanza, preset e canali).

### Nesso N1: pagine GPS, WIFI e LORA (1.6.0)

Su queste pagine KEY2 cambia vista e il tocco fa l'azione della vista.

- **GPS**: STATO (fix, satelliti, DOP), CIELO (radar dei satelliti per elevazione e azimut, colore = segnale, pieno = usato nel fix), POSIZIONE, VIAGGIO (velocità grande, distanza, massima/media, tempo in movimento; 2 tocchi = azzera), TORNA AL PUNTO (2 tocchi = salva dove sei, poi freccia e distanza). Il GPS, una volta acceso, resta letto anche sulle altre pagine così il viaggio continua a contare.
- **WIFI**: RETI (per segnale, tocco = dettagli con canale, sicurezza, BSSID e tasto MISURA), CANALI (grafico 1-13 e canale consigliato fra 1/6/11), MISURA (segnale dal vivo di una rete con grafico e min/media/max), CONNESSIONE (IP, router, DNS, ping al router e a 8.8.8.8, tempo DNS, internet sì/no). Le scansioni sono asincrone.
- **LORA**: nodo Meshtastic EU_868, preset predefinito **MediumFast**. CHAT (messaggi, INVIA con frasi pronte; "ripetuto" quando un altro nodo ripete il tuo), NODI (nome, RSSI/SNR, hop, batteria, distanza col GPS), RADIO (tocco = cambia preset, salvato), RICERCA PRESET (ascolta ogni preset 25 s e tiene quello con più traffico). Legge testo, NodeInfo, posizione e telemetria; trasmette testo e la propria NodeInfo, non ripete i pacchetti degli altri e rispetta il 10% di trasmissione orario EU. Fino a 3 canali in più (nome + PSK base64) si aggiungono dall'app.

### Nesso N1: le altre pagine (1.7.0)

- **IR**: telecomando TV per Samsung, LG, Sony, Panasonic e Philips (o power multi-marca). Viste TELECOMANDO (power, muto, sorgente, VOL/CH che si ripetono tenendo premuto), NAVIGA (frecce, OK, menu, indietro), NUMERI, MARCA (salvata). Codici standard: qualche modello può usarne di diversi.
- **TORCIA**: BIANCA (sopra = fredda/neutra/calda, sotto = intensità), COLORE RGB (colori pronti, rosso scuro per la notte, slider tinta/saturazione/luminosità da trascinare), EFFETTI (arcobaleno, respiro, candela, sirena, stroboscopio, SOS). Tutto salvato.
- **CRONO**: CRONOMETRO con giri (migliore/peggiore), TIMER (preset e ±1m/±10s; allo scadere accende lo schermo, torna sulla pagina e suona anche da altre pagine), POMODORO 25/5 con pausa lunga ogni 4.
- **GIOCO**: BIGLIA (inclinazione: stelle, stelle d'oro, buchi), SERPENTE (si guida trascinando il dito), RIFLESSI (tocca i cerchi, 3 vite). Record salvati.
- **MOUSE**: tocco sul titolo = vista. AIR MOUSE (3 sensibilità, destro, blocca), TOUCHPAD (rotellina a destra), PRESENTAZIONE (avanti/indietro, F5, Esc, schermo nero, cronometro). KEY2 è il tasto sinistro (tenuto = trascina).
- **METEO**: Open-Meteo senza chiave, scaricato dal Nesso via WiFi (da solo se i dati hanno più di 30 minuti) o mandato dall'app. Viste ORA (vento con direzione, alba/tramonto), PROSSIME ORE (grafico temperatura e pioggia), PROSSIMI GIORNI.
- **SETUP**: ORA (H/M, NTP), BATTERIA (grafico delle ultime 4 ore e autonomia stimata), SCHERMO E SUONO (timeout, volume, pagina all'accensione), SISTEMA (info, dimentica WiFi, riavvia).

Il tocco sui pulsanti vale anche qualche pixel fuori dal bordo; su CRONO tutta la striscia in basso è cliccabile.

### Nesso N1: BOLLA, comuni e GPS (1.8.0)

- **BOLLA**: BOLLA (livella tonda; 2 tocchi = taratura salvata, bip quando è in bolla), LIVELLA A TUBO (gradi, pendenza %, mm/m; 2 tocchi = zero), INCLINOMETRO (ZERO, BLOCCA, massimo), VIBRAZIONI (milli-g con grafico e picco; tocco = azzera il picco).
- **GPS > COMUNE**: in che comune sei, con provincia e regione, **senza internet**. I confini dei 7.895 comuni (ISTAT via [openpolis/geojson-italy](https://github.com/openpolis/geojson-italy), CC-BY 4.0) stanno nella partizione dati del Nesso: bip e "BENVENUTO A" quando passi il confine, "VICINO A" su laghi, mare e confini di stato. All'estero lo chiede al telefono (app collegata) o via WiFi (Nominatim).
- **GPS**: alimentato da USB lo schermo resta acceso sulla pagina GPS (e si riaccende quando colleghi il cavo). Il GPS si accende all'avvio, salva l'ultima posizione buona e la manda al modulo (AT6558, messaggio CASIC AID-INI) insieme all'ora: il fix arriva prima. STATO: 2 tocchi = riavvia il modulo. CIELO distingue i satelliti usati, ricevuti e solo previsti.

La mappa dei comuni va scritta una volta sola (gli aggiornamenti dal Desktop Companion toccano solo l'app e non la cancellano):

```
esptool --chip esp32c6 --port COMx write-flash 0x610000 firmware/nesso_n1/build/comuni.bin
```

Per rigenerarla: `python firmware/nesso_n1/tools/make_comuni.py limits_IT_municipalities.topo.json comuni.bin`.

Dalla seriale USB (115200) il Nesso risponde a `#gps` (stato del GPS e del loop), `#nmea` (frasi grezze per 4 s), `#gpsrst 0-3` (riavvio caldo/tiepido/freddo/di fabbrica), `#comune lat lon` (prova la mappa).

L'app Android 1.3.0 risponde al Nesso quando chiede il comune fuori dall'Italia (geocoder del telefono) e conosce il comando `gpsrst`.

Il sorgente dell'app è nella cartella [`android/`](android/) (Kotlin + Compose): `cd android` e `gradlew assembleDebug`, l'APK esce in `android/app/build/outputs/apk/debug/`.

### Nesso N1: diagnosi GPS (1.8.1)

- **GPS > STATO**: stato dell'antenna (OK / OPEN / SHORT), tempo al primo fix e versione firmware del modulo.
- **GPS > CIELO**: un simbolo per costellazione (GPS cerchio, GLONASS quadrato, Galileo rombo, BeiDou triangolo); doppio tocco = legenda.
- Il modulo parte con GPS + BeiDou + GLONASS. Galileo è già gestito, ma il firmware URANUS5 del modulo AT6558 non lo attiva.
- Seriale (USB, 115200): `#gps` stampa la diagnosi (righe `RF` e `MOD`: antenna, SNR massimo, satelliti sopra 30 dB, per costellazione, PDOP/VDOP); `#pcas <comando>` manda un comando CASIC al modulo (es. `#pcas PCAS02,200` = 5 Hz) e mostra la risposta. All'aperto, SNR sempre sotto 25-30 dB = problema di antenna o cavo.
- App Android 1.3.1: scheda GPS > **Diagnostica** (antenna, primo fix, SNR massimo, satelliti sopra 30 dB, avvio rapido, barre SNR per satellite) e pulsanti riavvio caldo/freddo del modulo.
- Nesso 1.8.2 + app 1.3.2: nella Diagnostica anche firmware del modulo, PDOP/VDOP, satelliti per costellazione e **mappa del cielo** con gli stessi simboli del Nesso (doppio tocco = legenda).
- Nesso 1.8.2 (aggiornamenti) + app 1.3.3: **tipo di fix** (GPS, DGPS/SBAS = correzioni EGNOS attive, stimato) sotto FIX 3D, nella riga seriale `MOD` e nella Diagnostica dell'app; satelliti **SBAS** (PRN 33-64, es. EGNOS) riconosciuti con la croce "SBAS/altro"; in grigio sulla mappa i satelliti ricevuti ma ancora senza posizione.

### Nesso N1: GPS al telefono (1.9.0)

- App 1.4.0, scheda GPS > **GPS al telefono**: il telefono usa il GPS del Nesso al posto del suo (Maps, navigatori, tutte le app). Si attiva solo dall'app; sul Nesso non c'è un comando.
- Il Nesso manda la posizione via BLE una volta al secondo (comando `gpsfeed`, riga `gpsf`). L'app lo rinnova ogni 10 s: se l'app si chiude o il collegamento cade, il Nesso smette da solo dopo 30 s.
- L'app passa la posizione ad Android come **posizione fittizia** sui provider gps e fused. Va scelta una volta: Opzioni sviluppatore → *Seleziona app per posizione fittizia* → Nesso N1.
- Una notifica fissa mostra coordinate, precisione e satelliti e ha il pulsante **Ferma**. Senza dati da 10 s (o senza fix) la posizione fittizia si spegne; spegnendo l'interruttore torna il GPS del telefono.
- App 1.4.1, scheda GPS > **Confronto con il telefono** (con "GPS al telefono" spento): tabella Telefono / Nesso (fix, satelliti, precisione, altitudine, velocità), distanza tra i due punti con media e massima, e nuvola dei punti del Nesso attorno al telefono.

### Nesso N1: traccia GPX (1.10.0)

- **GPS > REGISTRA** (KEY2 fino a 7/7): **REGISTRA** avvia la traccia, **FERMA** la chiude. Registra anche a schermo spento e sulle altre pagine: un punto ogni 5 m, o ogni 30 s da fermo.
- App 1.5.0, scheda GPS > **Traccia GPX** > **Crea GPX**: scarica la traccia via BLE e salva il file `.gpx` dove vuoi.
- Il Nesso tiene **una sola traccia** (fino a 65.535 punti, circa 18 ore in movimento), che resta anche se si spegne. Una nuova registrazione cancella la vecchia, dopo un secondo tocco di conferma.
- **CANCELLA** (sul Nesso, a registrazione ferma) o **Cancella traccia** (app) eliminano i punti salvati: due tocchi.

## Uso

Compare un'icona vicino all'orologio (se non la vedi, guarda nella freccia `^` delle icone nascoste). Col tasto destro trovi:

- **Stato**: dispositivi collegati, cosa sta facendo Claude, cosa stai facendo tu, consumi, meteo
- **Prova animazione**: per vedere tutte le espressioni
- **Mostra sul robot**: pagine consumi / orologio
- **Cambia città...**: per il meteo
- **Chiacchiere**, **Reagisci a Claude Code**, **Avvia con Windows**
- **Aggiornamenti**: controlla e installa da GitHub, riscrive il firmware sui dispositivi
- **Apri registro**: log in caso di problemi

## Nesso N1: pagina COMPANION

È la prima pagina della Suite (KEY1 scorre le altre come prima) ed è l'unica in orizzontale. Occhioni a tutto schermo che cambiano colore con l'umore, accessori a colori (cuffie arcobaleno, popcorn, icone dei giochi, mappa OSM, codice colorato), titolo e barra del tempo di musica e video in basso.

- **Rotazione automatica**: girando il Nesso sottosopra lo schermo si raddrizza da solo (accelerometro), in orizzontale sulla pagina COMPANION e in verticale sulle altre. Se il verso è sbagliato, dal monitor seriale: `#rot l -1` (orizzontale) o `#rot p -1` (verticale), resta salvato
- **KEY2 breve**: vista successiva, occhi → consumi Claude → orologio con CPU/RAM/GPU e meteo (dopo 20 s torna agli occhi)
- **KEY2 lungo**: con l'app sul PC chiede di aggiornare tutto da GitHub; senza app apre questa pagina sul PC via tastiera Bluetooth (va associato "Nesso N1" nel Bluetooth di Windows; se era già associato come mouse, rimuovilo e riassocialo una volta) oppure mostra il QR

## Il personaggio

Il companion ha due occhioni, due sopracciglia e una bocca: l'umore si legge da tutti e tre (sorriso, "o" di stupore, linguetta quando è concentrato, sbadiglio quando si annoia, canta con la musica). Ogni scena è disegnata per il Nesso a colori e, più semplice, per l'OLED in bianco e nero. Quando lavora Claude Code al suo posto c'è la mascotte arancione.

Le scene (giochi, musica, video, OpenStreetMap, meteo, feste) sono in `firmware/nesso_n1/NessoN1_Suite/Scenes.ino` e in `firmware/rp2040/main.py`; l'anteprima animata con tutte le scene è stata fatta come pagina web.

## Cosa mostra

| Situazione | Robot | LED |
|---|---|---|
| Claude sta lavorando | al posto degli occhioni c'è la mascotte di Claude Code: cammina a occhi stretti, con la stellina che gira e un verbo ("Rimugino...", "Cucino...") | viola pulsante |
| Claude ti chiede qualcosa | la mascotte saltella e saluta, "?" e "Ti cerco!" | arancione lampeggiante |
| Claude ha finito | la mascotte salta di gioia tra le scintille, "Fatto!" | verde |
| VS Code in primo piano | programma al portatile | blu |
| Musica in riproduzione (Spotify, video musicali su YouTube, ...) | cuffie in testa, occhi che ballano, note, barra del tempo e titolo che scorre | arcobaleno |
| Video normale (YouTube, ...) | guarda il video coi popcorn, barra del tempo e titolo | azzurro che tremola |
| Musica mentre programmi | scena di VS Code, con le cuffie | blu |
| osm.org nel browser | esplora la mappa con la lente | verde |
| editor di OSM (iD su osm.org, o JOSM) | disegna un edificio nodo per nodo | arancione |
| Lontano dal PC 5 minuti | annoiato, palpebre pesanti | grigio |
| Notte (00:30-5:00) | assonnato | blu scuro |
| Gioco a schermo intero o controller in uso | una scena per gioco (Minecraft, Sea of Thieves, Cities: Skylines, Euro Truck, Isonzo, The Last of Us), altrimenti un giochino a piattaforme sul monitor | rosso/blu |
| Normale | in alto ruotano ora e CPU, GPU e temperatura, consumi Claude; umore in base a CPU e GPU | verde / azzurro / rosso |
| PC spento o app chiusa | dorme | blu tenue |

## Meteo

Scegli la città dal menu (**Cambia città...**). L'app legge il meteo da Open-Meteo ogni 15 minuti. Ogni 6-10 minuti, se il robot non sta facendo altro, per 8 secondi reagisce al tempo: trema col freddo (sotto i 5 °C), suda col caldo (da 29 °C), apre l'ombrello se piove, lampi col temporale, fiocchi con la neve, occhiali da sole col sereno, luna e stelle di notte, nebbia, nuvole. Quando il tempo cambia lo commenta. Per provarle: **Prova animazione → Meteo**.

## Feste

Nei giorni di festa l'animazione del meteo si alterna con una a tema, e il robot ti fa gli auguri appena sei al PC (e ogni tanto ne parla nelle chiacchiere):

| Festa | Quando | Animazione |
|---|---|---|
| Capodanno | 31 dicembre, 1 gennaio | fuochi d'artificio e cappellino da festa |
| Befana | 6 gennaio | la Befana sulla scopa attraversa il cielo |
| San Valentino | 14 febbraio | occhi a cuore e cuoricini che salgono |
| Carnevale | dal giovedì al martedì grasso | mascherina e coriandoli |
| Pasqua | Pasqua e Pasquetta | orecchie da coniglio e ovetti colorati |
| Festa della Repubblica e della Liberazione | 25 aprile, 2 giugno | tricolore che sventola |
| Ferragosto | 15 agosto | occhiali da sole e pallone da spiaggia |
| Halloween | 31 ottobre | cappello da strega, zucche, pipistrelli |
| Natale | dall'8 dicembre al 5 gennaio | cappello di Babbo Natale, neve, alberello |

Le date sono in `pc/feasts.py`. Per provarle: **Prova animazione → Feste**.

## Frasi

Il robot dice qualcosa in una nuvoletta in base a cosa fai: quando apri un gioco, VS Code o OSM, quando torni al PC dopo una pausa, al mattino e a pranzo, se è tardi, dopo 90 minuti senza pause, dopo un'ora di codice, se CPU o GPU scottano, se i token di Claude stanno finendo, e ogni tanto per chiacchierare. Le frasi sono in `pc/personality.py`: modificale o aggiungine. Le chiacchiere a caso si spengono dal menu (**Chiacchiere**).

## Tasto BOOT

- **Pressione breve**: cambia pagina, occhi → consumi Claude → orologio con CPU/RAM → occhi. Dopo 20 secondi torna da solo agli occhi.
- **Pressione lunga** (1 s): non disturbare, schermo e LED spenti. Si riaccende con una pressione, o da solo se Claude ti cerca.

## Consumi di Claude

L'app legge i consumi delle 5 ore e della settimana (gli stessi di `/usage`) ogni 5 minuti, e subito dopo ogni risposta di Claude. Usa il login che Claude Code salva sul PC (`~/.claude/.credentials.json`): il token viene mandato solo ad `api.anthropic.com`. Funziona anche con l'estensione di VS Code. Il servizio non è documentato, quindi un giorno potrebbe cambiare.

Nel terminale, la barra di stato di Claude Code (`pc/statusline.py`) mostra gli stessi consumi e li manda anche lei al robot.

## Collegamenti

| OLED | RP2040-Zero |
|---|---|
| GND | GND |
| VCC | 3V3 |
| SDA | GP28 |
| SCL | GP29 |

(Il firmware accetta anche il vecchio collegamento SDA GP5 / SCL GP4.)

## MacroPad

Sull'Adafruit MacroPad RP2040 gira lo stesso firmware del robot (`firmware/rp2040/main.py`) più `firmware/macropad/board.py`, che gestisce display SH1106, LED, tasti ed encoder. Lo speaker resta sempre spento. L'audio passa da AudioTray (`%USERPROFILE%\AudioTray`, comandi UDP su `127.0.0.1:47801`), così compare il suo OSD; se AudioTray non è aperto, l'app lo avvia.

Prima installazione: MicroPython per Raspberry Pi Pico (tieni premuta la manopola, premi reset, copia l'UF2 sul disco RPI-RP2), poi:

```
python -m mpremote cp firmware/rp2040/main.py :main.py + cp firmware/macropad/board.py :board.py + reset
```

L'app lo riconosce da solo (manda `!hello macropad`) e da lì in poi lo aggiorna con **Riscrivi firmware sui dispositivi**.

| | | |
|---|---|---|
| **Audio** muto | **Microfono** on/off | **CastelSafe** |
| **Indietro** | **Play/Pausa** | **Avanti** |
| **VS Code** | **Brave** | **Esplora file** |
| **Discord** | **Telegram** | **Companion**: pagina occhi/consumi/orologio, tenuto = schermo spento |

- **Luci**: ogni tasto ha il suo colore fisso; Audio e Microfono diventano rossi quando sono muti
- **Indietro/Avanti**: brano precedente/successivo; se il player non ne ha (un video singolo su YouTube) salta di 10 secondi
- **Manopola**: gira = volume, clic = casse ↔ cuffie, gira tenendola premuta = volume del microfono, tenuta = pannello di AudioTray
- **Schermo**: in basso, sotto gli occhi, uscita attiva con volume e stato del microfono
- **Casse ↔ cuffie**: sulla Sound Blaster Z AudioTray cambia l'uscita della scheda (come Sound Blaster Command) e ricorda un volume separato per casse e cuffie; con altre schede passa al dispositivo audio successivo di Windows
- **Tasti delle app**: portano l'app in primo piano (se è già davanti passa alla finestra dopo o la riduce a icona; se non è aperta la avvia). Tenuti premuti: nuova finestra
- I tasti si cambiano in `config.json` → `"macropad": {"keys": [...]}`, stesso formato di `KEYS` in `pc/macropad.py`

## Installazione manuale

```
pip install -r pc/requirements.txt
pythonw "Desktop Companion.pyw"
```
