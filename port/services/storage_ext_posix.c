/*
 * sd card backend for the webassembly build.
 *
 * replaces applications/services/storage/storages/storage_ext.c: instead of fatfs
 * on an spi sd card, "/ext" is a directory in the emscripten virtual filesystem
 * (WASM_SD_ROOT). javascript fills it before boot and can persist it afterwards.
 * fatfs behaviour the firmware relies on is kept: no "." entries, the root can't
 * be stat'ed, directories can't be opened as files.
 *
 * gpl-3.0-or-later.
 */
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#include <furi.h>
#include <furi_hal.h>
#include <furi_hal_sd.h>

#include <storage/storage.h>
#include <storage/storages/sd_notify.h>
#include <storage/storages/storage_ext.h>
#include <storage/filesystem_api_internal.h>

#define TAG "StorageExt"

#ifndef WASM_SD_ROOT
#define WASM_SD_ROOT "/sd"
#endif

/* what the card pretends to be */
#define WASM_SD_TOTAL_BYTES (8ULL * 1024 * 1024 * 1024)
#define WASM_SD_LABEL       "Flipper SD"

typedef struct {
    bool needs_mount;
    uint64_t bytes_used;
} SdData;

typedef struct {
    int fd;
} SdFile;

typedef struct {
    DIR* dir;
} SdDir;

static FS_Error sd_errno_to_fs_error(int error) {
    switch(error) {
    case 0:
        return FSE_OK;
    case ENOENT:
    case ENOTDIR:
        return FSE_NOT_EXIST;
    case EEXIST:
        return FSE_EXIST;
    case EACCES:
    case EPERM:
    case ENOTEMPTY:
    case EISDIR:
    case EBUSY:
        return FSE_DENIED;
    case EINVAL:
    case EBADF:
        return FSE_INVALID_PARAMETER;
    case ENAMETOOLONG:
        return FSE_INVALID_NAME;
    default:
        return FSE_INTERNAL;
    }
}

static void sd_real_path(char* out, size_t out_size, const char* path) {
    if(path == NULL || path[0] == '\0') {
        snprintf(out, out_size, "%s", WASM_SD_ROOT);
    } else if(path[0] == '/') {
        snprintf(out, out_size, "%s%s", WASM_SD_ROOT, path);
    } else {
        snprintf(out, out_size, "%s/%s", WASM_SD_ROOT, path);
    }
}

static bool sd_is_root(const char* path) {
    return path == NULL || path[0] == '\0' || strcmp(path, "/") == 0;
}

static void sd_set_error(File* file, int error) {
    file->internal_error_id = error;
    file->error_id = sd_errno_to_fs_error(error);
}

/******************* card state *******************/

static uint64_t sd_count_bytes(const char* real_path) {
    uint64_t total = 0;
    DIR* dir = opendir(real_path);
    if(!dir) return 0;
    struct dirent* entry;
    char child[512];
    while((entry = readdir(dir)) != NULL) {
        if(strcmp(entry->d_name, ".") == 0 || strcmp(entry->d_name, "..") == 0) continue;
        snprintf(child, sizeof(child), "%s/%s", real_path, entry->d_name);
        struct stat st;
        if(stat(child, &st) != 0) continue;
        if(S_ISDIR(st.st_mode)) {
            total += sd_count_bytes(child);
        } else {
            total += (uint64_t)st.st_size;
        }
    }
    closedir(dir);
    return total;
}

FS_Error sd_mount_card(StorageData* storage, bool notify) {
    struct stat st;
    if(stat(WASM_SD_ROOT, &st) != 0) {
        mkdir(WASM_SD_ROOT, 0777);
    }

    storage->status = StorageStatusOK;
    storage_data_timestamp(storage);
    FURI_LOG_I(TAG, "card mounted");

    if(notify) {
        NotificationApp* notification = furi_record_open(RECORD_NOTIFICATION);
        sd_notify_success(notification);
        furi_record_close(RECORD_NOTIFICATION);
    }
    return FSE_OK;
}

FS_Error sd_unmount_card(StorageData* storage) {
    storage->status = StorageStatusNotReady;
    return FSE_OK;
}

FS_Error sd_format_card(StorageData* storage) {
    /* formatting the fake card is allowed, it only lives in this browser tab */
    UNUSED(storage);
    return FSE_NOT_IMPLEMENTED;
}

