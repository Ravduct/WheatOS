#ifndef FS_H
#define FS_H

#include <stddef.h>
#include "ata.h"
#include "fs_api.h"
#include "print.h"

#define FS_MAGIC 0x57484541
#define FS_SECTORS ((sizeof(files) + 511) / 512)

// The main file table, stored in memory and on disk. This only locate in kernel memory, and is not directly accessible by user programs. User programs can access files through syscalls.
static File files[MAX_FILES];

static uint16_t fat[TOTAL_BLOCKS];
static Superblock superblock = {
    .magic = FS_MAGIC,
    .version = 1,
    .block_size = 512,
    .total_blocks = TOTAL_BLOCKS,
    .max_files = MAX_FILES,
    .fat_start = 1,
    .metadata_start = 9,
    .data_start = MAX_FILES/8 // need update
};

// Helper function to compare two strings for equality
static int same_name(const char *a, const char *b) {
    while (*a && *b && *a == *b) {
        a++;
        b++;
    }
    return *a == *b;
}

File *fs_find(const char *name) {
    if (name == NULL) return NULL;
    // add the parent later

    for (size_t i = 0; i < MAX_FILES; i++) {
        if (files[i].used && same_name(files[i].name, name)) {
            return &files[i];
        }
    }
    return NULL;
}

File *fs_create(const char *name, FileType type, int parent) {
    if (name == NULL ||
        name[0] == '\0' ||
        fs_find(name) != NULL ||
        parent < 0 ||
        parent >= MAX_FILES ||
        !files[parent].used ||
        files[parent].type != DIRECTORY) return NULL;

    size_t length = 0;
    while (name[length] != '\0') {
        if (length >= NAME_SIZE - 1) return NULL;
        length++;
    }

    for (size_t i = 0; i < MAX_FILES; i++) {
        if (!files[i].used) {
            for (size_t j = 0; j <= length; j++) {
                files[i].name[j] = name[j];
            }
            files[i].data[0] = '\0';
            files[i].size = 0;
            files[i].used = 1;
            files[i].type = type;
            files[i].parent = parent;
            files[parent].children[files[parent].child_count++] = i;
            return &files[i];
        }
    }

    return NULL; // Table is full.
}

int fs_write(File *file, const char *data, size_t size) {
    if (file == NULL || data == NULL || size >= DATA_SIZE) {
        return -1; // Invalid parameters
    }

    for (size_t i = 0; i < size; i++) {
        file->data[i] = data[i];
    }
    file->data[size] = '\0';
    file->size = size;
    return 0; // Success
}

int fs_remove(const char *name) {
    File *file = fs_find(name);
    if (file == NULL || file == &files[0]) return -1;
    File *parent = &files[file->parent];

    // delete the file from their parent
    for (size_t i = 0; i < parent->child_count; i++) {
        if (parent->children[i] == (file - files)) {
            for (size_t j = i; j < parent->child_count - 1; j++) {
                parent->children[j] = parent->children[j + 1];
            }
            parent->child_count--;
            break;
        }
    }

    // delete the children inside the directory (if it is)
    if (file->type == DIRECTORY) {
        while (file->child_count > 0) {
            fs_remove(files[file->children[0]].name);
        }
    }

    file->name[0] = '\0';
    file->data[0] = '\0';
    file->size = 0;
    file->used = 0;
    file->parent = -1;
    file->child_count = 0;
    return 0;
}

int fs_save(void) {
    uint8_t buf[512];

    for (int i = 0; i < 512; i++) buf[i] = 0;
    *(uint32_t *)buf = FS_MAGIC;
    if (ata_write_sector(0, buf) != 0) return -1;

    const uint8_t *src = (const uint8_t *)files;
    for (size_t s = 0; s < FS_SECTORS; s++) {
        size_t offset = s * 512;
        size_t n = sizeof(files) - offset;
        if (n > 512) n = 512;

        for (size_t i = 0; i < 512; i++) buf[i] = (i < n) ? src[offset + i] : 0;
        if (ata_write_sector(1 + s, buf) != 0) return -1;
    }
    return 0;
}

int fs_load(void) {
    uint8_t buf[512];

    if (ata_read_sector(0, buf) != 0) return -1;

    if (*(uint32_t *)buf != FS_MAGIC) {
        uint8_t *dst = (uint8_t *)files;
        for (size_t i = 0; i < sizeof(files); i++) dst[i] = 0;
        files[0].name[0] = 'r';
        files[0].name[1] = 'o';
        files[0].name[2] = 'o';
        files[0].name[3] = 't';
        files[0].name[4] = '\0';
        files[0].used = 1;
        files[0].type = DIRECTORY;
        files[0].parent = -1;
        return fs_save();      // blank disk: format it
    }

    uint8_t *dst = (uint8_t *)files;
    for (size_t s = 0; s < FS_SECTORS; s++) {
        size_t offset = s * 512;
        size_t n = sizeof(files) - offset;
        if (n > 512) n = 512;

        if (ata_read_sector(1 + s, buf) != 0) return -1;
        for (size_t i = 0; i < n; i++) dst[offset + i] = buf[i];
    }
    return 0;
}

// A function that print the path to the cwd (bug found here)
void fs_print_path_support(int cwd) {
    if (cwd != 0) {
	fs_print_path_support(files[cwd].parent);
    print("/");
    }
    print(files[cwd].name);
    return;
}

#endif // FS_H
