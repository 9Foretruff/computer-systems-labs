# Lab 6. Віртуальна пам'ять, File Descriptors та I/O

**Курс:** Архітектура ЕОМ, операційні системи та системне програмування
**Виконав:** Рокітько Максим Володимирович, група КН-25

**Середовище:** Ubuntu 24.04.5 LTS, `x86_64`, GCC 13.3.0, strace 6.8, `getconf PAGE_SIZE` → `4096`.
Усі програми компілюються без попереджень:

```bash
gcc -Wall -Wextra program.c -o program
```

Executables, згенеровані тестові файли (`input.txt`, `output.txt`, `example.txt`, `normal.txt`, `source.txt`, `destination.txt`, копії) і core dumps не комітяться — див. `.gitignore`. Адреси та PID змінюються між запусками (ASLR); нижче — значення з моїх запусків.

## Файли

| Файл | Завдання |
|------|----------|
| `memory_layout.c` | 1 — адреси code/data/heap/stack |
| `memory_maps.c` | 2 — `/proc/PID/maps` |
| `page_size.c` | 3 — page size |
| `heap_growth.c` | 4 — VmSize / VmRSS |
| `invalid_memory.c` | 5–6 — invalid access, SIGSEGV |
| `standard_fds.c`, `fd_observer.c` | 7 — fd 0/1/2 |
| `open_file.c` | 8 — `open()` → fd 3 |
| `write_file.c` | 9 — `write()` |
| `read_file.c` | 10, 13 — цикл `read()` + strace |
| `file_offset.c` | 11 — file offset |
| `file_offset_lseek.c` | 12 — `lseek()` |
| `streams.c` | 14 — stdout vs stderr |
| `buffering.c` | 15 — `printf()` vs `write()` |
| `buffering_fflush.c` | 16 — те саме з `fflush(stdout)` |
| `file_copy.c` | фінальне завдання |

Невеликі доповнення до коду із завдання: `open_file.c` додатково друкує PID (щоб знайти `/proc/PID/fd`), а `file_offset_lseek.c` друкує поточний offset через `lseek(fd, 0, SEEK_CUR)`.

Тестові файли створюються так:

```bash
printf 'Computer Systems\nOperating Systems\n' > input.txt
printf 'Operating Systems\nComputer Architecture\n' > source.txt
```

---

# Частина I. Virtual Memory

## 1. Таблиця адрес `memory_layout.c` (Завдання 1)

| Об'єкт | Run 1 | Run 2 | Run 3 |
|---|---|---|---|
| function | `0x561e8afb01c9` | `0x5614746a51c9` | `0x55ef5ba091c9` |
| initialized global | `0x561e8afb3010` | `0x5614746a8010` | `0x55ef5ba0c010` |
| uninitialized global | `0x561e8afb301c` | `0x5614746a801c` | `0x55ef5ba0c01c` |
| static | `0x561e8afb3014` | `0x5614746a8014` | `0x55ef5ba0c014` |
| heap allocation | `0x561ec5baa2a0` | `0x56148133a2a0` | `0x55ef6f5f62a0` |
| local variable | `0x7ffe3915bbbc` | `0x7ffcb3f6b1fc` | `0x7ffcc9bf4f3c` |

### Аналіз адрес (п. 5)

1. **Які адреси близькі?** `function`, обидві globals і `static` — відстань між ними кілька KB: `function` (`…b01c9`) і globals (`…b3010`) різняться на `0x2e47` ≈ 11.6 KB. Globals узагалі сусідні: `initialized` `…010` і `static` `…014` лежать у `.data` впритул (int = 4 bytes), а `uninitialized` `…01c` — одразу за ними, у `.bss`.
2. **Чи схожа heap address на globals?** Частково: префікс `0x56…`/`0x55…` такий самий (heap лежить «над» програмою), але вона на десятки–сотні MB далі (`0x561ec5baa2a0 − 0x561e8afb3010` ≈ 940 MB) — між кінцем програми та heap ядро ставить випадковий проміжок.
3. **Чи stack в іншій області?** Так — `0x7ffe…`/`0x7ffc…`, на самому верху user-space адрес, дуже далеко від code/data/heap.
4. **Чи адреси однакові між запусками?** Ні — змінюються в кожному запуску через **ASLR** (Address Space Layout Randomization). Але **молодші 12 біт** (`…1c9`, `…010`, `…2a0`) не змінюються: рандомізується лише початок регіону, і він завжди вирівняний на page (4096 = `0x1000`). Для перевірки — запуск без ASLR (`setarch -R ./memory_layout`) дає «класичні» `0x5555555551c9`, `0x555555558010`, …

Висновок: усі надруковані значення — **virtual addresses** в address space process, а не physical RAM addresses. Порядок регіонів (code → data → heap … stack) отримано на x86-64 Linux з PIE-executable; на іншій architecture/loader він може відрізнятися.

## 2. Зіставлення з `/proc/PID/maps` (Завдання 2)

