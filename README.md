# Yaesu FC-20 Autonomous Controller (ESP32 + ST7789 + PWA)

**Autor projektu:** SP2GTO  
**Platforma:** ESP32 DevKit (30 / 38 pin)  

Niezależny sterownik do automatycznego tunera antenowego **Yaesu FC-20**, umożliwiający jego autonomiczną pracę bez dedykowanego transceivera Yaesu (np. z dowolnym radiem KF/UKF w trybie ręcznym) lub w pełnej synchronizacji z radiostacją **Yaesu FT-847** poprzez pasywny podsłuch magistrali CAT.

---

## Główne funkcje

* **Pasywny podsłuch CAT (Sniffer):** Odczyt częstotliwości i aktualnej emisji bezpośrednio z transmisji pomiędzy radiem FT-847 a komputerem PC bez blokowania portu COM dla programów logujących (WSJT-X, N1MM, Logger32).
* **Tryb ręczny (Manual):** Automatyczne przełączenie na obsługę enkoderem obrotowym po zaniku ruchu na linii CAT. Wybór kroku przestrajania (**10 kHz / 100 kHz / 1 MHz**) krótkim kliknięciem enkodera oraz zapis ostatniej częstotliwości w nieulotnej pamięci Flash (NVS).
* **Kolorowy wyświetlacz TFT 2" 240×320 (ST7789):** Czytelny interfejs użytkownika z ekranem powitalnym **SP2GTO**, podglądem częstotliwości, źródła sterowania, statusu ATU/PTT, telemetrii oraz stałym dolnym paskiem adresu IP.
* **Telemetria na żywo:** Pomiar napięcia zasilania **13.8V DC** (dzielnik rezystorowy + kalibracja ADC) oraz pomiar temperatury wewnątrz obudowy (cyfrowy czujnik **DS18B20**).
* **Aplikacja mobilna PWA (Progressive Web App):** Wbudowany serwer WWW pozwalający zainstalować panel sterowania jako samodzielną aplikację na ekranie głównym smartfona (Android / iOS). Przycisk strojenia zabezpieczony kodem PIN.
* **Wbudowany konfigurator Wi-Fi + Tryb terenowy (AP):** Długie przytrzymanie przycisku enkodera (**> 1,5 s**) otwiera na ekranie TFT skaner sieci 2.4 GHz oraz edytor hasła. W przypadku braku domowego routera (praca w terenie / Portable) sterownik automatycznie uruchamia własny punkt dostępowy **`SP2GTO-FC20`** (`http://192.168.4.1`).

---

## Lista podzespołów (BOM)

1. **Moduł ESP32 DevKit** (30 lub 38 pinów, logika 3.3V)
2. **Wyświetlacz graficzny TFT 2.0" 240×320** ze sterownikiem **ST7789** (interfejs SPI, zasilanie 3.3V)
3. **Konwerter poziomów RS-232 ↔ TTL 3.3V** oparty na układzie **MAX3232** (do pasywnego podsłuchu linii TX radia FT-847)
4. **Enkoder obrotowy z przyciskiem** (np. moduł KY-040)
5. **Przycisk monostabilny (TUNE)** oraz **2 diody LED** (zielona i czerwona) z rezystorami `220–330 Ω`
6. **Przekaźnik lub transoptor** do kluczowania linii PTT nadajnika podczas strojenia
7. **Czujnik temperatury DS18B20** + rezystor podciągający `4.7 kΩ`
8. **Elementy pasywne do dzielników napięcia:**
   * Dzielnik sygnału z tunera FC-20 (`5V → 3.3V`): rezystory `1.8 kΩ` oraz `3.3 kΩ`
   * Dzielnik pomiaru zasilania `13.8V`: rezystory `47 kΩ` oraz `10 kΩ` + kondensator filtrujący `100 nF`
   * Rezystor zabezpieczający linię TX do tunera: `470 Ω`

---

## Schemat połączeń pinów (ESP32 DevKit)

