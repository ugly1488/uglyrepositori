#include <stdio.h>
#include <stdlib.h>
#include <ctype.h>
#include <windows.h>
#include <string.h>
#include <stdarg.h>
#include <time.h>

/* --- Константы ---
   В C "const int" — не константа времени компиляции, поэтому
   в размерах массивов ниже стоят числовые литералы. Если поменяете
   константу — не забудьте поменять и соответствующий литерал. */
const int FIELD_SIZE   = 10;
const int MAX_SHIPS    = 10;
const int TOTAL_HP     = 20;        /* 4+3+3+2+2+2+1+1+1+1 */
const int MSG_BUF_SIZE = 256;
const int MAX_ATTEMPTS = 1000;      /* защита от зависания при СЛУЧАЙНОЙ расстановке */
const int NUM_DIRS     = 4;         /* направлений добивания вокруг раненой клетки */

/* --- Прототипы, чтобы функции можно было вызывать до их определения --- */
void setMsg(const char* fmt, ...);
void clearInput(void);
int  askNumber(int min, int max, const char* prompt);
int  letterToCol(char c);
void printGlyph(char c);
int  readMove(char* colCh, int* y);
void matrx(void);
void showBoth(void);
void show(void);
int  canPlace(int x, int y, int dir, int size);
void placeShip(void);
void placeShipRandom(void);
int  isSunk(char id);
void markShipAsSunk(char id);
int  aiChooseShot(int* outX, int* outY);
int  opponentTurn(void);
int  myTurn(void);

/* --- Поля ---
   Размеры массивов — числовые литералы, потому что MSVC в режиме C
   не принимает const int в объявлении размера (expected constant expression). */
char field[10][10];     /* мои корабли и мои попадания от соперника (FIELD_SIZE) */
char shipId[10][10];    /* ID моих кораблей ('0'..'9') (FIELD_SIZE) */
char shotField[10][10]; /* мои выстрелы ('.' нет, 'o' мимо, 'X' попал, 'K' убил) (FIELD_SIZE) */

char statusMsg[256] = "Начало игры. Расставьте корабли."; /* MSG_BUF_SIZE */

int myAliveCount = 20; /* TOTAL_HP: сколько моих клеток ещё живы */
int mySunkCount = 0;   /* сколько кораблей соперника потоплено (со слов соперника) */

/* Действие вне хода: 0 — нет, 1 — сдаться, 2 — начать заново */
int g_action = 0;

/* --- Вспомогательные функции --- */

void setMsg(const char* fmt, ...) {
    va_list args;
    va_start(args, fmt);
    vsprintf_s(statusMsg, MSG_BUF_SIZE, fmt, args);
    va_end(args);
}

void clearInput(void) {
    int c;
    while ((c = getchar()) != '\n' && c != EOF) {
        /* очищаем буфер */
    }
    if (c == EOF) {
        fprintf(stderr, "\nВвод завершён. Выход из игры.\n");
        exit(0);
    }
}

/* Спрашивает число в диапазоне [min..max] */
int askNumber(int min, int max, const char* prompt) {
    int value = 0;
    while (1) {
        fflush(stdout);
        printf("%s", prompt);
        if (scanf_s("%d", &value) != 1) {
            clearInput();
            printf("Ошибка: введите число от %d до %d.\n", min, max);
            continue;
        }
        clearInput();
        if (value >= min && value <= max) return value;
        printf("Ошибка: введите число от %d до %d.\n", min, max);
    }
}

/* Переводит букву столбца (латиница A-J или русские А-К) в индекс 0..9 */
int letterToCol(char c) {
    static const char lat[]   = "ABCDEFGHIJ";
    static const char rusUp[] = "АБВГДЕЖЗИК";
    static const char rusLo[] = "абвгдежзик";

    if (c == '\0') return -1;

    const char* p = strchr(lat, (char)toupper((unsigned char)c));
    if (p) return (int)(p - lat);

    p = strchr(rusUp, c);
    if (p) return (int)(p - rusUp);

    p = strchr(rusLo, c);
    if (p) return (int)(p - rusLo);

    return -1;
}

