# Lab 5. Потоки, Race Conditions та Mutex

**Курс:** Архітектура ЕОМ, операційні системи та системне програмування
**Виконав:** Рокітько Максим Володимирович, група КН-25

**Середовище:** Ubuntu 24.04.5 LTS, `x86_64`, 2 CPU cores (`nproc` → 2), GCC 13.3.0.
Усі програми компілюються без попереджень:

```bash
gcc -Wall -Wextra -pthread program.c -o program
```

Executables не комітяться (`.gitignore`). Адреси й PID змінюються між запусками (ASLR), а результати race-програм залежать від scheduling. Нижче наведено значення з моїх запусків.

## Файли

| Файл | Завдання |
|------|----------|
| `first_thread.c` | 1 — перший thread |
| `multiple_threads.c` | 2 — 4 threads, порядок виконання |
| `shared_data.c` | 3 — спільна global variable |
| `thread_stacks.c` | 4 — власний stack кожного thread |
| `race.c` | 5–6 — race condition, machine instructions |
| `mutex_counter.c` | 7–8 — виправлення через mutex |
| `mutex_big_section.c` | 9 — lock навколо всього циклу |
| `race_four.c`, `mutex_four.c` | 11 — 4 threads × 500000 |
| `shared_heap.c` | 12 — shared heap memory |
| `thread_result.c` | 13 — return value thread |
| `deadlock.c` | 14–15 — deadlock |
| `deadlock_fixed.c` | 16 — однаковий порядок locks |
| `parallel_sum.c` | фінальне завдання |
| `sequential_sum.c` | додаткове завдання (порівняння часу) |

`parallel_sum` і `sequential_sum` за замовчуванням рахують до N = 1 000 000. N можна передати аргументом (`./parallel_sum 1000000000`), щоб порівняти час на великій задачі.

---

## Завдання 1. Перший thread

```
$ ./first_thread
Main: creating thread
Hello from worker thread!
Main: worker finished
```

```
до pthread_create()        після pthread_create()
Process                    Process
└── Main Thread            ├── Main Thread   → pthread_join() — чекає
                           └── Worker Thread → worker()
```

1. **Скільки processes?** Один. `pthread_create()` не робить `fork()`, новий process не з'являється.
2. **Скільки threads після успішного `pthread_create()`?** Два: main thread і worker thread.
3. **Яку функцію виконує новий thread?** `worker()` — її передано третім аргументом `pthread_create()`.
4. **Навіщо `pthread_join()`?** Main чекає, поки worker завершиться. Без нього `main` міг би повернутися раніше, а повернення з `main` завершує весь process разом з усіма threads — worker не встиг би надрукувати рядок. Тому `Main: worker finished` завжди останній.
5. **Чи створює `pthread_create()` новий address space?** Ні. Новий thread працює в address space того самого process; для нього створюється лише власний stack і execution context (registers, RIP, RSP).

## 1. Результати `multiple_threads` (Завдання 2)

| Run | Порядок |
|---|---|
| 1 | 1, 2, 3, 4 |
| 2 | 2, 1, 4, 3 |
| 3 | 1, 2, 3, 4 |
| 4 | 1, 2, 4, 3 |
| 5 | 1, 4, 2, 3 |

Додатково 200 запусків: `1234` — 195 разів, `1243` — 4, `1342` — 1.

**Чи гарантує цикл `for (...) pthread_create(...)` порядок 1 → 2 → 3 → 4?** Ні. Цикл гарантує лише порядок **створення**. Після створення кожен thread — окремий execution flow, і коли він отримає CPU, вирішує scheduler: залежно від кількості cores, навантаження та моменту перемикання thread 2 може стартувати раніше за thread 1 (run 2). Те, що найчастіше виходить 1234, — випадковість конкретної машини: thread 1 створюється першим і має фору. Покладатися на це не можна.

## 2. Shared global variable vs local stack variables (Завдання 3–4)

### `shared_data.c`

```
$ ./shared_data
Thread 2: value=200, address=0x560cb1c78014
Thread 1: value=100, address=0x560cb1c78014
Main: value=100, address=0x560cb1c78014
```

