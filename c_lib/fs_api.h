#ifndef FS_API_H
#define FS_API_H

#define MAX_FILES 16
#define NAME_SIZE 32
#define DATA_SIZE 512

#include <stddef.h>

typedef enum {
    DIRECTORY,
    FILE
} FileType;

typedef struct {
    char name[NAME_SIZE];
    char data[DATA_SIZE];
    size_t size;
    int used;
    FileType type;
    uint32_t child_count;
    int children[MAX_FILES];
    int parent;
} File;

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
