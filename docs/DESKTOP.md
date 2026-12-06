# Plocha a Enoa Terminal

První verze desktopu používá vlastní framebuffer a bitmapový font. Má tapetu,
horní stavový panel, spodní lištu a jedno okno **Enoa Terminalu** s vlastním
shellem EnoaOS. Nevyžaduje externí desktop ani příkazový interpret.

Průvodce prvním spuštěním a přihlášení se zobrazují v terminálu. Po přihlášení
se otevře plocha. V live ISO zůstává terminál otevřený s pokyny k instalaci.

| Ovládání | Akce |
|---|---|
| Enter nebo Ctrl+T na ploše | Otevře uložené okno terminálu |
| Psaní na ploše | Otevře terminál a zadá napsaný znak |
| Ctrl+D nebo Esc při zadávání příkazu | Skryje terminál, zachová text i rozepsaný příkaz |
| `desktop` | Zobrazí plochu |
| `terminal` | Přepne do terminálu v okně |
| `console` | Přepne do konzole přes celou obrazovku |
| Ctrl+L nebo `clear` | Vyčistí terminál |

Přepnutí mezi režimem okna a konzolí mění rozměry textové mřížky a vyčistí
obrazovku. Skrytí a opětovné otevření okna text nemaže. Příkazy, lokální účty,
licence, instalace a aktualizace používají stávající shell. Klávesové zkratky
plochy fungují při zadávání příkazu; nepřebírají vstup hesel ani spuštěných aplikací.

Toto je první základ desktopu: ovládání klávesnicí, jedno pevné okno, vykreslování
v kernelu. Myš, přesouvání oken, více terminálů, scrollback a schránka zatím nejsou
implementované. Grafické ukázkové aplikace stále kreslí přímo na framebuffer;
jejich výstup není izolovaný do oken. Příkaz `desktop` plochu překreslí.

`make test-desktop` ověřuje kreslení na paměťovém framebufferu: zachování obsahu
při skrytí, výstup na pozadí, scrollování pouze uvnitř okna, hranice paměti,
rozteč řádků a oba formáty RGB/BGR. Plné ověření startu a instalace vyžaduje
`make test` a `make test-install`, případně spuštění nového ISO ve VirtualBoxu.
