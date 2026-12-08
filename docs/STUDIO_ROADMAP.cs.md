<!-- SPDX-License-Identifier: LicenseRef-EnoaSoft-Source-Available -->
<!-- Copyright (c) 2026 EnoaSoft. All rights reserved. -->

# Enoa Studio a vývojářská plocha

První použití má jít celé myší. Začátečník otevře Studio, vybere rozložení, barvy a nadpis, uvidí výsledek vedle editoru a stejný projekt může dál ručně upravovat. Zkušený vývojář otevře složku přímo přes `code`.

## Výchozí stav

Na commitu `79ea8b5` už fungují strom souborů, sdílený editor, textový HTML náhled po uložení, Lua a místní server s projektovými doménami. Tato změna přidává otevření projektu z plochy, HTML zkratky a náhled rozepsaného HTML před uložením. Samostatný [PR pro iPhone](https://github.com/Paulie057/EnoaOS/pull/4) sestavuje IPA z webového projektu. Instalace na skutečný iPhone čeká na ověření.

## Milníky a přejímka

| Pořadí | Co uvidí uživatel | Jak poznáme dokončení |
|---|---|---|
| 1. První stránka | Ikona Studia otevře existující projekt nebo výběr rozložení a barev. V prázdném HTML rozbalí `!` nebo `<!html` a Tab kostru stránky. | Z plochy založit galerii, změnit nadpis, sledovat rozepsanou změnu, uložit a znovu otevřít stejnou složku. Ctrl+Z vrátí rozbalení jedním krokem. |
| 2. Okna a grafický náhled | Editor a náhled vedle sebe nebo ve dvou samostatných oknech. Společný renderer pro Studio a Enoa Web vykreslí CSS, obrázky, odkazy a formuláře. | V QEMU změnit barvu v CSS a šířku panelu tažením myši. Rozepsaný vzhled se projeví ve Studiu. Po uložení ukáže Enoa Web stejnou stránku na zvolené doméně i při odpojené síti. Ověřit, že pro projektovou doménu neodešel žádný DNS dotaz. |
| 3. Vizuální návrhář | Při najetí na kartu se zobrazí ukázka. Kliknutím přidám sekci, nadpis, tlačítko nebo formulář a nastavím barvu, text a rozestupy. | Začátečník vytvoří stránku bez znalosti C# a otevře její HTML/CSS. Ruční úprava přežije další otevření návrháře. |
| 4. Vývoj přímo v OS | Spustit Lua, sestavit C přes TinyCC proti libc, zobrazit chybu přímo na řádku. Samostatně ověřit požadavky C++, C#, Enoa-Engine II a kompatibility VS Code. | Z čistého ISO napsat, sestavit a spustit C program. Pro engine ověřit C++ toolchain, okno, grafiku a vstup na malé scéně. Pro C# a VS Code nejdřív ověřit runtime na skutečném projektu. |
| 5. Android a iPhone | Z otevřeného projektu zvolím telefon a stisknu Sestavit. Studio ukáže průběh, chybu nebo výstup. Cílem je soukromá instalace bez distribuce a bez místního Macu a Xcodu u vývojáře. | Sestavit Android APK a nainstalovat na Android. Pro iPhone sestavit IPA na vzdáleném macOS, podepsat pro vlastní zařízení a ověřit na skutečném iPhonu včetně offline spuštění a obnovy podpisu. Zdokumentovat ověřenou bezplatnou cestu a její limity. |
| 6. Projektový AI pomocník | Po otevření prázdné složky se zeptá „Na čem dnes budeme pracovat?“. Navrhne technologie a vysvětlí volby. Vývojář změní návrh a potvrdí seznam souborů. | Změnit navržený stack před vytvořením projektu, prohlédnout změny a spustit výslednou šablonu. Návrhy mají rozlišovat technologie spustitelné lokálně od těch vyžadujících vzdálené prostředí. |
| 7. Plocha a vlastní aplikace | Vlastní horní panel, nabídka Start, dock, ikony, nastavení, průzkumník, terminál a prohlížeč. Jednotné rozestupy, čitelný text, viditelný fokus a stav připojení. Inspirace Linuxem, Windows a iOS. | Ve VirtualBoxu myší otevřít soubory a Studio, přepnout okna i klávesnicí, napsat český text. Ethernet otestovat odděleně od volby Wi-Fi sítě na podporovaném skutečném adaptéru. |
| 8. Instalace a aktualizace | Grafický výběr jazyka, klávesnice, disku a místního účtu. Po restartu vlastní login ve stylu Windows 11. Před přihlášením průběh dostupné aktualizace z enoasoft.cz/enoaos. Free, Osobní a EnoaSoft mají jasně uvedené možnosti. | Nainstalovat z ISO ve VirtualBoxu, přihlásit se offline, ověřit české rozložení, aktivaci a obnovu. Na webu zveřejnit odpovídající ISO, manifest a podepsaný balík, vyzkoušet upgrade i návrat po chybě. |
| 9. Asistent systému | Pomocník dostupný z plochy najde aplikaci, otevře nastavení nebo vysvětlí chybu sestavení. | Zeptat se česky na chybu, otevřít odpovídající projekt a před změnou systému vidět a potvrdit konkrétní akci. |

Milníky 4 a 5 mohou postupovat souběžně s grafickým náhledem. Každý dokončený krok doprovodí opakovatelný scénář. Vydání ISO zahrne zaznamenané výsledky testů na jednom a více jádrech a ruční průchod ve VirtualBoxu.
