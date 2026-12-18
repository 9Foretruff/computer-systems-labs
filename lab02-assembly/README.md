# Lab 2. Від C до Assembly та машинного коду

**Курс:** Архітектура ЕОМ, операційні системи та системне програмування
**Виконав:** Рокітько Максим Володимирович, група КН-25

**Середовище:** Ubuntu 24.04.5 LTS, `x86_64`, GCC 13.3.0, GNU objdump (binutils 2.42).
Усі програми компілюються з `-Wall -Wextra` без попереджень. Assembly — у **Intel syntax** (`-masm=intel`).

> Згенеровані `.s` та виконувані файли не комітяться (див. `.gitignore`) — їх можна відтворити командами нижче. Конкретні адреси й байти в цьому звіті отримані з моїх виконуваних файлів; в іншій версії GCC вони можуть дещо відрізнятися.

## Файли та команди

| Файл | Що досліджуємо |
|------|----------------|
| `arithmetic.c` | перший Assembly, AT&T vs Intel syntax |
| `operations.c` | арифметика у функції, виклик `call`/`ret`, machine code, `-O0` vs `-O2` |
| `condition.c` | `if/else` на машинному рівні |
| `loop.c` | цикл `for` на машинному рівні |
| `optimize.c` | обчислення константи компілятором |
| `analyze.c` | фінальне завдання: функція з 2 параметрами, арифметикою, `if/else`, циклом |

```bash
cd lab02-assembly

# компіляція та запуск
gcc -Wall -Wextra -O0 operations.c -o operations && ./operations

# Assembly (Intel syntax, без оптимізації)
gcc -Wall -Wextra -O0 -S -masm=intel operations.c -o operations.s

# дизасемблювання реального executable
objdump -d -M intel operations

# порівняння оптимізації
gcc -O0 -S -masm=intel operations.c -o operations_O0.s
gcc -O2 -S -masm=intel operations.c -o operations_O2.s
diff -u operations_O0.s operations_O2.s
```

---

## Підготовка: `arithmetic.c`

```
$ ./arithmetic
Result: 12
```

**Прогноз до аналізу Assembly — що має зробити CPU для `int result = a + b;`:**
1. взяти значення `a` з пам'яті;
2. взяти значення `b` з пам'яті;
3. додати їх у самому процесорі (у регістрі);
4. записати отриману суму в пам'ять, туди, де зберігається `result`.

## Завдання 1. Отримуємо Assembly

`gcc -Wall -Wextra -O0 -S arithmetic.c -o arithmetic.s` — файл має **55 рядків**, хоча в `main` лише 3 рядки логіки: крім інструкцій там директиви асемблера (`.file`, `.section`, `.cfi_*`, рядок `"Result: %d\n"` тощо).

Функція `main` (AT&T syntax за замовчуванням, директиви `.cfi_*` прибрано):

```asm
main:
	endbr64
	pushq	%rbp
	movq	%rsp, %rbp
	subq	$16, %rsp
	movl	$5, -12(%rbp)        # a = 5
	movl	$7, -8(%rbp)         # b = 7
	movl	-12(%rbp), %edx      # edx = a
	movl	-8(%rbp), %eax       # eax = b
	addl	%edx, %eax           # eax = eax + edx   <-- додавання
	movl	%eax, -4(%rbp)       # result = eax
	movl	-4(%rbp), %eax
	movl	%eax, %esi           # 2-й аргумент printf = result
	leaq	.LC0(%rip), %rax
	movq	%rax, %rdi           # 1-й аргумент printf = адреса рядка формату
	movl	$0, %eax
	call	printf@PLT           # <-- виклик printf
	movl	$0, %eax             # return 0
	leave
	ret                          # <-- повернення
```

Знайдено: `main:`, інструкції `mov`, додавання `addl`, виклик `call printf@PLT`, інструкцію `ret`.

