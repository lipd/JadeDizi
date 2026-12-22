#pragma once
#include <windows.h>
#include <fstream>
#include <string>

namespace jade::test {
inline bool snapshot(HWND child, int w, int h, const std::string& filename) {
    RECT actual{};
    if (!GetClientRect(child, &actual) || actual.right != w || actual.bottom != h)
        return false;
    HDC screen = GetDC(nullptr), dc = CreateCompatibleDC(screen);
    BITMAPINFO info{};
    auto& b = info.bmiHeader;
    b.biSize = sizeof(b);
    b.biWidth = w;
    b.biHeight = -h;
    b.biPlanes = 1;
    b.biBitCount = 32;
    b.biCompression = BI_RGB;
    void* pixels = nullptr;
    auto bmp = CreateDIBSection(dc, &info, DIB_RGB_COLORS, &pixels, nullptr, 0);
    if (!pixels || !bmp) {
        DeleteDC(dc);
        ReleaseDC(nullptr, screen);
        return false;
    }
    auto old = SelectObject(dc, bmp);
    SendMessageW(child, WM_PRINTCLIENT, WPARAM(dc), PRF_CLIENT);
    GdiFlush();
    auto* rgb = static_cast<unsigned char*>(pixels);
    int light = 0, dark = 0;
    for (int i = 0; i < w * h; i++) {
        light += rgb[4 * i + 1] > 180;
        dark += rgb[4 * i + 1] < 60;
    }
    bool ok = light > w * h / 25 && dark > w * h / 3;
    BITMAPFILEHEADER file{};
    file.bfType = 0x4D42;
    file.bfOffBits = sizeof(file) + sizeof(b);
    file.bfSize = file.bfOffBits + w * h * 4;
    std::ofstream out(filename, std::ios::binary);
    out.write(reinterpret_cast<const char*>(&file), sizeof(file));
    out.write(reinterpret_cast<const char*>(&b), sizeof(b));
    out.write(static_cast<const char*>(pixels), w * h * 4);
    out.close();
    SelectObject(dc, old);
    DeleteObject(bmp);
    DeleteDC(dc);
    ReleaseDC(nullptr, screen);
    return ok && out.good();
}
} // namespace jade::test
