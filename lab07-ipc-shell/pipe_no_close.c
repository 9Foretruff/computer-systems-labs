/*
 * Завдання 3. Child читає pipe до EOF.
 *
 *   ./pipe_no_close          — child НЕ закриває свій write end -> EOF не настає, програма зависає
 *                              (зупинити: Ctrl+C)
 *   ./pipe_no_close close    — child закриває непотрібний write end -> read() повертає 0, все завершується
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
#include <unistd.h>

int main(int argc, char *argv[])
{
    int close_unused = (argc > 1 && strcmp(argv[1], "close") == 0);

    int pipefd[2];
    if (pipe(pipefd) == -1) {
        perror("pipe");
        return EXIT_FAILURE;
    }

    printf("Mode: %s\n", close_unused ? "unused write end CLOSED in child"
                                      : "unused write end LEFT OPEN in child");
    fflush(stdout);

    pid_t pid = fork();
    if (pid == -1) {
        perror("fork");
        return EXIT_FAILURE;
    }

    if (pid == 0) {
        /* Child: reader */
        if (close_unused) {
            close(pipefd[1]);
        }

        char buffer[128];
        ssize_t n;
        size_t total = 0;

        while ((n = read(pipefd[0], buffer, sizeof(buffer))) > 0) {
            total += (size_t)n;
            printf("Child: got %zd bytes: %.*s", n, (int)n, buffer);
            fflush(stdout);
        }

        if (n == -1) {
            perror("read");
            _exit(EXIT_FAILURE);
        }

        printf("Child: EOF reached, total %zu bytes\n", total);
        fflush(stdout);
        close(pipefd[0]);
        _exit(EXIT_SUCCESS);
    }

    /* Parent: writer — свої непотрібні descriptors закриває завжди */
    close(pipefd[0]);

    const char *lines[] = {"first line\n", "second line\n"};
    for (int i = 0; i < 2; i++) {
        if (write(pipefd[1], lines[i], strlen(lines[i])) == -1) {
            perror("write");
        }
    }

    close(pipefd[1]);
    printf("Parent: wrote all data and closed its write end, waiting for child...\n");
    fflush(stdout);

    waitpid(pid, NULL, 0);
    printf("Parent: child finished\n");

    return EXIT_SUCCESS;
}