1. **Чи кожному рядку C відповідає одна інструкція?** Ні. `int result = a + b;` перетворився на 4 інструкції (2 завантаження, додавання, збереження), `printf(...)` — на 6, а ще є пролог/епілог функції (`push rbp`, `mov rbp, rsp`, `leave`), яких у C взагалі немає.
2. **Чи є змінні з назвами `a`, `b`, `result`?** Ні. Назви зникли — замість них зміщення відносно `rbp`: `a` → `-12(%rbp)`, `b` → `-8(%rbp)`, `result` → `-4(%rbp)`.
3. **Скільки інструкцій у тілі `main()`?** 19 інструкцій.
4. **Чи є додавання?** Так — `addl %edx, %eax`.

## Intel syntax

`gcc -Wall -Wextra -O0 -S -masm=intel arithmetic.c -o arithmetic_intel.s`:

```asm
	mov	DWORD PTR -12[rbp], 5
	mov	DWORD PTR -8[rbp], 7
	mov	edx, DWORD PTR -12[rbp]
	mov	eax, DWORD PTR -8[rbp]
	add	eax, edx
	mov	DWORD PTR -4[rbp], eax
	...
	call	printf@PLT
	mov	eax, 0
	leave
	ret
```

Різниця синтаксисів: в AT&T порядок `джерело, призначення` (`addl %edx, %eax`), регістри з `%`, константи з `$`, суфікс розміру `l`/`q`. В Intel — `призначення, джерело` (`add eax, edx`), без префіксів, розмір пам'яті явно: `DWORD PTR` (4 байти). Інструкції ті самі — змінюється лише запис.

## Завдання 2. Арифметична операція

```
$ ./operations
30
```

Функція `calculate` (`-O0`, Intel):

```asm
calculate:
	endbr64
	push	rbp
	mov	rbp, rsp
	mov	DWORD PTR -20[rbp], edi     # a (1-й аргумент приходить в edi)
	mov	DWORD PTR -24[rbp], esi     # b (2-й аргумент приходить в esi)
	mov	edx, DWORD PTR -20[rbp]     # edx = a
	mov	eax, DWORD PTR -24[rbp]     # eax = b
	add	eax, edx                    # eax = a + b
	mov	DWORD PTR -4[rbp], eax      # result = eax
	mov	eax, DWORD PTR -4[rbp]      # результат у eax для return
	pop	rbp
	ret
```

**Регістри:** аргументи передаються через `edi` (a) і `esi` (b) — так вимагає System V AMD64 ABI. Обчислення йде в `eax`/`edx`, результат повертається в `eax`.

### Експеримент: зміна операції

Тіло `calculate` змінювалося на `a - b` та `a * b`, Assembly перегенеровувався:

| C | Основна Assembly-інструкція | Фрагмент |
|---|---|---|
| `a + b` | `add` | `mov edx, a` · `mov eax, b` · **`add eax, edx`** |
| `a - b` | `sub` | `mov eax, a` · **`sub eax, DWORD PTR -24[rbp]`** |
| `a * b` | `imul` | `mov eax, a` · **`imul eax, DWORD PTR -24[rbp]`** |

**Що змінилося?** Змінилася лише одна інструкція в середині функції — `add` → `sub` → `imul`; пролог, збереження аргументів, повернення через `eax` і `ret` лишилися ідентичними. Для `+` компілятор завантажив обидва операнди в регістри, а для `-` і `*` другий операнд узяв прямо з пам'яті (`sub eax, DWORD PTR -24[rbp]`). Для віднімання порядок важливий, тому в `eax` завантажується саме `a`. `imul` — множення **знакових** чисел (бо `int`).

## Завдання 3. `if` на машинному рівні

```
$ ./condition
20
```

```asm
max_value:
	endbr64
	push	rbp
	mov	rbp, rsp
	mov	DWORD PTR -4[rbp], edi      # a
	mov	DWORD PTR -8[rbp], esi      # b
	mov	eax, DWORD PTR -4[rbp]      # eax = a
	cmp	eax, DWORD PTR -8[rbp]      # порівняти a з b (встановлює прапорці)
	jle	.L2                         # якщо a <= b — стрибок на гілку else
	mov	eax, DWORD PTR -4[rbp]      # гілка then: eax = a
	jmp	.L3                         # оминути else
.L2:
	mov	eax, DWORD PTR -8[rbp]      # гілка else: eax = b
.L3:
	pop	rbp
	ret
```

