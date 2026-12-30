# Plocha a Enoa Terminal

První verze desktopu používá vlastní framebuffer a bitmapový font. Má tapetu,
horní stavový panel, spodní lištu a jedno okno **Enoa Terminalu** s vlastním
shellem EnoaOS. Nevyžaduje externí desktop ani příkazový interpret.

## 0.9: ovládání jako ve Windows

Od 0.9 se plocha ovládá jako Windows, vzhled zůstává Aurora. Horní lišta a dok
zmizely; vše je v **hlavním panelu** dole:

- **Start** vlevo otevře nabídku nad tlačítkem: připnuté aplikace, Systém
  (Nastavení, Správce úloh, Enoa Security), přihlášený uživatel, Odhlásit, Vypnout.
- **Tlačítka aplikací**: připnuté Soubory, Terminál, Web a Studio, za nimi každé
  další otevřené okno. Klik spustí aplikaci, přepne na její okno, nebo okno
  minimalizuje, když už je v popředí. Proužek pod ikonou = běží, delší = v popředí.
- **Oznamovací oblast** vpravo: síť (klik otevře stav sítě), CZ/US (Nastavení),
  čas a datum. Úplně vpravo je okraj **Zobrazit plochu** (druhý klik okna vrátí).
- Pravé tlačítko na panelu: Správce úloh a Nastavení.

Okna mají plochá tlačítka minimalizovat / maximalizovat / zavřít (zavřít je při
najetí červené). Dvojklik na titulek okno maximalizuje nebo obnoví, přetažení
maximalizovaného okna ho obnoví pod kurzorem, přetažení k okraji ho přichytí.

| Zkratka | Akce |
|---|---|
| Win (puštění) | Start |
| Win+E | Soubory |
| Win+D, Win+M | Zobrazit plochu / vrátit okna |
| Win+↑ / Win+↓ | Maximalizovat / obnovit, pak minimalizovat |
| Win+← / Win+→ | Přichytit k levé / pravé polovině |
| Alt+Tab, Alt+Shift+Tab | Přepínač oken (puštěním Alt se přepne) |
| Alt+F4 | Zavřít okno v popředí |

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
| Win / F1 nebo `start` | Otevře nabídku Start |
| F2 nebo `settings` | Otevře vlastní Nastavení EnoaOS |
| Šipky nahoru/dolů, Tab, Enter | Výběr a potvrzení položky nabídky |
| Esc v nabídce Start / Nastavení | Zavře nabídku / vrátí se do Startu |
| `keymap cz` / `keymap us` | Změní a uloží rozložení klávesnice |
| Ctrl+Alt+C / Ctrl+Alt+U | Okamžitě vybere CZ / US, funguje i při přihlašování |

Výchozí rozložení je české QWERTZ: `ěščřžýáíé` na horní řadě, číslice se
Shiftem, diakritika v UTF-8, mrtvá čárka a háček. Pravý Alt (AltGr) zpřístupňuje
například `@` (V), `\\` (Q), `|` (W), `[]` (F/G), `{}` (B/N) a `<>` (čárka/tečka).
Stavový panel ukazuje CZ nebo US. `keymap` ukládá volbu do `/etc/keymap`;
klávesové zkratky mění rozložení jen do restartu. Při přihlášení heslem vytvořeným
na US rozložení lze nejprve stisknout Ctrl+Alt+U.

Terminál i textový vstup v libenoa umí české znaky a mažou celý znak jedním
Backspacem. Názvy uživatelských účtů a názvy souborů zůstávají v této verzi ASCII;
obsah textových souborů může obsahovat UTF-8.

Přepnutí mezi režimem okna a konzolí mění rozměry textové mřížky a vyčistí
obrazovku. Skrytí a opětovné otevření okna text nemaže. Příkazy, lokální účty,
licence, instalace a aktualizace používají stávající shell. Klávesové zkratky
plochy fungují při zadávání příkazu; nepřebírají vstup hesel ani spuštěných aplikací.

Start otevírá terminál, nastavení, odhlášení a vypnutí. Nastavení nabízí přepnutí
a uložení CZ/US klávesnice, výběr další tapety a zobrazení edice. Free edice
při pokusu o změnu tapety zobrazí požadavek na edici Osobní. Nabídky se otevírají
jen v přihlášené nebo live shellové relaci; nepřebírají zadávání hesla ani vstup aplikace.

Toto je první základ desktopu: ovládání klávesnicí, jeden terminál a nabídky,
vykreslování v kernelu. Myš, přesouvání oken, více terminálů, scrollback a schránka zatím nejsou
implementované. Grafické ukázkové aplikace stále kreslí přímo na framebuffer;
jejich výstup není izolovaný do oken. Příkaz `desktop` plochu překreslí.

`make test-desktop` ověřuje kreslení na paměťovém framebufferu: zachování obsahu
při skrytí, výstup na pozadí, scrollování pouze uvnitř okna, hranice paměti,
rozteč řádků a oba formáty RGB/BGR. Plné ověření startu a instalace vyžaduje
`make test` a `make test-install`, případně spuštění nového ISO ve VirtualBoxu.

