#include "platform.h"
#include <SDL3/SDL.h>

namespace platform {

static SDL_Window* g_win = nullptr;
static SDL_Renderer* g_ren = nullptr;
static SDL_Texture* g_tex = nullptr;
static int g_texW = 0, g_texH = 0;
static bool g_drag = false, g_left = false;

bool Init(const char* title, bool windowed, bool vsync, const char* renderDriver, std::string& error, bool hidden) {
    if (renderDriver && *renderDriver) SDL_SetHint(SDL_HINT_RENDER_DRIVER, renderDriver);
    if (!SDL_Init(SDL_INIT_VIDEO)) { error = SDL_GetError(); return false; }
    SDL_WindowFlags flags = SDL_WINDOW_HIGH_PIXEL_DENSITY;
    if (!windowed) flags |= SDL_WINDOW_FULLSCREEN;        // randloses Vollbild in Desktopaufloesung
    if (hidden) flags |= SDL_WINDOW_HIDDEN;              // --unsichtbar: kein sichtbares Fenster, kein Fokus
    g_win = SDL_CreateWindow(title, 1280, 960, flags);
    if (!g_win) { error = SDL_GetError(); return false; }
    g_ren = SDL_CreateRenderer(g_win, nullptr);
    if (!g_ren) { error = SDL_GetError(); return false; }
    SDL_SetRenderVSync(g_ren, vsync ? 1 : 0);
    return true;
}

void Shutdown() {
    if (g_tex) SDL_DestroyTexture(g_tex);
    if (g_ren) SDL_DestroyRenderer(g_ren);
    if (g_win) SDL_DestroyWindow(g_win);
    g_tex = nullptr; g_ren = nullptr; g_win = nullptr;
    SDL_Quit();
}

void WindowPixels(int& w, int& h) { SDL_GetWindowSizeInPixels(g_win, &w, &h); }

// Mauskoordinaten kommen in Fenstereinheiten; bei abweichender Pixeldichte in Pixel umrechnen
// SDL-Tastencode (Tastaturbelegung beachtet) -> virtueller Tastencode von Windows; 0 = nicht gebraucht
static int VirtualKey(SDL_Keycode k) {
    if (k >= SDLK_A && k <= SDLK_Z) return 'A' + (int)(k - SDLK_A);
    if (k >= SDLK_0 && k <= SDLK_9) return '0' + (int)(k - SDLK_0);
    if (k >= SDLK_KP_1 && k <= SDLK_KP_9) return 0x61 + (int)(k - SDLK_KP_1);
    switch (k) {
    case SDLK_KP_0: return 0x60;
    case SDLK_BACKSPACE: return 8;   case SDLK_DELETE: return 0x2e;
    case SDLK_HOME: return 0x24;     case SDLK_END: return 0x23;
    case SDLK_LEFT: return 0x25;     case SDLK_UP: return 0x26;
    case SDLK_RIGHT: return 0x27;    case SDLK_DOWN: return 0x28;
    case SDLK_SPACE: return 0x20;    case SDLK_RETURN: case SDLK_KP_ENTER: return 13;
    case SDLK_ESCAPE: return 27;
    case SDLK_F1: return 0x70;  case SDLK_F2: return 0x71;  case SDLK_F3: return 0x72;  case SDLK_F4: return 0x73;
    case SDLK_F5: return 0x74;  case SDLK_F6: return 0x75;  case SDLK_F7: return 0x76;  case SDLK_F8: return 0x77;
    case SDLK_F9: return 0x78;  case SDLK_F10: return 0x79; case SDLK_F11: return 0x7a; case SDLK_F12: return 0x7b;
    case SDLK_PAGEUP: return 0x21;   case SDLK_PAGEDOWN: return 0x22;
    case SDLK_INSERT: return 0x2d;   case SDLK_PAUSE: return 0x13;
    case SDLK_KP_PLUS: return 0x6b;  case SDLK_KP_MINUS: return 0x6d;
    case SDLK_KP_PERIOD: return 0x6e; case SDLK_KP_MULTIPLY: return 0x6a; case SDLK_KP_DIVIDE: return 0x6f;
    case SDLK_PLUS: return 0xbb;     case SDLK_MINUS: return 0xbd;   // Windows VK_OEM_PLUS / VK_OEM_MINUS
    case 0xe4: return 0xde;          case 0xf6: return 0xc0;      // ae, oe
    case 0xfc: return 0xba;          case 0xdf: return 0xdb;      // ue, ss
    default: return 0;
    }
}

static float PixelRatio() {
    int pw, ph, ww, wh;
    SDL_GetWindowSizeInPixels(g_win, &pw, &ph); SDL_GetWindowSize(g_win, &ww, &wh);
    return ww > 0 ? (float)pw / (float)ww : 1.0f;
}

void Poll(Input& in) {
    in.scalePressed = 0; in.screenshotPressed = false; in.toggleEdgeScroll = false; in.rotatePressed = 0;
    in.dragDX = in.dragDY = 0; in.leftPressed = in.leftReleased = false; in.rightPressed = in.rightReleased = false; in.leftDouble = false; in.key = 0; in.vk = 0; in.vkShift = false; in.vkAlt = false; in.vkCtrl = false;
    float ratio = PixelRatio();
    SDL_Event e;
    while (SDL_PollEvent(&e)) {
        switch (e.type) {
        case SDL_EVENT_QUIT: in.quit = true; break;
        case SDL_EVENT_KEY_DOWN:
            if (int v = VirtualKey(e.key.key)) { in.vk = v; in.vkShift = (e.key.mod & SDL_KMOD_SHIFT) != 0; in.vkAlt = (e.key.mod & SDL_KMOD_ALT) != 0; in.vkCtrl = (e.key.mod & SDL_KMOD_CTRL) != 0; }
            if (e.key.repeat) break;
            if (e.key.scancode == SDL_SCANCODE_ESCAPE) in.key = 27;     // Ende oder Fenster schliessen: entscheidet main
            else if (e.key.scancode == SDL_SCANCODE_RETURN) in.key = 13;
            else if (e.key.scancode == SDL_SCANCODE_LEFT) in.key = 37;
            else if (e.key.scancode == SDL_SCANCODE_RIGHT) in.key = 39;
            // Port-eigene Tasten nur dort, wo das Original nichts belegt (Hauptschirm FormKeyDown seg5:2e09):
            // Strg+1..8 Vergroesserung, Druck bzw. Strg+F12 Bildschirmfoto, M Randrollen, E Drehen
            else if ((e.key.mod & SDL_KMOD_CTRL) && e.key.scancode >= SDL_SCANCODE_1 && e.key.scancode <= SDL_SCANCODE_8)
                in.scalePressed = (int)(e.key.scancode - SDL_SCANCODE_1) + 1;
            else if (e.key.scancode == SDL_SCANCODE_PRINTSCREEN || ((e.key.mod & SDL_KMOD_CTRL) && e.key.scancode == SDL_SCANCODE_F12))
                in.screenshotPressed = true;
            else if (e.key.scancode == SDL_SCANCODE_M) in.toggleEdgeScroll = true;
            else if (e.key.scancode == SDL_SCANCODE_E) in.rotatePressed = 1;
            break;
        case SDL_EVENT_MOUSE_BUTTON_DOWN:
            if (e.button.button == SDL_BUTTON_LEFT) { g_left = true; in.leftPressed = true; in.leftDouble = e.button.clicks >= 2; } else { g_drag = true; if (e.button.button == SDL_BUTTON_RIGHT) in.rightPressed = true; }
            break;
        case SDL_EVENT_MOUSE_BUTTON_UP:
            if (e.button.button == SDL_BUTTON_LEFT) { g_left = false; in.leftReleased = true; }
            else { g_drag = false; if (e.button.button == SDL_BUTTON_RIGHT) in.rightReleased = true; }
            break;
        case SDL_EVENT_MOUSE_MOTION:
            if (g_drag) { in.dragDX += (int)(e.motion.xrel * ratio); in.dragDY += (int)(e.motion.yrel * ratio); }
            break;
        case SDL_EVENT_WINDOW_FOCUS_LOST: g_drag = false; g_left = false; break;
        }
    }
    const bool* k = SDL_GetKeyboardState(nullptr);
    in.left  = k[SDL_SCANCODE_LEFT]  || k[SDL_SCANCODE_A];
    in.right = k[SDL_SCANCODE_RIGHT] || k[SDL_SCANCODE_D];
    in.up    = k[SDL_SCANCODE_UP]    || k[SDL_SCANCODE_W];
    in.down  = k[SDL_SCANCODE_DOWN]  || k[SDL_SCANCODE_S];
    in.fast  = k[SDL_SCANCODE_LSHIFT] || k[SDL_SCANCODE_RSHIFT];
    in.dragging = g_drag; in.leftDown = g_left;
    SDL_WindowFlags wf = SDL_GetWindowFlags(g_win);
    in.hasFocus = (wf & SDL_WINDOW_INPUT_FOCUS) != 0;
    in.mouseInside = (wf & SDL_WINDOW_MOUSE_FOCUS) != 0;
    float mx, my; SDL_GetMouseState(&mx, &my);
    in.mouseX = (int)(mx * ratio); in.mouseY = (int)(my * ratio);
}

void Present(const render::Framebuffer& fb, int scale) {
    if (!g_tex || g_texW != fb.w || g_texH != fb.h) {
        if (g_tex) SDL_DestroyTexture(g_tex);
        g_tex = SDL_CreateTexture(g_ren, SDL_PIXELFORMAT_XRGB8888, SDL_TEXTUREACCESS_STREAMING, fb.w, fb.h);
        if (!g_tex) return;
        SDL_SetTextureScaleMode(g_tex, SDL_SCALEMODE_NEAREST);
        g_texW = fb.w; g_texH = fb.h;
    }
    SDL_UpdateTexture(g_tex, nullptr, fb.px.data(), fb.w * 4);
    int ww, wh; SDL_GetCurrentRenderOutputSize(g_ren, &ww, &wh);
    SDL_FRect dst = { (float)((ww - fb.w * scale) / 2), (float)((wh - fb.h * scale) / 2),
                      (float)(fb.w * scale), (float)(fb.h * scale) };
    SDL_SetRenderDrawColor(g_ren, 0, 0, 0, 255);
    SDL_RenderClear(g_ren);
    SDL_RenderTexture(g_ren, g_tex, nullptr, &dst);
    SDL_RenderPresent(g_ren);
}

double Seconds() { return (double)SDL_GetTicksNS() / 1e9; }
void SetTitle(const char* title) { if (g_win) SDL_SetWindowTitle(g_win, title); }
void Minimize() { if (g_win) SDL_MinimizeWindow(g_win); }
void ErrorBox(const char* title, const char* text) { SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, title, text, g_win); }
bool ConfirmBox(const char* title, const char* text) {
    const SDL_MessageBoxButtonData buttons[2] = {
        { SDL_MESSAGEBOX_BUTTON_RETURNKEY_DEFAULT, 1, "OK" },
        { SDL_MESSAGEBOX_BUTTON_ESCAPEKEY_DEFAULT, 0, "Abbrechen" },
    };
    SDL_MessageBoxData box = {};
    box.flags = SDL_MESSAGEBOX_WARNING; box.window = g_win; box.title = title; box.message = text;
    box.numbuttons = 2; box.buttons = buttons;
    int id = 0;
    return SDL_ShowMessageBox(&box, &id) && id == 1;
}

}
