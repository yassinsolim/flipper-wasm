/*
 * sd card backend for the webassembly build.
 *
 * replaces applications/services/storage/storages/storage_ext.c: instead of fatfs
 * on an spi sd card, "/ext" is a directory in the emscripten virtual filesystem
 * (WASM_SD_ROOT). javascript fills it before boot and can persist it afterwards.
 * fatfs behaviour the firmware relies on is kept: no "." entries, the root can't
 * be stat'ed, directories can't be opened as files, names fatfs refuses (".."
 * included, so nothing outside the card is reachable) are invalid here too.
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
#include <storage/storage_internal_dirname_i.h>

#define TAG "StorageExt"

#ifndef WASM_SD_ROOT
#define WASM_SD_ROOT "/sd"
#endif

#define WASM_SD_INTERNAL_DIR WASM_SD_ROOT "/" STORAGE_INTERNAL_DIR_NAME

/* longest path in the virtual filesystem and longest name in a directory */
#define SD_PATH_SIZE 512
#define SD_NAME_MAX  255

/* what the card pretends to be */
#define WASM_SD_TOTAL_BYTES (8ULL * 1024 * 1024 * 1024)
#define WASM_SD_LABEL       "Flipper SD"

typedef struct {
    bool needs_mount;
    uint64_t bytes_used;
} SdData;

typedef struct {
    int fd;
    FS_AccessMode access_mode;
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
    case EILSEQ:
        return FSE_INVALID_NAME;
    default:
        return FSE_INTERNAL;
    }
}

/* the rules of create_name() in fatfs. it has no "." and ".." entries: a name of
 * only dots and spaces is trimmed to nothing and refused */
static bool sd_name_is_valid(const char* name, size_t length) {
    if(length > SD_NAME_MAX) return false;
    bool blank = true;
    for(size_t i = 0; i < length; i++) {
        if(strchr("\"*:<>?|\x7F", name[i])) return false;
        if(name[i] != '.' && name[i] != ' ') blank = false;
    }
    return !blank;
}

/* returns 0 or an errno. a path that doesn't fit is an error, a shortened one
 * would name another file */
static int sd_real_path(char* out, size_t out_size, const char* path) {
    if(path == NULL) path = "";
    for(const char* name = path; *name != '\0';) {
        size_t length = strcspn(name, "/");
        if(length > 0 && !sd_name_is_valid(name, length)) return EILSEQ;
        name += length;
        if(*name == '/') name++;
    }

    const char* separator = (path[0] == '\0' || path[0] == '/') ? "" : "/";
    int length = snprintf(out, out_size, "%s%s%s", WASM_SD_ROOT, separator, path);
    return length >= 0 && (size_t)length < out_size ? 0 : ENAMETOOLONG;
}

static bool sd_is_root(const char* path) {
    return path == NULL || path[strspn(path, "/")] == '\0';
}

static void sd_set_error(File* file, int error) {
    file->internal_error_id = error;
    file->error_id = sd_errno_to_fs_error(error);
}

/******************* card state *******************/

typedef struct SdTreeDir {
    struct SdTreeDir* next;
    FuriString* path;
} SdTreeDir;

static void sd_tree_push(SdTreeDir** list, FuriString* path) {
    SdTreeDir* item = malloc(sizeof(SdTreeDir));
    item->path = path;
    item->next = *list;
    *list = item;
}

/* adds up the file sizes below a directory and optionally deletes all of it.
 * the directories are kept in lists, recursion would overflow the stack of the
 * storage service on a deep tree */
static uint64_t sd_walk_tree(const char* root, bool remove) {
    uint64_t total = 0;
    SdTreeDir* pending = NULL;
    SdTreeDir* visited = NULL;
    FuriString* child = furi_string_alloc();
    sd_tree_push(&pending, furi_string_alloc_set(root));

    while(pending) {
        SdTreeDir* current = pending;
        pending = current->next;
        current->next = visited;
        visited = current;

        DIR* dir = opendir(furi_string_get_cstr(current->path));
        if(!dir) continue;
        struct dirent* entry;
        while((entry = readdir(dir)) != NULL) {
            if(strcmp(entry->d_name, ".") == 0 || strcmp(entry->d_name, "..") == 0) continue;
            furi_string_printf(
                child, "%s/%s", furi_string_get_cstr(current->path), entry->d_name);
            struct stat st;
            if(stat(furi_string_get_cstr(child), &st) != 0) continue;
            if(S_ISDIR(st.st_mode)) {
                sd_tree_push(&pending, furi_string_alloc_set(child));
            } else {
                total += (uint64_t)st.st_size;
                if(remove) unlink(furi_string_get_cstr(child));
            }
        }
        closedir(dir);
    }

    /* the last visited comes first, so children go before their parents */
    while(visited) {
        SdTreeDir* current = visited;
        visited = current->next;
        if(remove) rmdir(furi_string_get_cstr(current->path));
        furi_string_free(current->path);
        free(current);
    }
    furi_string_free(child);
    return total;
}

static uint64_t sd_count_bytes(void) {
    return sd_walk_tree(WASM_SD_ROOT, false);
}

