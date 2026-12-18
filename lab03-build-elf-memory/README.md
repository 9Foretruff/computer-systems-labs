# Lab 3. Побудова програми, ELF та організація пам'яті

**Курс:** Архітектура ЕОМ, операційні системи та системне програмування
**Виконав:** Рокітько Максим Володимирович, група КН-25

**Середовище:** Ubuntu 24.04.5 LTS, `x86_64`, GCC 13.3.0, GNU binutils 2.42.
Усі програми компілюються з `-Wall -Wextra` без попереджень.

> Файли `*.i`, `*.s`, `*.o` та executables не комітяться (`.gitignore`) — їх відтворюють команди нижче. Адреси в процесі змінюються від запуску до запуску (ASLR), тому конкретні значення в цьому звіті — приклад одного запуску.

## Файли

| Файл | Завдання |
|------|----------|
| `program.c` | 1–5, 7–8, 11 — build pipeline, symbols, ELF, `ldd` |
| `main.c`, `calculate.c` | 6 — linker error та її виправлення |
| `sections.c` | 9–10 — `.data`/`.bss`/`.rodata`, експеримент з великою `.bss` |
| `process.c` | 12 — executable проти process |
| `memory.c` | 13–14 — де лежать дані, ASLR |
| `stack.c`, `heap.c` | 15–16 — stack і heap |
| `memory_map.c` | фінальне завдання — карта пам'яті + pipeline |

---

## 1. Build pipeline: `program.c` → executable

```bash
gcc -E program.c -o program.i                   # preprocessing
gcc -S -O0 -masm=intel program.i -o program.s   # compilation
gcc -c program.s -o program.o                   # assembly
gcc program.o -o program                        # linking
./program                                       # Result: 30
```

### Завдання 1. Preprocessing

```
$ file program.i
program.i: C source, ASCII text
$ wc -l program.c program.i
   16 program.c
  829 program.i
$ grep -n "int main" program.i
824:int main(void)
```

Початок `program.i` — службові рядки препроцесора і вміст заголовків:

```
# 1 "program.c"
# 1 "/usr/include/stdio.h" 1 3 4
# 28 "/usr/include/stdio.h" 3 4
# 1 "/usr/include/x86_64-linux-gnu/bits/libc-header-start.h" 1 3 4
...
```

1. **Чому `program.i` більший (829 рядків проти 16)?** Препроцесор вставив замість `#include` повний текст `stdio.h` і всіх заголовків, які він сам підключає. Наш код — лише останні рядки файлу (`main` на рядку 824).
2. **Що сталося з `#include <stdio.h>`?** Директиви більше немає — її замінено вмістом заголовка, зокрема оголошенням `extern int printf (const char *__restrict __format, ...);` (рядок 476).
3. **Чи є `program.i` машинним кодом?** Ні, це все ще текст на C (`file`: *C source*).
4. **Чи може CPU його виконати?** Ні — CPU виконує лише machine code своєї ISA.

### Завдання 2. Compilation

```
$ file program.s
program.s: assembler source, ASCII text
```

```asm
add:
	endbr64
	push	rbp
	mov	rbp, rsp
	mov	DWORD PTR -4[rbp], edi
	mov	DWORD PTR -8[rbp], esi
	mov	edx, DWORD PTR -4[rbp]
	mov	eax, DWORD PTR -8[rbp]
	add	eax, edx            ; return a + b
	pop	rbp
	ret
```

1. **Мова:** Assembly x86-64 (Intel syntax) — текст.
2. **Machine code?** Ні — це текстовий запис інструкцій.
3. **ISA:** x86-64 (регістри `rbp`, `edi`, `esi`, `eax`).
4. **`main` і `add`** — так, обидві мітки є; `return a + b` → `add eax, edx`.

### Завдання 3. Object file

```
$ file program.o
program.o: ELF 64-bit LSB relocatable, x86-64, version 1 (SYSV), not stripped
```

`cat program.o` показує «сміття» — це двійковий файл; перші байти — сигнатура ELF `7f 45 4c 46` (`\177 E L F`). Його неможливо читати як текст, на відміну від `program.s`.

`objdump -d -M intel program.o`:

