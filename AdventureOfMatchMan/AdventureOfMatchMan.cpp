// --- prevent Windows min/max macro collisions (must be first) ---
#ifndef NOMINMAX
#define NOMINMAX
#endif

#include <graphics.h>
#include <conio.h>
#include <mmsystem.h>
#pragma comment(lib, "winmm.lib")

#include <vector>
#include <string>
#include <cmath>
#include <algorithm>
#include <ctime>
#include <cstdlib>

#include "EasyXPng.h"   // AlphaBlend PNG (links msimg32)
#include "Timer.h"      // your QPC timer

#ifdef min
#undef min
#endif
#ifdef max
#undef max
#endif

// ---------------- config ----------------
static const int   SCREEN_W = 800;
static const int   SCREEN_H = 600;
static const int   WORLD_W = 2200;
static const float PARALLAX = 0.5f;
static const int   FPS_MS = 16;    // ~60 FPS

// Player physics (balanced)
static const float P_SPEED = 4.0f;  // slower run
static const float P_JUMP_VY = 14.0f; // lower jump apex (~2 tiles)
static const float P_GRAVITY = 2.9f;  // snappier fall

inline std::wstring pj(const wchar_t* a, const wchar_t* b) { return std::wstring(a) + b; }

// ---------------- utils ----------------
struct AABB { float x, y, w, h; };
static inline bool overlap(const AABB& a, const AABB& b) {
    return !(a.x + a.w <= b.x || b.x + b.w <= a.x || a.y + a.h <= b.y || b.y + b.h <= a.y);
}

// ---------------- music ----------------
static void loopBGM(const wchar_t* p) {
    mciSendString(L"close bgm", 0, 0, 0);
    std::wstring s = L"open \"" + std::wstring(p) + L"\" type mpegvideo alias bgm"; mciSendString(s.c_str(), 0, 0, 0);
    mciSendString(L"play bgm repeat", 0, 0, 0);
}
static void oneShot(const wchar_t* p, const wchar_t* al) {
    std::wstring c = L"close " + std::wstring(al); mciSendString(c.c_str(), 0, 0, 0);
    std::wstring o = L"open \"" + std::wstring(p) + L"\" type mpegvideo alias " + std::wstring(al); mciSendString(o.c_str(), 0, 0, 0);
    std::wstring q = L"play " + std::wstring(al); mciSendString(q.c_str(), 0, 0, 0);
}

// ---------------- assets ----------------
struct Platform {
    IMAGE img{}; float x = 0, y = 0; int w = 0, h = 0;
    void load() { loadimage(&img, pj(L"MatchMan\\", L"land.png").c_str()); w = img.getwidth(); h = img.getheight(); }
    void draw(float camX) const { putimage(int(x - camX), int(y), (IMAGE*)&img); }
    AABB box() const { return { x,y,(float)w,(float)h }; }
};

struct Scene {
    IMAGE bg{};
    std::vector<Platform> pf;

    void loadBG(int idx = 0) {
        wchar_t f[32]; swprintf(f, 32, L"landscape%d.png", (idx % 9) + 1);
        loadimage(&bg, pj(L"MatchMan\\", f).c_str());
    }

    // Floating platforms—aligned & reachable (like your reference)
    void build() {
        pf.clear();
        Platform t; t.load();
        auto add = [&](float X, float Y) { Platform p = t; p.x = X; p.y = Y; pf.push_back(p); };

        const int TW = t.w;
        const float baseY = SCREEN_H * 0.70f;

        add(60, baseY);                    // start
        add(60 + TW * 2, baseY - 60);
        add(60 + TW * 4, baseY);
        add(60 + TW * 6, baseY - 30);            // long bar across
        add(60 + TW * 9, baseY - 30);
        add(60 + TW * 12, baseY - 30);
        add(60 + TW * 15, baseY - 80);           // higher step
        add(60 + TW * 17, baseY - 30);
        for (int i = 0; i < 6; i++) add(60 + TW * (19 + i), baseY - 10); // runway

        // small uppers
        add(60 + TW * 8, baseY - 130);
        add(60 + TW * 13, baseY - 130);
    }