FS_Error sd_card_info(StorageData* storage, SDInfo* sd_info) {
    SdData* sd_data = storage->data;
    memset(sd_info, 0, sizeof(SDInfo));

    sd_data->bytes_used = sd_count_bytes(WASM_SD_ROOT);
    uint64_t free_bytes = sd_data->bytes_used < WASM_SD_TOTAL_BYTES ?
                              WASM_SD_TOTAL_BYTES - sd_data->bytes_used :
                              0;

    sd_info->fs_type = FST_FAT32;
    sd_info->kb_total = (uint32_t)(WASM_SD_TOTAL_BYTES / 1024);
    sd_info->kb_free = (uint32_t)(free_bytes / 1024);
    sd_info->cluster_size = 64;
    sd_info->sector_size = 512;
    snprintf(sd_info->label, sizeof(sd_info->label), "%s", WASM_SD_LABEL);

    FuriHalSdInfo info;
    if(furi_hal_sd_info(&info) == FuriStatusOk) {
        sd_info->manufacturer_id = info.manufacturer_id;
        memcpy(sd_info->oem_id, info.oem_id, sizeof(info.oem_id));
        memcpy(sd_info->product_name, info.product_name, sizeof(info.product_name));
        sd_info->product_revision_major = info.product_revision_major;
        sd_info->product_revision_minor = info.product_revision_minor;
        sd_info->product_serial_number = info.product_serial_number;
        sd_info->manufacturing_year = info.manufacturing_year;
        sd_info->manufacturing_month = info.manufacturing_month;
    }
    return FSE_OK;
}

static void storage_ext_tick_internal(StorageData* storage, bool notify) {
    SdData* sd_data = storage->data;
    if(sd_data->needs_mount) {
        if(furi_hal_sd_is_present()) {
            sd_data->needs_mount = false;
            sd_mount_card(storage, notify);
        }
    } else if(!furi_hal_sd_is_present()) {
        sd_data->needs_mount = true;
        sd_unmount_card(storage);
        if(notify) {
            NotificationApp* notification = furi_record_open(RECORD_NOTIFICATION);
            sd_notify_eject(notification);
            furi_record_close(RECORD_NOTIFICATION);
        }
    }
}

static void storage_ext_tick(StorageData* storage) {
    storage_ext_tick_internal(storage, true);
}

/******************* files *******************/

static bool storage_ext_file_open(
    void* ctx,
    File* file,
    const char* path,
    FS_AccessMode access_mode,
    FS_OpenMode open_mode) {
    StorageData* storage = ctx;
    char real_path[512];
    sd_real_path(real_path, sizeof(real_path), path);

    int flags = 0;
    if((access_mode & FSAM_READ) && (access_mode & FSAM_WRITE)) {
        flags = O_RDWR;
    } else if(access_mode & FSAM_WRITE) {
        flags = O_WRONLY;
    } else {
        flags = O_RDONLY;
    }
    if(open_mode & (FSOM_OPEN_ALWAYS | FSOM_OPEN_APPEND)) flags |= O_CREAT;
    if(open_mode & FSOM_CREATE_NEW) flags |= O_CREAT | O_EXCL;
    if(open_mode & FSOM_CREATE_ALWAYS) flags |= O_CREAT | O_TRUNC;

    SdFile* file_data = malloc(sizeof(SdFile));
    file_data->fd = -1;
    storage_set_storage_file_data(file, file_data, storage);

    struct stat st;
    if(stat(real_path, &st) == 0 && S_ISDIR(st.st_mode)) {
        sd_set_error(file, ENOENT);
        return false;
    }

    file_data->fd = open(real_path, flags, 0666);
    if(file_data->fd < 0) {
        sd_set_error(file, errno);
        return false;
    }
    if(open_mode & FSOM_OPEN_APPEND) {
        lseek(file_data->fd, 0, SEEK_END);
    }
    sd_set_error(file, 0);
    return true;
}

static bool storage_ext_file_close(void* ctx, File* file) {
    StorageData* storage = ctx;
    SdFile* file_data = storage_get_storage_file_data(file, storage);
    int error = 0;
    if(file_data) {
        if(file_data->fd >= 0 && close(file_data->fd) != 0) error = errno;
        free(file_data);
    }
    storage_set_storage_file_data(file, NULL, storage);
    sd_set_error(file, error);
    return file->error_id == FSE_OK;
}

static uint16_t storage_ext_file_read(void* ctx, File* file, void* buff, uint16_t bytes_to_read) {
    StorageData* storage = ctx;
    SdFile* file_data = storage_get_storage_file_data(file, storage);
    ssize_t result = read(file_data->fd, buff, bytes_to_read);
    if(result < 0) {
        sd_set_error(file, errno);
        return 0;
    }
    sd_set_error(file, 0);
    return (uint16_t)result;
}

