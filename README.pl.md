# T-Echo LoRa-APRS – fork SP9TKN

Fork projektu [cfr34k/t-echo-lora-aprs](https://github.com/cfr34k/t-echo-lora-aprs), firmware'u LoRa-APRS dla
LilyGO T-Echo autorstwa Thomasa Kolba (DL5TKL). Dodaje konfigurator WWW, wiadomości APRS, mapę słyszanych stacji
z Twoją prędkością i kierunkiem, jednostki metryczne lub imperialne, kalibrację czujnika BME280 zależną od
temperatury, lokalną strefę czasową, aktualizację firmware'u z konfiguratora i kilka poprawek. Wszystko, co miał
oryginalny firmware, działa dalej. Pełna dokumentacja oryginału (po angielsku) jest w [README.md](README.md).

Menu T-Echo i konfigurator są po angielsku.

<img src="doc/photos/t-echo.jpg" width="420" alt="LilyGO T-Echo z tym firmware'em">

**Konfigurator WWW: <https://sp9tkn.github.io/t-echo-lora-aprs/>** – ustawienia, wiadomości, kalibracja czujnika
i aktualizacja firmware'u przez Bluetooth, bezpośrednio w Chrome lub Edge (Windows, Android, macOS, Linux).
Zainstalowany jako aplikacja działa też offline. Tryb demo z symulowanym T-Echo:
<https://sp9tkn.github.io/t-echo-lora-aprs/#demo>.

## Co nowego w tym forku

- **Konfigurator WWW** ([docs/index.html](docs/index.html)): znak, komentarz, symbol, radio LoRa z presetami
  (Polska, Europa, Wielka Brytania), opcje ramki, co ile ramek komentarz, strefa czasowa, jednostki, ekran
  Circles. Zapisuje tylko to, co się zmieniło, odczytuje z powrotem do sprawdzenia i mówi, czy potrzebny jest
  reset. Pasek postępu pokazuje każdy krok łączenia. Działa ze strony w sieci, jako zainstalowana aplikacja,
  także offline (Android i PC), albo jako jeden lokalny plik dołączany do każdego wydania. Strona nie pobiera
  niczego z innych serwisów (czcionki są w niej); tylko zakładka Firmware pyta GitHuba o najnowsze wydanie.
- **Aktualizacja firmware'u** w konfiguratorze (zakładka *Firmware*): wersja na T-Echo i najnowsze wydanie,
  pobranie pliku UF2, restart T-Echo do bootloadera UF2 przez Bluetooth i instrukcja krok po kroku. Gdy dysk
  TECHOBOOT jest otwarty, T-Echo pokazuje na ekranie, co zrobić.
- **Wiadomości APRS**: T-Echo odbiera wiadomości do siebie i je potwierdza, a wysyła wiadomości wpisane
  w konfiguratorze (do 4 nadań, aż adresat potwierdzi; na czas czekania odbiornik włącza się sam). Nowy ekran
  **Messages** i zakładka Messages w konfiguratorze. T-Echo trzyma 16 najnowszych wiadomości; 8 najnowszych
  zapisuje we flashu, więc przeżywają reset i wyłączenie (zapis tylko po zmianie, kilka sekund po ostatniej).
- **Ekran Circles**: Twoja pozycja w środku, północ u góry, do 4 okręgów odległości (domyślnie jeden, 25 km,
  ustawiane w konfiguratorze) i stacje słyszane w ostatniej godzinie (limit wieku do ustawienia), każda ze
  znakiem; stacje poza największym okręgiem są rysowane na jego brzegu. Na dole po lewej Twoja prędkość, po
  prawej kierunek jako strzałka i w stopniach (powyżej prędkości marszu). Przy włączonym GNSS ekran odświeża
  się co 15 s (jak wszystkie ekrany), a wcześniej, częściowo, gdy kierunek zmieni się o 15° albo prędkość
  o 3 km/h, najczęściej co 10 s: każde odświeżenie e-papieru kosztuje energię.
- **Jednostki metryczne lub imperialne** (konfigurator albo menu *GNSS Utilities → Units*): wysokość, prędkość, odległości,
  temperatura i ciśnienie na wszystkich ekranach. Ramki APRS zostają w jednostkach ze specyfikacji APRS.
- **Kalibracja BME280**: tabela poprawek (do 16 punktów) według temperatury czujnika, dla temperatury,
  wilgotności i ciśnienia. Wilgotność może być przeliczana fizycznie dla poprawionej temperatury (punkt rosy).
  Opcjonalny model nagrzewania: poprawki temperatury i wilgotności działają tylko, gdy GNSS jest zasilany,
  i rosną w miarę nagrzewania T-Echo (model pierwszego rzędu ze stałą czasową do ustawienia); poprawka ciśnienia
  działa zawsze. Poprawione wartości mają `*` na ekranie pogody i trafiają do raportu pogodowego APRS.
  Konfigurator pokazuje bieżące odczyty czujnika i pomaga dodawać punkty pomiarowe.
- **Strefa czasowa** zegara: UTC, CET/CEST z automatycznym czasem letnim UE albo stałe przesunięcie (menu
  *GNSS Utilities → Time zone*); w konfiguratorze dowolne przesunięcie, z czasem letnim UE lub bez. Ramki APRS
  zostają w UTC.
- **Co ile ramek komentarz**: automatycznie (jak dotąd), w każdej ramce albo w co n-tej
  (menu *APRS Config → Advanced → Comment*).
- **Keep GNSS powered** jest pamiętane po wyłączeniu i resecie.
- **Polskie parametry LoRa-APRS**: aktualizacja z wersji z gałęzi `settings_for_poland` (434,855 MHz, SF9,
  CR 4/7) zachowuje te parametry modulacji zamiast wracać do SF12.
- Poprawki: odśmiecanie pamięci flash z ustawieniami (ustawienia mogły przestać się zapisywać), nieudany zapis
  ustawienia nie blokuje już kolejnych zapisów, nowa ramka LoRa nie nadpisuje już bufora nadawanej ramki.
- Skrypt budowania pod Windows ([build_win.ps1](build_win.ps1)) i renderer ekranów
  ([test/screens](test/screens)), który rysuje każdy ekran prawdziwym kodem wyświetlacza (obrazki poniżej).

## Ekrany

| | | | |
|:-:|:-:|:-:|:-:|
| <img src="doc/screenshots/rendered/01_startup.png" width="190"><br>Ekran startowy | <img src="doc/screenshots/rendered/02_gnss_status.png" width="190"><br>Stan GNSS | <img src="doc/screenshots/rendered/03_tracker.png" width="190"><br>Tracker | <img src="doc/screenshots/rendered/04_rx_overview.png" width="190"><br>Odebrane ramki |
| <img src="doc/screenshots/rendered/05_rx_detail.png" width="190"><br>Szczegóły ramki | <img src="doc/screenshots/rendered/06_clock_weather.png" width="190"><br>Zegar (czas lokalny) i poprawiona pogoda | <img src="doc/screenshots/rendered/07_circles.png" width="190"><br>**Circles** (nowy) | <img src="doc/screenshots/rendered/08_messages.png" width="190"><br>**Messages** (nowy) |
| <img src="doc/screenshots/rendered/09_passkey.png" width="190"><br>PIN parowania Bluetooth | <img src="doc/screenshots/rendered/10_menu_main.png" width="190"><br>Menu główne | <img src="doc/screenshots/rendered/11_menu_gnss.png" width="190"><br>GNSS Utilities z **Time zone** | <img src="doc/screenshots/rendered/12_menu_aprs.png" width="190"><br>APRS Config |
| <img src="doc/screenshots/rendered/13_menu_aprs_advanced.png" width="190"><br>Advanced z **Comment** | <img src="doc/screenshots/rendered/14_menu_info.png" width="190"><br>Info | <img src="doc/screenshots/rendered/15_bootloader.png" width="190"><br>**Aktualizacja firmware'u** (nowy) | <img src="doc/screenshots/rendered/16_clock_weather_imperial.png" width="190"><br>Zegar i pogoda, **imperialne** |
| <img src="doc/screenshots/rendered/17_circles_imperial.png" width="190"><br>Circles, **imperialne** | <img src="doc/screenshots/rendered/18_tracker_imperial.png" width="190"><br>Tracker, **imperialne** | | |

Obrazki rysuje [test/screens](test/screens) kodem rysującym samego firmware'u; znaki i pozycje są zmyślone.
Ekran Messages: 8 wierszy = 4 najnowsze wiadomości, `>` wysłana, `<` odebrana, potem godzina i stan (`2/4` =
drugie nadanie, `ok` = potwierdzona, `rej` = odrzucona, `fail` = brak odpowiedzi); przycisk dotykowy pokazuje
starsze. Ekran Circles: puste kwadraty to stacje poza największym okręgiem.

## Konfigurator WWW

| | | | |
|:-:|:-:|:-:|:-:|
| <img src="doc/screenshots/web/web_settings.png" width="210"><br>Ustawienia | <img src="doc/screenshots/web/web_messages.png" width="210"><br>Wiadomości | <img src="doc/screenshots/web/web_calibration.png" width="210"><br>Kalibracja czujnika | <img src="doc/screenshots/web/web_firmware.png" width="210"><br>Firmware |

1. **Sparuj raz** (zapis ustawień wymaga sparowanego połączenia; T-Echo pokazuje 6-cyfrowy PIN):
   - Windows: *Ustawienia → Bluetooth i urządzenia → Dodaj urządzenie → Bluetooth → „T-Echo …”* i wpisz PIN.
   - Android: telefon zapyta o PIN przy pierwszym odczycie ustawień.
2. Otwórz <https://sp9tkn.github.io/t-echo-lora-aprs/> w Chrome lub Edge (albo na PC lokalny plik
   `docs/index.html`; na Androidzie strona musi być z adresu https). Na iPhonie: przeglądarka Bluefy.
