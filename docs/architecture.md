# Hlasivka: architektura

## 1. Požadavky

**Funkční:** mikrofon → zpracování → virtuální mikrofon (VB-CABLE) a sluchátka; kalibrace s uživatelem; profily; efekty; soundboard; Instant Replay; Voice Coach; globální zkratky, lišta, autostart.

**Nefunkční:**

| Vlastnost | Cíl | Jak se splní |
|---|---|---|
| Zpoždění odposlechu | pod 10 ms s dobrým rozhraním | WASAPI exclusive, monitor chain bez AI (latence 24 vzorků) |
| Zpoždění vysílání | 20–40 ms | odšumění 992 vzorků (20,7 ms); ladicí efekty +25 ms, jen když jsou zapnuté |
| Real-time bezpečnost | žádné výpadky | audio vlákno bez alokací a zámků, FTZ/DAZ, NaN sanitace |
| CPU | jeden profil pod ~15 % jádra | RNNoise + STFT 512/128; signalsmith konfigurace 1200/300 |
| Soukromí | nic neopouští PC | žádná síť, data v `%APPDATA%\Hlasivka` |

**Omezení:** jeden vývojář s AI, Windows 11, licence bez GPL, bez vlastního kernel ovladače.

## 2. Komponenty

```
┌────────────────────────── Hlasivka.exe (jeden proces) ──────────────────────────┐
│  UI vlákno (message thread)                         Audio vlákna                 │
│  ┌─────────────┐  hlas.call / events  ┌──────────┐   ┌──────────────────────────┐│
│  │ WebView2 UI │◄────────────────────►│  Bridge  │──►│ AudioEngine (callback)   ││
│  │ ui/*.js     │   JSON, 30 Hz eventy │ (metody, │   │ mic ─► MonitorChain ─► 🎧 ││
│  └─────────────┘                      │ Storage, │   │     └► VoiceChain+FX     ││
│  GlobalHotkeys, Tray ───runAction────►│ Calib,   │   │         + Soundboard ─┐  ││
│                                       │ Coach)   │   └───────────────────────┼──┘│
│                                       └────┬─────┘     SPSC FIFO + drift PI  ▼   │
│                     worker (calib/coach)───┘           SecondaryOutput ─► CABLE  │
└──────────────────────────────────────────────────────────────────────────────────┘
  hlas_core (C++20, bez JUCE): dsp/*, fx/*, analysis/*, calibration, coach, json
```

## 3. Datové toky a hranice vláken

- **UI → audio:** `ChainParams` (trivially copyable) jde přes `TripleBuffer`. Audio si na začátku bloku vezme nejnovější verzi a přepočítá jen změněné sekce.
- **Audio → UI:** měřáky jako `std::atomic<float>`. Bridge je čte timerem 30 Hz a posílá eventy `meters`, `pitch` a `calib.level`.
- **Audio → worker:** syrový vstup do lock-free FIFO. Worker plní `Calibrator::addAudio` a nahrávky pro Coach (ty můžou alokovat).
- **Profil šumu:** `setProfile` naplní pending slot a audio vlákno ho převezme bez alokace.
- **Persistence:** JSON soubory (`settings.json`, `profiles/*.json`, `coach/*.json`, `pads.json`) s atomickým zápisem (temp + rename).

## 4. Kontrakt

Úplná tabulka metod a eventů je v `app/src/Bridge.h`. Odpovědi mají tvar `{ok, ...}` nebo `{ok:false, error, messageCs}`. UI v prohlížeči používá mock (`ui/bridge.js`), který kontrakt implementuje celý.

## 5. Spolehlivost

- **Selhání zařízení:** český toast, aplikace běží dál, broadcast zařízení se zkouší otevřít znovu každé 3 s. „Opravit zvuk“ znovu otevře zařízení.
- **Drift dvou zvukových karet:** adaptivní resampling (PI regulátor na zaplnění FIFO, ±0,5 %), při podtečení ticho a počítadlo.
- **Jedna instance:** `moreThanOneInstanceAllowed() = false`, druhé spuštění jen ukáže okno.
- **Zavření okna:** aplikace se schová do lišty, takže virtuální mikrofon nezmlkne.

## 6. Kompromisy

| Rozhodnutí | Proč | Cena |
|---|---|---|
| VB-CABLE místo vlastního ovladače | ovladač vyžaduje EV certifikát a podpis přes Microsoft | uživatel instaluje VB-CABLE, zařízení se jmenuje „CABLE“ |
| WebView2 UI místo nativního JUCE UI | rychlý vývoj, moderní vzhled | ~100 MB RAM navíc |
| Spektrální odšumovač + RNNoise místo DeepFilterNet | C/C++ bez Rust runtime, nízké CPU | RNNoise sám nezvládne bílý šum; řeší to spektrální stupeň |
| Pitch efekty jen na vysílací cestě | odposlech zůstane pod 10 ms | autotune slyšíš se zpožděním jen v režimu „Jak tě slyší ostatní“ |
| Bez ASIO | licence SDK neověřená | některá rozhraní mají vyšší latenci než s ASIO |
| JSON soubory místo databáze | stovky záznamů, čitelné, bez závislostí | historie Coache se čte celá |

## 7. Co přehodnotit při růstu

1. Vlastní virtuální ovladač (fork SysVAD), až bude dostupný EV certifikát.
2. Neurální dereverb a nahrazení RNNoise modelem přes ONNX Runtime, až bude benchmark CPU.
3. Whisper (lokálně) pro tempo a vatová slova.
4. Pokud Coach historie přeroste tisíce záznamů: SQLite.
5. ASIO podpora po ověření licence Steinberg SDK.
