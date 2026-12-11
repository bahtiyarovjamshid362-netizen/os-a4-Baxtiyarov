/*
 * Snake (ilon) o'yini - Operatsion tizimlar 4-topshiriq
 *
 * Ishlatilgan OT tushunchalari:
 *   - POSIX threads (pthread): kiritish oqimi + o'yin oqimi (main)
 *   - Mutex: umumiy holatni (yo'nalish, ilon, ball) himoyalash
 *   - Past darajali fayl tizimi chaqiruvlari: open(), read(), write(), close()
 *   - termios: terminalni "raw" rejimga o'tkazish
 *   - Signallar: SIGINT/SIGTERM ni ushlash va terminalni tiklash
 *   - nanosleep(): taymer (o'yin tezligi)
 */
#define _POSIX_C_SOURCE 200809L
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <fcntl.h>
#include <termios.h>
#include <pthread.h>
#include <signal.h>
#include <time.h>

#define W 40
#define H 20
#define MAXLEN (W * H)
#define SCORE_FILE "highscore.txt"

typedef struct { int x, y; } Pt;

/* ---- Umumiy holat (mutex bilan himoyalanadi) ---- */
static Pt snake[MAXLEN + 1];
static int len;
static int dir_x, dir_y;       /* hozirgi yo'nalish */
static int want_x, want_y;     /* foydalanuvchi so'ragan yo'nalish */
static Pt food;
static int score, high_score;
static int paused;
static int is_dead;            /* 1 = o'yin tugagan, R kutilmoqda */
static volatile sig_atomic_t running = 1;
static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;
static struct termios orig_term;

/* ---- Fayl tizimi: rekordni saqlash/o'qish ---- */
static int load_high(void) {
    char buf[32] = {0};
    int fd = open(SCORE_FILE, O_RDONLY);
    if (fd < 0) return 0;
    ssize_t n = read(fd, buf, sizeof(buf) - 1);
    close(fd);
    return n > 0 ? atoi(buf) : 0;
}

static void save_high(int v) {
    char buf[32];
    int n = snprintf(buf, sizeof(buf), "%d\n", v);
    int fd = open(SCORE_FILE, O_WRONLY | O_CREAT | O_TRUNC, 0644);
    if (fd < 0) return;
    if (write(fd, buf, n) < 0) { /* e'tiborsiz */ }
    close(fd);
}

/* ---- Terminal ---- */
static void term_restore(void) {
    tcsetattr(STDIN_FILENO, TCSANOW, &orig_term);
    const char *s = "\033[?25h\n";   /* kursorni ko'rsatish */
    if (write(STDOUT_FILENO, s, strlen(s)) < 0) { }
}

static void term_raw(void) {
    tcgetattr(STDIN_FILENO, &orig_term);
    struct termios t = orig_term;
    t.c_lflag &= ~(ICANON | ECHO);
    t.c_cc[VMIN] = 0;     /* read() bloklanmasin */
    t.c_cc[VTIME] = 1;    /* 0.1 s kutadi - oqim to'xtay olishi uchun */
    tcsetattr(STDIN_FILENO, TCSANOW, &t);
    const char *s = "\033[2J\033[?25l"; /* ekran tozalash, kursor yashirish */
    if (write(STDOUT_FILENO, s, strlen(s)) < 0) { }
}

static void on_signal(int sig) { (void)sig; running = 0; }

/* ---- O'yin mantig'i ---- */
static void place_food(void) {
    for (;;) {
        food.x = rand() % W;
        food.y = rand() % H;
        int ok = 1;
        for (int i = 0; i < len; i++)
            if (snake[i].x == food.x && snake[i].y == food.y) { ok = 0; break; }
        if (ok) return;
    }
}

static void reset_game(void) {
    len = 3;
    for (int i = 0; i < len; i++) { snake[i].x = W / 2 - i; snake[i].y = H / 2; }
    dir_x = want_x = 1; dir_y = want_y = 0;
    score = 0; paused = 0; is_dead = 0;
    place_food();
}

static void render(int game_over) {
    static char buf[(W + 4) * (H + 6) + 256];
    char grid[H][W];
    memset(grid, ' ', sizeof(grid));
    grid[food.y][food.x] = '*';
    for (int i = len - 1; i >= 0; i--)
        grid[snake[i].y][snake[i].x] = (i == 0) ? '@' : 'o';

    int p = 0;
    p += snprintf(buf + p, sizeof(buf) - p, "\033[H Ball: %d   Rekord: %d   %s\n",
                  score, high_score, paused ? "[PAUZA]" : "       ");
    p += snprintf(buf + p, sizeof(buf) - p, "+");
    for (int x = 0; x < W; x++) buf[p++] = '-';
    p += snprintf(buf + p, sizeof(buf) - p, "+\n");
    for (int y = 0; y < H; y++) {
        buf[p++] = '|';
        memcpy(buf + p, grid[y], W); p += W;
        p += snprintf(buf + p, sizeof(buf) - p, "|\n");
    }
    p += snprintf(buf + p, sizeof(buf) - p, "+");
    for (int x = 0; x < W; x++) buf[p++] = '-';
    p += snprintf(buf + p, sizeof(buf) - p, "+\n");
    p += snprintf(buf + p, sizeof(buf) - p,
                  " WASD/strelkalar: yurish | P: pauza | R: qayta | Q: chiqish\n");
    if (game_over)
        p += snprintf(buf + p, sizeof(buf) - p,
                      "\n *** O'YIN TUGADI! R - qayta boshlash, Q - chiqish ***\n");
    if (write(STDOUT_FILENO, buf, p) < 0) { }
}

