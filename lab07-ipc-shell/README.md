# Lab 7. Pipes, Redirection, Signals та Mini-Shell

**Курс:** Архітектура ЕОМ, операційні системи та системне програмування
**Виконав:** Рокітько Максим Володимирович, група КН-25

**Середовище:** Ubuntu 24.04.5 LTS, `x86_64`, GCC 13.3.0, strace 6.8.
Усі програми компілюються без попереджень:

```bash
gcc -Wall -Wextra program.c -o program
```

Executables, згенеровані файли (`redirected.txt`, `ls-output.txt`, `output.txt`, `test.txt`) і core dumps не комітяться — див. `.gitignore`. PID змінюються між запусками; нижче — значення з моїх запусків.

## Файли

| Файл | Завдання |
|------|----------|
| `pipe_basic.c` | 1 — pipe в одному process |
| `pipe_processes.c` | 2 — pipe parent → child |
| `pipe_no_close.c` | 3 — EOF і незакритий write end (`./pipe_no_close` / `./pipe_no_close close`) |
| `dup2_output.c` | 4 — `dup2()` |
| `redirect_exec.c` | 5 — `ls -l > ls-output.txt` через fork + dup2 + execvp |
| `pipeline.c` | 6 — `ls -l \| wc -l` |
| `signal_int.c` | 7 — handler SIGINT через `sigaction()` |
| `signal_parent_child.c` | 8 — `kill(child, SIGTERM)` (`./signal_parent_child` / `./signal_parent_child handler`) |
| `mini_shell.c` | фінальне завдання |

---

# Part I. Pipes

## 1. Read end / write end pipe (Завдання 1)

```
$ ./pipe_basic
Read end:  3
Write end: 4
Received: Hello through pipe!
```

`pipe(pipefd)` створює в kernel канал (buffer) і повертає **два** file descriptors — найменші вільні, тобто 3 і 4:

```
              PIPE (buffer у kernel)
pipefd[1] = 4 ──► [ H e l l o … \n ] ──► pipefd[0] = 3
 write end                                read end
```

- `pipefd[1]` — **write end**: `write()` кладе bytes у pipe.
- `pipefd[0]` — **read end**: `read()` забирає bytes з pipe у тому самому порядку (FIFO).

1. **Чи pipe — regular file?** Ні. У нього немає імені у файловій системі, немає даних на диску й немає offset (`lseek` → `ESPIPE`). Це об'єкт kernel — buffer у пам'яті ядра (у `/proc/PID/fd` видно як `pipe:[844]`), який існує, доки відкритий хоча б один його descriptor.
2. **Чому працюють `read()` і `write()`?** Pipe доступний через file descriptors, а `read`/`write` працюють з будь-яким fd: kernel за номером fd знаходить, що це pipe, і виконує відповідну операцію. Це та сама уніфікована модель I/O з Module 6.
3. **Чому два descriptors?** Pipe — однонаправлений канал з двома різними кінцями. Окремі fds дозволяють роздати кінці різним processes (один пише, інший читає) і закривати їх незалежно — від цього залежить EOF.

## 2. Descriptor map для `pipe_processes.c` (Завдання 2)

```
$ ./pipe_processes
Child received: Message from parent
```

Одразу після `fork()` child успадковує **копію fd table** — обидва processes мають обидва кінці:

```
Parent                              Child
fd 0,1,2 → terminal                 fd 0,1,2 → terminal
fd 3 ──────────┐              ┌──── fd 3
               ▼              ▼
             READ END ◄─ PIPE ─ WRITE END
                              ▲              ▲
fd 4 ─────────────────────────┘              └── fd 4
```

Після закриття непотрібних кінців:

```
Parent                               Child
close(3)  (read end не потрібен)     close(4)  (write end не потрібен)

Parent ── write(4, "Message…", 20) ──► PIPE ──► read(3, …) ── Child
```

Тепер write end тримає **лише parent**, read end — **лише child**. Коли parent робить `close(4)`, у pipe не лишається жодного writer.

## 3. Експеримент з незакритим descriptor (Завдання 3)

`pipe_no_close.c`: child читає в циклі `while ((n = read(...)) > 0)` до EOF; parent пише два рядки й закриває свій write end. Різниця лише в тому, чи закриває child свою копію write end.