| | Адреса `value` |
|---|---|
| Thread 1 | `0x560cb1c78014` |
| Thread 2 | `0x560cb1c78014` |
| Main | `0x560cb1c78014` |

Фінальне значення в 300 запусках: `value=200` — 297 разів, `value=100` — 3 рази. У п'яти запусках поспіль, наведених вище, щоразу виходило 100 — тобто розподіл теж нестабільний.

1. **Чи однакова адреса для threads?** Так, у всіх трьох — одна адреса.
2. **Чому?** `value` — global variable, вона лежить у секції `.data`/`.bss` process, а не в stack якогось thread. Усі threads звертаються до однієї й тієї самої комірки пам'яті.
3. **Чи мають threads спільний address space?** Так. На відміну від Lab 4, де після `fork()` однакова **віртуальна** адреса вела до різних копій, тут адреса одна й **об'єкт один**: зміну одного thread бачать інші.
4. **Чому фінальне значення залежить від порядку?** Обидва threads записують у ту саму змінну. Перемагає той, хто записав **останнім**, а це визначає scheduler. Порядок рядків у виводі теж не показує порядок запису: thread може записати `value`, а надрукувати пізніше.

```
Lab 4 (processes):                Lab 5 (threads):
Process A      Process B          Thread 1 ──┐
value=300      value=200                     ├──→ value (одна комірка)
окремі address spaces             Thread 2 ──┘
```

### `thread_stacks.c`

```
$ ./thread_stacks
Thread 2: local=20, address=0x7f04d3dfdeb0
Thread 1: local=10, address=0x7f04d45feeb0
```

| | Адреса `local` |
|---|---|
| Thread 1 local | `0x7f04d45feeb0` |
| Thread 2 local | `0x7f04d3dfdeb0` |

Адреси різні, і різниця ≈ 8 MB (`0x7f04d45feeb0 − 0x7f04d3dfdeb0 = 0x801000`) — це розмір stack, який glibc виділяє кожному новому thread. Адреси на початку `0x7f…` — це mmap-область, а не heap і не `.data`.

**Чому global — shared, а local — ні?** `local` — автоматична змінна; вона створюється в **stack того thread, що викликав функцію**. У кожного thread свій stack, тож кожен виклик `worker()` має власний екземпляр `local`. Global variable існує в одному екземплярі на весь process.

```
Process
│
├── Code   ← shared
├── Data   ← shared   (value з Завдання 3)
├── Heap   ← shared
│
├── Thread 1
│   ├── Registers (RIP, RSP …)
│   └── Stack 1   (local = 10)
│
└── Thread 2
    ├── Registers (RIP, RSP …)
    └── Stack 2   (local = 20)
```

## 3. Результати `race.c` (Завдання 5)

| Run | Expected | Actual |
|---|---:|---:|
| 1 | 2000000 | 1015804 |
| 2 | 2000000 | 1079785 |
| 3 | 2000000 | 1055393 |
| 4 | 2000000 | 1107890 |
| 5 | 2000000 | 1007004 |

Втрачено майже половину інкрементів. Але в наступних 30 запусках 19 дали рівно `2000000`, а 11 — менше. Тобто «правильний» результат іноді виходить випадково: коли один thread встигає відпрацювати весь цикл раніше, ніж інший реально почав, перетину немає. **Правильний результат одного запуску не доводить, що програма коректна.**

## 4. Lost update

`counter++` — це три кроки: READ → ADD → WRITE. Якщо два threads виконують їх перемішано:

```
counter = 100

Thread A               Thread B
READ  counter → 100
                       READ  counter → 100
ADD   → 101
                       ADD   → 101
WRITE counter = 101
                       WRITE counter = 101

Очікували 102, отримали 101 — один інкремент втрачено (lost update)
```

B прочитав значення до того, як A записав своє, і своїм записом **перезаписав** результат A. На 2 cores це відбувається мільйони разів за запуск, тому втрати величезні.

| | |
|---|---|
| Shared state | `long counter` (global) |
| Concurrent writers | `thread1` і `thread2` (обидва виконують `increment()`) |
| Critical operation | `counter++` (read-modify-write) |

