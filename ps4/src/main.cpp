// Nexus PS4 Manager — точка входа на PS4: SDL, геймпад, главный цикл интерфейса.
#include <SDL2/SDL.h>
#include <orbis/Sysmodule.h>
#include <orbis/libkernel.h>

#include <cstdio>
#include <string>

#include "../platform/ps4_platform.h"
#include "../ui/app.h"
#include "../ui/font.h"

using namespace nexus;

static void Fatal(const std::string& what) {
    printf("[nexus] FATAL: %s (%s)\n", what.c_str(), SDL_GetError());
    for (;;) sceKernelUsleep(1000000);
}

// Номера кнопок SDL-порта OpenOrbis (крестовина 13–16 проверена на консоли).
static bool MapButton(int b, Btn* out) {
    switch (b) {
        case 0: *out = Btn::Cross; return true;
        case 1: *out = Btn::Circle; return true;
        case 2: *out = Btn::Square; return true;
        case 3: *out = Btn::Triangle; return true;
        case 4: *out = Btn::L1; return true;
        case 5: *out = Btn::R1; return true;
        case 9: *out = Btn::Options; return true;
        case 13: *out = Btn::Up; return true;
        case 14: *out = Btn::Down; return true;
        case 15: *out = Btn::Left; return true;
        case 16: *out = Btn::Right; return true;
        case 17: *out = Btn::L2; return true;
        case 18: *out = Btn::R2; return true;
        default: return false;
    }
}

int main() {
    setvbuf(stdout, nullptr, _IONBF, 0);
    if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_JOYSTICK) != 0) Fatal("SDL_Init");
    if (sceSysmoduleLoadModule(ORBIS_SYSMODULE_FREETYPE_OL) < 0) Fatal("freetype module");
    FT_Library ft;
    if (FT_Init_FreeType(&ft) != 0) Fatal("FT_Init_FreeType");

    SDL_Window* window = SDL_CreateWindow("Nexus", SDL_WINDOWPOS_UNDEFINED, SDL_WINDOWPOS_UNDEFINED, kScreenW, kScreenH, 0);
    if (!window) Fatal("SDL_CreateWindow");
    SDL_Surface* screen = SDL_GetWindowSurface(window);
    if (!screen) Fatal("SDL_GetWindowSurface");
    if (SDL_NumJoysticks() > 0) SDL_JoystickOpen(0);

    static Ps4Platform platform;
    static App app(&platform);
    std::string err;
    if (!app.Init(ft, "/app0/assets/fonts", &err)) Fatal(err);

    for (;;) {
        SDL_Event ev;
        while (SDL_PollEvent(&ev)) {
            Btn b;
            if (ev.type == SDL_JOYDEVICEADDED) SDL_JoystickOpen(ev.jdevice.which);
            if (ev.type == SDL_JOYBUTTONDOWN && MapButton(ev.jbutton.button, &b)) app.Press(b);
            if (ev.type == SDL_JOYBUTTONUP && MapButton(ev.jbutton.button, &b)) app.Release(b);
        }
        app.Tick(SDL_GetTicks());
        app.Render(screen);
        SDL_UpdateWindowSurface(window);
        SDL_Delay(16);
    }
}
