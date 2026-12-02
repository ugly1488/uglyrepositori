#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <ctype.h>
#include <windows.h>

/* enum, а не const int: в чистом C (GCC/MinGW) размер массива
   нельзя задавать через const int */
enum { N = 10, HP = 20, HMAX = 200 };

int my[N][N], en[N][N];        /* my - ваши корабли, en - ваши выстрелы по противнику */

typedef struct { int x[4][2], len, hit; } Ship;
Ship ms[10];
int mc;                        /* сколько ваших кораблей стоит */
int ph, pm, shot, om;          /* попадания, промахи, ваши выстрелы, попадания в вас */
int wins = 0, losses = 0;
const int fl[10] = { 4,3,3,2,2,2,1,1,1,1 };

const char* COLS = "А Б В Г Д Е Ж З И К";
const char* BORD = "+--------------------+";

/* ---------- история ходов для отката ---------- */
typedef struct {
    int en[N][N], my[N][N];   /* снимки полей до хода */
    int shot, ph, pm, om;     /* счётчики до хода */
    int hits[10];             /* попадания в ваши корабли до хода */
    int who;                  /* чей это был ход: 0 - ваш, 1 - противника */
} Move;
Move hist[HMAX];
int hn = 0;
int undo_who = 0;             /* чей ход вернул последний откат */

void save_move(int who) {
    Move* m;
    int i, r, c;
    if (hn >= HMAX) {                 /* история полна - сдвигаем */
        memmove(&hist[0], &hist[1], sizeof(Move) * (HMAX - 1));
        hn = HMAX - 1;
    }
    m = &hist[hn++];
    for (r = 0; r < N; r++)
        for (c = 0; c < N; c++) {
            m->en[r][c] = en[r][c];
            m->my[r][c] = my[r][c];
        }
    m->shot = shot; m->ph = ph; m->pm = pm; m->om = om;
    for (i = 0; i < 10; i++) m->hits[i] = ms[i].hit;
    m->who = who;
}

int undo_move(void) {
    Move* m;
    int i, r, c;
    if (!hn) { printf("Отменять нечего!\n"); return 0; }
    hn--;
    m = &hist[hn];
    for (r = 0; r < N; r++)
        for (c = 0; c < N; c++) {
            en[r][c] = m->en[r][c];
            my[r][c] = m->my[r][c];
        }
    shot = m->shot; ph = m->ph; pm = m->pm; om = m->om;
    for (i = 0; i < 10; i++) ms[i].hit = m->hits[i];
    undo_who = m->who;
    pcol(14, "Ход отменён.\n");
    return 1;
}

/* команда отката: u/U, н/Н (CP1251 или UTF-8), пробелы игнорируются */
int is_undo(const char* s) {
    int len;
    unsigned char b;
    while (*s == ' ' || *s == '\t') s++;
    if (!*s) return 0;
    len = (int)strlen(s);
    while (len > 0 && (s[len - 1] == ' ' || s[len - 1] == '\t')) len--;
    if (len != 1 && len != 2) return 0;
    b = (unsigned char)s[0];
    if (b == 'u' || b == 'U') return 1;
    if (len == 1 && (b == 0xED || b == 0xCD)) return 1;   /* н или Н в CP1251 */
    if (len == 2 && b == 0xD0 &&
        ((unsigned char)s[1] == 0xBD || (unsigned char)s[1] == 0x9D)) return 1; /* н/Н UTF-8 */
    return 0;
}

/* прототипы */
int col_index(char cl);
int read_line(char* buf, int n);
int parse_int(const char* s, int* v);
int parse_cell(const char* s, int* r, int* c);
int parse_place(const char* s, int* r, int* c, int* hz);
int surrender(const char* s);
void bord(void);
void clr(int b[N][N]);
int can(int b[N][N], int r, int c, int L, int hz);
void put(int b[N][N], Ship s[], int* cnt, int r, int c, int L, int hz);
void rnd(int b[N][N], Ship s[], int* cnt);
void pc(int col, char c);
void pcol(int col, const char* s);
void show(void);
void show_score(void);
void rules(void);
int mark(void);
int en_check(int r, int c);
int enemy_dead(void);
Ship* find_my_ship(int r, int c);
int you(void);
int opp_move(void);
void setup(void);
void game(void);

