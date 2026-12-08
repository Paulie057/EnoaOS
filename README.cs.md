<div align="center">

# EnoaOS

**Vývojářský operační systém od EnoaSoft, postavený od nuly.**
Vlastní UEFI bootloader · vlastní x86-64 kernel v C++20 · vlastní ovladače · vlastní userspace

[![CI](https://github.com/Paulie057/EnoaOS/actions/workflows/ci.yml/badge.svg)](https://github.com/Paulie057/EnoaOS/actions/workflows/ci.yml)
[![Licence](https://img.shields.io/badge/licence-source--available-orange)](LICENSE)
![Verze](https://img.shields.io/badge/verze-0.6%20%22Genesis%22-blue)

[English](README.md) · [Architektura](docs/ARCHITECTURE.md) · [Sestavení](docs/BUILDING.md) · [Syscally](docs/SYSCALLS.md) · [Roadmapa](docs/ROADMAP.md) · [Změny](CHANGELOG.md)

<img src="docs/images/personal-edition-0.5.png" alt="EnoaOS 0.5: aktivace licence a tapeta edice Personal" width="860">

</div>

---

> [!IMPORTANT]
> EnoaOS je **source-available, ne open source**. Kód můžeš číst, studovat a
> sestavit pro soukromé vyzkoušení. Šíření, komerční použití a odvozená díla
> vyžadují svolení EnoaSoft. Viz [LICENSE](LICENSE) (anglicky, závazné znění).

> [!WARNING]
> EnoaOS je pre-alpha software s plným přístupem k hardwaru a **zapisuje na
> disk**. Používej QEMU nebo počítač bez důležitých dat.

## O projektu

EnoaOS má být operační systém EnoaSoft pro vývojáře webů, her a mobilních
aplikací: vlastní kernel, uživatelské účty zakládané při instalaci, licence
Free / Osobní / EnoaSoft a integrace nástrojů EnoaSoft jako je
**Enoa Engine**.

Dnes je to raná, ale skutečná verze: bootuje na UEFI počítačích, spravuje
paměť a procesy, čte i zapisuje FAT32 disk, spouští izolované uživatelské
programy a má lokální uživatelské účty.

## Co umí

| Oblast | Stav |
|---|---|
| **Boot** | EnoaBoot (UEFI bez gnu-efi): grafický režim, načtení ELF kernelu, stránkování, předání mapy paměti |
| **Paměť** | alokátor fyzických stránek, vlastní tabulky stránek, W^X + NX, kernel heap, oddělené adresní prostory procesů |
| **CPU a přerušení** | GDT/TSS, IDT, ACPI (MADT, FADT, vypnutí), LAPIC timer, IOAPIC, ukládání FPU/SSE |
| **Plánovač** | preemptivní round-robin, kernel thready, sleep, wait queues, mutexy |
| **Userspace** | procesy v ring 3, `syscall`/`sysret`, ELF loader, argumenty, pracovní adresář, soubory; pád programu nezabije kernel |
| **Úložiště** | PCI, AHCI SATA, GPT/MBR, FAT32 **čtení i zápis** s dlouhými názvy, VFS |
| **Systém** | hodiny reálného času, SHA-256/512, účty v `/etc/passwd` (solené hashe), průvodce prvním spuštěním, přihlášení |
| **Instalace a aktualizace** | instalační/live ISO, systém z RAM disku, GPT + FAT32, čistá instalace nebo upgrade se zachováním dat, podepsané balíky `.enu` se zálohou a návratem |
| **Pro vývojáře** | terminál s ANSI/VT100 (256 barev i true color, pohyb kurzoru, klávesy VT), editor `edit` se zvýrazněním syntaxe (C/C++, JS/TS, Python, Lua, Rust, Go, shell, JSON, Makefile, Markdown), **Lua 5.4** s interaktivním REPL, knihovna jazyka C pro portování programů, `malloc`/`new` v programech |
| **Licence** | klíče podepsané Ed25519 ověřované offline, edice Free / Osobni / EnoaSoft, vodoznak, tapety a balíky podle edice, nástroj na vydávání klíčů |

## VirtualBox

1. Stáhni `enoaos-X.Y.Z.iso` (Releases / CI) nebo ho sestav: `make iso`.
2. Nový virtuál: typ *Other (64-bit)*, **zapnout EFI**, 1 GB RAM, disk 8 GB na řadiči **SATA**, ISO v mechanice.
3. Spusť, napiš `install`, vyber disk 1, potvrď `ANO`, vyjmi ISO a dej `reboot`.

Podrobný návod a skript, který virtuál vytvoří: [docs/VIRTUALBOX.md](docs/VIRTUALBOX.md).

**Aktualizace:** `update online` stáhne a ověří novou verzi přes HTTPS a nainstaluje ji při dalším startu
(`update policy auto` to dělá samo). Ručně: `update apply /cesta/enoaos-X.Y.Z.enu` (podepsaný balík, automatická záloha),
`update rollback` vrátí předchozí verzi. Nebo spusť novější ISO a v `install` zvol **[a] aktualizovat** –
účty, licence a data zůstanou. Viz [docs/UPDATES.md](docs/UPDATES.md).

**Skutečné PC a notebooky:** ISO zapiš na flashku (Rufus v režimu DD), vypni Secure Boot a nabootuj
z položky UEFI. Funguje víc jader procesoru, USB klávesnice, myš, huby i flashky (FAT32 i exFAT v `/media`), NVMe i SATA
disky a síť Intel I219 / Realtek RTL8111; Wi-Fi a touchpady zatím ne. Viz [docs/HARDWARE.md](docs/HARDWARE.md).

**Enoa Studio:** `code /home/paulie/web` otevře vývojové prostředí: vlevo soubory, uprostřed editor,
vpravo živý náhled stránky, který se obnoví po každém uložení (^S). Složka dostane `studio.conf`
s vlastní doménou (např. `web.local`), která funguje jen v tomto počítači, a spustí se lokální server.
^R spustí aktuální soubor (Lua) nebo příkaz `run=` z konfigurace.

**Programování přímo v systému:** `edit main.c` otevře celoobrazovkový editor (^S uložit, ^Q konec,
^F hledat, ^G na řádek, ^Z zpět), `lua` spustí interaktivní Lua (Ctrl+D konec), `lua skript.lua` spustí skript.
C programy se sestavují proti `user/libc`, viz [docs/SYSCALLS.md](docs/SYSCALLS.md#c-programs).

**Síť pro programy:** `ping enoasoft.cz`, `fetch https://enoasoft.cz/ index.html`. Programy z `/bin`
se spouští i bez `run`. Vlastní programy mají TCP i HTTPS spojení přes systémová volání,
viz [docs/SYSCALLS.md](docs/SYSCALLS.md#network).

## Rychlý start (sestavení ze zdrojáků)

```sh
sudo apt install clang lld nasm python3-pil fonts-dejavu-core \
                 mtools dosfstools gdisk qemu-system-x86 qemu-utils ovmf \
                 xorriso python3-cryptography
git clone https://github.com/Paulie057/EnoaOS.git && cd EnoaOS
make run
```

Při prvním spuštění zadáš jméno, heslo, název počítače a případně licenční klíč (Enter = Free). Vše se ukládá na
disk image, takže to přežije restart. `make clean` vytvoří čistý image.

Na skutečném PC: zapiš `build/enoaos.img` na USB (`dd`, flashka se smaže),
vypni Secure Boot a bootuj v UEFI režimu.

## Edice

| | Free | Osobní | EnoaSoft |
|---|:---:|:---:|:---:|
| Celý systém | ✓ | ✓ | ✓ |
| Watermark „Aktivujte EnoaOS“ a výzvy k upgradu | ✓ | – | – |
| Vlastní tapeta | – | ✓ | ✓ |
| Počet míst | 1 | 1 | např. 10 |
| Enoa Engine a předinstalované aplikace v instalátoru | – | – | ✓ |

Klíč se aktivuje v průvodci nebo příkazem `license activate KLÍČ` (případně cestou k souboru `.lic`).
Vydávání klíčů: `tools/enoa-license.py` (viz anglické README a [docs/LICENSING.md](docs/LICENSING.md)).
Oficiální sestavení musí používat produkční veřejný klíč EnoaSoft (`make LICENSE_PUBKEY=…`);
bez něj se použije veřejný vývojový klíč z `keys/dev` a systém hlásí `DEV KEY`.

## Přispívání, bezpečnost, licence

- Chyby a nápady: [issues](https://github.com/Paulie057/EnoaOS/issues), pravidla v [CONTRIBUTING.md](CONTRIBUTING.md)
- Bezpečnostní chyby hlas soukromě podle [SECURITY.md](SECURITY.md)
- Copyright © 2026 EnoaSoft. Všechna práva vyhrazena. [EnoaSoft Source-Available License](LICENSE)