    void draw(float camX) const {
        int bw = bg.getwidth(); int start = -int(camX * PARALLAX) % bw; if (start > 0) start -= bw;
        for (int x = start; x < SCREEN_W; x += bw) putimage(x, 0, (IMAGE*)&bg);
        for (auto& p : pf) p.draw(camX);
    }
};

struct Star {
    IMAGE img{}; float x = 0, y = 0; int w = 0, h = 0; bool taken = false; float phase = 0;
    void load() { loadimage(&img, pj(L"MatchMan\\", L"star.png").c_str()); w = img.getwidth(); h = img.getheight(); }
    void place(float X, float Y) { x = X; y = Y; taken = false; phase = 0; }
    void update() { phase += 0.05f; } // softer bounce
    void draw(float camX) const { if (taken) return; int sy = int(y + std::sin(phase) * 6.f); putimagePng(int(x - camX), sy, (IMAGE*)&img); }
    AABB box() const { return { x,y,(float)w,(float)h }; }
};

struct Bat {
    std::vector<IMAGE> frames; int anim = 0; float x = 0, y = 0, vx = 1.5f; int w = 0, h = 0; int L = 0, R = 0; // calmer speed
    void load() { frames.clear(); for (int i = 0; i < 5; i++) { wchar_t f[32]; swprintf(f, 32, L"bat%d.png", i); IMAGE im; loadimage(&im, pj(L"MatchMan\\", f).c_str()); frames.push_back(im); } w = frames[0].getwidth(); h = frames[0].getheight(); }
    void place(float X, float Y, int l, int r) { x = X; y = Y; L = l; R = r; }
    void update() { x += vx; if (x<L || x>R - w) vx = -vx; anim = (anim + 1) % frames.size(); }
    void draw(float camX) const { putimagePng(int(x - camX), int(y), (IMAGE*)&frames[anim]); }
    AABB box() const { return { x,y,(float)w,(float)h }; }
};

// ---------------- player ----------------
enum FacingState { STAND_L, STAND_R, RUN_L, RUN_R, JUMP_L, JUMP_R };

struct Player {
    // sprites
    IMAGE sprite{}, standR{}, standL{}, jumpR{}, jumpL{};
    std::vector<IMAGE> runRightFrames, runLeftFrames;

    // kinematics
    float x = 90.f, y = SCREEN_H * 0.70f, vx = P_SPEED, vy = 0.f, gravity = P_GRAVITY;
    int w = 0, h = 0, animIndex = 0, animTick = 0;
    FacingState state = STAND_R;

    void load() {
        loadimage(&standR, pj(L"MatchMan\\", L"standright.png").c_str());
        loadimage(&standL, pj(L"MatchMan\\", L"standleft.png").c_str());
        loadimage(&jumpR, pj(L"MatchMan\\", L"jumpright.png").c_str());
        loadimage(&jumpL, pj(L"MatchMan\\", L"jumpleft.png").c_str());
        sprite = standR; w = sprite.getwidth(); h = sprite.getheight();

        wchar_t f[32];
        for (int i = 0; i < 8; i++) { swprintf(f, 32, L"runright%d.png", i); IMAGE im; loadimage(&im, pj(L"MatchMan\\", f).c_str()); runRightFrames.push_back(im); }
        for (int i = 0; i < 8; i++) { swprintf(f, 32, L"runleft%d.png", i); IMAGE im; loadimage(&im, pj(L"MatchMan\\", f).c_str());  runLeftFrames.push_back(im); }
    }

    void draw(float camX) const { putimagePng(int(x - camX), int(y - h), (IMAGE*)&sprite); }
    AABB hitbox() const { return { x, y - (float)h, (float)w, (float)h }; }

    void idlePose() {
        if (state == RUN_L || state == STAND_L) { sprite = standL; state = STAND_L; }
        else { sprite = standR; state = STAND_R; }
    }
    void moveLeft() {
        x -= vx;
        if (state != RUN_L) { state = RUN_L; animIndex = 0; animTick = 0; }
        else if (++animTick % 2 == 0) { animIndex = (animIndex + 1) % runLeftFrames.size(); }
        sprite = runLeftFrames[animIndex];
    }
    void moveRight() {
        x += vx;
        if (state != RUN_R) { state = RUN_R; animIndex = 0; animTick = 0; }
        else if (++animTick % 2 == 0) { animIndex = (animIndex + 1) % runRightFrames.size(); }
        sprite = runRightFrames[animIndex];
    }
    void startJump() {
        if (state == JUMP_L || state == JUMP_R) return;
        vy = -P_JUMP_VY;
        if (state == RUN_L || state == STAND_L) { state = JUMP_L; sprite = jumpL; }
        else { state = JUMP_R; sprite = jumpR; }
    }

