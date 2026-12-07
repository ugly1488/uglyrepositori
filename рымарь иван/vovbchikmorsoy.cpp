#define _CRT_SECURE_NO_WARNINGS
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#define SIZE 10
#define GAP "      "   /* отступ между двумя полями: 6 пробелов */

static char myField[SIZE][SIZE];      /* '.' вода, 's' корабль, 'X' попадание, 'o' промах */
static char myShipId[SIZE][SIZE];
static char myShots[SIZE][SIZE];      /* '.' неизвестно, 'X' попадание, 'o' промах, '~' точно вода */
static char enemyField[SIZE][SIZE];   /* используется только против компьютера */
static char enemyShipId[SIZE][SIZE];

static const int ships[10] = { 4,3,3,2,2,2,1,1,1,1 };

static int gameMode = 1;      /* 1 - против компьютера, 2 - с другом */
static int aiLevel = 3;
static int enemyShipsAlive = 10;   /* в режиме с другом: сколько целых кораблей у друга */

/* очередь добивания для ИИ */
static int q[SIZE * SIZE][2];
static int qn = 0;

/* статистика */
static int myShotsCnt, myHitsCnt, enShotsCnt;

/* последний ход */
static char myHist[1][40]; static int myHistN;
static char enHist[1][40]; static int enHistN;

/* ---------- утилиты ---------- */

static void clearScreen(void) {
    system("cls");
}

static void clearInput(void) {
    int c;
    while ((c = getchar()) != '\n' && c != EOF);
}

/* Буква -> столбец. Русские А-К (CP1251) и английские A-J. */
static int letterToCol(char c) {
    unsigned char u = (unsigned char)c;
    if (u >= 0xC0 && u <= 0xC9) return u - 0xC0;
    if (u >= 0xE0 && u <= 0xE9) return u - 0xE0;
    if (c >= 'A' && c <= 'J') return c - 'A';
    if (c >= 'a' && c <= 'j') return c - 'a';
    return -1;
}

static void makeCoord(int x, int y, char* buf) {
    sprintf(buf, "%c%d", (char)(0xC0 + x), y);
}

static void addMyHist(const char* coord, const char* res) {
    myHistN = 0; enHistN = 0;      /* старые ходы стираются */
    sprintf(myHist[0], "%s %s", coord, res);
    myHistN = 1;
}

static void addEnHist(const char* coord, const char* res) {
    myHistN = 0; enHistN = 0;      /* старые ходы стираются */
    sprintf(enHist[0], "%s %s", coord, res);
    enHistN = 1;
}

static void resetHistory(void) {
    myHistN = enHistN = 0;
    myShotsCnt = myHitsCnt = enShotsCnt = 0;
    qn = 0;
    enemyShipsAlive = 10;
}

static void clearAll(void) {
    for (int i = 0; i < SIZE; i++)
        for (int j = 0; j < SIZE; j++) {
            myField[i][j] = '.';
            myShipId[i][j] = '.';
            enemyField[i][j] = '.';
            enemyShipId[i][j] = '.';
            myShots[i][j] = '.';
        }
}

/* ---------- расстановка ---------- */

static int canPlace(const char b[SIZE][SIZE], int x, int y, int len, int dir) {
    if (dir == 1) { if (x + len - 1 > SIZE - 1) return 0; }
    else { if (y - 1 + len - 1 > SIZE - 1) return 0; }

    int x1 = x - 1;
    int x2 = (dir == 1) ? x + len : x + 1;
    int y1 = y - 2;
    int y2 = (dir == 1) ? y : y - 1 + len;

    for (int i = y1; i <= y2; i++)
        for (int j = x1; j <= x2; j++) {
            if (i < 0 || i >= SIZE || j < 0 || j >= SIZE) continue;
            if (b[i][j] == 's') return 0;
        }
    return 1;
}

static void putShip(char b[SIZE][SIZE], char ids[SIZE][SIZE],
    int x, int y, int len, int dir, char id) {
    for (int k = 0; k < len; k++) {
        int cx = (dir == 1) ? x + k : x;
        int cy = (dir == 1) ? y - 1 : y - 1 + k;
        b[cy][cx] = 's';
        ids[cy][cx] = id;
    }
}