/* линия границы - серым цветом */
void bord(void) {
    HANDLE h = GetStdHandle(STD_OUTPUT_HANDLE);
    SetConsoleTextAttribute(h, 8);
    printf("%s\n", BORD);
}

/* безопасный ввод */
int read_line(char* buf, int n) {
    int ch;
    if (!fgets(buf, n, stdin)) return 0;
    if (!strchr(buf, '\n')) {
        while ((ch = getchar()) != '\n' && ch != EOF);
    }
    buf[strcspn(buf, "\n")] = '\0';
    return 1;
}

int parse_int(const char* s, int* v) {
    char* end;
    long x;
    while (*s == ' ' || *s == '\t') s++;
    if (!*s) return 0;
    x = strtol(s, &end, 10);
    if (end == s) return 0;
    while (*end == ' ' || *end == '\t') end++;
    if (*end != '\0') return 0;
    *v = (int)x;
    return 1;
}

/* "Б2" -> строка и колонка */
int parse_cell(const char* s, int* r, int* c) {
    char* end;
    long rw;
    int cc;
    while (*s == ' ' || *s == '\t') s++;
    if (!*s) return 0;
    cc = col_index(*s);
    if (cc < 0) return 0;
    rw = strtol(s + 1, &end, 10);
    if (end == s + 1) return 0;
    while (*end == ' ' || *end == '\t') end++;
    if (*end != '\0') return 0;
    if (rw < 1 || rw > N) return 0;
    *r = (int)rw - 1; *c = cc;
    return 1;
}

/* клетка + ориентация: "Б2 г" (горизонтально) или "Б2 в" (вертикально) */
int parse_place(const char* s, int* r, int* c, int* hz) {
    char* end;
    long rw;
    int cc;
    while (*s == ' ' || *s == '\t') s++;
    if (!*s) return 0;
    cc = col_index(*s);
    if (cc < 0) return 0;
    s++;
    rw = strtol(s, &end, 10);
    if (end == s) return 0;
    s = end;
    while (*s == ' ' || *s == '\t') s++;
    if (*s == 0xE3 || *s == 0xC3 || *s == 'g' || *s == 'G' || *s == 'h' || *s == 'H')
        *hz = 1;                          /* г/G в CP1251 или латиницей */
    else if (*s == 0xE2 || *s == 0xC2 || *s == 'v' || *s == 'V')
        *hz = 0;                          /* в/В в CP1251 */
    else return 0;
    s++;
    while (*s == ' ' || *s == '\t') s++;
    if (*s != '\0') return 0;
    if (rw < 1 || rw > N) return 0;
    *r = (int)rw - 1; *c = cc;
    return 1;
}

/* сдача: q или й (CP1251) */
int surrender(const char* s) {
    while (*s == ' ' || *s == '\t') s++;
    if (!*s) return 0;
    if (tolower((unsigned char)*s) == 'q' ||
        (unsigned char)*s == 0xE9 || (unsigned char)*s == 0xC9) {
        s++;
        while (*s == ' ' || *s == '\t') s++;
        return *s == '\0';
    }
    return 0;
}

void clr(int b[N][N]) {
    int r, c;
    for (r = 0; r < N; r++) for (c = 0; c < N; c++) b[r][c] = 0;
}

/* буква колонки -> индекс (русские А-К в CP1251, латиница A-K) */
int col_index(char cl) {
    unsigned char u = (unsigned char)cl;
    if (u >= 'A' && u <= 'J') return u - 'A';
    if (u >= 'a' && u <= 'j') return u - 'a';
    if (u >= 0xC0 && u <= 0xCA) {          /* А..К заглавные CP1251 */
        if (u == 0xC9) return -1;          /* пропускаем Ё/З-подобные ловушки */
        return u - 0xC0 - (u > 0xC9 ? 1 : 0);
    }
    if (u >= 0xE0 && u <= 0xEA) {          /* а..к строчные CP1251 */
        if (u == 0xE9) return -1;
        return u - 0xE0 - (u > 0xE9 ? 1 : 0);
    }
    return -1;
}