FS_Error sd_mount_card(StorageData* storage, bool notify) {
    struct stat st;
    if(stat(WASM_SD_ROOT, &st) != 0) {
        mkdir(WASM_SD_ROOT, 0777);
    }

    storage->status = StorageStatusOK;
    storage_data_timestamp(storage);
    FURI_LOG_I(TAG, "card mounted");

    /* the second half of a factory reset, the first one set the flag and rebooted */
    if(furi_hal_rtc_is_flag_set(FuriHalRtcFlagStorageFormatInternal)) {
        FURI_LOG_I(TAG, "deleting internal storage directory");
        sd_walk_tree(WASM_SD_INTERNAL_DIR, true);
    }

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
    /* not supported: the card is filled by the page, which can also reset it */
    UNUSED(storage);
    return FSE_NOT_IMPLEMENTED;
}

FS_Error sd_card_info(StorageData* storage, SDInfo* sd_info) {
    SdData* sd_data = storage->data;
    memset(sd_info, 0, sizeof(SDInfo));

    sd_data->bytes_used = sd_count_bytes();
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
    char real_path[SD_PATH_SIZE];
    int path_error = sd_real_path(real_path, sizeof(real_path), path);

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
    file_data->access_mode = access_mode;
    storage_set_storage_file_data(file, file_data, storage);

    if(path_error == 0 && sd_is_root(path)) path_error = EILSEQ;
    if(path_error != 0) {
        sd_set_error(file, path_error);
        return false;
    }

    struct stat st;
    if(stat(real_path, &st) == 0 && S_ISDIR(st.st_mode)) {
        /* fatfs: "no file" when opening, "denied" when it would have to create one */
        sd_set_error(file, (flags & O_CREAT) ? EISDIR : ENOENT);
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

/* posix has one error for a closed file and a missing access right, fatfs has two */
static int sd_check_access(const SdFile* file_data, FS_AccessMode needed) {
    if(file_data->fd < 0) return EBADF;
    return (file_data->access_mode & needed) ? 0 : EACCES;
}

static uint16_t storage_ext_file_read(void* ctx, File* file, void* buff, uint16_t bytes_to_read) {
    StorageData* storage = ctx;
    SdFile* file_data = storage_get_storage_file_data(file, storage);
    int access_error = sd_check_access(file_data, FSAM_READ);
    if(access_error != 0) {
        sd_set_error(file, access_error);
        return 0;
    }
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
    int access_error = sd_check_access(file_data, FSAM_WRITE);
    if(access_error != 0) {
        sd_set_error(file, access_error);
        return 0;
    }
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
    off_t target = offset;
    if(!from_start) target += lseek(file_data->fd, 0, SEEK_CUR);
    /* fatfs stops at the end of a file that is only open for reading */
    struct stat st;
    if(!(file_data->access_mode & FSAM_WRITE) && fstat(file_data->fd, &st) == 0 &&
       target > st.st_size) {
        target = st.st_size;
    }
    off_t result = lseek(file_data->fd, target, SEEK_SET);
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
    int access_error = sd_check_access(file_data, FSAM_WRITE);
    if(access_error != 0) {
        sd_set_error(file, access_error);
        return false;
    }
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
    char real_path[SD_PATH_SIZE];
    int error = sd_real_path(real_path, sizeof(real_path), path);

    SdDir* dir_data = malloc(sizeof(SdDir));
    storage_set_storage_file_data(file, dir_data, storage);
    dir_data->dir = error == 0 ? opendir(real_path) : NULL;
    if(error == 0 && dir_data->dir == NULL) error = errno;
    sd_set_error(file, error);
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

    char real_path[SD_PATH_SIZE];
    int error = sd_real_path(real_path, sizeof(real_path), path);
    struct stat st;
    if(error == 0 && stat(real_path, &st) != 0) error = errno;
    if(error != 0) {
        if(fileinfo) memset(fileinfo, 0, sizeof(FileInfo));
        return sd_errno_to_fs_error(error);
    }
    if(fileinfo) {
        fileinfo->flags = S_ISDIR(st.st_mode) ? FSF_DIRECTORY : 0;
        fileinfo->size = S_ISDIR(st.st_mode) ? 0 : (uint64_t)st.st_size;
    }
    return FSE_OK;
}

static FS_Error storage_ext_common_remove(void* ctx, const char* path) {
    UNUSED(ctx);
    /* the card itself can't be removed */
    if(sd_is_root(path)) return FSE_INVALID_NAME;

    char real_path[SD_PATH_SIZE];
    int error = sd_real_path(real_path, sizeof(real_path), path);
    if(error != 0) return sd_errno_to_fs_error(error);
    struct stat st;
    if(stat(real_path, &st) != 0) return sd_errno_to_fs_error(errno);
    int result = S_ISDIR(st.st_mode) ? rmdir(real_path) : unlink(real_path);
    return result == 0 ? FSE_OK : sd_errno_to_fs_error(errno);
}

static FS_Error storage_ext_common_mkdir(void* ctx, const char* path) {
    UNUSED(ctx);
    char real_path[SD_PATH_SIZE];
    int error = sd_real_path(real_path, sizeof(real_path), path);
    if(error == 0 && mkdir(real_path, 0777) != 0) error = errno;
    return sd_errno_to_fs_error(error);
}

static FS_Error storage_ext_common_fs_info(
    void* ctx,
    const char* fs_path,
    uint64_t* total_space,
    uint64_t* free_space) {
    UNUSED(fs_path);
    StorageData* storage = ctx;
    SdData* sd_data = storage->data;
    sd_data->bytes_used = sd_count_bytes();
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

    /* one shot: a card inserted later keeps its internal directory */
    if(furi_hal_rtc_is_flag_set(FuriHalRtcFlagStorageFormatInternal)) {
        furi_hal_rtc_reset_flag(FuriHalRtcFlagStorageFormatInternal);
    }
}
