# Přihlášení a aktualizace před přihlášením

Přihlašovací obrazovka má vlastní středový avatar, jméno účtu, pole hesla a
zprávu o výsledku. Vychází z rozvržení Windows 11, používá vlastní kreslení a
identitu EnoaOS. Start ani terminál nejsou během přihlášení přístupné. Heslo se
nikdy nepředává rendereru ani nevypisuje na sériový port; renderer dostává jen
počet znaků. Po ověření se pracovní kopie hesla vynuluje.

Úvodní vytvoření účtu zůstává v textovém průvodci. Live ISO má vlastní live
relaci bez přihlášení. Ctrl+Alt+C/U přepíná CZ/US i na přihlašovací obrazovce.

## Aktuálně fungující lokální aktualizace

Na instalovaném systému se před přihlášením hledá `/system/update/pending.enu`.
Pokud soubor existuje, systém zobrazí samostatnou aktualizační obrazovku,
ověří podpis, strukturu a verzi balíku. Pouze novější verzi předá stávajícímu
updateru se zálohováním. Po úspěchu odstraní čekající balík a restartuje systém.
Neplatný, stejný nebo starší balík se neinstaluje. Při chybě se pokračuje
k přihlášení; balík zůstane pro diagnostiku. Procenta se neodhadují: splash
ukazuje skutečnou fázi ověřování, instalace nebo restartu.

## Online kanál (od 0.7.1)

Od verze 0.7.1 systém stahuje aktualizace sám přes HTTPS ze statického
endpointu `https://enoasoft.cz/enoaos/channel.json` (přepis v
`/etc/update-channel`). Příkazy `update check`, `update online` a
`update policy off|notify|auto` popisuje [UPDATES.md](UPDATES.md#online-channel).
Pole kanálu:

| Pole | Typ | Význam |
|---|---|---|
| `schema` | integer | Verze formátu, první verze 1 |
| `version` | string | Vydaná verze ve tvaru MAJOR.MINOR.PATCH |
| `package_url` | string | Absolutní HTTPS adresa podepsaného `.enu` balíku |
| `size` | integer | Velikost balíku v bajtech |
| `sha256` | string | 64 hex znaků pro kontrolu staženého souboru |
| `development_key` | bool | Balík je podepsán vývojovým klíčem |

Klient ověří TLS a manifest, omezí velikost stahování, stáhne do
`/system/update/incoming.enu`, ověří velikost, hash, podpis `.enu` vůči klíči
sestavení i shodu verze a teprve potom připraví balík jako
`/system/update/pending.enu` pro následující start. Samotné číslo verze, webová stránka ani hash nenahrazují
kryptografický podpis balíku. Bez připojení musí zůstat dostupné přihlášení.

Produkční server musí poskytovat balíky podepsané produkčním klíčem, který
odpovídá veřejnému klíči v produkčním kernelu. Současné vývojové ISO používá
veřejný vývojový klíč a je určeno pro testování.
