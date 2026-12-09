# T-Echo LoRa-APRS – fork SP9TKN

Firmware LoRa-APRS dla LilyGO T-Echo, fork projektu [cfr34k/t-echo-lora-aprs](https://github.com/cfr34k/t-echo-lora-aprs)
autorstwa Thomasa Kolba (DL5TKL). Z nim T-Echo jest oszczędnym trackerem i odbiornikiem LoRa-APRS, zgodnym
z popularnymi [iGate'ami LoRa-APRS](https://github.com/lora-aprs/LoRa_APRS_iGate). Fork dodaje konfigurator WWW,
wiadomości APRS, mapę słyszanych stacji z Twoją prędkością i kierunkiem, BeiDou, jednostki metryczne lub
imperialne, kalibrację czujnika BME280 zależną od temperatury, lokalną strefę czasową, aktualizację firmware'u
z konfiguratora i kilka poprawek.

Menu T-Echo i konfigurator są po angielsku. Wersja angielska tej strony: [README.md](README.md).

<img src="doc/photos/t-echo.jpg" width="420" alt="LilyGO T-Echo z tym firmware'em">

**Konfigurator WWW: <https://sp9tkn.github.io/t-echo-lora-aprs/>** – ustawienia, wiadomości, słyszane stacje,
ślady, kalibracja czujnika i aktualizacja firmware'u przez Bluetooth, bezpośrednio w Chrome lub Edge (Windows,
Android, macOS, Linux).
Zainstalowany jako aplikacja działa też offline. Tryb demo z symulowanym T-Echo:
<https://sp9tkn.github.io/t-echo-lora-aprs/#demo>.

## Możliwości

Z oryginalnego firmware'u:

- Bardzo mały pobór prądu: zasilane są tylko używane moduły, nRF52840 większość czasu śpi. Ze standardowym
  akumulatorem 800 mAh: ponad 10 godzin śledzenia, kilka dni odbioru, 1–4 miesiące czuwania z Bluetooth
  (zależnie od wersji sprzętu).
- Tracker z smart beaconingiem (nadawanie zależy od ruchu), moc do +22 dBm.
- Odbiornik: dekoduje odebrane ramki i pokazuje znak, pozycję, odległość i kierunek; ramki, których nie umie
  odczytać, pokazuje jako tekst.
- Pozycje APRS w formacie zwykłym (z wysokością i dokładnością `!DAO!`) albo skompresowanym (13 znaków razem
  z wysokością i symbolem); wszystkie są też dekodowane.
- E-papier z częściowym odświeżaniem (0,3 s, bez migania) i pełnym odświeżeniem co godzinę przeciw duchom.
- *Keep GNSS powered*, żeby złapać dobry fix przed nadawaniem; Bluetooth zabezpieczony parowaniem z PIN-em.

Nowe w tym forku:

- **Konfigurator WWW** ([docs/index.html](docs/index.html)): znak, komentarz, symbol, radio LoRa z presetami
  (Polska, Europa, Wielka Brytania), opcje ramki, co ile ramek komentarz, strefa czasowa, jednostki, ekran
  Circles, podświetlenie, wysyłanie pozycji (SmartBeaconing), zapis śladu. Zapisuje tylko to, co się zmieniło, odczytuje z powrotem do
  sprawdzenia; wszystko działa od razu (przy starszym firmware konfigurator mówi, co wymaga resetu). Opisy są
  pod przyciskiem **i** przy każdej karcie, więc na telefonie widać same ustawienia. Gdy połączenie się zerwie
  (np. aplikacja była w tle), konfigurator sam łączy się ponownie i dalej czyta nowe wiadomości; zakładka
  *Messages* od razu pokazuje wiadomości już odczytane. Działa ze strony w sieci, jako zainstalowana aplikacja, także offline (Android i PC), albo jako jeden
  plik dołączany do każdego wydania. Strona nie pobiera niczego z innych serwisów (czcionki są w niej); tylko
  zakładka Firmware pyta GitHuba o najnowsze wydanie.
- **Słyszane stacje** (konfigurator, zakładka *Heard*): stacje zdekodowane przez T-Echo od włączenia (do 24,
  najnowsze na górze) z godziną, liczbą ramek, RSSI i SNR ostatniej, pozycją, wysokością, odległością
  i kierunkiem, symbolem, ścieżką i komentarzem; ułożone pod telefon, bez przewijania w bok.
- **Aktualizacja firmware'u** w konfiguratorze (zakładka *Firmware*): wersja na T-Echo i najnowsze wydanie,
  pobranie pliku UF2, restart T-Echo do bootloadera UF2 przez Bluetooth i instrukcja krok po kroku. Gdy dysk
  TECHOBOOT jest otwarty, T-Echo pokazuje na ekranie, co zrobić.
- **Wiadomości APRS**: T-Echo odbiera wiadomości do siebie i je potwierdza, a wysyła wiadomości wpisane
  w konfiguratorze (do 4 nadań, aż adresat potwierdzi; na czas czekania odbiornik włącza się sam). Nowy ekran
  **Messages**: 4 wiadomości na stronę, przycisk dotykowy przewija strony, pasek z prawej pokazuje pozycję.
  Tekst dłuższy niż wiersz **przewija się sam** 2 s po ostatnim wciśnięciu przycisku (trzy przebiegi, potem stoi
  na początku). T-Echo trzyma **100 najnowszych wiadomości**, także po resecie i wyłączeniu: każda wiadomość jest raz
  zapisywana w dzienniku we własnym obszarze flasha (32 kB, osobno od ustawień), stan końcowy dopisuje kilka
  bajtów. Wiadomość odebrana, zanim T-Echo znało czas, dostaje godzinę odebrania, gdy tylko zegar zostanie
  ustawiony (GNSS albo konfigurator). Nowa wiadomość pokazuje się od razu, także przy otwartym menu. Konfigurator
  pokazuje 20 najnowszych, starsze na życzenie, i czyta tylko to, co nowe.
- **Zapis śladu** (menu *Track* albo konfigurator, zakładka *Track*): start i stop, **lista śladów** (początek,
  dystans) i **kasowanie każdego śladu osobno** albo wszystkich, zajęta pamięć. Podczas zapisu GNSS zostaje
  włączony (także przy wyłączonym trackerze), a T-Echo zapisuje punkt co 2 s w ruchu (po przejechaniu co najmniej
  4 m), na postoju nic: około 16 000 punktów, około 9 godzin w ruchu, we własnym obszarze flasha (256 kB, osobno od
  ustawień i wiadomości). Każdy ślad ma własne strony pamięci (po 255 punktów), więc skasowanie śladu zwalnia jego
  pamięć; pełna pamięć kończy zapis. Reset nie przerywa zapisu, wyłączenie T-Echo go kończy. Na T-Echo: *Track →
  Tracks* pokazuje ślady, najnowszy na górze; dwukrotne wciśnięcie śladu go kasuje. Konfigurator pokazuje te same
  ślady i zapisuje każdy z nich albo wszystkie w jednym pliku jako **GPX** (aplikacje z mapami i planery tras,
  np. Mapy.cz) albo **KML** (Google Earth; układ KML z T-Decka, więc T-Deck też go czyta). Każdy punkt ma czas
  (UTC), pozycję i wysokość oraz **prędkość i kurs**, które konfigurator liczy z sąsiednich punktów (GPX:
  rozszerzenie Garmin TrackPointExtension v2; KML: tablice danych, Google Earth pokazuje je pod profilem
  wysokości, T-Deck je czyta). Reset albo dłuższy brak
  fixu zaczyna nową część śladu. Pasek u góry pokazuje kropkę, gdy ślad się zapisuje, a kwadrat, gdy nie; ekran
  Tracker pisze *Track: recording* albo *off*. Menu główne to teraz *Receiver, Tracker, Track, Settings, Info,
  Shutdown*; *APRS Config* przeniesione do *Settings*.
- **Pasek u góry**: TX i RX jeden nad drugim (przerywana ramka = wyłączone, czarne = nadaje albo odbiera), znacznik
  zapisu śladu, używany symbol jako mały obrazek (pieszy, rower, motocykl, samochód albo ciężarówka – każdy
  symbol z menu; Custom i inne symbole jako pinezka z kodem symbolu) i bateria.
- **Ekrany zmieniają się tylko przyciskiem**: nowa słyszana stacja nie przełącza już na *odebrane ramki* (nowa
  wiadomość dalej otwiera *Messages*). Kolejność: GNSS, Tracker, odebrane ramki, szczegóły ramki, **Circles**,
  zegar i pogoda, Messages. W szczegółach ramki pełna wskazówka pokazuje kierunek do stacji, kropkowana – Twój
  kierunek jazdy, tylko w ruchu (od 3,6 km/h).
- **GPS, GLONASS i BeiDou**: moduł GNSS (Quectel L76K) używa teraz także BeiDou – więcej satelitów, szybszy
  i pewniejszy fix. Ekran GNSS pokazuje dla każdego systemu satelity użyte, śledzone i widoczne.
- **Ekran Circles**: Twoja pozycja w środku, północ u góry, do 4 okręgów odległości (domyślnie jeden, 25 km,
  ustawiane w konfiguratorze) i stacje słyszane w ostatniej godzinie (limit wieku do ustawienia), każda ze
  znakiem; stacje poza największym okręgiem są rysowane na jego brzegu. Na dole po lewej Twoja prędkość (liczba
  nad jednostką), po prawej kierunek jako strzałka i w stopniach (powyżej prędkości marszu). **Powiększenie**:
  każde dotknięcie przycisku dotykowego powiększa widok o 20 %, do 200 %, a następne wraca do 100 %; znaki stacji
  rosną razem z powiększeniem. Odświeżanie co 15 s przy włączonym GNSS, wcześniej tylko przy zmianie kierunku
  o 15° albo prędkości o 3 km/h, najczęściej co 10 s: każde odświeżenie e-papieru kosztuje energię. Nowo
  usłyszana stacja pojawia się przy najbliższym odświeżeniu.
- **Jednostki metryczne lub imperialne** (konfigurator albo menu *Settings → Device config → Units*): wysokość, prędkość,
  odległości, temperatura i ciśnienie na wszystkich ekranach. Ramki APRS zostają w jednostkach ze specyfikacji.
- **Kalibracja BME280**: tabela poprawek (do 16 punktów) według temperatury czujnika, dla temperatury,
  wilgotności i ciśnienia. Wilgotność może być przeliczana fizycznie dla poprawionej temperatury (punkt rosy).
  Opcjonalny model nagrzewania: poprawki temperatury i wilgotności działają tylko, gdy GNSS jest zasilany,
  i rosną w miarę nagrzewania T-Echo (model pierwszego rzędu ze stałą czasową do ustawienia); poprawka ciśnienia
  działa zawsze. Poprawione wartości mają `*` na ekranie pogody i trafiają do raportu pogodowego APRS.
  Konfigurator pokazuje tabelę zapisaną w T-Echo, bieżące odczyty czujnika i pomaga dodawać punkty pomiarowe.
- **Strefa czasowa** zegara: UTC, CET/CEST z automatycznym czasem letnim UE albo stałe przesunięcie (menu
  *Settings → Device config → Time zone*); w konfiguratorze dowolne przesunięcie, z czasem letnim UE lub bez. Ramki APRS
  zostają w UTC. Gdy T-Echo nie ma jeszcze czasu z GNSS, bierze czas telefonu albo komputera przy połączeniu
  konfiguratora; czas z GNSS ma pierwszeństwo.
- **Menu *Settings*** (wcześniej *GNSS Utilities*): *APRS Config >*, *Device config >* i *Light* – mieści się na
  ekranie. *Device config*: Keep GNSS powered, zimny restart GNSS, strefa czasowa, jednostki, **Bluetooth
  wł./wył.** (wyłączony: T-Echo nie jest widoczne, oszczędza trochę energii i zostaje wyłączone po restarcie)
  i **odwrócone kolory** (białe na czarnym, także w konfiguratorze). Menu przewija się, gdy ma więcej pozycji niż
  wierszy; *Info* pokazuje firmware i datę kompilacji w dwóch wierszach.
- **Podświetlenie** (menu *Settings → Light* albo konfigurator): *auto* – na 3 s po wciśnięciu przycisku, jak
  dotąd; *on* – zawsze włączone (wyraźnie szybciej rozładowuje baterię); *off* – nigdy.
- **Wysyłanie pozycji**: zasady standardowe (jak dotąd), **SmartBeaconing** (odstęp zależny od prędkości, ramka na
  zakręcie, minimalny dystans, ramka na postoju; zestawy dla pieszego, roweru i samochodu wzorowane na trackerze
  CA2RXU) albo stały odstęp, oraz co ile minut raport pogodowy (konfigurator, *Settings → Position reports*).
  Symbol na mapie wybiera zestaw (pieszy, rower, samochód i inne pojazdy), także zmieniony w menu T-Echo.
- **Co ile ramek komentarz**: automatycznie (jak dotąd), w każdej ramce albo w co n-tej
  (menu *Settings → APRS Config → Advanced → Comment*).
- **Keep GNSS powered** jest pamiętane po wyłączeniu i resecie; przełączone w konfiguratorze działa od razu.
- **TOCALL APZTKN** (adres docelowy APRS, który identyfikuje firmware) z zakresu eksperymentalnego: *APLETK*
  należy do oryginalnego firmware'u, który nie ma wiadomości APRS, więc fork go nie nadaje (na prośbę autora).
- **Polskie parametry LoRa-APRS**: aktualizacja z wersji z gałęzi `settings_for_poland` (434,855 MHz, SF9,
  CR 4/7) zachowuje te parametry modulacji zamiast wracać do SF12.
- Poprawki oryginału: odśmiecanie pamięci flash z ustawieniami (ustawienia mogły przestać się zapisywać),
  nieudany zapis ustawienia nie blokuje już kolejnych, usuwanie ustawienia działa, nowa ramka LoRa nie nadpisuje
  już bufora nadawanej ramki.

## Ekrany

| | | | |
|:-:|:-:|:-:|:-:|
| <img src="doc/screenshots/rendered/01_startup.png" width="190"><br>Ekran startowy | <img src="doc/screenshots/rendered/02_gnss_status.png" width="190"><br>Stan GNSS: GPS, GLONASS, **BeiDou** | <img src="doc/screenshots/rendered/03_tracker.png" width="190"><br>Tracker | <img src="doc/screenshots/rendered/04_rx_overview.png" width="190"><br>Odebrane ramki |
| <img src="doc/screenshots/rendered/05_rx_detail.png" width="190"><br>Szczegóły ramki | <img src="doc/screenshots/rendered/06_clock_weather.png" width="190"><br>Zegar (czas lokalny) i poprawiona pogoda | <img src="doc/screenshots/rendered/07_circles.png" width="190"><br>**Circles** | <img src="doc/screenshots/rendered/08_messages.png" width="190"><br>**Messages** z paskiem przewijania |
| <img src="doc/screenshots/rendered/09_passkey.png" width="190"><br>PIN parowania Bluetooth | <img src="doc/screenshots/rendered/10_menu_main.png" width="190"><br>Menu główne | <img src="doc/screenshots/rendered/11_menu_gnss.png" width="190"><br>**Settings**: APRS Config, Device config, **Light** | <img src="doc/screenshots/rendered/12_menu_aprs.png" width="190"><br>Settings → APRS Config |
| <img src="doc/screenshots/rendered/13_menu_aprs_advanced.png" width="190"><br>Advanced z **Comment** | <img src="doc/screenshots/rendered/14_menu_info.png" width="190"><br>Info: firmware i kompilacja | <img src="doc/screenshots/rendered/15_bootloader.png" width="190"><br>**Aktualizacja firmware'u** | <img src="doc/screenshots/rendered/16_clock_weather_imperial.png" width="190"><br>Zegar i pogoda, **imperialne** |
| <img src="doc/screenshots/rendered/17_circles_imperial.png" width="190"><br>Circles, **imperialne** | <img src="doc/screenshots/rendered/18_tracker_imperial.png" width="190"><br>Tracker, **imperialne** | <img src="doc/screenshots/rendered/19_startup_inverted.png" width="190"><br>Ekran startowy, **odwrócone kolory** | <img src="doc/screenshots/rendered/20_circles_inverted.png" width="190"><br>Circles, **odwrócone kolory** |
| <img src="doc/screenshots/rendered/21_menu_track.png" width="190"><br>**Track**: zapis, ślady, pamięć | <img src="doc/screenshots/rendered/22_menu_tracks.png" width="190"><br>**Tracks**: najnowszy na górze, 2× = kasuj | <img src="doc/screenshots/rendered/23_menu_device.png" width="190"><br>Settings → **Device config** | <img src="doc/screenshots/rendered/24_circles_zoom_140.png" width="190"><br>Circles **powiększone** do 140 % |
| <img src="doc/screenshots/rendered/25_circles_zoom_200.png" width="190"><br>Circles **powiększone** do 200 % | <img src="doc/screenshots/rendered/26_messages_scrolled.png" width="190"><br>Messages: długi tekst **przewija się** sam | | |

Obrazki rysuje [test/screens](test/screens) kodem rysującym samego firmware'u; znaki i pozycje są zmyślone.

- Pasek u góry: satelity użyte / śledzone / widoczne wszystkich systemów (przerywana ramka = GNSS wyłączony), TX
  i RX, zapis śladu (kropka = zapisuje, kwadrat = nie), używany symbol, bateria.
- Stan GNSS: dla każdego systemu fix oraz satelity użyte / śledzone / widoczne.
- Messages: `>` wysłana, `<` odebrana, potem godzina i stan (`2/4` = drugie nadanie, `ok` = potwierdzona,
  `rej` = odrzucona, `fail` = brak odpowiedzi). Pasek z prawej pojawia się, gdy jest więcej stron.
- Circles: puste kwadraty to stacje poza największym okręgiem.

## Przyciski

T-Echo ma przycisk dotykowy na górze, przycisk w lewym dolnym rogu i reset w lewym górnym.

- **Przycisk dotykowy**: podświetlenie na 3 sekundy (podświetlenie *auto*) i odświeżenie ekranu. Na ekranie
  *odebranych ramek* pokazuje następną ramkę, na *Messages* następną stronę starszych wiadomości (po ostatniej
  znów najnowsze), na *Circles* powiększa o 20 % (po 200 % wraca do 100 %).
- **Przycisk w lewym dolnym rogu**: krótko = następny ekran, długo = menu. Tylko ten przycisk zmienia ekran.
- **Przytrzymany dotykowy + dolny**: odbiornik i tracker po kolei: wyłączone → odbiornik → odbiornik i tracker
  → tracker → wyłączone.
- **W menu**: dotykowy przechodzi do następnej pozycji, dolny ją wybiera (przełącza, otwiera podmenu `>` albo
  wraca `<<<`). Zmiany działają od razu.

## Konfigurator WWW

| | | |
|:-:|:-:|:-:|
| <img src="doc/screenshots/web/web_settings.png" width="240"><br>Ustawienia | <img src="doc/screenshots/web/web_messages.png" width="240"><br>Wiadomości | <img src="doc/screenshots/web/web_heard.png" width="240"><br>**Słyszane stacje** |
| <img src="doc/screenshots/web/web_track.png" width="240"><br>Ślad | <img src="doc/screenshots/web/web_calibration.png" width="240"><br>Kalibracja czujnika | <img src="doc/screenshots/web/web_firmware.png" width="240"><br>Firmware |

1. **Sparuj raz** (zapis ustawień wymaga sparowanego połączenia; T-Echo pokazuje 6-cyfrowy PIN):
   - Windows: *Ustawienia → Bluetooth i urządzenia → Dodaj urządzenie → Bluetooth → „T-Echo …”* i wpisz PIN.
   - Android: telefon zapyta o PIN przy pierwszym odczycie ustawień.
2. Otwórz <https://sp9tkn.github.io/t-echo-lora-aprs/> w Chrome lub Edge. Na iPhonie: przeglądarka Bluefy.
3. Kliknij **Connect to T-Echo**. Pasek postępu pokazuje każdy krok; wszystkie ustawienia czytają się same.
4. **Offline:** zainstaluj stronę jako aplikację – Android: menu Chrome ⋮ → *Zainstaluj aplikację*; PC: ikona
   instalacji w pasku adresu; albo przycisk w *Help → Offline use*. Zainstalowana aplikacja działa bez internetu,
   razem z Bluetooth; internet jest potrzebny tylko w zakładce Firmware. Na PC możesz też otworzyć z dysku plik
   `t-echo-configurator.html` z [wydania](https://github.com/SP9TKN/t-echo-lora-aprs/releases). Celowo nie ma
   pliku APK: na telefonie aplikacją jest zainstalowana strona (Chrome dodaje ikonę i sam ją aktualizuje).

## Instalacja

> [!IMPORTANT]
> Przed pierwszą instalacją skopiuj `CURRENT.UF2` z dysku TECHOBOOT: bez niego nie wrócisz do Meshtastic ani
> SoftRF. Bez kopii jest bardziej złożona
> [procedura ratunkowa](https://github.com/cfr34k/t-echo-lora-aprs/issues/30#issuecomment-3091227024).

1. Pobierz plik UF2 z [Releases](https://github.com/SP9TKN/t-echo-lora-aprs/releases) albo w konfiguratorze,
   zakładka *Firmware*.
2. Uruchom bootloader: podłącz T-Echo kablem USB-C i wciśnij 2× szybko reset albo, gdy ten firmware już działa,
   użyj *Restart into bootloader* w konfiguratorze. Pojawi się dysk *TECHOBOOT*.
3. Skopiuj na niego plik:
   - `t-echo-lora-aprs-with-sd-….uf2` przy pierwszej instalacji, także z Meshtastic albo SoftRF
     (z SoftDevice S140 7.2.0),
   - `t-echo-lora-aprs-….uf2` przy aktualizacji tego albo oryginalnego firmware'u v1.x.
4. T-Echo wgra plik i uruchomi się ponownie. Ustawienia, kalibracja, wiadomości i ślady zostają: leżą w obszarach
   flasha, których bootloader nie rusza.
5. Po pierwszej instalacji ustaw znak (konfigurator); bez znaku T-Echo nie nadaje.

## Budowanie

- Windows: `powershell -ExecutionPolicy Bypass -File build_win.ps1 -Clean` (potrzebny xPack arm-none-eabi-gcc
  9.3.1, make z MSYS2 i Python; szczegóły w komentarzach skryptu). Nowsze GCC wywalają się na ostrzeżeniach
  w nRF5 SDK.
- Linux albo macOS: `GNU_INSTALL_ROOT=<xPack arm-none-eabi-gcc 9.3.1>/bin/ tools/build_release.sh` (te same
  pliki co skrypt dla Windows). Samo `make` buduje pliki ELF i HEX do wgrania przez SWD.
- Testy: `make -C test/host` – wiadomości, dzienniki wiadomości i śladu we flashu (symulowane, z zanikami
  zasilania, nieudanymi zapisami i pełną pamięcią), wysyłanie pozycji, kalibracja i model nagrzewania, strefy czasowe (porównane z bazą IANA) i obliczenia
  kalibracji w konfiguratorze (potrzebny kompilator C, Python 3 i Node.js).
- Obrazki ekranów: `cd test/screens && make && mkdir -p out/raw && ./render_screens out` (potrzebny zlib).

Interfejs ustawień Bluetooth (nowe identyfikatory 0x09–0x11 i 0x20–0x2B) jest opisany w [README.md](README.md)
i [src/settings.h](src/settings.h).

## Sprzęt i zastrzeżenie

Obsługiwane: nRF52840, e-papier GDEH0154D67 (kontroler SSD1681), moduł GNSS L76K, LoRa SX1262. Jak ostrzega autor
oryginału, na T-Echo w innej wersji sprzętu (inne piny, zasilanie albo moduły) firmware może nie działać, a nawet
uszkodzić urządzenie: porównaj `config/pinout.h` ze swoim egzemplarzem. Używasz na własną odpowiedzialność.

## Częste pytania

**Jak wrócić do innego albo oryginalnego firmware'u?** Najpierw wgraj swoją kopię `CURRENT.UF2`: przywraca flash
w stanie z fabryki. Bez kopii możesz spróbować tej, którą autor oryginału zrobił ze swojego egzemplarza
([komentarz](https://github.com/cfr34k/t-echo-lora-aprs/issues/7#issuecomment-1387688548)), bez gwarancji. Jeśli
T-Echo dalej nie startuje, bootloader można wgrać ponownie przez SWD
([dokumentacja LilyGO](https://github.com/Xinyuan-LilyGO/T-Echo/blob/b3cd375f9056c6063ee4acac5048fab0455e0566/bootloader/README.MD)).

**T-Echo odrzuca połączenia Bluetooth.** Klucze parowania się nie zgadzają. Usuń T-Echo z listy urządzeń
Bluetooth w telefonie albo komputerze i połącz się ponownie. Jeśli to nie pomoże, skasuj klucze w T-Echo: wciśnij
reset, a gdy ekran startowy zamiga, przytrzymaj dolny przycisk, aż pojawi się menu. Wszystkie inne urządzenia
trzeba wtedy sparować od nowa.

## Licencja

MIT, jak oryginał; `main.c` jest na licencji Nordic Semiconductor, zobacz [COPYING](COPYING).
Zmiany w tym forku © 2026 SP9TKN, również na licencji MIT. Czcionki w [docs/fonts](docs/fonts) (Inter,
Space Grotesk) są na licencji SIL Open Font License 1.1.

**Narzędzia:** napisane z pomocą [Claude Code](https://claude.com/claude-code).
