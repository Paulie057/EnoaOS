# EnoaOS developer desktop

EnoaOS is a developer-first operating system, combining familiar Windows-style file organization and window controls with a clean macOS-inspired desktop, while retaining its own identity and native toolchain.

## User profiles

New accounts are provisioned under `/Users/<username>`. The following actual directories are created on disk, not just displayed as shortcuts:

| Directory | Czech display name | Purpose |
| --- | --- | --- |
| Desktop | Plocha | Desktop files (shown as live desktop icons) |
| Documents | Dokumenty | Documents |
| Downloads | Stažené | Downloaded files |
| Projects | Projekty | Source repositories and development work |
| Pictures | Obrázky | Images |
| Music | Hudba | Audio |
| Videos | Videa | Videos |
| AppData | AppData | Future application-specific configuration and data |

Paths remain language-independent for scripts and tooling. Existing accounts retain their recorded `/home/<username>` directories and receive the same standard folders at login. No automatic migration, deletion, or copying of old user files is performed. A separate migration with validation and recovery is needed before changing legacy account paths.

The file manager exposes Home, Computer and standard profile folders in a responsive quick-access sidebar. On compact windows only the entries that fit are displayed; the physical directories can still be opened from Home. Live/emergency sessions retain their root home.

The account-management policy protects the `/Users` and `/home` parent directories. This is not yet a per-user filesystem access-control implementation; account isolation, permissions, and application sandboxing remain separate work.

## Desktop evolution

1. **Foundation:** user profiles, file-manager navigation, Czech labels, reliable input and a coherent icon family.
2. **Window manager:** retained windows, focus and z-order, minimize/maximize/restore, resizing, clipping and keyboard navigation. Establish a compositor boundary rather than creating further independent drawing overlays.
3. **Desktop integration:** real Desktop folder contents, shortcuts, context menus, task indicators and a dock; accessible keyboard and mouse controls. Keep the existing Enoa color identity rather than copying platform branding.
4. **Developer workspace:** Enoa Studio, project folders, native C compiler, terminal, build output, version control and debugging tools; add project-aware workflows without abandoning the native shell.
5. **System integration:** configuration, updates, network settings, user permissions, system monitoring and graphical installation.

## Window Manager — first implementation

The desktop now has a fixed-capacity, allocation-free window stack for Terminal, Files, Browser and Settings. Existing application state remains in the legacy desktop adapter; the stack maintains open/minimized state and back-to-front order. A full desktop repaint composes all visible windows, and only the focused terminal writes directly to the framebuffer. A first click on an exposed background window raises it without activating its controls. Title bars share minimize, maximize/restore and close buttons; all four normal windows can be moved by dragging their title bars. Maximization uses the workspace between the top panel and dock and retains the normal rectangle. Resizing uses an outline preview and commits on release, avoiding repeated intermediate truncation of terminal cells. File selection stays visible after the page capacity changes; compact Settings layouts fit the smaller work area.

The Files launcher restores the existing window and its navigation state instead of always returning to Home. The launcher overlays the current workspace and returns to the previous focus. Starting a new login clears retained window registrations. Closing or minimizing an app returns focus to the next visible window.

This is a first compositor adapter, not yet an independent graphics server: one instance per built-in app, synchronous full-screen redraw, right/bottom edge resize, maximize/restore and left/right/top edge snapping, no generic user-space window API, and runtime screenshots available from CI. Background terminal output is retained but only appears in a repaint or on focus. Maximizing the terminal increases its logical grid within the existing fixed backing store. Restoring preserves the overlapping cells and keeps the cursor visible; cells outside the smaller grid can be discarded because there is no scrollback or text reflow yet.

## Validation

