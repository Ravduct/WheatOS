#include <inttypes.h>
#include <stddef.h>

#include "c_lib/fs.h"
#include "c_lib/ata.h"
#include "c_lib/print.h"
#include "c_lib/bitmap.h"
#include "c_lib/pic.h"
#include "c_lib/gdt_idt.h"
#include "c_lib/paging.h"
#include "c_lib/time.h"
#include "c_lib/keyboard.h"
#include "c_lib/heap.h"
#include "c_lib/multitask.h"
#include "c_lib/user.h"
#include "c_lib/syscall.h"

#define page_size 0x200000ULL
extern uint64_t isr_table[32];
extern void load_tss();
extern void isr128();

struct e820_entry {
    uint64_t base_address;
    uint64_t length;
    uint32_t type;
    uint32_t extended_attribute;
} __attribute__((packed));

struct gdt_entry {
    uint16_t limit_low;
    uint16_t base_low;
    uint8_t base_middle;
    uint8_t access_byte;
    uint8_t granularity;
    uint8_t base_high;
} __attribute__((packed));

struct gdt_entry gdt[7];

struct lgdt {
    uint16_t size;
    uint64_t address;
} __attribute__((packed));

struct lgdt gdt_ptr;

struct idt_entry {
    uint16_t offset_low;
    uint16_t selector;
    uint8_t ist;
    uint8_t type_attr;
    uint16_t offset_middle;
    uint32_t offset_high;
    uint32_t zero;
} __attribute__((packed));

struct idtr {
    uint16_t size;
    uint64_t address;
} __attribute__((packed));

struct idt_entry idt[256];
struct idtr idt_ptr;

extern void default_exception_handler(void);
void exception_handler_c(uint64_t vector_number, uint64_t error_code) {
    clear_screen();
    print("--- WHEAT KERNEL PANIC ---\n");
    print("Exception Vector: ");
    print(int_to_str(vector_number)); new_line();
    print("Error Code: ");
    print(int_to_str(error_code)); new_line();
    print("System Halted.");
    while (1) {
        __asm__ volatile ("cli; hlt");
    }
}

extern void irq1(void);
extern void irq0(void);

// Main kernel entry point

volatile uint64_t count_a = 0;
volatile uint64_t count_b = 0;
volatile uint64_t count_c = 0;

void task_a() {
    __asm__ volatile ("sti");
    while (1) {
        if (count_a == 50) {
            print("Task A reached 50, exiting...\n");
            task_exit();
        }
        print(int_to_str(count_a)); print(" ");
        count_a++;
        sleep(100);
    }
}

void task_b() {
    __asm__ volatile ("sti");
    while (1) {
        print(int_to_str(count_b)); print(" ");
        count_b++;
        sleep(100);
    }
}

void task_c() {
    __asm__ volatile ("sti");
    while (1) {
        print(int_to_str(count_c)); new_line();
        count_c++;
        sleep(100);
    }
}

void kernel_main(void *e820_map, int entry_count) {
    clear_screen();
    print("hello world\n\n");
    
    struct e820_entry *entries = (struct e820_entry *)e820_map;
    
    //find the memory map information
    uint64_t highest_address = 0;
    for (int i = 0; i < entry_count; i++) {
        if (entries[i].type != 1) {
            continue;
        }
        uint64_t end_address = entries[i].base_address + entries[i].length;
        if (end_address > highest_address) {
            highest_address = end_address;
        }
    }
    total_pages = highest_address / page_size;

    //go through the bitmap
    uint32_t needed_bytes = (total_pages + 7) / 8;

    for (int i = 0; i < total_pages; i++) {
        uint64_t page_address = (uint64_t)i * page_size;
        bool found = false;

        for (int j = 0; j < entry_count; j++) {
            if ((entries[j].base_address + entries[j].length) > page_address && page_address >= entries[j].base_address) {
                if (entries[j].type == 1) {
                    clear_bit(bitmap, i);
                } else {
                    set_bit(bitmap, i);
                }

                found = true;
            }
        }
        if (!found) {
            set_bit(bitmap, i);
        }
    }

//reserve kernel memory

    //reserve stack memory
    uint32_t stack_top = 0x800000;
    uint32_t stack_bottom = stack_top - 0x10000;

    uint32_t start_page = stack_bottom / page_size;
    uint32_t end_page = (stack_top + page_size - 1) / page_size;

    for (int i = start_page; i < end_page; i++) {
        set_bit(bitmap, i);
    }

    //reserve e820 memory
    uint32_t e820_buffer_start = (uint32_t)(uintptr_t)e820_map;
    uint32_t e820_buffer_end = e820_buffer_start + 768;

    start_page = e820_buffer_start / page_size;
    end_page = (e820_buffer_end + page_size - 1) / page_size;

    for (int i = start_page; i < end_page; i++) {
        set_bit(bitmap, i);
    }

    // kernel code/data range
    extern uint8_t _bss_end;

    uint32_t kernel_start = 0xD000;
    uint32_t kernel_end = (uint32_t)(uintptr_t)&_bss_end;

    start_page = kernel_start / page_size;
    end_page = (kernel_end + page_size - 1) / page_size;
    
    for (int i = start_page; i < end_page; i++) {
        set_bit(bitmap, i);
    }

    set_gdt_entry(0, 0, 0, 0, 0);
    // gdt for kernel code
    set_gdt_entry(1, 0, 0xFFFFF, 0x9A, 0x20);
    // gdt for kernel data
    set_gdt_entry(2, 0, 0xFFFFF, 0x92, 0);
    // gdt for user data
    set_gdt_entry(3, 0, 0xFFFFF, 0xF2, 0);
    // gdt for user code
    set_gdt_entry(4, 0, 0xFFFFF, 0xFA, 0x20);

    tss.rsp0 = (uint64_t)kmalloc(16384) + 16384;
    tss.iomap_base = sizeof(tss);
    set_tss_entry(5, (uint64_t)&tss, sizeof(tss) - 1);

    gdt_ptr.size = sizeof(gdt) - 1;
    gdt_ptr.address = (uint64_t)&gdt;

    load_gdt(&gdt_ptr);
    load_tss();

    // Set up IDT
    idt_ptr.size = (sizeof(struct idt_entry) * 256) - 1;
    idt_ptr.address = (uint64_t)(uintptr_t)&idt;


    for (int i = 0; i < 256; i++) {
        if (i < 32) {
            set_idt_entry(i, isr_table[i], 0x08, 0x8E, 0);
        } else {
            set_idt_entry(i, (uint64_t)(uintptr_t)default_exception_handler, 0x08, 0x8E, 0);
        }
    }

    set_idt_entry(32, (uint64_t)(uintptr_t)irq0, 0x08, 0x8E, 0);
    set_idt_entry(33, (uint64_t)(uintptr_t)irq1, 0x08, 0x8E, 0);
    set_idt_entry(0x80, (uint64_t)(uintptr_t)isr128, 0x08, 0xEE, 0);

    load_idt(&idt_ptr);

    pic_remap();
    set_pit();

    task_t *main_task = (task_t *)kmalloc(sizeof(task_t));
    main_task->id = next_task_id++;
    main_task->state = task_running;
    main_task->next = NULL;
    current_task = main_task;
    task_list = main_task;

    // create_task(task_a);
    // create_task(task_b);
    // create_task(task_c);


    __asm__ volatile ("sti");
    new_line();
    print("Kernel initialized successfully!\n");
    print("Entering user mode...\n\n");

    if (fs_load() != 0) {
        print("Failed to load filesystem from disk\n");
    }
    start_user_mode();

    while (1) {}
}