/* Печать клетки с символом и цветом */
void printGlyph(char c) {
    HANDLE h = GetStdHandle(STD_OUTPUT_HANDLE);
    wchar_t wch;
    WORD attr = 7;
    DWORD written = 0;

    switch (c) {
    case '.': wch = L'\x2665'; attr = 8; break;   /* ♥ тёмно-серый (вода) */
    case 's': wch = L'\x25A0'; attr = 15; break;  /* ■ ярко-белый (целый корабль) */
    case 'X': wch = L'\x2716'; attr = 12; break;  /* ✖ ярко-красный (попал/ранил) */
    case 'K': wch = L'\x2620'; attr = 4; break;   /* ☠ бордовый (убит) */
    case 'o': wch = L'\x00B7'; attr = 8; break;   /* · тёмно-серый (промах) */
    default:  wch = (wchar_t)(unsigned char)c; attr = 7; break;
    }

    fflush(stdout);
    SetConsoleTextAttribute(h, attr);
    WriteConsoleW(h, &wch, 1, &written, NULL);
    SetConsoleTextAttribute(h, 7);
}

/* --- Чтение хода с поддержкой команд ---
   Возвращает:
     0 — обычный выстрел (заполнены colCh и y)
     1 — команда "С" (сдаться)
     2 — команда "Н" (начать заново)
     3 — команда Enter или "О" (соперник играет сам, компьютер)
    -1 — ошибка ввода */
int readMove(char* colCh, int* y) {
    char buf[64];

    if (fgets(buf, sizeof(buf), stdin) == NULL) {
        fprintf(stderr, "\nВвод завершён. Выход из игры.\n");
        exit(0);
    }

    /* Если строка не влезла в буфер — дочищаем stdin,
       чтобы хвост не считался командой на следующем ходу */
    if (strchr(buf, '\n') == NULL) {
        int c;
        while ((c = getchar()) != '\n' && c != EOF) { }
        if (c == EOF) {
            fprintf(stderr, "\nВвод завершён. Выход из игры.\n");
            exit(0);
        }
    }

    /* Убираем пробелы в начале и хвостовые символы */
    char* p = buf;
    while (*p == ' ' || *p == '\t') p++;
    size_t len = strlen(p);
    while (len > 0 && (p[len - 1] == '\n' || p[len - 1] == '\r' ||
        p[len - 1] == ' ' || p[len - 1] == '\t')) {
        p[--len] = '\0';
    }

    if (len == 0) return 3; /* пустая строка (Enter) — соперник играет сам */

    /* Команды: одна буква — С/S, Н/N, О/O */
    if (len == 1) {
        if (p[0] == 'С' || p[0] == 'с' || p[0] == 'S' || p[0] == 's') return 1;
        if (p[0] == 'Н' || p[0] == 'н' || p[0] == 'N' || p[0] == 'n') return 2;
        if (p[0] == 'О' || p[0] == 'о' || p[0] == 'O' || p[0] == 'o') return 3;
    }

    /* Обычный ход: буква + число */
    if (sscanf_s(p, " %c %d", colCh, 1, y) == 2) return 0;

    return -1;
}

/* --- Инициализация и отрисовка --- */

void matrx(void) {
    for (int i = 0; i < FIELD_SIZE; i++)
        for (int j = 0; j < FIELD_SIZE; j++) {
            field[i][j] = '.';
            shipId[i][j] = '.';
            shotField[i][j] = '.';
        }
}

/* Обе карты: мои корабли + мои выстрелы */
void showBoth(void) {
    system("cls");
    printf(" ВАШИ КОРАБЛИ                 ВАШИ ВЫСТРЕЛЫ\n");
    printf("    А Б В Г Д Е Ж З И К       А Б В Г Д Е Ж З И К\n");
    printf("    ....................      ....................\n");

    for (int i = 0; i < FIELD_SIZE; i++) {
        printf("%2d |", i + 1);
        for (int j = 0; j < FIELD_SIZE; j++) {
            printGlyph(field[i][j]);
            printf(" ");
        }
        printf("| ");

        printf("%2d |", i + 1);
        for (int j = 0; j < FIELD_SIZE; j++) {
            printGlyph(shotField[i][j]);
            printf(" ");
        }
        printf("|\n");
    }
    printf("    ....................      ....................\n");

    printf("\nВаших живых клеток: %d из %d | Потоплено у соперника: %d из %d\n",
        myAliveCount, TOTAL_HP, mySunkCount, MAX_SHIPS);
    printf("> %s\n", statusMsg);
    printf("Команды: С — сдаться, Н — начать заново.\n");
}