- `make test-window-stack` for the standalone window lifetime model. The exact committed header and test passed locally under Clang with AddressSanitizer and UndefinedBehaviorSanitizer; blob hashes verified.
- `make test-window-geometry` covers maximize/restore, work-area boundaries and drag clamping at 1,209 resolution combinations. The exact committed files passed locally with Clang C++20, ASan and UBSan; blob hashes verified. Both standalone window tests are now dependencies of `test-desktop`.
- `make test-desktop test-windows test-dock` for framebuffer and input regressions.
- `make test-install` for first-boot profile provisioning and installation/update integration.
- Boot a newly built ISO in a disposable VM and verify login, quick access, profile folders, old-account compatibility and compact resolutions.

The standalone stack and geometry tests have been executed as described. Integrated framebuffer and VM results remain unverified locally: the environment cannot resolve github.com to clone the repository. GitHub CI is the next validation gate.

## Runtime desktop screenshots

The CI workflow runs `scripts/desktop-screenshot.sh` on a disposable disk-image copy after the build. It checks login and the new profile layout, captures the desktop and open file manager via QEMU, and publishes them in the `enoaos-desktop-current` artifact with the serial log. Screenshots are diagnostic artifacts, not proof that the complete CI suite passed.

## Enoa Snap

Drag a normal window by its title bar near the left or right screen edge to preview a half-workspace rectangle. Release to tile the window. Drag to the top edge to maximize. Side snapping is disabled when the target is narrower than the application's minimum size; the top panel and dock remain outside the workspace. The middle title-bar button restores the rectangle from before the drag. Snapped windows currently need to be restored before moving or resizing them. There is no automatic second-window selection, keyboard shortcut, quarter tiling or text reflow yet.

The standalone geometry test passed with Clang C++20, ASan and UBSan across 1,209 resolution combinations (committed file hashes matched). An integrated pointer gesture test covers side-by-side Terminal and Files focus and top-edge maximize; CI must verify it.