## 0.6.2: PS/2 mouse and Enoa Soubory

Use VirtualBox PS/2 Mouse as pointing device. USB tablet is not supported.
The panel launches Start, Terminal and Soubory. F3 or `files` opens the file explorer.
Click a row to select; click the selected row or press Enter to open. Backspace
returns to the parent folder or closes a text preview; Ctrl+R refreshes.
Lists show up to 128 entries; arrow keys scroll the selection. Text previews
read at most 2047 bytes and never execute or modify the file.

This increment does not yet include window dragging, resizing, file creation,
copy/paste, deletion, scroll wheel, or USB HID. Existing terminal output is retained.
The login now displays the active CZ/US layout.

## 0.6.3

Terminal and file windows can be dragged by the title bar; `_` and `x` hide
the retained window. Explorer has folder/file icons, a navigation sidebar
on wide displays, selection highlighting and clipped status text.

Use `+ Slozka` or Ctrl+O to create an ASCII-named folder (Enter saves, Esc cancels).
Ctrl+C copies the selected regular file path; Ctrl+V streams a copy into the
current directory. Directory copying is not supported. Existing targets are
refused with O_EXCL. An I/O error may leave a partial new copy, clearly reported.
The preview renderer accepts an optional `files` argument for visual checks.

## 0.6.4: Enoa desktop layout

The full-width taskbar is replaced by a centered rounded dock: Enoa launcher,
Terminal, Soubory and Nastaveni. Active application indicators and keyboard
fallbacks remain. Windows reserve the dock area when dragged. The centered
launcher has three application cards and separate logout/power controls.
Closing it restores the prior window. The narrow layout keeps text labels.
No network indicator or other unavailable system feature is simulated.

### Local project preview

Put project names in `/etc/studio.domains`, one ASCII hostname per line.
These names resolve to 127.0.0.1 before /etc/hosts or DNS, including offline.
For example, add `muj-projekt.cz`, start `bg preview /home/paulie/web`, then
open `http://muj-projekt.cz:8080/` in Enoa Web. Files are read on every
request, so reloading shows what was just saved.

## Enoa Studio (`code`)

![Enoa Studio: files, editor with HTML highlighting and the live preview](images/enoa-studio-0.8.png)

`code /home/paulie/web` opens a project folder (created if missing) in a
three-pane development environment: files on the left, the editor in the
middle and a live preview of the page on the right. On the first start the
folder gets `studio.conf`:

```ini
domain=web.local      # resolves to this machine only, works offline
port=8080             # local server port
run=                  # command for Ctrl+R; {file} = the open file
```

Studio registers the domain with the system (`PROJECT_DOMAIN`; programs
cannot write `/etc`) and starts
`preview -q FOLDER PORT` in the background (or reuses a server that already
serves this folder; another project's port is skipped). The preview pane
fetches the page over HTTP from that server and renders it as text with
colours: headings, paragraphs, lists, links, bold, code, `<pre>`, images as
`[obrazek: alt]`, form fields, tables, entities and inline `color:` styles.
Saving refreshes it; opening an `.html` file switches the preview to it.

| Keys | |
|---|---|
| Ctrl+E | file tree ⇄ editor (arrows, Enter/→ open, ← collapse, Del delete) |
| Ctrl+P / Ctrl+W | preview on/off / scroll the preview |
| Ctrl+S | save (and refresh the preview; saving studio.conf applies it) |
| Ctrl+R | run: `run=` from studio.conf, Lua files with `lua`, HTML refreshes |
| Ctrl+N | new file in the selected folder (`name/` makes a folder) |
| Ctrl+L | reload the preview |
| Ctrl+Q | quit; the project's server keeps running |

The editor keys are the same as in `edit` (find, go to line, undo, cut and
paste lines); both programs share `user/lib/textedit`. `make test-code`
covers the whole flow without a network card.

`preview DIR [PORT]` serves a whole folder: `index.html` (or `index.htm`) for
a folder, a file listing when there is none, content types for HTML, CSS,
JavaScript, JSON, images, fonts, audio and video, 301 for a folder without
its trailing slash, 404 for missing files and 400 for paths that try to
leave the folder with `..`. `preview FILE [PORT]` serves that file at `/` and
the files beside it for everything else. Each request is logged as
`status  request line  (bytes)`. The default port is 8080; a second project
can run on another port at the same time.

The user ABI adds NET_LISTEN (27, TCP port) and NET_ACCEPT (28, listener fd).
Listeners bind exclusively to 127.0.0.1 and queue up to 16 connections that
have not been accepted yet. Accept waits for a connected fd;
read/write/close reuse the connection ABI. Close the listener to release the port.

Start Studio from the desktop or with `studio`. Hover over a layout or colour
to preview it, then choose Continue. The wizard exports an editable HTML file
with inline CSS into the current user's home. An existing file is never replaced.
The preview program can serve the exported file.

From the live desktop select Instalace or type `install`. Choose Czech/English
setup, the installed keyboard layout and a target disk. A clean installation
requires typing the displayed confirmation and creates a local administrator on
first boot. Upgrades keep the existing accounts. The language choice applies to
setup. The original console installer remains accessible through `install text`.