/* Только своё поле (для расстановки) */
void show(void) {
    system("cls");
    printf(" ВАШИ КОРАБЛИ\n");
    printf("    А Б В Г Д Е Ж З И К\n");
    printf("    ....................\n");
    for (int i = 0; i < FIELD_SIZE; i++) {
        printf("%2d |", i + 1);
        for (int j = 0; j < FIELD_SIZE; j++) {
            printGlyph(field[i][j]);
            printf(" ");
        }
        printf("|\n");
    }
    printf("    ....................\n");
    printf("\n> %s\n", statusMsg);
}

/* --- Логика расстановки --- */

/* Проверка: можно ли ставить корабль (корабли не касаются друг друга) */
int canPlace(int x, int y, int dir, int size) {
    for (int k = 0; k < size; k++) {
        int cx = (dir == 1) ? x + k : x;
        int cy = (dir == 1) ? y - 1 : y - 1 + k;

        for (int dy = -1; dy <= 1; dy++) {
            for (int dx = -1; dx <= 1; dx++) {
                int nx = cx + dx;
                int ny = cy + dy;

                if (nx < 0 || nx >= FIELD_SIZE || ny < 0 || ny >= FIELD_SIZE)
                    continue;

                if (field[ny][nx] != '.')
                    return 0;
            }
        }
    }
    return 1;
}

/* Ручная расстановка моих кораблей */
void placeShip(void) {
    const int ships[10] = { 4, 3, 3, 2, 2, 2, 1, 1, 1, 1 }; /* MAX_SHIPS */

    for (int s = 0; s < MAX_SHIPS; s++) {
        show();
        char colCh = 0;
        int x = 0, y = 0, dir = 0;

        while (1) {
            printf("\nКораблик размером %d. Введите столбец (А-К) и строку (1-10): ", ships[s]);

            if (scanf_s(" %c %d", &colCh, 1, &y) != 2) {
                setMsg("Ошибка: нужна буква и число!");
                clearInput();
                show();
                continue;
            }
            clearInput();

            printf("Направление (1-горизонт, 2-вертик): ");
            if (scanf_s("%d", &dir) != 1) {
                setMsg("Ошибка: нужно число 1 или 2!");
                clearInput();
                show();
                continue;
            }
            clearInput();

            x = letterToCol(colCh);

            if (x < 0 || x >= FIELD_SIZE || dir < 1 || dir > 2 ||
                y < 1 || y > FIELD_SIZE) {
                setMsg("Ошибка: столбец А-К, строка 1-%d, направление 1 или 2.", FIELD_SIZE);
                show();
                continue;
            }

            /* Проверка выхода за границы */
            if ((dir == 1 && x + ships[s] - 1 >= FIELD_SIZE) ||
                (dir == 2 && y + ships[s] - 1 > FIELD_SIZE)) {
                setMsg("Ошибка: корабль не помещается на поле!");
                show();
                continue;
            }

            if (!canPlace(x, y, dir, ships[s])) {
                setMsg("Ошибка: корабли не должны касаться друг друга!");
                show();
                continue;
            }
            break; /* Корабль размещён успешно */
        }

        /* Ставим корабль */
        for (int k = 0; k < ships[s]; k++) {
            if (dir == 1) {
                field[y - 1][x + k] = 's';
                shipId[y - 1][x + k] = (char)('0' + s);
            }
            else {
                field[y - 1 + k][x] = 's';
                shipId[y - 1 + k][x] = (char)('0' + s);
            }
        }
        setMsg("Корабль №%d (%d клеток) установлен. Осталось: %d.",
            s + 1, ships[s], MAX_SHIPS - s - 1);
    }
    setMsg("Все ваши корабли расставлены!");
}