```
0000000000000000 <add>:
   0:	f3 0f 1e fa          	endbr64
   ...
  14:	01 d0                	add    eax,edx
  16:	5d                   	pop    rbp
  17:	c3                   	ret

0000000000000018 <main>:
  ...
  24:	8b 05 00 00 00 00    	mov    eax,DWORD PTR [rip+0x0]   ; global_value — ще невідома адреса
  31:	e8 00 00 00 00       	call   36 <main+0x1e>            ; add — ще невідома адреса
  ...
  4d:	e8 00 00 00 00       	call   52 <main+0x3a>            ; printf — ще невідома адреса
```

Важливе спостереження: в object file адреси функцій починаються з **0**, а адреси `global_value`, `add` і `printf` у командах — **нулі** (`e8 00 00 00 00`). Це заглушки: `objdump -dr` показує для них **relocations** — записи «сюди linker має підставити адресу»:

```
26: R_X86_64_PC32   global_value-0x4
32: R_X86_64_PLT32  add-0x4
41: R_X86_64_PC32   .rodata-0x4
4e: R_X86_64_PLT32  printf-0x4
```

| File | Representation |
|---|---|
| `program.c` | C source code (текст, написаний людиною) |
| `program.i` | C source після препроцесора: `#include` розгорнуті, коментарі прибрані (текст) |
| `program.s` | Assembly x86-64 (текст) |
| `program.o` | Machine code + symbols + relocations у форматі ELF relocatable (двійковий) |

### Завдання 4. Symbols

```
$ nm program.o
0000000000000000 T add
0000000000000000 B global_empty
0000000000000000 D global_value
0000000000000018 T main
                 U printf
```

`T` — код у `.text`, `D` — ініціалізовані дані (`.data`), `B` — неініціалізовані (`.bss`), `U` — **undefined**: символ використовується, але не визначений у цьому файлі.

1. **Реалізація `add()` є?** Так (`T add`).
2. **`main()`?** Так (`T main`).
3. **`printf()`?** Ні — `U printf`, лише посилання.
4. **Як програма використає `printf()`?** Linker знайде `printf` у C library (`libc`) і підставить посилання; при запуску dynamic loader підключить `libc.so.6`.

### Завдання 5. Linking

```
$ gcc program.o -o program
$ file program.o program
program.o: ELF 64-bit LSB relocatable, x86-64, version 1 (SYSV), not stripped
program:   ELF 64-bit LSB pie executable, x86-64, version 1 (SYSV), dynamically linked,
           interpreter /lib64/ld-linux-x86-64.so.2, ... for GNU/Linux 3.2.0, not stripped
$ ./program
Result: 30
```

Тип змінився з **relocatable** на **pie executable** (position-independent executable), з'явились `dynamically linked` та `interpreter` — програма, що завантажить бібліотеки.

---

## 2. Linker error та її виправлення (Завдання 6)

```
$ gcc -c main.c -o main.o           # успішно
$ gcc main.o -o app
/usr/bin/ld: main.o: in function `main':
main.c:(.text+0x17): undefined reference to `calculate'
collect2: error: ld returned 1 exit status
```

**Чому compilation пройшла, а linking — ні?** Компілятор обробляє один файл. У `main.c` є **оголошення** `int calculate(int a, int b);` — цього достатньо, щоб перевірити виклик і згенерувати `call` із заглушкою. Але **реалізації** `calculate` немає ніде. Помилку бачить лише linker (`ld`), коли намагається з'єднати всі файли і заповнити заглушку адресою.

Виправлення — `calculate.c` з реалізацією:

```
$ nm main.o                 $ nm calculate.o
                 U calculate    0000000000000000 T calculate
0000000000000000 T main
                 U printf
$ gcc main.o calculate.o -o app
$ ./app
30
```

`main.o` **потребує** `calculate` (`U`), `calculate.o` її **визначає** (`T`) — linker поєднав їх, а `printf` узяв із `libc`.

---

## 3. Аналіз ELF (Завдання 7)

```
$ readelf -h program
  Class:                             ELF64
  Data:                              2's complement, little endian
  Type:                              DYN (Position-Independent Executable file)
  Machine:                           Advanced Micro Devices X86-64
  Entry point address:               0x1060
```