```
$ ./memory_maps
PID: 574
main:   0x55b526c53229
global: 0x55b526c56010
heap:   0x55b549ed72a0
stack:  0x7ffffb518f0c

$ cat /proc/574/maps          # другий термінал
55b526c52000-55b526c53000 r--p 00000000 fe:00 819452  /.../memory_maps
55b526c53000-55b526c54000 r-xp 00001000 fe:00 819452  /.../memory_maps
55b526c54000-55b526c55000 r--p 00002000 fe:00 819452  /.../memory_maps
55b526c55000-55b526c56000 r--p 00002000 fe:00 819452  /.../memory_maps
55b526c56000-55b526c57000 rw-p 00003000 fe:00 819452  /.../memory_maps
55b549ed7000-55b549ef8000 rw-p 00000000 00:00 0       [heap]
7f3447a00000-7f3447a28000 r--p 00000000 fe:00 44      /usr/lib/x86_64-linux-gnu/libc.so.6
7f3447a28000-7f3447bb1000 r-xp 00028000 fe:00 44      /usr/lib/x86_64-linux-gnu/libc.so.6
7f3447bb1000-7f3447c00000 r--p 001b1000 fe:00 44      /usr/lib/x86_64-linux-gnu/libc.so.6
7f3447c00000-7f3447c04000 r--p 001ff000 fe:00 44      /usr/lib/x86_64-linux-gnu/libc.so.6
7f3447c04000-7f3447c06000 rw-p 00203000 fe:00 44      /usr/lib/x86_64-linux-gnu/libc.so.6
...
7f3447da5000-7f3447da7000 r-xp 00000000 00:00 0       [vdso]
7f3447da7000-7f3447da8000 r--p 00000000 fe:00 42      /usr/lib/x86_64-linux-gnu/ld-linux-x86-64.so.2
7f3447da8000-7f3447dd3000 r-xp 00001000 fe:00 42      /usr/lib/x86_64-linux-gnu/ld-linux-x86-64.so.2
...
7ffffb4f9000-7ffffb51f000 rw-p 00000000 00:00 0       [stack]
```

| Адреса з програми | Mapping | Права | Що це |
|---|---|---|---|
| `main` `0x55b526c53229` | `55b526c53000-55b526c54000` | `r-xp` | code executable (`.text`) |
| `global` `0x55b526c56010` | `55b526c56000-55b526c57000` | `rw-p` | data executable (`.data`/`.bss`) |
| `heap` `0x55b549ed72a0` | `55b549ed7000-55b549ef8000` | `rw-p` | `[heap]` |
| `stack` `0x7ffffb518f0c` | `7ffffb4f9000-7ffffb51f000` | `rw-p` | `[stack]` |
| — | `7f3447a…` / `7f3447da7…` | `r-xp` тощо | shared libraries `libc.so.6`, `ld-linux` |

Перевірка діапазонів (start ≤ address < end):
- heap: `55b549ed7000 ≤ 55b549ed72a0 < 55b549ef8000` ✔ — allocation всередині `[heap]` (на зсуві `0x2a0` від початку; розмір heap — `0x21000` = 132 KB, стільки malloc попросив у ядра одразу);
- stack: `7ffffb4f9000 ≤ 7ffffb518f0c < 7ffffb51f000` ✔ — `local` всередині `[stack]`, ближче до верхньої межі (stack росте вниз);
- `main` і `global` — у mappings самого файла `memory_maps`.

Межі всіх mappings закінчуються на `000` — вони вирівняні по 4 KB pages.

### Memory permissions (п. 9)

`r` — read, `w` — write, `x` — execute, `p` — private (copy-on-write, зміни не потрапляють у файл і не видно іншим processes). Executable розбитий на кілька mappings з різними правами: заголовки `r--`, code `r-x`, read-only data (`.rodata`, після relocation) `r--`, змінні `rw-`.

- **Чому code не обов'язково writable?** Program code не повинен змінюватися під час виконання. Якщо code — `r-x`, то помилковий запис (bug, buffer overflow) не зможе непомітно зіпсувати instructions, а атакувальник не зможе переписати існуючий code. Спроба запису → fault → SIGSEGV.
- **Чому data не обов'язково executable?** У data/heap/stack лежать дані, у тому числі ті, що прийшли ззовні (input, мережа). Якщо ці сторінки `rw-` без `x` (NX bit), CPU відмовиться виконувати їх як instructions — це блокує класичну атаку «записати shellcode у buffer і перейти на нього».

Принцип **W^X**: page або writable, або executable, але не обидва. Це і є memory protection: права задаються для кожної page у page tables, а MMU перевіряє їх при кожному доступі.

## 3. Page size (Завдання 3)

```
$ getconf PAGE_SIZE
4096
$ ./page_size
Page size: 4096 bytes
```

Фактичний page size — **4096 bytes (4 KiB)**.

### Page number та offset (п. 11)

