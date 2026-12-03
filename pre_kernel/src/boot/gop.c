#include <boot/bootinfo.h>
#include <boot/efi.h>
#include <efi.h>
#include <log.h>
#include <stddef.h>
#include <stdint.h>

static bool gop_to_framebuffer(EFI_GRAPHICS_OUTPUT_PROTOCOL* gop, boot_framebuffer_t* out) {
    if(gop->Mode == nullptr || gop->Mode->Info == nullptr) { return false; }

    EFI_GRAPHICS_OUTPUT_MODE_INFORMATION* info = gop->Mode->Info;
    if(info->PixelFormat == PixelBltOnly) { return false; }

    out->vaddr = nullptr;
    out->paddr = (uintptr_t) gop->Mode->FrameBufferBase;
    out->width = info->HorizontalResolution;
    out->height = info->VerticalResolution;
    out->bpp = 32;
    out->pitch = info->PixelsPerScanLine * 4;
    out->size = (uint64_t) out->pitch * out->height;

    switch(info->PixelFormat) {
        case PixelRedGreenBlueReserved8BitPerColor:
            out->red_position = 0;
            out->green_position = 8;
            out->blue_position = 16;
            out->red_size = 8;
            out->green_size = 8;
            out->blue_size = 8;
            break;
        case PixelBlueGreenRedReserved8BitPerColor:
            out->red_position = 16;
            out->green_position = 8;
            out->blue_position = 0;
            out->red_size = 8;
            out->green_size = 8;
            out->blue_size = 8;
            break;
        case PixelBitMask:
            boot_framebuffer_from_mask(info->PixelInformation.RedMask, &out->red_position, &out->red_size);
            boot_framebuffer_from_mask(info->PixelInformation.GreenMask, &out->green_position, &out->green_size);
            boot_framebuffer_from_mask(info->PixelInformation.BlueMask, &out->blue_position, &out->blue_size);
            break;
        default: return false;
    }

    return true;
}

size_t efi_gop_get_framebuffers(boot_framebuffer_t** out) {
    *out = nullptr;

    EFI_GUID gop_guid = EFI_GRAPHICS_OUTPUT_PROTOCOL_GUID;
    EFI_BOOT_SERVICES* bs = g_efi_system_table->BootServices;

    UINTN handle_bytes = 0;
    EFI_STATUS status = bs->LocateHandle(ByProtocol, &gop_guid, nullptr, &handle_bytes, nullptr);
    if(status != EFI_BUFFER_TOO_SMALL || handle_bytes == 0) {
        log_print("gop: no graphics output protocol available\n");
        return 0;
    }

    EFI_HANDLE* handles = efi_alloc_pool(handle_bytes);
    status = bs->LocateHandle(ByProtocol, &gop_guid, nullptr, &handle_bytes, handles);
    if(EFI_ERROR(status)) {
        efi_free_pool(handles);
        log_print("gop: failed to enumerate handles (status=0x%lx)\n", (uintptr_t) status);
        return 0;
    }

    size_t handle_count = handle_bytes / sizeof(EFI_HANDLE);
    if(handle_count == 0) {
        efi_free_pool(handles);
        log_print("gop: no graphics output protocol available\n");
        return 0;
    }

    boot_framebuffer_t* framebuffers = efi_alloc_pool(handle_count * sizeof(boot_framebuffer_t));
    size_t framebuffer_count = 0;

    for(size_t i = 0; i < handle_count; i++) {
        EFI_GRAPHICS_OUTPUT_PROTOCOL* gop = nullptr;
        status = bs->HandleProtocol(handles[i], &gop_guid, (void**) &gop);
        if(EFI_ERROR(status) || gop == nullptr) { continue; }

        boot_framebuffer_t framebuffer;
        if(!gop_to_framebuffer(gop, &framebuffer)) {
            log_print("gop: ignoring unusable output handle %zu\n", i);
            continue;
        }

        // multiple handles can refer to the same physical framebuffer
        bool duplicate = false;
        for(size_t j = 0; j < framebuffer_count; j++) {
            if(framebuffers[j].paddr == framebuffer.paddr && framebuffers[j].size == framebuffer.size) {
                duplicate = true;
                break;
            }
        }
        if(duplicate) { continue; }

        framebuffers[framebuffer_count++] = framebuffer;
    }

    efi_free_pool(handles);

    if(framebuffer_count == 0) {
        efi_free_pool(framebuffers);
        log_print("gop: no usable graphics output found\n");
        return 0;
    }

    *out = framebuffers;
    return framebuffer_count;
}
