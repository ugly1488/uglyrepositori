#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <ctype.h>
#include <windows.h>

#define N 10
#define HP 20   /* всего палуб во флоте */
#define HMAX 200 /* глубина истории ходов */

int my[N][N], en[N][N];

typedef struct { int x[4][2], len, hit; } Ship;
Ship ms[10];
int mc, ph, pm, shot, om;   /* om - попадания противника в ваши корабли */
int wins = 0, losses = 0;
const int fl[10] = { 4,3,3,2,2,2,1,1,1,1 };

/* шапка таблицы на кириллице */
const char* COLS = "А Б В Г Д Е Ж З И К";

/* линия границы (20 черточек) - серым цветом */
const char* BORD = "+--------------------+";

/* ---------- история ходов для отката ---------- */
typedef struct {
    int en[N][N], my[N][N];   /* снимки полей до хода */
    int shot, ph, pm, om;     /* счётчики до хода */
    int hits[10];             /* попадания в ваши корабли до хода */
} Move;
Move hist[HMAX];
int hn = 0;

void save_move(void) {
    if (hn >= HMAX) {                 /* история полна - сдвигаем */
        memmove(&hist[0], &hist[1], sizeof(Move) * (HMAX - 1));
        hn = HMAX - 1;
    }
    Move* m = &hist[hn++];
    memcpy(m->en, en, sizeof en);
    memcpy(m->my, my, sizeof my);
    m->shot = shot; m->ph = ph; m->pm = pm; m->om = om;
    for (int i = 0; i < 10; i++) m->hits[i] = ms[i].hit;
}

int undo_move(void) {
    if (!hn) { puts("Отменять нечего!"); return 0; }
    hn--;
    Move* m = &hist[hn];
    memcpy(en, m->en, sizeof en);
    memcpy(my, m->my, sizeof my);
    shot = m->shot; ph = m->ph; pm = m->pm; om = m->om;
    for (int i = 0; i < 10; i++) ms[i].hit = m->hits[i];
    pcol(14, "Ход отменён.\n");
    return 1;
}

/* команда отката: u/U, н/Н (CP1251 или UTF-8), пробелы игнорируются */
int is_undo(const char* s) {
    while (*s == ' ' || *s == '\t') s++;
    if (!*s) return 0;
    int len = (int)strlen(s);
    while (len > 0 && (s[len - 1] == ' ' || s[len - 1] == '\t')) len--;
    if (len != 1 && len != 2) return 0;
    char c = s[0];
    if (c == 'u' || c == 'U') return 1;
    unsigned char b = (unsigned char)c;
    if (len == 1 && (b == 0xED || b == 0xCD)) return 1;   /* н или Н в CP1251 */
    if (len == 2 && s[0] == (char)0xD0 &&
        (s[1] == (char)0xBD || s[1] == (char)0x9D)) return 1; /* н или Н в UTF-8 */
    return 0;
}

/* прототипы */
int col_index(char cl);
int read_line(char* buf, int n);
int parse_int(const char* s, int* v);
int parse_cell(const char* s, int* r, int* c);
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
void en_check(int r, int c);
Ship* find_my_ship(int r, int c);
int you(void);
int opp_move(void);
void setup(void);
void game(void);

/* линия границы - серым цветом */
void bord(void) {
    HANDLE h = GetStdHandle(STD_OUTPUT_HANDLE);
    SetConsoleTextAttribute(h, 8);
    printf("%s", BORD);
    SetConsoleTextAttribute(h, 7);
}

/* ---------- безопасный ввод с ограничениями ---------- */

/* читает строку не длиннее n-1 символа; лишнее отбрасывается */
int read_line(char* buf, int n) {
    if (!fgets(buf, n, stdin)) return 0;
    if (!strchr(buf, '\n')) {                    /* строка длиннее буфера */
        int ch;
        while ((ch = getchar()) != '\n' && ch != EOF);
    }
    buf[strcspn(buf, "\n")] = '\0';
    return 1;
}

/* целое число из строки целиком: без мусора до и после */
int parse_int(const char* s, int* v) {
    while (*s == ' ' || *s == '\t') s++;
    if (!*s) return 0;
    char* end;
    long x = strtol(s, &end, 10);
    if (end == s) return 0;
    while (*end == ' ' || *end == '\t') end++;
    if (*end != '\0') return 0;
    *v = (int)x;
    return 1;
}

