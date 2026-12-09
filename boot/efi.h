// SPDX-License-Identifier: LicenseRef-EnoaSoft-Source-Available
// Copyright (c) 2026 EnoaSoft. All rights reserved.
// EnoaBoot - minimal hand-written UEFI definitions (only what we use).
#pragma once
#include <stdint.h>
#include <stddef.h>

#define EFIAPI __attribute__((ms_abi))

typedef uint64_t UINTN;
typedef uint64_t EFI_STATUS;
typedef void*    EFI_HANDLE;
typedef wchar_t  CHAR16;          // 16-bit on the x86_64-windows target
typedef uint64_t EFI_PHYSICAL_ADDRESS;

constexpr EFI_STATUS EFI_SUCCESS          = 0;
constexpr EFI_STATUS EFI_ERROR_BIT        = 0x8000000000000000ULL;
constexpr EFI_STATUS EFI_BUFFER_TOO_SMALL = EFI_ERROR_BIT | 5;
inline bool EFI_ERROR(EFI_STATUS s) { return (s & EFI_ERROR_BIT) != 0; }

struct EFI_GUID { uint32_t d1; uint16_t d2; uint16_t d3; uint8_t d4[8]; };

inline bool guid_eq(const EFI_GUID& a, const EFI_GUID& b) {
    const uint8_t* x = (const uint8_t*)&a; const uint8_t* y = (const uint8_t*)&b;
    for (int i = 0; i < 16; i++) if (x[i] != y[i]) return false;
    return true;
}

struct EFI_TABLE_HEADER { uint64_t Signature; uint32_t Revision, HeaderSize, CRC32, Reserved; };

// ---- Text output ----
struct EFI_SIMPLE_TEXT_OUTPUT_PROTOCOL {
    EFI_STATUS (EFIAPI *Reset)(EFI_SIMPLE_TEXT_OUTPUT_PROTOCOL*, bool);
    EFI_STATUS (EFIAPI *OutputString)(EFI_SIMPLE_TEXT_OUTPUT_PROTOCOL*, const CHAR16*);
    void* TestString;
    void* QueryMode;
    void* SetMode;
    EFI_STATUS (EFIAPI *SetAttribute)(EFI_SIMPLE_TEXT_OUTPUT_PROTOCOL*, UINTN);
    EFI_STATUS (EFIAPI *ClearScreen)(EFI_SIMPLE_TEXT_OUTPUT_PROTOCOL*);
    void* SetCursorPosition;
    void* EnableCursor;
    void* Mode;
};

// ---- Memory ----
enum EFI_ALLOCATE_TYPE : uint32_t { AllocateAnyPages, AllocateMaxAddress, AllocateAddress };

enum EFI_MEMORY_TYPE : uint32_t {
    EfiReservedMemoryType, EfiLoaderCode, EfiLoaderData, EfiBootServicesCode, EfiBootServicesData,
    EfiRuntimeServicesCode, EfiRuntimeServicesData, EfiConventionalMemory, EfiUnusableMemory,
    EfiACPIReclaimMemory, EfiACPIMemoryNVS, EfiMemoryMappedIO, EfiMemoryMappedIOPortSpace,
    EfiPalCode, EfiPersistentMemory,
    EfiEnoaKernel = 0x80000000u   // OS-loader private range
};

struct EFI_MEMORY_DESCRIPTOR {
    uint32_t Type;
    uint32_t _pad;
    uint64_t PhysicalStart;
    uint64_t VirtualStart;
    uint64_t NumberOfPages;
    uint64_t Attribute;
};

