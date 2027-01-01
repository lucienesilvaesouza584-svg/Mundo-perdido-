#include <pspkernel.h>
#include <pspdisplay.h>
#include <pspdebug.h>
#include <pspctrl.h>
#include <pspgu.h>
#include <pspgum.h>
#include <math.h>

PSP_MODULE_INFO("MundoPerdido", 0, 2, 0);
PSP_MAIN_THREAD_ATTR(THREAD_ATTR_USER);

static unsigned int __attribute__((aligned(16))) list[262144];
typedef struct { unsigned int c; float x, y, z; } V;
typedef struct { float x, z, hx, hz, size, speed; int hp, max, dmg, cd, hurt; } Bicho;
#define RGB(r,g,b) (0xff000000u | ((b)<<16) | ((g)<<8) | (r))

static int running = 1;
static int exit_cb(int a, int b, void *c) { running = 0; return 0; }
static int cb_thread(SceSize s, void *p) {
    sceKernelRegisterExitCallback(sceKernelCreateCallback("exit", exit_cb, NULL));
    sceKernelSleepThreadCB();
    return 0;
}

/* caixa: centro da base (x,y,z), tamanho (w,h,d), giro */
static void box(float x, float y, float z, float w, float h, float d, float rot, unsigned int c) {
    static const char idx[36] = {0,1,3,0,3,2, 4,6,7,4,7,5, 0,4,5,0,5,1,
                                 2,3,7,2,7,6, 0,2,6,0,6,4, 1,5,7,1,7,3};
    V *v = (V *)sceGuGetMemory(36 * sizeof(V));
    int i;
    for (i = 0; i < 36; i++) {
        int n = idx[i], face = i / 6;
        unsigned int s = face == 3 ? 0 : (face < 2 ? 1 : 2);
        v[i].c = s == 0 ? c : (s == 1 ? (0xff000000u | ((c >> 1) & 0x7f7f7f)) + ((c >> 2) & 0x3f3f3f)
                                      : (0xff000000u | ((c >> 1) & 0x7f7f7f)));
        v[i].x = (n & 1) ? 0.5f : -0.5f;
        v[i].y = (n & 2) ? 1.0f : 0.0f;
        v[i].z = (n & 4) ? 0.5f : -0.5f;
    }
    ScePspFVector3 p = {x, y, z}, e = {w, h, d};
    sceGumMatrixMode(GU_MODEL);
    sceGumLoadIdentity();
    sceGumTranslate(&p);
    sceGumRotateY(rot);
    sceGumScale(&e);
    sceGumDrawArray(GU_TRIANGLES, GU_COLOR_8888 | GU_VERTEX_32BITF | GU_TRANSFORM_3D, 36, 0, v);
}

static float dist(float ax, float az, float bx, float bz) { return sqrtf((ax-bx)*(ax-bx) + (az-bz)*(az-bz)); }

