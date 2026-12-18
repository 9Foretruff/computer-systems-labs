#include <stdio.h>

/*
 * Фінальне завдання.
 * weighted_steps(a, b): порівнює два числа, бере більше як "крок",
 * а менше — як кількість повторень, і в циклі накопичує суму кроків.
 * Якщо числа рівні, повертає їх подвоєний добуток.
 */
int weighted_steps(int a, int b)
{
    int step;
    int count;

    if (a > b) {            /* if/else: порівняння + умовний перехід */
        step = a;
        count = b;
    } else if (a < b) {
        step = b;
        count = a;
    } else {
        return 2 * a * b;   /* арифметика: множення */
    }

    int total = 0;
    for (int i = 0; i < count; i++) {   /* цикл */
        total = total + step;           /* арифметика: додавання */
    }
    return total - count;               /* арифметика: віднімання */
}

int main(void)
{
    printf("weighted_steps(7, 3) = %d\n", weighted_steps(7, 3));
    printf("weighted_steps(2, 9) = %d\n", weighted_steps(2, 9));
    printf("weighted_steps(4, 4) = %d\n", weighted_steps(4, 4));
    return 0;
}
