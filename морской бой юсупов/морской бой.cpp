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

/* --- Чтение