/* координата вида "Б2" (пробелы допускаются): строка 1..N, колонка А..К */
int parse_cell(const char* s, int* r, int* c) {
    while (*s == ' ' || *s == '\t') s++;
    if (!*s) return 0;
    int cc = col_index(*s);
    if (cc < 0) return 0;
    char* end;
    long rw = strtol(s + 1, &end, 10);
    if (end == s + 1) return 0;
    while (*end == ' ' || *end == '\t') end++;
    if (*end != '\0') return 0;
    if (rw < 1 || rw > N) return 0;
    *r = (int)rw - 1; *c = cc;
    return 1;
}

/* "й" или "q" (можно с пробелами) */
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

/* ---------- конец блока ввода ---------- */

void clr(int b[N][N]) { for (int r = 0; r < N; r++) for (int c = 0; c < N; c++) b[r][c] = 0; }

/* буква колонки -> номер 0..9. Понимает латиницу и кириллицу (CP1251).
   Буква Й в поле не используется, поэтому её пропускаем */
int col_index(char cl) {
    unsigned char u = (unsigned char)cl;
    if (u >= 'A' && u <= 'J') return u - 'A';            /* латиница большие */
    if (u >= 'a' && u <= 'j') return u - 'a';            /* латиница строчные */
    if (u >= 0xC0 && u <= 0xCA) {                        /* кириллица А..К */
        if (u == 0xC9) return -1;                        /* Й - не колонка */
        return u - 0xC0 - (u > 0xC9 ? 1 : 0);            /* после И сдвиг на 1 */
    }
    if (u >= 0xE0 && u <= 0xEA) {                        /* кириллица а..к */
        if (u == 0xE9) return -1;
        return u - 0xE0 - (u > 0xE9 ? 1 : 0);
    }
    return -1;
}

int can(int b[N][N], int r, int c, int L, int hz) {
    for (int i = 0; i < L; i++) {
        int rr = r + (hz ? 0 : i), cc = c + (hz ? i : 0);
        if (rr < 0 || rr >= N || cc < 0 || cc >= N || b[rr][cc]) return 0;
        for (int dr = -1; dr < 2; dr++) for (int dc = -1; dc < 2; dc++) {
            int nr = rr + dr, nc = cc + dc;
            if (nr >= 0 && nr < N && nc >= 0 && nc < N && b[nr][nc] == 1) return 0;
        }
    }
    return 1;
}

void put(int b[N][N], Ship s[], int* cnt, int r, int c, int L, int hz) {
    for (int i = 0; i < L; i++) {
        int rr = r + (hz ? 0 : i), cc = c + (hz ? i : 0);
        b[rr][cc] = 1; s[*cnt].x[i][0] = rr; s[*cnt].x[i][1] = cc;
    }
    s[*cnt].len = L; s[*cnt].hit = 0; (*cnt)++;
}

void rnd(int b[N][N], Ship s[], int* cnt) {
    clr(b); *cnt = 0;
    for (int k = 0; k < 10; k++)
        while (*cnt == k) {
            int r = rand() % N, c = rand() % N, hz = rand() % 2;
            if (can(b, r, c, fl[k], hz)) put(b, s, cnt, r, c, fl[k], hz);
        }
}

/* печать одного символа заданным цветом, после - возврат к белому */
void pc(int col, char c) {
    HANDLE h = GetStdHandle(STD_OUTPUT_HANDLE);
    SetConsoleTextAttribute(h, col);
    printf("%c ", c);
    SetConsoleTextAttribute(h, 7);
}

/* печать строки цветом (для сообщений о победе/поражении) */
void pcol(int col, const char* s) {
    HANDLE h = GetStdHandle(STD_OUTPUT_HANDLE);
    SetConsoleTextAttribute(h, col);
    printf("%s", s);
    SetConsoleTextAttribute(h, 7);
}