/* ---- Kiritish oqimi (thread) ---- */
static void *input_thread(void *arg) {
    (void)arg;
    while (running) {
        char c;
        ssize_t n = read(STDIN_FILENO, &c, 1);
        if (n <= 0) continue;

        int nx = 0, ny = 0, set = 0;
        if (c == '\033') {                       /* strelka tugmalari: ESC [ A/B/C/D */
            char seq[2];
            if (read(STDIN_FILENO, &seq[0], 1) == 1 && seq[0] == '[' &&
                read(STDIN_FILENO, &seq[1], 1) == 1) {
                set = 1;
                if      (seq[1] == 'A') { nx = 0;  ny = -1; }
                else if (seq[1] == 'B') { nx = 0;  ny = 1;  }
                else if (seq[1] == 'C') { nx = 1;  ny = 0;  }
                else if (seq[1] == 'D') { nx = -1; ny = 0;  }
                else set = 0;
            }
        } else if (c == 'w' || c == 'W') { nx = 0;  ny = -1; set = 1; }
        else if (c == 's' || c == 'S')   { nx = 0;  ny = 1;  set = 1; }
        else if (c == 'a' || c == 'A')   { nx = -1; ny = 0;  set = 1; }
        else if (c == 'd' || c == 'D')   { nx = 1;  ny = 0;  set = 1; }

        pthread_mutex_lock(&lock);
        if (set && !(nx == -dir_x && ny == -dir_y)) { want_x = nx; want_y = ny; }
        if (c == 'p' || c == 'P') paused = !paused;
        if (c == 'q' || c == 'Q') running = 0;
        if (c == 'r' || c == 'R') { if (score > high_score) { high_score = score; save_high(high_score); } reset_game(); }
        pthread_mutex_unlock(&lock);
    }
    return NULL;
}

static void sleep_ms(int ms) {
    struct timespec ts = { ms / 1000, (long)(ms % 1000) * 1000000L };
    nanosleep(&ts, NULL);
}

int main(void) {
    srand((unsigned)time(NULL));
    if (!isatty(STDIN_FILENO)) { fprintf(stderr, "Terminalda ishga tushiring.\n"); return 1; }

    struct sigaction sa = {0};
    sa.sa_handler = on_signal;
    sigaction(SIGINT, &sa, NULL);
    sigaction(SIGTERM, &sa, NULL);

    high_score = load_high();
    reset_game();
    term_raw();

    pthread_t th;
    pthread_create(&th, NULL, input_thread, NULL);

    int game_over = 0;
    while (running) {
        pthread_mutex_lock(&lock);
        int delay = 150 - score * 4;
        if (delay < 60) delay = 60;

        game_over = 0;
        if (!paused) {
            /* o'yin tugagan bo'lsa (ilon o'zi bilan to'qnashgan) - kutamiz */
            dir_x = want_x; dir_y = want_y;
            Pt head = { snake[0].x + dir_x, snake[0].y + dir_y };
            int eat = (head.x == food.x && head.y == food.y);
            int limit = eat ? len : len - 1;     /* dum siljiydi, agar yemasa */
            int dead = (head.x < 0 || head.x >= W || head.y < 0 || head.y >= H);
            for (int i = 0; !dead && i < limit; i++)
                if (snake[i].x == head.x && snake[i].y == head.y) dead = 1;

            if (dead) {
                if (score > high_score) { high_score = score; save_high(high_score); }
                render(1);
                is_dead = 1;
                game_over = 1;
            } else {
                Pt tail = snake[len - 1];
                for (int i = len - 1; i > 0; i--) snake[i] = snake[i - 1];
                snake[0] = head;
                if (eat) {
                    snake[len++] = tail;
                    score++;
                    if (len < MAXLEN) place_food();
                }
                render(0);
            }
        } else {
            render(0);
        }
        pthread_mutex_unlock(&lock);

        if (game_over) {
            /* R bosilguncha kutamiz (input thread reset_game() chaqiradi) */
            for (;;) {
                sleep_ms(100);
                pthread_mutex_lock(&lock);
                int alive = !is_dead;
                pthread_mutex_unlock(&lock);
                if (alive || !running) break;
            }
            continue;
        }
        sleep_ms(delay);
    }

    pthread_join(th, NULL);
    term_restore();
    printf("Xayr! Yakuniy ball: %d, rekord: %d\n", score, high_score);
    return 0;
}
