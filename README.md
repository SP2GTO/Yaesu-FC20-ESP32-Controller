# Yaesu FC-20 Autonomous Controller (ESP32 + ST7789 + PWA + KiCad PCB)

**Autor projektu:** SP2GTO  
**Platforma:** ESP32 DevKit (30/38 pin) + TFT 2" ST7789 (240x320 SPI) + KiCad PCB

Niezależny sterownik do automatycznego tunera antenowego **Yaesu FC-20**, umożliwiający jego pracę zarówno z radiostacją **Yaesu FT-847** (pasywny podsłuch CAT bez blokowania portu COM w komputerze), jak i z dowolnym innym transceiverem w trybie ręcznym. Projekt zawiera kompletny kod oprogramowania (Firmware) oraz dokumentację projektową płytki drukowanej **KiCad** wraz z plikami produkcyjnymi Gerber.

---

## 📁 Struktura repozytorium

```text
Yaesu-FC20-ESP32-Controller/
├── README.md                          # Dokumentacja główna projektu
├── Firmware/                          # Kod źródłowy dla ESP32 (Arduino IDE)
│   └── yaesu_fc20_esp32_controller.ino
├── Hardware/                          # Pliki źródłowe projektu w KiCad
│   ├── FC20-control.kicad_pro         # Główny plik projektu KiCad
│   ├── FC20-control.kicad_sch         # Schemat ideowy
│   └── FC20-control.kicad_pcb         # Projekt płytki PCB
├── Production/                        # Pliki produkcyjne i podglądowe
│   ├── FC20-control.kicad_pcb.zip     # Gotowe pliki Gerber + Drill do zamówienia PCB
│   ├── FC20-control.pdf               # Schemat ideowy w formacie PDF
└── Images/                            # Zdjęcia urządzenia i rendery 3D z KiCad
    ├── FC20-control.png               # Widok 3D płytki drukowanej
    └── FC20-control A.jpg             # Zdjęcie zmontowanego sterownika
    └── FC20-control B.jpg             # Zdjęcie zmontowanego sterownika
```

---

## ✨ Główne funkcje

* **Pasywny podsłuch CAT (Sniffer):** Odczyt aktualnej częstotliwości i trybu pracy (LSB, USB, CW, AM, FM, DIG, PKT) bezpośrednio z transmisji szeregowej między radiem Yaesu FT-847 a komputerem PC, bez ingerencji w komunikację i bez blokowania portu COM.
* **Tryb ręczny (Manual):** Płynne przestrajanie enkoderem kwadraturowym z przełączanym krokiem (**10 kHz / 100 kHz / 1 MHz**) oraz automatycznym zapisem ostatniej częstotliwości w nieulotnej pamięci Flash (**NVS**).
* **Automatyczne przywoływanie pamięci ATU:** Przy każdej zmianie pasma sterownik wysyła rozkaz `0xF1` (BCD) do FC-20, ustawiając przekaźniki z zapisanej pamięci tunera bez konieczności załączania nośnej RF.
* **Kolorowy wyświetlacz TFT 2" 240x320 (ST7789):** Ekran powitalny ze znakiem wywoławczym **SP2GTO**, podgląd częstotliwości, źródła danych, statusu tunera, telemetrii oraz stały dolny pasek z adresem IP sieci.
* **Telemetria na żywo:** Pomiar napięcia zasilania **13.8V DC** (z sygnalizacją przekroczenia progów) oraz temperatury pracy za pomocą czujnika **DS18B20**.
* **Aplikacja PWA + Konfigurator Wi-Fi z enkodera:** Zdalne sterowanie z telefonu lub komputera przez przeglądarkę (instalowalna aplikacja PWA na ekran główny). Obsługa trybu domowego (**STA**) oraz automatycznego trybu terenowego (**Access Point: `SP2GTO-FC20`**) z możliwością skanowania sieci i wpisania hasła bezpośrednio za pomocą enkodera.

