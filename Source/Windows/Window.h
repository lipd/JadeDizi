#pragma once
#include "Surface.h"
#include <windows.h>
#include <memory>

namespace jade::surface {
class GraphicsCache;
class Window final : public Surface {
    std::unique_ptr<GraphicsCache> cache;
    Text className;
    HINSTANCE module = nullptr;
    static LRESULT CALLBACK proc(HWND, UINT, WPARAM, LPARAM);
    LRESULT message(UINT, WPARAM, LPARAM);
    void paint(HDC dc);
    Point coords(LPARAM) const;

  public:
    HWND hwnd = nullptr;
    explicit Window(JadePanelHost& h, Studio* s = nullptr);
    ~Window() override;
    int menu(const List&, int, Box) override;
    bool create(HWND parent, int width, int height);
    void close();
};
} // namespace jade::surface
