# Lab 4. Процеси, системні виклики та fork / exec / wait

**Курс:** Архітектура ЕОМ, операційні системи та системне програмування
**Виконав:** Рокітько Максим Володимирович, група КН-25

**Середовище:** Ubuntu 24.04.5 LTS, `x86_64`, GCC 13.3.0, strace 6.8.
Усі програми компілюються `gcc -Wall -Wextra <file>.c -o <file>` без попереджень. Executables не комітяться (`.gitignore`).

> PID і адреси щоразу інші — значення нижче взяті з моїх запусків. Порядок рядків виводу може залежати від scheduling і буферизації stdout (детальніше — у завданнях 5 та 6).

## Файли

| Файл | Завдання |
|------|----------|
| `process_info.c` | 1–3 — PID, PPID, `/proc` |
| `hello.c`, `output.c` | 4–5 — system calls, `printf` проти `write` |
| `fork_basic.c` | 6, 8 — перший `fork()`, strace |
| `fork_memory.c` | 7 — незалежність пам'яті |
| `wait_basic.c` | 9 — `wait()` та exit status |
| `exec_basic.c`, `exec_pid.c`, `show_pid.c` | 10 — `exec()`, той самий PID |
| `fork_exec.c` | 11 — fork + exec + wait |
| `launcher.c` | 12 — маленький launcher |
| `states.c` | 13 — стани процесу |
| `zombie.c`, `zombie_wait.c` | 14 — zombie і його усунення через `wait()` |
| `fork_tree.c` | 15 — дерево процесів для двох `fork()` |
| `process_runner.c` | фінальне завдання |

Для `exec_pid` спочатку зберіть `show_pid`: `gcc -Wall -Wextra show_pid.c -o show_pid`.

---

## 1. Program та process: PID / PPID (Завдання 1–2)

```
$ ./process_info
PID: 628
PPID: 626

$ ps -p 628                    # другий термінал
  PID TTY          TIME CMD
  628 ?        00:00:00 process_info

$ file process_info
process_info: ELF 64-bit LSB pie executable, x86-64, ...
```

Три екземпляри одного executable, запущені з одного shell:

| Instance | PID | PPID |
|---|---:|---:|
| Process 1 | 628 | 626 |
| Process 2 | 629 | 626 |
| Process 3 | 630 | 626 |

PPID 626 — це процес `bash`, з якого запускалися програми.

1. **Де executable до запуску?** На диску, як файл `process_info` (ELF) у каталозі лабораторної.
2. **PID** — унікальний номер, який ядро присвоює процесу під час створення.
3. **Чому PID — не властивість executable?** У файлі немає PID. Номер видає ОС кожному запуску; той самий файл щоразу отримує новий PID (628, 629, 630).
4. **PPID** — PID батьківського процесу, тобто того, хто створив цей процес.
5. **Parent для програми** — shell `bash` (PID 626), який виконав `fork()` + `exec()` для `./process_info`.

**Чому один executable дав три PID?** Кожен запуск — окремий процес: ОС окремо завантажила файл, створила для кожного власний адресний простір і стан, а тому й окремий PID.

**Program vs process:** program — пасивний файл з кодом і даними на диску; process — запущений екземпляр програми з PID, власною пам'яттю та станом виконання, яким керує ОС.

## 2. Аналіз `/proc/PID` (Завдання 3)

```
$ ls /proc/628
arch_status attr autogroup auxv cgroup clear_refs cmdline comm ... exe fd ... maps mem ... status ...

$ tr '\0' ' ' < /proc/628/cmdline
./process_info

$ cat /proc/628/status
Name:	process_info
State:	S (sleeping)
Pid:	628
PPid:	626

$ readlink /proc/628/exe
/home/.../lab04-processes/process_info

$ head -n 20 /proc/628/maps          # фрагмент
5589e537a000-5589e537b000 r--p 00000000 fe:00 819360   /home/.../process_info
5589e537b000-5589e537c000 r-xp 00001000 fe:00 819360   /home/.../process_info
5589e537c000-5589e537d000 r--p 00002000 fe:00 819360   /home/.../process_info
5589e537d000-5589e537e000 r--p 00002000 fe:00 819360   /home/.../process_info
5589e537e000-5589e537f000 rw-p 00003000 fe:00 819360   /home/.../process_info
558a2058c000-558a205ad000 rw-p 00000000 00:00 0        [heap]
7f3137800000-7f3137828000 r--p 00000000 fe:00 44       /usr/lib/x86_64-linux-gnu/libc.so.6
7f3137828000-7f31379b1000 r-xp 00028000 fe:00 44       /usr/lib/x86_64-linux-gnu/libc.so.6
...
```

