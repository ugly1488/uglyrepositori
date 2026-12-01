
#include <stdio.h>
#include <stdlib.h>
#include <ctype.h>
#include <windows.h>
#include <string.h>
#include <stdarg.h>
#include <time.h>

/* --- Константы вместо #define --- */
const int FIELD_SIZE = 10;
const int MAX_SHIPS = 10;
const int TOTAL_HP = 20;       // 4+3+3+2+2+2+1+1+1+1
const int MSG_BUF_SIZE = 256;
const int MAX_ATTEMPTS = 1000; // Защита от зависания при расстановке

/* --- Поля --- */
char field[FIELD_SIZE][FIELD_SIZE];        // Мои корабли и мои попадания от соперника
char shipId[FIELD_SIZE][FIELD_SIZE];       // ID моих кораблей ('0'..'9')
char shotField[FIELD_SIZE][FIELD_SIZE];    // Мои выстрелы по сопернику
char enemyField[FIELD_SIZE][FIELD_SIZE];   // Корабли соперника
char enemyShipId[FIELD_SIZE][FIELD_SIZE];  // ID кораблей соперника

char statusMsg[MSG_BUF_SIZE] = "Начало игры. Расставьте корабли.";

int myAliveCount = TOTAL_HP;    // Сколько моих клеток ещё живы
int enemyAliveCount = TOTAL_HP; // Сколько клеток соперника ещё живы
int mySunkCount = 0;            // Сколько кораблей соперника я потопил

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
        // просто очищаем буфер
    }
    if (c == EOF) {
        fprintf(stderr, "\nВвод завершён. Выход из игры.\n");
        exit(0);
    }
}

/* Переводит букву столбца (латиница A-K или русские А-К без Ё) в индекс 0..9 */
int letterToCol(char c) {
    static const char* lat = "ABCDEFGHIJ";
    static const char* rusUp = "АБВГДЕЖЗИК";
    static const char* rusLo = "абвгдежзик";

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
    WORD attr = 7; // Белый на чёрном по умолчанию
    DWORD written;

    switch (c) {
    case '.': wch = L'\x2665'; attr = 8; break;      // ♥ тёмно-серый (вода)
    case 's': wch = L'\x25A0'; attr = 15; break;     // ■ ярко-белый (целый корабль)
    case 'X': wch = L'\x2716'; attr = 12; break;     // ✖ ярко-красный (попадание/ранен)
    case 'K':
    case 'k': wch = L'\x2620'; attr = 4; break;      // ☠ бордовый (убит)
    case 'o': wch = L'\x00B7'; attr = 8; break;      // · тёмно-серый (промах)
    default: wch = (wchar_t)(unsigned char)c; break;
    }

    fflush(stdout);
    SetConsoleTextAttribute(h, attr);
    WriteConsoleW(h, &wch, 1, &written, NULL);
    SetConsoleTextAttribute(h, 7); // Возвращаем стандартный цвет
}

/* --- Инициализация и отрисовка --- */

void matrx(void) {
    for (int i = 0; i < FIELD_SIZE; i++) {
        for (int j = 0; j < FIELD_SIZE; j++) {
            field[i][j] = '.';
            shipId[i][j] = '.';
            shotField[i][j] = '.';
            enemyField[i][j] = '.';
            enemyShipId[i][j] = '.';
        }
    }
}

/* Обе карты: мои корабли + мои выстрелы */
void showBoth(void) {
    system("cls");
    printf(" ВАШИ КОРАБЛИ              ВАШИ ВЫСТРЕЛЫ\n");
    printf(" А Б В Г Д Е Ж З И К       А Б В Г Д Е Ж З И К\n");
    printf(" ....................      ....................\n");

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
    printf(" ....................      ....................\n");

    printf("\nВаших живых клеток: %d из %d | Потоплено у соперника: %d из %d\n",
        myAliveCount, TOTAL_HP, mySunkCount, MAX_SHIPS);
    printf("> %s\n", statusMsg);
}