static void placeShipsRandomFrom(char b[SIZE][SIZE], char ids[SIZE][SIZE], int from) {
    for (int s = from; s < 10; s++) {
        int guard = 0;
        while (1) {
            int x = rand() % SIZE;
            int y = 1 + rand() % SIZE;
            int dir = 1 + rand() % 2;
            if (canPlace(b, x, y, ships[s], dir)) {
                putShip(b, ids, x, y, ships[s], dir, (char)('0' + s));
                break;
            }
            if (++guard > 20000) {
                for (int i = 0; i < SIZE; i++)
                    for (int j = 0; j < SIZE; j++) { b[i][j] = '.'; ids[i][j] = '.'; }
                s = from - 1;
                break;
            }
        }
    }
}

/* ---------- состояние игры ---------- */

static int isSunk(const char b[SIZE][SIZE], const char ids[SIZE][SIZE], char id) {
    for (int i = 0; i < SIZE; i++)
        for (int j = 0; j < SIZE; j++)
            if (ids[i][j] == id && b[i][j] == 's')
                return 0;
    return 1;
}

static int aliveShips(const char b[SIZE][SIZE], const char ids[SIZE][SIZE]) {
    int cnt = 0;
    for (char id = '0'; id <= '9'; id++)
        if (!isSunk(b, ids, id)) cnt++;
    return cnt;
}

/* ---------- ИИ противника (режим с компьютером) ---------- */

static void qPush(int x, int y) {
    if (x < 0 || x >= SIZE || y < 0 || y >= SIZE) return;
    if (myField[y][x] != '.') return;          /* клетка уже известна */
    for (int i = 0; i < qn; i++)
        if (q[i][0] == x && q[i][1] == y) return;
    q[qn][0] = x; q[qn][1] = y; qn++;
}

static void aiChoose(int* cx, int* cy) {
    if (aiLevel >= 2) {
        while (qn > 0) {
            int x = q[qn - 1][0], y = q[qn - 1][1];
            qn--;
            if (myField[y][x] == '.') { *cx = x; *cy = y; return; }
        }
    }
    int cells[SIZE * SIZE][2], n = 0;
    int par[SIZE * SIZE][2], p = 0;
    for (int y = 0; y < SIZE; y++)
        for (int x = 0; x < SIZE; x++)
            if (myField[y][x] == '.') {
                cells[n][0] = x; cells[n][1] = y; n++;
                if (aiLevel >= 3 && (x + y) % 2 == 0) { par[p][0] = x; par[p][1] = y; p++; }
            }
    if (aiLevel >= 3 && p > 0) {
        int i = rand() % p;
        *cx = par[i][0]; *cy = par[i][1];
    }
    else if (n > 0) {
        int i = rand() % n;
        *cx = cells[i][0]; *cy = cells[i][1];
    }
    else {
        *cx = rand() % SIZE; *cy = rand() % SIZE;
    }
}

/* после попадания: продолжаем добивать по линии, если она видна */
static void aiAfterHit(int x, int y) {
    int horiz = (x > 0 && myField[y][x - 1] == 'X') || (x < SIZE - 1 && myField[y][x + 1] == 'X');
    int vert = (y > 0 && myField[y - 1][x] == 'X') || (y < SIZE - 1 && myField[y + 1][x] == 'X');

    if (horiz) {
        if (x + 1 < SIZE && myField[y][x + 1] == 'X') qPush(x + 2, y);
        if (x - 1 >= 0 && myField[y][x - 1] == 'X') qPush(x - 2, y);
        qPush(x - 1, y); qPush(x + 1, y);
    }
    else if (vert) {
        if (y + 1 < SIZE && myField[y + 1][x] == 'X') qPush(x, y + 2);
        if (y - 1 >= 0 && myField[y - 1][x] == 'X') qPush(x, y - 2);
        qPush(x, y - 1); qPush(x, y + 1);
    }
    else {
        qPush(x - 1, y); qPush(x + 1, y); qPush(x, y - 1); qPush(x, y + 1);
    }
}

/* вокруг потопленного корабля врага — точно вода (для игрока) */
static void knowWaterAroundEnemyShip(char id) {
    for (int y = 0; y < SIZE; y++)
        for (int x = 0; x < SIZE; x++)
            if (enemyShipId[y][x] == id)
                for (int dy = -1; dy <= 1; dy++)
                    for (int dx = -1; dx <= 1; dx++) {
                        int nx = x + dx, ny = y + dy;
                        if (nx >= 0 && nx < SIZE && ny >= 0 && ny < SIZE && myShots[ny][nx] == '.')
                            myShots[ny][nx] = '~';
                    }
}

