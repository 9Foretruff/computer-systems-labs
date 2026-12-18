#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>

#define THREAD_COUNT 4
#define DEFAULT_N 1000000L

typedef struct {
    long start;
    long end;
    long result;
} Task;

void *calculate_sum(void *arg)
{
    Task *task = arg;
    long sum = 0;               /* thread-local accumulator: лежить у stack цього thread */

    for (long i = task->start; i <= task->end; i++) {
        sum += i;
    }

    task->result = sum;         /* кожен thread пише лише у власний Task */
    return NULL;
}

int main(int argc, char *argv[])
{
    /* N можна задати аргументом (для порівняння часу на великій задачі) */
    long N = (argc > 1) ? atol(argv[1]) : DEFAULT_N;
    if (N < THREAD_COUNT || N > 3000000000L) {
        fprintf(stderr, "Usage: %s [N], %d <= N <= 3000000000\n", argv[0], THREAD_COUNT);
        return EXIT_FAILURE;
    }

    pthread_t threads[THREAD_COUNT];
    Task tasks[THREAD_COUNT];
    long chunk = N / THREAD_COUNT;

    for (int i = 0; i < THREAD_COUNT; i++) {
        tasks[i].start = i * chunk + 1;
        tasks[i].end = (i == THREAD_COUNT - 1) ? N : (i + 1) * chunk;
        tasks[i].result = 0;

        int rc = pthread_create(&threads[i], NULL, calculate_sum, &tasks[i]);
        if (rc != 0) {
            fprintf(stderr, "pthread_create failed: %d\n", rc);
            return EXIT_FAILURE;
        }
    }

    long total = 0;
    for (int i = 0; i < THREAD_COUNT; i++) {
        pthread_join(threads[i], NULL);  /* після join результат tasks[i] готовий */
        printf("Thread %d: %ld ... %ld -> %ld\n",
               i + 1, tasks[i].start, tasks[i].end, tasks[i].result);
        total += tasks[i].result;
    }

    long expected = N * (N + 1) / 2;

    printf("Parallel result: %ld\n", total);
    printf("Expected result: %ld\n", expected);
    printf("Correct: %s\n", total == expected ? "YES" : "NO");

    return total == expected ? EXIT_SUCCESS : EXIT_FAILURE;
}
