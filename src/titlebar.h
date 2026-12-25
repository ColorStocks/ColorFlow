// Custom title bar propria + animations (SDL2 + Dear ImGui)
#pragma once
#include <SDL.h>
#ifdef _WIN32
#include <SDL_syswm.h>
#include <windows.h>
#endif
#include <cmath>
#include "imgui.h"
#include "imgui_internal.h"

namespace tb {
constexpr float H = 34.0f, BW = 46.0f;
const ImU32 BG = IM_COL32(14,14,14,255), FG = IM_COL32(235,235,235,255),
            ACCENT = IM_COL32(12,218,44,255), DANGER = IM_COL32(232,64,64,255);

// Eases toward the target, independent of frame rate
inline float Anim(ImGuiID id, float target, float speed = 14.0f) {
    float* v = ImGui::GetStateStorage()->GetFloatRef(id, 0.0f);
    *v += (target - *v) * (1.0f - std::exp(-speed * ImGui::GetIO().DeltaTime));
    if (std::fabs(target - *v) < 0.002f) *v = target;
    return *v;
}

inline ImU32 Mix(ImU32 a, ImU32 b, float t) {
    ImVec4 x = ImGui::ColorConvertU32ToFloat4(a), y = ImGui::ColorConvertU32ToFloat4(b);
    return ImGui::ColorConvertFloat4ToU32(ImVec4(x.x+(y.x-x.x)*t, x.y+(y.y-x.y)*t,
                                                x.z+(y.z-x.z)*t, x.w+(y.w-x.w)*t));
}

inline SDL_HitTestResult SDLCALL HitTest(SDL_Window* w, const SDL_Point* p, void*) {
    int W, Hh; SDL_GetWindowSize(w, &W, &Hh);
    if (!(SDL_GetWindowFlags(w) & SDL_WINDOW_MAXIMIZED)) {
        const int B = 6;
        bool l = p->x < B, r = p->x >= W-B, t = p->y < B, b = p->y >= Hh-B;
        if (t && l) return SDL_HITTEST_RESIZE_TOPLEFT;
        if (t && r) return SDL_HITTEST_RESIZE_TOPRIGHT;
        if (b && l) return SDL_HITTEST_RESIZE_BOTTOMLEFT;
        if (b && r) return SDL_HITTEST_RESIZE_BOTTOMRIGHT;
        if (l) return SDL_HITTEST_RESIZE_LEFT;
        if (r) return SDL_HITTEST_RESIZE_RIGHT;
        if (t) return SDL_HITTEST_RESIZE_TOP;
        if (b) return SDL_HITTEST_RESIZE_BOTTOM;
    }
    if (p->y < H && p->x < W - 3*BW) return SDL_HITTEST_DRAGGABLE;
    return SDL_HITTEST_NORMAL;
}

#ifdef _WIN32
// Keep the custom borderless title bar, but maximize inside the monitor's
// work area so the Windows taskbar remains visible.
inline WNDPROC previousWndProc = nullptr;

inline LRESULT CALLBACK WorkAreaWndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    if (msg == WM_GETMINMAXINFO) {
        auto* info = reinterpret_cast<MINMAXINFO*>(lp);
        MONITORINFO monitor{};
        monitor.cbSize = sizeof(monitor);
        HMONITOR hmon = MonitorFromWindow(hwnd, MONITOR_DEFAULTTONEAREST);

        if (hmon && GetMonitorInfoW(hmon, &monitor)) {
            const RECT& area = monitor.rcWork;
            const RECT& bounds = monitor.rcMonitor;
            info->ptMaxPosition.x = area.left - bounds.left;
            info->ptMaxPosition.y = area.top - bounds.top;
            info->ptMaxSize.x = area.right - area.left;
            info->ptMaxSize.y = area.bottom - area.top;
        }
    }

    return CallWindowProcW(previousWndProc, hwnd, msg, wp, lp);
}
#endif

inline void Init(SDL_Window* w) {
    SDL_SetWindowBordered(w, SDL_FALSE);
    SDL_SetWindowResizable(w, SDL_TRUE);
    SDL_SetWindowHitTest(w, HitTest, nullptr);
#ifdef _WIN32
    SDL_SysWMinfo wm{};
    SDL_VERSION(&wm.version);
    if (SDL_GetWindowWMInfo(w, &wm) && wm.subsystem == SDL_SYSWM_WINDOWS) {
        previousWndProc = reinterpret_cast<WNDPROC>(
            SetWindowLongPtrW(wm.info.win.window, GWLP_WNDPROC,
                              reinterpret_cast<LONG_PTR>(WorkAreaWndProc)));
    }
#endif
}