| ELF property | Значення |
|---|---|
| Class | ELF64 |
| Data | 2's complement, little endian |
| Type | DYN (Position-Independent Executable file) |
| Machine | Advanced Micro Devices X86-64 |
| Entry point | `0x1060` |

**ELF64** — 64-бітний формат ELF: 64-бітні адреси й поля заголовка. **Machine: X86-64** — код для архітектури x86-64 (AMD64). `Data: little endian` збігається з результатом Lab 1.

Цікаво: entry point `0x1060` — це **не `main`** (`main` = `0x1161`), а `_start` (`nm program` → `0000000000001060 T _start`). Спочатку виконується стартовий код C runtime, який готує середовище і лише потім викликає `main`.

---

## 4. Секції `.text` / `.rodata` / `.data` / `.bss` (Завдання 8–9)

`readelf -S program`:

```
  [Nr] Name     Type      Address          Off    Size   Flg
  [16] .text    PROGBITS  0000000000001060 001060 000142 AX
  [18] .rodata  PROGBITS  0000000000002000 002000 000010 A
  [25] .data    PROGBITS  0000000000004000 003000 000014 WA
  [26] .bss     NOBITS    0000000000004014 003014 00000c WA
```

Зв'язок із програмою (`nm program`, `readelf -s`, `objdump -s`):

| Section | Що містить | У `program` |
|---|---|---|
| `.text` | машинний код функцій; прапорці `AX` — alloc + **execute** | `add` (`0x1149`), `main` (`0x1161`), `_start` |
| `.rodata` | константні дані тільки для читання (`A`, без `W`) | рядок формату `"Result: %d\n"` (`objdump -s -j .rodata` → `Result: %d..`) |
| `.data` | ініціалізовані глобальні/статичні змінні (`WA` — writable) | `int global_value = 10;` → `0x4010`, у файлі лежать байти `0a 00 00 00` (=10, little endian) |
| `.bss` | неініціалізовані (нульові) глобальні/статичні змінні; тип **NOBITS** — у файлі не займає місця | `int global_empty;` → `0x4018` |

### `sections.c`

```
$ ./sections
123 0 456 0 Computer Systems
$ nm sections
0000000000004010 D initialized
000000000000401c B uninitialized
0000000000004014 d static_initialized
0000000000004020 b static_uninitialized
0000000000002010 R message
$ readelf -S sections
  [18] .rodata  PROGBITS  0000000000002000 ... 000031 A
  [25] .data    PROGBITS  0000000000004000 ... 000018 WA
  [26] .bss     NOBITS    0000000000004018 ... 000010 WA
$ objdump -s -j .data sections
 4010 7b000000 c8010000                    {.......
$ objdump -s -j .rodata sections
 2010 436f6d70 75746572 20537973 74656d73  Computer Systems
```

| Змінна | Символ `nm` | Адреса | Секція | Доказ |
|---|---|---|---|---|
| `initialized = 123` | `D` | `0x4010` | `.data` | байти `7b 00 00 00` = 123 |
| `uninitialized` | `B` | `0x401c` | `.bss` | адреса в межах `.bss` (`0x4018`–`0x4028`) |
| `static_initialized = 456` | `d` | `0x4014` | `.data` | байти `c8 01 00 00` = 0x1c8 = 456 |
| `static_uninitialized` | `b` | `0x4020` | `.bss` | адреса в межах `.bss` |
| `const char message[]` | `R` | `0x2010` | `.rodata` | текст `Computer Systems` у `.rodata` |

Мала літера (`d`, `b`) у `nm` означає **локальний** символ — так виглядає `static` (видимий лише в цьому файлі); велика (`D`, `B`) — глобальний.

---

## 5. Експеримент з великою `.bss` (Завдання 10)

```
$ size sections                        # int uninitialized;
   text	   data	    bss	    dec	    hex	filename
   1450	    608	     16	   2074	    81a	sections

$ size sections                        # int large_array[100000];
   text	   data	    bss	    dec	    hex	filename
   1450	    608	 400040	 402098	  622b2	sections
```