/* Случайная расстановка моих кораблей */
void placeShipRandom(void) {
    const int ships[10] = { 4, 3, 3, 2, 2, 2, 1, 1, 1, 1 }; /* MAX_SHIPS */

    for (int s = 0; s < MAX_SHIPS; s++) {
        int attempts = 0;
        while (1) {
            if (++attempts > MAX_ATTEMPTS) {
                setMsg("Не удалось случайно расставить корабли. Перезапустите.");
                show();
                exit(1);
            }

            int x = rand() % FIELD_SIZE;
            int y = (rand() % FIELD_SIZE) + 1;
            int dir = rand() % 2 + 1;

            if ((dir == 1 && x + ships[s] - 1 >= FIELD_SIZE) ||
                (dir == 2 && y + ships[s] - 1 > FIELD_SIZE))
                continue;

            if (!canPlace(x, y, dir, ships[s]))
                continue;

            for (int k = 0; k < ships[s]; k++) {
                if (dir == 1) {
                    field[y - 1][x + k] = 's';
                    shipId[y - 1][x + k] = (char)('0' + s);
                }
                else {
                    field[y - 1 + k][x] = 's';
                    shipId[y - 1 + k][x] = (char)('0' + s);
                }
            }
            break;
        }
    }
    setMsg("Ваши корабли расставлены автоматически!");
}

/* --- Компьютер-соперник: выбор клетки выстрела ---
   Сначала добивает раненые корабли (стреляет рядом с попаданием,
   корабль которого ещё не убит), потом бьёт по шахматной сетке.
   Возвращает 1 и координаты (outX — 0..9, outY — 1..10),
   0 — если нестрелянных клеток не осталось. */
int aiChooseShot(int* outX, int* outY) {
    static const int dx[4] = { 1, -1, 0, 0 }; /* NUM_DIRS */
    static const int dy[4] = { 0, 0, 1, -1 }; /* NUM_DIRS */

    /* 1. Добиваем раненый, но ещё не убитый корабль */
    for (int i = 0; i < FIELD_SIZE; i++) {
        for (int j = 0; j < FIELD_SIZE; j++) {
            if (field[i][j] != 'X') continue;
            if (isSunk(shipId[i][j])) continue; /* этот корабль уже убит */

            for (int d = 0; d < NUM_DIRS; d++) {
                int nx = j + dx[d];
                int ny = i + dy[d];
                if (nx < 0 || nx >= FIELD_SIZE || ny < 0 || ny >= FIELD_SIZE) continue;
                char v = field[ny][nx];
                if (v == 'X' || v == 'K' || v == 'o') continue; /* сюда уже стреляли */
                *outX = nx;
                *outY = ny + 1;
                return 1;
            }
        }
    }

    /* 2. Случайный выстрел: сначала «шахматная» сетка — так корабли
          находятся заметно быстрее */
    int allX[100], allY[100], nAll = 0; /* FIELD_SIZE * FIELD_SIZE */
    int parX[100], parY[100], nPar = 0; /* FIELD_SIZE * FIELD_SIZE */

    for (int i = 0; i < FIELD_SIZE; i++)
        for (int j = 0; j < FIELD_SIZE; j++) {
            char v = field[i][j];
            if (v == 'X' || v == 'K' || v == 'o') continue;
            allX[nAll] = j; allY[nAll] = i + 1; nAll++;
            if ((i + j) % 2 == 0) { parX[nPar] = j; parY[nPar] = i + 1; nPar++; }
        }

    if (nAll == 0) return 0;

    if (nPar > 0) {
        int k = rand() % nPar;
        *outX = parX[k];
        *outY = parY[k];
    }
    else {
        int k = rand() % nAll;
        *outX = allX[k];
        *outY = allY[k];
    }
    return 1;
}

/* --- Логика боя: мои корабли под обстрелом --- */

int isSunk(char id) {
    for (int i = 0; i < FIELD_SIZE; i++)
        for (int j = 0; j < FIELD_SIZE; j++)
            if (shipId[i][j] == id && field[i][j] == 's')
                return 0; /* Есть целая клетка -> не потоплен */
    return 1;
}