/* можно ли поставить корабль длины L из (r,c) с ориентацией hz */
int can(int b[N][N], int r, int c, int L, int hz) {
    int i, dr, dc, rr, cc, nr, nc;
    for (i = 0; i < L; i++) {
        rr = r + (hz ? 0 : i); cc = c + (hz ? i : 0);
        if (rr < 0 || rr >= N || cc < 0 || cc >= N || b[rr][cc]) return 0;
        for (dr = -1; dr < 2; dr++) for (dc = -1; dc < 2; dc++) {
            nr = rr + dr; nc = cc + dc;
            if (nr >= 0 && nr < N && nc >= 0 && nc < N && b[nr][nc] == 1) return 0;
        }
    }
    return 1;
}

void put(int b[N][N], Ship s[], int* cnt, int r, int c, int L, int hz) {
    int i, rr, cc;
    for (i = 0; i < L; i++) {
        rr = r + (hz ? 0 : i); cc = c + (hz ? i : 0);
        b[rr][cc] = 1; s[*cnt].x[i][0] = rr; s[*cnt].x[i][1] = cc;
    }
    s[*cnt].len = L; s[*cnt].hit = 0; (*cnt)++;
}

void rnd(int b[N][N], Ship s[], int* cnt) {
    int k, r, c, hz;
    clr(b); *cnt = 0;
    for (k = 0; k < 10; k++)
        while (*cnt == k) {
            r = rand() % N; c = rand() % N; hz = rand() % 2;
            if (can(b, r, c, fl[k], hz)) put(b, s, cnt, r, c, fl[k], hz);
        }
}

void pc(int col, char c) {
    HANDLE h = GetStdHandle(STD_OUTPUT_HANDLE);
    SetConsoleTextAttribute(h, col);
    printf("%c ", c);
    SetConsoleTextAttribute(h, 7);
}

void pcol(int col, const char* s) {
    HANDLE h = GetStdHandle(STD_OUTPUT_HANDLE);
    SetConsoleTextAttribute(h, col);
    printf("%s", s);
    SetConsoleTextAttribute(h, 7);
}

void show(void) {
    int r, c;
    system("cls");
    printf("%8sМОИ ВЫСТРЕЛЫ%15sМОИ КОРАБЛИ\n", "", "");
    printf("   "); bord(); printf("     "); bord();
    printf("\n");
    printf("   |%s |     |%s |\n", COLS, COLS);
    printf("   "); bord(); printf("     "); bord();
    printf("\n");
    for (r = 0; r < N; r++) {
        printf("%2d |", r + 1);
        for (c = 0; c < N; c++) {
            switch (en[r][c]) {
            case 0: pc(8, '.'); break;   /* не стреляли */
            case 1: pc(9, 'o'); break;   /* промах */
            case 2: pc(12, 'X'); break;  /* попадание (ранен) */
            case 3: pc(14, 'X'); break;  /* потопленный */
            }
        }
        printf("| %2d |", r + 1);
        for (c = 0; c < N; c++) {
            switch (my[r][c]) {
            case 0: pc(8, '.'); break;   /* пусто */
            case 1: pc(10, '#'); break;  /* ваш корабль */
            case 2: pc(9, 'o'); break;   /* мимо вас */
            case 3: pc(12, 'X'); break;  /* ранен */
            case 4: pc(14, 'X'); break;  /* убит */
            }
        }
        printf("|\n");
    }
    printf("   "); bord(); printf("     "); bord();
    printf("\n");
    printf("Мои выстрелы: %d (попаданий %d, промахов %d). В меня попали: %d\n", shot, ph, pm, om);
    printf("Легенда: . - не стреляли, o - промах, X - попадание (красный), потопленный - жёлтый\n");
    printf("[u/н] - отменить ход | [й/q] - сдаться\n");
    fflush(stdout);
}

void show_score(void) {
    printf("\n=== СЧЁТ: победы %d : %d поражения ===\n", wins, losses);
}

