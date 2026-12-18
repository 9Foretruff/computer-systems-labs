#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>

static void handle_sigint(int signal_number)
{
    (void)signal_number;

    const char message[] = "\nSIGINT received\n";
    write(STDOUT_FILENO, message, sizeof(message) - 1);  /* async-signal-safe */
}

int main(void)
{
    struct sigaction action = {0};
    action.sa_handler = handle_sigint;
    sigemptyset(&action.sa_mask);

    if (sigaction(SIGINT, &action, NULL) == -1) {
        perror("sigaction");
        return EXIT_FAILURE;
    }

    printf("PID: %d. Press Ctrl+C (stop with: kill -KILL %d)\n", getpid(), getpid());
    fflush(stdout);

    while (1) {
        pause();
    }
}