| C | Assembly |
|---|---|
| `if (a > b)` | `cmp eax, DWORD PTR -8[rbp]` + `jle .L2` |
| `return a` | `mov eax, DWORD PTR -4[rbp]` + `jmp .L3` |
| `else` | мітка `.L2:` |
| `return b` | `mov eax, DWORD PTR -8[rbp]` → `.L3:` `pop rbp` / `ret` |

Зверніть увагу: компілятор **інвертував умову**. У C написано `a > b`, а в Assembly — `jle` (jump if less or equal): якщо умова `if` **не** виконується, CPU перестрибує гілку `then`. Гілка `then` закінчується безумовним `jmp`, щоб не виконати ще й `else`.

**Чи існує машинна інструкція `IF`?** Ні. У CPU немає «блоків коду» і `if`. Є дві примітивні дії:
1. `cmp` — обчислює `a - b`, результат відкидає, але встановлює **прапорці** (ZF, SF, OF, CF);
2. умовний перехід (`jle`, `jg`, `je`, `jne` …) — перевіряє прапорці і або змінює `RIP` (стрибок на іншу адресу), або йде до наступної інструкції.

`if/else` = порівняння + умовний стрибок + безумовний стрибок через іншу гілку.

## Завдання 4. Цикл

```
$ ./loop
15
```

```asm
sum_to:
	endbr64
	push	rbp
	mov	rbp, rsp
	mov	DWORD PTR -20[rbp], edi     # n
	mov	DWORD PTR -8[rbp], 0        # sum = 0          ← ініціалізація
	mov	DWORD PTR -4[rbp], 1        # i = 1            ← ініціалізація
	jmp	.L2                         # одразу на перевірку умови
.L3:                                    # ← тіло циклу
	mov	eax, DWORD PTR -4[rbp]
	add	DWORD PTR -8[rbp], eax      # sum += i
	add	DWORD PTR -4[rbp], 1        # i++              ← зміна i
.L2:
	mov	eax, DWORD PTR -4[rbp]
	cmp	eax, DWORD PTR -20[rbp]     # i порівняти з n  ← comparison
	jle	.L3                         # i <= n → назад у тіло ← conditional jump / jump back
	mov	eax, DWORD PTR -8[rbp]      # return sum
	pop	rbp
	ret
```

| Частина циклу C | Assembly |
|---|---|
| `int sum = 0; int i = 1` | `mov DWORD PTR -8[rbp], 0` · `mov DWORD PTR -4[rbp], 1` |
| перша перевірка | `jmp .L2` |
| `i <= n` | `cmp eax, DWORD PTR -20[rbp]` |
| повтор, якщо умова істинна | `jle .L3` (стрибок **назад**) |
| `sum += i` | `add DWORD PTR -8[rbp], eax` |
| `i++` | `add DWORD PTR -4[rbp], 1` |

GCC розмістив перевірку умови **після** тіла: спочатку `jmp` на умову, а далі один умовний перехід `jle .L3` і повторює тіло, і вирішує, чи виходити.

1. **Порівняння:** `cmp eax, DWORD PTR -20[rbp]`.
2. **Перехід:** `jle .L3` (умовний, назад) і `jmp .L2` (безумовний, на першу перевірку).
3. **Чи є `for`?** Ні. Є лише мітки, `cmp` та переходи.
4. **Як CPU знає, що треба повторити?** `cmp` встановлює прапорці; `jle` бачить, що `i <= n`, і записує в `RIP` адресу початку тіла — виконання знову йде з тієї ж інструкції. Коли `i > n`, стрибка немає, і CPU йде далі до `return`.

## Завдання 5. Виклик функції

