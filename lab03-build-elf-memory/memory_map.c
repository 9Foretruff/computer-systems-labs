#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/*
 * Фінальне завдання: карта пам'яті програми.
 * Кожен об'єкт підписаний областю, де ми очікуємо його знайти.
 */

int counter = 7;                 /* initialized global   -> .data   */
int scores[8];                   /* uninitialized global -> .bss    */
static double ratio = 0.75;      /* initialized static   -> .data   */
static char buffer[64];          /* uninitialized static -> .bss    */

static int square(int x)         /* function             -> .text   */
{
    return x * x;
}

int main(void)
{
    const char *title = "memory map";          /* string literal -> .rodata */
    int local = square(counter);                /* local          -> stack   */
    char *heap_block = malloc(32);              /* dynamic        -> heap    */
    if (heap_block == NULL) {
        return 1;
    }
    strcpy(heap_block, title);
    buffer[0] = 'x';
    scores[0] = local;

    printf("%-22s %p\n", "Code/function:", (void *)square);
    printf("%-22s %p\n", "String literal:", (const void *)title);
    printf("%-22s %p\n", "Global initialized:", (void *)&counter);
    printf("%-22s %p\n", "Static initialized:", (void *)&ratio);
    printf("%-22s %p\n", "Global uninitialized:", (void *)scores);
    printf("%-22s %p\n", "Static uninitialized:", (void *)buffer);
    printf("%-22s %p\n", "Heap allocation:", (void *)heap_block);
    printf("%-22s %p\n", "Stack/local:", (void *)&local);

    free(heap_block);
    return 0;
}