/* Красит ВСЕ клетки моего потопленного корабля в 'K' */
void markShipAsSunk(char id) {
    for (int i = 0; i < FIELD_SIZE; i++)
        for (int j = 0; j < FIELD_SIZE; j++)
            if (shipId[i][j] == id && field[i][j] != 'K')
                field[i][j] = 'K';
}

/* Ход соперника: либо вы вводите его выстрел вручную, либо
   нажимаете Enter/О — и соперник (компьютер) стреляет сам.
   Возвращает ЧЕЙ ХОД СЛЕДУЮЩИЙ (как и myTurn):
     1 — ход переходит вам (соперник промахнулся)
     0 — соперник попал/убил и ходит снова */
int opponentTurn(void) {
    char colCh = 0;
    int x = 0, y = 0;

    while (1) {
        showBoth();
        printf("\nХод СОПЕРНИКА. Введите клетку его выстрела (например Б 7)\n"
            "или Enter / О — соперник играет сам (компьютер).\n"
            "С — сдаться, Н — начать заново: ");
        fflush(stdout);

        int res = readMove(&colCh, &y);

        if (res == 1) { g_action = 1; return 0; }
        if (res == 2) { g_action = 2; return 0; }
        if (res == -1) {
            setMsg("Ошибка: нужна буква и число (или команды С, Н, О)!");
            continue;
        }

        if (res == 3) {
            /* Компьютер сам выбирает клетку */
            if (!aiChooseShot(&x, &y)) {
                setMsg("У соперника не осталось клеток для выстрела!");
                continue;
            }
            setMsg("Соперник (компьютер) стреляет в %c%d...", 'А' + x, y);
        }
        else {
            /* Обычный ввод: буква + число */
            x = letterToCol(colCh);
            if (x < 0 || x >= FIELD_SIZE || y < 1 || y > FIELD_SIZE) {
                setMsg("Мимо поля! Столбец А-К, строка 1-%d.", FIELD_SIZE);
                continue;
            }
        }

        int cx = x, cy = y - 1;

        if (field[cy][cx] == 'X' || field[cy][cx] == 'K' || field[cy][cx] == 'o') {
            /* Компьютер сюда не попадёт — только при ручном вводе */
            setMsg("Сюда уже стреляли! Пусть назовёт другую клетку.");
            continue;
        }

        if (field[cy][cx] == 's') {
            char id = shipId[cy][cx];
            field[cy][cx] = 'X';
            myAliveCount--;

            if (isSunk(id)) {
                markShipAsSunk(id);
                setMsg("Соперник стрелял в %c%d: УБИЛ! Ходит снова.", 'А' + cx, cy + 1);
                return 0; /* соперник ходит снова */
            }
            else {
                setMsg("Соперник стрелял в %c%d: ПОПАЛ! Ходит снова.", 'А' + cx, cy + 1);
                return 0; /* соперник ходит снова */
            }
        }
        else {
            field[cy][cx] = 'o';
            setMsg("Соперник стрелял в %c%d: МИМО! Ход переходит вам.", 'А' + cx, cy + 1);
            return 1; /* теперь ваш ход */
        }
    }
}

/* --- Мой ход: стреляю по чужому полю, результат сообщаю сам ---
   Возвращает ЧЕЙ ХОД СЛЕДУЮЩИЙ:
     1 — вы попали/убили и ходите снова
     0 — промах, ход переходит сопернику */
