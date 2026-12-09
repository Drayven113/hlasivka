# Hlasivka

Hlasivka je osobní hlasová aplikace pro Windows. Ze 3 minut testu s tebou nastaví celý studiový řetězec tak, aby i levný mikrofon zněl co nejlíp. Upravený hlas pošle do Discordu, OBS i her přes virtuální mikrofon a k tomu přidá efekty, soundboard a Voice Coach na trénink zpěvu a mluvení.

![Studio](docs/screenshots/studio-1280.png)

## Co umí

- **Scény.** Vybereš, na co mikrofon potřebuješ (Mluvení a chat, Hovor, Podcast, Stream, Zpěv, Rap, Studio nahrávání). Asistent spustí testy na míru (u zpěvu rozezpívání, delší fráze, nízko a vysoko, sykavky), změří tě a vytvoří novou scénu.
- **Test zvuku.** Jedna nahrávka zachycená dvakrát (syrový mikrofon a co slyší ostatní), přehrání do sluchátek a čísla: kolik šumu zmizelo a o kolik se zlepšil odstup hlasu.
- **Kalibrace uvnitř.** Změří hlasitost, šum místnosti, barvu hlasu, sykavky, výbušné hlásky a u zpěvu i rozsah. Pak nastaví zesílení, gate, odšumění (spektrální odšumovač naučený na tvůj šum + RNNoise), EQ podle cílové křivky, de-esser, de-plosive a kompresi na −16 LUFS. Výsledek ověří na tvé nahrávce a česky vysvětlí, co udělal.
- **Studio.** Celý řetězec jako karty: Vstup → Gate → Odšumění → De-plosive → EQ → De-esser → Kompresor → Saturace → Efekty → Limiter → Výstup. U každé je živý měřák, EQ jde ladit tažením bodů a A/B porovná původní a upravený hlas. Nahoře je „otisk hlasu“, tedy živá stopa výšky a síly hlasu.
- **Mixer.** Kanály Master, Média, Chat a Mic s vertikálními fadery, měřáky, mute a ChatMixem jako v SteelSeries Sonar. Média a Chat jdou přes VB-CABLE A+B; zařízení si ve Windows přejmenuješ na „Hlasivka Media/Chat/Mic“. Návod je přímo v Mixeru.
- **Profily.** Zpěv, Mluvení, Stream a libovolné vlastní, včetně naučeného šumu místnosti.
- **Efekty.** Autotune (tónina, stupnice, rychlost dotažení), harmonizér se 2 hlasy, ladění s formantem, dozvuk (pokoj, sál, plate) a hlasové efekty: robot, rádio, telefon, megafon, bitcrush a démon.
- **Soundboard.** Zvuky do mikrofonu a/nebo do sluchátek na klávesu, při přehrávání ztiší hlas. Instant Replay uloží posledních 30 s.
- **Systém.** Ikona v liště, spouštění s Windows, globální zkratky (ztlumit, A/B, další profil, replay, push-to-talk), tlačítko „Opravit zvuk“.

Všechno běží lokálně: žádný cloud, žádný účet.

## Instalace

1. Nainstaluj **VB-CABLE** z [vb-cable.com](https://vb-cable.com) (zdarma, donationware). Rozbal ho, spusť `VBCABLE_Setup_x64.exe` jako správce a restartuj PC.
2. Stáhni `Hlasivka-Setup.exe` (nebo samotný `Hlasivka.exe`) z GitHub Actions: záložka **Actions** → poslední běh „windows“ → **Artifacts**. Aby se build spustil, nahraj repozitář na GitHub.
3. Spusť Hlasivku, klikni na modré **+** a vytvoř první scénu.

### Discord

Nastavení → Hlas a video:
- **Vstupní zařízení:** `CABLE Output (VB-Audio Virtual Cable)`
- vypni potlačení šumu, echo cancellation a automatické zesílení (to dělá Hlasivka)
- citlivost vstupu nastav ručně nízko (třeba −60 dB)

OBS: Zdroj zvukového vstupu → `CABLE Output`. **Hlasivka musí běžet**, jinak je virtuální mikrofon potichu. Proto se zavřením schová do lišty.

## Sestavení ze zdrojáků

Potřebuješ Visual Studio 2022 (C++), CMake 3.22+ a balíček WebView2:

```powershell
nuget install Microsoft.Web.WebView2 -OutputDirectory $env:USERPROFILE\AppData\Local\PackageManagement\NuGet\Packages
cmake -S . -B build -G "Visual Studio 17 2022" -A x64
cmake --build build --config Release --parallel
ctest --test-dir build -C Release --output-on-failure
```

Výsledek najdeš v `build\app\Hlasivka_artefacts\Release\Hlasivka.exe`. Instalátor sestavíš přes Inno Setup 6: `iscc installer\hlasivka.iss`. Když do `installer\vbcable\` dáš oficiální VB-CABLE balíček, instalátor ho nabídne nainstalovat.

UI je obyčejné HTML/JS v `ui/`. Můžeš ho vyvíjet v prohlížeči s ukázkovými daty: `cd ui && python -m http.server` a pak otevři `http://localhost:8000`.

## Řešení problémů

- **Praská to nebo vypadává zvuk:** nastav 48 kHz u mikrofonu, sluchátek i CABLE (Ovládací panely → Zvuk → Vlastnosti → Upřesnit). Vypni „Vylepšení zvuku“ a zkus „Opravit zvuk“.
- **Velké zpoždění odposlechu:** zapni Režim nízké latence (WASAPI exclusive). S Realtekem to může být kolem 10 ms a víc; nejnižší dá USB zvukovka.
- **Discord tě neslyší:** Hlasivka musí běžet a v Discordu musí být vybraný `CABLE Output`. V Nastavení zkontroluj, že vysílání jde do `CABLE Input`.
- **AI odšumění neběží:** potřebuje 48 kHz.
- **Zkratka nefunguje ve hře:** některé hry s anti-cheatem globální zkratky blokují.

## Technika

- `core/`: čisté C++20 DSP bez JUCE (gate, spektrální odšumovač + RNNoise, de-plosive, parametrický EQ, de-esser, kompresor, saturace, limiter, EBU R128, MPM detekce tónu, autotune, harmonizér, FDN dozvuk, hlasové efekty, kalibrace, Voice Coach). Ověřují ho testy v `tests/`.
- `app/`: JUCE 9 (audio zařízení, druhý výstup s kompenzací driftu, soundboard, nahrávání, úložiště, most do UI, lišta, zkratky).
- `ui/`: webové UI ve WebView2, vlastní písma, bez frameworku.

Hlasivka je svobodný software pod licencí GNU AGPLv3 (viz `LICENSE`), protože používá JUCE v režimu AGPLv3. Zdrojový kód je veřejný v tomto repozitáři.

Licence knihoven: JUCE 9 (AGPLv3), RNNoise (BSD-3), libebur128 (MIT), Signalsmith Stretch a Linear (MIT), písma Urbanist (OFL 1.1). VB-CABLE je samostatný produkt VB-Audio (donationware).

## Co v1 ještě neumí

Neurální odstranění ozvěny místnosti, AI převod hlasu na jiný hlas, měření tempa řeči a vatových slov (Whisper) a vlastní ovladač virtuálního mikrofonu bez VB-CABLE.