**Без `close` у child** (`./pipe_no_close`):

```
Mode: unused write end LEFT OPEN in child
Parent: wrote all data and closed its write end, waiting for child...
Child: got 23 bytes: first line
second line
                      ← далі нічого, програма висить (зупинив Ctrl+C / timeout)
```

Стан у цей момент:

```
$ ps -o pid,ppid,stat,wchan:20,cmd -p 552,554
  PID  PPID STAT WCHAN                CMD
  552   538 S    do_wait              ./pipe_no_close     ← parent у waitpid()
  554   552 S    anon_pipe_read       ./pipe_no_close     ← child у read() з pipe

$ ls -l /proc/554/fd     (child)
3 -> pipe:[844]
4 -> pipe:[844]          ← child досі тримає WRITE END того самого pipe
```

Child прочитав усі 23 bytes, pipe порожній, parent свій write end закрив — але **child сам тримає відкритий write end** (fd 4). Kernel бачить, що writer існує, тому `read()` не повертає 0, а **блокується**, чекаючи даних, які ніхто ніколи не надішле. Parent чекає child у `waitpid()`, child чекає сам себе → обидва висять.

**З `close` у child** (`./pipe_no_close close`):

```
Mode: unused write end CLOSED in child
Parent: wrote all data and closed its write end, waiting for child...
Child: got 23 bytes: first line
second line
Child: EOF reached, total 23 bytes
Parent: child finished
```

## 4. EOF у pipe

`read()` з pipe повертає:
- `> 0` — є дані;
- **блокується** — pipe порожній, але **хоча б один write end ще відкритий** (у будь-якому process);
- **`0` (EOF)** — pipe порожній **і всі write ends закриті**.

```
Pipe empty                 ≠  EOF
Pipe empty + no writers    =  EOF
```

Тому «порожньо» не означає «кінець»: writer може просто ще не встигнути записати. EOF — це гарантія, що даних більше не буде, і kernel може її дати лише тоді, коли не залишилося жодного descriptor на write end. Звідси правило: **кожен process закриває кінці pipe, які йому не потрібні** — інакше reader (наприклад, `wc`) ніколи не завершиться.

## 5. strace pipe experiment

```
$ strace -f -e trace=pipe,pipe2,clone,fork,vfork,read,write,close,wait4 ./pipe_processes
pipe2([3, 4], 0)                        = 0                       ← pipe(pipefd)
clone(child_stack=NULL, flags=…|SIGCHLD, …) = 579                  ← fork()
[pid   578] close(3)                    = 0                       ← parent: close(read end)
[pid   578] write(4, "Message from parent\n", 20) = 20            ← parent: write
[pid   578] close(4 <unfinished ...>                              ← parent: close(write end)
[pid   579] close(4 <unfinished ...>                              ← child: close(write end)
[pid   578] wait4(579,  <unfinished ...>                          ← parent: waitpid()
[pid   579] read(3, "Message from parent\n", 127) = 20            ← child: read
[pid   579] close(3)                    = 0                       ← child: close(read end)
[pid   579] write(1, "Child received: Message from par"..., 36) = 36
[pid   579] +++ exited with 0 +++
<... wait4 resumed>NULL, 0, NULL)       = 579
--- SIGCHLD {si_signo=SIGCHLD, si_code=CLD_EXITED, si_pid=579, …} ---
+++ exited with 0 +++
```

Зіставлення: `pipe()` → `pipe2`, `fork()` → `clone`, `waitpid()` → `wait4`. Видно, що обидва processes виконуються одночасно (рядки `[pid 578]` і `[pid 579]` перемежовуються), і що після завершення child kernel надсилає parent **SIGCHLD**.

---

# Part II. Redirection

## 6. Що робить `dup2()` (Завдання 4)

```
$ ./dup2_output          ← на терміналі нічого
$ cat redirected.txt
This goes to the file

$ strace -e trace=openat,dup2,close,write ./dup2_output
openat(AT_FDCWD, "redirected.txt", O_WRONLY|O_CREAT|O_TRUNC, 0644) = 3
dup2(3, 1)                              = 1
close(3)                                = 0
write(1, "This goes to the file\n", 22) = 22
```

