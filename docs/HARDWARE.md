# Running EnoaOS on a real PC or laptop

EnoaOS targets physical Intel/AMD x86-64 desktops and laptops with UEFI firmware. QEMU and VirtualBox are development/test tools, not runtime dependencies. The driver support table describes implemented code and emulated coverage; broad physical compatibility is not yet verified.

> [!WARNING]
> Installing **erases the whole target disk**. Try the live system from the USB
> drive first on a spare computer, preferably with important disks disconnected. Live root is in RAM, but removable storage can be mounted read/write; do not assume a live boot makes every attached disk read-only.

## Requirements

- 64-bit x86 CPU (Intel or AMD), 1 GB RAM or more
- UEFI firmware (any PC from about 2012 on). Legacy BIOS / CSM boot is not
  supported; the ISO shows how to switch when started that way.
- **Secure Boot off**: EnoaOS is not signed by Microsoft yet.

## Supported hardware

| Area | Supported | Not yet |
|---|---|---|
| Graphics | UEFI GOP framebuffer on any GPU; native resolution up to 1920×1200 | GPU acceleration, resolution change at runtime, external monitor hot-plug |
| USB | xHCI (USB 3) controllers, all PCs since ~2015; hubs (USB 2 and USB 3, nested up to 5 levels, hubs in monitors and keyboards); hot-plug | older EHCI/OHCI-only machines, USB audio, webcams, Bluetooth |
| Keyboard / mouse | USB keyboards and mice, also behind hubs; PS/2 keyboard and mouse, including the internal keyboard of most laptops | I²C touchpads |
| Storage | NVMe SSDs (512 B and 4 KiB sectors), SATA disks (AHCI), USB flash drives and USB disks (FAT32 and exFAT partitions mounted under `/media`, read and write) | installing onto 4 KiB-sector or USB disks, NTFS drives, RAID / Intel RST mode |
| Network | Intel I217/I218/I219, 82574L, PRO/1000; Realtek RTL8111/8168/8169/8101; AMD PCnet | Wi-Fi, Realtek RTL8125 (2.5 GbE), Intel I225/I226 |
| CPU | all cores (up to 16): programs run in parallel; the kernel itself runs on one core at a time | hyper-threading awareness, CPU frequency scaling |
| Power | ACPI power-off, reset | sleep, battery status, CPU frequency scaling |

Tested in QEMU on emulated modern hardware (`make test-pc`, `make test-usb`):
xHCI, nested USB hubs, USB keyboards, mice and drives (512 B and 4 KiB sectors,
unplugged at runtime), NVMe, Intel 82574L, a machine without a PS/2
controller and a boot from a USB flash drive. QEMU only emulates full-speed
USB 1.1 hubs; high-speed hubs with transaction translators and USB 3 hubs
follow the specification but are verified on real hardware only. **Realtek** and **Intel I219** drivers are written from the
datasheets: they cannot be emulated, so reports from real machines are welcome.

## Trying it from a USB flash drive