/* вокруг потопленного корабля ИИ — вода в его картине мира */
static void knowWaterAroundMyShip(char id) {
    for (int y = 0; y < SIZE; y++)
        for (int x = 0; x < SIZE; x++)
            if (myShipId[y][x] == id)
                for (int dy = -1; dy <= 1; dy++)
                    for (int dx = -1; dx <= 1; dx++) {
                        int nx = x + dx, ny = y + dy;
                        if (nx >= 0 && nx < SIZE && ny >= 0 && ny < SIZE && myField[ny][nx] == '.')
                            myField[ny][nx] = 'o';
                    }
}

/* Режим с другом: по последнему попаданию собираем связную группу 'X'
   (корабли не касаются, значит все соседние 'X' — один корабль)
   и помечаем воду вокруг неё. */
static void markWaterAroundSunk(int sx, int sy) {
    int stack[SIZE * SIZE][2], top = 0;
    static char seen[SIZE][SIZE];
    int dx[4] = { 1, -1, 0, 0 }, dy[4] = { 0, 0, 1, -1 };

    memset(seen, 0, sizeof(seen));
    stack[top][0] = sx; stack[top][1] = sy; top++;
    seen[sy][sx] = 1;

    while (top > 0) {
        top--;
        int x = stack[top][0], y = stack[top][1];
        for (int k = 0; k < 4; k++) {
            int nx = x + dx[k], ny = y + dy[k];
            if (nx < 0 || nx >= SIZE || ny < 0 || ny >= SIZE) continue;
            if (!seen[ny][nx] && myShots[ny][nx] == 'X') {
                seen[ny][nx] = 1;
                stack[top][0] = nx; stack[top][1] = ny; top++;
            }
        }
    }

    for (int y = 0; y < SIZE; y++)
        for (int x = 0; x < SIZE; x++)
            if (seen[y][x])
                for (int dy2 = -1; dy2 <= 1; dy2++)
                    for (int dx2 = -1; dx2 <= 1; dx2++) {
                        int nx = x + dx2, ny = y + dy2;
                        if (nx >= 0 && nx < SIZE && ny >= 0 && ny < SIZE && myShots[ny][nx] == '.')
                            myShots[ny][nx] = '~';
                    }
}

/* ---------- печать ---------- */

static int enemyAliveCount(void) {
    if (gameMode == 2) return enemyShipsAlive;
    return aliveShips(enemyField, enemyShipId);
}

static void printPairHeader(int myAlive, int enAlive) {
    char t1[64], t2[64];
    sprintf(t1, "ВАШИ КОРАБЛИ (целых: %d)", myAlive);
    sprintf(t2, "ВЫСТРЕЛЫ ПО ВРАГУ (целых: %d)", enAlive);

    printf("    %-27s%s\n", t1, t2);
    printf("    А Б В Г Д Е Ж З И К |" GAP "    А Б В Г Д Е Ж З И К |\n");
    printf("   +--------------------+" GAP "   +--------------------+\n");
}

static void printHistoryPanel(void) {
    printf("   +--------------------+" GAP "   +--------------------+\n");
    printf("    ПОСЛЕДНИЙ ХОД:\n");
    printf("      ");
    if (myHistN > 0) printf("вы:   %-12s", myHist[0]);
    else             printf("вы:   %-12s", "-");
    if (enHistN > 0) printf("   враг: %s", enHist[0]);
    printf("\n");
}

static void showBoth(void) {
    clearScreen();   /* стираем всё, что было на экране */
    printPairHeader(aliveShips(myField, myShipId), enemyAliveCount());
    for (int i = 0; i < SIZE; i++) {
        printf("%2d |", i + 1);
        for (int j = 0; j < SIZE; j++) printf("%c ", myField[i][j]);
        printf("|" GAP);
        printf("%2d |", i + 1);
        for (int j = 0; j < SIZE; j++) printf("%c ", myShots[i][j]);
        printf("|\n");
    }
    printHistoryPanel();
}