`dup2(oldfd, newfd)` робить так, щоб `newfd` вказував на **той самий** відкритий ресурс, що й `oldfd`. Якщо `newfd` був відкритий — kernel спочатку його закриває. Обидва fds після цього ділять один open-file state (той самий offset).

`printf` не змінювався і далі пише у fd 1 (`write(1, …)` у trace) — змінилося лише те, **на що** вказує fd 1.

## 7. Descriptor map до / після redirection

```
1) після open():          2) після dup2(3, 1):        3) після close(3):
fd 0 → terminal           fd 0 → terminal             fd 0 → terminal
fd 1 → terminal           fd 1 ─┐                     fd 1 → redirected.txt
fd 2 → terminal                 ├─→ redirected.txt    fd 2 → terminal
fd 3 → redirected.txt     fd 3 ─┘
                          fd 2 → terminal
```

### `exec()` + redirection (Завдання 5)

`redirect_exec.c` — те, що робить shell для `ls -l > ls-output.txt`:

```
$ ./redirect_exec
Parent: child 591 exited with status 0, output is in ls-output.txt
$ head -3 ls-output.txt
total 208
-rwxr-xr-x 1 root root 16216 Dec 18 22:52 dup2_output
-rw-r--r-- 1 root root   472 Dec 18 22:52 dup2_output.c
```

```
Parent                         Child
  │ fork()                       │ open("ls-output.txt")  → fd 3
  │                              │ dup2(3, 1)             → fd 1 = файл
  │                              │ close(3)
  │ waitpid() …                  │ execvp("ls", {"ls","-l",NULL})
  │                              ▼
  │                             ls пише у fd 1 → ls-output.txt
  ◄──────── exit status 0 ───────┘
```

- `ls` не знає про файл: redirection налаштована **до** `exec`, а fds **переживають `exec`** (крім позначених close-on-exec).
- Після успішного `execvp()` code `redirect_exec` у child зник, тому `perror("execvp")` + `_exit()` виконуються лише при помилці exec.
- У child використовується `_exit()`, а не `exit()`: щоб не викликати flush stdio buffers, успадкованих від parent (інакше могли б надрукуватися двічі).
- Цікава деталь: у `ls-output.txt` є рядок про сам `ls-output.txt` з розміром 0 — файл створений `open()` **до** запуску `ls`.

## 8. Пояснення `ls -l | wc -l` (Завдання 6)

```
$ ./pipeline
21
$ ls -l | wc -l          ← перевірка в bash
21
```

1. Parent створює pipe: fd 3 — read end, fd 4 — write end.
2. **Child 1** (`ls -l`): `dup2(4, 1)` — stdout → pipe; закриває 3 і 4; `execvp("ls")`. Усе, що `ls` друкує, потрапляє в pipe.
3. **Child 2** (`wc -l`): `dup2(3, 0)` — stdin ← pipe; закриває 3 і 4; `execvp("wc")`. `wc` читає fd 0, тобто pipe, до EOF і рахує рядки.
4. **Parent** не використовує pipe — закриває обидва кінці і `waitpid()` обох children.

EOF для `wc` настає, коли `ls` завершився (його fd 1 закрито) і **ніхто більше не тримає write end** — саме тому parent і обидва children закривають оригінальні fds 3 і 4. Якщо parent забув би `close(pipefd[1])`, `wc` вічно чекав би в `read()`, а parent — у `waitpid(child2)` (та сама ситуація, що в Завданні 3).

`ls` і `wc` працюють **concurrently**: `wc` може стартувати раніше й заблокуватися на порожньому pipe, поки `ls` не запише дані.

## 9. Descriptor map pipeline

```
Після pipe() і двох fork():
Child 1                    Child 2                    Parent
0 → terminal               0 → terminal               0,1,2 → terminal
1 → terminal               1 → terminal               3 → pipe read
2 → terminal               2 → terminal               4 → pipe write
3 → pipe read              3 → pipe read
4 → pipe write             4 → pipe write

Після dup2 + close:
Child 1 (ls)               Child 2 (wc)               Parent
0 → terminal               0 → PIPE READ              0,1,2 → terminal
1 → PIPE WRITE             1 → terminal               (3, 4 закриті)
2 → terminal               2 → terminal
(3, 4 закриті)             (3, 4 закриті)

Після exec():
ls ── fd 1 ──► [ PIPE ] ──► fd 0 ── wc ── fd 1 ──► terminal  ("21")
```

