#include <stdio.h>
#include <limits.h>

/* Завдання 1. Розміри основних типів C */
#define SHOW(type) printf("%-10s %2zu bytes  %3zu bits\n", #type, sizeof(type), sizeof(type) * CHAR_BIT)

int main(void)
{
    SHOW(char);
    SHOW(short);
    SHOW(int);
    SHOW(long);
    SHOW(long long);
    SHOW(float);
    SHOW(double);
    SHOW(void *);
    return 0;
}