---

## 🛠️ Część sprzętowa (KiCad PCB)

Projekt płytki drukowanej został wykonany w programie **KiCad** (folder `Hardware/`).

* **Zamówienie PCB:** W folderze `Production/` znajduje się gotowe archiwum `Gerbers_FC20_Controller.zip`, które można bezpośrednio wgrać u dowolnego producenta płytek drukowanych (np. JLCPCB, PCBWay).
* **Podgląd schematu:** Osoby niekorzystające z KiCad mogą otworzyć plik `Production/Schematic.pdf`.
* **Zabezpieczenia w.cz. (RF):** Płytka uwzględnia dzielnik napięcia 5V → 3.3V na linii danych tunera, konwerter poziomów RS-232 (`MAX3232`) dla portu CAT oraz filtrację linii pomiarowych i zasilania.

*(Opcjonalnie po wgraniu zdjęć do folderu `Images/` odkomentuj poniższą linię)*:
<!-- ![Widok 3D płytki PCB](Images/pcb_3d.png) -->

---

## 🔌 Lista podzespołów (BOM)

| Lp. | Podzespół | Opis / Parametry |
| :--- | :--- | :--- |
| 1 | **ESP32 DevKit** | Wersja 30 lub 38 pinów (logika 3.3V) |
| 2 | **Wyświetlacz TFT 2.0"** | Rozdzielczość 240x320 px, sterownik **ST7789**, interfejs SPI (3.3V) |
| 3 | **Enkoder obrotowy** | Z przyciskiem w osi (np. moduł KY-040 lub EC11) |
| 4 | **Konwerter RS-TTL** | Konwerter poziomów RS-232 ↔ TTL **3.3V** (do pasywnego podsłuchu CAT) |
| 5 | **Czujnik DS18B20** | Cyfrowy czujnik temperatury 1-Wire + rezystor podciągający **4.7 kΩ** |
| 6 | **Dzielnik napięcia 13.8V** | Rezystory **47 kΩ** + **10 kΩ** oraz kondensator filtrujący **100 nF** |
| 7 | **Dzielnik RX tunera** | Rezystory **1.8 kΩ** + **3.3 kΩ** (konwersja 5V TTL z FC-20 na 3.3V ESP32) |
| 8 | **Przycisk monostabilny** | Przycisk `TUNE` (zwierany do masy GND) |
| 9 | **Klucz PTT** | Transoptor (np. PC817) lub tranzystor NPN + rezystor bazowy do kluczowania PTT radia |
| 10 | **Diody LED** | 1x Zielona (zestrojono) + 1x Czerwona (błąd SWR) + 2x rezystor **220–330 Ω** |
| 11 | **Konwerter poziomów** | 1x moduł 4-kanałowy konwerter poziomów 3.3V/5V **Logic Level converter** |

---

## 📌 Tabela połączeń (ESP32 DevKit)

