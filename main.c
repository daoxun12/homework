/*
 * 极速狂飙 - C 语言控制台赛车游戏
 * ------------------------------------------------------------
 * 纯 C + Windows Console API 实现，不依赖任何第三方库。
 * 玩法：方向键 / A D 控制左右，W / 上箭头加速，S / 下箭头刹车，
 *       空格加速冲刺；躲避前方车辆，撞车会损失一条生命。
 *
 * 编译：gcc -O2 -std=c99 -Wall -o racing.exe main.c
 */

#include <windows.h>
#include <stdio.h>
#include <stdlib.h>
#include <time.h>

/* ---------- 屏幕与赛道参数 ---------- */
#define SCREEN_W 90
#define SCREEN_H 30
#define ROAD_L   20
#define ROAD_R   69
#define LANES    5
#define LANE_W   ((ROAD_R - ROAD_L + 1) / LANES)
#define PLAYER_Y (SCREEN_H - 6)
#define MAX_CARS 16
#define FRAME_MS 50

/* ---------- 颜色属性（Windows 控制台） ---------- */
#define ATTR_GRASS   ((WORD)(BACKGROUND_GREEN))
#define ATTR_GRASS2  ((WORD)(BACKGROUND_GREEN | BACKGROUND_BLUE))
#define ATTR_ROAD    ((WORD)(BACKGROUND_BLUE))
#define ATTR_EDGE    ((WORD)(BACKGROUND_RED | BACKGROUND_GREEN | BACKGROUND_INTENSITY))
#define ATTR_LINE    ((WORD)(FOREGROUND_INTENSITY | BACKGROUND_BLUE))
#define ATTR_CAR     ((WORD)(BACKGROUND_RED | BACKGROUND_INTENSITY))
#define ATTR_CAR_DIM ((WORD)(BACKGROUND_RED))
#define ATTR_TRUCK   ((WORD)(BACKGROUND_GREEN | BACKGROUND_BLUE | BACKGROUND_INTENSITY))
#define ATTR_TAXI    ((WORD)(BACKGROUND_RED | BACKGROUND_GREEN))
#define ATTR_TEXT    ((WORD)(FOREGROUND_RED | FOREGROUND_GREEN | FOREGROUND_BLUE | FOREGROUND_INTENSITY))
#define ATTR_WARN    ((WORD)(FOREGROUND_RED | FOREGROUND_INTENSITY | BACKGROUND_BLUE))

typedef struct {
    float x, y;      /* 屏幕坐标 */
    float speed;     /* 自身速度 */
    int   type;      /* 0=小汽车 1=卡车 2=出租车 */
    int   active;
} Car;

static CHAR_INFO *screenBuf;
static HANDLE hOut;
static Car cars[MAX_CARS];
static int  lives, best, state;   /* 0=开始界面 1=游戏中 2=结束界面 */
static int  invuln;               /* 无敌帧计数 */
static float scroll, distance, playerX, speed;
static int  spawnTimer;

/* ---------- 工具函数 ---------- */
static void put(int x, int y, char c, WORD attr)
{
    if (x < 0 || x >= SCREEN_W || y < 0 || y >= SCREEN_H) return;
    screenBuf[y * SCREEN_W + x].Char.AsciiChar = c;
    screenBuf[y * SCREEN_W + x].Attributes = attr;
}

static void fill(int x0, int y0, int x1, int y1, char c, WORD attr)
{
    int x, y;
    for (y = y0; y <= y1; y++)
        for (x = x0; x <= x1; x++)
            put(x, y, c, attr);
}

static void text(int x, int y, const char *s, WORD attr)
{
    while (*s) put(x++, y, *s++, attr);
}

static void drawNumber(int x, int y, int value, WORD attr)
{
    char buf[32];
    sprintf(buf, "%d", value);
    text(x, y, buf, attr);
}

static int keyHeld(int vk)
{
    return (GetAsyncKeyState(vk) & 0x8000) ? 1 : 0;
}

static int keyPressed(int vk)
{
    static unsigned char prev[256];
    int idx = vk & 0xFF;
    int now = keyHeld(vk);
    int hit = now && !prev[idx];
    prev[idx] = (unsigned char)now;
    return hit;
}

static void resetGame(void)
{
    int i;
    lives = 3;
    invuln = 0;
    scroll = 0;
    distance = 0;
    playerX = ROAD_L + LANE_W * 2 + LANE_W / 2;
    speed = 35;
    spawnTimer = 0;
    for (i = 0; i < MAX_CARS; i++) cars[i].active = 0;
}

