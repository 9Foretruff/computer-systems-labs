#include <stdio.h>
#include <stdlib.h>

#define DEFAULT_N 1000000L

int main(int argc, char *argv[])
{
    long N = (argc > 1) ? atol(argv[1]) : DEFAULT_N;
    if (N < 1 || N > 3000000000L) {
        fprintf(stderr, "Usage: %s [N], 1 <= N <= 3000000000\n", argv[0]);
        return EXIT_FAILURE;
    }

    long sum = 0;

    for (long i = 1; i <= N; i++) {
        sum += i;
    }

    long expected = N * (N + 1) / 2;

    printf("Sequential result: %ld\n", sum);
    printf("Expected result:   %ld\n", expected);
    printf("Correct: %s\n", sum == expected ? "YES" : "NO");

    return sum == expected ? EXIT_SUCCESS : EXIT_FAILURE;
}
