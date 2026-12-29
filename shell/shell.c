#include "../c_lib/user_syscall.h"
#include <stddef.h>
#include <stdint.h>
#include "functions.h"
#include "../c_lib/string.h"

typedef void (*command_func)(const char *args);

typedef struct {
    const char *name;
    command_func func;
} command_entry;

static int string_equals(const char *str1, const char *str2) {
    while (*str1 && *str2) {
        if (*str1 != *str2) {
            return 0;
        }
        str1++;
        str2++;
    }
    return *str1 == *str2;
}

static command_func find_command(const command_entry *command_list, size_t list_size, const char *input) {
    for (size_t i = 0; i < list_size; i++) {
        if (string_equals(input, command_list[i].name)) {
            return command_list[i].func;
        }
    }
    return NULL;

}

int cwd = 0; // Current working directory index, starting at root (index 0)
char command_history[64][80]; // Contain previous commands
uint32_t command_history_counter = 0; // Show how many commands are in the command_history

void shell() {
    const command_entry command_list[] = {
        {"help", help},
        {"exit", exit},
        {"ls", ls},
        {"touch", touch},
        {"cat", cat},
        {"write", write},
        {"rm", rm},
        {"echo", echo},
        {"mkdir", mkdir}, // Using touch for mkdir as well, with type DIRECTORY
        {"cd", cd}
    };

    sys_print("Welcome to WheatOS!\n");
    while (1) {
        sys_fs_print_cwd_path(cwd);
        sys_print("> ");
        char command[80];
        unsigned int cursor_position = 0;
        unsigned int length = 0;
        uint32_t command_history_pointer = 0;
        command[length] = '\0';

        while (1) {
            char c = sys_read();
            if (c == '\n' || c == '\r') {
                copy_string(command_history[0], command);
                if (length > 0) {
                    for (int i = 63; i > 0; i--) {
                        copy_string(command_history[i], command_history[i - 1]);
                    }
                    if (command_history_counter < 63) command_history_counter++;
                }
                sys_print("\n");
                command_history_pointer = 0;
                command[length] = '\0';
                break;
            }
            if (c == '\b' || c == 127) {
                if (cursor_position > 0) {
                    cursor_position--;
                    length--;
                    for (int i = cursor_position; i < length; i++) {
                        command[i] = command[i + 1];
                    }
                    sys_print("\b \b");
                    int left_shift = 0;
                    for (int i = cursor_position; i < length; i++) {
                        char echo[2] = {command[i], '\0'};
                        sys_print(echo);
                        left_shift++;
                    }
                    sys_print(" ");
                    for (left_shift; left_shift > -1; left_shift--) sys_move_cursor('L');
                }
                command[length] = '\0';
                continue;
            }
            if (c == (char)0x11) { // up arrow key
                if (!(command_history_pointer < command_history_counter)) continue;
                copy_string(command_history[command_history_pointer], command);
                for (int i = cursor_position; command[i] != '\0'; i++) sys_move_cursor('R');
                for (int i = 0; i < length; i++) {
                    sys_print("\b \b");
                }
                command_history_pointer++;
                copy_string(command, command_history[command_history_pointer]);
                length = get_length(command_history[command_history_pointer]);
                command[length] = '\0';
                cursor_position = length;
                sys_print(command);
                continue;
            }
            if (c == (char)0x12) { // down arrow key
                if (command_history_pointer == 0) continue;
                copy_string(command_history[command_history_pointer], command);
                for (int i = cursor_position; command[i] != '\0'; i++) sys_move_cursor('R');
                for (int i = 0; i < length; i++) sys_print("\b \b");
                command_history_pointer--;
                copy_string(command, command_history[command_history_pointer]);
                length = get_length(command);
                command[length] = '\0';
                cursor_position = length;
                sys_print(command);
                continue;
            }
            if (c == (char)0x13) { // left arrow key
                if (cursor_position > 0) {
                    sys_move_cursor('L');
                    cursor_position--;
                }
                continue;
            }
            if (c == (char)0x14) { // right arrow key
                if (cursor_position < length) {
                    sys_move_cursor('R');
                    cursor_position++;
                }
                continue;
            }
            if (length < sizeof(command) - 1) {
                for (int i = length; i > cursor_position; i--) command[i] = command[i - 1];
                length++;
                command[cursor_position] = c;
                int left_shift = 0;
                for (int i = cursor_position; i < length; i++) {
                    char echo[2] = {command[i], '\0'};
                    sys_print(echo);
                    left_shift++;
                }
                for (left_shift; left_shift > 1; left_shift--) sys_move_cursor('L');
                cursor_position++;
            }
            command[length] = '\0';
        }

        char *args = command;
        while (*args && *args != ' ') {
            args++;
        }

        if (*args == ' ') {
            *args++ = '\0';             // End the command name here.
            while (*args == ' ') args++; // Skip extra spaces before the argument.
        }

        command_func cmd = find_command(
            command_list,
            sizeof(command_list) / sizeof(command_list[0]),
            command
        );

        if (cmd) {
            cmd(*args ? args : NULL);
        } else {
            sys_print("Unknown command. Type 'help' for a list of commands.\n");
        }
    }
}