`4096 = 2^12`, тож offset — це молодші 12 біт адреси (останні 3 hex-цифри), а page number — усе інше:

| Змінна (Run 1) | Virtual address | Virtual page number (`A / 4096`) | Offset (`A % 4096`) |
|---|---|---|---|
| initialized global | `0x561e8afb3010` | `0x561e8afb3` | `0x010` = 16 |
| heap allocation | `0x561ec5baa2a0` | `0x561ec5baa` | `0x2a0` = 672 |
| local (stack) | `0x7ffe3915bbbc` | `0x7ffe3915b` | `0xbbc` = 3004 |

```
0x561e8afb3010
  └────┬────┘└┬┘
  page number  offset
  0x561e8afb3  0x010
```

MMU через page table перетворює `0x561e8afb3` на номер physical frame, а offset `0x010` переносить без змін. Тому offset однаковий у всіх трьох запусках (`…010`): ASLR зсуває регіони на цілу кількість pages.

## 4. VmSize / VmRSS до і після touching memory (Завдання 4)

```
$ ./heap_growth
PID: 585
Allocated 104857600 bytes
Address: 0x7f80e4dff010
Press Enter to touch memory...
```

| Значення з `/proc/585/status` | До запису | Після запису в кожну page |
|---|---:|---:|
| `VmSize` (весь virtual address space) | 105116 kB | 105116 kB |
| `VmData` (дані + heap + anonymous mmap) | 102628 kB | 102628 kB |
| `VmRSS` (реально у physical RAM) | **1740 kB** | **104136 kB** |
| `RssAnon` (anonymous pages у RAM) | 132 kB | 102528 kB |

Аналіз:
- Одразу після `malloc(100 MB)` **VmSize** вже включає ці 100 MB (~102 400 kB), а **VmRSS** — лише 1.7 MB (сама програма й бібліотеки). Ядро лише **зарезервувало virtual address range**, але не дало йому physical frames.
- Після запису по одному байту в кожну 4 KB page (25 600 pages) **VmSize не змінився**, а **VmRSS виріс на ~100 MB**. Кожен перший запис у page спричиняв **page fault**, і ядро саме в цей момент виділяло physical frame (**demand paging**). Це «нормальні» page faults — програма їх навіть не помічає.
- Цікава деталь: адреса `0x7f80e4dff010` — не в `[heap]`, а в області `0x7f…`. Для великих блоків (≥128 KB за замовчуванням) glibc `malloc` бере пам'ять через `mmap()` як окремий anonymous mapping (`7f80e4dff000-7f80eb200000 rw-p` у maps), а не розширює `[heap]` через `brk`.

Отже, `malloc(N)` ≠ «N байт physical RAM зайнято»: virtual allocation і фактичне використання RAM — різні речі.

## 5. Invalid memory access (Завдання 5–6)

```
$ ./invalid_memory
About to access invalid memory
Segmentation fault
$ echo $?
139
```

Рядок `You should not normally see this` не надрукувався. Exit code 139 = 128 + 11, де 11 — номер сигналу **SIGSEGV**.

```
$ strace ./invalid_memory
...
write(1, "About to access invalid memory\n", 31) = 31
--- SIGSEGV {si_signo=SIGSEGV, si_code=SEGV_MAPERR, si_addr=NULL} ---
+++ killed by SIGSEGV +++
```

- `si_addr=NULL` — адреса, за якою намагалися писати (0);
- `si_code=SEGV_MAPERR` — за цією адресою **взагалі немає mapping** (у maps нічого не починається з 0 — найнижча сторінка навмисно лишається незмепленою).

Після `write` немає жодного system call: process не «попросив» ядро нічого зробити — ядро саме втрутилося, коли MMU не змогла виконати translation.

```
*pointer = 42          (mov DWORD PTR [rax], 42, rax = 0)
     │
     ▼
MMU: virtual page 0 — немає в page table
     │
     ▼
Page fault → Kernel: адреса не належить жодному mapping process
     │
     ▼
Kernel надсилає SIGSEGV → process завершено
```

1. **Чому OS не дозволяє писати за адресою 0?** Адреса 0 — це `NULL`, «вказівник у нікуди». Page 0 навмисно не змеплена, щоб кожне розіменування NULL pointer (дуже поширена помилка) одразу падало, а не тихо псувало якісь дані.
2. **Як це захищає систему?** Process може звертатися лише до своїх mappings і лише з дозволеними правами. Помилковий чи зловмисний запис не потрапить у пам'ять іншого process або ядра: MMU зупиняє його апаратно ще до доступу до RAM, а ядро завершує лише винний process — решта системи працює далі.
3. **Чи Segmentation fault означає, що RAM зламана?** Ні. Це програмна помилка: доступ до virtual address, якої немає в address space process (або без потрібних прав). RAM тут ні до чого — до неї звернення навіть не дійшло.

Висновок: memory protection забезпечують разом hardware (MMU, права в page tables) і OS (обробник page fault, сигнали); некоректний доступ не перетворюється на довільний запис у чужу пам'ять.