`main` з `operations.c`:

```asm
main:
	endbr64
	push	rbp
	mov	rbp, rsp
	sub	rsp, 16
	mov	esi, 20              # 2-й аргумент
	mov	edi, 10              # 1-й аргумент
	call	calculate            # ← виклик calculate
	mov	DWORD PTR -4[rbp], eax   # value = результат з eax
	...
```

1. **Де виклик `calculate`:** у `main`, `call calculate` (в executable — адреса `0x117d`: `e8 c7 ff ff ff call 1149 <calculate>`).
2. **Де починається `calculate`:** мітка `calculate:` (адреса `0x1149`).
3. **Де функція завершується:** після `pop rbp` на `ret` (адреса `0x1166`).
4. **`ret`:** останній рядок `calculate`, байт `c3`.
5. **Регістр із результатом:** `eax` (`mov eax, DWORD PTR -4[rbp]` перед `ret`), і в `main` після `call` значення забирається саме з `eax`.

**Чому після `call` CPU має знати, куди повернутися?** Функцію можна викликати з багатьох місць, і після її завершення виконання має продовжитися з інструкції, що йде **відразу після** конкретного `call` (тут — `0x1182`). Тому `call` перед переходом зберігає адресу повернення (на стеку), а `ret` її забирає і записує в `RIP`.

## Завдання 6–7. Machine code

`objdump -d -M intel operations`:

```
0000000000001149 <calculate>:
    1149:	f3 0f 1e fa          	endbr64
    114d:	55                   	push   rbp
    114e:	48 89 e5             	mov    rbp,rsp
    1151:	89 7d ec             	mov    DWORD PTR [rbp-0x14],edi
    1154:	89 75 e8             	mov    DWORD PTR [rbp-0x18],esi
    1157:	8b 55 ec             	mov    edx,DWORD PTR [rbp-0x14]
    115a:	8b 45 e8             	mov    eax,DWORD PTR [rbp-0x18]
    115d:	01 d0                	add    eax,edx
    115f:	89 45 fc             	mov    DWORD PTR [rbp-0x4],eax
    1162:	8b 45 fc             	mov    eax,DWORD PTR [rbp-0x4]
    1165:	5d                   	pop    rbp
    1166:	c3                   	ret
...
    117d:	e8 c7 ff ff ff       	call   1149 <calculate>
```

**Три інструкції: адреса → байти → Assembly**

| Address | Machine-code bytes | Assembly |
|---|---|---|
| `0x115d` | `01 d0` | `add eax, edx` |
| `0x1157` | `8b 55 ec` | `mov edx, DWORD PTR [rbp-0x14]` |
| `0x117d` | `e8 c7 ff ff ff` | `call 1149 <calculate>` |
| `0x1166` | `c3` | `ret` |

У `call` байт `e8` — код операції, а `c7 ff ff ff` — **відносне** зміщення −0x39 (little-endian!): `0x1182 − 0x39 = 0x1149`, тобто адреса `calculate`.

1. **Що зберігається у виконуваному файлі?** Machine code — байти. Тексту Assembly у файлі немає.
2. **Навіщо objdump показує Assembly?** Він **дизасемблює**: декодує байти назад у мнемоніки, щоб людина могла їх прочитати.
3. **Чи всі інструкції однакової довжини?** Ні — x86-64 має змінну довжину: `ret` = 1 байт, `add eax, edx` = 2, `mov` з пам'яті = 3, `endbr64` = 4, `call` = 5, `lea rax, [rip+…]` = 7 байтів.
4. **Чому Assembly зручніший?** `add eax, edx` одразу каже, що відбувається; `01 d0` треба розкодовувати за таблицями ISA. Мнемоніки, назви регістрів і символи (`<calculate>`) роблять код читабельним.

## Завдання 8. Оптимізація: `-O0` проти `-O2`

`operations_O0.s` — 78 рядків, `operations_O2.s` — 58; `diff -u` показує 56 доданих або видалених рядків.

**`calculate`**