---

# Part III. Signals

## 10. Результати signal experiments

### SIGINT з handler (Завдання 7)

```
$ ./signal_int
PID: 606. Press Ctrl+C (stop with: kill -KILL 606)
^C
SIGINT received
^C
SIGINT received
^C
SIGINT received
```

Кожен Ctrl+C викликає handler, і програма **продовжує працювати** — default-дія SIGINT (завершення) замінена власним handler через `sigaction()`. `kill -INT 606` з іншого терміналу дає той самий результат: для process немає різниці, хто надіслав signal — terminal чи інший process.

У handler використано `write()`, а не `printf()`: `write` — **async-signal-safe** функція.

### SIGKILL (п. 21)

```
$ ./signal_int &
$ kill -KILL 608
[1]+  Killed                  ./signal_int
$ echo $?            (wait)
137                  ← 128 + 9 (SIGKILL)
```

На відміну від SIGINT, handler не викликався, ніякого повідомлення — process знищений одразу.

### SIGTERM: default vs handler (Завдання 8)

```
$ ./signal_parent_child
Mode: default SIGTERM action
Child: PID=601, waiting for a signal
Parent: sending SIGTERM to 601
Parent: child was terminated by signal 15 (Terminated)

$ ./signal_parent_child handler
Mode: custom SIGTERM handler
Child: PID=603, waiting for a signal
Parent: sending SIGTERM to 603
Child: SIGTERM caught by handler, cleaning up
Child: finishing normally after SIGTERM
Parent: child exited normally with status 7
```

| | Default | Власний handler |
|---|---|---|
| Що зробив SIGTERM | kernel завершив child | викликав handler, child продовжив виконання |
| Як завершився child | `WIFSIGNALED`, signal 15 | `WIFEXITED`, status 7 (сам викликав `_exit(7)`) |
| Чи встиг child «прибрати за собою» | ні | так |

Той самий `kill(pid, SIGTERM)` дав різний результат — **`kill()` лише надсилає signal**, а що станеться, залежить від disposition signal у process-отримувача. Handler лише встановлює прапорець (`volatile sig_atomic_t`) і пише через `write()`; основна логіка виконується в normal flow після `pause()`.

## 11. SIGINT, SIGTERM, SIGKILL

| Signal | № | Звідки зазвичай | Default action | Можна перехопити / ігнорувати? |
|---|---|---|---|---|
| **SIGINT** | 2 | Ctrl+C у терміналі (terminal driver надсилає його foreground process group) | завершити process | так (handler або `SIG_IGN`) |
| **SIGTERM** | 15 | `kill PID`, `kill()` — ввічливий «запит завершитися» | завершити process | так — програма може зберегти дані й вийти сама |
| **SIGKILL** | 9 | `kill -KILL PID` | негайне завершення | **ні** — handler, ignore і блокування неможливі |
| SIGCHLD | 17 | kernel, коли child змінив стан | ignore | так (видно в trace після завершення child) |

**Чому не можна встановити handler для SIGKILL?** OS повинна мати гарантований спосіб зупинити будь-який process — завислий, зламаний чи шкідливий. Якби програма могла перехопити або ігнорувати SIGKILL, вона могла б стати «невбиваною». Тому kernel обробляє SIGKILL сам, не передаючи керування коду process: `sigaction(SIGKILL, …)` повертає `EINVAL`.

---

# Part IV. Mini-Shell

## 12. Архітектура mini-shell

