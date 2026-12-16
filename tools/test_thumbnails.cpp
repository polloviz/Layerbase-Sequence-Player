// Unit tests of the pure parts of the timeline thumbnails (src/ThumbCore.h).
#include "ThumbCore.h"

#include <cstdio>
#include <cstdlib>

static int g_fail = 0;
#define CHECK(c) do { if (!(c)) { std::printf("FAIL line %d: %s\n", __LINE__, #c); ++g_fail; } } while (0)

static Image MakeImage(int w, int h, PixelType t, bool alpha = false, bool straight = false)
{
    Image img;
    img.width = w; img.height = h; img.type = t; img.hasAlpha = alpha; img.straightAlpha = straight;
    img.data.assign(size_t(w) * h * 4 * BytesPerChannel(t), 0);
    return img;
}

static thumb::ThumbPtr MakeThumb(size_t bytes, thumb::Thumb::State st = thumb::Thumb::State::Ready)
{
    auto t = std::make_shared<thumb::Thumb>();
    t->state = st; t->w = 1; t->h = 1; t->rgba.assign(bytes, 0);
    return t;
}

int main()
{
    // FitSize: height wins, width is capped
    { int w, h; thumb::FitSize(1920, 1080, 72, 216, w, h); CHECK(h == 72 && w == 128); }
    { int w, h; thumb::FitSize(4000, 1000, 72, 216, w, h); CHECK(w == 216 && h == 54); }
    { int w, h; thumb::FitSize(0, 0, 72, 216, w, h); CHECK(w == 72 && h == 72); }

    // TimelineMap: frame <-> x, filmstrip cells sit under their own frame
    {
        thumb::TimelineMap m{ 100.0f, 1000.0f, 100 };
        CHECK(m.cell() == 10.0f);
        CHECK(m.xOf(0) == 100.0f && m.xOf(100) == 1100.0f);
        CHECK(m.indexAt(99.0f) == 0 && m.indexAt(105.0f) == 0 && m.indexAt(115.0f) == 1 && m.indexAt(5000.0f) == 99);
        for (int i = 0; i < 100; ++i) CHECK(m.indexAt(m.centerOf(i)) == i);
        CHECK(m.frameOfCell(0, 10) == 5 && m.frameOfCell(9, 10) == 95);
        CHECK(m.frameOfCell(0, 1) == 50);
        thumb::TimelineMap one{ 0, 50.0f, 1 };
        CHECK(one.frameOfCell(0, 4) == 0 && one.frameOfCell(3, 4) == 0);
    }

    // BoxToFloat: averages, any type, straight alpha, non-finite values
    {
        Image img = MakeImage(4, 2, PixelType::U8);
        for (int i = 0; i < 4 * 2; ++i) { img.data[i * 4] = i < 4 ? 0 : 255; img.data[i * 4 + 3] = 255; }   // top row black, bottom red
        std::vector<float> out;
        thumb::BoxToFloat(img, 2, 1, out);
        CHECK(out.size() == 8);
        CHECK(std::abs(out[0] - 0.5f) < 1e-5f && std::abs(out[4] - 0.5f) < 1e-5f && out[3] == 1.0f);
        thumb::BoxToFloat(img, 4, 2, out);   // same size: copy
        CHECK(out[0] == 0.0f && std::abs(out[(4 * 1) * 4] - 1.0f) < 1e-5f);
        thumb::BoxToFloat(img, 8, 4, out);   // never reads outside: enlarging repeats pixels
        CHECK(out.size() == 8 * 4 * 4);
    }
    {
        Image img = MakeImage(2, 2, PixelType::F32);
        float* f = reinterpret_cast<float*>(img.data.data());
        for (int i = 0; i < 4; ++i) { f[i * 4] = 4.0f; f[i * 4 + 3] = 1.0f; }
        f[0] = std::numeric_limits<float>::infinity(); f[4] = std::nanf("");   // dropped to 0
        std::vector<float> out;
        thumb::BoxToFloat(img, 1, 1, out);
        CHECK(std::abs(out[0] - 2.0f) < 1e-5f);   // (0 + 0 + 4 + 4) / 4
    }
    {
        Image img = MakeImage(2, 1, PixelType::F16, true, true);   // straight alpha: transparent pixel carries garbage color
        half* h = reinterpret_cast<half*>(img.data.data());
        h[0] = 1.0f; h[1] = 1.0f; h[2] = 1.0f; h[3] = 0.0f;
        h[4] = 0.5f; h[5] = 0.5f; h[6] = 0.5f; h[7] = 1.0f;
        std::vector<float> out;
        thumb::BoxToFloat(img, 1, 1, out);
        CHECK(std::abs(out[0] - 0.25f) < 1e-3f && std::abs(out[3] - 0.5f) < 1e-3f);
    }
    {
        Image img = MakeImage(2, 2, PixelType::U16);
        uint16_t* u = reinterpret_cast<uint16_t*>(img.data.data());
        for (int i = 0; i < 16; ++i) u[i] = 65535;
        std::vector<float> out;
        thumb::BoxToFloat(img, 1, 1, out);
        CHECK(std::abs(out[0] - 1.0f) < 1e-5f);
    }
    // FloatToRgba8 clamps and cleans
    {
        const float px[8] = { -1.0f, 0.5f, 2.0f, 0.0f, std::nanf(""), 1.0f, 0.0f, 0.0f };
        std::vector<uint8_t> out;
        thumb::FloatToRgba8(px, 2, out);
        CHECK(out[0] == 0 && out[1] == 128 && out[2] == 255 && out[3] == 255 && out[4] == 0 && out[5] == 255 && out[7] == 255);
    }

    // Lru: budget, recency, remap
    {
        const size_t one = MakeThumb(1000)->bytes();
        thumb::Lru lru(one * 3);
        lru.put(1, MakeThumb(1000)); lru.put(2, MakeThumb(1000)); lru.put(3, MakeThumb(1000));
        CHECK(lru.size() == 3 && lru.bytes() == one * 3);
        CHECK(lru.get(1) != nullptr);   // 1 is now the most recent, 2 the oldest
        lru.put(4, MakeThumb(1000));
        CHECK(lru.size() == 3 && !lru.has(2) && lru.has(1) && lru.has(3) && lru.has(4));
        lru.put(3, MakeThumb(1000));    // replacing does not grow
        CHECK(lru.size() == 3 && lru.bytes() == one * 3);
        lru.put(9, MakeThumb(one * 10));   // bigger than the budget: it stays alone
        CHECK(lru.size() == 1 && lru.has(9));
        lru.setBudget(one);
        CHECK(lru.size() == 0 || lru.bytes() <= one);
        lru.clear();
        CHECK(lru.size() == 0 && lru.bytes() == 0);

        thumb::Lru r(one * 10);
        r.put(0, MakeThumb(100)); r.put(1, MakeThumb(100)); r.put(2, MakeThumb(100));
        r.put(3, MakeThumb(0, thumb::Thumb::State::Error));
        r.remap({ -1, 5, 0, 7 });   // old 0 gone, old 1 -> 5, old 2 -> 0, old 3 (error) dropped
        CHECK(r.size() == 2 && r.has(5) && r.has(0) && !r.has(1) && !r.has(7));
        CHECK(r.bytes() == 2 * MakeThumb(100)->bytes());
        r.put(6, MakeThumb(100));
        CHECK(r.get(5) != nullptr && r.get(6) != nullptr);
    }

    // Queue: urgent first, stale requests dropped, unservable ones kept
    {
        thumb::Queue q;
        q.set({ 5, 3, 1, 3 });
        CHECK(q.size() == 3);   // duplicate removed
        int i = -1;
        CHECK(q.take(i) && i == 5);
        q.set({ 3, 9 });        // 1 scrolled out of view
        CHECK(q.dropped() == 1 && !q.has(1) && q.size() == 2);
        CHECK(q.take(i, [](int f) { return f == 9; }) && i == 9);   // 3 is not servable now: stays queued
        CHECK(q.has(3));
        CHECK(!q.take(i, [](int) { return false; }));
        CHECK(q.take(i) && i == 3 && q.empty() && !q.take(i));
        q.set({ 1, 2 }); q.set({});
        CHECK(q.empty() && q.dropped() == 3);
    }

    if (g_fail) { std::printf("%d check(s) failed\n", g_fail); return 1; }
    std::printf("thumbnails: all checks passed\n");
    return 0;
}