---

# Частина II. File Descriptors та I/O

## 6. `/proc/PID/fd` (Завдання 7)

```
$ ./standard_fds
STDIN  = 0
STDOUT = 1
STDERR = 2

$ ./fd_observer
PID: 629
$ ls -l /proc/629/fd        # другий термінал
0 -> /dev/pts/0
1 -> /dev/pts/0
2 -> /dev/pts/0
```

## 7. Пояснення 0 / 1 / 2

| fd | Ім'я | Куди підключений у моєму середовищі |
|---|---|---|
| 0 | stdin | `/dev/pts/0` |
| 1 | stdout | `/dev/pts/0` |
| 2 | stderr | `/dev/pts/0` |

`/dev/pts/0` — це **pseudo-terminal** (PTY), а не фізичний термінал: його створює terminal emulator (у Codespaces — термінал VS Code у браузері, у Codespace номер може бути інший, наприклад `/dev/pts/1`). Усі три descriptors вказують на той самий PTY: з нього читаємо клавіатуру й у нього ж пишемо output і помилки.

Що це залежить від запуску, видно, якщо стартувати програму у фоні з redirection (`./fd_observer > out.txt 2>&1 &` у неінтерактивному shell):

```
0 -> /dev/null
1 -> /tmp/fo.txt
2 -> /tmp/fo.txt
```

Код програми той самий — змінилося лише, на що shell налаштував descriptors перед `exec`.

## 8. Результат `open_file.c` (Завдання 8)

```
$ ./open_file
PID: 640
Opened file descriptor: 3

$ ls -l /proc/640/fd
0 -> /dev/pts/1
1 -> /dev/pts/1
2 -> /dev/pts/1
3 -> /home/.../lab06-memory-io/example.txt
```

0, 1, 2 уже зайняті, а `open()` повертає **найменший вільний** descriptor — тому 3. Але код не повинен на це покладатися: якби, наприклад, fd 0 був закритий, `open()` повернув би 0. Цікаво, що в strace видно, як fd 3 до цього вже використовувався й звільнявся динамічним loader'ом (`openat("/etc/ld.so.cache") = 3`, `close(3)`, `openat("libc.so.6") = 3`, `close(3)`) — і знову повторно виданий нашому `open()`.

## 9. Pathname vs file descriptor

```
"example.txt"   ── pathname: рядок, ім'я у filesystem namespace
      │
      │ open("example.txt", O_WRONLY|O_CREAT|O_TRUNC, 0644)
      ▼
   Kernel: шукає файл за шляхом, перевіряє права, створює open-file state
           (режим доступу, offset), записує його в fd table process
      │
      ▼
     fd 3   ── маленьке ціле число, індекс у fd table цього process
```

- **Pathname** — назва файла в директоріях; потрібна лише один раз — у `open()`.
- **File descriptor** — handle на вже відкритий ресурс, має сенс лише всередині конкретного process (у іншого process fd 3 — щось зовсім інше). Далі `read`/`write`/`close` працюють тільки з ним.
- Сам файл — ні те, ні інше: це дані й metadata на диску. Один файл може мати кілька pathnames (hard links) і бути відкритим через кілька fds.

### `write()` (Завдання 9)

```
$ ./write_file
Requested: 19 bytes
Written:   19 bytes
$ cat output.txt
Hello from write()
```

```
message[] = "Hello from write()\n"   (stack main, virtual memory process)
    │
    │ write(fd = 3, buffer = message, size = 19)
════════════════════════════  system call boundary
    ▼
 Kernel: fd 3 → open file output.txt; копіює 19 bytes з user buffer
    │
    ▼
 output.txt (page cache → диск)
```

1. **Де `message`?** Локальний масив `main` → у stack main thread, тобто у virtual memory process (19 символів + `'\0'`; `strlen` не рахує `'\0'`, тому у файл він не потрапляє).
2. **`fd`** — descriptor відкритого `output.txt` (тут 3).
3. **`size`** — скільки bytes записати, починаючи з адреси buffer (19).
4. **Що повертає `write()`?** Кількість **фактично записаних** bytes (тут 19), або `-1` при помилці (причина — в `errno`). Значення може бути **менше** за `size` — partial write.

### `read()` (Завдання 10)

```
$ ./read_file
Computer Systems
Operating Systems
```

Файл — 35 bytes, buffer — 16, тож знадобилося три `read()` з даними та один, що повернув 0 (EOF). `read()` повертає: `> 0` — скільки bytes прочитано; `0` — end of file; `-1` — помилка.

## 10. File offset та `lseek()` (Завдання 11–12)

**Прогноз:** другий `read()` не прочитає ті самі 5 bytes — kernel зберігає поточну позицію, і вона зсунеться на 5.

```
$ ./file_offset
First:  [Compu]
Second: [ter S]
```

Прогноз підтвердився.

