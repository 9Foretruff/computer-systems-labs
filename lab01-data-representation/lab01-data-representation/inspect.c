#include <stdio.h>
#include <stdint.h>
#include <stdlib.h>
#include <ctype.h>

/* Підсумкове завдання: одне значення в кількох формах
 * + додаткове: байти 32-бітного значення та визначення порядку байтів. */

static void print_binary(unsigned char value)
{
    for (int i = 7; i >= 0; i--) {
        printf("%u", (value >> i) & 1u);
    }
}

/* Порядок байтів визначаємо експериментально: дивимося, що лежить за найменшою адресою */
static const char *detect_endianness(void)
{
    uint32_t probe = 0x01020304;
    const unsigned char *b = (const unsigned char *)&probe;
    if (b[0] == 0x04) {
        return "Little-endian";
    }
    if (b[0] == 0x01) {
        return "Big-endian";
    }
    return "Unknown";
}

static void inspect_byte(unsigned char value)
{
    printf("Decimal:     %u\n", value);
    printf("Hexadecimal: 0x%02X\n", value);
    printf("Binary:      ");
    print_binary(value);
    printf("\n");
    if (isprint(value)) {
        printf("Character:   %c\n", value);
    } else {
        printf("Character:   (non-printable)\n");
    }
}

static void inspect_u32(uint32_t value)
{
    const unsigned char *p = (const unsigned char *)&value;
    printf("Value: 0x%08X\n", value);
    printf("Size: %zu bytes\n", sizeof(value));
    printf("Memory:\n");
    for (size_t i = 0; i < sizeof(value); i++) {
        printf("byte %zu: 0x%02X  (%p)\n", i, p[i], (const void *)&p[i]);
    }
    printf("Byte order: %s\n", detect_endianness());
}

int main(void)
{
    char line[64];
    char *end;

    printf("Enter value (0-255): ");
    if (fgets(line, sizeof line, stdin) == NULL) {
        return 1;
    }
    long v = strtol(line, &end, 0);   /* приймає 65, 0x41, 0101 */
    if (end == line || v < 0 || v > 255) {
        fprintf(stderr, "Error: expected a number from 0 to 255\n");
        return 1;
    }
    inspect_byte((unsigned char)v);

    printf("\nEnter 32-bit value (e.g. 0x12345678): ");
    if (fgets(line, sizeof line, stdin) == NULL) {
        return 0;
    }
    unsigned long long w = strtoull(line, &end, 0);
    if (end == line || w > UINT32_MAX) {
        fprintf(stderr, "Error: expected a 32-bit value\n");
        return 1;
    }
    inspect_u32((uint32_t)w);
    return 0;
}