3. Kliknij **Connect to T-Echo**. Pasek postępu pokazuje każdy krok; wszystkie ustawienia czytają się same.
4. **Offline:** zainstaluj stronę jako aplikację – Android: menu Chrome ⋮ → *Zainstaluj aplikację*; PC: ikona
   instalacji w pasku adresu; albo przycisk w *Help → Offline use*. Zainstalowana aplikacja działa bez internetu,
   razem z Bluetooth; internet jest potrzebny tylko w zakładce Firmware. Na PC możesz też otworzyć z dysku plik
   `t-echo-configurator.html` z [wydania](https://github.com/SP9TKN/t-echo-lora-aprs/releases). Celowo nie ma
   pliku APK: na telefonie aplikacją jest zainstalowana strona (Chrome dodaje ikonę i sam ją aktualizuje).

## Instalacja

Pobierz pliki UF2 z [Releases](https://github.com/SP9TKN/t-echo-lora-aprs/releases) (albo w konfiguratorze,
zakładka *Firmware*) i uruchom bootloader T-Echo: dwa szybkie wciśnięcia resetu albo, gdy ten firmware już
działa, *Restart into bootloader* w konfiguratorze. Pojawi się dysk *TECHOBOOT*; skopiuj na niego plik:

- `t-echo-lora-aprs-with-sd-….uf2` przy pierwszej instalacji (z SoftDevice S140 7.2.0),
- `t-echo-lora-aprs-….uf2` przy aktualizacji tego albo oryginalnego firmware'u v1.x.

**Najpierw zrób kopię `CURRENT.UF2` z dysku TECHOBOOT.** Ustawienia (znak, komentarz, częstotliwość,
kalibracja, …) zostają: leżą w obszarze flash, którego bootloader nie rusza.

## Budowanie

- Windows: `powershell -ExecutionPolicy Bypass -File build_win.ps1 -Clean` (potrzebny xPack arm-none-eabi-gcc
  9.3.1, make z MSYS2 i Python; szczegóły w komentarzach skryptu). Nowsze GCC wywalają się na ostrzeżeniach
  w nRF5 SDK.
- Linux albo macOS: `GNU_INSTALL_ROOT=<xPack arm-none-eabi-gcc 9.3.1>/bin/ tools/build_release.sh` (te same
  pliki co skrypt dla Windows) albo jak w oryginalnej dokumentacji w [README.md](README.md).
- Testy: `make -C test/host` – wiadomości (także zapis i odtwarzanie), kalibracja i model nagrzewania, strefy
  czasowe (porównane z bazą IANA) i obliczenia kalibracji w konfiguratorze (potrzebny kompilator C, Python 3
  i Node.js).
- Obrazki ekranów: `cd test/screens && make && mkdir -p out/raw && ./render_screens out` (potrzebny zlib).
- GitHub Actions ([.github/workflows/build.yml](.github/workflows/build.yml)) przy każdym wypchnięciu buduje
  firmware i stronę offline oraz uruchamia wszystkie testy, łącznie z autotestem konfiguratora.

Interfejs ustawień Bluetooth (nowe identyfikatory 0x09–0x0E i 0x20–0x25) jest opisany w [README.md](README.md)
i [src/settings.h](src/settings.h).

## Licencja

MIT, jak oryginał; `main.c` jest na licencji Nordic Semiconductor, zobacz [COPYING](COPYING).
Zmiany w tym forku © 2026 SP9TKN, również na licencji MIT. Czcionki w [docs/fonts](docs/fonts) (Inter,
Space Grotesk) są na licencji SIL Open Font License 1.1.

**Narzędzia:** napisane z pomocą [Claude Code](https://claude.com/claude-code).
