/*
 * mini_shell — навчальний shell (Lab 7).
 *
 * Підтримує:
 *   - зовнішні команди з аргументами:  ls -l /tmp      (fork + execvp + waitpid)
 *   - built-ins:                        cd [dir], exit  (виконуються в самому shell)
 *   - output redirection:               echo hello > output.txt   (open + dup2)
 *   - одну pipe між двома командами:    ls -l | wc -l             (pipe + 2×fork + dup2)
 *   - Ctrl+C перериває команду, але не shell (shell ігнорує SIGINT, child — SIG_DFL)
 *
 * Не підтримує (і не має за завданням): лапки, змінні, glob, ;, &&, ||, &, >>, <, кілька pipe.
 * Токени розділяються пробілами, тому '>' і '|' пишуться окремими словами.
 */
#define _POSIX_C_SOURCE 200809L

#include <errno.h>
#include <fcntl.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
#include <unistd.h>

#define MAX_LINE 1024
#define MAX_ARGS 64

typedef struct {
    char *argv[MAX_ARGS];   /* NULL-terminated */
    int argc;
    char *output_file;      /* NULL, якщо немає '>' */
} Command;

/* ---------- parsing ---------- */

/*
 * Розбирає tokens[start, end) в одну команду: слова -> argv, "> file" -> output_file.
 * Повертає 0 при успіху, -1 при синтаксичній помилці.
 */
static int parse_command(char **tokens, int start, int end, Command *cmd)
{
    cmd->argc = 0;
    cmd->output_file = NULL;

    for (int i = start; i < end; i++) {
        if (strcmp(tokens[i], ">") == 0) {
            if (i + 1 >= end) {
                fprintf(stderr, "myshell: syntax error: expected file name after '>'\n");
                return -1;
            }
            if (cmd->output_file != NULL) {
                fprintf(stderr, "myshell: syntax error: only one '>' is supported\n");
                return -1;
            }
            cmd->output_file = tokens[++i];
        } else {
            if (cmd->argc >= MAX_ARGS - 1) {
                fprintf(stderr, "myshell: too many arguments\n");
                return -1;
            }
            cmd->argv[cmd->argc++] = tokens[i];
        }
    }

    cmd->argv[cmd->argc] = NULL;

    if (cmd->argc == 0) {
        fprintf(stderr, "myshell: syntax error: missing command\n");
        return -1;
    }

    return 0;
}

/* ---------- child-side helpers ---------- */

/* У child перед exec: повертаємо стандартну реакцію на Ctrl+C. */
static void restore_default_sigint(void)
{
    struct sigaction action = {0};
    action.sa_handler = SIG_DFL;
    sigemptyset(&action.sa_mask);
    sigaction(SIGINT, &action, NULL);
}

/* У child: якщо є '>', перенаправити stdout у файл. При помилці — _exit. */
static void apply_output_redirection(const Command *cmd)
{
    if (cmd->output_file == NULL) {
        return;
    }

    int fd = open(cmd->output_file, O_WRONLY | O_CREAT | O_TRUNC, 0644);
    if (fd == -1) {
        perror(cmd->output_file);
        _exit(EXIT_FAILURE);
    }

    if (dup2(fd, STDOUT_FILENO) == -1) {
        perror("dup2");
        _exit(EXIT_FAILURE);
    }

    close(fd);
}

/* У child: замінити program image. Повертається лише при помилці. */
static void exec_command(const Command *cmd)
{
    execvp(cmd->argv[0], cmd->argv);
    fprintf(stderr, "myshell: %s: %s\n", cmd->argv[0], strerror(errno));
    _exit(127);
}

/* ---------- parent-side helpers ---------- */

/* Дочекатися child; повторює waitpid при EINTR.
 * Повертає 1, якщо child було завершено Ctrl+C (SIGINT), інакше 0. */
static int wait_for_child(pid_t pid)
{
    int status;

    while (waitpid(pid, &status, 0) == -1) {
        if (errno != EINTR) {
            perror("waitpid");
            return 0;
        }
    }

    return WIFSIGNALED(status) && WTERMSIG(status) == SIGINT;
}

/* Якщо команду перервали Ctrl+C — перенести prompt на новий рядок, як bash. */
static void newline_after_interrupt(int interrupted)
{
    if (interrupted) {
        write(STDOUT_FILENO, "\n", 1);
    }
}

/* ---------- execution ---------- */

static void run_simple(const Command *cmd)
{
    pid_t pid = fork();
    if (pid == -1) {
        perror("fork");
        return;
    }

    if (pid == 0) {
        restore_default_sigint();
        apply_output_redirection(cmd);
        exec_command(cmd);
    }

    newline_after_interrupt(wait_for_child(pid));
}