/* ---------- 绘制 ---------- */
static void drawScene(void)
{
    int x, y, i, s = (int)scroll;
    char buf[80];

    for (y = 0; y < SCREEN_H; y++) {
        /* 草地（交替深浅，制造滚动感） */
        for (x = 0; x < ROAD_L; x++)
            put(x, y, ((y + s / 2) % 6 < 3) ? ' ' : '.',
                ((y + s / 2) % 6 < 3) ? ATTR_GRASS : ATTR_GRASS2);
        for (x = ROAD_R + 1; x < SCREEN_W; x++)
            put(x, y, ((y + s / 2) % 6 < 3) ? ' ' : '.',
                ((y + s / 2) % 6 < 3) ? ATTR_GRASS : ATTR_GRASS2);

        /* 路面 */
        fill(ROAD_L, y, ROAD_R, y, ' ', ATTR_ROAD);

        /* 路肩与车道虚线 */
        put(ROAD_L - 1, y, '|', ATTR_EDGE);
        put(ROAD_R + 1, y, '|', ATTR_EDGE);
        for (i = 1; i < LANES; i++)
            if ((y + s) % 10 < 5)
                put(ROAD_L + i * LANE_W, y, '|', ATTR_LINE);
    }

    /* 对手车辆 */
    for (i = 0; i < MAX_CARS; i++) {
        Car *c = &cars[i];
        int cx = (int)(c->x + 0.5f), cy = (int)(c->y + 0.5f);
        WORD col = (c->type == 1) ? ATTR_TRUCK : (c->type == 2 ? ATTR_TAXI : ATTR_CAR);
        int half = (c->type == 1) ? 2 : 1;
        if (!c->active) continue;
        if (cy < -2 || cy > SCREEN_H + 2) continue;
        fill(cx - half, cy - 1, cx + half, cy + 1, ' ', col);
        put(cx, cy, ' ', ATTR_CAR_DIM);
    }

    /* 玩家车辆（闪烁表示无敌） */
    if (invuln <= 0 || (invuln / 3) % 2 == 0) {
        int px = (int)(playerX + 0.5f);
        fill(px - 1, PLAYER_Y - 1, px + 1, PLAYER_Y + 1, ' ', ATTR_CAR);
        put(px, PLAYER_Y, ' ', ATTR_CAR_DIM);
        put(px - 1, PLAYER_Y + 1, ' ', ATTR_CAR_DIM);
        put(px + 1, PLAYER_Y + 1, ' ', ATTR_CAR_DIM);
    }

    /* 顶部信息栏 */
    fill(0, 0, SCREEN_W - 1, 2, ' ', ATTR_TEXT);
    text(2, 1, "SPEED:", ATTR_TEXT);
    drawNumber(9, 1, (int)speed, ATTR_TEXT);
    text(15, 1, "km/h   DIST:", ATTR_TEXT);
    drawNumber(28, 1, (int)distance, ATTR_TEXT);
    text(37, 1, "m   LIVES:", ATTR_TEXT);
    for (i = 0; i < 3; i++)
        put(48 + i, 1, i < lives ? '#' : '-', i < lives ? ATTR_WARN : ATTR_LINE);
    text(55, 1, "  BEST:", ATTR_TEXT);
    drawNumber(63, 1, best, ATTR_TEXT);
    text(70, 1, "m", ATTR_TEXT);
    if (speed > 100) text(76, 1, "BOOST!", ATTR_WARN);

    /* 底部操作提示 */
    fill(0, SCREEN_H - 1, SCREEN_W - 1, SCREEN_H - 1, ' ', ATTR_TEXT);
    text(2, SCREEN_H - 1, "A/D or <- -> : steer    W/UP : accelerate    S/DOWN : brake    SPACE : boost    Q : quit", ATTR_TEXT);

    if (state == 0) {
        fill(10, 10, 79, 20, ' ', ATTR_TEXT);
        text(24, 12, "H I G H W A Y   R A C E R", ATTR_WARN);
        text(24, 15, "Avoid traffic. Drive as far as you can!", ATTR_TEXT);
        text(28, 17, "Press SPACE or ENTER to start", ATTR_WARN);
    } else if (state == 2) {
        fill(15, 10, 74, 19, ' ', ATTR_TEXT);
        text(38, 12, "G A M E   O V E R", ATTR_WARN);
        sprintf(buf, "Final distance: %d m", (int)distance);
        text(33, 14, buf, ATTR_TEXT);
        text(30, 16, "Press R to restart   |   Q to quit", ATTR_WARN);
    }

    WriteConsoleOutput(hOut, screenBuf, (COORD){SCREEN_W, SCREEN_H},
                       (COORD){0, 0}, &(SMALL_RECT){0, 0, SCREEN_W - 1, SCREEN_H - 1});
}