// ---- Boot services ----
struct EFI_BOOT_SERVICES {
    EFI_TABLE_HEADER Hdr;
    void* RaiseTPL;
    void* RestoreTPL;
    EFI_STATUS (EFIAPI *AllocatePages)(EFI_ALLOCATE_TYPE, EFI_MEMORY_TYPE, UINTN, EFI_PHYSICAL_ADDRESS*);
    EFI_STATUS (EFIAPI *FreePages)(EFI_PHYSICAL_ADDRESS, UINTN);
    EFI_STATUS (EFIAPI *GetMemoryMap)(UINTN*, EFI_MEMORY_DESCRIPTOR*, UINTN*, UINTN*, uint32_t*);
    EFI_STATUS (EFIAPI *AllocatePool)(EFI_MEMORY_TYPE, UINTN, void**);
    EFI_STATUS (EFIAPI *FreePool)(void*);
    void* CreateEvent; void* SetTimer; void* WaitForEvent; void* SignalEvent; void* CloseEvent; void* CheckEvent;
    void* InstallProtocolInterface; void* ReinstallProtocolInterface; void* UninstallProtocolInterface;
    EFI_STATUS (EFIAPI *HandleProtocol)(EFI_HANDLE, const EFI_GUID*, void**);
    void* Reserved;
    void* RegisterProtocolNotify; void* LocateHandle; void* LocateDevicePath; void* InstallConfigurationTable;
    void* LoadImage; void* StartImage; void* Exit; void* UnloadImage;
    EFI_STATUS (EFIAPI *ExitBootServices)(EFI_HANDLE, UINTN);
    void* GetNextMonotonicCount;
    EFI_STATUS (EFIAPI *Stall)(UINTN);
    EFI_STATUS (EFIAPI *SetWatchdogTimer)(UINTN, uint64_t, UINTN, const CHAR16*);
    void* ConnectController; void* DisconnectController;
    void* OpenProtocol; void* CloseProtocol; void* OpenProtocolInformation;
    void* ProtocolsPerHandle; void* LocateHandleBuffer;
    EFI_STATUS (EFIAPI *LocateProtocol)(const EFI_GUID*, void*, void**);
};

struct EFI_CONFIGURATION_TABLE { EFI_GUID VendorGuid; void* VendorTable; };

struct EFI_SYSTEM_TABLE {
    EFI_TABLE_HEADER Hdr;
    CHAR16* FirmwareVendor;
    uint32_t FirmwareRevision;
    EFI_HANDLE ConsoleInHandle;
    struct EFI_SIMPLE_TEXT_INPUT_PROTOCOL* ConIn;
    EFI_HANDLE ConsoleOutHandle;
    EFI_SIMPLE_TEXT_OUTPUT_PROTOCOL* ConOut;
    EFI_HANDLE StandardErrorHandle;
    EFI_SIMPLE_TEXT_OUTPUT_PROTOCOL* StdErr;
    struct EFI_RUNTIME_SERVICES* RuntimeServices;
    EFI_BOOT_SERVICES* BootServices;
    UINTN NumberOfTableEntries;
    EFI_CONFIGURATION_TABLE* ConfigurationTable;
};

// ---- Runtime services (variables only) ----
struct EFI_RUNTIME_SERVICES {
    EFI_TABLE_HEADER Hdr;
    void* GetTime; void* SetTime; void* GetWakeupTime; void* SetWakeupTime;
    void* SetVirtualAddressMap; void* ConvertPointer;
    EFI_STATUS (EFIAPI *GetVariable)(const CHAR16*, const EFI_GUID*, uint32_t*, UINTN*, void*);
    void* GetNextVariableName;
    EFI_STATUS (EFIAPI *SetVariable)(const CHAR16*, const EFI_GUID*, uint32_t, UINTN, const void*);
};
constexpr uint32_t EFI_VARIABLE_NV_BS_RT = 7;
constexpr EFI_STATUS EFI_NOT_FOUND = 0x800000000000000EULL;

// ---- Device paths ----
struct EFI_DEVICE_PATH { uint8_t Type, SubType, Length[2]; };
inline uint16_t dp_len(const EFI_DEVICE_PATH* d) { return (uint16_t)(d->Length[0] | d->Length[1] << 8); }
inline bool dp_end(const EFI_DEVICE_PATH* d) { return d->Type == 0x7F && d->SubType == 0xFF; }
inline const EFI_DEVICE_PATH* dp_next(const EFI_DEVICE_PATH* d) { return (const EFI_DEVICE_PATH*)((const uint8_t*)d + dp_len(d)); }

// ---- Loaded image ----
struct EFI_LOADED_IMAGE_PROTOCOL {
    uint32_t Revision;
    EFI_HANDLE ParentHandle;
    EFI_SYSTEM_TABLE* SystemTable;
    EFI_HANDLE DeviceHandle;
    EFI_DEVICE_PATH* FilePath;
    // ... rest unused
};

// ---- Keyboard ----
struct EFI_INPUT_KEY { uint16_t ScanCode; CHAR16 UnicodeChar; };
struct EFI_SIMPLE_TEXT_INPUT_PROTOCOL {
    EFI_STATUS (EFIAPI *Reset)(EFI_SIMPLE_TEXT_INPUT_PROTOCOL*, bool);
    EFI_STATUS (EFIAPI *ReadKeyStroke)(EFI_SIMPLE_TEXT_INPUT_PROTOCOL*, EFI_INPUT_KEY*);
    void* WaitForKey;
};

