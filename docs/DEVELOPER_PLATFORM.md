# EnoaOS jako pracovní systém pro vývojáře

EnoaOS má být vlastní operační systém EnoaSoft pro každodenní programování,
vývoj her a práci s projekty. Cílem je vlastní desktop, Start, nastavení,
terminál, správa aplikací a nativní Enoa Engine; později také editor třídy VS Code.
Základem zůstává vlastní kernel a userspace EnoaOS.

## Co je implementované

- UEFI boot, procesy, paměť, AHCI/FAT32, lokální účty, instalace a aktualizace.
- První plocha s vlastním terminálem a nabídkou Start. Start spouští terminál,
  nastavení, odhlášení a vypnutí. Nabídky se zatím ovládají klávesnicí.
- Nastavení CZ/US klávesnice a tapety, uložení do `/etc`, zobrazení edice.
- České QWERTZ, diakritika v UTF-8, AltGr a mrtvé klávesy.

VS Code, Enoa Engine, webový prohlížeč ani Windows/Linux aplikace zatím na tomto
kernelu neběží. ELF loader dnes spouští programy sestavené pro libenoa, nikoli
libovolnou linuxovou binárku. Položka v nabídce není důkaz kompatibility aplikace.

## Pořadí práce a ověřitelné výsledky

| Etapa | Co doplnit | Podmínka dokončení |
|---|---|---|
| Desktop | PS/2 myš, události vstupu, oddělené plochy oken, focus, přesouvání, správce souborů | Současně otevřený editor a terminál; vstup i kreslení zůstávají ve správném okně |
| Pracovní projekty | Editor textu, úplné UTF-8 názvy souborů, atomické ukládání a kopírování projektů | Vytvořit, upravit, uložit a po restartu otevřít projekt bez ztráty obsahu |
| Runtime | Rozšíření libc/POSIX pro zdrojové porty: `mmap`, vlákna, synchronizace, procesy, pipes, PTY, signály, sdílené knihovny | Portovaný testovací program a shell používají popsané ABI, více procesů a pipes |
| Síť a vývojové nástroje | TCP/IP, DNS, TLS; porty Git, kompilátoru, linkeru a build nástrojů | Klonovat repo, upravit zdroj, sestavit a spustit program přímo v EnoaOS |
| Enoa Engine | Audit skutečných závislostí enginu; platformní vrstva pro soubory, vlákna, čas, okna a vstup; renderovací backend | Nejprve skutečná engine ukázka v okně, poté načtení scény a spuštění herní logiky |
| VS Code / Code - OSS | Audit Electron/Chromium/Node závislostí a port na dostupné OS API; GUI, síť a subprocessy | Otevřít projekt, editovat a uložit soubor, spustit build v integrovaném terminálu |
| Distribuce aplikací | Verze balíků, závislosti, instalace/odinstalace a obnova po chybě | Nainstalovat a aktualizovat nástroj se zachováním projektů a uživatelských nastavení |

## Grafika a Enoa Engine

UEFI framebuffer stačí na první desktop a softwarové vykreslování, neposkytuje
hardwarové OpenGL. Po auditu enginu je třeba zvolit podporované grafické API a
implementovat jeho ovladač nebo odpovídající backend. Pokud engine používá SDL,
musí existovat port SDL nebo vlastní náhrada jeho platformní vrstvy. První cíl
má být malá skutečná engine scéna; kompatibilita se neprokazuje pouhým načtením ELF.

## VS Code

Oficiální VS Code podporuje vybrané platformy Windows, macOS a Linux; EnoaOS
není jednou z nich. Electron používá Chromium a potřebuje rozsáhlý runtime.
Za pracovní směr považujeme zdrojové porty na dokumentované rozhraní EnoaOS.
Případná Linux ABI kompatibilita by byla samostatná velká etapa, nikoli vlastnost
současného ELF loaderu. Datum podpory VS Code určí až audit a splněné závislosti.

Primární podklady pro audit:

- [VS Code – systémové požadavky](https://code.visualstudio.com/docs/supporting/requirements)
- [Electron – Linux build a závislosti](https://www.electronjs.org/docs/latest/development/build-instructions-linux)

## Pravidla uživatelského prostředí

Start nabízí aplikace, které lze skutečně spustit. Nastavení ukládá pouze volby,
které systém podporuje. Stavové informace mají rozlišovat dostupnou funkci od
budoucího plánu. Edice produktu jsou Free, Osobní a EnoaSoft.