/* Только своё поле (для расстановки) */
void show(void) {
    system("cls");
    printf(" А Б В Г Д Е Ж З И К\n");
    printf(" ....................\n");
    for (int i = 0; i < FIELD_SIZE; i++) {
        printf("%2d |", i + 1);
        for (int j = 0; j < FIELD_SIZE; j++) {
            printGlyph(field[i][j]);
            printf(" ");
        }
        printf("|\n");
    }
    printf(" ....................\n");
    printf("\n> %s\n", statusMsg);
}

/* --- Логика расстановки --- */

/* Проверка: можно ли ставить корабль на своё поле (никто никого не касается) */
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

/* Проверка: можно ли ставить корабль на поле соперника */
int canPlaceEnemy(int x, int y, int dir, int size) {
    for (int k = 0; k < size; k++) {
        int cx = (dir == 1) ? x + k : x;
        int cy = (dir == 1) ? y - 1 : y - 1 + k;

        for (int dy = -1; dy <= 1; dy++) {
            for (int dx = -1; dx <= 1; dx++) {
                int nx = cx + dx;
                int ny = cy + dy;

                if (nx < 0 || nx >= FIELD_SIZE || ny < 0 || ny >= FIELD_SIZE)
                    continue;

                if (enemyField[ny][nx] != '.')
                    return 0;
            }
        }
    }
    return 1;
}

