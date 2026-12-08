# Web EnoaOS

Statický český web určený do https://enoasoft.cz/enoaos/. Zdroj je v této složce;
žádný framework, databáze ani externí fonty nejsou nutné. Hero obrázek vzniká vykreslením skutečného kódu rozhraní kernelu na build hostu.
Není označený jako screenshot běžící virtuálky. Interaktivní záložky dále na
stránce jsou vizuální ukázka; OS v prohlížeči neběží.

## Sestavení a nasazení

Balíčkování vyžaduje hostitelský clang++ a Python Pillow (stejně jako build OS).
Po `make iso update` spusť:

```sh
python3 tools/package-web.py --iso build/enoaos-$(cat VERSION).iso --update build/enoaos-$(cat VERSION).enu
python3 tools/check-web.py
```

Nahraj **obsah** `build/web-enoaos/` do serverové složky pro `/enoaos/`.
Stejný obsah je v `build/enoaos-web.zip`. GitHub Actions ho přikládá jako
artefakt `enoaos-web-dev` (sestavený s vývojovými klíči, jen pro test; veřejné vydání viz docs/RELEASE.md). Obsahuje HTML/CSS/JS, obě distribuční média,
`releases.json`, `channel.json` a `SHA256SUMS`. Metadata i odkazy vznikají
ze skutečných souborů; chybějící metadata na webu nabídnou GitHub Actions.

Endpoint `/enoaos/channel.json` bude dostupný po tomto uploadu. Je to statické
API pro aktuální verzi, velikost, URL a hash podepsaného balíku. **Kernel dosud
neprovádí HTTPS kontrolu**, takže samotné nasazení webu nezapne online update.
Balík musí mít podpis odpovídající kernelu. Veřejný vývojový klíč slouží pouze
vývojovým sestavením. Pro produkci použij `--pub` s produkčním veřejným klíčem
a odpovídající oficiální balíky. Soukromé klíče se do webu nikdy nekopírují.

Na serveru nastav `Cache-Control: no-cache` pro HTML, JSON a rozpracované
vývojové balíky; typ `application/json` pro JSON. Na Apache to řeší přiložený
`.htaccess`, pokud server povoluje `mod_headers`. Pro nginx použij ekvivalentní
konfiguraci hostitele. Nevytváří se přesměrování mimo `/enoaos/`.

Před veřejným nasazením zkontroluj skutečné odkazy, úspěšný CI běh a zobrazení
na mobilu i desktopu. V aktuální relaci nebyl dostupný prohlížeč pro vizuální QA.
