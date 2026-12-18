#include <stdio.h>
#include <stdint.h>

/* Завдання 7–8. Байти 32-бітного значення в пам'яті та їхні адреси */
int main(void)
{
    uint32_t value = 0x12345678;
    unsigned char *p = (unsigned char *)&value;

    printf("value = 0x%08X, sizeof = %zu bytes\n\n", value, sizeof(value));
    printf("%-6s %-18s %s\n", "Byte", "Address", "Value");
    for (size_t i = 0; i < sizeof(value); i++) {
        printf("%-6zu %-18p 0x%02X\n", i, (void *)&p[i], p[i]);
    }

    if (p[0] == 0x78) {
        printf("\nLowest address holds the least significant byte -> Little-endian\n");
    } else if (p[0] == 0x12) {
        printf("\nLowest address holds the most significant byte -> Big-endian\n");
    }
    return 0;
}
