#include <stdio.h>

/* Завдання 3. Виведення всіх 8 бітів значення */
void print_binary(unsigned char value)
{
    /* старший біт (7) друкуємо першим — так само, як пишемо числа на папері */
    for (int i = 7; i >= 0; i--) {
        printf("%u", (value >> i) & 1u);
    }
}

int main(void)
{
    const unsigned char values[] = {0, 1, 10, 65, 127, 128, 255};
    const size_t count = sizeof(values) / sizeof(values[0]);

    for (size_t i = 0; i < count; i++) {
        printf("Decimal: %3u  Hex: 0x%02X  Binary: ", values[i], values[i]);
        print_binary(values[i]);
        printf("\n");
    }
    return 0;
}