void show(void) {
    system("cls");
    printf("%8sМОИ ВЫСТРЕЛЫ%15sМОИ КОРАБЛИ\n", "", "");
    printf("   "); bord(); printf("     "); bord(); putchar('\n');
    printf("   |%s |     |%s |\n", COLS, COLS);
    printf("   "); bord(); printf("     "); bord(); putchar('\n');
    for (int r = 0; r < N; r++) {
        printf("%2d |", r + 1);
        for (int c = 0; c < N; c++) {
            switch (en[r][c]) {          /* левое поле: ваши выстрелы */
            case 0: pc(8, '.'); break;   /* серый   - не стреляли */
            case 1: pc(9, 'o'); break;   /* голубой - промах */
            case 2: pc(12, 'X'); break;  /* красный - попадание (ранен) */
            case 3: pc(14, '#'); break;  /* жёлтый  - потоплен */
            }
        }
        printf("| %2d |", r + 1);
        for (int c = 0; c < N; c++) {
            switch (my[r][c]) {          /* правое поле: ваши корабли */
            case 0: pc(8, '.'); break;   /* серый   - пусто */
            case 1: pc(10, '#'); break;  /* зелёный - ваш корабль */
            case 2: pc(9, 'o'); break;   /* голубой - противник промахнулся */
            case 3: pc(12, 'X'); break;  /* красный - ранен ваш корабль */
            case 4: pc(14, 'X'); break;  /* жёлтый  - ваш корабль потоплен */
            }
        }
        printf("|\n");
    }
    printf("   "); bord(); printf("     "); bord(); putchar('\n');
    printf("Мои выстрелы: %d (попаданий %d, промахов %d). В меня попали: %d\n", shot, ph, pm, om);
    puts("Легенда: . - не стреляли, o - промах, X - попадание (красный), потопленный - жёлтый");
    puts("[u/н] - отменить ход | [й/q] - сдаться");
    fflush(stdout);
}

void show_score(void) {
    printf("\n=== СЧЁТ: победы %d : %d поражения ===\n", wins, losses);
}

void rules(void) {
    puts("\n================= ПРАВИЛА И КЛАВИШИ =================");
    puts("Игроки по очереди стреляют по полю противника.");
    puts("Перед партией вы выбираете, кто стреляет первым.");
    puts("Флот каждого: 1 корабль 4 палубы, 2 корабля 3 палубы,");
    puts("3 корабля 2 палубы, 4 корабля 1 палуба.");
    puts("Корабли не касаются друг друга даже углами.");
    puts("Координаты вводятся как колонка + строка, например Б2.");
    puts("Поле ограничено: строки 1-10, колонки А-К (или A-K латиницей).");
    puts("Можно вводить и русские, и латинские буквы (Б2 или B2).");
    puts("");
    puts("--- ВВОД И КЛАВИШИ ---");
    puts("x / х  - попадание (ваш выстрел по противнику).");
    puts("0 / o / о  - промах (ваш выстрел).");
    puts("u / н  - ОТМЕНА:");
    puts("  вместо координаты - откат последнего хода");
    puts("  (можно вводить несколько раз подряд);");
    puts("  на вопросе «Результат» - отменить выбор клетки");
    puts("  и ввести координату заново.");
    puts("й / q  - сдаться (засчитывается поражение).");
    puts("В расстановке кораблей u - убрать последний корабль.");
    puts("");
    puts("--- КАК ИГРАЕТ ПРОГРАММА ---");
    puts("Вы сами честно отмечаете результат своего выстрела (x/0).");
    puts("Программа сама определяет: ранил (корабль подбит");
    puts("не до конца) или убил (корабль потоплен целиком).");
    puts("Для выстрелов противника вы называете координаты -");
    puts("попадания в ваши корабли программа видит сама:");
    puts("отмечает «ранен»/«убит» и перекрашивает палубы.");
    puts("");
    puts("--- ЦВЕТОВАЯ ЛЕГЕНДА ---");
    puts(". - серый, не стреляли / пусто");
    puts("o - голубой, промах");
    puts("X - красный, попадание (ранен)");
    puts("# - жёлтый, потопленный корабль");
    puts("");
    puts("Победа - потопить все 20 палуб противника.");
    puts("Поражение - когда в вас попали 20 раз.");
    puts("======================================================");
    printf("Нажмите Enter, чтобы вернуться в меню... ");
    while (getchar() != '\n');
}

