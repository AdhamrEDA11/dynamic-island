#pragma once

#include <d2d1.h>

#include <array>
#include <string_view>

namespace di::ui {

struct TextStyle {
    float size;
    int weight;
    unsigned alignment;
};

// GDI shapes the labels, including Arabic. A reusable grayscale mask avoids
// storing the system font collection or creating a layout for every label.
class TextPainter {
public:
    TextPainter() = default;
    ~TextPainter();
    TextPainter(const TextPainter&) = delete;
    TextPainter& operator=(const TextPainter&) = delete;

    bool Prepare(ID2D1RenderTarget* target);
    float Width(std::wstring_view text, TextStyle style, bool rtl = false);
    void Draw(ID2D1RenderTarget* target, std::wstring_view text, TextStyle style,
              D2D1_RECT_F area, ID2D1SolidColorBrush* brush, bool rtl = false);

private:
    bool SetFont(TextStyle style);
    bool EnsureMask(int width, int height);
    void Reset();

    struct Font { int size = 0, weight = 0; HFONT handle = nullptr; };
    std::array<Font, 12> fonts_{};
    HDC dc_ = nullptr;
    HBITMAP mask_ = nullptr;
    DWORD* pixels_ = nullptr;
    int stride_ = 0, rows_ = 0;
    float scale_ = 1;
};

}  // namespace di::ui