/* Ручная расстановка моих кораблей */
void placeShip(void) {
    const int ships[MAX_SHIPS] = { 4, 3, 3, 2, 2, 2, 1, 1, 1, 1 };

    for (int s = 0; s < MAX_SHIPS; s++) {
        show();
        char colCh;
        int x, y, dir;
        int attempts = 0;

        while (1) {
            if (++attempts > MAX_ATTEMPTS) {
                setMsg("Не удалось разместить корабль. Перезапустите игру.");
                show();
                exit(1);
            }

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

            if (x < 0 || dir < 1 || dir > 2 || y < 1 || y > FIELD_SIZE) {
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
                setMsg("Ошибка: корабли не должны касаться друг друга (минимум 1 клетка между ними)!");
                show();
                continue;
            }
            break; // Корабль размещён успешно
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
        setMsg("Корабль №%d (%d клеток) установлен. Осталось: %d.", s + 1, ships[s], MAX_SHIPS - s - 1);
    }
    setMsg("Все ваши корабли расставлены!");
}

/* Случайная расстановка моих кораблей */
void placeShipRandom(void) {
    const int ships[MAX_SHIPS] = { 4, 3, 3, 2, 2, 2, 1, 1, 1, 1 };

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

/* Случайная расстановка кораблей соперника */
void placeEnemyShipsRandom(void) {
    const int ships[MAX_SHIPS] = { 4, 3, 3, 2, 2, 2, 1, 1, 1, 1 };

    for (int s = 0; s < MAX_SHIPS; s++) {
        int attempts = 0;
        while (1) {
            if (++attempts > MAX_ATTEMPTS) {
                setMsg("Не удалось расставить корабли соперника.");
                showBoth();
                exit(1);
            }

            int x = rand() % FIELD_SIZE;
            int y = (rand() % FIELD_SIZE) + 1;
            int dir = rand() % 2 + 1;

            if ((dir == 1 && x + ships[s] - 1 >= FIELD_SIZE) ||
                (dir == 2 && y + ships[s] - 1 > FIELD_SIZE))
                continue;

            if (!canPlaceEnemy(x, y, dir, ships[s]))
                continue;

            for (int k = 0; k < ships[s]; k++) {
                if (dir == 1) {
                    enemyField[y - 1][x + k] = 's';
                    enemyShipId[y - 1][x + k] = (char)('0' + s);
                }
                else {
                    enemyField[y - 1 + k][x] = 's';
                    enemyShipId[y - 1 + k][x] = (char)('0' + s);
                }
            }
            break;
        }
    }
}

/* --- Логика боя: мои корабли под обстрелом --- */

int isSunk(char id) {
    for (int i = 0; i < FIELD_SIZE; i++) {
        for (int j = 0; j < FIELD_SIZE; j++) {
            if (shipId[i][j] == id && field[i][j] == 's') {
                return 0; // Есть целая клетка -> не потоплен
            }
        }
    }
    return 1; // Целых клеток нет -> потоплен
}

/* Красит ВСЕ клетки моего потопленного корабля в 'K' */
void markShipAsSunk(char id) {
    for (int i = 0; i < FIELD_SIZE; i++) {
        for (int j = 0; j < FIELD_SIZE; j++) {
            if (shipId[i][j] == id && field[i][j] != 'K') {
                field[i][j] = 'K';
            }
        }
    }
}

/* Ход соперника: он называет клетку, мы сообщаем результат.
   Возвращает 1, если соперник попал и ходит снова, 0 — если промах (ход наш). */
int opponentTurn(void) {
    char colCh;
    int x, y;

    while (1) {
        showBoth();
        printf("\nХод СОПЕРНИКА. Введите клетку его выстрела (например Б 7): ");

        if (scanf_s(" %c %d", &colCh, 1, &y) != 2) {
            setMsg("Ошибка: нужна буква и число!");
            clearInput();
            continue;
        }
        clearInput();

        x = letterToCol(colCh);
        if (x < 0 || y < 1 || y > FIELD_SIZE) {
            setMsg("Мимо поля! Столбец А-К, строка 1-%d.", FIELD_SIZE);
            continue;
        }

        int cx = x, cy = y - 1;

        if (field[cy][cx] == 'X' || field[cy][cx] == 'K' || field[cy][cx] == 'o') {
            setMsg("Сюда уже стреляли! Пусть назовёт другую клетку.");
            continue;
        }

        if (field[cy][cx] == 's') {
            char id = shipId[cy][cx];
            field[cy][cx] = 'X'; // Попал
            myAliveCount--;

            if (isSunk(id)) {
                markShipAsSunk(id);
                setMsg("УБИЛ! Соперник потопил ваш корабль и ходит снова.");
                return 1; // Ход повторяется
            }
            else {
                setMsg("ПОПАЛ! Соперник попал и ходит снова.");
                return 1; // Ход повторяется
            }
        }
        else {
            field[cy][cx] = 'o'; // Промах
            setMsg("МИМО! Ход переходит вам.");
            return 0; // Ход переходит
        }
    }
}

/* --- Логика боя: мои выстрелы по сопернику --- */

int isEnemySunk(char id) {
    for (int i = 0; i < FIELD_SIZE; i++) {
        for (int j = 0; j < FIELD_SIZE; j++) {
            if (enemyShipId[i][j] == id && enemyField[i][j] == 's') {
                return 0; // Есть целая клетка -> не потоплен
            }
        }
    }
    return 1; // Потоплен
}

/* Красит все обстрелянные клетки потопленного корабля соперника в 'K' */
void markEnemyShipAsSunk(char id) {
    for (int i = 0; i < FIELD_SIZE; i++) {
        for (int j = 0; j < FIELD_SIZE; j++) {
            if (enemyShipId[i][j] == id && shotField[i][j] == 'X') {
                shotField[i][j] = 'K';
            }
        }
    }
}

/* Мой ход. Возвращает 1, если попал/убил и ходит снова, 0 — если промах. */
int myTurn(void) {
    char colCh;
    int x, y;

    while (1) {
        showBoth();
        printf("\nВАШ ход. Введите клетку выстрела (например Б 7): ");

        if (scanf_s(" %c %d", &colCh, 1, &y) != 2) {
            setMsg("Ошибка: нужна буква и число!");
            clearInput();
            continue;
        }
        clearInput();

        x = letterToCol(colCh);
        if (x < 0 || y < 1 || y > FIELD_SIZE) {
            setMsg("Мимо поля! Столбец А-К, строка 1-%d.", FIELD_SIZE);
            continue;
        }

        int cx = x, cy = y - 1;

        if (shotField[cy][cx] != '.') {
            setMsg("Сюда уже стреляли! Выберите другую клетку.");
            continue;
        }

        if (enemyField[cy][cx] == 's') {
            /* Попали */
            shotField[cy][cx] = 'X';
            enemyAliveCount--;

            char id = enemyShipId[cy][cx];

            if (isEnemySunk(id)) {
                markEnemyShipAsSunk(id);
                mySunkCount++;
                setMsg("УБИЛ! Вы потопили корабль соперника и ходите снова.");
                return 1; // Ход повторяется
            }
            else {
                setMsg("ПОПАЛ! Корабль соперника ранен, вы ходите снова.");
                return 1; // Ход повторяется
            }
        }
        else {
            /* Промах */
            shotField[cy][cx] = 'o';
            setMsg("МИМО! Ход переходит сопернику.");
            return 0; // Ход переходит
        }
    }
}

/* --- Главная функция --- */
int main(void) {
    /* Корректный вывод кириллицы в консоль Windows */
    SetConsoleOutputCP(1251);
    SetConsoleCP(1251);

    srand((unsigned int)time(NULL));

    matrx();

    /* Расстановка моих кораблей: раскомментируй нужный вариант */
    placeShipRandom();  // Автоматически
    // placeShip();     // Вручную (ввод с клавиатуры)

    placeEnemyShipsRandom(); // Соперник расставляется случайно
    setMsg("Игра началась! Ваш ход.");

    int turn = 1; // 1 = ваш ход, 0 = ход соперника

    while (myAliveCount > 0 && enemyAliveCount > 0) {
        if (turn) {
            turn = myTurn();        // Вернёт 1, если попал — ход остаётся у вас
        }
        else {
            turn = opponentTurn();  // Вернёт 1, если соперник попал — ход остаётся у него
        }
    }

    /* Итог игры */
    showBoth();
    if (enemyAliveCount == 0) {
        printf("\n\nПОЗДРАВЛЯЕМ! Вы победили!\n");
    }
    else {
        printf("\n\nВЫ ПРОИГРАЛИ! Все ваши корабли потоплены.\n");
    }

    return 0;
}#include <stdio.h>
#include <stdlib.h>
#include <ctype.h>
#include <windows.h>
#include <string.h>
#include <stdarg.h>
#include <time.h>

enum { N = 10 };   // размер поля — константа вместо #define

char field[N][N];      // ваши корабли
char shipId[N][N];     // ID кораблей (чтобы отличать потопленные)
char shotField[N][N];  // ваши выстрелы по сопернику

char statusMsg[256] = "Начало игры. Расставьте корабли.";
int myAliveCount = 20;   // 4+3+3+2+2+2+1+1+1+1 = 20 клеток-палуб
int enemySunkCount = 0;  // сколько кораблей соперника потоплено

void setMsg(const char* fmt, ...) {
    va_list args;
    va_start(args, fmt);
    vsnprintf(statusMsg, sizeof(statusMsg), fmt, args);
    va_end(args);
}

void clearInput(void) {
    int c;
    while ((c = getchar()) != '\n' && c != EOF);
}

int letterToCol(char c) {
    static const char* lat = "ABCDEFGHIJ";
    static const char* rusUp = "АБВГДЕЖЗИК";
    static const char* rusLo = "абвгдежзик";

    const char* p = strchr(lat, (char)toupper((unsigned char)c));
    if (p) return (int)(p - lat);

    p = strchr(rusUp, c);
    if (p) return (int)(p - rusUp);

    p = strchr(rusLo, c);
    if (p) return (int)(p - rusLo);

    return -1;
}

// печать клетки с символом и цветом:
// '.'  -> ♥  тёмно-серый   (пусто / не стреляли)
// 's'  -> ■  ярко-белый    (целый корабль)
// 'X'  -> ✖  ярко-красный  (ПОПАЛ — корабль ранен)
// 'K'  -> ☠  бордовый      (УБИЛ — ваш корабль потоплен)
// 'k'  -> ☠  бордовый      (УБИЛ — корабль соперника потоплен)
// 'o'  -> ·  тёмно-серый   (промах)
void printGlyph(char c) {
    HANDLE h = GetStdHandle(STD_OUTPUT_HANDLE);
    wchar_t wch;
    WORD attr = 7;
    DWORD written;

    switch (c) {
    case '.': wch = L'\x2665'; attr = 8;  break;
    case 's': wch = L'\x25A0'; attr = 15; break;
    case 'X': wch = L'\x2716'; attr = 12; break;   // попал — ярко-красный
    case 'K':
    case 'k': wch = L'\x2620'; attr = 4;  break;   // убил — бордовый череп
    case 'o': wch = L'\x00B7'; attr = 8;  break;
    default:  wch = (wchar_t)(unsigned char)c; break;
    }

    fflush(stdout);
    SetConsoleTextAttribute(h, attr);
    WriteConsoleW(h, &wch, 1, &written, NULL);
    SetConsoleTextAttribute(h, 7);
}

void matrx(void) {
    for (int i = 0; i < N; i++)
        for (int j = 0; j < N; j++) {
            field[i][j] = '.';
            shipId[i][j] = '.';
            shotField[i][j] = '.';
        }
}

void showBoth(void) {
    system("cls");
    printf("       ВАШИ КОРАБЛИ                  ВАШИ ВЫСТРЕЛЫ\n");
    printf("    А Б В Г Д Е Ж З И К           А Б В Г Д Е Ж З И К\n");
    printf("   ......................         ....................\n");
    for (int i = 0; i < N; i++) {
        printf("%2d |", i + 1);
        for (int j = 0; j < N; j++) {
            printGlyph(field[i][j]);
            printf(" ");
        }
        printf("|     ");
        printf("%2d |", i + 1);
        for (int j = 0; j < N; j++) {
            printGlyph(shotField[i][j]);
            printf(" ");
        }
        printf("|\n");
    }
    printf("   ......................         ....................\n");

    printf("\nВаших клеток живых: %d из %d | Потоплено у соперника: %d из %d\n",
        myAliveCount, 20, enemySunkCount, 10);
    printf("> %s\n", statusMsg);
}

void show(void) {
    system("cls");
    printf("    А Б В Г Д Е Ж З И К\n");
    printf("   ......................\n");
    for (int i = 0; i < N; i++) {
        printf("%2d |", i + 1);
        for (int j = 0; j < N; j++) {
            printGlyph(field[i][j]);
            printf(" ");
        }
        printf("|\n");
    }
    printf("   ......................\n");
    printf("\n> %s\n", statusMsg);
}

// Проверка: можно ли поставить корабль (минимум 1 пустая клетка вокруг со всех сторон)
// x — столбец 0..9, y — строка 0..9, dir: 1 — горизонт, 2 — вертикаль
int canPlace(int x, int y, int dir, int size) {
    for (int k = 0; k < size; k++) {
        int cx = (dir == 1) ? x + k : x;
        int cy = (dir == 1) ? y : y + k;

        // проверяем саму клетку и всех её соседей (8 направлений)
        for (int dy = -1; dy <= 1; dy++) {
            for (int dx = -1; dx <= 1; dx++) {
                int nx = cx + dx;
                int ny = cy + dy;

                if (nx < 0 || nx >= N || ny < 0 || ny >= N)
                    continue;               // за полем — не мешает

                if (field[ny][nx] != '.')
                    return 0;               // кто-то слишком близко
            }
        }
    }
    return 1;
}

void placeShip(void) {
    int ships[] = { 4, 3, 3, 2, 2, 2, 1, 1, 1, 1 };

    for (int s = 0; s < 10; s++) {
        show();
        char colCh;
        int x, y, dir;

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
            int yIdx = y - 1;   // переводим строку 1..10 в индекс 0..9

            if (x < 0 || dir < 1 || dir > 2 || y < 1 || y > N) {
                setMsg("Ошибка: столбец А-К, строка 1-10, направление 1 или 2.");
                show();
                continue;
            }
            if ((dir == 1 && x + ships[s] - 1 >= N) ||
                (dir == 2 && yIdx + ships[s] - 1 >= N)) {
                setMsg("Ошибка: корабль не помещается на поле!");
                show();
                continue;
            }

            if (!canPlace(x, yIdx, dir, ships[s])) {
                setMsg("Ошибка: корабли не должны касаться друг друга (минимум 1 клетка между ними)!");
                show();
                continue;
            }
            break;
        }

        for (int k = 0; k < ships[s]; k++) {
            if (dir == 1) {
                field[yIdx][x + k] = 's';
                shipId[yIdx][x + k] = (char)('0' + s);
            }
            else {
                field[yIdx + k][x] = 's';
                shipId[yIdx + k][x] = (char)('0' + s);
            }
        }
        setMsg("Корабль №%d (%d клеток) установлен. Осталось: %d.", s + 1, ships[s], 9 - s);
    }
}

// Расстановка кораблей случайно (корабли не соприкасаются)
void placeShipRandom(void) {
    int ships[] = { 4, 3, 3, 2, 2, 2, 1, 1, 1, 1 };

    for (int s = 0; s < 10; s++) {
        while (1) {
            int x = rand() % N;      // столбец 0..9
            int y = rand() % N;      // строка 0..9
            int dir = rand() % 2 + 1; // 1 - гориз, 2 - верт

            if ((dir == 1 && x + ships[s] - 1 >= N) ||
                (dir == 2 && y + ships[s] - 1 >= N))
                continue;

            if (!canPlace(x, y, dir, ships[s]))
                continue;

            for (int k = 0; k < ships[s]; k++) {
                if (dir == 1) {
                    field[y][x + k] = 's';
                    shipId[y][x + k] = (char)('0' + s);
                }
                else {
                    field[y + k][x] = 's';
                    shipId[y + k][x] = (char)('0' + s);
                }
            }
            break;
        }
    }
    setMsg("Корабли расставлены автоматически!");
}

// Корабль потоплен, если не осталось ни одной целой клетки ('s') с этим id
int isSunk(char id) {
    for (int i = 0; i < N; i++)
        for (int j = 0; j < N; j++)
            if (shipId[i][j] == id && field[i][j] == 's')
                return 0;
    return 1;
}

// Пометить все клетки потопленного корабля как 'K'
void markShipAsSunk(char id) {
    for (int i = 0; i < N; i++)
        for (int j = 0; j < N; j++)
            if (shipId[i][j] == id && field[i][j] == 'X')
                field[i][j] = 'K';
}

int opponentTurn(void) {
    char colCh;
    int x, y;

    while (1) {
        showBoth();
        printf("\nХод СОПЕРНИКА. Введите клетку его выстрела (например Б 7): ");

        if (scanf_s(" %c %d", &colCh, 1, &y) != 2) {
            setMsg("Ошибка: нужна буква и число!");
            clearInput();
            continue;
        }
        clearInput();

        x = letterToCol(colCh);
        if (x < 0 || y < 1 || y > N) {
            setMsg("Мимо поля! Столбец А-К, строка 1-10.");
            continue;
        }

        int cx = x, cy = y - 1;

        if (field[cy][cx] == 'X' || field[cy][cx] == 'K' || field[cy][cx] == 'o') {
            setMsg("Сюда уже стреляли! Пусть назовёт другую клетку.");
            continue;
        }

        if (field[cy][cx] == 's') {
            char id = shipId[cy][cx];
            field[cy][cx] = 'X';
            myAliveCount--;

            if (isSunk(id)) {
                markShipAsSunk(id);   // весь корабль перекрашиваем в 'K' (☠)
                setMsg("УБИЛ! Соперник потопил ваш корабль и ходит снова.");
            }
            else {
                setMsg("ПОПАЛ! Соперник попал и ходит снова.");
            }
            return 1;
        }
        else {
            field[cy][cx] = 'o';
            setMsg("МИМО! Ход переходит вам.");
            return 0;
        }
    }
}

int myTurn(void) {
    char colCh;
    int x, y, res;

    while (1) {
        showBoth();
        printf("\nВАШ ход. Введите клетку выстрела (например Б 7): ");

        if (scanf_s(" %c %d", &colCh, 1, &y) != 2) {
            setMsg("Ошибка: нужна буква и число!");
            clearInput();
            continue;
        }
        clearInput();

        x = letterToCol(colCh);
        if (x < 0 || y < 1 || y > N) {
            setMsg("Мимо поля! Столбец А-К, строка 1-10.");
            continue;
        }

        int cx = x, cy = y - 1;

        if (shotField[cy][cx] != '.') {
            setMsg("Сюда вы уже стреляли! Введите другую клетку.");
            continue;
        }

        printf("Что сказал соперник? 1 - ПОПАЛ, 2 - УБИЛ, 0 - МИМО: ");
        if (scanf_s("%d", &res) != 1)
            res = -1;
        clearInput();

        if (res == 1) {
            shotField[cy][cx] = 'X';      // ✖ красный — попал
            setMsg("ПОПАЛ! Вы ходите снова.");
            return 1;
        }
        else if (res == 2) {
            shotField[cy][cx] = 'k';      // ☠ бордовый — убил
            enemySunkCount++;
            setMsg("УБИЛ! Потоплено кораблей соперника: %d из 10.", enemySunkCount);
            return 1;
        }
        else if (res == 0) {
            shotField[cy][cx] = 'o';      // · серый — промах
            setMsg("МИМО. Записали промах. Ход соперника.");
            return 0;
        }
        else {
            setMsg("Не понял ответ — введите 0, 1 или 2.");
            continue;
        }
    }
}

void play(void) {
    int first = 0;

    system("cls");
    printf("Играем с живым соперником! Стреляете по очереди.\n");
    printf("При попадании ходящий стреляет ещё раз.\n\n");

    // выбор, кто ходит первым
    while (1) {
        printf("Кто стреляет первым?\n");
        printf("1 - Я (вы)\n");
        printf("2 - Соперник\n");
        printf("> ");

        if (scanf_s("%d", &first, 1) != 1) {
            clearInput();
            continue;
        }
        clearInput();

        if (first == 1 || first == 2) break;
    }

    system("pause");

    if (first == 1) {
        // первым ходите вы
        while (1) {
            while (myTurn()) {
                if (enemySunkCount == 10) {
                    showBoth();
                    setMsg("ПОБЕДА! Вы потопили все 10 кораблей соперника!");
                    printf("\n> %s\n", statusMsg);
                    return;
                }
            }
            while (opponentTurn()) {
                if (myAliveCount == 0) {
                    showBoth();
                    setMsg("УВЫ! Соперник потопил все ваши корабли. Вы проиграли.");
                    printf("\n> %s\n", statusMsg);
                    return;
                }
            }
        }
    }
    else {
        // первым ходит соперник
        while (1) {
            while (opponentTurn()) {
                if (myAliveCount == 0) {
                    showBoth();
                    setMsg("УВЫ! Соперник потопил все ваши корабли. Вы проиграли.");
                    printf("\n> %s\n", statusMsg);
                    return;
                }
            }
            while (myTurn()) {
                if (enemySunkCount == 10) {
                    showBoth();
                    setMsg("ПОБЕДА! Вы потопили все 10 кораблей соперника!");
                    printf("\n> %s\n", statusMsg);
                    return;
                }
            }
        }
    }
}

int main(void) {
    system("chcp 1251 > nul");
    srand((unsigned)time(NULL));   // зерно для случайных чисел

    int mode = 0;

    matrx();

    // выбор способа расстановки
    while (1) {
        printf("Как расставить корабли?\n");
        printf("1 - Вручную\n");
        printf("2 - Случайно (автоматически)\n");
        printf("> ");

        if (scanf_s("%d", &mode, 1) != 1) {
            clearInput();
            continue;
        }
        clearInput();

        if (mode == 1 || mode == 2) break;
    }

    if (mode == 2) {
        placeShipRandom();
        show();                    // показать, как легли корабли
    }
    else {
        placeShip();
    }

    play();

    return 0;
}