Baseline runtime evidence before Snap: commit `a0a012057048bb7ba8ec4b0247ac0950463bcd32`, [CI run 48750630561](https://github.com/Paulie057/EnoaOS/actions/runs/48750630561), artifact `enoaos-desktop-current` (two 1280x800 PNGs). Build, boot smoke test and desktop/keyboard tests succeeded in that run before subsequent work. Remaining suite was not yet complete when checked.

## Desktop folder integration

The shell enumerates the current account's `Desktop` directory outside the framebuffer interrupt guard, publishes a bounded snapshot of up to 32 entries, and refreshes it at session entry, after shell commands, and after file-manager refreshes. The renderer shows real folders and files in available grid slots after application shortcuts; labels are clipped at complete UTF-8 codepoints. A second click on a selected entry opens it in Files, after revalidating it against the current directory. Right-click on the exposed desktop opens a context menu for opening the Desktop directory, creating a folder in it, or refreshing the snapshot. No VFS I/O is performed in pointer rendering. Desktop actions use distinct integer event values outside the keyboard UTF-8 byte stream and are filtered from raw user-program keyboard reads. Login clears retained icons, selection and pending actions.

Physical profile folder names remain English; Files displays localized labels only at the current user's home directory. No rename or migration of on-disk folders is performed. Icon placement is currently automatic; free dragging, timed double-click detection, filesystem event notifications and arbitrary file-type handlers are future work. The screenshot scenario now creates a real Workspace folder and notes.txt in the disposable demo profile before capturing the desktop. Integrated tests cover icon selection, one-shot events, context menu actions, and reset at login. New CI must verify these changes.

## Application storage — native EnoaOS layout

New disk images and ISO media contain `/Program Files`, `/Program Files (x86)` and `/ProgramData`; missing directories are provisioned on boot, including older installations. The current kernel executes native x86-64 ELF ET_EXEC applications, not Windows PE binaries. The x86 directory is reserved for future compatibility and is not included in executable search. The existing OS toolchain (TinyCC, Lua, code/edit, etc.) stays in the system-managed `/bin` and `/lib` layout to preserve update behavior and existing tools. User-specific app data belongs in the profile's AppData; ProgramData is a protected shared root reserved for future application-data management.

Trusted bundled applications now install to `/Program Files/<package>` through the existing administrator/edition-aware bundle installer. Old `/apps` packages remain on disk and executable; no automatic deletion or migration. The shell's new `apps` command lists native package directories. `appinstall <id> <file>` explicitly installs a local developer-built x86-64 ELF64 ET_EXEC under `/Program Files/<id>/<id>` (administrator only; lowercase package ID, no traversal or overwrite, basic ELF header check, 16 MiB limit). Example: `appinstall devhello /bin/hello`, then `devhello` or `run "/Program Files/devhello/devhello"`. Native ELF header recognition is not proof of ABI compatibility. The program still goes through the normal ELF loader, and installing it does not execute it.

Bare executable search is /bin first, then native package directories in sorted order, then legacy /apps. Explicit paths can be quoted with run/bg. The Files sidebar includes Programy and ProgramData when room permits; the Computer/root view exposes the physical directories. Installed roots are outside the system-slot update allowlist so existing application files remain intact; upgrades provision missing roots on the first new boot. This is a first package layout, not yet a signed third-party package manager, manifest/dependency resolver, graphical installer, uninstaller or Windows compatibility layer. Local installation is intentionally single-executable only; package enumeration is bounded. Existing per-user isolation limitations remain. Enoa Studio IDE is not modified in this milestone.

Validation: `scripts/app-layout-test.sh` exercises actual installation, duplicate and malformed-file refusal, bare/quoted execution, legacy application compatibility, protected native paths, reserved directory existence and byte-identical persisted executable on a disposable QEMU disk. CI results must be checked before merging.

## Native Studio and EnoaK milestone

Studio now launches the existing native user-mode `code` editor from a graphical project chooser, or with `studio new c|lua|web|empty ID` and `studio open ID`. New projects are created exclusively under the current account's Projects directory, with a matching starter file. Existing projects are never overwritten by the creator. `studio web` retains the earlier visual HTML wizard. The IDE retains its native ANSI project tree, syntax highlighting, editor, undo/search/go-to-line, preview server and Ctrl+R compile/run behavior. The foreground terminal title changes to Enoa Studio IDE. Build/run outcomes are written to a bounded, marked `.enoa-studio-status` file (exit codes and elapsed time, not source text or full diagnostics). A failed save prevents a build. Ctrl+Y displays current file, line, language and last build result in Studio.

EnoaK is integrated as a separate retained fifth window and Start entry. This ports the offline intent concept from PR #6 into the current window manager rather than replacing desktop code with the older overlay. It accepts a limited set of Czech phrases with case/diacritic normalization, version/memory/network queries, project/build status, and allowlisted actions to open Files, Settings, Studio, Trash, Temp and Program Files. Changing the keyboard requires a separate affirmative response in the panel. Unknown text is not executed. The shell's `enoak projekt` reports the latest project launched via Studio in the current account session. Logout clears session state. No LLM, voice recognition, speech synthesis, autonomous command execution, live editor inter-process channel or full diagnostic parsing is present yet. Studio is still a native ANSI UI within the terminal window, not a fully independent graphical code-editor surface.

CI includes the standalone EnoaK parser regression, retained-window and framebuffer checks, and a disposable-disk QEMU scenario for project creation, TinyCC compilation/run, persisted build status, duplicate project refusal and EnoaK context. Real Studio and EnoaK screenshots are uploaded under `enoaos-studio-enoak` only if captured.

## EnoaK startup experience

A dedicated fullscreen Startup overlay draws original cyan HUD rings, moving waveform bars, progress indication and EnoaOS branding. The neutral boot screen plays after system initialization and before local setup/login; an authenticated welcome displays “Welcome to EnoaOS.” only after successful login and profile preparation. Both use a finite 12-frame sequence from the shell thread, with 40 ms/80 ms frame delays respectively; actual rendering time is additional. No credentials or user input are consumed by the animation. Pointer, desktop shortcuts, status updates and other animations cannot paint over the overlay. Live media and text-only modes bypass the sequence. `intro off` disables the post-login sequence for the current profile, `intro on` enables it, and `intro preview` plays the welcome visually on demand. The preference is stored in AppData/intro.conf. The neutral prelogin screen remains short and independent of user settings.

This is a visual-only implementation. No audio driver, speech synthesis, voice sample or licensed film soundtrack is added by this milestone. Audio work should first establish PCM playback on a supported virtual sound device (e.g. Intel HDA), then a bounded WAV reader, volume/mute controls, and an optional original British-English greeting and original cinematic startup sting. Audio must never block authentication or the desktop, and the profile may disable it. User-provided audio can be supported separately; do not distribute copyrighted movie music without permission. The desktop screenshot scenario attempts to capture a genuine welcome preview and checks the persistent opt-out; host regression covers animation isolation and bounds in both pixel formats.

## Startup audio — first experimental backend

The next implementation adds Intel ICH AC'97 PCI device 8086:2415 playback (not Intel HDA or USB audio). The original greeting is synthesized at media build time using eSpeak NG/eSpeak en-GB, with an independently generated quiet electronic chord. The build remains possible without TTS (instrumental cue only). No movie soundtrack, actor recording or voice clone is distributed. The 48 kHz signed 16-bit mono/stereo PCM WAV reader is bounded to eight seconds and rejects malformed chunks and unsupported formats. A user can supply AppData/intro.wav in that format; otherwise the system uses /system/audio/welcome.wav. The authenticated welcome queues the sound on a kernel worker and does not wait for playback to finish. Unsupported hardware is silent. intro off disables automatic welcome and cancels pending playback; audio test and audio stop provide manual control. The backend uses polling, bounded DMA buffers below 4 GiB, and disables playback if it cannot confirm DMA teardown. It is not a general audio mixer, microphone driver, live speech engine or HDA implementation. The actual sound of the generic eSpeak voice is intentionally a first prototype, not a recreation of the movie actor.

Local verification: exact committed WAV parser and test passed Clang C++20 with -Wall -Wextra -Werror and ASan/UBSan; exact committed generator produced a 5.42-second 48 kHz mono WAV with the local eSpeak version. QEMU audio-test captures guest output into a WAV file and checks that playback completes and the capture is not silent. Actual hardware playback and this QEMU test remain unverified until new CI completes. AC'97 register reference: Intel ICH AC'97 programmer reference (https://www.alsa-project.org/files/pub/manuals/intel/30234902_ICH6.pdf).

## Aurora shell refresh (design direction)

Original blue/teal layered wallpaper, a wide translucent taskbar at desktop resolutions with a compact centered app cluster, native EnoaK and Security shortcuts, a responsive pinned-app Start menu with keyboard and mouse hit testing, and a glass-inspired login card. Existing narrow-mode controls remain supported. Login actions remain keyboard-driven; no unsupported Wi-Fi, battery, weather, cloud or protection status is fabricated. This is the first implementation step toward the approved Windows/macOS-inspired concept, not pixel parity or a finished light theme. CI captures the actual login screen before credentials and validates the resulting PNG with the existing desktop gallery.

## Aurora applications — first light surface pass

Files, Settings, Enoa Web, EnoaK, Security and the spacious launcher use coordinated pale blue surfaces and dark high-contrast text. Terminal remains dark. Existing hit geometry, file operations and scanner behaviour are unchanged. This is a fixed first-pass palette, not yet a user-selectable global theme. No invented services or device data.

## Task Manager and device status

A retained native Task Manager displays actual aggregate scheduler CPU samples, physical RAM, and a bounded snapshot of live threads (TID, name, state, kernel/user, cumulative CPU time). The first sample is unavailable rather than a fabricated zero. It refreshes while visible, opens from the dock, spacious Start and `taskmgr`, and has no termination control yet. Rows beyond visible space are not yet scrollable. RTC UTC date/time, current network status and experimental audio availability are displayed in the wide taskbar. PCI class 02:80 indicates a possible wireless/other network controller, not an actual Wi-Fi link; it has no driver in this release. Battery/charging needs validated ACPI AML and EC support and remains absent rather than displaying a fake percentage. CI adds a real Task Manager screenshot. Original icon art is generated locally by mkicons.py.

Right-click Start (top logo or bottom panel) or anywhere in the bottom panel to open the two-action native context menu: Správce úloh / Nastavení. It is unavailable on login or other modal screens. Escape and outside click dismiss it.

## Personalization

Settings > Personalizace has separate desktop and pre-login themes, seven built-in presets and import of uncompressed 24-bit BMP (up to 1920×1080, 8 MiB), with aspect-cover rendering. Type a path to an existing local file; no PNG/JPEG decoder or picker yet. The kernel validates bounds before allocating or decoding and copies accepted images to fixed protected settings paths. Existing Personal-or-higher wallpaper license policy remains; shared pre-login appearance changes require an administrator. Both settings are machine-wide (not per-account). A malformed saved image falls back to default. FAT writes are not transactional: a failed replacement can require reimport after reboot. Test coverage includes BMP parser and host framebuffer checks; physical boot not verified.


## Aurora — approved visual target, 2026-12-11

The owner's supplied 1536 × 961 desktop concept is the primary visual acceptance reference, not a shipping screenshot. The earlier palette pass is insufficient on its own. Preserve native EnoaOS identity while combining Windows-like productivity with macOS-like visual refinement.

- **Wallpaper:** full-screen flowing luminous blue/cyan/teal ribbons, soft depth and gradual highlights; no harsh polygon edges or banding. Custom desktop and login wallpapers remain independent.
- **Top bar:** approximately 48 px at reference resolution, spanning the screen, translucent blue, original EnoaOS mark and wordmark left; account/cloud/notifications area right. Only connect cloud, account and notification actions when their real services are available.
- **Desktop:** restrained left column of original, recognizable app icons with consistent dimensions and readable captions; Files, Web and Studio are the primary reference shortcuts.
- **Bottom panel:** near-full-width floating glass surface, roughly 12 px side margins and 12 px bottom margin, about 72 px high at reference resolution. Center the Start/search and app cluster, with subtly separated system tray and clock/date on the right. Right-click Start or panel opens Settings and Task Manager. Weather, network, Wi-Fi, volume and battery must never show fabricated readings. Hide unavailable controls or clearly identify missing support.
- **Files:** prioritize this application for the next layout milestone. Reference window is centered and occupies about 68% of screen width and 64% of screen height. Rounded outer frame, light translucent title bar, separate navigation/address/search row, left navigation sidebar about one quarter of window width, and a spacious main area. Home dashboard has a welcome heading, quick access tiles for Desktop/Documents/Pictures/Videos/Music, genuine mounted-volume capacity cards, and honest Enoa Security status linking to the real center. Use real profile directories and VFS capacity; do not invent C:/D: letters, disk capacities, or active antivirus. Only show working navigation, search and tabs; implement missing behavior before presenting controls as active.
- **Rendering:** use original icon artwork, antialiased typography, consistent spacing, restrained shadows, rounded shapes, pale blue content surfaces, and dark high-contrast text. Scale layout with viewport and preserve smaller-screen usability. A shared component palette and geometry must replace isolated ad hoc restyling over time. True backdrop blur, image-based wallpapers, full Unicode typography and adjustable theme are separate implementation milestones, not assumed capabilities.
- **Verification:** actual QEMU screenshots of desktop, Files home, Start, login, Settings, Task Manager and Enoa Security should be compared against the reference composition. Concept render and current build screenshots must remain clearly distinguished. The provided illustration is not itself an icon pack or wallpaper asset; recreate original artwork rather than baking its UI into the wallpaper.

Priority: Files home composition and common window chrome, then wallpaper quality and taskbar proportions, then functional search/tabs and remaining application layouts. Continue existing hardware and CI work without claiming physical device support until validated.

## Files home — first reference-composition milestone

Native home dashboard on large windows (780×420 minimum): welcome banner, profile quick-access tiles and sidebar, real root VFS total/free capacity when supported, navigation to normal list and Enoa Security. No invented drives, cloud, tabs or search. Small windows fall back to existing list; hidden row operations are suppressed while dashboard is visible. CI captures the actual Files home independently from the existing icon view. Further layout refinement and artwork remain outstanding.

## Automated Gemini feedback loop

After the required desktop screenshot job, the owner-only trusted-repository CI review sends four synthetic guest PNGs (desktop, Files home, Start, login) and the approved written design brief to the existing Gemini API. It uses repository secret GEMINI_API_KEY and optional variable GEMINI_MODEL; no key is printed or stored in artifacts. A single bounded request returns an advisory Czech Markdown report and explicit status artifact enoaos-gemini-design-review. Missing credentials or an API failure are recorded separately and do not bypass functional tests. Recommendations must be reviewed manually before implementation. The review also receives the owner's exact approved concept, [Aurora reference](images/aurora-approved-reference.webp), as the first image, explicitly distinguished from actual QEMU screenshots. The reference is design documentation only, not a runtime wallpaper or application asset. Original uploaded WebP SHA-256: `43be86db8fa387b464547e76e1274909298969ecf78348122e91a6bfdc560f6d`.

## Files reference refinement

The first Gemini advisory report (before the exact concept was attached) prioritized Files composition, title typography and spacing. Verified against the actual 1280×800 guest screenshot: the original factory window was too wide and displayed excess blank space; all quick folders shared a generic icon. On spacious screens only, the untouched factory placement now uses the reference proportions (68% width, 64% height), retaining moved/snap/maximized positions. New original document, picture, video, music and volume art, centered tile captions, and a proportional antialiased 21px bold title atlas improve visual hierarchy. The existing terminal font stays unchanged. CI opens Files via Start from the clean desktop instead of leaving a terminal in the background. The subsequent Gemini review receives the exact approved visual concept, not a reconstruction.

## Aurora glass and typography refinement

After the exact-reference Gemini review, improve the real guest's most visible differences: original smoothly shaded blue/cyan ribbons for the factory preset only, lighter translucent header and a single unified wide taskbar surface, rounded Files home chrome and proportional 14px antialiased regular text. Existing 8x16 terminal and fixed-coordinate UI outside this pass remain unchanged; window hit geometry and real VFS values are preserved. Remove the developer RAM widget (live RAM remains in Task Manager). This does not implement true backdrop blur, search, cloud, battery or additional network support. Compare the next actual QEMU gallery against the approved concept; all functional CI remains mandatory.

## Full owner-approved reference set

All six original submissions are preserved in docs/images (including the identical duplicate Files concept). The full review uses these and six actual guest PNGs, including Settings and the harmless Security fixture center, in one bounded request. The brief is docs/AURORA_DESIGN_REVIEW.md. Offline contract test verifies exact SHA-256 reference bytes and every image slot; transient API errors are retried at most twice. No design review output is automatically executed. Functional tests remain mandatory.

## Aurora Start and login composition

PR33 screenshots showed a small bottom launcher and undersized login card. At 1000x700 or larger, Start is now a centered 64%-width, 76%-height two-column glass dashboard with eight working app tiles, three real quick actions, live CPU/RAM and network/audio status. Login uses a 41%-width, 74%-height glass card with larger avatar, proportional text, masked input and explicit keyboard submission. Existing narrow layouts and authentication remain unchanged. No fake search, recent files, weather, cloud or protection status. Host pointer regression tests cover new quick actions. Guest screenshots and complete Gemini review remain CI gates.
