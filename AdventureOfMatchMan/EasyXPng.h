#pragma once
#include <graphics.h>
#include <windows.h>
#pragma comment(lib, "msimg32.lib")  // GDI AlphaBlend

// Draw an IMAGE with per-pixel alpha using GDI AlphaBlend.
inline void putimagePng(int x, int y, IMAGE* img) {
    if (!img) return;
    const int w = img->getwidth();
    const int h = img->getheight();
    if (w <= 0 || h <= 0) return;

    HDC dst = GetImageHDC();      // EasyX backbuffer
    HDC src = GetImageHDC(img);   // IMAGE's HDC

    BLENDFUNCTION bf{};
    bf.BlendOp = AC_SRC_OVER;
    bf.SourceConstantAlpha = 255;   // overall opacity
    bf.AlphaFormat = AC_SRC_ALPHA;  // per-pixel PNG alpha

    AlphaBlend(dst, x, y, w, h, src, 0, 0, w, h, bf);
}