inline bool Button(const char* id, int icon, bool maximized) {
    ImVec2 p = ImGui::GetCursorScreenPos();
    bool clicked = ImGui::InvisibleButton(id, ImVec2(BW, H));
    float h = Anim(ImGui::GetItemID(), ImGui::IsItemHovered() ? 1.0f : 0.0f);
    float press = ImGui::IsItemActive() ? 1.0f : 0.0f;
    ImDrawList* d = ImGui::GetWindowDrawList();
    ImU32 hot = icon == 2 ? DANGER : ACCENT;
    d->AddRectFilled(ImVec2(p.x+4, p.y+4), ImVec2(p.x+BW-4, p.y+H-4), Mix(BG, hot, h), 6.0f);
    ImU32 c = Mix(FG, icon == 2 ? IM_COL32_WHITE : BG, h);
    ImVec2 m(p.x+BW*0.5f, p.y+H*0.5f);
    float s = 5.0f + h - press;
    if (icon == 0) d->AddLine(ImVec2(m.x-s, m.y), ImVec2(m.x+s, m.y), c, 1.6f);
    else if (icon == 1 && !maximized) d->AddRect(ImVec2(m.x-s, m.y-s), ImVec2(m.x+s, m.y+s), c, 1.5f, 0, 1.6f);
    else if (icon == 1) {
        d->AddRect(ImVec2(m.x-s, m.y-s+3), ImVec2(m.x+s-3, m.y+s), c, 1.0f, 0, 1.4f);
        d->AddRect(ImVec2(m.x-s+3, m.y-s), ImVec2(m.x+s, m.y+s-3), c, 1.0f, 0, 1.4f);
    } else {
        d->AddLine(ImVec2(m.x-s, m.y-s), ImVec2(m.x+s, m.y+s), c, 1.6f);
        d->AddLine(ImVec2(m.x+s, m.y-s), ImVec2(m.x-s, m.y+s), c, 1.6f);
    }
    return clicked;
}

// Call right after ImGui::NewFrame(), before other windows
inline void Draw(SDL_Window* w, const char* title, bool active = false) {
    bool maxed = (SDL_GetWindowFlags(w) & SDL_WINDOW_MAXIMIZED) != 0;
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0,0));
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(0,0));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowMinSize, ImVec2(1,1));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 0.0f);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.0f);
    ImGui::PushStyleColor(ImGuiCol_WindowBg, BG);
    if (ImGui::BeginViewportSideBar("##titlebar", ImGui::GetMainViewport(), ImGuiDir_Up, H,
            ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoSavedSettings)) {
        ImVec2 o = ImGui::GetWindowPos();
        float W = ImGui::GetWindowWidth();
        ImDrawList* d = ImGui::GetWindowDrawList();
        float act = Anim(ImGui::GetID("active"), active ? 1.0f : 0.0f, 6.0f), now = (float)ImGui::GetTime();
        d->AddText(ImVec2(o.x+14, o.y+(H-ImGui::GetFontSize())*0.5f), FG, title);
        d->AddLine(ImVec2(o.x, o.y+H-1), ImVec2(o.x+W, o.y+H-1), IM_COL32(12,218,44,70));
        if (act > 0.01f) {
            float x = o.x + std::fmod(now*320.0f, W+160.0f) - 160.0f;
            ImU32 on = IM_COL32(12,218,44,int(255*act)), off = IM_COL32(12,218,44,0);
            d->AddRectFilledMultiColor(ImVec2(x, o.y+H-2), ImVec2(x+80, o.y+H), off, on, on, off);
            d->AddRectFilledMultiColor(ImVec2(x+80, o.y+H-2), ImVec2(x+160, o.y+H), on, off, off, on);
        }
        ImGui::SetCursorPos(ImVec2(W - 3*BW, 0));
        if (Button("##min", 0, maxed)) SDL_MinimizeWindow(w);
        ImGui::SameLine();
        if (Button("##max", 1, maxed)) { if (maxed) SDL_RestoreWindow(w); else SDL_MaximizeWindow(w); }
        ImGui::SameLine();
        if (Button("##close", 2, maxed)) { SDL_Event e{}; e.type = SDL_QUIT; SDL_PushEvent(&e); }
    }
    ImGui::End();
    ImGui::PopStyleColor();
    ImGui::PopStyleVar(5);
}

// Fade-in for panels and popups: PushStyleVar(ImGuiStyleVar_Alpha, tb::FadeIn("export"))
inline float FadeIn(const char* key) {
    ImGuiStorage* s = ImGui::GetStateStorage();
    ImGuiID id = ImHashStr(key);
    int now = ImGui::GetFrameCount();
    int* last = s->GetIntRef(id, -10);
    bool fresh = now - *last > 1;
    *last = now;                          // before the next storage insertion
    float* a = s->GetFloatRef(id + 1, 0.0f);
    if (fresh) *a = 0.0f;
    *a += (1.0f - *a) * (1.0f - std::exp(-12.0f * ImGui::GetIO().DeltaTime));
    return *a;
}

inline Uint32 lastInput = 0;
inline void Wake() { lastInput = SDL_GetTicks(); }

// Saves CPU: call at the top of the loop, before SDL_PollEvent
inline void Idle(SDL_Window* w, bool busy) {
    if (busy) return;
    Uint32 f = SDL_GetWindowFlags(w);
    if ((f & SDL_WINDOW_MINIMIZED) || !(f & SDL_WINDOW_INPUT_FOCUS))
        SDL_WaitEventTimeout(nullptr, 100);
    else if (SDL_GetTicks() - lastInput > 3000)
        SDL_WaitEventTimeout(nullptr, 33); // about 30 fps while nothing is happening
}
}