```
main()
 │  sigaction(SIGINT, SIG_IGN)            ← shell не вмирає від Ctrl+C
 ▼
┌─► print "myshell> ", fflush
│   fgets(line)            ── EOF (Ctrl+D) ──► exit
│   tokenize (strtok по пробілах)
│   є "|" ?
│     ├── так ─► parse_command(left), parse_command(right) ─► run_pipeline()
│     │            pipe() → fork child1: SIG_DFL, dup2(write,1), close, execvp(left)
│     │                   → fork child2: SIG_DFL, dup2(read,0),  close, execvp(right)
│     │            parent: close(read), close(write), waitpid ×2
│     └── ні ──► parse_command(): argv[] + optional "> file"
│                 "exit"? ─► break                     (built-in)
│                 "cd"?   ─► chdir(argv[1] або $HOME)  (built-in)
│                 інакше ─► run_simple():
│                    fork child: SIG_DFL, [open(file) → dup2(fd,1) → close(fd)], execvp
│                    parent: waitpid
└──────────────────────────────────────────────┘
```

Код поділений на функції: `parse_command`, `restore_default_sigint`, `apply_output_redirection`, `exec_command`, `wait_for_child`, `run_simple`, `run_pipeline`, `builtin_cd`.

Підтримується: зовнішні команди з аргументами, `cd`, `exit`, `cmd > file`, одна `cmd1 | cmd2`, Ctrl+C. Як і вимагає завдання, **не** підтримуються лапки, змінні, `*`, `;`, `&&`, `&`, `>>`, `<`, кілька `|`; `>` і `|` пишуться окремими словами через пробіл. `system()` і сторонні парсери не використовуються.

Обробка помилок:
- `fork`, `pipe`, `waitpid` (з повтором при `EINTR`) — `perror`, shell продовжує;
- `open`/`dup2` у child — повідомлення й `_exit(1)`;
- `execvp` — `myshell: <cmd>: <помилка>` і `_exit(127)`;
- `chdir` — `myshell: cd: <dir>: <помилка>`;
- синтаксис — `>` без файла, порожня команда біля `|`, більше одного `|`, `>` разом з `|`.

## 13. Чому `cd` — built-in

Current working directory — це атрибут **process**. Якби shell виконував `cd` як звичайну команду:

```
Shell (cwd = /home/…)
  │ fork()
  ▼
Child (cwd = /home/…)  → chdir("/tmp") → cwd child = /tmp → exit
  │
Shell: cwd як і було /home/…   ← змінився лише cwd child, який уже зник
```

Після `fork()` child — окремий process з копією стану. Зміна cwd у child не впливає на parent, і `pwd` після такого «cd» показав би стару директорію. Тому `cd` викликає `chdir()` **в самому process shell**, без `fork()`. Так само `exit` має завершити **сам shell** — в child він завершив би лише child. Те саме з будь-якою командою, що змінює внутрішній стан shell.

Перевірка:

```
myshell> pwd
/home/claude/lab7/lab07-ipc-shell
myshell> cd /tmp
myshell> pwd
/tmp
myshell> cd /no/such/dir
myshell: cd: /no/such/dir: No such file or directory
myshell> cd
myshell> pwd
/root                      ← без аргументу — $HOME (у Codespaces: /home/codespace)
```

## 14. Redirection test

```
myshell> echo hello > output.txt
myshell> cat output.txt
hello
myshell> echo test > test.txt
myshell> cat test.txt
test
myshell> echo hi > /root_no/x.txt
/root_no/x.txt: No such file or directory
myshell>
```

`echo` нічого не надрукував на терміналі: child перед `execvp("echo")` зробив `open("output.txt") → dup2(fd, 1) → close(fd)`. Помилка `open()` завершує лише child — shell продовжує.

## 15. Pipeline test

```
myshell> ls -l | wc -l
81                         ← (запуск з /tmp)
myshell> ls | wc -l
21
myshell> ls | wc | cat
myshell: only one '|' is supported
myshell> | wc -l
myshell: syntax error: missing command
```

## 16. Ctrl+C test

Повна перевірочна послідовність із завдання:

```
myshell> pwd
/home/claude/lab7/lab07-ipc-shell
myshell> ls -l
total 212
-rwxr-xr-x 1 root root 16216 Dec 18 22:52 dup2_output
...
myshell> echo Hello Systems
Hello Systems
myshell> cd /tmp
myshell> pwd
/tmp
myshell> echo test > test.txt
myshell> cat test.txt
test
myshell> ls -l | wc -l
81
myshell> sleep 30
^C
myshell> echo still-running
still-running
myshell> exit
```