| `-O0` (12 інструкцій) | `-O2` (3 інструкції) |
|---|---|
| `push rbp` / `mov rbp, rsp`<br>`mov [rbp-20], edi` / `mov [rbp-24], esi`<br>`mov edx, …` / `mov eax, …`<br>`add eax, edx`<br>`mov [rbp-4], eax` / `mov eax, [rbp-4]`<br>`pop rbp` / `ret` | `endbr64`<br>`lea eax, [rdi+rsi]`<br>`ret` |

**`main` з `-O2`:**

```asm
main:
	endbr64
	sub	rsp, 8
	mov	edx, 30                 # результат calculate(10, 20) уже обчислено!
	mov	edi, 2
	xor	eax, eax
	lea	rsi, .LC0[rip]
	call	__printf_chk@PLT
	xor	eax, eax                # return 0
	add	rsp, 8
	ret
```

Що зробив оптимізатор:
- **прибрав роботу з пам'яттю** — аргументи лишаються в регістрах, немає копіювання на стек і назад;
- **замінив `add` на `lea eax, [rdi+rsi]`** — обчислення адреси, використане як додавання двох регістрів однією інструкцією;
- **inlining** — у `main` немає `call calculate`; більше того, **результат 30 обчислено під час компіляції** (`mov edx, 30`);
- `mov eax, 0` замінено на коротший `xor eax, eax`;
- `printf` замінено на `__printf_chk` — захищена версія (у Ubuntu з `-O2` за замовчуванням увімкнено `_FORTIFY_SOURCE`), тому з'явився додатковий аргумент `edi = 2`.

Сама функція `calculate` у `-O2` лишилася (її можуть викликати з інших файлів), але `main` її не викликає.

## Завдання 9. Передбачте результат компілятора

**Прогноз:** варіант **B** — оптимізуючий компілятор одразу поверне 30.

Результат:

| | `answer` | `main` |
|---|---|---|
| `-O0` | `push rbp` · `mov rbp, rsp` · **`mov eax, 30`** · `pop rbp` · `ret` | `push rbp` · `mov rbp, rsp` · **`call answer`** · `pop rbp` · `ret` |
| `-O2` | **`mov eax, 30`** · `ret` | **`mov eax, 30`** · `ret` (без `call`) |

Прогноз підтвердився, і навіть сильніше: **уже на `-O0` немає `add`** — GCC обчислює константний вираз `10 + 20` ще на етапі розбору (constant folding). Різниця з `-O2` — у тому, що `-O2` прибирає пролог/епілог і **вбудовує** `answer()` у `main`: виклику немає взагалі. Перевірка: `./optimize; echo $?` → `30`.

**Чому компілятор має право замінити `10 + 20` на `30`?** Стандарт C вимагає лише, щоб **спостережувана поведінка** програми (вивід, повернене значення, звернення до `volatile`, файли) була такою самою, як описано в коді (правило «as-if»). Як саме отримано результат — справа компілятора. `10 + 20` завжди дає 30, тому обчислити це заздалегідь — коректно і швидше.

## Фінальне завдання — `analyze.c`

Функція `weighted_steps(a, b)`: порівнює два числа; більше стає «кроком», менше — кількістю повторень; у циклі додає крок до суми і повертає `сума − кількість`. Якщо числа рівні — повертає `2 * a * b`.

```
$ gcc -Wall -Wextra -O0 analyze.c -o analyze && ./analyze
weighted_steps(7, 3) = 18
weighted_steps(2, 9) = 16
weighted_steps(4, 4) = 32
```

(Перевірка вручну: 7·3 − 3 = 18; 9·2 − 2 = 16; 2·4·4 = 32.)

Фрагмент `objdump -d -M intel analyze`:

```
0000000000001149 <weighted_steps>:
    ...
    1157:	8b 45 ec             	mov    eax,DWORD PTR [rbp-0x14]
    115a:	3b 45 e8             	cmp    eax,DWORD PTR [rbp-0x18]     ; if (a > b)
    115d:	7e 0e                	jle    116d <weighted_steps+0x24>   ; ні → else if
    ...
    116d:	8b 45 ec             	mov    eax,DWORD PTR [rbp-0x14]
    1170:	3b 45 e8             	cmp    eax,DWORD PTR [rbp-0x18]     ; else if (a < b)
    1173:	7d 0e                	jge    1183 <weighted_steps+0x3a>
    ...
    1183:	8b 45 ec             	mov    eax,DWORD PTR [rbp-0x14]
    1186:	0f af 45 e8          	imul   eax,DWORD PTR [rbp-0x18]     ; a * b
    118a:	01 c0                	add    eax,eax                      ; * 2
    118c:	eb 28                	jmp    11b6 <weighted_steps+0x6d>
    118e:	c7 45 f8 00 00 00 00 	mov    DWORD PTR [rbp-0x8],0x0      ; total = 0
    1195:	c7 45 fc 00 00 00 00 	mov    DWORD PTR [rbp-0x4],0x0      ; i = 0
    119c:	eb 0a                	jmp    11a8 <weighted_steps+0x5f>   ; на перевірку умови
    119e:	8b 45 f0             	mov    eax,DWORD PTR [rbp-0x10]     ; тіло циклу
    11a1:	01 45 f8             	add    DWORD PTR [rbp-0x8],eax      ; total = total + step
    11a4:	83 45 fc 01          	add    DWORD PTR [rbp-0x4],0x1      ; i++
    11a8:	8b 45 fc             	mov    eax,DWORD PTR [rbp-0x4]
    11ab:	3b 45 f4             	cmp    eax,DWORD PTR [rbp-0xc]      ; i < count
    11ae:	7c ee                	jl     119e <weighted_steps+0x55>   ; назад у тіло
    11b0:	8b 45 f8             	mov    eax,DWORD PTR [rbp-0x8]
    11b3:	2b 45 f4             	sub    eax,DWORD PTR [rbp-0xc]      ; total - count
    11b6:	5d                   	pop    rbp
    11b7:	c3                   	ret
```

У `main`: `11ca: e8 7a ff ff ff  call 1149 <weighted_steps>`.

**Знайдено в реальному коді:**

| Що | Адреса | Інструкція |
|---|---|---|
| арифметика | `0x11a1`, `0x1186`, `0x11b3` | `add`, `imul`, `sub` |
| comparison | `0x115a`, `0x1170`, `0x11ab` | `cmp` |
| conditional jump | `0x115d`, `0x1173`, `0x11ae` | `jle`, `jge`, `jl` |
| цикл | `0x119e`–`0x11ae` | тіло + `cmp` + `jl` назад |
| call | `0x11ca` (у `main`) | `call 1149 <weighted_steps>` |
| ret | `0x11b7` | `ret` |

**Три інструкції: C → Assembly → machine code** (байти з мого executable)

| C | Assembly | Machine-code bytes |
|---|---|---|
| `total = total + step;` | `add DWORD PTR [rbp-0x8], eax` | `01 45 f8` |
| `i < count` (умова циклу) | `cmp eax, DWORD PTR [rbp-0xc]` → `jl 119e` | `3b 45 f4` → `7c ee` |
| `return total - count;` | `sub eax, DWORD PTR [rbp-0xc]` | `2b 45 f4` |

Цікаві спостереження:
- `jl` закодовано як `7c ee`: `ee` = −18 у two's complement (з Lab 1!). Перехід **відносний**: `0x11b0 − 18 = 0x119e` — назад на початок тіла циклу.
- `2 * a * b` компілятор зробив як `imul` + `add eax, eax`: множення на 2 замінено додаванням числа до самого себе.
- `if / else if / else` дав **два** `cmp` і два умовні переходи — по одному на кожну перевірку.

## Відповіді на контрольні питання

