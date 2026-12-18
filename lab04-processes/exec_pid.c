#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>

/* Завдання 10 (продовження): exec іншої програми, яка теж друкує свій PID.
 * Спочатку зберіть: gcc -Wall -Wextra show_pid.c -o show_pid */
int main(void)
{
    printf("Before exec: PID=%d\n", getpid());
    fflush(stdout);

    execl("./show_pid", "show_pid", (char *)NULL);

    perror("execl");
    return EXIT_FAILURE;
}