static void run_pipeline(const Command *left, const Command *right)
{
    int pipefd[2];

    if (pipe(pipefd) == -1) {
        perror("pipe");
        return;
    }

    /* Child 1: left, stdout -> pipe write end */
    pid_t child1 = fork();
    if (child1 == -1) {
        perror("fork");
        close(pipefd[0]);
        close(pipefd[1]);
        return;
    }

    if (child1 == 0) {
        restore_default_sigint();
        if (dup2(pipefd[1], STDOUT_FILENO) == -1) {
            perror("dup2");
            _exit(EXIT_FAILURE);
        }
        close(pipefd[0]);
        close(pipefd[1]);
        exec_command(left);
    }

    /* Child 2: right, stdin <- pipe read end */
    pid_t child2 = fork();
    if (child2 == -1) {
        perror("fork");
        close(pipefd[0]);
        close(pipefd[1]);
        wait_for_child(child1);
        return;
    }

    if (child2 == 0) {
        restore_default_sigint();
        if (dup2(pipefd[0], STDIN_FILENO) == -1) {
            perror("dup2");
            _exit(EXIT_FAILURE);
        }
        close(pipefd[0]);
        close(pipefd[1]);
        exec_command(right);
    }

    /* Parent: закрити обидва кінці, інакше right ніколи не отримає EOF */
    close(pipefd[0]);
    close(pipefd[1]);

    int interrupted = wait_for_child(child1);
    interrupted |= wait_for_child(child2);
    newline_after_interrupt(interrupted);
}

/* ---------- built-ins ---------- */

static void builtin_cd(const Command *cmd)
{
    const char *dir = cmd->argv[1];

    if (dir == NULL) {
        dir = getenv("HOME");
        if (dir == NULL) {
            fprintf(stderr, "myshell: cd: HOME not set\n");
            return;
        }
    }

    if (chdir(dir) == -1) {
        fprintf(stderr, "myshell: cd: %s: %s\n", dir, strerror(errno));
    }
}

/* ---------- main loop ---------- */

int main(void)
{
    /* Shell ігнорує Ctrl+C: SIGINT отримують foreground-команди, а не shell */
    struct sigaction ignore = {0};
    ignore.sa_handler = SIG_IGN;
    sigemptyset(&ignore.sa_mask);
    if (sigaction(SIGINT, &ignore, NULL) == -1) {
        perror("sigaction");
        return EXIT_FAILURE;
    }

    char line[MAX_LINE];

    while (1) {
        printf("myshell> ");
        fflush(stdout);

        if (fgets(line, sizeof(line), stdin) == NULL) {
            printf("\n");          /* Ctrl+D (EOF) — вихід */
            break;
        }

        line[strcspn(line, "\n")] = '\0';

        /* tokenize */
        char *tokens[MAX_ARGS * 2];
        int ntokens = 0;
        for (char *tok = strtok(line, " \t"); tok != NULL; tok = strtok(NULL, " \t")) {
            if (ntokens >= (int)(sizeof(tokens) / sizeof(tokens[0]))) {
                break;
            }
            tokens[ntokens++] = tok;
        }

        if (ntokens == 0) {
            continue;              /* порожній рядок */
        }

        /* шукаємо '|' */
        int pipe_pos = -1;
        int pipe_count = 0;
        for (int i = 0; i < ntokens; i++) {
            if (strcmp(tokens[i], "|") == 0) {
                pipe_pos = i;
                pipe_count++;
            }
        }

        if (pipe_count > 1) {
            fprintf(stderr, "myshell: only one '|' is supported\n");
            continue;
        }

        if (pipe_count == 1) {
            Command left, right;
            if (parse_command(tokens, 0, pipe_pos, &left) == -1 ||
                parse_command(tokens, pipe_pos + 1, ntokens, &right) == -1) {
                continue;
            }
            if (left.output_file != NULL || right.output_file != NULL) {
                fprintf(stderr, "myshell: '>' together with '|' is not supported\n");
                continue;
            }
            run_pipeline(&left, &right);
            continue;
        }

        Command cmd;
        if (parse_command(tokens, 0, ntokens, &cmd) == -1) {
            continue;
        }

        if (strcmp(cmd.argv[0], "exit") == 0) {
            break;
        }

        if (strcmp(cmd.argv[0], "cd") == 0) {
            builtin_cd(&cmd);
            continue;
        }

        run_simple(&cmd);
    }

    return EXIT_SUCCESS;
}
