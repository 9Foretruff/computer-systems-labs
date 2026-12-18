#include <stdio.h>

/* Завдання 2. Одне значення — різні форми запису */
static void print_binary16(unsigned int value)
{
    for (int i = 15; i >= 0; i--) {
        printf("%u", (value >> i) & 1u);
        if (i == 8) {
            printf(" ");
        }
    }
}

int main(void)
{
    const unsigned int values[] = {10, 65, 127, 255, 256, 1024};
    const size_t count = sizeof(values) / sizeof(values[0]);

    printf("%-8s %-12s %s\n", "Decimal", "Hexadecimal", "Binary (16 bit)");
    for (size_t i = 0; i < count; i++) {
        printf("%-8u 0x%-10X ", values[i], values[i]);
        print_binary16(values[i]);
        printf("\n");
    }
    return 0;
}