```
offset 0               offset 5               offset 10
▼                      ▼                      ▼
C  o  m  p  u  t  e  r     S  y  s  t  e  m  s \n ...
└── read #1 ──┘└── read #2 ──┘
```

З `lseek(fd, 0, SEEK_SET)` між читаннями:

```
$ ./file_offset_lseek
First:  [Compu]
Offset after first read: 5
Offset after lseek:      0
Second: [Compu]
```

`lseek` повернув offset на початок, тож другий `read()` знову прочитав `Compu`.

**Sequential vs random access.** Sequential — дані читаються підряд, кожен `read()` продовжує з місця попереднього (offset рухається автоматично). Random access — програма сама обирає позицію через `lseek()` (на початок, вперед, назад, на конкретний байт) і читає будь-яку частину файла в будь-якому порядку. `lseek` працює для regular files; для pipe чи terminal (там немає «позиції») він повертає помилку `ESPIPE`.

## 11. strace для I/O (Завдання 13)

```
$ strace -e trace=openat,read,write,close ./read_file
openat(AT_FDCWD, "/etc/ld.so.cache", O_RDONLY|O_CLOEXEC) = 3      ┐ dynamic loader
close(3)                                = 0                        │ завантажує libc
openat(AT_FDCWD, "/lib/x86_64-linux-gnu/libc.so.6", ...) = 3       │
read(3, "\177ELF\2\1\1\3..."..., 832)   = 832                      │
close(3)                                = 0                        ┘
openat(AT_FDCWD, "input.txt", O_RDONLY) = 3          ← open("input.txt", O_RDONLY)
read(3, "Computer Systems", 16)         = 16         ← read(fd, buffer, 16)
write(1, "Computer Systems", 16)        = 16         ← write(STDOUT_FILENO, …)
read(3, "\nOperating Syste", 16)        = 16
write(1, "\nOperating Syste", 16)       = 16
read(3, "ms\n", 16)                     = 3          ← лишилося 3 bytes
write(1, "ms\n", 3)                     = 3
read(3, "", 16)                         = 0          ← EOF → вихід з while
close(3)                                = 0          ← close(fd)
+++ exited with 0 +++
```

Кожному виклику в C відповідає рівно один system call. `open()` у glibc реалізований через system call `openat` (з `AT_FDCWD` — «відносно поточного каталогу»).

## 12. stdout / stderr redirection (Завдання 14)

```
$ ./streams
Normal output
Error output

$ ./streams > normal.txt
Error output

$ cat normal.txt
Normal output
```

- **Normal output** (fd 1) потрапив у файл `normal.txt` і на екран не вийшов.
- **Error output** (fd 2) залишився на терміналі — `>` перенаправляє лише stdout.

Програма в обох випадках робить `write(1, …)` і `write(2, …)`. Shell перед `exec` відкрив `normal.txt` і зробив так, щоб fd 1 вказував на нього:

```
без redirection:          ./streams > normal.txt:
fd 1 → /dev/pts/0         fd 1 → normal.txt
fd 2 → /dev/pts/0         fd 2 → /dev/pts/0
```

Код не змінювався — програма навіть не знає, що пише у файл. Окремий stderr потрібен саме для цього: помилки видно, навіть коли звичайний output перенаправлено (`./streams 2> err.txt` зробив би навпаки).

## 13. Buffering до і після `fflush` (Завдання 15–16)

**Без `fflush` (`buffering.c`):**

```
$ ./buffering
DABC
$ strace -e write ./buffering
write(1, "D", 1)                        = 1
write(1, "ABC", 3)                      = 3
+++ exited with 0 +++
```

- Три `printf` **не** дали трьох `write`. Вони лише склали `A`, `B`, `C` у **stdio buffer** у пам'яті process. Рядки без `\n`, тож навіть на терміналі (line buffering) flush не стався.
- `write(1, "D", 1)` пішов у kernel **одразу** — і `D` з'явився першим.
- Buffer `"ABC"` вивантажився **одним** `write(…, 3)` лише при завершенні програми (`return` з `main` → `exit()` → flush усіх `FILE *`).

Тобто порядок у коді (A B C D) ≠ порядок зовнішнього I/O (D A B C).

**З `fflush(stdout)` (`buffering_fflush.c`):**

```
$ ./buffering_fflush
ABCD
$ strace -e write ./buffering_fflush
write(1, "ABC", 3)                      = 3
write(1, "D", 1)                        = 1
+++ exited with 0 +++
```

`fflush(stdout)` примусово викликав `write()` для всього, що накопичилося в stdio buffer, **до** нашого прямого `write`. Порядок відновився. Так само (`fflush` перед `fork`/`exec`) ми робили в Lab 4, щоб buffer не продублювався в child і не загубився при `exec`.

```
printf("A") printf("B") printf("C")           write(1,"D",1)
          │                                          │
          ▼                                          │
   stdio buffer [A B C]  ── fflush / exit ──┐        │
                                            ▼        ▼
                                        write()   (одразу)
                                            │        │
════════════════════════════════════════════╪════════╪════
                                          Kernel → fd 1
```