## 5. Machine instructions для `counter++` (Завдання 6)

`gcc -Wall -Wextra -pthread -O0 -S race.c -o race.s`, функція `increment`:

```asm
.L3:
    movq   counter(%rip), %rax     # READ   counter → регістр rax
    addq   $1, %rax                # ADD    rax = rax + 1
    movq   %rax, counter(%rip)     # WRITE  rax → counter
    addq   $1, -8(%rbp)            # i++  (i — у stack thread)
.L2:
    cmpq   $999999, -8(%rbp)       # i <= 999999 ?
    jle    .L3
```

Те саме в `objdump -d -Mintel race`:

```
11bf: 48 8b 05 52 2e 00 00   mov  rax,QWORD PTR [rip+0x2e52]   # 4018 <counter>
11c6: 48 83 c0 01            add  rax,0x1
11ca: 48 89 05 47 2e 00 00   mov  QWORD PTR [rip+0x2e47],rax   # 4018 <counter>
```

**Чи виглядає `counter++` неподільною операцією на рівні виконання?** Ні. Один рядок C перетворився на **три окремі instructions**: завантаження з пам'яті в регістр, додавання в регістрі, запис назад. Між будь-якими двома з них thread може бути перерваний scheduler або інший core може записати `counter`. Проміжне значення живе в `rax` — а регістри в кожного thread свої (Module 2), тому інший thread його не бачить.

```
C statement:       counter++;
      ↓
machine code:      mov rax,[counter] ; add rax,1 ; mov [counter],rax
      ↓
CPU execution:     на 2 cores обидва threads виконують цю трійку одночасно
```

Зверніть увагу: лічильник циклу `i` зберігається в `-8(%rbp)`, тобто в stack кожного thread, тому він не конфліктує — проблема лише зі спільним `counter`.

## 6. Результати `mutex_counter.c` (Завдання 8)

| Run | `race.c` | `mutex_counter.c` |
|---|---:|---:|
| 1 | 1015804 | 2000000 |
| 2 | 1079785 | 2000000 |
| 3 | 1055393 | 2000000 |
| 4 | 1107890 | 2000000 |
| 5 | 1007004 | 2000000 |

## 7. Чому mutex виправив проблему

`counter++` тепер стоїть між `pthread_mutex_lock()` і `pthread_mutex_unlock()` — це **critical section**. Mutex може належати лише одному thread: якщо A тримає mutex, B у `pthread_mutex_lock()` блокується й чекає, поки A не зробить `unlock`.

```
A: lock → READ 100 → ADD 101 → WRITE 101 → unlock
B:  lock … чекає …                              → READ 101 → ADD 102 → WRITE 102 → unlock
```

Трійка READ-MODIFY-WRITE одного thread більше не може перемішатися з такою ж трійкою іншого (**mutual exclusion**). Кожен thread читає значення, яке вже містить запис попереднього, тому жоден інкремент не губиться — і результат 2000000 незалежно від того, хто першим увійшов.

### Де має бути lock (Завдання 9)

`mutex_big_section.c` бере lock навколо **всього** циклу:

```
$ ./mutex_big_section
Thread 2: waiting for mutex
Thread 2: got mutex, counter=0
Thread 1: waiting for mutex
Thread 2: releasing mutex, counter=1000000
Thread 1: got mutex, counter=1000000
Thread 1: releasing mutex, counter=2000000
Expected: 2000000
Actual:   2000000
```

Результат правильний, але thread 1 весь час, поки thread 2 робить 1 000 000 інкрементів, просто стоїть у `WAIT`. Фактично програма стала **послідовною**: паралельності немає зовсім. (Тут це навіть швидко, ≈0.005 s, бо в такій задачі ніякої корисної паралельної роботи й немає — кожен крок торкається `counter`.)

**Висновок:** critical section має бути достатньою для correctness (охоплювати весь read-modify-write), але не більшою, ніж потрібно, — інакше інші threads даремно чекають.

### Вартість synchronization (Завдання 10)

`time ./race` і `time ./mutex_counter`, real time:

| Program | Run 1 | Run 2 | Run 3 |
|---|---:|---:|---:|
| `race` | 0.005 s | 0.005 s | 0.005 s |
| `mutex_counter` | 0.179 s | 0.189 s | 0.170 s |

`mutex_counter` у ~35 разів повільніший. Причини:
- 2 000 000 разів `lock` + `unlock` — кожен виклик це atomic-інструкції та звертання до функцій замість однієї `add`;
- **lock contention**: threads постійно борються за один mutex, і той, хто програв, засинає та прокидається через ядро — звідси помітний `sys` time (≈0.11–0.15 s), якого в `race` немає;
- cache line з `counter` і mutex постійно «перескакує» між двома cores.

Synchronization = **correctness + overhead/contention**. Це не точний benchmark, але концепція видна чітко.

## 8. Порівняння 2 та 4 threads (Завдання 11)

`race_four.c` / `mutex_four.c`: 4 threads × 500000 = 2000000.

| Run | 2 threads, no mutex | 4 threads, no mutex | 2 threads, mutex | 4 threads, mutex |
|---|---:|---:|---:|---:|
| 1 | 1015804 | 1086514 | 2000000 | 2000000 |
| 2 | 1079785 | 1546294 | 2000000 | 2000000 |
| 3 | 1055393 | 1027149 | 2000000 | 2000000 |
| 4 | 1107890 | 501662 | 2000000 | 2000000 |
| 5 | 1007004 | 555187 | 2000000 | 2000000 |

| Program | Time (real), 3 запуски |
|---|---|
| `race` (2 threads) | 0.005 / 0.005 / 0.005 s |
| `race_four` (4 threads) | 0.006 / 0.005 / 0.005 s |
| `mutex_counter` (2 threads) | 0.179 / 0.189 / 0.170 s |
| `mutex_four` (4 threads) | 0.150 / 0.163 / 0.164 s |

Без mutex з 4 threads результат ще гірший і розкид більший: у run 4 вийшло 501662 — це приблизно стільки, скільки робить **один** thread. З mutex — завжди правильно.

**Чи більше threads = швидша програма?** Ні.
- На машині лише **2 cores**: 4 threads не можуть виконуватися одночасно, scheduler просто перемикає їх.
- Уся робота — оновлення **однієї** shared variable під одним mutex, тобто вона по суті послідовна. Більше threads = більше contention за lock і більше перемикань, а не більше корисної роботи.
- Час `mutex_four` приблизно такий самий, як `mutex_counter` (сумарно ті самі 2 000 000 захищених інкрементів).

Більше threads допомагає лише тоді, коли роботу можна розділити на **незалежні** частини і є вільні cores (див. фінальне завдання).

## 9. Результати `shared_heap.c` (Завдання 12)

```
$ ./shared_heap
Worker: value=110 address=0x55a3036912a0
Main:   value=110 address=0x55a3036912a0
```

1. **Де знаходиться `data`?** Сама змінна-pointer `data` — у stack main thread, а об'єкт `SharedData`, на який вона вказує, — у **heap** (`malloc`). Адреса `0x55a3…` — область heap поруч з програмою, а не `0x7f…` stack.
2. **Чи бачить worker ту саму пам'ять?** Так — адреса однакова, і `main` побачив зміну worker (`100 → 110`).
3. **Чому?** Heap належить process і є спільним для всіх його threads. Main передав worker'у pointer (4-й аргумент `pthread_create`), а pointer у спільному address space веде до того самого об'єкта.
4. **Якби кілька threads одночасно робили `data->value += 10`?** Це той самий read-modify-write, що й `counter++`, — виникла б race condition і lost updates. Потрібен був би mutex навколо `data->value += 10` (або щоб кожен thread мав власні дані).

### Thread return value (Завдання 13)

```
$ ./thread_result
Result = 144
```

**Чому не можна `int result = value * value; return &result;`?** `result` — локальна змінна, вона живе в **stack worker thread**. Коли `calculate()` повертається, thread завершується, і його stack звільняється — час життя (lifetime) `result` закінчився. Main отримав би dangling pointer на пам'ять, якої вже не існує, і читання `*result` — undefined behavior (сміття або crash). GCC навіть попереджає про таке: `function returns address of local variable`. Тому результат кладемо в **heap** через `malloc`: heap-об'єкт живе, доки його не звільнять, тож main спокійно читає його після `pthread_join()` і сам робить `free()`.

