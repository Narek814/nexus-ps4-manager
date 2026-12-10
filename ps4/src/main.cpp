// Nexus PS4 Manager — шаг 1: проверка запуска, отрисовки кириллицы и геймпада на консоли.
#include <SDL2/SDL.h>
#include <orbis/libkernel.h>
#include <orbis/Sysmodule.h>
#include <cstdio>
#include <string>
#include "text.h"

static const int W = 1920, H = 1080;
static const char* kSections[] = {
    "Главная", "Каталог игр", "Русская озвучка", "Русские субтитры", "Моя библиотека", "Загрузки", "Настройки",
};
static const int kSectionCount = sizeof(kSections) / sizeof(kSections[0]);

// Номера кнопок SDL-порта OpenOrbis (как в официальном примере SDL2).
enum { BTN_CROSS = 0, BTN_CIRCLE = 1, BTN_UP = 13, BTN_DOWN = 14 };

static void Fill(SDL_Surface* s, int x, int y, int w, int h, uint32_t argb) {
    SDL_Rect r{x, y, w, h};
    SDL_FillRect(s, &r, argb);
}

static void Fatal(const char* what) {
    printf("[nexus] FATAL: %s (%s)\n", what, SDL_GetError());
    for (;;) sceKernelUsleep(1000000);
}

int main() {
    setvbuf(stdout, nullptr, _IONBF, 0);
    if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_JOYSTICK) != 0) Fatal("SDL_Init");
    if (sceSysmoduleLoadModule(0x009A /* libSceFreeTypeOl */) < 0) Fatal("freetype module");
    FT_Library ft;
    if (FT_Init_FreeType(&ft) != 0) Fatal("FT_Init_FreeType");

    Font title, body, small;
    if (!title.Load(ft, "/app0/assets/fonts/DejaVuSans-Bold.ttf", 44)) Fatal("font bold");
    if (!body.Load(ft, "/app0/assets/fonts/DejaVuSans.ttf", 30)) Fatal("font regular");
    if (!small.Load(ft, "/app0/assets/fonts/DejaVuSans.ttf", 22)) Fatal("font small");

    SDL_Window* window = SDL_CreateWindow("Nexus", SDL_WINDOWPOS_UNDEFINED, SDL_WINDOWPOS_UNDEFINED, W, H, 0);
    if (!window) Fatal("SDL_CreateWindow");
    SDL_Surface* screen = SDL_GetWindowSurface(window);
    if (!screen) Fatal("SDL_GetWindowSurface");
    SDL_Joystick* pad = SDL_NumJoysticks() > 0 ? SDL_JoystickOpen(0) : nullptr;

    const SDL_Color text{230, 237, 243, 255}, dim{139, 152, 169, 255}, white{255, 255, 255, 255}, accent{47, 123, 255, 255};
    int selected = 0, lastButton = -1, presses = 0;

    for (;;) {
        SDL_Event ev;
        while (SDL_PollEvent(&ev)) {
            if (ev.type == SDL_JOYBUTTONDOWN) {
                lastButton = ev.jbutton.button;
                presses++;
                if (lastButton == BTN_DOWN) selected = (selected + 1) % kSectionCount;
                if (lastButton == BTN_UP) selected = (selected + kSectionCount - 1) % kSectionCount;
            }
        }

        Fill(screen, 0, 0, W, H, 0xFF0E141B);       // фон
        Fill(screen, 0, 0, 420, H, 0xFF0A0F14);     // боковая панель
        title.Draw(screen, "NEXUS", 48, 48, accent);
        small.Draw(screen, "PS4 Manager · шаг 1", 50, 104, dim);
        for (int i = 0; i < kSectionCount; i++) {
            const int y = 180 + i * 72;
            if (i == selected) Fill(screen, 24, y - 10, 372, 60, 0xFF2F7BFF);
            body.Draw(screen, kSections[i], 52, y, i == selected ? white : dim);
        }

        title.Draw(screen, kSections[selected], 480, 48, text);
        body.Draw(screen, "Проверка запуска: если вы видите этот экран — PKG установлен и работает.", 480, 140, text);
        body.Draw(screen, "Крестовина ↑/↓ — выбор раздела. Кириллица: АБВГДЕЁЖЗ абвгдеёжз.", 480, 190, dim);
        std::string padInfo = pad ? std::string("Геймпад: ") + SDL_JoystickName(pad) : "Геймпад не найден";
        body.Draw(screen, padInfo, 480, 280, pad ? text : SDL_Color{217, 74, 74, 255});
        body.Draw(screen, "Последняя кнопка (номер SDL): " + (lastButton < 0 ? std::string("—") : std::to_string(lastButton)) +
                              "   нажатий: " + std::to_string(presses), 480, 330, text);
        small.Draw(screen, "Сообщите номера кнопок ✕, ○, △, □, L1, R1, крестовины и OPTIONS — по ним настрою управление.", 480, 400, dim);
        small.Draw(screen, "Выход — кнопка PS, затем закрыть приложение.", 480, 440, dim);

        SDL_UpdateWindowSurface(window);
        SDL_Delay(16);
    }
}
