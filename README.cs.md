<div align="center">

# EnoaOS

**Vývojářský operační systém od EnoaSoft, postavený od nuly.**
Vlastní UEFI bootloader · vlastní x86-64 kernel v C++20 · vlastní ovladače · vlastní userspace

[![CI](https://github.com/Paulie057/EnoaOS/actions/workflows/ci.yml/badge.svg)](https://github.com/Paulie057/EnoaOS/actions/workflows/ci.yml)
[![Licence](https://img.shields.io/badge/licence-source--available-orange)](LICENSE)
![Verze](https://img.shields.io/badge/verze-0.5%20%22Genesis%22-blue)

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
Free / Osobní / Firemní / EnoaSoft a integrace nástrojů EnoaSoft jako je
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
| **Licence** | klíče podepsané Ed25519 ověřované offline, edice Free / Personal / Business / EnoaSoft, vodoznak, tapety a balíky podle edice, nástroj na vydávání klíčů |

## Rychlý start

```sh
sudo apt install clang lld nasm python3-pil fonts-dejavu-core \
                 mtools dosfstools gdisk qemu-system-x86 ovmf
git clone https://github.com/Paulie057/EnoaOS.git && cd EnoaOS
make run
```

Při prvním spuštění zadáš jméno, heslo, název počítače a případně licenční klíč (Enter = Free). Vše se ukládá na
disk image, takže to přežije restart. `make clean` vytvoří čistý image.

Na skutečném PC: zapiš `build/enoaos.img` na USB (`dd`, flashka se smaže),
vypni Secure Boot a bootuj v UEFI režimu.

## Edice

| | Free | Osobní | Firemní | EnoaSoft |
|---|:---:|:---:|:---:|:---:|
| Celý systém | ✓ | ✓ | ✓ | ✓ |
| Watermark „Aktivujte EnoaOS“ a výzvy k upgradu | ✓ | – | – | – |
| Vlastní tapeta | – | ✓ | ✓ | ✓ |
| Počet míst | 1 | 1 | dle smlouvy | např. 10 |
| Enoa Engine a předinstalované aplikace v instalátoru | – | – | – | ✓ |

Klíč se aktivuje v průvodci nebo příkazem `license activate KLÍČ` (případně cestou k souboru `.lic`).
Vydávání klíčů: `tools/enoa-license.py` (viz anglické README a [docs/LICENSING.md](docs/LICENSING.md)).
Oficiální sestavení musí používat produkční veřejný klíč EnoaSoft (`make LICENSE_PUBKEY=…`);
bez něj se použije veřejný vývojový klíč z `keys/dev` a systém hlásí `DEV KEY`.

## Přispívání, bezpečnost, licence

- Chyby a nápady: [issues](https://github.com/Paulie057/EnoaOS/issues), pravidla v [CONTRIBUTING.md](CONTRIBUTING.md)
- Bezpečnostní chyby hlas soukromě podle [SECURITY.md](SECURITY.md)
- Copyright © 2026 EnoaSoft. Všechna práva vyhrazena. [EnoaSoft Source-Available License](LICENSE)