static void showMy(void) {
    clearScreen();
    printf("\n    ВАШИ КОРАБЛИ (целых: %d)\n", aliveShips(myField, myShipId));
    printf("    А Б В Г Д Е Ж З И К |\n");
    printf("   +--------------------+\n");
    for (int i = 0; i < SIZE; i++) {
        printf("%2d |", i + 1);
        for (int j = 0; j < SIZE; j++) printf("%c ", myField[i][j]);
        printf("|\n");
    }
    printf("   +--------------------+\n");
}

static void revealEnemy(void) {
    if (gameMode == 2) {
        printf("\n    Поле противника в программе не хранится — оно у вашего друга.\n");
        return;
    }
    printf("\n    ПОЛЕ ПРОТИВНИКА (раскрыто)\n");
    printf("    А Б В Г Д Е Ж З И К |\n");
    printf("   +--------------------+\n");
    for (int i = 0; i < SIZE; i++) {
        printf("%2d |", i + 1);
        for (int j = 0; j < SIZE; j++) printf("%c ", enemyField[i][j]);
        printf("|\n");
    }
    printf("   +--------------------+\n");
}

static void printStats(void) {
    printf("\nСтатистика: выстрелов %d, попаданий %d", myShotsCnt, myHitsCnt);
    if (myShotsCnt > 0)
        printf(", точность %.0f%%", 100.0 * myHitsCnt / myShotsCnt);
    printf(". Выстрелов врага: %d\n", enShotsCnt);
}

/* ---------- расстановка игрока ---------- */

static void placePlayerShips(void) {
    int mode;
    printf("\nКак расставить свои корабли?\n1 - вручную, 2 - случайно: ");
    if (scanf("%d", &mode) != 1) mode = 1;
    clearInput();

    if (mode == 2) {
        placeShipsRandomFrom(myField, myShipId, 0);
        showMy();
        printf("Ваши корабли расставлены случайно!\n");
        return;
    }

    for (int s = 0; s < 10; s++) {
        showMy();
        printf("Осталось расставить корабли длиной: ");
        for (int k = s; k < 10; k++) printf("%d ", ships[k]);
        printf("\nПодсказка: введите 0 0 0, чтобы оставшиеся расставились случайно.\n");

        while (1) {
            char colCh;
            int x, y, dir;
            printf("\nКорабль из %d палуб(ы). Столбец(А-К), строка(1-10), направление(1-гориз, 2-верт): ",
                ships[s]);

            if (scanf(" %c %d %d", &colCh, &y, &dir) != 3) {
                printf("Ошибка: нужна буква и два числа!\n");
                clearInput();
                continue;
            }
            clearInput();

            if (colCh == '0') {
                placeShipsRandomFrom(myField, myShipId, s);
                showMy();
                printf("Оставшиеся корабли расставлены случайно!\n");
                return;
            }

            x = letterToCol(colCh);
            if (x < 0 || dir < 1 || dir > 2 || y < 1 || y > 10) {
                printf("Ошибка: столбец А-К, строка 1-10, направление 1 или 2.\n");
                continue;
            }
            if (!canPlace(myField, x, y, ships[s], dir)) {
                printf("Ошибка: не помещается, пересекает или касается другого корабля!\n");
                continue;
            }
            putShip(myField, myShipId, x, y, ships[s], dir, (char)('0' + s));
            break;
        }
    }
    showMy();
}

/* ---------- игра ---------- */