Кількість `write` однакова (2) в обох випадках — змінюється лише **момент**, коли stdio buffer передається в kernel.

---

## 14. `file_copy`: реалізація та перевірка

Програма використовує лише `open()`, `read()`, `write()`, `close()`; `fprintf`/`perror` — тільки для повідомлень про помилки.

Ключові рішення:
- **Partial write:** функція `write_all()` викликає `write()` у циклі, зсуваючи pointer `buffer + total_written`, доки не будуть записані **всі** `bytes_read` bytes. Одного `write()` замало: він має право записати менше, ніж просили (сигнал, pipe, socket, диск майже заповнений).
- **Цикл читання:** `while ((bytes_read = read(...)) > 0)`, після циклу окремо перевіряється `bytes_read == -1`.
- **Без витоку descriptors:** якщо `open` destination не вдався — спершу `close(source)`, потім вихід.
- **Помилки `close()`** перевіряються для обох файлів — для destination це важливо: деякі помилки запису можуть проявитися лише при закритті.
- Destination: `O_WRONLY | O_CREAT | O_TRUNC, 0644` — створити або обрізати до 0.

### Текстовий файл

```
$ printf 'Operating Systems\nComputer Architecture\n' > source.txt
$ ./file_copy source.txt destination.txt
$ cmp source.txt destination.txt
$ echo $?
0
```

`cmp` нічого не вивів і повернув 0 — файли ідентичні.

### Binary файл

```
$ ./file_copy file_copy copy_of_file_copy
$ cmp file_copy copy_of_file_copy
$ echo $?
0
$ ls -l file_copy copy_of_file_copy
-rwxr-xr-x 16304 file_copy
-rw-r--r-- 16304 copy_of_file_copy
```

Байти збігаються повністю. Копія не має біта `x`, бо ми створюємо її з mode `0644`: права — це **metadata** файла, а не його вміст, і наш copy їх не переносить (на відміну від `cp`). Після `chmod +x copy_of_file_copy` копія запускається як звичайна програма.

**Чому той самий цикл копіює і text, і binary?** Для `read()`/`write()` файл — просто послідовність bytes. Програма не інтерпретує їх як символи, рядки чи instructions і нічого не змінює (не шукає `'\0'`, не перетворює `\n`). «Текст» — лише одна з інтерпретацій bytes (Module 1); ELF-файл — інша. Копіювання bytes без змін зберігає будь-яку інтерпретацію.

### Додаткові перевірки

| Тест | Результат |
|---|---|
| random 1 048 699 bytes (256 повних buffers + 123 bytes) | `cmp` OK, SHA-256 збігаються; strace: 257 `write` |
| порожній файл | копія теж 0 bytes, `cmp` OK |
| `./file_copy source.txt` | `Usage: ./file_copy <source> <destination>`, exit 1 |
| `./file_copy nosuch.txt d.txt` | `open source: No such file or directory`, exit 1 |
| `./file_copy source.txt /nonexistent_dir/d.txt` | `open destination: No such file or directory`, exit 1 (source закрито — видно в strace) |
| `./file_copy /tmp d.txt` (каталог як source) | `read: Is a directory`, exit 1 |
| `./file_copy source.txt /dev/full` | `write: No space left on device`, exit 1 |

## 15. strace для `file_copy`

```
$ strace -e trace=openat,read,write,close ./file_copy source.txt destination.txt
... (loader: ld.so.cache, libc.so.6) ...
openat(AT_FDCWD, "source.txt", O_RDONLY) = 3
openat(AT_FDCWD, "destination.txt", O_WRONLY|O_CREAT|O_TRUNC, 0644) = 4
read(3, "Operating Systems\nComputer Archi"..., 4096) = 40
write(4, "Operating Systems\nComputer Archi"..., 40) = 40
read(3, "", 4096)                       = 0
close(3)                                = 0
close(4)                                = 0
+++ exited with 0 +++
```

| Trace | C-код |
|---|---|
| `openat("source.txt", O_RDONLY) = 3` | `source = open(argv[1], O_RDONLY)` |
| `openat("destination.txt", O_WRONLY\|O_CREAT\|O_TRUNC, 0644) = 4` | `destination = open(argv[2], …, 0644)` |
| `read(3, …, 4096) = 40` | `read(source, buffer, sizeof(buffer))` — весь файл (40 bytes) за раз |
| `write(4, …, 40) = 40` | `write()` у `write_all()` — записано все одразу, другої ітерації не знадобилося |
| `read(3, "", 4096) = 0` | EOF → `while` завершується |
| `close(3)`, `close(4)` | `close(source)`, `close(destination)` |

Для 1 MB-файла цикл виконується 257 разів (`read` по 4096 bytes, останній — 123 bytes, потім `read` = 0).

Шлях помилки (destination не відкрився) — source закривається:

```
openat(AT_FDCWD, "source.txt", O_RDONLY) = 3
openat(AT_FDCWD, "/nonexistent_dir/d.txt", O_WRONLY|O_CREAT|O_TRUNC, 0644) = -1 ENOENT (No such file or directory)
dup(2) = 4 / close(4)          ← це всередині perror() (glibc тимчасово дублює stderr)
open destination: No such file or directory
close(3)                                = 0
+++ exited with 1 +++
```

## 16. Повна схема data path

```
              source.txt (диск / page cache)
                        │
                        │ read(3, buffer, 4096)
════════════════════════╪═════════════════════════════  user/kernel boundary
                     KERNEL
          fd 3 → fd table process → open file (offset)
          копіює bytes у user buffer, offset += n
════════════════════════╪═════════════════════════════
                        ▼
        PROCESS VIRTUAL MEMORY
        char buffer[4096]  — у stack main thread
        (virtual pages → MMU/page table → physical frames)
                        │
                        │ write(4, buffer, n)  — у циклі write_all
════════════════════════╪═════════════════════════════
                     KERNEL
          fd 4 → open file destination.txt
          копіює bytes з user buffer
════════════════════════╪═════════════════════════════
                        ▼
              destination.txt (page cache → диск)
```

### Інтеграційне питання: `char buffer[4096]; read(fd, buffer, sizeof(buffer));`

1. **Program / process:** `buffer` — масив у stack thread, тобто 4096 bytes у **virtual address space** process (адреса типу `0x7ffc…`). Він займає 1–2 **pages** (масив може перетинати межу pages).
2. **`fd`** — process-local integer handle, отриманий раніше від `open()`; сам по собі нічого не означає поза fd table цього process.
3. **`read()`** — обгортка libc, що виконує інструкцію `syscall`: CPU переходить у kernel mode (**system call boundary**). Передаються лише числа: номер fd, virtual address buffer, розмір.
4. **Kernel** за fd знаходить у fd table process відповідний **open file** (який файл, режим, поточний **offset**), перевіряє, що діапазон `[buffer, buffer + 4096)` — дозволена writable пам'ять process (не довіряє pointer'у користувача), і отримує дані з **file** (з page cache або читаючи з диска; поки чекає на диск — process у стані waiting).
5. **Копіювання:** kernel записує bytes за **virtual address** buffer у контексті цього process. **MMU** через page table process перетворює ці адреси на physical frames; якщо page stack ще не мала frame, виникає page fault, і kernel його обслуговує прозоро.
6. Kernel збільшує offset на n, повертає n у регістрі, CPU повертається в user mode — і програма бачить дані у своєму `buffer`.

Отже: **file → kernel (за fd) → physical frames, змеплені на virtual pages buffer → програма** — memory та I/O працюють як одна система.

---

## 17. Відповіді на контрольні питання