| | text | data | bss | розмір файлу |
|---|---:|---:|---:|---:|
| `int uninitialized;` | 1450 | 608 | 16 | 16 144 B |
| `int large_array[100000];` | 1450 | 608 | **400 040** | **16 160 B** |

`text` і `data` не змінились. `bss` зросла на 400 024 байти (≈ 100 000 × 4). А **файл виріс лише на 16 байтів** (`ls -lh` — 16K в обох випадках).

**Чому так?** `.bss` має тип `NOBITS`: у файлі зберігається лише **розмір** секції (`readelf -S` → `.bss NOBITS ... 061aa8`), а не 400 000 нулів. Вміст і так відомий — усі нулі. Пам'ять під масив виділяє й обнуляє ОС **під час завантаження** процесу. Саме тому неініціалізовані дані винесено в окрему секцію від `.data`, де кожен байт значення фізично лежить у файлі.

---

## 6. `ldd` та dynamic linking (Завдання 11)

```
$ ldd program
	linux-vdso.so.1 (0x00007f9ae60df000)
	libc.so.6 => /lib/x86_64-linux-gnu/libc.so.6 (0x00007f9ae5e00000)
	/lib64/ld-linux-x86-64.so.2 (0x00007f9ae60e1000)
```

C library — `libc.so.6`. Наш `program` важить 16 072 байти, а `libc.so.6` — 2 129 424 байти; у `nm program` є лише `U printf@GLIBC_2.2.5`.

1. **Чи є повна реалізація `printf()` у executable?** Ні — лише посилання на символ з версією `GLIBC_2.2.5`. Код `printf` знаходиться в `libc.so.6`.
2. **`.so`** — *shared object*, спільна (динамічна) бібліотека; `/lib64/ld-linux-x86-64.so.2` — dynamic loader, який при запуску завантажує її в пам'ять процесу та зв'язує посилання.
3. **Чому кілька програм можуть використовувати одну бібліотеку?** Код бібліотеки лише читається й виконується, тому ОС відображає ту саму копію `libc.so.6` у пам'ять різних процесів.
4. **Перевага:** executables маленькі (16 КБ замість мегабайтів), у пам'яті одна копія бібліотеки на всі процеси, а оновлення `libc` (наприклад, виправлення безпеки) одразу діє для всіх програм без перекомпіляції.

---

## 7. Executable проти process (Завдання 12)

```
$ ./process
PID: 726
Process is running...

$ ps -p 726                      # у другому терміналі
  PID TTY          TIME CMD
  726 ?        00:00:00 process
```

`/proc/726/status`: `Name: process`, `State: S (sleeping)` — процес чекає в `sleep(60)`. Повторний запуск того ж файлу отримав **інший PID — 736**.

- `process` як **executable file** — пасивні байти на диску: код і дані у форматі ELF. Він існує, навіть коли нічого не виконується.
- **Process з PID 726** — запущений екземпляр програми: ОС завантажила файл у пам'ять, виділила адресний простір, stack, heap, відкриті файли, стан (тут — sleeping) і унікальний ідентифікатор. Через 60 секунд процес зникне, а файл залишиться. З одного файлу можна запустити кілька процесів одночасно — кожен зі своїм PID.

---

## 8. Прогноз і результат розміщення змінних (Завдання 13–14)

**Прогноз до запуску:**

| Об'єкт | Очікувана область |
|---|---|
| `main` | code (`.text`) |
| `global_initialized` | data |
| `global_uninitialized` | bss |
| `static_initialized` | data |
| `static_uninitialized` | bss |
| `local` | stack |
| dynamic allocation | heap |

**Результат `./memory` (три запуски):**

| | Run 1 | Run 2 | Run 3 |
|---|---|---|---|
| main | `0x55d18d2c31a9` | `0x5628c718d1a9` | `0x560a83a281a9` |
| global_initialized | `0x55d18d2c6010` | `0x5628c7190010` | `0x560a83a2b010` |
| global_uninitialized | `0x55d18d2c601c` | `0x5628c719001c` | `0x560a83a2b01c` |
| static_initialized | `0x55d18d2c6014` | `0x5628c7190014` | `0x560a83a2b014` |
| static_uninitialized | `0x55d18d2c6020` | `0x5628c7190020` | `0x560a83a2b020` |
| local | `0x7ffe406b463c` | `0x7ffe9375b62c` | `0x7ffed3c5db8c` |
| dynamic | `0x55d1b9f762a0` | `0x5628f55292a0` | `0x560abafed2a0` |