/* ручная отметка результата: 1 - попадание, 0 - промах, -1 - отмена */
int mark(void) {
    char buf[8];
    while (1) {
        printf("Результат: x - попадание, 0 - промах, u - отменить клетку: ");
        if (!read_line(buf, sizeof buf)) return 0;
        if (is_undo(buf)) return -1;
        if (buf[0] && buf[1] == '\0') {
            char a = (char)tolower((unsigned char)buf[0]);
            if (a == 'x' || (unsigned char)buf[0] == 0xF5 || (unsigned char)buf[0] == 0xD5) return 1; /* x/х/Х */
            if (a == '0' || a == 'o' || (unsigned char)buf[0] == 0xEE || (unsigned char)buf[0] == 0xCE) return 0; /* 0/o/о/О */
        }
        puts("Введите ровно один символ: x или 0!");
    }
}

/* анализ поля противника после попадания: ранил или убил.
   Соседние по стороне X - это один корабль (корабли не касаются).
   Если у группы есть непрострелянный сосед - ранил.
   Если группа прямая и закрыта со всех сторон - убил. */
void en_check(int r, int c) {
    static const int dr4[4] = { -1, 1, 0, 0 }, dc4[4] = { 0, 0, -1, 1 };
    int comp[HP][2], n = 0;
    int st[HP][2], top = 0;
    int vis[N][N] = { 0 };

    st[top][0] = r; st[top][1] = c; vis[r][c] = 1; top++;
    while (top) {
        top--;
        int rr = st[top][0], cc = st[top][1];
        comp[n][0] = rr; comp[n][1] = cc; n++;
        for (int d = 0; d < 4; d++) {
            int nr = rr + dr4[d], nc = cc + dc4[d];
            if (nr >= 0 && nr < N && nc >= 0 && nc < N && en[nr][nc] == 2 && !vis[nr][nc]) {
                vis[nr][nc] = 1; st[top][0] = nr; st[top][1] = nc; top++;
            }
        }
    }

    /* попадания должны лежать в одну линию (ряд или колонку) */
    int straight = 1;
    for (int i = 1; i < n; i++)
        if (comp[i][0] != comp[0][0] && comp[i][1] != comp[0][1]) { straight = 0; break; }

    /* есть ли непрострелянные соседи у группы */
    int open = 0;
    for (int i = 0; i < n && !open; i++)
        for (int d = 0; d < 4; d++) {
            int nr = comp[i][0] + dr4[d], nc = comp[i][1] + dc4[d];
            if (nr >= 0 && nr < N && nc >= 0 && nc < N && en[nr][nc] == 0) { open = 1; break; }
        }

    if (n > 4) { pcol(14, "Похоже, отметки неверны: попадания длиннее 4 палуб!\n"); return; }
    if (!straight) { pcol(14, "Похоже, отметки неверны: попадания под углом!\n"); return; }
    if (open) {
        pcol(12, "Попадание! Ранил!\n");
    }
    else {
        for (int i = 0; i < n; i++) en[comp[i][0]][comp[i][1]] = 3;   /* палубы перекрашены в жёлтый */
        pcol(14, "Попадание! Убил!\n");
    }
}

/* поиск вашего корабля по клетке */
Ship* find_my_ship(int r, int c) {
    for (int i = 0; i < mc; i++)
        for (int j = 0; j < ms[i].len; j++)
            if (ms[i].x[j][0] == r && ms[i].x[j][1] == c) return &ms[i];
    return NULL;
}

int you(void) {
    puts("--- Ваш ход ---");
    char buf[32];
    while (1) {
        printf("Выстрел (Пример: Б2), u - отменить ход, й - сдаться: ");
        if (!read_line(buf, sizeof buf)) return -1;
        if (surrender(buf)) return -1;
        if (is_undo(buf)) { undo_move(); show(); continue; }
        int r, c;
        if (!parse_cell(buf, &r, &c)) { puts("Ошибка: колонка А-К, строка 1-10 (пример: Б2)!"); continue; }
        if (en[r][c] != 0) { puts("Сюда уже стреляли!"); continue; }

        int res = mark();
        if (res == -1) continue;    /* клетка выбрана случайно - вводим заново */

        save_move();                /* снимок до применения хода */
        shot++;
        en[r][c] = res ? 2 : 1;     /* 2 = X (попадание), 1 = o (промах) */
        if (res) ph++;
        show();
        if (res) en_check(r, c);    /* ранил или убил */
        else pcol(9, "Мимо!\n");
        if (ph == HP) return 1;     /* флот противника потоплен */
        if (res == 0) return 0;     /* промах - ход противника */
    }
}