int main(void) {
    SceCtrlData pad; unsigned int old = 0; void *fb = (void *)0;
    Bicho m[4] = {
        {  8, 32,  8, 32, 1.0f, 0.07f,  60,  60,  8, 0, 0},
        {-22, 60,-22, 60, 1.8f, 0.08f, 140, 140, 14, 0, 0},
        { 24, 90, 24, 90, 2.8f, 0.09f, 260, 260, 22, 0, 0},
        {  0,130,  0,130, 4.5f, 0.10f, 500, 500, 32, 0, 0}};
    const int forca[4] = {10, 18, 30, 48};
    const char *arma[4] = {"Espada de pedra", "Espada de osso", "Lamina de escamas", "Lamina ancestral"};
    float px = 0, pz = 0, yaw = 0, face = 0;
    int hp = 100, mat = 0, tier = 0, atk = 0, dash = 0, shot = 0, fim = 0, i, x, z;

    int th = sceKernelCreateThread("cb", cb_thread, 0x11, 0xFA0, 0, 0);
    if (th >= 0) sceKernelStartThread(th, 0, 0);
    pspDebugScreenInit();
    sceGuInit();
    sceGuStart(GU_DIRECT, list);
    sceGuDrawBuffer(GU_PSM_8888, (void *)0, 512);
    sceGuDispBuffer(480, 272, (void *)0x88000, 512);
    sceGuDepthBuffer((void *)0x110000, 512);
    sceGuOffset(2048 - 240, 2048 - 136);
    sceGuViewport(2048, 2048, 480, 272);
    sceGuDepthRange(65535, 0);
    sceGuScissor(0, 0, 480, 272);
    sceGuEnable(GU_SCISSOR_TEST);
    sceGuDepthFunc(GU_GEQUAL);
    sceGuEnable(GU_DEPTH_TEST);
    sceGuEnable(GU_CLIP_PLANES);
    sceGuFinish(); sceGuSync(0, 0);
    sceDisplayWaitVblankStart();
    sceGuDisplay(GU_TRUE);
    sceCtrlSetSamplingCycle(0);
    sceCtrlSetSamplingMode(PSP_CTRL_MODE_ANALOG);

    while (running) {
        sceCtrlReadBufferPositive(&pad, 1);
        unsigned int hit = pad.Buttons & ~old;
        old = pad.Buttons;

        if (pad.Buttons & PSP_CTRL_LTRIGGER) yaw += 0.04f;
        if (pad.Buttons & PSP_CTRL_RTRIGGER) yaw -= 0.04f;
        float ax = (pad.Lx - 128) / 128.0f, ay = (128 - pad.Ly) / 128.0f;
        if (fabsf(ax) < 0.25f) ax = 0;
        if (fabsf(ay) < 0.25f) ay = 0;
        if (pad.Buttons & PSP_CTRL_LEFT) ax = -1;
        if (pad.Buttons & PSP_CTRL_RIGHT) ax = 1;
        if (pad.Buttons & PSP_CTRL_UP) ay = 1;
        if (pad.Buttons & PSP_CTRL_DOWN) ay = -1;
        float mx = sinf(yaw) * ay - cosf(yaw) * ax, mz = cosf(yaw) * ay + sinf(yaw) * ax;
        if (ax || ay) face = atan2f(mx, mz);
        if (dash) { px += sinf(face) * 0.5f; pz += cosf(face) * 0.5f; dash--; }
        else { px += mx * 0.18f; pz += mz * 0.18f; }
        if (px < -45) px = -45;
        if (px > 45) px = 45;
        if (pz < -20) pz = -20;
        if (pz > 145) pz = 145;
        if ((hit & PSP_CTRL_CROSS) && !dash) dash = 10;
        if (atk) atk--;
        if (shot) shot--;

        int golpe = 0; float alcance = 0;
        if ((hit & PSP_CTRL_SQUARE) && !atk) { atk = 18; golpe = forca[tier]; alcance = 2.5f; }
        if ((hit & PSP_CTRL_TRIANGLE) && tier > 0 && !shot) { shot = 45; golpe = forca[tier] / 2; alcance = 16; }
        int vila = dist(px, pz, 0, 0) < 10;
        if (vila) hp = 100;
        if ((hit & PSP_CTRL_CIRCLE) && vila && mat > tier) tier++;

        for (i = 0; i < 4; i++) {
            Bicho *b = &m[i];
            if (b->hp <= 0 || (i == 3 && tier < 3)) continue;
            float d = dist(px, pz, b->x, b->z);
            float dir = atan2f(b->x - px, b->z - pz);
            if (golpe && d < alcance + b->size && cosf(dir - face) > 0.5f) {
                b->hp -= golpe; b->hurt = 8; golpe = 0;
                if (b->hp <= 0) { if (mat < i + 1 && i < 3) mat = i + 1; if (i == 3) fim = 1; continue; }
            }
            if (b->hurt) b->hurt--;
            if (b->cd) b->cd--;
            float tx = b->hx, tz = b->hz;
            if (d < 14 + b->size * 2 && !vila) { tx = px; tz = pz; }
            float t = dist(tx, tz, b->x, b->z);
            if (t > b->size + 0.6f) { b->x += (tx - b->x) / t * b->speed; b->z += (tz - b->z) / t * b->speed; }
            if (d < b->size + 1.2f && !b->cd && !vila) { b->cd = 80; if (!dash) hp -= b->dmg; }
        }
        if (hp <= 0) {
            hp = 100; px = pz = 0;
            for (i = 0; i < 4; i++) if (m[i].hp > 0) { m[i].hp = m[i].max; m[i].x = m[i].hx; m[i].z = m[i].hz; }
        }

        sceGuStart(GU_DIRECT, list);
        sceGuClearColor(RGB(150,170,190));
        sceGuClearDepth(0);
        sceGuClear(GU_COLOR_BUFFER_BIT | GU_DEPTH_BUFFER_BIT);
        sceGumMatrixMode(GU_PROJECTION);
        sceGumLoadIdentity();
        sceGumPerspective(60.0f, 16.0f / 9.0f, 1.0f, 100.0f);
        sceGumMatrixMode(GU_VIEW);
        sceGumLoadIdentity();
        ScePspFVector3 eye = {px - sinf(yaw) * 9, 5.5f, pz - cosf(yaw) * 9};
        ScePspFVector3 alvo = {px, 1.5f, pz}, up = {0, 1, 0};
        sceGumLookAt(&eye, &alvo, &up);

        int cx = (int)floorf(px / 4), cz = (int)floorf(pz / 4);
        for (x = cx - 7; x <= cx + 7; x++)
            for (z = cz - 7; z <= cz + 7; z++)
                box(x * 4, -0.2f, z * 4, 4, 0.2f, 4, 0, (x + z) & 1 ? RGB(80,120,60) : RGB(90,130,66));
        for (i = 0; i < 6; i++) {            /* vila: cabanas */
            float a = i * 1.05f + 0.5f;
            box(sinf(a) * 8, 0, cosf(a) * 8, 2.4f, 1.6f, 2.4f, a, RGB(140,100,60));
            box(sinf(a) * 8, 1.6f, cosf(a) * 8, 3.0f, 0.7f, 3.0f, a, RGB(190,160,80));
        }
        box(0, 0, 3, 0.8f, 0.5f, 0.8f, 0, RGB(255,130,30));
        for (i = 0; i < 8; i++)              /* ruinas da cidade antiga */
            box(i & 1 ? 30 : -34, 0, 20 + i * 14, 5, 5 + (i * 3) % 9, 5, i * 0.3f, RGB(120,120,125));

        unsigned int roupa = RGB(150,90,50);
        box(px, 0, pz, 0.7f, 0.8f, 0.4f, face, RGB(70,50,40));
        box(px, 0.8f, pz, 0.9f, 0.9f, 0.5f, face, roupa);
        box(px, 1.7f, pz, 0.5f, 0.5f, 0.5f, face, RGB(230,180,140));
        float giro = atk ? face + (atk - 9) * 0.15f : face + 0.7f;
        box(px + sinf(giro), 1.0f, pz + cosf(giro), 0.12f, 0.12f, 1.4f + tier * 0.2f, giro, RGB(220,220,230));
        if (shot > 35) box(px + sinf(face) * (46 - shot), 1.2f, pz + cosf(face) * (46 - shot), 0.1f, 0.1f, 1, face, RGB(255,240,150));

        for (i = 0; i < 4; i++) {
            Bicho *b = &m[i];
            if (b->hp <= 0 || (i == 3 && tier < 3)) continue;
            float s = b->size, r = atan2f(px - b->x, pz - b->z);
            unsigned int c = b->hurt ? RGB(255,255,255) : RGB(110 + i * 30, 60, 90 - i * 20);
            box(b->x, s * 0.4f, b->z, s * 1.1f, s, s * 1.8f, r, c);
            box(b->x + sinf(r) * s, s, b->z + cosf(r) * s, s * 0.7f, s * 0.7f, s * 0.7f, r, c);
            box(b->x, 0, b->z, s * 0.9f, s * 0.4f, s * 0.5f, r, RGB(50,35,35));
        }
        sceGuFinish(); sceGuSync(0, 0);

        pspDebugScreenSetOffset((int)fb);
        pspDebugScreenSetXY(1, 1);
        pspDebugScreenPrintf("%s  Vida %d  %s", fim ? "AURIN" : "???", hp, arma[tier]);
        pspDebugScreenSetXY(1, 2);
        if (fim) pspDebugScreenPrintf("MUNDO PERDIDO: fim. Seu nome: AURIN.");
        else if (vila) pspDebugScreenPrintf(mat > tier ? "Vila: O para forjar nova arma" : "MUNDO PERDIDO - Vila: cace ao norte");
        else if (fabsf(px) > 22 && pz > 14) pspDebugScreenPrintf("Ruinas: placa enferrujada diz ESTACAO CENTRAL");
        else if (tier == 3) pspDebugScreenPrintf("A ultima criatura espera no extremo norte");

        sceDisplayWaitVblankStart();
        fb = sceGuSwapBuffers();
    }
    sceGuTerm();
    sceKernelExitGame();
    return 0;
}