int myTurn(void) {
    char colCh = 0;
    int x = 0, y = 0;

    while (1) {
        showBoth();
        printf("\nВАШ ход. Введите клетку выстрела (например Б 7).\n"
            "С — сдаться, Н — начать заново: ");
        fflush(stdout);

        int res = readMove(&colCh, &y);

        if (res == 1) { g_action = 1; return 0; }
        if (res == 2) { g_action = 2; return 0; }
        if (res == -1 || res == 3) {
            setMsg("Ошибка: нужна буква и число (или команды С, Н)!");
            continue;
        }

        x = letterToCol(colCh);
        if (x < 0 || x >= FIELD_SIZE || y < 1 || y > FIELD_SIZE) {
            setMsg("Мимо поля! Столбец А-К, строка 1-%d.", FIELD_SIZE);
            continue;
        }

        int cx = x, cy = y - 1;

        if (shotField[cy][cx] != '.') {
            setMsg("Сюда уже стреляли! Выберите другую клетку.");
            continue;
        }

        int r = askNumber(1, 3,
            "\nРезультат выстрела:\n"
            "  1 — мимо\n"
            "  2 — попал (ранил)\n"
            "  3 — убил (потопил)\n"
            "Ваш выбор: ");

        if (r == 1) {
            shotField[cy][cx] = 'o';
            setMsg("МИМО! Ход переходит сопернику.");
            return 0;
        }
        else if (r == 2) {
            shotField[cy][cx] = 'X';
            setMsg("ПОПАЛ! Вы ходите снова.");
            return 1;
        }
        else {
            shotField[cy][cx] = 'K';
            mySunkCount++;
            setMsg("УБИЛ! Корабль соперника потоплен. Вы ходите снова.");
            return 1;
        }
    }
}

/* --- Главная функция --- */
int main(void) {
    /* Корректный вывод кириллицы в консоль Windows.
       Исходник должен быть сохранён в кодировке Windows-1251 (ANSI). */
    SetConsoleOutputCP(1251);
    SetConsoleCP(1251);

    srand((unsigned int)time(NULL));

    int running = 1;
    while (running) {
        /* Сброс состояния перед каждой партией */
        g_action = 0;
        matrx();
        myAliveCount = TOTAL_HP;
        mySunkCount = 0;

        /* --- Стартовое меню --- */
        int placement = askNumber(1, 2,
            "\n=== НОВАЯ ПАРТИЯ ===\n"
            "Расстановка ваших кораблей:\n"
            "  1 — вручную\n"
            "  2 — случайно\n"
            "Ваш выбор: ");

        int whoFirst = askNumber(1, 2,
            "Кто ходит первым?\n"
            "  1 — вы\n"
            "  2 — соперник (компьютер)\n"
            "Ваш выбор: ");

        /* --- Расстановка ваших кораблей --- */
        if (placement == 1)
            placeShip();
        else
            placeShipRandom();

        setMsg("Игра началась! %s ходит первым. Корабли соперника уже расставлены.",
            (whoFirst == 1) ? "Вы" : "Соперник");

        /* Первый ход: строго 1 (ваш) или 0 (соперника), чтобы сравнение
           if (turn) всегда срабатывало правильно */
        int turn = (whoFirst == 1) ? 1 : 0;

        while (myAliveCount > 0 && mySunkCount < MAX_SHIPS && g_action == 0) {
            if (turn)
                turn = myTurn();       /* 1 — снова ваш ход, 0 — ход соперника */
            else
                turn = opponentTurn(); /* 0 — соперник снова, 1 — теперь ваш ход */
        }

        /* Итог партии */
        showBoth();
        if (g_action == 1) {
            printf("\n\nВЫ СДАЛИСЬ. Соперник победил.\n");
        }
        else if (g_action == 2) {
            printf("\n\nПартия отменена. Начинаем заново!\n");
        }
        else if (mySunkCount >= MAX_SHIPS) {
            printf("\n\nПОЗДРАВЛЯЕМ! Вы потопили все 10 кораблей соперника!\n");
        }
        else {
            printf("\n\nВЫ ПРОИГРАЛИ! Все ваши корабли потоплены.\n");
        }

        /* Меню после партии */
        if (g_action == 2)
            continue; /* сразу новая партия */

        int choice = -1;
        while (1) {
            printf("\n1 — сыграть ещё раз, 0 — выйти. Ваш выбор: ");
            if (scanf_s("%d", &choice) != 1) {
                clearInput();
                choice = -1;
                printf("Введите 1 или 0.\n");
                continue;
            }
            clearInput();
            if (choice == 0 || choice == 1) break;
            printf("Введите 1 или 0.\n");
        }
        if (choice == 0) running = 0;
    }

    return 0;
}