void rules(void) {
    printf("\n================= ПРАВИЛА И КЛАВИШИ =================\n");
    printf("Игроки по очереди стреляют по полю противника.\n");
    printf("Перед партией вы выбираете, кто стреляет первым.\n");
    printf("Флот каждого: 1 корабль 4 палубы, 2 корабля 3 палубы,\n");
    printf("3 корабля 2 палубы, 4 корабля 1 палуба.\n");
    printf("Корабли не касаются друг друга даже углами.\n");
    printf("Координаты вводятся как колонка + строка, например Б2.\n");
    printf("Поле ограничено: строки 1-10, колонки А-К (или A-K латиницей).\n");
    printf("Можно вводить и русские, и латинские буквы (Б2 или B2).\n\n");
    printf("--- ВВОД И КЛАВИШИ ---\n");
    printf("x / х  - попадание (ваш выстрел по противнику).\n");
    printf("0 / o / о  - промах (ваш выстрел).\n");
    printf("u / н  - ОТМЕНА:\n");
    printf("  вместо координаты - откат последнего хода\n");
    printf("  (можно вводить несколько раз подряд);\n");
    printf("  на вопросе «Результат» - отменить выбор клетки\n");
    printf("  и ввести координату заново.\n");
    printf("й / q  - сдаться (засчитывается поражение).\n");
    printf("В расстановке кораблей u - убрать последний корабль.\n\n");
    printf("--- КАК ИГРАЕТ ПРОГРАММА ---\n");
    printf("Вы сами честно отмечаете результат своего выстрела (x/0).\n");
    printf("Программа сама определяет: ранил (корабль подбит\n");
    printf("не до конца) или убил (корабль потоплен целиком).\n");
    printf("Для выстрелов противника вы называете координаты -\n");
    printf("попадания в ваши корабли программа видит сама:\n");
    printf("отмечает «ранен»/«убил» и перекрашивает палубы.\n");
}

/* ---------- результат вашего выстрела: 1 - попадание, 2 - промах, 0 - отмена клетки ---------- */
int mark(void) {
    char buf[8];
    unsigned char a, b;
    while (1) {
        printf("Результат: x - попадание, 0 - промах, u - отменить клетку: ");
        if (!read_line(buf, sizeof buf)) return 0;
        if (is_undo(buf)) return 0;
        a = (unsigned char)buf[0];
        b = (unsigned char)buf[1];
        /* x или х (CP1251: 0xF5/0xD5, UTF-8: D1 85 / D0 A5) */
        if ((a == 'x' || a == 'X' || a == 0xF5 || a == 0xD5) && b == 0) return 1;
        if (a == 0xD1 && b == 0x85) return 1;
        if (a == 0xD0 && b == 0xA5) return 1;
        /* 0, o, о (CP1251: 0xEE/0xCE, UTF-8: D0 BE / D0 9E) */
        if ((a == '0' || a == 'o' || a == 'O' || a == 0xEE || a == 0xCE) && b == 0) return 2;
        if (a == 0xD0 && b == 0xBE) return 2;
        if (a == 0xD0 && b == 0x9E) return 2;
        printf("Не понял ответ. Введите x, 0 или u.\n");
    }
}

/* убит ли корабль противника, в который только что попали.
   1 - убит (перекрашивает и обводит водой), 0 - ещё жив (ранен) */