static uint16_t
    storage_ext_file_write(void* ctx, File* file, const void* buff, uint16_t bytes_to_write) {
    StorageData* storage = ctx;
    SdFile* file_data = storage_get_storage_file_data(file, storage);
    ssize_t result = write(file_data->fd, buff, bytes_to_write);
    if(result < 0) {
        sd_set_error(file, errno);
        return 0;
    }
    sd_set_error(file, 0);
    return (uint16_t)result;
}

static bool storage_ext_file_seek(void* ctx, File* file, uint32_t offset, bool from_start) {
    StorageData* storage = ctx;
    SdFile* file_data = storage_get_storage_file_data(file, storage);
    off_t result = lseek(file_data->fd, (off_t)offset, from_start ? SEEK_SET : SEEK_CUR);
    sd_set_error(file, result < 0 ? errno : 0);
    return file->error_id == FSE_OK;
}

static uint64_t storage_ext_file_tell(void* ctx, File* file) {
    StorageData* storage = ctx;
    SdFile* file_data = storage_get_storage_file_data(file, storage);
    off_t position = lseek(file_data->fd, 0, SEEK_CUR);
    sd_set_error(file, 0);
    return position < 0 ? 0 : (uint64_t)position;
}

static bool storage_ext_file_truncate(void* ctx, File* file) {
    StorageData* storage = ctx;
    SdFile* file_data = storage_get_storage_file_data(file, storage);
    off_t position = lseek(file_data->fd, 0, SEEK_CUR);
    int result = ftruncate(file_data->fd, position);
    sd_set_error(file, result != 0 ? errno : 0);
    return file->error_id == FSE_OK;
}

static bool storage_ext_file_sync(void* ctx, File* file) {
    UNUSED(ctx);
    sd_set_error(file, 0);
    return true;
}

static uint64_t storage_ext_file_size(void* ctx, File* file) {
    StorageData* storage = ctx;
    SdFile* file_data = storage_get_storage_file_data(file, storage);
    struct stat st;
    if(fstat(file_data->fd, &st) != 0) {
        sd_set_error(file, errno);
        return 0;
    }
    sd_set_error(file, 0);
    return (uint64_t)st.st_size;
}

static bool storage_ext_file_eof(void* ctx, File* file) {
    StorageData* storage = ctx;
    SdFile* file_data = storage_get_storage_file_data(file, storage);
    struct stat st;
    off_t position = lseek(file_data->fd, 0, SEEK_CUR);
    bool eof = true;
    if(fstat(file_data->fd, &st) == 0 && position >= 0) {
        eof = position >= st.st_size;
    }
    file->internal_error_id = 0;
    file->error_id = FSE_OK;
    return eof;
}

/******************* directories *******************/

static bool storage_ext_dir_open(void* ctx, File* file, const char* path) {
    StorageData* storage = ctx;
    char real_path[512];
    sd_real_path(real_path, sizeof(real_path), path);

    SdDir* dir_data = malloc(sizeof(SdDir));
    storage_set_storage_file_data(file, dir_data, storage);
    dir_data->dir = opendir(real_path);
    sd_set_error(file, dir_data->dir ? 0 : errno);
    return file->error_id == FSE_OK;
}

static bool storage_ext_dir_close(void* ctx, File* file) {
    StorageData* storage = ctx;
    SdDir* dir_data = storage_get_storage_file_data(file, storage);
    int error = 0;
    if(dir_data) {
        if(dir_data->dir && closedir(dir_data->dir) != 0) error = errno;
        free(dir_data);
    }
    sd_set_error(file, error);
    return file->error_id == FSE_OK;
}

static bool storage_ext_dir_read(
    void* ctx,
    File* file,
    FileInfo* fileinfo,
    char* name,
    uint16_t name_length) {
    StorageData* storage = ctx;
    SdDir* dir_data = storage_get_storage_file_data(file, storage);

    struct dirent* entry = NULL;
    while(dir_data->dir && (entry = readdir(dir_data->dir)) != NULL) {
        if(strcmp(entry->d_name, ".") != 0 && strcmp(entry->d_name, "..") != 0) break;
    }

    if(entry == NULL) {
        if(fileinfo) memset(fileinfo, 0, sizeof(FileInfo));
        if(name && name_length) name[0] = '\0';
        file->internal_error_id = 0;
        file->error_id = FSE_NOT_EXIST;
        return false;
    }

    if(fileinfo) {
        fileinfo->flags = 0;
        fileinfo->size = 0;
        long position = telldir(dir_data->dir);
        UNUSED(position);
        struct stat st;
        int dir_fd = dirfd(dir_data->dir);
        if(dir_fd >= 0 && fstatat(dir_fd, entry->d_name, &st, 0) == 0) {
            if(S_ISDIR(st.st_mode)) {
                fileinfo->flags |= FSF_DIRECTORY;
            } else {
                fileinfo->size = (uint64_t)st.st_size;
            }
        } else if(entry->d_type == DT_DIR) {
            fileinfo->flags |= FSF_DIRECTORY;
        }
    }

    if(name) snprintf(name, name_length, "%s", entry->d_name);

    sd_set_error(file, 0);
    return true;
}