| Podzespół | Pin modułu | Pin ESP32 | Uwagi / Elementy dodatkowe |
| :--- | :--- | :--- | :--- |
| **LCD ST7789** | VCC / GND | `3V3` / `GND` | Bezpośrednie zasilanie 3.3V |
| **LCD ST7789** | SCL (SCK) | `GPIO 18` | Sprzętowy zegar VSPI |
| **LCD ST7789** | SDA (MOSI) | `GPIO 23` | Sprzętowe dane VSPI |
| **LCD ST7789** | RES (Reset) | `GPIO 4` | Bezpośrednio |
| **LCD ST7789** | DC (RS) | `GPIO 2` | Bezpośrednio |
| **LCD ST7789** | CS | `GPIO 5` | Chip Select |
| **LCD ST7789** | BLK | `3V3` | Podświetlenie ekranu |
| **Tuner FC-20** | DATA OUT (TX 5V) | `GPIO 25` (RX1) | **Przez dzielnik 5V → 3.3V** (`1.8 kΩ` szeregowo, `3.3 kΩ` do GND) |
| **Tuner FC-20** | DATA IN (RX) | `GPIO 26` (TX1) | Przez rezystor zabezpieczający `470 Ω` |
| **Tuner FC-20** | +13.8V / GND | Zasilacz `13.8V` | Wspólna masa GND z ESP32 |
| **FT-847 CAT** | TX radia (DB-9 pin 2) | `GPIO 16` (RX2) | **Przez konwerter MAX3232 (3.3V)** – trójnik na kablu PC ↔ Radio |
| **Enkoder** | CLK (A) | `GPIO 32` | Przerwanie sprzętowe |
| **Enkoder** | DT (B) | `GPIO 33` | Kierunek obrotu |
| **Enkoder** | SW (Przycisk) | `GPIO 27` | Krótki klik: zmiana kroku; Długi (>1.5s): menu Wi-Fi |
| **Sterowanie** | Przycisk TUNE | `GPIO 13` | Zwierany do GND (wyzwala strojenie) |
| **Sterowanie** | Wyjście PTT | `GPIO 14` | Sterowanie tranzystorem/transoptorem PTT radia |
| **Sygnalizacja** | LED Zielona | `GPIO 19` | Przez rezystor `220–330 Ω` do GND (Zestrojono OK) |
| **Sygnalizacja** | LED Czerwona | `GPIO 21` | Przez rezystor `220–330 Ω` do GND (Błąd SWR / Timeout) |
| **Telemetria** | Pomiar +13.8V | `GPIO 34` (ADC1) | Dzielnik: `47 kΩ` od +13.8V, `10 kΩ` do GND + `100 nF` |
| **Telemetria** | Czujnik DS18B20 | `GPIO 22` | Rezystor podciągający `4.7 kΩ` do `3V3` |

---

## Wymagane biblioteki (Arduino IDE)

Przed kompilacją szkicu zainstaluj w Menedżerze Bibliotek Arduino IDE:
* **Adafruit GFX Library**
* **Adafruit ST7789 Library**
* **OneWire**
* **DallasTemperature**

*(Pozostałe biblioteki: `SPI`, `Preferences`, `WiFi`, `WebServer`, `ESPmDNS` są wbudowane w pakiet rdzenia ESP32).*

---

## Obsługa urządzenia i aplikacji PWA

### 1. Procedura strojenia
1. Ustaw w transceiverze emisję ciągłą (**CW**, **FM** lub **AM**) oraz zredukuj moc wyjściową do ok. **5–10 W**.
2. Naciśnij fizyczny przycisk **TUNE** na obudowie sterownika (lub przycisk **STROJENIE** w aplikacji na telefonie).
3. Sterownik automatycznie załączy linię **PTT** nadajnika, wyśle ramkę rozkazu `0xF2` wraz z aktualną częstotliwością w kodzie BCD do tunera FC-20, a po odebraniu potwierdzenia (`0xA1` lub `0xA2`) rozłączy nadawanie i zasygnalizuje wynik diodą LED oraz komunikatem na ekranie.

### 2. Konfiguracja sieci Wi-Fi (z poziomu obudowy)
* Przytrzymaj przycisk w osi enkodera przez **1,5 sekundy**, aby uruchomić skanowanie sieci Wi-Fi 2.4 GHz.
* Wybierz swoją sieć z listy (lub pozycję `[TRYB AP: SP2GTO]`), a następnie wpisz hasło pokrętłem enkodera. Zatwierdź długim przytrzymaniem enkodera lub wyborem przycisku `[OK]`.
* W trybie domowym panel dostępny jest pod adresem IP widocznym na dolnym pasku ekranu lub pod nazwą **`http://fc20-sp2gto.local`**.
* W trybie terenowym (Access Point) połącz telefon z siecią **`SP2GTO-FC20`** (hasło: `sp2gto123`) i otwórz **`http://192.168.4.1`**.

### 3. Instalacja na ekranie głównym telefonu (PWA)
* Otwórz adres sterownika w przeglądarce **Chrome** (Android) lub **Safari** (iOS) i wybierz z menu przeglądarki opcję **„Dodaj do ekranu głównego”**. Aplikacja zainstaluje się z ikoną **SP2GTO FC-20** i będzie uruchamiać się na pełnym ekranie.

---

## Uwagi bezpieczeństwa
* Przed wgraniem kodu do publicznego repozytorium upewnij się, że w pliku `.ino` nie pozostawiłeś prywatnych haseł do domowej sieci Wi-Fi.
* Wszystkie przewody biegnące między sterownikiem, radiem a tunerem FC-20 warto wyposażyć w rdzenie ferrytowe (dławiki przeciwzakłóceniowe), aby wyeliminować wpływ silnego pola w.cz. (RF) na pracę mikrokontrolera i wyświetlacza SPI.

---
**73! de SP2GTO**
