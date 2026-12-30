# Architektura plochy EnoaOS

Cíl: plocha (Enoa Shell) je **samostatná část systému**, na které se dá
pracovat odděleně od kernelu – s vlastní složkou, vlastními testy, simulátorem
na PC a později jako samostatný proces. Aplikace (Soubory, Web, Nastavení,
Studio, EnoaK, …) jsou **samostatné programy** s vlastními okny.

## Výchozí stav (0.9.0)

Celá plocha běží v kernelu:

| Soubor | Co dělá dnes |
|---|---|
| `kernel/drivers/console.cpp` (~120 KB) | textový terminál + framebuffer + kompozitor, panel úloh, Start, okna, kreslení všech aplikací |
| `kernel/shell.cpp` (~130 KB) | příkazová řádka + logika plochy (`desktop_input`, `desktop_action`), Soubory, Web, Nastavení, … |
| `kernel/drivers/window_stack.h`, `window_geometry.h` | pořadí oken, umístění, přichycení |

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

### Fáze 1 – plocha jako modul (v kernelu, ale oddělená)

Přesun kódu z `console.cpp` a `shell.cpp` do `desktop/`, bez změny chování:

| Složka | Obsah |
|---|---|
| `desktop/gfx/` | kreslení (obdélníky, zaoblení, stíny, průhlednost), fonty, ikony, tapety |
| `desktop/wm/` | správce oken: pořadí, umístění, přichycení, titulky, Alt+Tab, kompozice |
| `desktop/shell/` | panel úloh, Start, ikony plochy, oznamovací oblast, sezení (dnešní `desktop_input`/`desktop_action`) |
| `desktop/apps/` | dočasně: zobrazení Souborů, Webu, Nastavení, Úloh, … (do fáze 3) |
| `desktop/platform.h` | **jediné rozhraní** k systému: výpis složky, čtení souboru, mkdir, koš, uživatel, síť, čas, rozložení klávesnice, vypnutí |

Kernel implementuje `platform.h` v `kernel/desktop_platform.cpp`, simulátor v
`desktop/sim/platform_host.cpp`. Simulátor pak běží na **stejném** kódu sezení
jako EnoaOS. V `kernel/drivers/console.cpp` zůstane jen textový terminál a
ovladač framebufferu.

Hotovo, když: kernel se sestaví, projdou všechny dosavadní testy (`test-desktop`,
`test-windows`, `test-dock`, `test`, `test-install`), simulátor používá sdílené
sezení a `desktop/` nezávisí na ničem z `kernel/` kromě `platform.h`.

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
- Kód v `desktop/` nesmí volat kernel přímo, jen přes `platform.h` (od fáze 1).
