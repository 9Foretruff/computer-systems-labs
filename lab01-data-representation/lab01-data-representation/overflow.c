#include <stdio.h>
#include <stdint.h>

/* Завдання 6. Межа діапазону беззнакового uint8_t (0..255) */
int main(void)
{
    uint8_t value = 254;
    printf("start:       %u\n", value);

    value++;
    printf("254 + 1   -> %u\n", value);

    value++;
    printf("255 + 1   -> %u\n", value);

    value++;
    printf("255 + 2   -> %u\n", value);

    /* загальне правило: результат береться за модулем 2^8 = 256 */
    uint8_t a = 255;
    uint8_t b = (uint8_t)(a + 2);
    printf("(uint8_t)(255 + 2) = %u = (255 + 2) mod 256\n", b);
    return 0;
}