| Podzespół / Funkcja | Pin urządzenia | Pin ESP32 | Uwagi montażowe |
| :--- | :--- | :--- | :--- |
| **LCD ST7789** | VCC / GND / BLK | **3V3 / GND** | Zasilanie i podświetlenie 3.3V |
| **LCD ST7789** | SCL (SCK) | **GPIO 18** | Sprzętowy zegar VSPI |
| **LCD ST7789** | SDA (MOSI) | **GPIO 23** | Sprzętowe dane VSPI |
| **LCD ST7789** | RES (Reset) | **GPIO 4** | Bezpośrednio |
| **LCD ST7789** | DC (RS) | **GPIO 2** | Bezpośrednio |
| **LCD ST7789** | CS | **GPIO 5** | Bezpośrednio |
| **Tuner FC-20** | DATA OUT (TX 5V) | **GPIO 25 (RX1)** | **Przez dzielnik 5V → 3.3V (1.8kΩ / 3.3kΩ)** |
| **Tuner FC-20** | DATA IN (RX) | **GPIO 26 (TX1)** | Przez rezystor zabezpieczający 470 Ω |
| **FT-847 CAT** | TX radia (Pin 2 DB-9) | **GPIO 16 (RX2)** | Przez konwerter **MAX3232 (3.3V)** – trójnik |
| **Enkoder** | CLK / DT / SW | **GPIO 32 / 33 / 27** | Zasilanie 3.3V |
| **Przycisk TUNE** | Styk roboczy | **GPIO 13** | Zwierany do GND |
| **Wyjście PTT** | Sterowanie PTT | **GPIO 14** | Stan wysoki 3.3V podczas strojenia |
| **Diody LED** | Zielona / Czerwona | **GPIO 19 / 21** | Przez rezystory 220–330 Ω do GND |
| **Pomiar 13.8V** | Wejście ADC | **GPIO 34** | Z dzielnika 47 kΩ / 10 kΩ (+ 100 nF do GND) |
| **Czujnik DS18B20** | Linia DQ (Data) | **GPIO 22** | Rezystor podciągający 4.7 kΩ do 3V3 |

---

## 💻 Kompilacja i wgranie kodu (Arduino IDE)

1. Zainstaluj obsługę płytek **ESP32 by Espressif Systems** w Menedżerze Płytek Arduino IDE.
2. Zainstaluj wymagane biblioteki z Menedżera Bibliotek:
   * `Adafruit GFX Library`
   * `Adafruit ST7789 Library`
   * `OneWire`
   * `DallasTemperature`
3. Otwórz plik `Firmware/yaesu_fc20_esp32_controller.ino`.
4. Opcjonalnie wpisz domyślne dane swojej sieci Wi-Fi (można je też skonfigurować później bezpośrednio enkoderem bez podłączania komputera).
5. Wybierz płytkę **ESP32 Dev Module** i wgraj szkic.

---

## 📱 Obsługa sterownika i aplikacji PWA

* **Strojenie (TUNE):** Krótkie naciśnięcie przycisku `TUNE` załącza PTT w radiu i wysyła ramkę `0xF2` wraz z aktualną częstotliwością w kodzie BCD do FC-20. Po otrzymaniu potwierdzenia (`0xA1`) przekaźnik PTT jest natychmiast rozłączany i zapala się zielona dioda LED.
* **Zmiana kroku enkodera:** Krótkie wciśnięcie osi enkodera (`SW`) zmienia krok przestrajania w pętli: `10 kHz` → `100 kHz` → `1 MHz`.
* **Konfigurator Wi-Fi z poziomu enkodera:** Przytrzymaj przycisk enkodera (`SW`) przez **ponad 1,5 sekundy**, aby wejść do skanera sieci Wi-Fi 2.4 GHz, wybrać router z listy i wprowadzić hasło pokrętłem.
* **Aplikacja mobilna (PWA):**
  * W sieci domowej wpisz w przeglądarce telefonu adres IP widoczny na dolnym pasku ekranu TFT lub `http://fc20-sp2gto.local`.
  * W trybie terenowym (gdy brak domowego routera) połącz się z siecią **`SP2GTO-FC20`** (hasło: `sp2gto123`) i otwórz adres **`http://192.168.4.1`**.
  * Wybierz w przeglądarce opcję **„Dodaj do ekranu głównego”**, aby zainstalować panel jako samodzielną aplikację na pulpicie telefonu.

---

## ⚠️ Uwagi eksploatacyjne

* Podczas strojenia tuner **Yaesu FC-20** wymaga podania ciągłej fali nośnej RF (np. w emisji **CW**, **FM** lub **AM**) o mocy zalecanej przez producenta (**ok. 5–15 W**).
* Linia `DATA OUT` tunera FC-20 pracuje w logice **5V TTL** — podłączenie jej bez dzielnika napięcia do pinu `GPIO 25` może trwale uszkodzić mikrokontroler ESP32.

---

**73! de SP2GTO**