int en_check(int r, int c) {
    int comp[100][2], n = 0;
    int i, j, dr, dc, rr, cc, dead;
    comp[n][0] = r; comp[n][1] = c; n++;
    /* собираем все клетки корабля: связные по вертикали/горизонтали попадания */
    for (i = 0; i < n; i++)
        for (dr = -1; dr < 2; dr++)
            for (dc = -1; dc < 2; dc++) {
                if ((dr == 0) == (dc == 0)) continue;   /* диагонали и центр пропускаем */
                rr = comp[i][0] + dr; cc = comp[i][1] + dc;
                if (rr < 0 || rr >= N || cc < 0 || cc >= N) continue;
                if (en[rr][cc] != 2) continue;
                for (j = 0; j < n; j++)
                    if (comp[j][0] == rr && comp[j][1] == cc) break;
                if (j == n) { comp[n][0] = rr; comp[n][1] = cc; n++; }
            }
    /* вокруг корабля не должно остаться невыстрелянных клеток */
    dead = 1;
    for (i = 0; i < n && dead; i++)
        for (dr = -1; dr < 2 && dead; dr++)
            for (dc = -1; dc < 2 && dead; dc++) {
                if (!dr && !dc) continue;
                rr = comp[i][0] + dr; cc = comp[i][1] + dc;
                if (rr < 0 || rr >= N || cc < 0 || cc >= N) continue;
                if (en[rr][cc] == 0) dead = 0;
            }
    if (!dead) return 0;
    /* убит: перекрашиваем палубы и окружаем водой */
    for (i = 0; i < n; i++) en[comp[i][0]][comp[i][1]] = 3;
    for (i = 0; i < n; i++)
        for (dr = -1; dr < 2; dr++)
            for (dc = -1; dc < 2; dc++) {
                if (!dr && !dc) continue;
                rr = comp[i][0] + dr; cc = comp[i][1] + dc;
                if (rr < 0 || rr >= N || cc < 0 || cc >= N) continue;
                if (en[rr][cc] == 0) en[rr][cc] = 1;
            }
    printf("Убил!\n");
    return 1;
}

int enemy_dead(void) {
    int r, c, s = 0;
    for (r = 0; r < N; r++)
        for (c = 0; c < N; c++)
            if (en[r][c] == 3) s++;
    return s >= HP;
}

Ship* find_my_ship(int r, int c) {
    int i, j;
    for (i = 0; i < mc; i++)
        for (j = 0; j < ms[i].len; j++)
            if (ms[i].x[j][0] == r && ms[i].x[j][1] == c) return &ms[i];
    return NULL;
}

/* ---------- ваш ход. 0 - ход сделан, 1 - победа, -1 - сдача, 2 - откат ---------- */
int you(void) {
    char buf[32];
    int r, c, res;
    while (1) {
        printf("Ваш выстрел (например Б2). u - отмена хода, q - сдаться: ");
        if (!read_line(buf, sizeof buf)) return -1;
        if (is_undo(buf)) { if (undo_move()) return 2; continue; }
        if (surrender(buf)) return -1;
        if (!parse_cell(buf, &r, &c)) {
            printf("Не понял координату. Пример: Б2 или B2.\n");
            continue;
        }
        if (en[r][c] != 0) { printf("Здесь уже стреляли!\n"); continue; }
        res = mark();
        if (res == 0) continue;   /* отменили клетку - вводим координату заново */
        save_move(0);
        shot++;
        if (res == 1) {
            en[r][c] = 2; ph++;
            if (!en_check(r, c)) printf("Ранил.\n");
        }
        else {
            en[r][c] = 1; pm++;
            printf("Мимо.\n");
        }
        show();
        if (enemy_dead()) return 1;
        return 0;
    }
}

/* ---------- ход противника. 0 - ход сделан, 1 - ваш флот убит, -1 - сдача, 2 - откат ---------- */
int opp_move(void) {
    char buf[32];
    int r, c, i, dr, dc, rr, cc;
    Ship* s;
    while (1) {
        printf("Ход противника: назовите клетку (например Б2). u - отмена хода, q - сдаться: ");
        if (!read_line(buf, sizeof buf)) return -1;
        if (is_undo(buf)) { if (undo_move()) return 2; continue; }
        if (surrender(buf)) return -1;
        if (!parse_cell(buf, &r, &c)) {
            printf("Не понял координату. Пример: Б2 или B2.\n");
            continue;
        }
        if (my[r][c] >= 2) { printf("Туда уже стреляли!\n"); continue; }
        save_move(1);
        if (my[r][c] == 1) {
            s = find_my_ship(r, c);
            om++; s->hit++;
            if (s->hit >= s->len) {
                for (i = 0; i < s->len; i++) my[s->x[i][0]][s->x[i][1]] = 4;
                for (i = 0; i < s->len; i++)
                    for (dr = -1; dr < 2; dr++)
                        for (dc = -1; dc < 2; dc++) {
                            rr = s->x[i][0] + dr; cc = s->x[i][1] + dc;
                            if (rr < 0 || rr >= N || cc < 0 || cc >= N) continue;
                            if (my[rr][cc] == 0) my[rr][cc] = 2;  /* вода вокруг убитого */
                        }
                printf("Противник попал: ваш корабль УБИТ!\n");
            }
            else {
                my[r][c] = 3;
                printf("Противник попал: ваш корабль ранен.\n");
            }
        }
        else {
            my[r][c] = 2;
            printf("Противник промахнулся.\n");
        }
        show();
        if (om >= HP) return 1;   /* все 20 палуб вашего флота накрыты */
        return 0;
    }
}