/* ---------- 游戏逻辑 ---------- */
static void update(float dt)
{
    int i, spawned = 0;
    float interval;

    if (keyHeld('A') || keyHeld(VK_LEFT))  playerX -= 22 * dt;
    if (keyHeld('D') || keyHeld(VK_RIGHT)) playerX += 22 * dt;
    if (playerX < ROAD_L + 1) playerX = ROAD_L + 1;
    if (playerX > ROAD_R - 1) playerX = ROAD_R - 1;

    if (keyHeld('W') || keyHeld(VK_UP))          speed += 55 * dt;
    else if (keyHeld('S') || keyHeld(VK_DOWN))   speed -= 85 * dt;
    else if (keyHeld(VK_SPACE))                  speed += 95 * dt;
    else                                         speed -= 10 * dt;

    if (!keyHeld(VK_SPACE) && speed > 100) speed -= 45 * dt;
    if (speed < 0)   speed = 0;
    if (speed > 140) speed = 140;

    scroll   += speed * dt * 1.2f;
    distance += speed * dt * 0.12f;
    if ((int)distance > best) best = (int)distance;
    if (invuln > 0) invuln--;

    /* 生成车辆：里程越长越密集 */
    if (--spawnTimer <= 0) {
        for (i = 0; i < MAX_CARS; i++) {
            if (!cars[i].active) {
                int lane = rand() % LANES;
                cars[i].x = ROAD_L + lane * LANE_W + LANE_W / 2;
                cars[i].y = -3;
                cars[i].speed = 25 + (float)(rand() % 45) + distance * 0.006f;
                cars[i].type = rand() % 10 < 2 ? 1 : (rand() % 10 < 3 ? 2 : 0);
                cars[i].active = 1;
                spawned = 1;
                break;
            }
        }
        interval = 28 - (int)(distance / 400);
        if (interval < 8) interval = 8;
        spawnTimer = interval + rand() % 8;
        (void)spawned;
    }

    /* 移动 + 碰撞检测 */
    for (i = 0; i < MAX_CARS; i++) {
        Car *c = &cars[i];
        if (!c->active) continue;
        c->y += (speed - c->speed) * dt * 0.55f;
        if (c->y > SCREEN_H + 3 || c->y < -8) {
            c->active = 0;
            continue;
        }
        if (invuln == 0 && c->y >= PLAYER_Y - 1.5f && c->y <= PLAYER_Y + 1.5f) {
            int half = c->type == 1 ? 3 : 2;
            if ((int)(c->x + 0.5f) >= (int)playerX - half + 1 &&
                (int)(c->x + 0.5f) <= (int)playerX + half - 1) {
                c->active = 0;
                lives--;
                speed *= 0.35f;
                invuln = 30;
                if (lives <= 0) {
                    state = 2;
                    return;
                }
            }
        }
    }
}

/* ---------- 入口 ---------- */
int main(void)
{
    CONSOLE_CURSOR_INFO cursorInfo;
    COORD bufSize = {SCREEN_W, SCREEN_H};
    SMALL_RECT winRect = {0, 0, SCREEN_W - 1, SCREEN_H - 1};
    int running = 1;

    srand((unsigned int)time(NULL));
    hOut = GetStdHandle(STD_OUTPUT_HANDLE);
    SetConsoleTitleA("Highway Racer - C Racing Game");
    SetConsoleScreenBufferSize(hOut, bufSize);
    SetConsoleWindowInfo(hOut, TRUE, &winRect);
    cursorInfo.dwSize = 1;
    cursorInfo.bVisible = FALSE;
    SetConsoleCursorInfo(hOut, &cursorInfo);

    screenBuf = (CHAR_INFO *)malloc(sizeof(CHAR_INFO) * SCREEN_W * SCREEN_H);
    if (!screenBuf) {
        fprintf(stderr, "Out of memory!\n");
        return 1;
    }

    best = 0;
    resetGame();
    state = 0;

    while (running) {
        if (keyHeld('Q')) break;

        if (state == 0) {
            if (keyPressed(VK_SPACE) || keyPressed(VK_RETURN)) {
                resetGame();
                state = 1;
            }
        } else if (state == 1) {
            update(0.05f);
        } else {
            if (keyPressed('R')) {
                resetGame();
                state = 1;
            }
        }

        drawScene();
        Sleep(FRAME_MS);
    }

    cursorInfo.bVisible = TRUE;
    SetConsoleCursorInfo(hOut, &cursorInfo);
    SetConsoleTextAttribute(hOut, FOREGROUND_RED | FOREGROUND_GREEN | FOREGROUND_BLUE);
    free(screenBuf);
    system("cls");
    printf("Thanks for playing! Best distance: %d m\n", best);
    return 0;
}