/* ход противника по вашему полю. Программа знает ваши корабли и сама
   определяет результат: мимо, ранил или убил.
   возвращает 1 - ваш флот потоплен (поражение), 0 - противник промахнулся */
int opp_move(void) {
    puts("--- Ход противника: называйте его выстрелы ---");
    char buf[32];
    while (1) {
        printf("Куда стрелял противник (Пример: Б2), u - отменить ход: ");
        if (!read_line(buf, sizeof buf)) continue;
        if (is_undo(buf)) { undo_move(); show(); continue; }
        int r, c;
        if (!parse_cell(buf, &r, &c)) { puts("Ошибка: колонка А-К, строка 1-10 (пример: Б2)!"); continue; }
        if (my[r][c] > 1) { puts("Этот выстрел уже отмечен!"); continue; }

        Ship* sp = find_my_ship(r, c);

        save_move();                /* снимок до применения хода */
        if (sp) {
            om++; sp->hit++;
            if (sp->hit == sp->len) {
                pcol(12, "Попадание! Убил ваш корабль!\n");
                for (int j = 0; j < sp->len; j++)          /* весь корабль - жёлтый крест */
                    my[sp->x[j][0]][sp->x[j][1]] = 4;
            }
            else {
                pcol(12, "Попадание! Ранил!\n");
                my[r][c] = 3;
            }
        }
        else {
            pcol(9, "Мимо!\n");
            my[r][c] = 2;           /* o - противник промахнулся */
        }
        show();
        if (om == HP) return 1;     /* все 20 ваших палуб поражены */
        if (sp == NULL) return 0;   /* противник промахнулся - снова ваш ход */
    }
}

void setup(void) {
    printf("1 - расставить самому, 2 - случайно: ");
    int t = 0;
    {
        char buf[8];
        if (read_line(buf, sizeof buf) && parse_int(buf, &t) && t == 1) {
            clr(my); mc = 0;
            puts("Формат: колонка строка h/v (пример: б 5 h), u - отменить");
            char buf[64];
            while (mc < 10) {
                HANDLE h = GetStdHandle(STD_OUTPUT_HANDLE);
                /* поле в рамке */
                printf("    "); bord(); putchar('\n');
                printf("    |%s |\n", COLS);
                printf("    "); bord(); putchar('\n');
                for (int i = 0; i < N; i++) {
                    printf("%2d |", i + 1);
                    for (int j = 0; j < N; j++) {
                        if (my[i][j]) pc(10, '#');
                        else { SetConsoleTextAttribute(h, 8); putchar('.'); putchar(' '); SetConsoleTextAttribute(h, 7); }
                    }
                    printf("|\n");
                }
                printf("    "); bord(); putchar('\n');
                SetConsoleTextAttribute(h, 7);
                printf("%d палуб, стоит %d/10: ", fl[mc], mc);
                if (!read_line(buf, sizeof buf)) continue;

                /* ограничение: не более трёх коротких полей (колонка, строка, ориентация) */
                char t1[8], t2[8], t3[8];
                int k = sscanf(buf, "%7s %7s %7s", t1, t2, t3);
                if (k >= 1 && t1[1] == '\0' &&
                    (t1[0] == 'u' || t1[0] == 'U' ||
                        (unsigned char)t1[0] == 0xE3 || (unsigned char)t1[0] == 0xC3)) {
                    if (mc) {
                        mc--;
                        for (int j = 0; j < ms[mc].len; j++) my[ms[mc].x[j][0]][ms[mc].x[j][1]] = 0;
                    }
                    else puts("Нечего удалять!");
                    continue;
                }
                if (k != 3 || t1[1] != '\0' || t3[1] != '\0') { puts("Ошибка: формат б 5 h!"); continue; }
                int rw;
                if (!parse_int(t2, &rw)) { puts("Ошибка: строка - число 1-10!"); continue; }

                int r = rw - 1, c = col_index(t1[0]), hz;
                /* ориентация: h/v латиницей, в/г кириллицей (в = горизонталь, г = вертикаль) */
                char o = t3[0];
                if (o == 'h' || o == 'v') hz = (o == 'h');
                else if ((unsigned char)o == 0xE2 || (unsigned char)o == 0xC2) hz = 1;      /* в */
                else if ((unsigned char)o == 0xE3 || (unsigned char)o == 0xC3) hz = 0;      /* г */
                else hz = -1;
                if (r < 0 || r >= N || c < 0 || c >= N || hz < 0) { puts("Ошибка: колонка А-К, строка 1-10, h или v!"); continue; }
                if (!can(my, r, c, fl[mc], hz)) { puts("Нельзя: выйдет за поле или коснётся другого!"); continue; }
                put(my, ms, &mc, r, c, fl[mc], hz);
            }
            SetConsoleTextAttribute(GetStdHandle(STD_OUTPUT_HANDLE), 7);
            puts("Все корабли расставлены!\n");
            return;
        }
    }
    rnd(my, ms, &mc);
}