// ---- File system ----
struct EFI_FILE_PROTOCOL {
    uint64_t Revision;
    EFI_STATUS (EFIAPI *Open)(EFI_FILE_PROTOCOL*, EFI_FILE_PROTOCOL**, const CHAR16*, uint64_t, uint64_t);
    EFI_STATUS (EFIAPI *Close)(EFI_FILE_PROTOCOL*);
    void* Delete;
    EFI_STATUS (EFIAPI *Read)(EFI_FILE_PROTOCOL*, UINTN*, void*);
    EFI_STATUS (EFIAPI *Write)(EFI_FILE_PROTOCOL*, UINTN*, const void*);
    EFI_STATUS (EFIAPI *GetPosition)(EFI_FILE_PROTOCOL*, uint64_t*);
    EFI_STATUS (EFIAPI *SetPosition)(EFI_FILE_PROTOCOL*, uint64_t);
    void* GetInfo; void* SetInfo;
    EFI_STATUS (EFIAPI *Flush)(EFI_FILE_PROTOCOL*);
};
constexpr uint64_t EFI_FILE_MODE_READ = 1;
constexpr uint64_t EFI_FILE_MODE_WRITE = 2;
constexpr uint64_t EFI_FILE_MODE_CREATE = 0x8000000000000000ULL;

struct EFI_SIMPLE_FILE_SYSTEM_PROTOCOL {
    uint64_t Revision;
    EFI_STATUS (EFIAPI *OpenVolume)(EFI_SIMPLE_FILE_SYSTEM_PROTOCOL*, EFI_FILE_PROTOCOL**);
};

// ---- Graphics output ----
enum EFI_GRAPHICS_PIXEL_FORMAT : uint32_t {
    PixelRedGreenBlueReserved8BitPerColor, PixelBlueGreenRedReserved8BitPerColor,
    PixelBitMask, PixelBltOnly
};
struct EFI_GRAPHICS_OUTPUT_MODE_INFORMATION {
    uint32_t Version;
    uint32_t HorizontalResolution;
    uint32_t VerticalResolution;
    EFI_GRAPHICS_PIXEL_FORMAT PixelFormat;
    uint32_t PixelMask[4];
    uint32_t PixelsPerScanLine;
};
struct EFI_GRAPHICS_OUTPUT_PROTOCOL_MODE {
    uint32_t MaxMode;
    uint32_t Mode;
    EFI_GRAPHICS_OUTPUT_MODE_INFORMATION* Info;
    UINTN SizeOfInfo;
    EFI_PHYSICAL_ADDRESS FrameBufferBase;
    UINTN FrameBufferSize;
};
struct EFI_GRAPHICS_OUTPUT_PROTOCOL {
    EFI_STATUS (EFIAPI *QueryMode)(EFI_GRAPHICS_OUTPUT_PROTOCOL*, uint32_t, UINTN*, EFI_GRAPHICS_OUTPUT_MODE_INFORMATION**);
    EFI_STATUS (EFIAPI *SetMode)(EFI_GRAPHICS_OUTPUT_PROTOCOL*, uint32_t);
    void* Blt;
    EFI_GRAPHICS_OUTPUT_PROTOCOL_MODE* Mode;
};

// ---- GUIDs ----
constexpr EFI_GUID LOADED_IMAGE_GUID = {0x5B1B31A1, 0x9562, 0x11d2, {0x8E,0x3F,0x00,0xA0,0xC9,0x69,0x72,0x3B}};
constexpr EFI_GUID SIMPLE_FS_GUID    = {0x964e5b22, 0x6459, 0x11d2, {0x8e,0x39,0x00,0xa0,0xc9,0x69,0x72,0x3b}};
constexpr EFI_GUID DEVICE_PATH_GUID  = {0x09576e91, 0x6d3f, 0x11d2, {0x8e,0x39,0x00,0xa0,0xc9,0x69,0x72,0x3b}};
constexpr EFI_GUID GLOBAL_VAR_GUID   = {0x8BE4DF61, 0x93CA, 0x11d2, {0xAA,0x0D,0x00,0xE0,0x98,0x03,0x2B,0x8C}};
constexpr EFI_GUID GOP_GUID          = {0x9042a9de, 0x23dc, 0x4a38, {0x96,0xfb,0x7a,0xde,0xd0,0x80,0x51,0x6a}};
constexpr EFI_GUID ACPI20_GUID       = {0x8868e871, 0xe4f1, 0x11d3, {0xbc,0x22,0x00,0x80,0xc7,0x3c,0x88,0x81}};
constexpr EFI_GUID ACPI10_GUID       = {0xeb9d2d30, 0x2d88, 0x11d3, {0x9a,0x16,0x00,0x90,0x27,0x3f,0xc1,0x4d}};