`sleep 30` перервано одразу, shell залишився живим. Також працює для pipeline (`sleep 30 | cat` + Ctrl+C → обидві команди завершуються, prompt повертається) і для неіснуючої команди:

```
myshell> command_that_does_not_exist
myshell: command_that_does_not_exist: No such file or directory
myshell> echo alive
alive
```

Як це працює:

```
Ctrl+C → terminal driver → SIGINT усій foreground process group (shell + його children)
                          │
            ┌─────────────┴─────────────┐
            ▼                           ▼
       mini_shell                  sleep (child)
    SIGINT = SIG_IGN           SIGINT = SIG_DFL (відновлено перед exec)
     нічого не робить            завершується
            │                           │
     waitpid() повертає ◄───────────────┘  (WIFSIGNALED, SIGINT)
     друкує "\n", потім новий "myshell> "
```

Відновлювати `SIG_DFL` у child **обов'язково**: `SIG_IGN` успадковується через `fork()` **і зберігається після `exec()`** — без цього `sleep` теж ігнорував би Ctrl+C. (Власний handler не пережив би `exec`, бо code handler'а зникає, але ignore — переживає.)

Обмеження спрощеної моделі: Ctrl+C, натиснутий прямо на prompt, shell просто ігнорує (новий prompt не друкується, але введення далі працює). Повноцінний job control (process groups, `tcsetpgrp`) не входить у курс.

## 17. Аналіз strace mini-shell

`strace -f -e trace=process,pipe,pipe2,dup2,openat,close,read,write ./mini_shell`, команди `echo hello > output.txt` і `ls | wc -l` (скорочено; PID 666 — shell):

```
666  write(1, "myshell> ", 9)                       = 9      ← prompt
666  read(0, "echo hello > output.txt\n", 1024)     = 24     ← fgets
666  clone(…SIGCHLD…)                                = 667    ← fork()
666  wait4(667, <unfinished ...>                              ← waitpid()
667  openat(AT_FDCWD, "output.txt", O_WRONLY|O_CREAT|O_TRUNC, 0644) = 3   ← open
667  dup2(3, 1)                                      = 1      ← stdout → файл
667  close(3)                                        = 0
667  execve("/usr/bin/echo", ["echo", "hello"], …)   = 0      ← execvp
667  write(1, "hello\n", 6)                          = 6      ← echo пише у fd 1 = output.txt
667  +++ exited with 0 +++
666  <... wait4 resumed>[{WIFEXITED(s) && WEXITSTATUS(s) == 0}], 0, NULL) = 667
666  --- SIGCHLD {si_signo=SIGCHLD, si_code=CLD_EXITED, si_pid=667, …} ---

666  write(1, "myshell> ", 9)                       = 9
666  read(0, "ls | wc -l\n", 1024)                  = 11
666  pipe2([3, 4], 0)                                = 0      ← pipe()
666  clone(…)                                        = 668    ← fork child 1 (ls)
666  clone(…)                                        = 669    ← fork child 2 (wc)
668  dup2(4, 1)                                      = 1      ← ls: stdout → write end
668  close(3) = 0;  close(4) = 0
669  dup2(3, 0)                                      = 0      ← wc: stdin ← read end
669  close(3) = 0;  close(4) = 0
666  close(3) = 0;  close(4) = 0                              ← parent закриває обидва кінці
666  wait4(668, <unfinished ...>
668  execve("/usr/bin/ls", ["ls"], …)                = 0
669  execve("/usr/bin/wc", ["wc", "-l"], …)          = 0
668  write(1, "dup2_output\ndup2_output.c\nls-out"..., 292)      ← ls → pipe
669  read(0, "dup2_output\ndup2_output.c\nls-out"..., 16320) = 292 ← wc ← pipe
668  +++ exited with 0 +++
669  read(0, "", 16320)                              = 0      ← EOF: writers не лишилось
669  +++ exited with 0 +++
666  wait4(669, …)                                   = 669
666  write(1, "myshell> ", 9)                       = 9
666  read(0, "exit\n", 1024)                        = 5
666  exit_group(0)                                   = ?      ← built-in exit, без fork
```

Зіставлення з архітектурою:

