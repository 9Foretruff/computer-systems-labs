#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
#include <unistd.h>

/*
 * Фінальне завдання: process_runner PROGRAM [ARGS...]
 * fork() -> у child exec() переданої програми -> у parent waitpid().
 */

int main(int argc, char *argv[])
{
    if (argc < 2) {
        fprintf(stderr, "Usage: %s PROGRAM [ARGS...]\n", argv[0]);
        return EXIT_FAILURE;
    }

    printf("Parent PID: %d\n", getpid());
    printf("Creating child...\n");
    fflush(stdout);   /* щоб буфер не продублювався в child після fork() */

    pid_t pid = fork();

    if (pid < 0) {                         /* помилка fork */
        perror("fork");
        return EXIT_FAILURE;
    }

    if (pid == 0) {                        /* ---- child ---- */
        printf("Child PID: %d\n", getpid());
        printf("Child PPID: %d\n", getppid());
        printf("Executing: %s\n", argv[1]);
        fflush(stdout);

        execvp(argv[1], &argv[1]);         /* успіх -> сюди не повертаємось */

        fprintf(stderr, "exec %s failed: %s\n", argv[1], strerror(errno));
        _exit(127);                        /* як у shell: команду не знайдено */
    }

    /* ---- parent ---- */
    printf("Parent: child PID is %d\n", pid);
    fflush(stdout);

    int status;
    pid_t done;
    do {
        done = waitpid(pid, &status, 0);
    } while (done < 0 && errno == EINTR);  /* повторити, якщо перервав сигнал */

    if (done < 0) {
        perror("waitpid");
        return EXIT_FAILURE;
    }

    printf("Child %d completed\n", pid);
    if (WIFEXITED(status)) {
        printf("Exit status: %d\n", WEXITSTATUS(status));
    } else if (WIFSIGNALED(status)) {
        printf("Child was terminated by signal %d (%s)\n",
               WTERMSIG(status), strsignal(WTERMSIG(status)));
    }

    printf("Parent continues\n");
    return EXIT_SUCCESS;
}