static void play(void) {
    char colCh;
    int x, y;
    resetHistory();

    /* кто ходит первым — экран уже чистый после расстановки */
    int whose = 1;
    printf("\nКто ходит первым? (1 - вы, 2 - противник): ");
    if (scanf("%d", &whose) != 1 || (whose != 1 && whose != 2)) whose = 1;
    clearInput();

    while (1) {

        /* ---------- ХОД ИГРОКА ---------- */
        if (whose == 1) {
            showBoth();
            printf("\nВаш выстрел (столбец строка, например: Б 7): ");

            if (scanf(" %c %d", &colCh, &y) != 2) {
                printf("Ошибка: нужна буква и число!\n");
                clearInput();
                continue;   /* переспросить, ход не потрачен */
            }
            clearInput();

            x = letterToCol(colCh);
            if (x < 0 || y < 1 || y > 10) {
                printf("Мимо поля! Столбец А-К, строка 1-10.\n");
                continue;
            }
            if (myShots[y - 1][x] != '.') {
                if (myShots[y - 1][x] == '~')
                    printf("Там точно вода (вокруг потопленного корабля) — стрелять незачем.\n");
                else
                    printf("Вы уже стреляли сюда!\n");
                continue;
            }

            char coord[16];
            makeCoord(x, y, coord);
            myShotsCnt++;

            if (gameMode == 2) {
                /* ---------- режим с другом: результат говорит друг ---------- */
                int res = 0;
                printf("Спросите у друга результат и введите: 1 - мимо, 2 - попал, 3 - убил: ");
                if (scanf("%d", &res) != 1 || res < 1 || res > 3) res = 1;
                clearInput();

                if (res == 1) {
                    myShots[y - 1][x] = 'o';
                    printf("МИМО!\n");
                    addMyHist(coord, "МИМО");
                }
                else {
                    myShots[y - 1][x] = 'X';
                    myHitsCnt++;
                    if (res == 3) {
                        enemyShipsAlive--;
                        markWaterAroundSunk(x, y - 1);
                        printf("УБИЛ! Корабль друга потоплен (целых осталось: %d).\n", enemyShipsAlive);
                        printf("Вода вокруг потопленного корабля помечена '~'.\n");
                        addMyHist(coord, "УБИЛ");
                    }
                    else {
                        printf("ПОПАЛ! Добивайте...\n");
                        addMyHist(coord, "ПОПАЛ");
                    }
                }

                if (enemyShipsAlive == 0) {
                    showBoth();
                    printf("\nПОБЕДА! Все корабли друга уничтожены!\n");
                    printStats();
                    return;
                }
            }
            else {
                /* ---------- режим с компьютером ---------- */
                if (enemyField[y - 1][x] == 's') {
                    char id = enemyShipId[y - 1][x];
                    enemyField[y - 1][x] = 'X';
                    myShots[y - 1][x] = 'X';
                    myHitsCnt++;

                    if (isSunk(enemyField, enemyShipId, id)) {
                        knowWaterAroundEnemyShip(id);
                        printf("УБИЛ! Корабль врага потоплен (целых осталось: %d).\n",
                            aliveShips(enemyField, enemyShipId));
                        addMyHist(coord, "УБИЛ");
                    }
                    else {
                        printf("ПОПАЛ! Добивайте...\n");
                        addMyHist(coord, "ПОПАЛ");
                    }
                }
                else {
                    printf("МИМО!\n");
                    myShots[y - 1][x] = 'o';
                    addMyHist(coord, "МИМО");
                }

                if (aliveShips(enemyField, enemyShipId) == 0) {
                    showBoth();
                    printf("\nПОБЕДА! Все корабли врага уничтожены!\n");
                    revealEnemy();
                    printStats();
                    return;
                }
            }
        }

        /* ---------- ХОД ПРОТИВНИКА ---------- */
        else {
            if (gameMode == 2) {
                /* ---------- режим с другом: друг стреляет сам ---------- */
                int fy;
                printf("\nХод друга. Введите его выстрел (столбец строка, например: Б 7): ");
                if (scanf(" %c %d", &colCh, &fy) != 2) {
                    printf("Ошибка: нужна буква и число!\n");
                    clearInput();
                    continue;
                }
                clearInput();

                x = letterToCol(colCh);
                if (x < 0 || fy < 1 || fy > 10) {
                    printf("Мимо поля! Столбец А-К, строка 1-10.\n");
                    continue;
                }
                if (myField[fy - 1][x] == 'X' || myField[fy - 1][x] == 'o') {
                    printf("Сюда уже стреляли!\n");
                    continue;
                }
                enShotsCnt++;

                char eCoord[16];
                makeCoord(x, fy, eCoord);

                if (myField[fy - 1][x] == 's') {
                    char id = myShipId[fy - 1][x];
                    myField[fy - 1][x] = 'X';

                    if (isSunk(myField, myShipId, id)) {
                        knowWaterAroundMyShip(id);
                        printf("Ваш корабль ПОТОПЛЕН (%s). Целых осталось: %d.\n",
                            eCoord, aliveShips(myField, myShipId));
                        addEnHist(eCoord, "УБИЛ");
                    }
                    else {
                        printf("ПОПАЛ (%s).\n", eCoord);
                        addEnHist(eCoord, "ПОПАЛ");
                    }
                }
                else {
                    myField[fy - 1][x] = 'o';
                    printf("МИМО (%s).\n", eCoord);
                    addEnHist(eCoord, "МИМО");
                }

                if (aliveShips(myField, myShipId) == 0) {
                    showBoth();
                    printf("\nПОРАЖЕНИЕ! Друг уничтожил все ваши корабли.\n");
                    printStats();
                    return;
                }

                showBoth();   /* показать результат хода друга */
            }
            else {
                /* ---------- режим с компьютером ---------- */
                printf("\nХод противника...\n");
                int cx, cy;
                aiChoose(&cx, &cy);
                enShotsCnt++;

                char eCoord[16];
                makeCoord(cx, cy, eCoord);

                if (myField[cy][cx] == 's') {
                    char id = myShipId[cy][cx];
                    myField[cy][cx] = 'X';

                    if (isSunk(myField, myShipId, id)) {
                        knowWaterAroundMyShip(id);
                        int w = 0;
                        for (int i = 0; i < qn; i++)
                            if (myShipId[q[i][1]][q[i][0]] != id) {
                                q[w][0] = q[i][0]; q[w][1] = q[i][1]; w++;
                            }
                        qn = w;
                        printf("Враг ПОТОПИЛ ваш корабль (%s). Целых осталось: %d.\n",
                            eCoord, aliveShips(myField, myShipId));
                        addEnHist(eCoord, "УБИЛ");
                    }
                    else {
                        if (aiLevel >= 2) aiAfterHit(cx, cy);
                        printf("Враг ПОПАЛ (%s).\n", eCoord);
                        addEnHist(eCoord, "ПОПАЛ");
                    }
                }
                else {
                    myField[cy][cx] = 'o';
                    printf("Враг промахнулся (%s).\n", eCoord);
                    addEnHist(eCoord, "МИМО");
                }

                if (aliveShips(myField, myShipId) == 0) {
                    showBoth();
                    printf("\nПОРАЖЕНИЕ! Враг уничтожил все ваши корабли.\n");
                    revealEnemy();
                    printStats();
                    return;
                }

                showBoth();   /* показать результат хода врага */
            }
        }

        /* ---------- КТО ХОДИТ СЛЕДУЮЩИМ? ---------- */
        printf("\nКто ходит следующим? (1 - вы, 2 - противник, 0 - завершить игру): ");
        if (scanf("%d", &whose) != 1 || whose < 0 || whose > 2) whose = 1;
        clearInput();

        if (whose == 0) {
            showBoth();
            printf("\nИгра прервана. Итог: у вас целых %d, у противника %d.\n",
                aliveShips(myField, myShipId), enemyAliveCount());
            revealEnemy();
            printStats();
            return;
        }
    }
}

