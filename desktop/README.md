# Enoa Desktop

Plocha EnoaOS: panel úloh, Start, správce oken a (zatím) zobrazení aplikací.
Plán oddělení od kernelu je v [docs/DESKTOP_ARCHITECTURE.md](../docs/DESKTOP_ARCHITECTURE.md).

## Simulátor na PC

Skutečný kód plochy (`kernel/drivers/console.cpp`, od fáze 1 `desktop/`) běží
v okně na Windows. EnoaOS není potřeba bootovat.

```sh
make desktop-sim-win      # build/desktop-sim/EnoaDesktop.exe (MinGW, bez DLL)
make desktop-sim-test     # bez okna: scénář + snímky v build/desktop-sim/shots
```

Spuštění na Windows: `EnoaDesktop.exe` nebo `EnoaDesktop.exe 1600 900`.

| Ovládání | |
|---|---|
| Win (puštění), F1 | Start |
| Win+E, Win+D, Win+šipky | Soubory, plocha, maximalizace / přichycení |
| Alt+Tab, Alt+F4 | přepínání a zavření oken |
| Ctrl+Alt+C / Ctrl+Alt+U | CZ / US klávesnice |
| Start → Vypnout, příkaz `exit` | zavře simulátor |

Soubory v simulátoru jsou ve složce `enoa-root` vedle `.exe`
(`enoa-root/Users/paulie/Desktop`, …). Simulátor nečte ani nemění nic mimo ni;
mazání a koš jsou v simulátoru vypnuté.

| Soubor | |
|---|---|
| `sim/session.*` | logika sezení (Start, Soubory, terminál, Nastavení) na hostu |
| `sim/sim_win32.cpp` | okno Windows, myš, klávesnice přes `keyboard::Keymap` |
| `sim/sim_headless.cpp` | scénář bez okna pro testy a snímky |
