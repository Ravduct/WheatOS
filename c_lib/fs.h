#ifndef FS_H
#define FS_H

#include <stddef.h>
#include "ata.h"
#include "fs_api.h"
#include "print.h"
#include "heap.h"

#define FS_MAGIC 0x57484541
#define FS_SECTORS ((sizeof(files) + 511) / 512)
#define sector_needed(bytes) (((bytes) + BLOCK_SIZE - 1) / BLOCK_SIZE)

// The main file table, stored in memory and on disk. This only locate in kernel memory, and is not directly accessible by user programs. User programs can access files through syscalls.
static File files[MAX_FILES];
static uint16_t *fat;
static Superblock superblock;

#define FAT_START 1
#define FAT_SECTORS sector_needed(sizeof(fat))

#define METADATA_START (FAT_START + FAT_SECTORS)
#define METADATA_SECTORS sector_needed(sizeof(files))

#define DATA_START (METADATA_START + METADATA_SECTORS)

int init_superblock() {
    superblock.total_blocks = ata_get_sector_count();
    if (superblock.total_blocks == 0 || superblock.total_blocks > TOTAL_BLOCKS) return -1;
    
    uint32_t fat_sectors = sector_needed(superblock.total_blocks * sizeof(uint16_t));

    superblock.magic = FS_MAGIC;
    superblock.version = 1;
    superblock.block_size = BLOCK_SIZE;
    superblock.max_files = MAX_FILES;
    superblock.fat_start = FAT_START;
    superblock.metadata_start = superblock.fat_start + fat_sectors;
    superblock.data_start = superblock.metadata_start + METADATA_SECTORS;

    if (superblock.data_start >= superblock.total_blocks) return -1;

    fat = kmalloc(superblock.total_blocks * sizeof(uint16_t));

    if (fat == NULL) return -1;

    return 0;
}

// Helper function to compare two strings for equality
static int same_name(const char *a, const char *b) {
    while (*a && *b && *a == *b) {
        a++;
        b++;
    }
    return *a == *b;
}

void fat_init() {
    for (uint32_t i = 0; i < superblock.total_blocks; i++) {
        if (i < superblock.data_start) fat[i] = RESERVED_BLOCK;
        else fat[i] = FREE_BLOCK;
    }
}

uint16_t fat_alloc() {
    for (uint16_t i = superblock.data_start; i < superblock.total_blocks; i++) {
        if (fat[i] == FREE_BLOCK) {
            fat[i] = END_BLOCK;
            return i;
        }
    }
    return END_BLOCK;
}

void fat_free_chain(uint16_t block) {
    while (block >= superblock.data_start && block < superblock.total_blocks) {
        uint16_t next_block = fat[block];
        fat[block] = FREE_BLOCK;
        block = next_block;
    }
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

int fs_write_sectors(uint32_t start, const void *data, size_t size) {
    uint8_t buf[BLOCK_SIZE];
    const uint8_t *scr = data;

    size_t sectors = sector_needed(size);

    if (start >= superblock.total_blocks || sectors > superblock.total_blocks - start) return -1;

    for (size_t s = 0; s < sectors; s++) {
        size_t offset = s * BLOCK_SIZE;
        size_t n = size - offset;

        if (n > BLOCK_SIZE) n = BLOCK_SIZE;

        for (size_t i = 0; i < BLOCK_SIZE; i++) buf[i] = (i < n) ? scr[offset + i] : 0;

        if (ata_write_sector(start + s, buf) != 0) return -1;
    }
    return 0;
}

int fs_read_sectors(uint32_t start, void *data, size_t size) {
    uint8_t buf[BLOCK_SIZE];
    uint8_t *scr = data;

    size_t sectors = sector_needed(size);

    if (start >= superblock.total_blocks || sectors > superblock.total_blocks - start) return -1;

    for (size_t s = 0; s < sectors; s++) {
        size_t offset = s * BLOCK_SIZE;
        
        size_t n = size - offset;

        if (n > BLOCK_SIZE) n = BLOCK_SIZE;

        if (ata_read_sector(start + s, buf) != 0) return -1;

        for (size_t i = 0; i < n; i++) scr[offset + i] = buf[i];
    }
    return 0;
}

int fs_save(void) {
    if (fs_write_sectors(0, &superblock, sizeof(superblock)) != 0) return -1;
    if (fs_write_sectors(superblock.fat_start, fat, superblock.total_blocks * sizeof(fat[0])) != 0) return -1;
    if (fs_write_sectors(superblock.metadata_start, files, superblock.max_files * sizeof(files[0])) != 0) return -1;
    return 0;
}

int fs_format() {
    if (init_superblock() != 0) return -1;
    fat_init();

    for (int i = 0; i < superblock.max_files; i++) files[i] = (File){0};
    
    files[0] = (File){
        .name = "root",
        .used = 1,
        .type = DIRECTORY,
        .parent = -1,
        .first_block = END_BLOCK
    };
    return fs_save();
}

int fs_load() {
    uint8_t buf[BLOCK_SIZE];
    if (ata_read_sector(0, buf) != 0) return -1;
    uint8_t *dst = (uint8_t *)&superblock; // address of superblock
    for (size_t i = 0; i < sizeof(superblock); i++) {
        dst[i] = buf[i];
    }

    uint32_t fat_sectors = sector_needed(superblock.total_blocks * sizeof(fat[0]));
    uint32_t metadata_sectors = sector_needed(superblock.max_files * sizeof(files[0]));

    if (superblock.magic != FS_MAGIC) return -1;
    if (superblock.version != 1) return -1;
    if (superblock.block_size != BLOCK_SIZE) return -1;
    if (superblock.total_blocks == 0 || superblock.total_blocks > TOTAL_BLOCKS || superblock.total_blocks > ata_get_sector_count()) return -1;
    if (superblock.max_files == 0 || superblock.max_files > MAX_FILES) return -1;

    if (superblock.fat_start != 1) return -1;

    if (superblock.metadata_start != superblock.fat_start + fat_sectors) return -1;

    if (superblock.data_start != superblock.metadata_start + metadata_sectors) return -1;

    if (superblock.data_start >= superblock.total_blocks) return -1;

    fat = kmalloc(superblock.total_blocks * sizeof(fat[0]));
    if (fat == NULL) return -1;

    if (fs_read_sectors(superblock.fat_start, fat, superblock.total_blocks * sizeof(fat[0])) != 0) {
        kfree(fat);
        fat = NULL;
        return -1;
    }
    if (fs_read_sectors(superblock.metadata_start, files, superblock.max_files * sizeof(files[0])) != 0) {
        kfree(fat);
        fat = NULL;
        return -1;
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