Прогноз підтвердився (перевірено також через `/proc/PID/maps` — див. фінальне завдання).

1. **Які адреси близько одна до одної?** Усі глобальні й статичні змінні — у межах 16 байтів (`...6010`–`...6020`), а `main` — лише на ~0x2e00 нижче, в тому ж образі програми.
2. **`global_initialized` і `global_uninitialized` поруч?** Так: `...010` і `...01c` — `.data` і `.bss` ідуть одна за одною.
3. **`local` поруч із global?** Ні — `0x7ffe…` проти `0x55d1…`, тобто дуже далеко, у верхній частині адресного простору.
4. **`malloc` поруч із `local`?** Ні — heap (`0x55d1b9f7…`) розташований вище за образ програми (на кількасот МБ), але дуже далеко від stack (`0x7ffe…`).
5. **Висновок:** адресний простір процесу поділено на окремі області — образ програми (code, rodata, data, bss), heap над ним, і stack у верхній частині.

### Завдання 14. Чи однакові адреси?

Ні — кожен запуск дає інші адреси: це **ASLR** (Address Space Layout Randomization). Але зверніть увагу на закономірність: змінюється лише **база**, а **молодші 12 біт (зміщення в межах сторінки 4 КБ) — однакові**: `main` завжди закінчується на `1a9`, `global_initialized` — на `010`, перша heap-алокація — на `2a0`. ОС зсуває області цілими сторінками; відстань між `main` і глобальними змінними всередині образу не змінюється.

Для перевірки — запуск з вимкненим ASLR (`setarch x86_64 -R ./memory`) дає класичну базу `0x555555554000`: `main = 0x5555555551a9`.

---

## 9. Концептуальна memory map (фінальне завдання `memory_map.c`)

```
$ ./memory_map
Code/function:         0x55ca8ac6a1c9
String literal:        0x55ca8ac6b004
Global initialized:    0x55ca8ac6d010
Static initialized:    0x55ca8ac6d018
Global uninitialized:  0x55ca8ac6d040
Static uninitialized:  0x55ca8ac6d060
Heap allocation:       0x55caa95382a0
Stack/local:           0x7fff961d6fe4
```

Об'єкти програми: `square()` — функція; `"memory map"` — string literal; `counter = 7` — initialized global; `scores[8]` — uninitialized global; `static double ratio = 0.75` — initialized static; `static char buffer[64]` — uninitialized static; `local` — локальна; `malloc(32)` — динамічна.

Перевірка областей через `/proc/self/maps` (тимчасова версія програми, що друкує власну карту):

```
562709848000-562709849000 r-xp ... /tmp/l3/mm_maps    ← code   (square = ...848249)
562709849000-56270984a000 r--p ... /tmp/l3/mm_maps    ← rodata (literal = ...849004)
56270984b000-56270984c000 rw-p ... /tmp/l3/mm_maps    ← data + bss (...84b010 … ...84b060)
562742f8e000-562742faf000 rw-p ... [heap]             ← malloc (...742f8e2a0)
7ffd09549000-7ffd0956f000 rw-p ... [stack]            ← local  (...7ffd09568374)
```

Права доступу підтверджують призначення: код — `r-x` (читання + виконання, без запису), `.rodata` — лише читання, дані — `rw-`.

```
Higher addresses
┌───────────────────────────────────────────┐
│ Stack                0x7fff961d6fe4       │  local
├───────────────────────────────────────────┤
│        ...  (проміжок, бібліотеки)         │
├───────────────────────────────────────────┤
│ Heap                 0x55caa95382a0       │  heap_block = malloc(32)
├───────────────────────────────────────────┤
│        ...                                │
├───────────────────────────────────────────┤
│ .bss                 0x55ca8ac6d040       │  scores[8]   (global uninitialized)
│                      0x55ca8ac6d060       │  buffer[64]  (static uninitialized)
├───────────────────────────────────────────┤
│ .data                0x55ca8ac6d010       │  counter = 7 (global initialized)
│                      0x55ca8ac6d018       │  ratio = 0.75 (static initialized)
├───────────────────────────────────────────┤
│ .rodata              0x55ca8ac6b004       │  "memory map"
├───────────────────────────────────────────┤
│ .text                0x55ca8ac6a1c9       │  square()
└───────────────────────────────────────────┘
Lower addresses
```