/* ---------- расстановка вашего флота ---------- */
void setup(void) {
    char buf[64];
    int k, r, c, hz, i;
    Ship* s;
    clr(my); clr(en); mc = 0;
    shot = ph = pm = om = 0; hn = 0;
    printf("Расстановка кораблей.\n");
    printf("1 - случайная расстановка, 2 - вручную: ");
    if (!read_line(buf, sizeof buf) || buf[0] != '2') {
        rnd(my, ms, &mc);
        printf("Флот расставлен случайно.\n");
        return;
    }
    for (k = 0; k < 10; k++) {
        while (1) {
            show();
            printf("Корабль %d из 10 (%d палубы): клетка и ориентация,\n", k + 1, fl[k]);
            printf("например 'Б2 г' или 'Б2 в'. u - убрать предыдущий корабль: ");
            if (!read_line(buf, sizeof buf)) return;
            if (is_undo(buf)) {
                if (mc > 0) {
                    s = &ms[mc - 1];
                    for (i = 0; i < s->len; i++) my[s->x[i][0]][s->x[i][1]] = 0;
                    mc--;
                    printf("Последний корабль убран.\n");
                }
                else printf("Убирать нечего!\n");
                continue;
            }
            if (!parse_place(buf, &r, &c, &hz)) {
                printf("Не понял. Формат: Б2 г (горизонтально) или Б2 в (вертикально).\n");
                continue;
            }
            if (!can(my, r, c, fl[k], hz)) {
                printf("Здесь корабль не поместится (границы или соседний корабль).\n");
                continue;
            }
            put(my, ms, &mc, r, c, fl[k], hz);
            break;
        }
    }
    printf("Флот расставлен!\n");
}

/* ---------- партия ---------- */
void game(void) {
    char buf[16];
    int turn, res;
    setup();
    show();
    printf("Кто стреляет первым? 1 - вы, 2 - противник: ");
    if (!read_line(buf, sizeof buf)) return;
    turn = (buf[0] == '2') ? 1 : 0;
    while (1) {
        if (turn == 0) {
            res = you();
            if (res == 1) { wins++; pcol(10, "\nПОБЕДА! Флот противника уничтожен.\n"); break; }
            if (res == -1) { losses++; pcol(12, "\nВы сдались - поражение.\n"); break; }
        }
        else {
            res = opp_move();
            if (res == 1) { losses++; pcol(12, "\nПОРАЖЕНИЕ. Ваш флот уничтожен.\n"); break; }
            if (res == -1) { losses++; pcol(12, "\nВы сдались - поражение.\n"); break; }
        }
        if (res == 2) {
            /* после отката ход возвращается тому, чей ход был отменён */
            turn = undo_who;
            show();
            continue;
        }
        turn = !turn;   /* обычный ход - очередь переходит */
    }
    show_score();
}

int main(void) {
    char buf[64];
    SetConsoleOutputCP(1251);   /* русский текст выводится корректно */
    SetConsoleCP(1251);         /* и ввод букв А-К читается как CP1251 */
    srand((unsigned)time(NULL));
    rules();
    while (1) {
        printf("\n1 - новая партия, 2 - правила, q - выход: ");
        if (!read_line(buf, sizeof buf)) break;
        if (buf[0] == '1') game();
        else if (buf[0] == '2') rules();
        else if (tolower((unsigned char)buf[0]) == 'q' ||
            (unsigned char)buf[0] == 0xE9 || (unsigned char)buf[0] == 0xC9) break;
    }
    show_score();
    return 0;
}
