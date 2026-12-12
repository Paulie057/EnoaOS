<div align="center">

# EnoaOS

**Vlastní operační systém pro vývojáře. Budovaný od základů týmem EnoaSoft.**

UEFI · x86-64 · C++20 · Aurora Desktop

[![CI](https://github.com/Paulie057/EnoaOS/actions/workflows/ci.yml/badge.svg?branch=main)](https://github.com/Paulie057/EnoaOS/actions/workflows/ci.yml)
[![Source-available](https://img.shields.io/badge/license-source--available-orange)](LICENSE)
[![Version](https://img.shields.io/badge/version-0.8.0%20Genesis-blue)](VERSION)

[English](README.md) · [Architektura](docs/ARCHITECTURE.md) · [Sestavení](docs/BUILDING.md) · [Vydání](https://github.com/Paulie057/EnoaOS/releases) · [Roadmapa](docs/ROADMAP.md)

</div>

## O projektu

EnoaOS je nezávislý operační systém pro programování, vývoj her a každodenní práci. Má vlastní UEFI bootloader, kernel v C++20, ovladače, systémová volání a userspace; není postavený na kernelu Linuxu ani Windows. Knihovny třetích stran mají vlastní licence.

Cílem je vývojářská pracovní stanice s nativními nástroji, spolehlivým hardwarem a integrovaným vývojem. **0.8.0 Genesis** je aktuální vývojová verze s prostředím Aurora. Jde o pre-alpha, nikoli systém pro produkční provoz.

> [!WARNING]
> Instalátor smaže vybraný cílový disk. Začni ve virtuálním stroji. Fyzické testy prováděj pouze na postradatelném disku s odpojenými důležitými disky. Ani live režim nezaručuje, že jsou všechna úložiště jen pro čtení.

> [!IMPORTANT]
> EnoaOS je source-available, nikoliv open source. Soukromé nekomerční vyzkoušení a příspěvky umožňuje [LICENSE](LICENSE). Komerční užití, šíření a odvozená díla podléhají podmínkám této licence; závazné je anglické znění.

## Co systém umí

Přehled popisuje implementovaný základ main, nikoli všechny rozpracované větve.

| Oblast | Implementace |
|---|---|
| EnoaBoot | Vlastní UEFI loader, validace ELF64, GOP, ověřované načítání kernelu/RAM disku a Secure Boot s klíči EnoaSoft. |
| Kernel | x86-64, virtuální paměť, W^X/NX, oddělené adresní prostory ring-3, SMP, preemptivní plánovač a syscally. |
| Úložiště | AHCI, NVMe, GPT/MBR, VFS, FAT32 a exFAT pro čtení i zápis, identifikace bootovacího GPT oddílu. Nativní 4Kn GPT zatím chybí. |
| Síť | Vybrané ethernetové adaptéry, lwIP IPv4, DHCP/DNS, TCP, TLS 1.2 přes BearSSL a HTTP/HTTPS nástroje. |
| Aurora | Nativní okna, myš a klávesnice, Start, hlavní panel, Soubory, přihlášení, personalizace a vlastní ikony. |
| Vývoj | ANSI terminál, editor se zvýrazněním syntaxe, TinyCC, Lua 5.4, C/C++ runtime a Enoa Studio. |
| Kompatibilita | Experimentální i386 a EWCL PE32 pro omezené konzolové testy; nikoliv obecná kompatibilita Windows nebo Linuxu. |
| Aktualizace | Podepsané balíky .enu, HTTPS kanál, A/B sloty, návrat k předchozí verzi a oddělené podpisové klíče. |
| Bezpečnost | Ochrana systémových souborů, nedestruktivní SHA-512 scanner neškodné testovací signatury a centrum ochrany. Produkční antivir, rezidentní ochrana a karanténa zatím nejsou hotové. |
| Účty | První spuštění, lokální účty, CZ/US klávesnice a licencování podle edic. |

## Nativní aplikace

| Aplikace | Funkce |
|---|---|
| Enoa Files | Domovská stránka, složky profilu, skutečná kapacita disku, navigace a práce se soubory. |
| Enoa Studio | Projekty, editor, lokální náhled, C/Lua workflow a kontext projektu. |
| EnoaK | Offline asistent pro podporované systémové a vývojářské akce; nikoliv univerzální cloudový model. |
| Enoa Web | Experimentální textová čtečka HTTP/HTTPS, nikoliv plnohodnotný moderní prohlížeč. |
| Enoa Security | Ruční nedestruktivní testovací kontrola souborů a stav ochrany. |
| Správce úloh | Živé statistiky CPU, RAM a vláken. Ukončování libovolných procesů z GUI zatím chybí. |
| Nastavení | Klávesnice, samostatné přednastavené tapety plochy/přihlášení a import omezeného 24bit BMP podle edice a oprávnění. |

**Aurora:** [designová specifikace](docs/DESKTOP_DIRECTION.md) obsahuje odkazy na schválené předlohy. Koncept není screenshot hotového systému. Skutečné QEMU screenshoty najdeš v [CI](https://github.com/Paulie057/EnoaOS/actions/workflows/ci.yml) jako artefakt `enoaos-desktop-current`. Gemini poskytuje doporučení k syntetickým snímkům, nikoli automatické změny kódu.

## Sestavení a spuštění

Ubuntu 24.04 nebo obdobný Linux. Build stahuje připnuté zdroje knihoven třetích stran.

```sh
sudo apt install git make clang lld nasm python3-pil fonts-dejavu-core \
  espeak-ng mtools dosfstools gdisk qemu-system-x86 qemu-utils ovmf \
  xorriso python3-cryptography exfatprogs sbsigntool
git clone https://github.com/Paulie057/EnoaOS.git
cd EnoaOS
make
make run
```

| Příkaz | Výsledek |
|---|---|
| `make` | Diskový obraz `build/enoaos.img`. |
| `make run` | Spuštění v QEMU s OVMF. |
| `make iso` | Instalační/live ISO v `build/`. |
| `make run-iso` | ISO a postradatelný virtuální instalační disk. |
| `make update` | Vývojový podepsaný aktualizační balík. |
| `make test` | Základní boot test. |

První spuštění založí účet, heslo a název počítače s volitelnou aktivací licence. Ponech diskový obraz, aby zůstala data; `make clean` maže build výstupy. Podrobnosti: [BUILDING.md](docs/BUILDING.md), oficiální podepisování [RELEASE.md](docs/RELEASE.md). Veřejné vývojové klíče nejsou vhodné pro produkční důvěru.

Ve VirtualBoxu vytvoř 64bitový virtuální stroj s EFI, 1 GiB RAM a prázdným SATA diskem. Připoj ISO a postupuj podle [návodu](docs/VIRTUALBOX.md).

### Fyzický hardware

Cílem jsou skutečné Intel/AMD počítače s UEFI, včetně notebooků. QEMU ani VirtualBox nejsou součástí runtime systému. [Hardwarový návod](docs/HARDWARE.md) popisuje bezpečný live boot a diagnostiku. Pro Secure Boot je nutná konfigurace důvěry ([návod](docs/SECURE_BOOT.md)). Široká fyzická kompatibilita není ověřená. HDA detekce/reset jsou experimentální; moderní HDA přehrávání, GPU akcelerace, Wi-Fi, Bluetooth, I²C touchpady a napájení notebooků čekají na další vývoj.

### Vyzkoušej příkazy

```text
help
files
settings
taskmgr
enoak pomoc
code /home/paulie/Projects/web
edit main.c
tcc -o hello hello.c
lua
security status
secscan /cesta/k/souboru
hwreport
update
```

Ukázkové cesty nahraď vlastními existujícími složkami. Win/F1 otevře Start, F2 Nastavení, F3 Soubory a Ctrl+T terminál. Pravé kliknutí na Start nebo hlavní panel nabídne Správce úloh a Nastavení.

## Architektura

```text
UEFI firmware
  └─ EnoaBoot
      └─ EnoaOS kernel (C++20)
          ├─ Paměť, CPU, plánovač, procesy a syscally
          ├─ Ovladače, VFS, síť a kryptografie
          ├─ Aurora, účty, instalátor a aktualizace
          └─ Nativní aplikace / experimentální EWCL
```

| Složka | Účel |
|---|---|
| boot/ | UEFI loader a ověřování startu |
| common/ | Sdílené ABI a validace formátů |
| kernel/ | Kernel, ovladače a systémové služby |
| user/ | Nativní programy, libenoa a knihovna C |
| rootfs/ | Soubory přidávané do obrazu systému |
| tools/ | Sestavení, podepisování a vývojové nástroje |
| tests/, scripts/ | Hostové a integrační testy |
| docs/ | Technická dokumentace a designové předlohy |

[Architektura](docs/ARCHITECTURE.md) · [Syscally](docs/SYSCALLS.md)

## Priority vývoje

- Integrita disků, stabilní bootování a diagnostika fyzického hardwaru.
- Ověřené definice Enoa Security, kontrola spouštění a obnovitelná karanténa bez automatického mazání.
- Rozšiřování nativního runtime a EWCL podle ověřené kompatibility API.
- HD Audio, síťové ovladače, touchpady a napájení notebooků.
- Vývojářské nástroje a budoucí nativní podpora Enoa Engine.
- Další použitelnost a vzhled Aurora po dokončení aktuálního funkčního vývoje.

Podpora Steam, Blenderu, VS Code ani Enoa Engine není deklarována jako hotová. [Kompatibilita](docs/COMPATIBILITY_ROADMAP.md) · [Vývojářská platforma](docs/DEVELOPER_PLATFORM.md) · [Bezpečnost](docs/SECURITY_QUARANTINE.md)

## Testování

```sh
make test-desktop test-crypto test-license
make test-boot-volume test-security-scan
make test-install test-ab-update
make test-update-online
make test-usb test-pc test-smp test-exfat
```

CI ověřuje hostové testy, start, instalaci, aktualizace, skutečné screenshoty a moderní emulované hardwarové profily. Úspěch v emulátoru není certifikace fyzického zařízení. Experimentální změny zůstávají mimo main do dokončení příslušného CI.

## Edice a příspěvky

Edice Free, Osobní a EnoaSoft používají podepsané licence. Podmínky edic a aktivaci popisuje [LICENSING.md](docs/LICENSING.md). Licence ke zdrojovému kódu a produktové edice nejsou totéž; rozhodující je [LICENSE](LICENSE).

Chyby hlas v [Issues](https://github.com/Paulie057/EnoaOS/issues) s verzí sestavení, konfigurací a relevantním logem. Před příspěvkem si přečti [CONTRIBUTING.md](CONTRIBUTING.md). Zranitelnosti oznamuj neveřejně podle [SECURITY.md](SECURITY.md).

---

<div align="center">

**EnoaOS · Vyvíjí EnoaSoft**

Copyright © 2026 EnoaSoft. Všechna práva vyhrazena.

[Licence](LICENSE) · [Licence třetích stran](THIRD_PARTY_NOTICES.md) · [Changelog](CHANGELOG.md)

</div>