static bool storage_ext_dir_rewind(void* ctx, File* file) {
    StorageData* storage = ctx;
    SdDir* dir_data = storage_get_storage_file_data(file, storage);
    if(dir_data->dir) rewinddir(dir_data->dir);
    sd_set_error(file, 0);
    return true;
}

/******************* common *******************/

static FS_Error storage_ext_common_stat(void* ctx, const char* path, FileInfo* fileinfo) {
    UNUSED(ctx);
    if(sd_is_root(path)) {
        /* fatfs can't stat the volume root either */
        if(fileinfo) memset(fileinfo, 0, sizeof(FileInfo));
        return FSE_INVALID_NAME;
    }

    char real_path[512];
    sd_real_path(real_path, sizeof(real_path), path);
    struct stat st;
    if(stat(real_path, &st) != 0) {
        if(fileinfo) memset(fileinfo, 0, sizeof(FileInfo));
        return sd_errno_to_fs_error(errno);
    }
    if(fileinfo) {
        fileinfo->flags = S_ISDIR(st.st_mode) ? FSF_DIRECTORY : 0;
        fileinfo->size = S_ISDIR(st.st_mode) ? 0 : (uint64_t)st.st_size;
    }
    return FSE_OK;
}

static FS_Error storage_ext_common_remove(void* ctx, const char* path) {
    UNUSED(ctx);
    char real_path[512];
    sd_real_path(real_path, sizeof(real_path), path);
    struct stat st;
    if(stat(real_path, &st) != 0) return sd_errno_to_fs_error(errno);
    int result = S_ISDIR(st.st_mode) ? rmdir(real_path) : unlink(real_path);
    return result == 0 ? FSE_OK : sd_errno_to_fs_error(errno);
}

static FS_Error storage_ext_common_mkdir(void* ctx, const char* path) {
    UNUSED(ctx);
    char real_path[512];
    sd_real_path(real_path, sizeof(real_path), path);
    return mkdir(real_path, 0777) == 0 ? FSE_OK : sd_errno_to_fs_error(errno);
}

static FS_Error storage_ext_common_fs_info(
    void* ctx,
    const char* fs_path,
    uint64_t* total_space,
    uint64_t* free_space) {
    UNUSED(fs_path);
    StorageData* storage = ctx;
    SdData* sd_data = storage->data;
    sd_data->bytes_used = sd_count_bytes(WASM_SD_ROOT);
    if(total_space) *total_space = WASM_SD_TOTAL_BYTES;
    if(free_space) {
        *free_space = sd_data->bytes_used < WASM_SD_TOTAL_BYTES ?
                          WASM_SD_TOTAL_BYTES - sd_data->bytes_used :
                          0;
    }
    return FSE_OK;
}

static bool storage_ext_common_equivalent_path(const char* path1, const char* path2) {
    return strcasecmp(path1, path2) == 0;
}

static const FS_Api fs_api = {
    .file =
        {
            .open = storage_ext_file_open,
            .close = storage_ext_file_close,
            .read = storage_ext_file_read,
            .write = storage_ext_file_write,
            .seek = storage_ext_file_seek,
            .tell = storage_ext_file_tell,
            .truncate = storage_ext_file_truncate,
            .size = storage_ext_file_size,
            .sync = storage_ext_file_sync,
            .eof = storage_ext_file_eof,
        },
    .dir =
        {
            .open = storage_ext_dir_open,
            .close = storage_ext_dir_close,
            .read = storage_ext_dir_read,
            .rewind = storage_ext_dir_rewind,
        },
    .common =
        {
            .stat = storage_ext_common_stat,
            .mkdir = storage_ext_common_mkdir,
            .remove = storage_ext_common_remove,
            .fs_info = storage_ext_common_fs_info,
            .equivalent_path = storage_ext_common_equivalent_path,
        },
};

void storage_ext_init(StorageData* storage) {
    SdData* sd_data = malloc(sizeof(SdData));
    sd_data->needs_mount = true;

    storage->data = sd_data;
    storage->api.tick = storage_ext_tick;
    storage->fs_api = &fs_api;

    furi_hal_sd_presence_init();

    // like the device: no notification on first mount, the notification service is still starting
    storage_ext_tick_internal(storage, false);
}