1. **ISA** (Instruction Set Architecture) — архітектура системи команд: набір інструкцій, регістрів, режимів адресації та їх кодування, які процесор розуміє. Це «контракт» між програмами й апаратурою (тут — x86-64).
2. **Чому CPU не виконує C?** CPU вміє лише декодувати й виконувати байти машинних інструкцій своєї ISA. C — текст для людини; його має перекласти компілятор.
3. **Assembly vs machine code.** Machine code — двійкові байти, які виконує CPU (`01 d0`). Assembly — текстовий запис тих самих інструкцій мнемоніками (`add eax, edx`), майже один до одного. Асемблер перетворює Assembly на machine code, дизасемблер — навпаки.
4. **`-S`** — зупинити компіляцію після генерації Assembly і записати його у файл `.s`, без асемблювання й лінкування.
5. **Навіщо `-O0`?** Без оптимізації код прямо відповідає рядкам C: кожна змінна в пам'яті, кожна операція видно окремо. Так легко зіставити C та Assembly.
6. **Operand** — дані, з якими працює інструкція: регістр (`eax`), константа (`5`), пам'ять (`DWORD PTR [rbp-4]`). У `add eax, edx` — два операнди.
7. **`mov`** — копіює дані: регістр ↔ регістр, константа → регістр/пам'ять, пам'ять ↔ регістр.
8. **`cmp`** — віднімає операнди, результат не зберігає, але встановлює прапорці стану, які потім перевіряє умовний перехід.
9. **`if`** — `cmp` + умовний стрибок (часто з інвертованою умовою) через гілку `then`, і `jmp` через гілку `else`.
10. **Цикл** — ініціалізація, тіло, зміна лічильника, `cmp` та умовний перехід **назад** на початок тіла.
11. **`call`** — зберігає адресу наступної інструкції (на стеку) і переходить на початок функції.
12. **`ret`** — забирає збережену адресу повернення і продовжує виконання з неї.
13. **Чому рядок C ≠ одна інструкція?** C — високорівнева мова: один рядок може вимагати завантаження з пам'яті, обчислення, збереження, підготовки аргументів (`a + b` → 4 інструкції, `printf` → 6). І навпаки, оптимізатор може звести кілька рядків C до однієї інструкції або до нуля.
14. **`objdump -d`** — дизасемблює виконувані секції файлу: адреса, байти machine code та відповідні Assembly-інструкції.
15. **Чому `-O0` і `-O2` різні?** На `-O2` компілятор застосовує оптимізації: тримає значення в регістрах, прибирає зайві операції, вбудовує функції, обчислює константи заздалегідь. Тож один C-код має багато коректних Assembly-представлень (`calculate`: 12 інструкцій проти 3).
16. **Чи може компілятор видалити частину коду?** Так, якщо це не змінює спостережувану поведінку (правило as-if): невикористані обчислення, мертвий код, виклики функцій, що були вбудовані, обчислення констант. У нас `10 + 20` перетворилось на 30, а `call calculate` зник з `main` на `-O2`. Не можна прибрати те, що впливає на вивід, повернене значення, `volatile` тощо.

## Висновок

- CPU виконує не C, а **machine code** — байти інструкцій x86-64; Assembly — лише їх читабельний запис, `objdump` повертає одне з іншого (`01 d0` ⇄ `add eax, edx`).
- У скомпільованому коді **немає назв змінних, `if`, `for` і функцій як конструкцій**: є регістри, зміщення від `rbp`, `cmp`, переходи, `call` і `ret`.
- Арифметика C відображається прямо в інструкції: `+` → `add`, `-` → `sub`, `*` → `imul`; результат функції повертається в `eax`.
- `if` і цикли реалізуються однаково — порівняння, прапорці та умовні/безумовні переходи; цикл — це стрибок назад.
- Інструкції x86-64 мають різну довжину (1–7 байтів у наших прикладах), переходи кодуються відносними зміщеннями.
- Оптимізація радикально змінює код: `-O2` прибрав роботу з пам'яттю, вбудував `calculate` і обчислив результат `30` ще під час компіляції. Один і той самий C-код не має єдиного Assembly-представлення.
