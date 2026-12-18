#include <stdio.h>
#include <stdint.h>

/* Завдання 5. Той самий байт як signed і unsigned */
static void print_binary(uint8_t value)
{
    for (int i = 7; i >= 0; i--) {
        printf("%u", (value >> i) & 1u);
    }
}

int main(void)
{
    int8_t signed_value = -1;
    uint8_t unsigned_value = 255;

    printf("int8_t  signed_value   = %4d  hex: 0x%02X  binary: ",
           signed_value, (uint8_t)signed_value);
    print_binary((uint8_t)signed_value);
    printf("\n");

    printf("uint8_t unsigned_value = %4u  hex: 0x%02X  binary: ",
           unsigned_value, unsigned_value);
    print_binary(unsigned_value);
    printf("\n");

    /* одні й ті самі біти, прочитані як інший тип */
    uint8_t bits = 0xFF;
    printf("bits 0xFF as uint8_t = %u, as int8_t = %d\n", bits, (int8_t)bits);
    return 0;
}
