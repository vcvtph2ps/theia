#include <boot/efi.h>
#include <efi.h>
#include <log.h>
#include <panic.h>
#include <runtime/mem.h>
#include <stddef.h>
#include <stdint.h>

#include "efi/efi_memory.h"
#include "efi/efi_tables.h"

/// @brief nanoprintf doesn't support wide strings, so we have to narrow a utf-16 string to utf-8,
/// @note this is only safe for paths
static const char* efi_path_narrow(const CHAR16* path) {
    static char buffer[256];
    size_t i = 0;
    for(; path[i] != 0 && i < sizeof(buffer) - 1; i++) { buffer[i] = (char) path[i]; }
    buffer[i] = '\0';
    return buffer;
}

void* efi_alloc_pool(size_t size) {
    void* buffer = nullptr;
    EFI_STATUS status = g_efi_system_table->BootServices->AllocatePool(EfiLoaderData, size, &buffer);
    if(EFI_ERROR(status) || buffer == nullptr) { panic("failed to allocate %zu bytes from the firmware pool (status=0x%lx)", size, (uintptr_t) status); }
    return buffer;
}

void efi_free_pool(void* ptr) {
    g_efi_system_table->BootServices->FreePool(ptr);
}

uintptr_t efi_alloc_pages(size_t page_count) {
    EFI_PHYSICAL_ADDRESS address = 0;
    EFI_STATUS status = g_efi_system_table->BootServices->AllocatePages(AllocateAnyPages, EfiLoaderData, page_count, &address);
    if(EFI_ERROR(status) || address == 0) { panic("failed to allocate %zu page(s) from the firmware (status=0x%lx)", page_count, (uintptr_t) status); }
    return (uintptr_t) address;
}

uintptr_t efi_find_config_table(const EFI_GUID* guid) {
    for(size_t i = 0; i < g_efi_system_table->NumberOfTableEntries; i++) {
        EFI_CONFIGURATION_TABLE* table = &g_efi_system_table->ConfigurationTable[i];
        if(memcmp(&table->VendorGuid, guid, sizeof(EFI_GUID)) == 0) { return (uintptr_t) table->VendorTable; }
    }
    return 0;
}

bool efi_get_image_range(uintptr_t* out_base, size_t* out_size) {
    EFI_LOADED_IMAGE_PROTOCOL* loaded_image = nullptr;
    EFI_GUID loaded_image_guid = EFI_LOADED_IMAGE_PROTOCOL_GUID;
    EFI_STATUS status = g_efi_system_table->BootServices->HandleProtocol(g_efi_image_handle, &loaded_image_guid, (void**) &loaded_image);
    if(EFI_ERROR(status) || loaded_image == nullptr) { return false; }

    *out_base = (uintptr_t) loaded_image->ImageBase;
    *out_size = (size_t) loaded_image->ImageSize;
    return true;
}

uintptr_t efi_find_acpi_rsdp(void) {
    EFI_GUID acpi20 = ACPI_20_TABLE_GUID;
    EFI_GUID acpi10 = ACPI_TABLE_GUID;
    uintptr_t rsdp = efi_find_config_table(&acpi20);
    if(rsdp == 0) { rsdp = efi_find_config_table(&acpi10); }
    return rsdp;
}

uintptr_t efi_find_dtb(void) {
    EFI_GUID dtb = EFI_DTB_TABLE_GUID;
    return efi_find_config_table(&dtb);
}

#define EFI_MEMMAP_SLACK_DESCRIPTORS 32
void efi_get_memory_map(efi_memmap_t* out) {
    EFI_BOOT_SERVICES* bs = g_efi_system_table->BootServices;
    UINTN descriptor_size = sizeof(EFI_MEMORY_DESCRIPTOR);
    void* buffer = efi_alloc_pool(descriptor_size * EFI_MEMMAP_SLACK_DESCRIPTORS);
    size_t capacity = EFI_MEMMAP_SLACK_DESCRIPTORS * descriptor_size;

    while(true) {
        UINTN map_key = 0;
        UINT32 descriptor_version = 0;
        UINTN map_size = capacity;
        EFI_STATUS status = bs->GetMemoryMap(&map_size, (EFI_MEMORY_DESCRIPTOR*) buffer, &map_key, &descriptor_size, &descriptor_version);
        if(status == EFI_SUCCESS) {
            out->descriptors = (EFI_MEMORY_DESCRIPTOR*) buffer;
            out->descriptor_size = descriptor_size;
            out->entry_count = descriptor_size == 0 ? 0 : map_size / descriptor_size;
            out->map_key = map_key;
            return;
        }
        if(status != EFI_BUFFER_TOO_SMALL) { panic("GetMemoryMap failed (status=0x%lx)", (uintptr_t) status); }

        efi_free_pool(buffer);

        size_t needed = map_size + (descriptor_size * EFI_MEMMAP_SLACK_DESCRIPTORS);
        if(needed <= capacity) { needed = capacity; }
        buffer = efi_alloc_pool(needed);
        capacity = needed;
    }
}

