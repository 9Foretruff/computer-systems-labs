/* Завдання 6: аналог shell-команди  ls -l | wc -l */
#include <stdio.h>
#include <stdlib.h>
#include <sys/wait.h>
#include <unistd.h>

int main(void)
{
    int pipefd[2];

    if (pipe(pipefd) == -1) {
        perror("pipe");
        return EXIT_FAILURE;
    }

    /* Child 1: ls -l, stdout -> pipe write end */
    pid_t child1 = fork();
    if (child1 == -1) {
        perror("fork");
        close(pipefd[0]);
        close(pipefd[1]);
        return EXIT_FAILURE;
    }

    if (child1 == 0) {
        if (dup2(pipefd[1], STDOUT_FILENO) == -1) {
            perror("dup2");
            _exit(EXIT_FAILURE);
        }
        close(pipefd[0]);
        close(pipefd[1]);

        char *args[] = {"ls", "-l", NULL};
        execvp(args[0], args);
        perror("execvp ls");
        _exit(EXIT_FAILURE);
    }

    /* Child 2: wc -l, stdin <- pipe read end */
    pid_t child2 = fork();
    if (child2 == -1) {
        perror("fork");
        close(pipefd[0]);
        close(pipefd[1]);
        waitpid(child1, NULL, 0);
        return EXIT_FAILURE;
    }

    if (child2 == 0) {
        if (dup2(pipefd[0], STDIN_FILENO) == -1) {
            perror("dup2");
            _exit(EXIT_FAILURE);
        }
        close(pipefd[0]);
        close(pipefd[1]);

        char *args[] = {"wc", "-l", NULL};
        execvp(args[0], args);
        perror("execvp wc");
        _exit(EXIT_FAILURE);
    }

    /* Parent не читає й не пише у pipe — закриває обидва кінці,
       інакше wc ніколи не отримає EOF */
    close(pipefd[0]);
    close(pipefd[1]);

    waitpid(child1, NULL, 0);
    waitpid(child2, NULL, 0);

    return EXIT_SUCCESS;
}
