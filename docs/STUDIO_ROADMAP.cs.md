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
| 9. Jarvis pro celý počítač | Pomocník dostupný z plochy najde aplikaci, otevře nastavení nebo vysvětlí chybu sestavení. | Zeptat se česky na chybu, otevřít odpovídající projekt a před změnou systému vidět a potvrdit konkrétní akci. |

Milníky 4 a 5 mohou postupovat souběžně s grafickým náhledem. Každý dokončený krok doprovodí opakovatelný scénář. Vydání ISO zahrne zaznamenané výsledky testů na jednom a více jádrech a ruční průchod ve VirtualBoxu.

## Jarvis pro celý počítač

Jarvis bude dostupný z nabídky Start, klávesovou zkratkou i příkazem `jarvis`. Studio může témuž asistentovi předat právě otevřený projekt nebo vybranou chybu. Po zavření Studia zůstávají systémové funkce dostupné.

| Krok | Řešení | Přejímka |
|---|---|---|
| J1 – ovládání offline | Český panel s textovým vstupem a nabídkou příkladů. První příkazy rozpozná místní seznam frází. Desktop zpřístupní konkrétní akce pro otevření aplikace, zobrazení stavu sítě, verze systému a dostupné aktualizace. Změnu nastavení provede pod oprávněními přihlášeného uživatele až po zobrazení a potvrzení návrhu. | V QEMU bez síťové karty zadat „otevři soubory“, „jakou mám verzi?“ a „přepni klávesnici na českou“. První dvě úlohy fungují okamžitě. Zrušení třetí zachová původní rozložení. |
| J2 – rozhovor v češtině | Volitelný model poběží přes `llama-server` na vlastním PC nebo serveru v LAN. Klient EnoaOS použije stávající TLS sockety, nastavitelnou adresu HTTPS a rozhraní `/v1/chat/completions`. Model může navrhnout akci ze stejného seznamu jako J1. Klient ověří argumenty a oprávnění. | Vyzkoušet různé české formulace, chybnou odpověď modelu a nedostupný server. Po výpadku zůstane funkční J1. Změřit dobu odpovědi a spotřebu RAM na cílovém hardwaru před výběrem modelu a ověřit jeho licenci. |
| J3 – návaznost na Studio | Uživatel vybere chybu sestavení a uvidí, jaký úryvek výstupu předá asistentovi. Jarvis vysvětlí příčinu, otevře příslušný soubor a případnou opravu nabídne jako změnu k prohlédnutí. Návrh struktury nového projektu využije stejnou službu v milníku 6. | Vyvolat chybu v ukázkovém projektu, otevřít správný řádek a odmítnout navrženou opravu. Obsah projektu zůstane stejný. |
| J4 – hlas | Po doplnění zvukového vstupu přidat tlačítko „Podrž a mluv“. První prototyp přepisu využije vícejazyčný model whisper.cpp na vlastním stroji. Panel ukáže český přepis před provedením akce. Hlasové odpovědi vyžadují zvlášť přehrávání zvuku a českou syntézu řeči. | Na fyzickém mikrofonu nadiktovat „otevři nastavení“, zkontrolovat přepis a otevřít panel. Ověřit konec nahrávání po uvolnění tlačítka. |

J1 může začít souběžně s prací na Studiu. První verze využije existující desktopovou nabídku a terminál. Samostatné plovoucí okno naváže na okenní API z milníku 2. Rozhraní klienta vychází z [dokumentace síťových syscallů EnoaOS](SYSCALLS.md), [dokumentace llama-server](https://github.com/ggml-org/llama.cpp/blob/master/tools/server/README.md) a [dokumentace modelů whisper.cpp](https://github.com/ggml-org/whisper.cpp/blob/master/models/README.md).


### J5 – osobní kalendář a telefon

Jarvis bude umět požadavek „Připomeň mi ve středu dvaadvacátého, že má Jana narozeniny“. V navazující větě „ráno v devět“ zachová osobu i událost. Při chybějícím měsíci nebo rozporu mezi datem a dnem v týdnu si vyžádá upřesnění. Rozliší jednorázovou připomínku od narozenin opakovaných každý rok a čas upozornění od data samotné události.

- První propojení využije Google Kalendář a autorizaci uživatele přes OAuth. Návrh ukáže název, konkrétní datum, kalendář, opakování a čas upozornění v uživatelově časovém pásmu. Jarvis potvrdí uložení až po odpovědi služby. Opakování požadavku po výpadku musí zabránit duplicitě.
- Na Androidu i iPhonu otestovat zobrazení ve stejném synchronizovaném Google kalendáři a skutečné upozornění s povolenými oznámeními. Vlastní účty EnoaOS k tomuto kroku nepotřebujeme.
- Přímé párování telefonu bude samostatná etapa. Doprovodná aplikace EnoaOS pro Android a iOS nabídne párování přes QR, volbu sdílených funkcí a odpojení zařízení. Přístup k místním kalendářům bude vyžadovat souhlas na telefonu.
- Přejímka: vytvořit testovací narozeniny českým rozhovorem, vyjasnit datum a roční opakování, ověřit jednu událost i po opakovaném odeslání a doručení upozornění na každé platformě. Odvolání přístupu a práce offline musí mít srozumitelný stav.