    // platform-only physics (top land)
    void applyPhysics(const std::vector<Platform>& pf) {
        bool onTop = false; float landY = 0;
        for (const auto& p : pf) {
            bool over = (x + w * 0.5f >= p.x && x + w * 0.5f <= p.x + p.w);
            if (over && std::fabs(y - p.y) <= 6.0f && vy >= 0) { onTop = true; landY = p.y; break; }
        }
        if (state == JUMP_L || state == JUMP_R || !onTop) {
            vy += gravity;
            if (vy > 15.0f) vy = 15.0f;  // clamp terminal fall
            y += vy;
            for (const auto& p : pf) {
                bool over = (x + w * 0.5f >= p.x && x + w * 0.5f <= p.x + p.w);
                if (over && y >= p.y && y - vy <= p.y) {
                    y = p.y; vy = 0; state = (state == JUMP_L) ? STAND_L : STAND_R; idlePose(); break;
                }
            }
        }

        if (x < 0) x = 0;
        if (x > WORLD_W - w) x = WORLD_W - w;
    }
};

// ---------------- game ----------------
int main() {
    initgraph(SCREEN_W, SCREEN_H);
    BeginBatchDraw();

    srand((unsigned)time(nullptr));
    Timer timer;

    Scene scene; scene.loadBG(0); scene.build();
    Player pl;  pl.load(); pl.y = scene.pf.front().y;  // spawn on first platform
    Bat bat; bat.load(); bat.place(900, scene.pf.front().y - 120, 800, 1400);
    Star star; star.load(); star.place(scene.pf[3].x + 30, scene.pf[3].y - star.h - 10);

    loopBGM(pj(L"Music\\", L"game_music.mp3").c_str());

    float camX = 0.0f;
    auto updateCam = [&]() {
        float target = pl.x - SCREEN_W * 0.35f;
        if (target < 0) target = 0;
        if (target > WORLD_W - SCREEN_W) target = float(WORLD_W - SCREEN_W);
        camX += (target - camX) * 0.15f; // eased follow
        };

    while (true) {
        if (GetAsyncKeyState(VK_ESCAPE)) break;
        if (GetAsyncKeyState('R')) {
            scene.build(); pl = Player(); pl.load(); pl.y = scene.pf.front().y;
            star.place(scene.pf[3].x + 30, scene.pf[3].y - star.h - 10);
        }

        // input
        pl.idlePose();
        if (GetAsyncKeyState(VK_RIGHT) || GetAsyncKeyState('D')) pl.moveRight();
        if (GetAsyncKeyState(VK_LEFT) || GetAsyncKeyState('A')) pl.moveLeft();
        if (GetAsyncKeyState(VK_SPACE) || GetAsyncKeyState('W') || GetAsyncKeyState(VK_UP)) pl.startJump();

        // sim
        pl.applyPhysics(scene.pf);
        bat.update();
        star.update();

        // collisions
        if (overlap(pl.hitbox(), bat.box())) {
            oneShot(pj(L"Music\\", L"warning.mp3").c_str(), L"warn");
            pl.x -= (pl.state == RUN_R || pl.state == JUMP_R) ? 22.f : -22.f;
        }
        if (!star.taken && overlap(pl.hitbox(), star.box())) {
            star.taken = true; oneShot(pj(L"Music\\", L"success.mp3").c_str(), L"sfx");
        }

        // draw
        updateCam();
        cleardevice();
        scene.draw(camX);
        star.draw(camX);
        bat.draw(camX);
        pl.draw(camX);
        setbkmode(TRANSPARENT); settextstyle(18, 0, L"Consolas");
        outtextxy(10, 10, L"[Arrows/WASD] move   [Space] jump   [R] restart   [ESC] quit");
        FlushBatchDraw();

        timer.Sleep(FPS_MS);
    }

    EndBatchDraw();
    closegraph();
    mciSendString(L"close all", 0, 0, 0);
    return 0;
}