## 10. Схема deadlock (Завдання 14–15)

Аналіз до запуску:

```
Thread 1                       Thread 2
lock(mutex1)  ✔                lock(mutex2)  ✔
sleep(1)                       sleep(1)
lock(mutex2)  … чекає,         lock(mutex1)  … чекає,
  mutex2 тримає Thread 2         mutex1 тримає Thread 1
        ↓                              ↓
                  DEADLOCK
```

Запуск:

```
$ ./deadlock
Thread 2: locking mutex2
Thread 1: locking mutex1
Thread 2: locking mutex1
Thread 1: locking mutex2
^C
```

Рядок `critical section` не з'являється ніколи — програма висить, поки її не зупинити (`Ctrl+C`; у моєму запуску — `timeout 5`, exit code 124). `sleep(1)` гарантує, що обидва threads встигнуть взяти по першому lock, тому deadlock відтворюється щоразу.

```
         owns                      waits for
Thread 1 ─────► mutex1 ◄──────────────────── Thread 2
   │                                           ▲
   │ waits for                                 │ owns
   ▼                                           │
 mutex2 ───────────────────────────────────────┘

Circular wait:  Thread 1 → mutex2 → Thread 2 → mutex1 → Thread 1
```

Обидва threads чекають назавжди: кожен тримає lock, потрібний іншому, і не відпустить свій, доки не отримає чужий. Виконуються всі чотири умови Coffman: mutual exclusion, hold and wait, no preemption (mutex не можна відібрати силою), circular wait.

## 11. Виправлення deadlock (Завдання 16)

У `deadlock_fixed.c` `worker2()` бере locks у **тому самому порядку**, що й `worker1()`: `mutex1 → mutex2`.

```
$ ./deadlock_fixed
Thread 2: locking mutex1
Thread 1: locking mutex1
Thread 2: locking mutex2
Thread 2: critical section
Thread 1: locking mutex2
Thread 1: critical section
Main: both threads finished, no deadlock
```

Час ≈ 2.0 s (два `sleep(1)` виконуються по черзі), програма завершується.

Тепер хто першим узяв `mutex1`, той гарантовано зможе взяти й `mutex2`, бо інший thread ще навіть не дійшов до `mutex2` — він стоїть на `mutex1`. Ланцюжок «A чекає B, B чекає A» неможливий. **Усунено умову Circular Wait.**

### Race condition ≠ Deadlock (Завдання 17)

| Характеристика | Race Condition | Deadlock |
|---|---|---|
| Threads продовжують execution? | Так | Ні (заблоковані назавжди) |
| Результат може бути неправильним? | Так (lost update) | Результату взагалі немає |
| Програма може повністю перестати прогресувати? | Ні | Так |
| Пов'язано з timing/order? | Так | Так (порядок захоплення locks) |
| Mutex може допомогти? | Так — це основне рішення | Ні, mutex — частина проблеми; допомагає правильний порядок locks |
| Неправильне використання mutex може бути причиною? | Так (lock не там / не навколо всієї операції) | Так — головна причина |

```
No synchronization          →  Race Condition
Incorrect synchronization   →  Deadlock
```

## 12. Результат `parallel_sum`

```
$ ./parallel_sum
Thread 1: 1 ... 250000 -> 31250125000
Thread 2: 250001 ... 500000 -> 93750125000
Thread 3: 500001 ... 750000 -> 156250125000
Thread 4: 750001 ... 1000000 -> 218750125000
Parallel result: 500000500000
Expected result: 500000500000
Correct: YES
```

Перевірка: `N × (N + 1) / 2 = 1000000 × 1000001 / 2 = 500000500000`, і сума частин `31250125000 + 93750125000 + 156250125000 + 218750125000 = 500000500000`. ✔
Якщо N не ділиться на 4, останній thread забирає залишок (`end = N`); перевірено на `./parallel_sum 1000` → `Correct: YES`.

