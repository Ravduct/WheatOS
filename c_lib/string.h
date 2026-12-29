#ifndef STRING_H
#define STRING_H

#include <stdint.h>

typedef struct {

} string;

unsigned int get_length(char *string) {
    uint32_t index = 0;
    while (string[index] != '\0') {
        index++;
    }
    return index;
}

void copy_string(char *to, char *from) {
    uint32_t index = 0;
    for (int i = 0; from[i] != '\0'; i++) {
        to[i] = from[i];
        index++;
    }
    to[index] = '\0';
}

#endif