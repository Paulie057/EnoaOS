# Architektura plochy EnoaOS

Cíl: plocha (Enoa Shell) je **samostatná část systému**, na které se dá
pracovat odděleně od kernelu – s vlastní složkou, vlastními testy, simulátorem
na PC a později jako samostatný proces. Aplikace (Soubory, Web, Nastavení,
Studio, EnoaK, …) jsou **samostatné programy** s vlastními okny.

## Výchozí stav (0.9.0)

Celá plocha běží v kernelu:

| Soubor | Co dělá dnes |
|---|---|
| `kernel/drivers/console.cpp` (~120 KB, do 0.9.0) | textový terminál + framebuffer + kompozitor, panel úloh, Start, okna, kreslení všech aplikací |
| `kernel/shell.cpp` (~130 KB) | příkazová řádka + logika plochy (`desktop_input`, `desktop_action`), Soubory, Web, Nastavení, … |
| `kernel/drivers/window_stack.h`, `window_geometry.h` (dnes `desktop/wm/`) | pořadí oken, umístění, přichycení |

Programy v userspace mají pro grafiku jen syscall `FB_FILL`; chybí sdílená
paměť, okna, roury i `fork`. Pád kódu plochy je pád kernelu.

## Cílový stav

```
┌──────────────────────────── userspace ─────────────────────────────┐
│  Soubory   Web   Nastavení   Studio   EnoaK   Terminál  …   (aplikace)
│     │        │        │         │       │        │       libenoa-ui
│     └────────┴────────┴─── okenní protokol (IPC + sdílené plochy) ─┐
│                                                                   ▼
│        Enoa Desktop  (/system/desktop)                             │
│        ├─ kompozitor a správce oken (wm/)                          │
│        └─ Enoa Shell: panel úloh, Start, ikony plochy (shell/)     │
├──────────────────────────── kernel ─────────────────────────────────┤
│  framebuffer, vstup (klávesnice/myš), sdílená paměť, IPC, procesy   │
│  nouzový textový terminál, když desktop neběží nebo spadne         │
└─────────────────────────────────────────────────────────────────────┘
```

Odpovídá rozdělení ve Windows: kernel ≈ ntoskrnl + ovladače, Enoa Desktop ≈
dwm.exe + explorer.exe, aplikace ≈ samostatné procesy s okny.

## Fáze

### Fáze 0 – simulátor a složka `desktop/` (hotovo)

- `desktop/sim/`: skutečný kód plochy běží na PC v okně (`EnoaDesktop.exe`)
  i bez okna (`make desktop-sim-test`, snímky obrazovky).
- Soubory v simulátoru jsou v pískovišti `enoa-root` vedle `.exe`.
- Logika sezení (`desktop/sim/session.cpp`) je zatím **kopie** části
  `kernel/shell.cpp`; fáze 1 ji nahradí sdíleným kódem.

### Fáze 1a – kód plochy ve složce `desktop/` (hotovo)

`kernel/drivers/console.cpp` (2 600 řádků v jednom souboru) je rozdělený do
`desktop/` bez změny chování – snímky obrazovky před a po jsou bajtově shodné:

| Složka | Obsah |
|---|---|
| `desktop/internal.h` | sdílený stav a pomocné funkce plochy (namespace `desk`) |
| `desktop/core/` | stav (framebuffer, okna, data aplikací), inicializace |
| `desktop/gfx/` | pixely a ukazatel, kreslení (text, tapety, zaoblení, stíny), fonty, ikony |
| `desktop/term/` | textová mřížka terminálu, ANSI sekvence, `console::write` |
| `desktop/wm/` | správce oken: rozložení, titulky, Alt+Tab, kompozitor, myš, `window_stack.h`, `window_geometry.h` |
| `desktop/shell/` | panel úloh, Start, ikony plochy, přihlášení, úvodní animace |
| `desktop/apps/` | okna aplikací: Soubory, Web, Nastavení, Úlohy, Ochrana, EnoaK, Aktualizace, průvodce |

Veřejné rozhraní je zatím `kernel/drivers/console.h` (namespace `console`).
Kernel linkuje všechny `desktop/**/*.cpp` kromě `desktop/sim/`.

### Fáze 1b – sezení plochy přes `platform.h`

Logika sezení z `kernel/shell.cpp` (`desktop_input`, `desktop_action`,
Soubory, Web, Nastavení) se přesune do `desktop/shell/session.cpp` a se
systémem bude mluvit jen přes `desktop/platform.h`: výpis složky, čtení
souboru, mkdir, koš, uživatel, síť, čas, rozložení klávesnice, vypnutí.
Kernel ho implementuje v `kernel/desktop_platform.cpp`, simulátor v
`desktop/sim/platform_host.cpp` – simulátor pak běží na **stejném** sezení
jako EnoaOS a `desktop/sim/session.cpp` zmizí.

Hotovo, když: kernel se sestaví, projdou všechny dosavadní testy (`test-desktop`,
`test-windows`, `test-dock`, `test`, `test-install`), simulátor používá sdílené
sezení a `desktop/` nezávisí na ničem z `kernel/` kromě `console.h`, `keymap.h`
a `platform.h`.

### Fáze 2 – plocha jako samostatný proces

Potřebné od kernelu (část navazuje na POSIX roadmapu 0.9):

1. **Plochy (surfaces) ve sdílené paměti** – proces si alokuje buffer, který
   kernel namapuje i kompozitoru.
2. **Vstupní fronta** – syrové události klávesnice a myši; dostává je jen
   proces s právem desktopu.
3. **IPC** – porty pro zprávy (vytvoř okno, překresli, událost, zavři).
4. **Spuštění s předanými handly** a **PTY** pro Terminál.

Desktop (`/system/desktop`) pak dostane framebuffer, kreslí sám a kernel ho
při pádu restartuje; mezitím ukáže nouzový textový terminál.

### Fáze 3 – aplikace jako samostatné programy

- Okenní protokol + knihovna `user/lib/ui` (Aurora prvky: tlačítka, seznamy,
  textová pole, posuvníky) pro aplikace.
- Postupně: Terminál, Soubory, Nastavení, Správce úloh, Web, EnoaK, Studio.
- Každá aplikace má vlastní proces; pád aplikace nezavře plochu.

## Pravidla pro práci na ploše

- Nový kód plochy patří do `desktop/`, ne do `kernel/`.
- Každá změna se dá vyzkoušet v simulátoru (`make desktop-sim-win`,
  `make desktop-sim-test`) a má host test.
- Kód v `desktop/` nesmí volat kernel přímo, jen přes `platform.h` (od fáze 1b).
- Sdílený stav patří do `desktop/internal.h`; nový soubor do složky podle oblasti.
