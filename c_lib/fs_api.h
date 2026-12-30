#ifndef FS_API_H
#define FS_API_H

#define MAX_FILES 128
#define NAME_SIZE 32
#define DATA_SIZE 1024

#define TOTAL_BLOCKS 2048
#define BLOCK_SIZE 512

#define FREE_BLOCK 0x0000
#define END_BLOCK  0xFFFF
#define RESERVED_BLOCK 0xFFFE

#include <stddef.h>
#include <stdint.h>

typedef enum {
    DIRECTORY,
    FILE
} FileType;

typedef struct {
    char name[NAME_SIZE];
    uint64_t size;
    uint32_t first_block;
    uint32_t used;
    uint32_t type;
    int32_t parent;
    uint8_t reserved[8];
} File;

typedef struct {
    uint32_t magic;
    uint32_t version;
    uint32_t block_size;
    uint32_t total_blocks;
    uint32_t max_files;
    uint32_t fat_start;
    uint32_t metadata_start;
    uint32_t data_start;
} Superblock;

typedef struct {
    const char *name;
    const char *text;
} fs_write_request;

typedef struct {
    const char *name;
    int type;
    int parent;
} fs_create_request;

typedef struct {
    const char *name;
    int cwd;
} fs_cd_request;

#endif