`nm memory_map` підтверджує секції: `t square` (`.text`, `static` функція), `D counter`, `d ratio`, `B scores`, `b buffer`.

### Завдання 15. Stack

```
$ ./stack
level1: &a = 0x7ffc392f0034
level2: &b = 0x7ffc392f0014
level3: &c = 0x7ffc392efff4
```

1. **Чи змінюються адреси при вкладених викликах?** Так — кожен виклик отримує власний stack frame.
2. **Напрямок:** адреси **зменшуються**, щоразу на `0x20` = 32 байти (розмір кадру функції в цій збірці).
3. **Чи узгоджується з моделлю stack x86-64?** Так — у x86-64 (System V ABI) stack росте вниз, до менших адрес: глибший виклик — менша адреса. Це спостереження для конкретного середовища, а не загальне правило для всіх архітектур.

### Завдання 16. Heap

**Прогноз:** адреси, ймовірно, будуть близькими, але не обов'язково йти поспіль.

```
$ ./heap
a: 0x55cf1a7ae2a0
b: 0x55cf1a7ae2c0
c: 0x55cf1a7ae2e0
```

У цьому запуску алокації пішли поспіль із кроком `0x20` = 32 байти, хоча запитали лише 4 байти: glibc `malloc` додає службовий заголовок і вирівнює блоки (мінімальний блок — 32 байти). Це поведінка конкретного allocator'а, а не правило — після `free` та алокацій різних розмірів порядок може бути іншим. Головне: heap-адреси (`0x55cf…`) — зовсім в іншій області, ніж stack (`0x7ff…`).

---

## Фінальний аналіз build pipeline (`memory_map.c`)

```
$ gcc -E memory_map.c -o memory_map.i
$ gcc -S -O0 -masm=intel memory_map.i -o memory_map.s
$ gcc -c memory_map.s -o memory_map.o
$ gcc memory_map.o -o memory_map
$ file memory_map.c memory_map.i memory_map.s memory_map.o memory_map
memory_map.c: C source, Unicode text, UTF-8 text
memory_map.i: C source, ASCII text
memory_map.s: assembler source, ASCII text
memory_map.o: ELF 64-bit LSB relocatable, x86-64, version 1 (SYSV), not stripped
memory_map:   ELF 64-bit LSB pie executable, x86-64, ... dynamically linked, ...
```

(Розміри: `.c` — 43 рядки, `.i` — 2293 рядки, `.s` — 203 рядки, `.o` — 3 352 B, executable — 16 320 B. `.c` — «UTF-8», бо містить українські коментарі; у `.i` вже «ASCII» — препроцесор видалив коментарі.)

| Файл | Етап | Що містить | Чи може CPU виконати безпосередньо? |
|---|---|---|---|
| `.c` | вихідний код | C source, написаний людиною (з `#include`, коментарями) | Ні |
| `.i` | після preprocessor | C source з розгорнутими `#include`, без коментарів і директив | Ні |
| `.s` | після compiler | Assembly x86-64 у текстовому вигляді | Ні |
| `.o` | після assembler | machine code + symbols + relocations; адреси зовнішніх символів (`malloc`, `printf`, `strcpy` — `U`) ще не підставлені | Ні — не повний і не завантажуваний файл |
| executable | після linker | ELF executable: зв'язаний machine code, entry point, посилання на `libc.so.6` | Так — після того, як ОС завантажить його в пам'ять як process |

---

## Відповіді на контрольні питання