int main(void) {
    system("chcp 1251 > nul");
    srand((unsigned)time(NULL));

    printf("Морской бой. Размеры флота: 1x4, 2x3, 3x2, 4x1 палубы.\n");
    printf("Корабли не могут касаться друг друга даже углами.\n");

    while (1) {
        clearAll();

        printf("\nРежим игры: 1 - против компьютера, 2 - с другом: ");
        if (scanf("%d", &gameMode) != 1 || (gameMode != 1 && gameMode != 2)) gameMode = 1;
        clearInput();

        aiLevel = 1;
        if (gameMode == 1) {
            printf("Сложность врага (1 - просто, 2 - средне, 3 - сложно): ");
            if (scanf("%d", &aiLevel) != 1 || aiLevel < 1 || aiLevel > 3) aiLevel = 3;
            clearInput();
        }

        placePlayerShips();

        if (gameMode == 1) {
            placeShipsRandomFrom(enemyField, enemyShipId, 0);
        }
        else {
            printf("\nВаш друг расставляет свои корабли у себя (на бумаге или в тетради).\n");
            printf("Программа хранит только ВАШЕ поле. Вы стреляете — друг говорит результат:\n");
            printf("  мимо, попал или убил (убил — когда все палубы корабля подбиты).\n");
        }

        clearScreen();   /* расстановка закончена — чистим экран */

        play();

        printf("\nИграть снова? (1 - да, 0 - нет): ");
        int again;
        if (scanf("%d", &again) != 1) again = 0;
        clearInput();
        if (again != 1) break;
    }

    printf("Спасибо за игру!\n");
    return 0;
}