### Sequential vs 4-thread (додаткове завдання)

| | N = 1 000 000 | N = 1 000 000 000 |
|---|---|---|
| `sequential_sum` | 0.003 / 0.003 / 0.003 s | 1.910 / 1.936 / 1.973 s |
| `parallel_sum` (4 threads) | 0.003 / 0.003 / 0.002 s | 0.886 / 0.900 / 0.898 s |

- При N = 1 000 000 різниці немає: сама робота займає мілісекунди, і створення 4 threads з'їдає можливий виграш.
- При N = 1 000 000 000 parallel ≈ **2.1× швидше**. Більше, ніж у 2 рази, не вийде, бо cores лише 2 (4 threads ділять 2 cores). Видно і за `user` time: ≈1.78 s CPU за ≈0.9 s реального часу — обидва cores працювали одночасно.

**Коли parallelization має сенс:** задача достатньо велика, щоб overhead створення threads став неістотним; роботу можна розділити на **незалежні** частини без спільного mutable state; є вільні cores (threads > cores не прискорюють); послідовна частина (тут — лише складання 4 чисел) мала (Amdahl's Law).

## 13. Shared vs local data у `parallel_sum`

1. **Shared data:** масив `Task tasks[4]` у stack main thread — main записує туди `start`/`end`, а кожен worker отримує pointer на **свій** елемент і записує `result`. Також shared — код і константи.
2. **Thread-local data:** змінна `sum` і лічильник `i` усередині `calculate_sum()` — вони в stack кожного thread, у кожного свої.
3. **Чому mutex у циклі не потрібен?** У циклі кожен thread змінює лише власну `sum`. Спільних **записів** немає: thread 1 пише тільки в `tasks[0].result`, thread 2 — тільки в `tasks[1].result` і т.д. Різні threads не торкаються однієї змінної → немає race condition.
4. **Коли main читає результати?** Лише після `pthread_join(threads[i], NULL)`. `join` гарантує, що thread завершився і його запис у `tasks[i].result` видно main — це і є synchronization у цій програмі.
5. **Чому краще, ніж один global counter з lock на кожній ітерації?** Варіант з `lock; total += i; unlock;` дав би 1 000 000 захоплень одного mutex і постійну contention (ми бачили ~35× сповільнення в `mutex_counter`). Тут synchronization лише 4 рази (`join`), а основна робота йде повністю паралельно.

> Найкращий спосіб вирішити race condition іноді — не додати більше locks, а **зменшити shared mutable state**.

---

## 14. Відповіді на контрольні питання

1. **Thread** — потік виконання (execution flow) всередині process: власна послідовність instructions зі своїм RIP, registers і stack.
2. **Thread vs process.** Process — контейнер ресурсів з власним address space; threads одного process виконуються в одному address space і поділяють його ресурси. Processes ізольовані один від одного, threads — ні.
3. **Що threads поділяють:** code, global/static data, heap, увесь address space, відкриті файли та інші ресурси process.
4. **Що кожен thread має власне:** instruction pointer (RIP), registers, stack (RSP), execution state.
5. **Чи має кожен thread власний stack?** Так — у `thread_stacks` адреси `local` різні (`…45feeb0` і `…3dfdeb0`).
6. **Чи спільний heap?** Так — worker і main бачили один об'єкт за адресою `0x55a3036912a0` у `shared_heap`.
7. **`pthread_create()`** — створює новий thread у поточному process, який починає виконувати задану функцію із заданим аргументом.
8. **`pthread_join()`** — чекає завершення заданого thread і може отримати його return value (як `wait()` для processes).
9. **Чи гарантує порядок `pthread_create()` порядок виконання?** Ні — порядок визначає scheduler (ми бачили `2,1,4,3` і `1,4,2,3`).
10. **Concurrency vs parallelism.** Concurrency — кілька activities прогресують протягом одного періоду часу (можна й на одному core, перемикаючись). Parallelism — фізично одночасне виконання на різних cores.
11. **Shared state** — дані, доступні кільком threads одночасно (global variables, heap-об'єкти, передані pointers).
12. **Race condition** — ситуація, коли результат програми залежить від непередбачуваного порядку/timing виконання concurrent operations над shared state.
13. **Lost update** — коли два threads читають одне старе значення, і запис одного перезаписує запис іншого, тож одна зміна зникає (100 → 101 замість 102).
14. **Чому `counter++` не atomic?** На рівні CPU це три instructions — `mov` (read), `add`, `mov` (write); між ними інший thread може прочитати або записати `counter`.
15. **Critical section** — ділянка коду, що працює зі shared resource і не повинна виконуватися кількома threads одночасно (`counter++`).
16. **Mutual exclusion** — властивість: у critical section у кожен момент знаходиться не більше одного thread.
17. **Mutex** — mutual exclusion lock: об'єкт зі станами locked/unlocked, яким може володіти лише один thread.
18. **`pthread_mutex_lock()`** — захоплює mutex; якщо він вільний — thread стає власником і продовжує.
19. **Якщо mutex уже належить іншому thread** — `pthread_mutex_lock()` блокує поточний thread, доки власник не виконає `unlock`.
20. **Навіщо `pthread_mutex_unlock()`?** Щоб звільнити mutex і дати іншим threads увійти в critical section; без нього вони чекатимуть вічно.
21. **Чому велика critical section погіршує concurrency?** Поки один thread тримає lock, решта чекають; якщо в critical section зайва робота — програма стає фактично послідовною (`mutex_big_section`).
22. **Lock contention** — ситуація, коли багато threads одночасно намагаються захопити один lock і витрачають час на очікування замість роботи.
23. **Чому більше threads ≠ більша performance?** Обмежена кількість cores (у нас 2), overhead створення й перемикання threads, contention за спільні locks і послідовні частини програми, які не прискорюються.
24. **Deadlock** — кілька threads назавжди чекають ресурси, які тримають один одного, і жоден не може продовжити.
25. **Deadlock vs race condition.** При race condition threads працюють, але результат неправильний (бракує synchronization). При deadlock програма зовсім зупиняється (synchronization спроєктовано неправильно).
26. **Circular wait** — замкнений ланцюжок очікування: Thread 1 чекає ресурс Thread 2, а Thread 2 — ресурс Thread 1.
27. **Однаковий порядок locks** — якщо всі беруть `mutex1`, а потім `mutex2`, ніхто не може тримати `mutex2` і чекати на `mutex1`, тож цикл очікування не утворюється (`deadlock_fixed`).
28. **Starvation** — thread може виконуватися, але довго (або ніколи) не отримує потрібний ресурс чи CPU, бо його постійно випереджають інші; система при цьому працює.
29. **Чому local accumulation кращий?** Немає shared mutable state у циклі → немає races і не потрібні locks; synchronization лише 4 рази на `join` замість мільйона lock/unlock; threads реально працюють паралельно.
30. **Чому 100 успішних запусків нічого не доводять?** Race проявляється лише за певного interleaving, яке може трапитися рідко або на іншій машині/навантаженні. У нас `race.c` 19 разів із 30 дав правильний результат, хоча програма некоректна.

## 15. Висновок

- Threads одного process поділяють code, data, heap і address space (однакова адреса `value` і heap-об'єкта), але мають власні stacks і registers (різні адреси `local`).
- Порядок виконання threads визначає scheduler, а не порядок `pthread_create()`.
- `counter++` компілюється в три instructions (`mov`/`add`/`mov`), тому два threads без synchronization втрачали майже половину інкрементів (≈1 000 000–1 100 000 замість 2 000 000) — це race condition і lost update. Іноді результат випадково правильний, що не робить програму коректною.
- Mutex навколо critical section дав 2 000 000 у кожному запуску, але ціною ~35× сповільнення (contention); надто велика critical section повністю прибирає паралельність.
- Неправильний порядок захоплення двох mutex дає deadlock (circular wait); однаковий порядок `mutex1 → mutex2` його усуває.
- У `parallel_sum` кожен thread рахує власну суму без locks, main об'єднує результати після `pthread_join()`: результат правильний, а на великому N програма ≈2.1× швидша на 2 cores. Найкраща synchronization — менше shared mutable state.