1. **Етапи:** preprocessing (`.c` → `.i`) → compilation (`.i` → `.s`) → assembly (`.s` → `.o`) → linking (`.o` + бібліотеки → executable) → завантаження ОС у процес.
2. **Preprocessor** виконує директиви `#`: вставляє вміст `#include`, розгортає `#define`, обробляє `#if`, видаляє коментарі.
3. **Compiler** перетворює C на Assembly для конкретної ISA.
4. **Assembler** перетворює Assembly на machine code і створює object file.
5. **Object file** — machine code та дані окремого файлу, таблиця symbols (визначені й undefined) і relocations — місця, куди linker має підставити адреси.
6. **Linker** з'єднує object files і бібліотеки, зіставляє undefined symbols з визначеннями, призначає остаточні адреси й створює executable.
7. **Undefined reference** — linker знайшов використання символу (`U calculate`), але жоден object file чи бібліотека його не визначає.
8. **Symbol** — ім'я функції або глобальної/статичної змінної, пов'язане з адресою (`T add`, `D global_value`, `U printf`).
9. **Header vs library.** Header (`.h`) — текст з **оголошеннями** для компілятора (`int printf(...)`). Library (`libc.so.6`) — скомпільований **код** реалізацій, який використовує linker/loader.
10. **ELF** (Executable and Linkable Format) — формат Linux для object files, executables і shared libraries: заголовок, секції, сегменти, таблиці символів.
11. **`.text`** — машинний код функцій (виконуваний, без запису).
12. **`.rodata`** — константи тільки для читання: рядкові літерали, рядки формату, `const` масиви.
13. **`.data` vs `.bss`.** `.data` — змінні з ненульовими початковими значеннями; значення лежать у файлі. `.bss` — неініціалізовані/нульові змінні; у файлі лише розмір (`NOBITS`).
14. **Чому велика `.bss` не збільшує файл?** Нулі не потрібно зберігати: у файлі записано лише розмір, пам'ять виділяє й обнуляє ОС при завантаженні (у нас bss +400 024 B, файл +16 B).
15. **`ldd`** показує динамічні бібліотеки, потрібні executable, і де вони знайдені (`libc.so.6`, dynamic loader).
16. **Executable vs process.** Executable — файл на диску. Process — запущений екземпляр програми з PID, адресним простором, stack, heap і станом виконання.
17. **Local variables** — концептуально на stack, у stack frame функції (оптимізатор може тримати їх у регістрах).
18. **Heap** — для динамічної пам'яті (`malloc`/`free`), розмір і час життя якої відомі лише під час виконання.
19. **Stack vs heap.** Stack — автоматичне виділення при виклику функції та звільнення при поверненні, порядок LIFO, швидко, обмежений розмір. Heap — ручне керування (`malloc`/`free`), довільний час життя й розмір, повільніше, можливі витоки.
20. **Чому адреси змінюються?** ASLR — ОС випадково розміщує образ програми, heap, stack і бібліотеки при кожному запуску, щоб ускладнити атаки, які покладаються на відомі адреси.
21. **Temporal locality** — якщо до даних звернулися зараз, найімовірніше, до них звернуться знову незабаром (змінна циклу, `sum` у `sum_to`). Тому кеш зберігає нещодавно використані дані.
22. **Spatial locality** — після звернення до адреси ймовірне звернення до сусідніх (послідовний обхід масиву). Тому кеш завантажує дані цілими рядками (cache line, зазвичай 64 байти).

## Висновок

- `gcc program.c -o program` — це 4 окремі етапи: preprocessor (`.i`, 16 → 829 рядків), compiler (`.s`), assembler (`.o`, ELF relocatable з relocations і undefined symbols), linker (ELF executable).
- Компілятору достатньо **оголошення** функції, лінкеру потрібна **реалізація** — тому `undefined reference` виникає лише на етапі linking.
- `program` — ELF64, little endian, x86-64, PIE; entry point — `_start`, а не `main`; `printf` не входить у файл, а береться з `libc.so.6` під час запуску.
- Дані розподіляються за секціями: код — `.text`, константи — `.rodata`, ініціалізовані змінні — `.data`, нульові — `.bss`. Масив на 400 КБ у `.bss` збільшив файл лише на 16 байтів.
- У процесі образ програми, heap і stack — окремі області; stack росте вниз (крок 32 байти на виклик), heap — вище образу програми; ASLR змінює базові адреси при кожному запуску, але не зміщення всередині сторінки.
