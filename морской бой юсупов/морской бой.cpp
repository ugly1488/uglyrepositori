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
        // просто очищаем буфер
    }
    if (c == EOF) {
        fprintf(stderr, "\nВвод завершён. Выход из игры.\n");
        exit(0);
    }
}

/* Переводит букву столбца (латиница A-J или русские А-К без Ё) в индекс 0..9 */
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

/* --- Чтение хода с поддержкой команд ---

   Возвращает:
     0 — обычный выстрел (заполнены colCh и y)
     1 — команда "С" (сдаться)
     2 — команда "Н" (начать заново)
    -1 — ошибка ввода */
int readMove(char* colCh, int* y) {
    char buf[64];

    if (fgets(buf, sizeof(buf), stdin) == NULL) {
        fprintf(stderr, "\nВвод завершён. Выход из игры.\n");
        exit(0);
    }

    /* Убираем пробелы в начале и перевод строки в конце */
    char* p = buf;
    while (*p == ' ' || *p == '\t') p++;
    size_t len = strlen(p);
    while (len > 0 && (p[len - 1] == '\n' || p[len - 1] == '\r' ||
                       p[len - 1] == ' '  || p[len - 1] == '\t')) {
        p[--len] = '\0';
    }

    if (len == 0) return -1;

    /* Команды: одна буква — С или Н */
    if (len == 1) {
        if (p[0] == 'С' || p[0] == 'с') return 1;
        if (p[0] == 'Н' || p[0] == 'н') return 2;
    }

    /* Обычный ход: буква + число */
    if (sscanf_s(p, " %c %d", colCh, 1, y) == 2) return 0;

    return -1;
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
    printf("Команды: С — сдаться, Н — начать заново.\n");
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
        char colCh = 0;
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
   Возвращает 1, если соперник попал и ходит снова, 0 — если промах (ход наш).
   При команде С/Н устанавливает g_action и возвращает 0. */
int opponentTurn(void) {
    char colCh = 0;
    int x, y;

    while (1) {
        showBoth();
        printf("\nХод СОПЕРНИКА. Введите клетку его выстрела (например Б 7).\n"
               "С — сдаться, Н — начать заново: ");

        int res = readMove(&colCh, &y);

        if (res == 1) { // Сдаться
            g_action = 1;
            return 0;
        }
        if (res == 2) { // Начать заново
            g_action = 2;
            return 0;
        }
        if (res == -1) {
            setMsg("Ошибка: нужна буква и число (или команды С, Н)!");
            continue;
        }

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

/* Мой ход. Возвращает 1, если попал/убил и ходит снова, 0 — если промах.
   При команде С/Н устанавливает g_action и возвращает 0. */
int myTurn(void) {
    char colCh = 0;
    int x, y;

    while (1) {
        showBoth();
        printf("\nВАШ ход. Введите клетку выстрела (например Б 7).\n"
               "С — сдаться, Н — начать заново: ");

        int res = readMove(&colCh, &y);

        if (res == 1) { // Сдаться
            g_action = 1;
            return 0;
        }
        if (res == 2) { // Начать заново
            g_action = 2;
            return 0;
        }
        if (res == -1) {
            setMsg("Ошибка: нужна буква и число (или команды С, Н)!");
            continue;
        }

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

    int running = 1;
    while (running) {
        /* Сброс состояния перед каждой партией */
        g_action = 0;
        matrx();
        myAliveCount = TOTAL_HP;
        enemyAliveCount = TOTAL_HP;
        mySunkCount = 0;

        /* Расстановка кораблей */
        placeShipRandom();       // Автоматически
        // placeShip();          // Вручную (ввод с клавиатуры)

        placeEnemyShipsRandom(); // Соперник расставляется случайно
        setMsg("Игра началась! Ваш ход.");

        int turn = 1; // 1 = ваш ход, 0 = ход соперника

        while (myAliveCount > 0 && enemyAliveCount > 0 && g_action == 0) {
            if (turn) {
                turn = myTurn();        // Вернёт 1, если попал — ход остаётся у вас
            }
            else {
                turn = opponentTurn();  // Вернёт 1, если соперник попал — ход остаётся у него
            }
        }

        /* Итог партии */
        showBoth();
        if (g_action == 1) {
            printf("\n\nВЫ СДАЛИСЬ. Соперник победил.\n");
        }
        else if (g_action == 2) {
            printf("\n\nПартия отменена. Начинаем заново!\n");
        }
        else if (enemyAliveCount == 0) {
            printf("\n\nПОЗДРАВЛЯЕМ! Вы победили!\n");
        }
        else {
            printf("\n\nВЫ ПРОИГРАЛИ! Все ваши корабли потоплены.\n");
        }

        /* Меню после партии */
        if (g_action == 2) {
            /* «Начать заново» — сразу новая партия без вопросов */
            continue;
        }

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
