#include <stdio.h>
#include <sys/wait.h>
#include <unistd.h>

/* Завдання 15: два послідовні fork() -> 4 processes.
 * wait() у кінці лише для того, щоб parent не завершився раніше за child
 * і в PPID було видно справжнє дерево (а не процес, що «всиновив» сироту). */
int main(void)
{
    fork();
    fork();
    printf("PID=%d PPID=%d\n", getpid(), getppid());
    fflush(stdout);
    while (wait(NULL) > 0) {
        /* чекаємо всіх своїх children */
    }
    return 0;
}