void game(void) {
    ph = pm = shot = om = 0;
    clr(my); clr(en);
    mc = 0;
    hn = 0;                     /* история ходов очищается на новую партию */

    setup();

    /* выбор, кто ходит первым */
    int first = 0;
    char buf[8];
    while (first != 1 && first != 2) {
        printf("Кто стреляет первым? 1 - вы, 2 - противник: ");
        if (!read_line(buf, sizeof buf) || !parse_int(buf, &first) || (first != 1 && first != 2)) {
            first = 0;
            puts("Ошибка ввода! Введите 1 или 2.");
        }
    }
    int opp_started = (first == 2);

    puts("\nВы стреляете по полю противника и сами отмечаете результат (x/0).");
    puts("Программа скажет: ранил или убил. Ваши корабли она отслеживает сама.");
    puts("Отмена последнего хода: u или н (можно несколько раз подряд).");
    puts("Победа - 20 попаданий в противника. Поражение - 20 попаданий в вас. й - сдаться.\n");
    show();

    while (1) {
        if (opp_started) {          /* противник стреляет первым */
            opp_started = 0;
            if (opp_move()) {
                pcol(12, "\nПоражение! Ваш флот потоплен.\n");
                losses++;
                break;
            }
            continue;               /* противник промахнулся - снова ваш ход */
        }

        int res = you();
        if (res == 1) {
            pcol(10, "\nПобеда! Флот противника потоплен.\n");
            wins++;
            break;
        }
        if (res == -1) {
            pcol(14, "\nПартия сдана. Засчитано поражение.\n");
            losses++;
            break;
        }
        /* ваш промах - ход противника */
        puts("Ход противника... Нажмите Enter, когда он выстрелит.");
        while (getchar() != '\n');
        if (opp_move()) {
            pcol(12, "\nПоражение! Ваш флот потоплен.\n");
            losses++;
            break;
        }
    }

    show();
    show_score();
}

int main(void) {
    SetConsoleOutputCP(1251); SetConsoleCP(1251);
    srand((unsigned)time(NULL));

    char buf[8];
    while (1) {
        system("cls");
        puts("========================================");
        puts("           МОРСКОЙ БОЙ");
        puts("========================================");
        printf("  СЧЁТ: победы %d : поражения %d\n", wins, losses);
        puts("----------------------------------------");
        puts("  1 - Начать игру");
        puts("  2 - Правила");
        puts("  3 - Выход");
        puts("========================================");
        printf("Ваш выбор: ");

        int t = 0;
        if (!read_line(buf, sizeof buf) || !parse_int(buf, &t) || (t != 1 && t != 2 && t != 3)) {
            puts("Ошибка ввода! Введите 1, 2 или 3.");
            continue;
        }

        if (t == 1) {
            game();   /* после партии возвращаемся в меню */
        }
        else if (t == 2) {
            rules();
        }
        else {
            show_score();
            puts("Спасибо за игру!");
            break;
        }
    }
    return 0;
}