1. Download `enoaos-X.Y.Z.iso` from the [releases](https://github.com/Paulie057/EnoaOS/releases).
2. Write it to a USB drive (this erases the drive):
   - Windows: [Rufus](https://rufus.ie), choose **DD image mode** when asked
   - Linux / macOS: `sudo dd if=enoaos-X.Y.Z.iso of=/dev/sdX bs=4M conv=fsync`
3. In the firmware setup (usually F2, Del or F10 at power-on) turn **Secure Boot
   off** only on a dedicated test machine if necessary. Do not change Intel RST/VMD/AHCI on an existing Windows installation casually: it may stop booting or require BitLocker recovery. Preserve the recovery key and use a spare test disk.
4. Open the boot menu (usually F12, F11, F8 or Esc) and pick the **UEFI** entry
   of the USB drive.
5. EnoaOS starts as a live system from RAM. Check `usb`, `disks`, `net` and the
   desktop.
6. Do not install on a daily-driver PC yet. On an isolated sacrificial disk only, `install` is the explicit destructive operation. Verify the target model and capacity, keep all valuable disks disconnected, then follow the installer. On first installed boot the loader adds an **EnoaOS** firmware entry.

Optional `\EnoaOS\boot.cfg` on the EFI partition:

```text
resolution=1920x1080     # exact mode, if the firmware offers it
resolution=native        # the largest mode, even above 1920x1200
smp=off                  # use only the first CPU core
```

## When something does not work

| Symptom | What to check |
|---|---|
| The machine does not boot the USB drive | Secure Boot off; choose the **UEFI:** entry; rewrite the drive in DD mode |
| "EnoaBoot" appears, then the screen stays black | write down the last line; try `resolution=1280x720` in `boot.cfg` |
| Keyboard does nothing | try another port, or plug it straight into the PC instead of a monitor or KVM switch; `usb` lists what was found (also usable from a PS/2 or laptop keyboard) |
| A USB stick is not in `/media` | FAT32 and exFAT are supported, NTFS is not; `disks` shows whether the stick itself was found |
| Freezes or crashes that do not happen in a VM | add `smp=off` to `\EnoaOS\boot.cfg` to run on one core, and report the machine |
| `install` finds no disk | firmware SATA mode is RAID/RST: switch to AHCI (Windows needs preparation before that) |
| `net` says the adapter is not supported | it prints the PCI ID of the network chip: please report it |

Useful commands for a report: `lspci`, `usb`, `disks`, `net`, `acpi`, `cpu`, `mem`.
`disktest DISK` writes and verifies a few test patterns near the end of a disk
and puts the original data back: it confirms that the disk driver works on that
machine. Please open an issue with the output and the PC or laptop model.

## Physical hardware readiness milestone

Physical targets are the product; emulated CI is a repeatable regression lab. The new `hwreport` command prints version, live/installed mode, GOP resolution, NX availability, CPU model and online core count, ACPI summary, memory/heap stats, PCI function IDs and class codes, whole-disk capacity and sector size, xHCI and AC97 readiness. It is read-only and omits hardware serial numbers, account names, network addresses and file contents; review the output before sharing. Capture it and the exact device model/firmware version from a spare PC and attach to a hardware issue. It does not certify any device as fully supported.

The PCI inventory now holds 256 functions and reports overflow instead of silently ignoring it. PCI word writes use a 16-bit I/O transaction instead of rewriting adjacent status bits. The kernel no longer falls back to arbitrary FAT32 as root. It probes for the selected EnoaOS kernel path, refuses missing or multiple candidates and does not continue normal boot after a failed live RAM-root mount. This is a conservative safety guard, not authenticated disk identification: pass a UEFI partition identity/GPT GUID from EnoaBoot in a future boot-protocol revision. The QEMU modern-PC installation test now compares the unrelated SATA disk byte-for-byte. The new hardware-profile test covers emulated Intel/SATA/PS2 and AMD/NVMe/USB-only variants and duplicate-root refusal. These new changes await CI; no physical-machine test has been performed in this development session.

### QEMU upgrade

Previous CI log: QEMU 8.2.2 (Ubuntu 24.04 package 1:8.2.2+ds-0ubuntu1.20), OVMF 2024.02. Upstream stable release 11.1.4 dated 2026-11-28 (https://www.qemu.org/download/). Keep baseline Ubuntu 24.04 CI. New hardware-modern.yml uses the Ubuntu 26.04 LTS container with distribution-maintained QEMU 10+ (10.2.1 series at the time of writing), logs exact versions and runs hardware profiles plus modern USB/NVMe installation. It is not a switch to upstream 11.1.4 and its actual package/firmware compatibility still needs CI validation. No QEMU components are part of the installed OS.

### Physical test matrix (not yet verified)

| Target | First acceptance checks | Missing work |
|---|---|---|
| Intel desktop | UEFI/GOP, AHCI/NVMe, USB keyboard and mouse, wired Ethernet | accelerated GPU, modern audio |
| AMD desktop | UEFI/GOP, multicore, NVMe, USB, Ethernet | GPU, IOMMU/modern interrupt coverage |
| Intel laptop | live boot, internal/external input, NVMe, firmware shutdown | I2C HID touchpad, Wi-Fi, battery/charging, thermal and suspend |
| AMD laptop | same laptop acceptance checks | same power/input/network gaps |

Prioritize safe disk selection and diagnostics, then Intel/AMD HDA, modern Ethernet (2.5 GbE), Wi-Fi, I2C HID, ACPI battery/thermal/power management and finally accelerated graphics. GOP framebuffer is not a full graphics driver; AC97 in QEMU is not modern laptop audio. Real graphics support is necessary for Blender and Steam. No destructive tests on production disks. Do not run disktest on a valuable disk: power loss or a driver bug can corrupt data even if it normally restores the original sectors.

## Boot volume identity and modern audio discovery

Previous hardware profile CI 48781098429 passed on QEMU 10.2.1 (Ubuntu package 1:10.2.1+ds-1ubuntu3.4), including Intel/SATA, AMD/NVMe/USB-only, ambiguous-root refusal, installation from USB to NVMe and byte-for-byte preservation of an unrelated SATA disk. The previous baseline CI 48781098405 passed build/ISO, i386, EWCL file/memory, Security scan and Studio/EnoaK, but the online update test stopped during download at 76% before the wrong-hash assertion. This does not demonstrate a hash-verification bypass. Later baseline checks were skipped. New qemu-scenario.py serial-marker waits replace fixed 25-second download sleeps in the three update cases with bounded 90-second waits for the actual error/success. Signature/hash expectations are unchanged; repeat CI required.

This follow-up captures the GPT unique partition GUID from the firmware LoadedImage device's UEFI hard-drive device path. A tagged, appended BootInfo field preserves compatibility with older zero-initialized loader pages. The kernel selects the GUID-matching partition and requires the appropriate EnoaOS kernel marker; it refuses a missing or duplicated GUID without selecting another partition. On firmware paths without a supported GPT identity (or an older bootloader), the previous unique-marker fallback remains. GUID identity is not authentication. GPT scanning now checks primary header and full bounded entry table CRC-32, logical bounds, entry sizes and nonzero partition GUIDs, and keeps actual GPT entry numbers. This supports 512-byte logical-sector GPT; native 4Kn GPT, backup-header recovery, overlap validation and inventories beyond the current block-device limit remain outstanding. Invalid or unsupported primary GPT tables are not exposed as valid GPT partitions. No claim of production disk safety.

The hardware profile test now checks identified GPT boot volumes, two distinct system-disk GUIDs (explicit firmware boot order and unrelated disk bytes unchanged), duplicate GUID refusal, and HD Audio presence/absence. Host tests exercise device-path parser truncation, duplicate/invalid nodes, CRC-32 and bounds. HD Audio controllers (PCI class 04:03) appear in `hwreport` and `audio` with PCI identifiers. This is discovery only: no controller MMIO, reset, codec access, DMA or playback. AC97 remains the sole experimental playback backend. Next driver milestone is bounded HDA controller/codec initialization and playback, then I2C-HID and power management. New code and tests pending CI. No physical PC access or physical boot verification in this session. Keep all valuable disks disconnected for initial physical tests.

## Experimental HDA link probe

The explicit terminal command `audio hda` probes assigned PCI memory BARs, checks CORB/RIRB and stream DMA run bits, refuses active engines, disables bus mastering during a bounded controller reset, reads codec presence and output stream count, then returns the controller to reset and restores PCI command flags after a confirmed stop (otherwise bus mastering remains disabled). No automatic probe at startup, DMA, codec routing or playback. AC97 is unchanged. The AMD QEMU profile attaches an emulated HDA codec with a silent host backend and requires successful reset and a nonzero codec mask; the Intel profile requires clean absence. Use only on test machines; real hardware remains unverified. Reference: Intel High Definition Audio Specification rev. 1.0a, link initialization and control.

## Whole-table GPT validation

Before publishing partition views, the 512-byte primary GPT parser now validates every used entry and rejects the whole table on invalid ranges, zero or duplicate per-disk partition GUIDs, or overlapping inclusive LBA ranges, even when both CRCs match. Unused entries remain ignored and adjacent non-overlapping partitions are valid. A protective MBR without the primary GPT header is not exposed as legacy MBR. Native 4Kn partition scanning is explicitly refused rather than misinterpreting LBAs. This does not authenticate metadata, repair a backup GPT, revoke already-open handles, or certify hardware safety. Host tests exercise adjacency, containment, shared endpoints, duplicate/zero GUIDs and malformed bounds. Physical tests remain outstanding.

The modern QEMU profile attaches a synthetic CRC-consistent overlapping data disk beside the explicitly chosen boot disk and verifies rejection and unchanged disk bytes.

## Firmware interface validation

EnoaBoot now releases successful GOP QueryMode allocations, filters unsupported mode geometry/pixel formats and validates the selected linear framebuffer pitch, mapped address and reported size before handoff. ACPI discovery bounds RSDP, checks both checksums for revision >=2, validates root signature/length/alignment and verifies each SDT before use. Table reads require firmware-declared ACPI reclaim/NVS ranges (including adjacent ranges); firmware placing ACPI tables elsewhere will fail safely and needs physical compatibility investigation. MADT record lengths are checked before parsing, FADT legacy fields are bounded, and the static S5 AML recognizer accepts only bounded Zero/One/Byte constants. This is not a full AML interpreter, battery support, x2APIC support or firmware flashing. Host regressions cover truncated records, bad ranges and framebuffer bounds; baseline and modern QEMU must pass before merge. Physical validation remains outstanding.

## PCI and AHCI driver integrity

Serialize all PCI configuration mechanism #1 CF8/CFC cycles across CPUs with an IRQ-safe spinlock, including the two-word BAR snapshot and command-register bus-master enable. Decode assigned BARs by header type and reject invalid indices, reserved encodings and high halves of 64-bit resources; no sizing writes or PCIe ECAM support added. AHCI checks ABAR and MMIO accessibility before enabling bus mastering, waits for BIOS ownership and busy flags to clear, and skips controllers that cannot be handed over. Port initialization requires stopped command/FIS engines before replacing DMA addresses; cleanup releases DMA pages only after confirmed stop. Failed I/O disables further requests on that port until reboot rather than reusing a possibly active DMA buffer. This is conservative fault containment, not full reset/recovery, 4Kn SATA support or hardware certification. Host BAR regression and existing SATA/NVMe/USB/SMP guest suites are CI gates. Physical testing remains outstanding.

## NVMe controller and namespace integrity

The polled driver negotiates queue depth from CAP.MQES (2–64 entries) and requires the legacy NVM command set and 4 KiB host pages. It checks BAR encoding and alignment before mapping. Submission validates controller readiness and completion CID, SQID and SQHD. Timeout, fatal/not-ready state or unexpected completion fences the controller and retains its DMA allocations until reboot; no subsequent transfer may reuse the shared bounce buffer. This is conservative failure containment, not controller reset or automatic recovery. Namespace identification bounds format index, metadata/protection support, block-size shift and capacity multiplication. Transfer chunks use wide arithmetic and validate request bounds. Existing 512-byte sector compatibility and 4 KiB namespace read-modify-write are preserved; native 4Kn GPT remains unsupported. Host regression covers malformed capabilities, queue wrap and completion identity, large counts and invalid geometry. Modern QEMU AMD profile requires negotiated queue depth and no fencing during normal boot. No fault injection or physical SSD validation yet.

## xHCI firmware handoff and DMA safety

Validate register offsets and bounded mapping span, extended capability traversal, BIOS ownership, halt/reset/run states and 4 KiB page support before exposing a controller. Check DMA allocation address width (including device/endpoint allocations), reject unsupported scratchpad counts and allocate all controller buffers before publishing DMA pointers. Failed Disable Slot or command completion mismatch/timeout fences the controller and retains device DMA memory; device transfer timeout fences the affected device. Validate configuration descriptor lengths, endpoint number and packet sizes and the EP0 packet encoding. Only default alternate settings are considered. Fixed-size control replies require their expected length. A short IN data-stage event is tracked separately from status completion; the variable-length hub descriptor explicitly accepts the minimum header size. This avoids reusing control buffers while the status stage is pending. Host tests cover register arithmetic, descriptor truncation and DMA address limits. Existing QEMU USB hub/hotplug, storage and modern hardware tests remain gates. No BAR resource sizing, automated controller recovery, USB audio/Bluetooth or physical hardware certification. Retained DMA buffers are intentionally not recycled until reboot.

## ACPI platform capabilities and PCIe inventory

The existing read-only ACPI/hwreport commands now expose the FADT preferred power profile, firmware-reported hardware-reduced ACPI and low-power S0 flags, and IA-PC boot architecture flags where defined. Legacy PM1 shutdown is skipped for hardware-reduced platforms; the existing fallback behavior is unchanged. MCFG parsing validates the entire bounded allocation list, reserved fields, bus ordering, physical range and segment/address overlaps; ECAM base corresponds to bus zero. It reports validated windows only and does not map or access PCIe configuration space. Firmware flags are hints, not proof of working battery, thermal, RTC, PS/2, suspend or resume drivers. There is no AML interpreter, battery access, sleep implementation, ECAM driver or firmware flashing. Host fixtures test malformed tables, nonzero start bus and overlaps. Both Q35 profiles must report actual FADT and MCFG data before integration. Reference: [ACPI 6.6 software programming model](https://uefi.org/specs/ACPI/6.6/05_ACPI_Software_Programming_Model.html), [PCI ACPI configuration-space notes](https://github.com/torvalds/linux/blob/master/Documentation/PCI/acpi-info.rst).

## HD Audio codec discovery (experimental)

The explicit `audio hda` probe now queries only Get Parameter verbs over the HDA immediate command registers (IC 0x60, IR 0x64, ICS 0x68; Intel HD Audio specification 1.0a). It refuses busy controllers/running command DMA, keeps bus mastering disabled, clears stale response-valid state and verifies the returned codec address. The probe is serialized, bounded to 96 queries per controller and 20 polling iterations per query; a failure stops discovery and proceeds to the existing final reset. Root vendor/device/revision, audio function groups, and counts of output/input/pin widgets are derived from actual responses with checked node ranges. No codec routing, amplifier programming, stream DMA, playback or capture is enabled. Controllers without usable immediate-command support remain unsupported for discovery. Host tests use a fake register interface for timeout, stale response, incorrect address and range errors. Modern AMD QEMU profile requires a real codec identity and audio group with output and pin widgets; results pending. Physical hardware and concurrent device ownership outside EnoaOS have not been tested.

Reference: [Intel HD Audio specification](https://www.intel.la/content/dam/www/public/us/en/documents/product-specifications/high-definition-audio-specification.pdf), immediate-command registers; [Intel ICS register description](https://edc.intel.com/content/www/us/en/design/publications/800-series-chipset-family-platform-controller-hub-pch-volume-2/immediate-command-status-ics-offset-68/).

## Ethernet DMA and initialization integrity

Intel e1000 and experimental Realtek RTL8169-family drivers validate assigned MMIO address encoding and mapped range, reject zero/multicast MAC addresses, disable bus mastering while resetting and allocating, and check its enablement before starting packet engines. Failure leaves bus mastering disabled; published DMA pages are retained rather than freed while ownership could be ambiguous. Unpublished partial Realtek allocations are released. Transmit/receive use the driver-owned buffer base plus ring index instead of trusting arbitrary descriptor addresses; mismatching descriptors are rejected, receive addresses restored, lengths checked. Realtek MMIO BAR traversal skips upper halves of 64-bit BARs; receive rejects fragmented/error/oversize packets. Host regression checks bounds and MAC/frame rules; existing Intel emulated networking tests must pass. Realtek physical tests remain outstanding; no new chipset IDs, Wi-Fi driver, IOMMU isolation or automatic NIC recovery are claimed. No GUI changes.

## PCIe conventional capability inventory

`hwreport` walks the existing 256-byte PCI configuration space through the serialized CF8/CFC mechanism. It validates capability pointers, alignment, cycles, duplicate recognized capabilities, optional MSI register bounds and overlaps with subsequent capability headers before reporting PM, MSI, MSI-X and PCI Express capability presence. PCIe capability version, device/port type and link speed/width codes are reported when the corresponding link registers exist and give nonzero values. Integrated endpoints without physical links are not probed for link status. These are configuration observations, not proof of an operational driver or enabled interrupts. No configuration writes, MSI enabling, power-state transitions, ECAM access or new device IDs. Unknown capability bodies are not interpreted. Host tests use synthetic register space; Q35 tests require a real PCIe capability and no malformed conventional lists. Physical devices remain untested. Register layout reference: [PCI register definitions](https://codebrowser.dev/linux/linux/include/uapi/linux/pci_regs.h.html).

## Legacy input policy on modern PCs

Boot checks the validated FADT IA-PC boot architecture i8042-present bit. If firmware explicitly excludes i8042, no PS/2 port reads, writes or IRQ routing are performed during input initialization; older/unknown FADT information keeps the bounded legacy path, but floating 0xff status aborts it. USB input queues remain independent. Legacy IRQ handlers discard parity/timeout bytes; auxiliary initialization accepts mouse acknowledgements only from the auxiliary channel and avoids treating unrelated keyboard data as ACK. Reboot tries the i8042 reset command only when allowed, responsive and input-ready; other reset fallbacks remain unchanged. The no-PS/2 QEMU profile must log the skipped legacy path and still complete USB-driven setup and hardware reporting. No I2C-HID support, new hardware IDs or physical verification yet. Firmware falsely reporting no i8042 may require a future explicit override; none is added here.

## Experimental HDA output inventory

The explicit `audio hda` diagnostic now reads each pin's capabilities and firmware-default configuration (device role, physical connectivity, location, association and sequence). Analog line-out, speaker and headphone candidates exclude disconnected pins, digital widgets and HDMI/DisplayPort pins. It also checks output converters for analog stereo 48 kHz signed 16-bit PCM, using widget overrides or inherited audio function group formats as appropriate. These are advertised capabilities, not proof of a working route, connected headphones or audible sound. No codec routing, power, amplifier or stream settings are written; bus mastering remains disabled during discovery. The controller-local discovery limit is 256 commands with bounded polling, and incomplete inventories report failure/budget exhaustion rather than claiming success. The host regression checks decoding and the modern QEMU profile requires a positive analog output and PCM converter inventory on its emulated HDA codec. CI and physical tests remain required. Reference: Intel High Definition Audio Specification rev. 1.0a, sections 7.3.3 and 7.3.4 (https://www.intel.com/content/dam/www/public/us/en/documents/product-specifications/high-definition-audio-specification.pdf).

The follow-up topology reader decodes short and long connection entries, expands bounded ranges, rejects out-of-group node IDs and malformed lists, and searches the analog widget graph with a visited set. `HDA route candidate` identifies a possible connection to a compatible PCM converter through mixer/selector widgets. `HDA topology` reports candidate count and whether the supported graph was read completely. This is a conservative structural analysis only; selectors, amplifiers, pin controls, power state, stream assignment and DMA are not configured. Unknown/digital widgets are not traversed. The host regression includes malformed ranges and cycles, and the emulated analog codec must expose a candidate route. Actual playback and physical validation remain outstanding.

Route candidates now retain the complete ordered sink-to-source widget path and each expanded connection-list input index. `HDA route step` reports those indices for a future codec configuration transaction. The new pure `common/hda_dma.h` helper prepares a bounded 48 kHz stereo S16 PCM buffer descriptor layout (128-byte alignment, minimum two descriptors, at most eight seconds, 32/64-bit address checks and non-overlap). Callers must allocate contiguous DMA memory, zero all padding, establish controller ownership, configure the codec and stream, and verify DMA stop before freeing memory. No HDA DMA allocation, register programming or playback is enabled by this helper; host tests exercise descriptor boundaries and address rejection. CI and physical tests remain required.

### Opt-in emulated PCM stream test

`audio hdatest` is an experimental, synchronous diagnostic separate from `audio hda` and the AC97 playback API. It selects a discovered direct analog route on a recognized QEMU codec (including mixer variants), generates a half-second low-amplitude stereo 48 kHz S16 test buffer with trailing silence, stages a BDL, resets/configures the first dedicated output stream, configures the selected pin and converter, enables bus mastering only for the test and waits for final-descriptor completion status. This confirms DMA fetching, not audibility. It stops the stream and disables bus mastering before returning memory; uncertain stop fences the controller and retains pages until reboot. No boot-time playback, arbitrary file playback, capture, volume mixer, or real-codec power/amp/EAPD policy is enabled. Host tests use simulated registers for reset, readback, publication, completion, timeout and failed stop. The modern AMD QEMU profile explicitly requires successful DMA completion and release. This is new unverified code until CI reports success; physical codecs remain intentionally excluded from the playback test.

### Native 4Kn GPT discovery (experimental)

The partition scanner can now read the primary GPT of 4096-byte logical-sector NVMe media, validate header/table CRC and partition bounds in native LBAs, and translate partition offsets and lengths into the existing 512-byte block I/O API. Native 4Kn partition views are read-only; raw write diagnostics are restricted to disposable whole disks. Booting an installed root and clean installation/upgrade on these disks are explicitly refused at the backend until filesystem and GPT-writing support are implemented and tested. Legacy MBR scanning remains limited to 512-byte logical sectors. The synthetic 4Kn GPT guest fixture checks the translated partition geometry, correct selection of a separate boot disk and preservation of the foreign disk byte for byte. This does not claim full 4Kn filesystem or installation support. CI and physical hardware verification are pending.

### Read-only native-sector filesystem access

`mountro NVME-4KN-PARTITION` is an explicit administrator command for discovered read-only native 4Kn NVMe partitions. It mounts supported FAT32 or exFAT at `/media/<partition>`; USB devices remain managed by xHCI. FAT32 validates BPB sector/cluster size, FAT capacity, root cluster and volume bounds before allocating buffers, translates filesystem sectors into 512-byte I/O units, and refuses writes or formatting on native 4Kn media. exFAT also validates geometry and refuses writable mounts on native 4Kn or non-512-byte filesystem sectors. The synthetic FAT32 fixture verifies a known file read, mkdir rejection and preservation of the entire disk. It is intentionally small like the existing test boot volumes, not a production FAT32 format example. exFAT native-sector access still needs its own dedicated guest fixture. No native 4Kn installation, writable filesystem or hardware certification is claimed; CI remains required.

`disktest` refuses partitions, disks with registered partitions and nonzero or unreadable sampled metadata/test ranges. It verifies restored bytes and stops at the first failed operation. This is not a proof of an empty disk; only disposable test media should be used. The FAT32 USB fixture is formatted inside a bounded partition image, preventing its BPB from including GPT backup sectors.

### ACPI fixed power register inventory

The FADT parser now inventories reset, hardware-reduced sleep control/status and the legacy/extended PM timer descriptors. Supported System I/O and System Memory addresses are checked for register width, offset, access size and range; other address spaces are reported as unsupported. A nonzero invalid extended PM timer is not silently replaced by the legacy port. Hardware-reduced platforms do not expose a legacy PM timer. `hwreport` and `acpi` report the descriptors without register access; `power timer` explicitly samples a validated I/O timer across a short scheduler delay and checks modulo 24/32-bit progress. Memory-mapped timer access is intentionally not implemented. No new firmware writes, clock source replacement, AML execution, battery readings, S0 idle or suspend/resume control are enabled. Host tests exercise truncated tables, invalid GAS fields and timer wrap; Q35 guest tests require actual counter progress. Reference: ACPI 6.6, FADT and Generic Address Structure (https://uefi.org/specs/ACPI/6.6/05_ACPI_Software_Programming_Model.html). CI and physical hardware verification remain required.

### Native 4Kn exFAT regression

The synthetic NVMe disk now includes a second native 4Kn exFAT partition. The Q35 guest test explicitly mounts it read-only, reads a valid contiguous file, rejects an entry whose advertised contiguous extent crosses the end of the cluster heap, denies directory creation and compares the entire disk image byte-for-byte after shutdown. The driver also bounds directory and stream traversal by the volume capacity and rejects invalid starting clusters, invalid valid-data lengths and incomplete name records. This is not a full exFAT consistency checker or proof of physical compatibility; native 4Kn writes remain disabled. CI verification is pending.

## exFAT directory metadata validation

The exFAT driver checks complete supported File/Stream/Name entry sets, verifies their set checksum, rejects impossible lengths and cluster extents, and bounds directory enumeration by its declared length (for subdirectories), the format's 256 MiB directory limit and volume cluster count. Unknown secondary layouts are skipped rather than partially interpreted. The same checksum helper is used when writing entries. `make test-exfat-entry` covers malformed sets, checksums and extent bounds, including native 4 KiB clusters. This is not a full filesystem checker: FAT-chain cycles/cross-links, boot region checksums, upcase/name-hash verification and zero-fill of uninitialized valid-data tails remain outstanding. Existing writable exFAT and native-sector read-only behavior still require guest CI. No physical hardware verification.

### exFAT stream integrity follow-up

Bounded constant-space FAT chain cycle detection checks root directory and bitmap chains before mount, checks file allocations on lookup and before write/truncate/remove, and bounds root growth. FAT read failures no longer masquerade as end-of-chain. Invalid upcase chains retain the existing fallback mapping. ExFAT ValidDataLength is kept in the internal VFS inode: reads zero-fill the uninitialized tail, writes zero any gap before extending the initialized range, and metadata records DataLength separately. Host regression `make test-exfat-stream` is included in baseline and modern hardware CI. This supersedes the earlier outstanding cycle/zero-fill items only within these checked paths. Cross-linked allocations, stale concurrent handles, complete fsck, boot/upcase checksum verification and crash-atomic mutations are not solved. Build, guest integration and physical hardware results remain unverified in this session.

## Modern Ethernet inventory and link diagnostics

`hwreport` now counts PCI Ethernet and other network controllers, and identifies selected Intel I225/I226 and Realtek RTL8125/RTL8126 PCI IDs as inventory-only, driver pending. No new adapter is bound to the legacy driver and no register access is performed on these unsupported devices. Existing Intel/Realtek drivers reject all-ones link register reads and require the Ethernet subclass. The network status distinguishes missing driver, interface setup failure, DHCP startup failure, physical link loss and address configuration; link transitions are passed to lwIP only when changed. Host tests and both Q35 guest inventories are CI gates. This is not a functional 2.5/5 GbE driver, Wi-Fi driver, or physical hardware certification. References for device identity: https://cgit.freebsd.org/ports/commit/?id=d84474b55361078c2b79a438a466a10eea9da6a9 and https://github.com/torvalds/linux/blob/master/drivers/net/ethernet/realtek/r8169_main.c (PCI device IDs only).

### ACPI shutdown and reset integrity

The existing legacy S5 implementation now validates PM1 control ports, gives nonzero extended GAS descriptors precedence and rejects unsupported address spaces, mismatched widths and overlapping ports. The kernel waits for confirmed SCI_EN and refuses the ACPI sleep write on an all-ones or unresponsive register; sleep type is staged while preserving other control bits before asserting SLP_EN. Reset uses the previously validated FADT fixed-register inventory. Existing emulator shutdown/reset fallbacks remain unchanged. No hardware-reduced sleep writes, full AML evaluation, battery access, suspend/resume, or new firmware writes beyond the existing shutdown/reset paths are introduced. `make test-acpi-shutdown` covers descriptor and control-bit logic; QEMU and physical verification remain required. Reference: https://uefi.org/specs/ACPI/6.6/16_Waking_and_Sleeping.html .

### I2C HID transport foundation

`common/i2c_hid.h` parses a 30-byte HID-over-I2C 1.00 descriptor and validates length-prefixed input reports with conservative 4 KiB implementation limits. Reset completion is accepted only with a pending reset; padding is not passed to the report consumer. `hwreport` inventories SMBus and generic PCI serial-bus controllers separately, without treating either class as proof of I2C-HID support. There are no I2C transactions, blind bus scans, ACPI AML evaluation or GPIO writes. The parser is not yet attached to a controller. References: Microsoft HID descriptor and PnP documentation (https://learn.microsoft.com/en-us/windows-hardware/design/component-guidelines/touchpad-required-hid-descriptors and https://learn.microsoft.com/en-us/windows-hardware/drivers/hid/plug-and-play-support-and-power-management).

Review/handoff: run `make test-i2c-hid`, the full build, `make test-desktop` and both modern Q35 hardware profiles. Review protocol limits against real touchpad descriptors. Next implement a controller-specific transport, ACPI PNP0C50/ACPI0C50 enumeration with evaluated _CRS/_DSM and GPIO interrupt resources, then HID report decoding and input integration. Do not bind arbitrary SMBus controllers or probe addresses blindly. No physical touchpad support is claimed.

### DesignWare I2C transaction core

`common/dw_i2c.h` implements a backend-independent polled 7-bit master transaction with write, read and combined repeated-START transfers, STOP verification, FIFO/abort reporting, a finite shared polling budget and bounded disable cleanup. Failed disable fences that instance against further transfers. `common/i2c_hid_transport.h` connects explicitly supplied device address/register to descriptor parsing. No scanning or binding is performed. Requires an exclusively owned, clocked, powered, timing-configured controller with STOP/RESTART and empty-TX FIFO hold support. The core is currently instantiated only in simulated-register host tests, not in the boot path. Poll counts are not wall-clock deadlines; the future backend must supply bounded pauses and serialization. Platform-specific power/clock/timing setup, PCI/ACPI/GPIO enumeration, bus recovery and real-hardware validation are outstanding. Reference register semantics: https://gbmc.googlesource.com/linux/+/66817a9794263cd2a5dc4e99bf8e5fcc5ff7181e/drivers/i2c/busses/i2c-designware-core.h .

Claude handoff: run `make test-dw-i2c test-i2c-hid`, compile the whole tree and rerun hardware profiles. Inspect early STOP, abort cleanup, timeout and FIFO-hold assumptions against the exact controller revision before enabling real MMIO. Do not bind arbitrary PCI serial/SMBus devices. Parent PR #65 must be integrated first. No local execution or physical bus access in this session.