| Інформація | Результат |
|---|---|
| Process name | `process_info` |
| PID | 628 |
| PPID | 626 (bash) |
| State | `S (sleeping)` — процес у `sleep(30)` |
| Executable | `/home/.../lab04-processes/process_info` |

В `maps` видно області з Lab 3: код програми (`r-xp`), дані (`rw-p`), `[heap]` і підключену `libc.so.6`.

1. **Чи `/proc/PID` — це сам process?** Ні. Це віртуальна файлова система: файли не лежать на диску, ядро генерує їхній вміст на льоту, коли ми читаємо. Це «вікно» в дані ядра про процес.
2. **Що відбувається після завершення?** Каталог зникає: після завершення процесу 628 `ls /proc/628` → `No such file or directory`.
3. **Чому `/proc` корисний?** Він робить внутрішній стан процесу (PID, PPID, стан, карту пам'яті, відкриті файли) видимим звичайними командами `cat`/`ls` без спеціальних інструментів.

## 3. `write()` у strace (Завдання 4–5)

```
$ strace ./hello 2>&1 | wc -l
37
$ strace -e write ./hello
write(1, "Hello from process!\n", 20Hello from process!
)   = 20
+++ exited with 0 +++
```

Повний `strace` — 37 рядків: `execve` (запуск програми), завантаження `libc` (`openat`, `mmap`…), і лише один `write` для нашого `printf`.

Розбір `write(1, "Hello from process!\n", 20) = 20`:
- `1` — file descriptor **stdout**;
- `"Hello from process!\n"` — буфер з даними (strace показує вміст за адресою);
- `20` — скільки байтів записати (19 символів + `\n`);
- `= 20` — повернене значення: скільки байтів реально записано.

Шлях: `printf()` → C library (`libc`, форматування і буфер stdout) → `write` → **system call** → ядро → stdout.

### `output.c`: `printf` проти `write`

У терміналі:

```
$ strace -e write ./output
write(1, "Output using printf\n", 20Output using printf
)   = 20
write(1, "Output using write\n", 19Output using write
)    = 19
```

Два `write` — один від `printf`, другий — наш прямий `write`. Але якщо stdout — **не термінал** (вивід у pipe):

```
$ strace -e write ./output 2>&1 >/dev/null | cat
write(1, "Output using write\n", 19)    = 19
write(1, "Output using printf\n", 20)   = 20
```

Порядок **змінився**: прямий `write` виконався одразу, а текст `printf` лежав у буфері stdio і пішов у ядро лише при завершенні програми.

**Різниця `printf` vs `write`:** `printf` — функція бібліотеки C: форматує текст і складає його в буфер у пам'яті процесу; виклик ядра відбудеться пізніше (на `\n` у терміналі, при заповненні буфера, `fflush` або `exit`). `write` — обгортка над system call: переходить у ядро одразу і передає готові байти. Тому `printf` не завжди дорівнює рівно одному `write`.

## 4. Результат `fork()` (Завдання 6)

```
$ ./fork_basic
Before fork: PID=1955
PARENT: PID=1955, child PID=1956, fork returned=1956
CHILD:  PID=1956, PPID=1955, fork returned=0
```

| | Значення |
|---|---:|
| Parent PID | 1955 |
| Child PID | 1956 |
| Child PPID | 1955 |

1. **До `fork()`** — 1 процес (`Before fork` надруковано один раз).
2. **Після успішного `fork()`** — 2 процеси.
3. **Parent отримав** PID дитини — `1956`.
4. **Child отримав** `0`.
5. **Чому один рядок дає два шляхи?** `fork()` створює копію процесу, і **обидва** процеси продовжують виконання з моменту повернення з `fork()`. Але ядро повертає їм різні значення: батькові — PID дитини (`> 0`), дитині — `0`. Наступний `if (pid == 0)` розводить їх по різних гілках.

### Чи можна передбачити порядок?

У 300 запусках у моєму середовищі (2 CPU) першим щоразу друкував `PARENT` — але **гарантувати цього не можна**. Після `fork()` це два незалежні процеси, і хто виконається першим, вирішує планувальник ОС (кількість ядер, навантаження, налаштування ядра). Наочний доказ незалежності: в одному із запусків parent завершився раніше, ніж child надрукував рядок, і child показав **`PPID=1`** — його вже «всиновив» процес з PID 1.

## 5. Значення, які повертає `fork()` (пояснення)

```
              Process (PID 1955)
                     │
              pid = fork()
                     │
        ┌────────────┴────────────┐
        ▼                         ▼
     Parent                     Child
  PID 1955                   PID 1956
  pid = 1956  (> 0)          pid = 0
  else-гілка                 if (pid == 0)
```

- **`> 0` у parent** — щоб батько знав, кого він створив: цей PID потрібен для `waitpid()`, сигналів тощо. Дітей може бути багато, тому повертається саме PID.
- **`0` у child** — дитина й так може дізнатися свій PID (`getpid()`) і PID батька (`getppid()`); `0` — це ніколи не PID реального процесу, тому однозначна ознака «я — child».
- **`-1`** — помилка, дитину не створено (у коді — `perror("fork")`).

## 6. Результат `fork_memory.c` (Завдання 7)

**Прогноз:** child не побачить 300 — після `fork()` у кожного процесу своя копія пам'яті.

```
$ ./fork_memory
Before fork: value=100, address=0x55ef48a36010
PARENT: PID=3741 value=300 address=0x55ef48a36010
CHILD:  PID=3742 value=200 address=0x55ef48a36010
```

Прогноз підтвердився: parent має `300`, child — `200`, хоча **адреса `&value` однакова** (`0x55ef48a36010`). Це **віртуальна** адреса: у кожного процесу власний віртуальний адресний простір, і ядро відображає одну й ту саму віртуальну адресу на різні фізичні сторінки. Child отримав копію пам'яті батька на момент `fork()` (Linux копіює сторінки ліниво — copy-on-write — лише коли хтось у них пише), тож зміни одного процесу не видно іншому.

### strace -f для `fork()` (Завдання 8)

```
$ strace -f -e trace=process ./fork_basic
execve("./fork_basic", ["./fork_basic"], ...) = 0
Before fork: PID=3737
clone(child_stack=NULL, flags=CLONE_CHILD_CLEARTID|CLONE_CHILD_SETTID|SIGCHLD, ...) = 3738
strace: Process 3738 attached
PARENT: PID=3737, child PID=3738, fork returned=3738
[pid  3737] exit_group(0)               = ?
[pid  3737] +++ exited with 0 +++
CHILD:  PID=3738, PPID=1, fork returned=0
exit_group(0)                           = ?
+++ exited with 0 +++
```

- **Створення child:** у trace немає рядка `fork(...)` — glibc реалізує `fork()` через system call **`clone`**, і він повертає PID дитини `3738`.
- **PID child:** `3738` (`Process 3738 attached`).
- **Завершення:** `exit_group(0)` і `+++ exited with 0 +++` для кожного процесу. Тут parent (3737) завершився першим, тому child уже показав `PPID=1` — його «всиновив» PID 1.

## 7. `wait()` та exit status (Завдання 9)

```
$ ./wait_basic
PARENT: waiting for child 3697
CHILD: working...
CHILD: finished
PARENT: child finished
PARENT: child exit status = 42
```

Програма працювала ≈ 2 с (`real 0m2.002s`) — увесь цей час parent чекав.

1. **Що робить parent під час `wait()`?** Блокується (переходить у стан очікування, не витрачає CPU), доки якийсь його child не завершиться.
2. **Чому `PARENT: child finished` не з'являється раніше?** Рядок стоїть **після** `wait()`, а `wait()` не повертається, поки child не завершився.
3. **Що означає 42?** Це **exit status** — значення, яке child повернув з `main` (`return 42`), тобто код завершення.
4. **Чи 42 — PID?** Ні. PID дитини — 3697; 42 — її код завершення.
5. **Навіщо `WIFEXITED` / `WEXITSTATUS`?** `wait()` записує в `status` закодоване ціле число з кількома полями (як завершився процес, номер сигналу тощо). `WIFEXITED(status)` перевіряє, що child завершився нормально (через `return`/`exit`, а не вбитий сигналом); `WEXITSTATUS(status)` дістає з `status` сам код (42). Без макросів сирий `status` був би 42·256 = 10752.

## 8. Результат `exec()` (Завдання 10)

```
$ ./exec_basic
Before exec: PID=3490
Hello from exec!
```

`perror("execlp")` не виконався — успішний `exec` **не повертається**: образ програми `exec_basic` (код, дані, stack) замінено програмою `echo`, і рядків після `execlp` у процесі більше просто немає. Якщо ж програму не знайдено, `exec` повертається з помилкою:

```
Before exec: PID=3706
execlp: No such file or directory
```

**Перевірка PID** (`exec_pid.c` запускає `show_pid`):

```
$ ./exec_pid
Before exec: PID=3491
New program PID=3491
```

| | PID |
|---|---:|
| Before exec | 3491 |
| After exec | 3491 |

| Після успішного `exec()` | |
|---|---|
| new process? | **NO** |
| new program? | **YES** |
| same PID? | **YES** |

## 9. Схема fork → exec → wait (Завдання 11)

```
$ ./fork_exec
PARENT: PID=3524
PARENT: created child PID=3525
CHILD before exec: PID=3525
Program started by child
PARENT: child completed
```

```
           Parent (PID 3524)
                 │
               fork()
                 │
      ┌──────────┴───────────┐
      │                      │
   Parent                 Child (PID 3525)
      │                      │
      │                 exec("echo")   ← той самий PID 3525, нова програма
      │                      │
   wait()  ……чекає……     echo друкує
      │                      │
      │                    exit(0)
      │◄─────────────────────┘   status передано parent
      │
   "child completed" — continue
```

- **`fork()`** → створює новий процес — копію батька (child, PID 3525).
- **`exec()`** → у child замінює програму: замість коду `fork_exec` починає виконуватися `echo`; PID не змінюється.
- **`wait()`** → parent блокується до завершення child, забирає його exit status і лише потім продовжує.

### Launcher (Завдання 12)

```
$ ./launcher date
Started child PID=3710
Fri Dec 18 22:24:15 EET 2026
Child exit status: 0
$ ./launcher whoami
Started child PID=3714
root
Child exit status: 0
$ ./launcher uname
Started child PID=3718
Linux
Child exit status: 0
$ ./launcher nosuchprogram
Started child PID=3722
execlp: No such file or directory
Child exit status: 1
```

(`whoami` показує користувача середовища — у Codespaces це буде `codespace`.) Launcher реалізує ядро поведінки shell: отримати ім'я програми → `fork()` → у child `exec()` → у parent `waitpid()` → показати результат.

## Process states (Завдання 13)

```
$ ./states
PID=3723
$ ps -o pid,ppid,state,time,cmd -p 3723
  PID  PPID S     TIME CMD
 3723  3684 S 00:00:00 ./states
$ grep State /proc/3723/status
State:	S (sleeping)
```

Під час `sleep()` процес **не використовує CPU** (`TIME 00:00:00`, у `/proc/PID/stat` `utime=0 stime=0`) і перебуває в стані **S — sleeping (waiting)**, а не running. Він нічого не обчислює — лише чекає таймер. ОС не дає йому процесорного часу: доки таймер не спрацював, процесу немає чого виконувати, і CPU краще віддати іншим процесам. Коли таймер спрацює, ядро переведе процес у стан ready, і планувальник знову дасть йому CPU.

## 10. Результат zombie experiment (Завдання 14)

```
$ ./zombie
PARENT: PID=3558, child=3560
PARENT: sleeping without wait()
CHILD: PID=3560, exiting now

$ ps -o pid,ppid,state,cmd -p 3560        # другий термінал
  PID  PPID S CMD
 3560  3558 Z [zombie] <defunct>
$ grep -E "Name|State|PPid" /proc/3560/status
Name:	zombie
State:	Z (zombie)
PPid:	3558
```

Child уже завершився (`exiting now`), але залишився в таблиці процесів зі станом **Z (zombie)** і позначкою `<defunct>`: parent спить і не викликав `wait()`, тож exit status ніхто не забрав.

**З `wait(NULL)`** (`zombie_wait.c`):

```
$ ./zombie_wait
CHILD: PID=3730, exiting now
PARENT: PID=3728, child=3730
PARENT: child status collected, sleeping
$ ps -o pid,ppid,state,cmd --ppid 3728                          # дітей немає — zombie не залишився
  PID  PPID S CMD
```

Після `wait()` запис про child повністю видалено, хоча parent так само спить 60 с.

Додаткове спостереження: коли я завершив parent zombie-процесу (`kill <PID parent>`), zombie-дитина отримала **PPID 1** — осиротілі процеси переходять до PID 1, який має забрати їхній статус (у звичайній системі init/systemd робить це одразу).

## 11. Process tree для двох `fork()` (Завдання 15)

**Прогноз:** `printf` виконається **4 рази**: перший `fork()` дає 2 процеси, кожен з них робить другий `fork()` → 4.

```
$ ./fork_tree
PID=3615 PPID=3614
PID=3617 PPID=3615
PID=3618 PPID=3615
PID=3619 PPID=3617
```

```
P  3615   (запущений з shell 3614)
├── fork #1 ──► A  3617
│                └── fork #2 ──► C  3619
└── fork #2 ──► B  3618
```

Прогноз підтвердився: 4 рядки. Батько P робить обидва `fork()` (дітей A і B), A після першого `fork()` виконує ще й другий (дитина C), B і C більше нічого не створюють.

**Три `fork()`** (тимчасова версія з трьома викликами): 8 рядків `PID=...` → 2³ = 8 процесів, як і прогнозувалося.

## 12. Аналіз `process_runner`

```
$ ./process_runner date
Parent PID: 3654
Creating child...
Parent: child PID is 3655
Child PID: 3655
Child PPID: 3654
Executing: date
Fri Dec 18 22:22:28 EET 2026
Child 3655 completed
Exit status: 0
Parent continues
```

Програма виконує всі 10 вимог: показує PID parent → `fork()` → у child PID і PPID → `execvp()` переданої програми → у parent PID child → `waitpid()` → як завершився child → exit status → `Parent continues` → обробка помилок. Додатково підтримує аргументи (`./process_runner ls -l hello.c`), повторює `waitpid` при `EINTR` і розпізнає завершення сигналом:

| Сценарій | Результат |
|---|---|
| `./process_runner date` | `Exit status: 0` |
| `./process_runner false` | `Exit status: 1` |
| `./process_runner no_such_program` | `exec no_such_program failed: No such file or directory` → `Exit status: 127` (як у shell для «command not found») |
| `./process_runner sh -c 'kill -TERM $$'` | `Child was terminated by signal 15 (Terminated)` |
| `./process_runner` | `Usage: ./process_runner PROGRAM [ARGS...]`, exit code 1 |

Важлива деталь: перед `fork()` виконано `fflush(stdout)`. Інакше невиведений вміст буфера stdio скопіювався б у child разом з пам'яттю і надрукувався б двічі.

### strace фінальної програми

`strace -f -e trace=process ./process_runner date` — три ключові фрагменти:

**1. Створення process:**
```
clone(child_stack=NULL, flags=CLONE_CHILD_CLEARTID|CLONE_CHILD_SETTID|SIGCHLD, ...) = 3681
strace: Process 3681 attached
```

**2. Запуск нового program image** (`execvp` шукає `date` по каталогах `PATH`, доки не знайде):
```
[pid  3681] execve("/usr/local/bin/date", ["date"], ...) = -1 ENOENT (No such file or directory)
[pid  3681] execve("/usr/sbin/date", ["date"], ...) = -1 ENOENT (No such file or directory)
[pid  3681] execve("/usr/bin/date", ["date"], ...) = 0
```

**3. Очікування й завершення child:**
```
[pid  3680] wait4(3681,  <unfinished ...>
[pid  3681] exit_group(0)               = ?
[pid  3681] +++ exited with 0 +++
<... wait4 resumed>[{WIFEXITED(s) && WEXITSTATUS(s) == 0}], 0, NULL) = 3681
--- SIGCHLD {si_signo=SIGCHLD, si_code=CLD_EXITED, si_pid=3681, si_status=0, ...} ---
```

Зіставлення: `fork()` у C → `clone` у ядрі; `execvp()` → `execve`; `waitpid()` → `wait4`; завершення child → `exit_group` + сигнал `SIGCHLD` батькові. Назви в C API і системних викликах ядра не завжди збігаються.

---

## 13. Відповіді на контрольні питання

1. **Program vs process.** Program — файл з кодом і даними на диску. Process — запущений екземпляр програми: PID, адресний простір, стан, ресурси під керуванням ОС.
2. **PID** — унікальний ідентифікатор процесу, який видає ядро.
3. **PPID** — PID батьківського процесу, що створив цей.
4. **Чому один executable — кілька PID?** Кожен запуск створює окремий процес із власним PID і пам'яттю (628, 629, 630 для одного `process_info`).
5. **`/proc/PID`** — віртуальний каталог, через який ядро показує стан процесу: `status`, `cmdline`, `exe`, `maps`, `fd`. Зникає після завершення процесу.
6. **System call** — запит програми до ядра ОС на дію, яку не можна виконати у user mode (вивід, файли, створення процесів): `write`, `clone`, `execve`, `wait4`.
7. **Function call vs system call.** Звичайний виклик — перехід усередині процесу в user mode (`call`). System call — перемикання процесора в режим ядра через спеціальну інструкцію (`syscall`), ядро виконує дію й повертає результат. Це дорожче і проходить через межу user/kernel.
8. **strace** — показує системні виклики процесу: аргументи й повернені значення (`write(1, "...", 20) = 20`).
9. **`fork()`** — створює новий процес (child) — копію поточного; обидва продовжують з місця виклику.
10. **Після одного успішного `fork()`** — 2 процеси.
11. **Чому 0 у child?** Щоб child розпізнав себе: 0 не буває PID реального процесу, а свій PID і PID батька child може отримати через `getpid()`/`getppid()`.
12. **Parent отримує** PID створеної дитини (або −1 при помилці).
13. **Спільна `value`?** Ні — у кожного своя копія (parent 300, child 200).
14. **Чому однакові віртуальні адреси ≠ спільна пам'ять?** У кожного процесу власний віртуальний адресний простір; MMU і таблиці сторінок ядра відображають ту саму віртуальну адресу на різні фізичні сторінки.
15. **`exec()`** — замінює програму в поточному процесі: завантажує новий executable (код, дані, stack) і починає його з початку.
16. **Чи створює `exec()` новий процес?** Ні.
17. **PID після `exec()`** — той самий (3491 → 3491).
18. **`wait()`** — дочекатися завершення child, отримати його exit status і прибрати запис про нього (не допустити zombie).
19. **Exit status** — код завершення процесу (`return 42`, `exit(1)`); 0 зазвичай означає успіх.
20. **Zombie** — процес, що вже завершився, але parent ще не забрав його статус через `wait()`; лишається лише запис у таблиці процесів (стан `Z`, `<defunct>`).
21. **Чи zombie виконує інструкції?** Ні — виконання завершене, CPU не використовується, пам'ять звільнена; залишився лише PID і статус.
22. **Ready / Running / Waiting.** Running — процес зараз виконується на CPU. Ready — готовий виконуватися, чекає, поки планувальник дасть CPU. Waiting (sleeping) — чекає події (таймер, ввід-вивід, завершення child) і не може виконуватися, навіть якщо CPU вільний.
23. **Чому порядок parent/child не гарантований?** Після `fork()` це два незалежні процеси; хто і коли отримає CPU, вирішує планувальник (кількість ядер, навантаження), а не порядок рядків у коді.
24. **Зв'язок із shell.** Shell для кожної команди робить `fork()`, у child — `exec()` програми, а сам виконує `wait()` і показує наступний prompt. Наш `launcher` і `process_runner` — спрощена версія цього.

## 14. Висновок

- Executable — файл на диску; process — його запущений екземпляр з PID, PPID і власним адресним простором; один файл дав три процеси з різними PID.
- `/proc/PID` робить стан процесу видимим (`State: S`, `Z`, карта пам'яті) і зникає разом із процесом.
- Програма спілкується з ядром через system calls: `printf` → буфер stdio → `write(1, ..., 20)`. Буферизація може змінити порядок виводу — у pipe `write` випередив `printf`.
- `fork()` (у ядрі — `clone`) створює копію процесу і повертає різні значення: PID дитини батькові, 0 дитині. Пам'ять незалежна: однакова віртуальна адреса `&value`, але різні значення 300 і 200.
- `exec()` (у ядрі — `execve`) не створює процес, а замінює програму — PID лишається тим самим.
- `wait()` синхронізує parent з child і повертає exit status (42); без нього завершений child стає zombie (`Z <defunct>`).
- Ланцюжок **fork → exec → wait** — основа роботи shell; `process_runner` реалізує його з обробкою помилок, exit status і сигналів.