1. **Virtual address** — адреса, з якою працює програма (pointer, `&x`); вона існує в virtual address space process і перед доступом до RAM перекладається MMU.
2. **Virtual vs physical address.** Physical — реальне місце в RAM. Virtual — логічна адреса process; одна й та сама virtual address у різних processes веде до різних physical frames, а сусідні virtual pages можуть лежати в RAM будь-де.
3. **Virtual address space** — увесь діапазон virtual addresses, який OS надає process; у ньому розміщені code, data, heap, stacks, libraries (видно в `/proc/PID/maps`).
4. **Чому два processes можуть мати однакову virtual address?** У кожного — власні page tables, тому однакове число відображається на різні physical frames (Lab 4: однакова `&value`, різні значення після `fork`).
5. **Page** — блок virtual memory фіксованого розміру (у нас 4096 bytes), одиниця mapping і прав доступу.
6. **Page frame** — блок physical memory такого самого розміру, в який відображається page.
7. **Page table** — структура (для кожного process), що зберігає mapping virtual page → physical frame разом із правами (r/w/x, present, user).
8. **MMU** — апаратний блок CPU, що при кожному доступі до пам'яті перекладає virtual address у physical за page table і перевіряє права; при проблемі генерує page fault.
9. **TLB** — кеш у MMU для недавніх translations virtual page → frame, щоб не читати page table при кожному доступі.
10. **TLB miss vs page fault.** TLB miss — translation немає в кеші, але є в page table: hardware сам її читає, ядро не залучається. Page fault — translation у page table відсутня або порушено права: потрібне втручання kernel.
11. **Page fault** — виняток, коли MMU не може виконати доступ (page не змеплена, не в RAM або доступ не дозволено); керування переходить до kernel.
12. **Чи page fault завжди помилка?** Ні. Більшість — нормальні: demand paging (у `heap_growth` ~25 600 таких при першому записі), copy-on-write після `fork`, підвантаження з диска. Помилка — лише якщо адреса невалідна або права порушено (→ SIGSEGV).
13. **Як virtual memory ізолює processes?** Кожен process має власні page tables, де є лише його frames; до чужих frames у нього просто немає virtual address. Змінювати page tables може лише kernel.
14. **r, w, x у maps** — дозволено читати, писати, виконувати як code (`p` — private/copy-on-write, `s` — shared).
15. **Чому code не обов'язково writable?** Instructions не повинні змінюватися; `r-x` захищає від випадкового чи зловмисного перезапису code (запис → SIGSEGV).
16. **Чому `malloc()` ≠ негайне використання стільки ж RAM?** Він резервує virtual addresses; physical frames ядро дає лише при першому доступі до кожної page (у нас VmRSS 1.7 MB → 104 MB лише після запису).
17. **File descriptor** — невелике невід'ємне ціле число, process-local handle на відкритий I/O resource (файл, термінал, pipe, socket).
18. **Pathname vs fd.** Pathname — ім'я у файловій системі, використовується для пошуку при `open()`. fd — результат `open()`, номер у fd table process, з яким працюють `read/write/close`.
19. **0, 1, 2** — stdin, stdout, stderr (у Codespace — pseudo-terminal `/dev/pts/N`).
20. **`open()`** — за pathname і flags знаходить/створює файл, перевіряє права, створює open-file state і повертає найменший вільний fd (або −1).
21. **Що повертає `read()`?** Кількість прочитаних bytes (> 0), 0 при EOF або −1 при помилці.
22. **`read() == 0`** — end of file: даних більше немає (для pipe — усі writers закрили свій кінець).
23. **Що повертає `write()`?** Кількість записаних bytes (може бути менше за запитану) або −1 при помилці.
24. **Чому враховувати partial writes?** `write()` має право записати лише частину (сигнал, pipe/socket buffer, ліміти, диск). Якщо не дописати решту — дані тихо загубляться. Тому — цикл до повного запису (`write_all`).
25. **File offset** — поточна позиція в open file, з якої почнеться наступний `read`/`write`; автоматично зсувається на кількість переданих bytes.
26. **`lseek()`** — змінює file offset (від початку, від поточної позиції або від кінця) — дає random access.
27. **`FILE *` vs fd.** `FILE *` — структура C standard library (у user space) з власним buffer і станом; всередині вона містить fd. fd — POSIX-handle kernel. `fopen` → `FILE *`, `open` → `int fd`.
28. **Чому `printf()` не обов'язково одразу викликає `write()`?** Він пише у stdio buffer; `write` відбудеться при `\n` (терміналі), заповненні buffer, `fflush` або `exit` (у нас ABC вийшли лише в кінці).
29. **Buffering** — накопичення даних у пам'яті, щоб передати їх меншою кількістю більших I/O operations і зменшити кількість дорогих system calls.
30. **`fflush()`** — примусово передає вміст stdio buffer у kernel через `write()` прямо зараз.
31. **Чому `>` працює без зміни коду?** Програма пише у fd 1, не знаючи, що це. Shell перед `exec` робить так, щоб fd 1 вказував на файл, — а fds переживають `exec`.
32. **Чому `file_copy` однаково копіює text і binary?** `read`/`write` переносять bytes без інтерпретації; text і executable — лише різні значення тих самих bytes.
33. **Де buffer під час `read()`?** Логічно — у virtual address space process (у stack або heap), фізично — у тих RAM frames, на які MMU відображає його pages; kernel копіює дані саме туди.
34. **Як fd, virtual memory і system call взаємодіють?** Програма передає в system call fd (який ресурс) і virtual address buffer (куди/звідки). Kernel за fd знаходить open file, перевіряє buffer у address space process і копіює дані між файлом і frames, на які відображені pages buffer.

## 18. Висновок

- Усі адреси в програмі (code `0x5…`, data, heap, stack `0x7ff…`) — **virtual**; вони відповідають mappings у `/proc/PID/maps` з різними правами (`r-x` для code, `rw-` для даних) і змінюються між запусками через ASLR, але offset у межах 4 KB page зберігається.
- Page size — 4096 bytes; адреса = page number + 12-бітний offset.
- `malloc(100 MB)` одразу збільшив VmSize, але VmRSS виріс лише після запису в pages — demand paging через нормальні page faults.
- Розіменування NULL дає `SIGSEGV (SEGV_MAPERR, si_addr=NULL)`: MMU + kernel не дають process писати за межі своїх mappings.
- File descriptor — process-local номер у fd table: 0/1/2 — PTY, перший `open()` повернув 3. Pathname потрібен лише для `open()`.
- Kernel веде file offset: два `read` підряд читають `Compu` і `ter S`; `lseek` повертає на початок.
- Redirection `>` змінює лише те, на що вказує fd 1 — код програми не змінюється.
- stdio buffering змінив порядок виводу (`DABC`), `fflush` його відновив (`ABCD`).
- `file_copy` на чистому POSIX I/O з обробкою partial writes і всіх помилок побайтно копіює і text, і binary файли (`cmp` → 0), що підтверджує strace.
