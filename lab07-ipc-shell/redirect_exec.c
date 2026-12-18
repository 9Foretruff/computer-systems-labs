/* Завдання 5: аналог shell-команди  ls -l > ls-output.txt */
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <sys/wait.h>
#include <unistd.h>

int main(void)
{
    pid_t pid = fork();
    if (pid == -1) {
        perror("fork");
        return EXIT_FAILURE;
    }

    if (pid == 0) {
        /* Child: налаштовує stdout і замінює себе на ls */
        int fd = open("ls-output.txt", O_WRONLY | O_CREAT | O_TRUNC, 0644);
        if (fd == -1) {
            perror("open");
            _exit(EXIT_FAILURE);
        }

        if (dup2(fd, STDOUT_FILENO) == -1) {
            perror("dup2");
            close(fd);
            _exit(EXIT_FAILURE);
        }

        close(fd);  /* fd 1 уже вказує на файл, fd 3 більше не потрібен */

        char *args[] = {"ls", "-l", NULL};
        execvp(args[0], args);

        /* сюди потрапляємо лише якщо execvp() не вдався */
        perror("execvp");
        _exit(EXIT_FAILURE);
    }

    /* Parent */
    int status;
    if (waitpid(pid, &status, 0) == -1) {
        perror("waitpid");
        return EXIT_FAILURE;
    }

    if (WIFEXITED(status)) {
        printf("Parent: child %d exited with status %d, output is in ls-output.txt\n",
               pid, WEXITSTATUS(status));
    }

    return EXIT_SUCCESS;
}
