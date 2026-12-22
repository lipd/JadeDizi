#include "Window.h"
#include "Artwork.h"
#include <windowsx.h>
#include <objidl.h>
#include <gdiplus.h>
#include <map>

namespace jade::surface {
namespace gd = Gdiplus;
class GraphicsCache {
  public:
    ULONG_PTR token = 0;
    std::unique_ptr<gd::Bitmap> scene;
    struct Label {
        Box box;
        Text text;
        double size;
        int rgb;
        bool bold;
    };
    std::vector<Label> labels;
    std::map<int, HFONT> fonts;
    HDC buffer = nullptr;
    HBITMAP frame = nullptr;
    HGDIOBJ old = nullptr;
    int width = 0, height = 0;
    double scale = 0;
    int language = -1;
    GraphicsCache() {
        gd::GdiplusStartupInput input;
        if (gd::GdiplusStartup(&token, &input, nullptr) != gd::Ok)
            token = 0;
    }
    void clear() {
        for (auto& entry : fonts)
            DeleteObject(entry.second);
        fonts.clear();
        if (buffer) {
            SelectObject(buffer, old);
            DeleteObject(frame);
            DeleteDC(buffer);
            buffer = nullptr;
        }
        scene.reset();
    }
    ~GraphicsCache() {
        clear();
        if (token)
            gd::GdiplusShutdown(token);
    }
    HFONT font(int size, bool bold, int lang) {
        auto& f = fonts[8 * size + 4 * bold + lang];
        if (f)
            return f;
        constexpr const wchar_t* names[][4] = {
            {L"Microsoft YaHei UI", L"Microsoft YaHei", L"Heiti SC", L"Arial Unicode MS"},
            {L"Segoe UI", L"Arial", L"Tahoma", L"Arial Unicode MS"},
            {L"Yu Gothic UI", L"Meiryo", L"Hiragino Sans", L"Arial Unicode MS"},
            {L"Malgun Gothic", L"Gulim", L"Apple SD Gothic Neo", L"Arial Unicode MS"}};
        for (auto name : names[lang]) {
            if (f)
                DeleteObject(f);
            f = CreateFontW(-size, 0, 0, 0, bold ? FW_SEMIBOLD : FW_NORMAL, FALSE, FALSE, FALSE,
                            DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY,
                            DEFAULT_PITCH, name);
            auto save = SelectObject(buffer, f);
            wchar_t actual[LF_FACESIZE]{};
            GetTextFaceW(buffer, LF_FACESIZE, actual);
            SelectObject(buffer, save);
            if (!_wcsicmp(actual, name))
                break;
        }
        return f;
    }
    void text(double x, double y) {
        SetBkMode(buffer, TRANSPARENT);
        for (const auto& item : labels) {
            const auto& b = item.box;
            RECT box{LONG(std::lround(x + scale * b.x)), LONG(std::lround(y + scale * b.y)),
                     LONG(std::lround(x + scale * (b.x + b.w))), LONG(std::lround(y + scale * (b.y + b.h)))};
            const auto& t = item.text;
            int lang = t.find(L'竹') != Text::npos || t == L"笛" ? 0 : language;
            const int rgb = item.rgb;
            SetTextColor(buffer, RGB(rgb >> 16, (rgb >> 8) & 255, rgb & 255));
            int size = std::max(8, int(std::lround(item.size * scale)));
            auto save = SelectObject(buffer, font(size, item.bold, lang));
            SIZE bounds{};
            while (size > std::max(8, int(9 * scale)) &&
                   GetTextExtentPoint32W(buffer, t.data(), int(t.size()), &bounds) &&
                   bounds.cx > box.right - box.left - 2)
                SelectObject(buffer, font(--size, item.bold, lang));
            DrawTextW(buffer, t.data(), int(t.size()), &box,
                      DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS | DT_NOPREFIX);
            SelectObject(buffer, save);
        }
    }
};

namespace {
gd::Color color(int rgb, double alpha = 1) {
    return gd::Color(BYTE(std::clamp(alpha, 0., 1.) * 255), BYTE(rgb >> 16), BYTE(rgb >> 8), BYTE(rgb));
}
struct Painter final : Canvas {
    GraphicsCache& cache;
    gd::Graphics g;
    template <class Target>
    Painter(GraphicsCache& data, Target target, double x = 0, double y = 0) : cache(data), g(target) {
        g.SetSmoothingMode(gd::SmoothingModeAntiAlias);
        g.SetTextRenderingHint(gd::TextRenderingHintAntiAliasGridFit);
        g.TranslateTransform(float(x), float(y));
        g.ScaleTransform(float(cache.scale), float(cache.scale));
    }
    void rect(Box b, int rgb, double r, int bottom) override {
        gd::RectF box(float(b.x), float(b.y), float(b.w), float(b.h));
        auto fill = [&](gd::Brush& brush) {
            if (!r) {
                g.FillRectangle(&brush, box);
                return;
            }
            float d = float(std::min({2 * r, b.w, b.h}));
            gd::GraphicsPath path;
            path.AddArc(box.X, box.Y, d, d, 180.f, 90.f);
            path.AddArc(box.GetRight() - d, box.Y, d, d, 270.f, 90.f);
            path.AddArc(box.GetRight() - d, box.GetBottom() - d, d, d, 0.f, 90.f);
            path.AddArc(box.X, box.GetBottom() - d, d, d, 90.f, 90.f);
            path.CloseFigure();
            g.FillPath(&brush, &path);
        };
        if (bottom >= 0) {
            gd::LinearGradientBrush brush(box, color(rgb), color(bottom), gd::LinearGradientModeVertical);
            fill(brush);
        } else {
            gd::SolidBrush brush(color(rgb));
            fill(brush);
        }
    }
    void disc(double x, double y, double r, int rgb, double a) override {
        gd::SolidBrush brush(color(rgb, a));
        g.FillEllipse(&brush, float(x - r), float(y - r), float(r * 2), float(r * 2));
    }
    void line(double x, double y, double x2, double y2, int rgb, double w, double a) override {
        gd::Pen pen(color(rgb, a), float(w));
        g.DrawLine(&pen, float(x), float(y), float(x2), float(y2));
    }
    void arc(double x, double y, double start, double sweep, int rgb, double thickness) override {
        gd::Pen pen(color(rgb), float(thickness));
        g.DrawArc(&pen, float(x - 23), float(y - 23), 46.f, 46.f, float(start), float(sweep));
    }
    void label(Box b, const Text& t, double size, int rgb, bool bold) override {
        if (!t.empty())
            cache.labels.push_back({b, t, size, rgb, bold});
    }
    void scenery() override {
        if (!cache.scene) {
            cache.scene = std::make_unique<gd::Bitmap>(int(std::ceil(W * cache.scale)),
                                                       int(std::ceil(92 * cache.scale)));
            Painter layer(cache, cache.scene.get(), 0, -64 * cache.scale);
            bamboo(layer);
        }
        g.DrawImage(cache.scene.get(), gd::RectF(0.f, 64.f, float(W), 92.f));
    }
};
struct Layout {
    double scale, left, top;
    Layout(HWND h, bool app) {
        RECT r{};
        GetClientRect(h, &r);
        double height = app ? studioHeight : H;
        scale = std::max(.01, std::min(r.right / W, r.bottom / height));
        left = (r.right - W * scale) * .5;
        top = (r.bottom - height * scale) * .5;
    }
};
wchar_t keycode(WPARAM v) {
    switch (v) {
    case VK_OEM_1:
        return ';';
    case VK_OEM_2:
        return '/';
    case VK_OEM_PLUS:
        return '=';
    case VK_OEM_MINUS:
        return '-';
    case VK_OEM_COMMA:
        return ',';
    case VK_OEM_PERIOD:
        return '.';
    default:
        return v <= 90 ? wchar_t(v) : 0;
    }
}
} // namespace

Window::Window(JadePanelHost& h, Studio* s) : Surface(h, s), cache(new GraphicsCache) {
    switch (PRIMARYLANGID(GetUserDefaultUILanguage())) {
    case LANG_CHINESE:
        system = 0;
        break;
    case LANG_JAPANESE:
        system = 2;
        break;
    case LANG_KOREAN:
        system = 3;
        break;
    }
    className = L"JadeDiziPanel." + std::to_wstring(reinterpret_cast<uintptr_t>(this));
}
Window::~Window() {
    close();
}
bool Window::create(HWND parent, int w, int h) {
    if (!cache->token || hwnd ||
        !GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS |
                                GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                            reinterpret_cast<LPCWSTR>(&Window::proc), &module))
        return false;
    WNDCLASSW wc{};
    wc.hInstance = module;
    if (!parent)
        wc.hIcon = LoadIconW(module, MAKEINTRESOURCEW(1));
    wc.style = CS_DBLCLKS;
    wc.lpfnWndProc = proc;
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    wc.lpszClassName = className.c_str();
    if (!RegisterClassW(&wc))
        return false;
    DWORD style = parent ? WS_CHILD | WS_VISIBLE | WS_CLIPSIBLINGS : WS_OVERLAPPEDWINDOW;
    RECT r{0, 0, w, h};
    AdjustWindowRect(&r, style, FALSE);
    RECT work{};
    if (!parent)
        SystemParametersInfoW(SPI_GETWORKAREA, 0, &work, 0);
    int width = r.right - r.left, height = r.bottom - r.top;
    int x = parent ? 0 : std::max(int(work.left), int(work.left + work.right - width) / 2);
    int y = parent ? 0 : std::max(int(work.top), int(work.top + work.bottom - height) / 2);
    HWND result = CreateWindowExW(0, wc.lpszClassName, L"竹影  ·  Jade Dizi", style, x, y, width, height,
                                  parent, nullptr, module, this);
    if (!result) {
        close();
        return false;
    }
    if (!parent) {
        RECT actual{}, outer{};
        GetWindowRect(hwnd, &outer);
        GetClientRect(hwnd, &actual);
        if (actual.right != w || actual.bottom != h)
            SetWindowPos(hwnd, nullptr, 0, 0, w + outer.right - outer.left - actual.right,
                         h + outer.bottom - outer.top - actual.bottom,
                         SWP_NOZORDER | SWP_NOMOVE | SWP_NOACTIVATE);
    }
    SetTimer(hwnd, 1, 33, nullptr);
    return true;
}
void Window::close() {
    if (hwnd)
        DestroyWindow(hwnd);
    if (module)
        UnregisterClassW(className.c_str(), module);
    module = nullptr;
}
int Window::menu(const List& names, int selected, Box b) {
    HMENU popup = CreatePopupMenu();
    if (!popup)
        return -1;
    int id = 0;
    for (auto name : names) {
        for (size_t i = 0; (i = name.find(L'&', i)) != Text::npos; i += 2)
            name.insert(i, 1, L'&');
        AppendMenuW(popup, MF_STRING | (id == selected ? MF_CHECKED : 0), id + 1, name.c_str());
        ++id;
    }
    Layout l(hwnd, app);
    POINT p{LONG(l.left + b.x * l.scale), LONG(l.top + (b.y + b.h) * l.scale)};
    ClientToScreen(hwnd, &p);
    int chosen = TrackPopupMenu(popup, TPM_RETURNCMD | TPM_NONOTIFY, p.x, p.y, 0, hwnd, nullptr);
    DestroyMenu(popup);
    return chosen - 1;
}
Point Window::coords(LPARAM v) const {
    Layout l(hwnd, app);
    return {(GET_X_LPARAM(v) - l.left) / l.scale, (GET_Y_LPARAM(v) - l.top) / l.scale};
}
void Window::paint(HDC dc) {
    RECT r{};
    GetClientRect(hwnd, &r);
    if (!r.right || !r.bottom || !dc)
        return;
    Layout l(hwnd, app);
    if (!cache->buffer || cache->width != r.right || cache->height != r.bottom) {
        cache->clear();
        cache->width = r.right;
        cache->height = r.bottom;
        cache->buffer = CreateCompatibleDC(dc);
        cache->frame = CreateCompatibleBitmap(dc, r.right, r.bottom);
        cache->old = SelectObject(cache->buffer, cache->frame);
        cache->scale = l.scale;
    }
    cache->language = lang();
    cache->labels.clear();
    {
        Painter canvas(*cache, cache->buffer, l.left, l.top);
        canvas.g.Clear(color(bg));
        draw(canvas);
    }
    cache->text(l.left, l.top);
    BitBlt(dc, 0, 0, r.right, r.bottom, cache->buffer, 0, 0, SRCCOPY);
}
LRESULT CALLBACK Window::proc(HWND h, UINT msg, WPARAM w, LPARAM l) {
    auto* self = reinterpret_cast<Window*>(GetWindowLongPtrW(h, GWLP_USERDATA));
    if (msg == WM_NCCREATE) {
        self = static_cast<Window*>(reinterpret_cast<CREATESTRUCTW*>(l)->lpCreateParams);
        self->hwnd = h;
        SetWindowLongPtrW(h, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
    }
    if (!self)
        return DefWindowProcW(h, msg, w, l);
    try {
        return self->message(msg, w, l);
    } catch (...) {
        self->release();
        return 0;
    }
}
LRESULT Window::message(UINT m, WPARAM w, LPARAM l) {
    const bool alt = (GetKeyState(VK_MENU) & 0x8000) != 0;
    const bool fine = (GetKeyState(VK_SHIFT) & 0x8000) != 0;
    switch (m) {
    case WM_GETMINMAXINFO:
        if (app) {
            auto& limits = *reinterpret_cast<MINMAXINFO*>(l);
            limits.ptMinTrackSize = {710, 560};
            limits.ptMaxTrackSize.x = std::max<LONG>(limits.ptMaxTrackSize.x, 3840);
            limits.ptMaxTrackSize.y = std::max<LONG>(limits.ptMaxTrackSize.y, 2880);
            return 0;
        }
        break;
    case WM_ERASEBKGND:
        return 1;
    case WM_PAINT: {
        PAINTSTRUCT ps{};
        auto dc = BeginPaint(hwnd, &ps);
        try {
            paint(dc);
        } catch (...) {
            EndPaint(hwnd, &ps);
            throw;
        }
        EndPaint(hwnd, &ps);
        return 0;
    }
    case WM_PRINTCLIENT:
        paint(reinterpret_cast<HDC>(w));
        return 0;
    case WM_TIMER:
        if (app)
            app->tick();
        if (hwnd && IsWindowVisible(hwnd) && !IsIconic(hwnd))
            InvalidateRect(hwnd, nullptr, FALSE);
        return 0;
    case WM_DPICHANGED:
        if (app) {
            auto& r = *reinterpret_cast<RECT*>(l);
            SetWindowPos(hwnd, nullptr, r.left, r.top, r.right - r.left, r.bottom - r.top,
                         SWP_NOZORDER | SWP_NOACTIVATE);
            return 0;
        }
        break;
    case WM_LBUTTONDOWN:
    case WM_LBUTTONDBLCLK:
        SetFocus(hwnd);
        if (press(coords(l), alt, m == WM_LBUTTONDBLCLK))
            SetCapture(hwnd);
        return 0;
    case WM_MOUSEMOVE: {
        TRACKMOUSEEVENT e{sizeof(e), TME_LEAVE, hwnd, 0};
        TrackMouseEvent(&e);
        move(coords(l), fine);
        return 0;
    }
    case WM_MOUSELEAVE:
        hoverAt = {-1, -1};
        return 0;
    case WM_LBUTTONUP:
    case WM_CANCELMODE:
    case WM_CAPTURECHANGED:
        up();
        if (GetCapture() == hwnd && m != WM_CAPTURECHANGED)
            ReleaseCapture();
        return 0;
    case WM_KILLFOCUS:
        release();
        return 0;
    case WM_KEYDOWN:
    case WM_SYSKEYDOWN:
    case WM_KEYUP:
    case WM_SYSKEYUP: {
        const bool on = m == WM_KEYDOWN || m == WM_SYSKEYDOWN;
        if (w == VK_F4 && alt)
            break;
        if (on && (l & (1L << 30)))
            return 0;
        if (on && w == VK_ESCAPE) {
            release();
            if (app)
                app->stop();
            host.midi(0xb0, 120, 0);
        } else if (on && (GetKeyState(VK_CONTROL) & 0x8000)) {
            if (!app)
                break;
            if (w == 'O')
                app->action(Import);
            if (w == 'P')
                app->action(Play);
            if (w == 'R')
                app->action(RecordTake);
            if (w == 'E')
                app->action(SaveMidi);
            if (w == 'S')
                app->action(SaveWav);
        } else
            key(keycode(w), on, alt, fine);
        return 0;
    }
    case WM_CLOSE:
        if (!app || !app->closing())
            return 0;
        break;
    case WM_DESTROY:
        KillTimer(hwnd, 1);
        release();
        if (app)
            PostQuitMessage(0);
        return 0;
    case WM_NCDESTROY: {
        HWND old = hwnd;
        SetWindowLongPtrW(old, GWLP_USERDATA, 0);
        hwnd = nullptr;
        return DefWindowProcW(old, m, w, l);
    }
    }
    return DefWindowProcW(hwnd, m, w, l);
}
} // namespace jade::surface