| Операція mini-shell | System call у trace |
|---|---|
| `fork()` | `clone(…SIGCHLD…)` |
| `open(file)` для `>` | `openat(…, O_WRONLY\|O_CREAT\|O_TRUNC, 0644)` у **child** |
| `dup2()` | `dup2(3, 1)` / `dup2(4, 1)` / `dup2(3, 0)` у child, до exec |
| `execvp()` | `execve("/usr/bin/…")` — execvp перебирає каталоги з `PATH` (невдалі спроби `ENOENT` я прибрав із фрагмента) |
| `pipe()` | `pipe2([3, 4], 0)` у **parent**, до fork |
| закриття кінців | `close(3)`, `close(4)` у кожному з трьох processes |
| `waitpid()` | `wait4(pid, …)` + `SIGCHLD` від kernel |
| `exit` | `exit_group(0)` shell без жодного `clone` |

Важливо, що `openat`, `dup2` і `close` для redirection виконуються **у child**, а shell (PID 666) свій fd 1 не змінює — тому наступний prompt знову на терміналі. Видно також, що `wc` отримав EOF (`read(0, "") = 0`) лише після того, як `ls` завершився, — бо всі інші копії write end були закриті.

---

## 18. Відповіді на контрольні питання

1. **IPC** — Inter-Process Communication: механізми, якими ізольовані processes обмінюються даними та подіями (pipes, signals, sockets, shared memory, message queues).
2. **Що створює `pipe()`?** Однонаправлений byte-stream канал у kernel і два file descriptors до нього.
3. **`pipefd[0]`** — read end (з нього `read()`).
4. **`pipefd[1]`** — write end (у нього `write()`).
5. **Чому pipe працює через `read()`/`write()`?** Він представлений file descriptors, а `read`/`write` — універсальний interface для будь-якого fd; kernel сам визначає, що за fd стоїть pipe.
6. **Які descriptors отримує child після `fork()`?** Копії **всіх** відкритих descriptors parent з тими самими номерами (0, 1, 2, обидва кінці pipe…), що вказують на ті самі відкриті ресурси.
7. **Чому закривати unused pipe ends?** EOF настає лише коли закриті всі write ends; незакритий кінець тримає pipe «живим» — reader зависає (Завдання 3). Також це запобігає витоку descriptors.
8. **Коли `read()` з pipe повертає EOF?** Коли pipe порожній і всі write ends закриті в усіх processes.
9. **Якщо parent залишить write end відкритим?** Reader (напр. `wc`) після прочитання даних не отримає EOF і заблокується назавжди, а parent у `waitpid()` чекатиме його — deadlock-подібне зависання.
10. **`dup2(oldfd, newfd)`** — робить `newfd` копією `oldfd` (закривши попередній `newfd`), так що обидва вказують на один відкритий ресурс.
11. **Як реалізується `>`?** У child: `open(file, O_WRONLY|O_CREAT|O_TRUNC)` → `dup2(fd, STDOUT_FILENO)` → `close(fd)` → `execvp()`.
12. **Чому program не має знати про redirection?** Вона просто пише у fd 1; на що він вказує — налаштовує shell. Так будь-яка програма без змін працює з терміналом, файлом чи pipe.
13. **Як побудувати `program1 | program2`?** `pipe()`; fork child 1 → `dup2(write end, 1)`, close обох кінців, exec program1; fork child 2 → `dup2(read end, 0)`, close обох кінців, exec program2; parent закриває обидва кінці й чекає обох.
14. **Descriptor першої програми** — stdout (fd 1) → write end.
15. **Descriptor другої програми** — stdin (fd 0) → read end.
16. **Signal** — асинхронне повідомлення process про подію (від kernel, іншого process чи самого себе).
17. **Signal vs pipe.** Pipe передає **дані** (byte stream), signal повідомляє про **подію** (лише номер сигналу) і може перервати normal flow будь-якої миті.
18. **`kill()`** — надсилає вказаний signal process'у; що станеться — залежить від disposition у отримувача.
19. **SIGTERM vs SIGKILL.** SIGTERM — запит на завершення, який можна перехопити (й завершитися акуратно) або проігнорувати. SIGKILL — примусове завершення kernel'ом, перехопити неможливо.
20. **Чому не можна catch SIGKILL?** Щоб у OS завжди був гарантований спосіб зупинити будь-який process; kernel обробляє його сам.
21. **SIGINT** — interrupt від терміналу (Ctrl+C) для foreground processes; default — завершення.
22. **Чому `printf()` поганий у handler?** Він не async-signal-safe: працює зі спільним stdio buffer і може використовувати locks/`malloc`. Якщо signal перервав `printf` у main code, повторний вхід у handler може зіпсувати buffer або зависнути.
23. **Async-signal-safe function** — функція, яку POSIX дозволяє безпечно викликати з signal handler, навіть якщо signal перервав будь-яке місце програми (`write`, `_exit`, `kill` …).
24. **Чому shell — user-space program?** Він лише читає команди й просить kernel через звичайні system calls (`fork`, `exec`, `pipe`…), як і будь-яка програма. Kernel керує ресурсами; shell — лише одна з можливих «оболонок», і наш `mini_shell` це доводить.
25. **`fork()` у shell** — створює новий process (копію shell), у якому буде запущена команда, щоб сам shell продовжив працювати.
26. **`exec()`** — замінює program image цього child на потрібну програму (PID, fds, cwd зберігаються).
27. **`waitpid()`** — shell чекає завершення foreground-команди, отримує її статус і не залишає zombie.
28. **Чому `cd` — built-in?** cwd — атрибут process; `chdir()` у child змінив би cwd лише child, а не shell.
29. **Чому `exit` виконує сам shell?** У child він завершив би тільки child; shell має завершити власний process.
30. **Чому не `system()`?** Він сам запускає `/bin/sh -c …`, тобто перекладає всю роботу (fork, exec, redirection, pipes) на інший shell — і ховає саме ті механізми, які ми вивчаємо.
31. **fds після `exec()`** — залишаються відкритими з тими самими номерами (якщо не мають `FD_CLOEXEC`); на цьому й тримається redirection.
32. **Як `fork`, `pipe`, `dup2` створюють pipeline?** `pipe()` дає канал, `fork()` — processes, які успадковують його кінці, `dup2()` підключає кінці до fd 1 першого і fd 0 другого, `exec()` запускає програми, що просто пишуть у stdout і читають stdin.
33. **Чому pipeline processes concurrent?** Це окремі processes, обидва запущені до будь-якого `waitpid`; scheduler виконує їх перемежовано або паралельно на різних cores, а pipe лише блокує reader, коли даних ще немає.
34. **Reader завершився, writer пише?** Kernel надсилає writer'у **SIGPIPE** (default — завершення); якщо його ігнорувати/перехопити, `write()` повертає −1 з `EPIPE`.
35. **Що закриває parent після створення pipeline?** Обидва кінці pipe (`pipefd[0]` і `pipefd[1]`), а потім «прибирає» обох children через `waitpid()`.