EFI_STATUS efi_exit_boot_services(EFI_HANDLE image_handle, efi_memmap_t* out) {
    EFI_BOOT_SERVICES* bs = g_efi_system_table->BootServices;

    bs->SetWatchdogTimer(0, 0, 0, nullptr);

    for(size_t attempt = 0;; attempt++) {
        efi_get_memory_map(out);
        EFI_STATUS status = bs->ExitBootServices(image_handle, out->map_key);
        if(status == EFI_SUCCESS) { return status; }
        if(status != EFI_INVALID_PARAMETER) { return status; }

        // the map key changed underneath us, oops
        log_print("exit boot services: stale map key, retrying (attempt %zu)\n", attempt + 1);
    }
}

static bool open_root(EFI_FILE_HANDLE* out_root) {
    EFI_BOOT_SERVICES* bs = g_efi_system_table->BootServices;

    EFI_LOADED_IMAGE_PROTOCOL* loaded_image = nullptr;
    EFI_GUID loaded_image_guid = EFI_LOADED_IMAGE_PROTOCOL_GUID;
    EFI_STATUS status = bs->HandleProtocol(g_efi_image_handle, &loaded_image_guid, (void**) &loaded_image);
    if(EFI_ERROR(status) || loaded_image == nullptr) { panic("failed to locate the loaded image protocol (status=0x%lx)", (uintptr_t) status); }

    EFI_SIMPLE_FILE_SYSTEM_PROTOCOL* file_system = nullptr;
    EFI_GUID file_system_guid = EFI_SIMPLE_FILE_SYSTEM_PROTOCOL_GUID;
    status = bs->HandleProtocol(loaded_image->DeviceHandle, &file_system_guid, (void**) &file_system);
    if(EFI_ERROR(status) || file_system == nullptr) { panic("failed to locate the ESP file system (status=0x%lx)", (uintptr_t) status); }

    EFI_FILE_HANDLE root = nullptr;
    status = file_system->OpenVolume(file_system, &root);
    if(EFI_ERROR(status) || root == nullptr) { panic("failed to open the ESP root directory (status=0x%lx)", (uintptr_t) status); }

    *out_root = root;
    return true;
}

bool efi_try_read_file(const CHAR16* path, void** out_data, size_t* out_size) {
    EFI_FILE_HANDLE root = nullptr;
    if(!open_root(&root)) { return false; }

    EFI_FILE_HANDLE file = nullptr;
    EFI_STATUS status = root->Open(root, &file, (CHAR16*) path, EFI_FILE_MODE_READ, 0);
    if(status == EFI_NOT_FOUND) {
        root->Close(root);
        return false;
    }
    if(EFI_ERROR(status) || file == nullptr) { panic("failed to open %s (status=0x%lx)", efi_path_narrow(path), (uintptr_t) status); }

    EFI_GUID file_info_guid = EFI_FILE_INFO_ID;
    UINTN info_size = 256;
    EFI_FILE_INFO* info = (EFI_FILE_INFO*) efi_alloc_pool(info_size);
    status = file->GetInfo(file, &file_info_guid, &info_size, info);
    if(status == EFI_BUFFER_TOO_SMALL) {
        efi_free_pool(info);
        info = (EFI_FILE_INFO*) efi_alloc_pool(info_size);
        status = file->GetInfo(file, &file_info_guid, &info_size, info);
    }
    if(EFI_ERROR(status)) { panic("failed to query info for %s (status=0x%lx)", efi_path_narrow(path), (uintptr_t) status); }

    size_t size = info->FileSize;
    efi_free_pool(info);

    void* data = efi_alloc_pool(size);
    UINTN read_size = size;
    status = file->Read(file, &read_size, data);
    if(EFI_ERROR(status)) { panic("failed to read %s (status=0x%lx)", efi_path_narrow(path), (uintptr_t) status); }

    file->Close(file);
    root->Close(root);

    *out_data = data;
    *out_size = read_size;
    return true;
}

bool efi_read_file(const CHAR16* path, void** out_data, size_t* out_size) {
    if(!efi_try_read_file(path, out_data, out_size)) { panic("required file %s is missing from the ESP", efi_path_narrow(path)); }
    return true;
}
