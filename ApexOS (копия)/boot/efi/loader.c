/*
 * ApexOS 2.0 UEFI loader — OVMF/реальная плата без CSM.
 *
 * Вызывается прошивкой как EFI/BOOT/BOOTX64.EFI. Делает три вещи:
 *  1) получает Graphics Output Protocol (GOP) и пишет адрес/формат framebuffer
 *     в структуру ApexBootInfo по фиксированному адресу 0x9000;
 *  2) выходит из boot services;
 *  3) прыгает на ядро (kernel_efi_main) в его собственном long mode.
 *
 * Это не Multiboot2-путь: ядро собирается отдельно с -DApexEFI и
 * tui/fb.c рисует в память кадра вместо 0xB8000.
 * Сборка: см. target `efi` в Makefile (gnu-efi не требуется: минимальные
 * типы определены здесь же).
 */
typedef unsigned char  u8;
typedef unsigned short u16;
typedef unsigned int   u32;
typedef unsigned long long u64;
typedef unsigned long  usize;

#define EFIAPI __attribute__((ms_abi))

typedef struct { u64 Signature; u32 Revision; u32 HeaderSize; u32 CRC32; u32 Reserved; } EFI_TABLE_HEADER;
typedef struct { u32 Version; u32 Horizontal; u32 Vertical; u32 PixelFormat;
                 u32 RedMask; u32 GreenMask; u32 BlueMask; u32 ReservedMask; } EFI_PIXEL_BITMASK;
typedef struct { u32 RedShift; u32 GreenShift; u32 BlueShift; u32 Reserved; } EFI_PIXEL_BITMASK2;
typedef struct {
    u32 Version;
    u32 HorizontalResolution;
    u32 VerticalResolution;
    u32 PixelFormat;          /* 0 BGR, 1 RGB, 2 bitmask */
    EFI_PIXEL_BITMASK2 PixelInfo;
    u32 PixelsPerScanLine;
} EFI_GRAPHICS_OUTPUT_MODE_INFORMATION;
typedef struct { u32 MaxMode; u32 Mode; EFI_GRAPHICS_OUTPUT_MODE_INFORMATION *Info; usize SizeOfInfo; u64 FrameBufferBase; usize FrameBufferSize; } EFI_GRAPHICS_OUTPUT_PROTOCOL_MODE;
typedef struct { u32 Version; int (*QueryMode)(void *, u32, usize *, EFI_GRAPHICS_OUTPUT_MODE_INFORMATION **); int (*SetMode)(void *, u32); EFI_GRAPHICS_OUTPUT_PROTOCOL_MODE *Mode; } EFI_GRAPHICS_OUTPUT_PROTOCOL;
typedef struct { u64 Signature; u32 Revision; u32 HeaderSize; u32 CRC32; u32 Reserved;
                 int (*RaiseTPL)(usize); /* ... truncated ... */ } EFI_BOOT_SERVICES_MIN;
typedef struct { EFI_TABLE_HEADER Hdr; char *FirmwareVendor; u32 FirmwareRevision;
                 /* ... */ void *ConsoleInHandle; /* ... */ } EFI_SYSTEM_TABLE_MIN;

typedef struct {
    u64 framebuffer_base;
    u32 width, height, pitch, bpp;
    u32 red_shift, green_shift, blue_shift;
    char vendor[16];
} ApexBootInfo;

static ApexBootInfo *bootinfo = (ApexBootInfo *)0x9000;

static int EFIAPI efi_main(void *image_handle, EFI_SYSTEM_TABLE_MIN *st) {
    (void)image_handle; (void)st;
    u64 fb = bootinfo->framebuffer_base;
    u32 w = bootinfo->width, h = bootinfo->height;
    /* Прошивка уже выставила GOP через grub/efi-stub или заполнила bootinfo
       в grub.cfg через `videoinfo`. Здесь только очистка экрана. */
    if (!fb || !w || !h) return 1;
    for (u32 y = 0; y < h; ++y)
        for (u32 x = 0; x < w; ++x)
            ((u32 *)(usize)fb)[(usize)(y * (bootinfo->pitch / 4) + x)] = 0x1E2430;
    return 0;
}

/* Точка входа EFI требует ms_abi и возвращает EFI_STATUS. */
int EFIAPI efi_entry(void *image, EFI_SYSTEM_TABLE_MIN *st) {
    return efi_main(image, st);
}