## 19. Висновок

- `pipe()` дає kernel-канал з двома fds; через `fork()` кінці успадковуються, і кожен process має закрити непотрібні. EOF (`read() == 0`) настає лише коли закриті **всі** write ends — інакше reader зависає в `anon_pipe_read`, що я відтворив у `pipe_no_close`.
- `dup2()` змінює, на що вказує fd 0/1, а fds переживають `exec()` — тому redirection і pipeline працюють для будь-якої програми без зміни її коду (`ls -l > file`, `ls -l | wc -l` → `21`, як у bash).
- Signal — асинхронна подія, а `kill()` лише надсилає її: SIGTERM з default-дією вбив child (signal 15), з handler'ом — child завершився сам зі статусом 7; SIGINT перехоплюється, SIGKILL — ні (exit 137).
- `mini_shell` поєднує все: `fork` + `execvp` + `waitpid` для команд, `chdir`/`exit` як built-ins, `open` + `dup2` для `>`, `pipe` + 2×`fork` + `dup2` + `close` для `|`, `SIG_IGN` у shell і `SIG_DFL` у children для Ctrl+C. strace підтверджує кожен крок: `clone`, `openat`/`dup2` у child, `execve`, `pipe2`, `close`, `wait4`, `SIGCHLD`.
- Shell — звичайна user-space програма, яка координує абстракції kernel: processes, file descriptors, pipes і signals.
