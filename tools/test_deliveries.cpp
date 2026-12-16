// Unit tests of the pure parts of the delivery queue (src/Deliveries.*): destination templates, unique names,
// collisions between jobs, with existing files and with source images, snapshot sharing and state names.
#include "Deliveries.h"

#include <cstdio>
#include <set>

static int g_fail = 0;
#define CHECK(c) do { if (!(c)) { std::printf("FAIL line %d: %s\n", __LINE__, #c); ++g_fail; } } while (0)

using namespace deliveries;

static NameContext Context()
{
    NameContext c;
    c.shot = L"shot_v003";
    c.version = L"v003";
    c.job = L"Review: H.264";
    c.codec = L"h264";
    c.width = 1920;
    c.height = 1080;
    c.date = L"2026-10-09";
    return c;
}

static void Templates()
{
    std::wstring out, bad;
    CHECK(ExpandTemplate(L"{shot}_{codec}_{width}x{height}", Context(), out, bad) && out == L"shot_v003_h264_1920x1080");
    CHECK(ExpandTemplate(L"out\\{SHOT}\\{Version}\\{date}", Context(), out, bad) && out == L"out\\shot_v003\\v003\\2026-10-09");
    CHECK(ExpandTemplate(L"{job}", Context(), out, bad) && out == L"Review_ H.264");   // a name cannot hold ':'
    CHECK(ExpandTemplate(L"{format}", Context(), out, bad) && out == L"h264");
    CHECK(ExpandTemplate(L"no tokens", Context(), out, bad) && out == L"no tokens");
    CHECK(ExpandTemplate(L"", Context(), out, bad) && out.empty());
    CHECK(!ExpandTemplate(L"{nope}", Context(), out, bad) && bad == L"{nope}");
    CHECK(!ExpandTemplate(L"abc{shot", Context(), out, bad) && bad == L"{shot");
    CHECK(!ExpandTemplate(L"abc}", Context(), out, bad));
    NameContext none = Context();
    none.version.clear();
    CHECK(ExpandTemplate(L"{shot}_{version}", none, out, bad) && out == L"shot_v003_");   // no version in the name: empty
    // A value cannot add a folder level.
    NameContext tricky = Context();
    tricky.job = L"..\\..\\evil/x";
    CHECK(ExpandTemplate(L"{job}", tricky, out, bad) && out.find(L'\\') == std::wstring::npos && out.find(L'/') == std::wstring::npos);
}

static void Names()
{
    CHECK(UniqueName(L"EXR", {}) == L"EXR");
    CHECK(UniqueName(L"EXR", { L"exr" }) == L"EXR 2");
    CHECK(UniqueName(L"EXR", { L"EXR", L"EXR 2" }) == L"EXR 3");
    CHECK(NormalizePath(L"C:\\A\\b\\..\\C.exr") == L"c:\\a\\c.exr");
    CHECK(NormalizePath(L"c:/a/c.exr") == L"c:\\a\\c.exr");
    CHECK(NormalizePath(L"C:\\Out\\") == L"c:\\out");
    CHECK(NormalizePath(L"").empty());
}

static void Collisions()
{
    const std::wstring a = L"c:\\out\\a.mp4", b = L"c:\\out\\b.mp4", frame = L"c:\\src\\shot.1001.exr";
    std::set<std::wstring> onDisk = { b };
    auto exists = [&](const std::wstring& p) { return onDisk.count(p) > 0; };
    std::unordered_set<std::wstring> sources = { frame };

    {   // clean
        const auto r = FindCollisions({ { 1, { a }, false }, { 2, { L"c:\\out\\c.mp4" }, false } }, sources, exists);
        CHECK(r.size() == 2 && r[0].empty() && r[1].empty());
    }
    {   // same output
        const auto r = FindCollisions({ { 1, { a }, false }, { 2, { a }, false } }, sources, exists);
        CHECK(r[0].size() == 1 && r[0][0].kind == CollisionKind::OtherJob && r[0][0].other == 2);
        CHECK(r[1].size() == 1 && r[1][0].kind == CollisionKind::OtherJob && r[1][0].other == 1);
    }
    {   // exists on disk, unless the job may replace it / resume
        auto r = FindCollisions({ { 1, { b }, false } }, sources, exists);
        CHECK(r[0].size() == 1 && r[0][0].kind == CollisionKind::ExistsOnDisk && r[0][0].path == b);
        r = FindCollisions({ { 1, { b }, true } }, sources, exists);
        CHECK(r[0].empty());
    }
    {   // a source image is never an allowed output
        auto r = FindCollisions({ { 1, { frame }, true } }, sources, exists);
        CHECK(r[0].size() == 1 && r[0][0].kind == CollisionKind::SourceImage);
    }
    {   // image sequences: one report per kind and job, however many frames overlap
        std::vector<std::wstring> f1, f2;
        for (int i = 0; i < 100; ++i) {
            f1.push_back(L"c:\\o\\f." + std::to_wstring(i) + L".exr");
            f2.push_back(L"c:\\o\\f." + std::to_wstring(i + 50) + L".exr");
        }
        const auto r = FindCollisions({ { 1, f1, false }, { 2, f2, false }, { 3, { L"c:\\o\\other.exr" }, false } }, sources, exists);
        CHECK(r[0].size() == 1 && r[1].size() == 1 && r[2].empty());
    }
    {   // a job lists itself once even when its own list repeats a file
        const auto r = FindCollisions({ { 1, { a, a }, false } }, sources, exists);
        CHECK(r[0].empty());
    }
}

static void Snapshots()
{
    std::vector<SnapshotPtr> pool;
    const auto x = InternSnapshot(pool, "grade: 1");
    const auto y = InternSnapshot(pool, "grade: 2");
    const auto x2 = InternSnapshot(pool, "grade: 1");
    CHECK(x == x2 && x != y && pool.size() == 2);
    std::vector<SnapshotPtr> distinct;
    const auto index = IndexSnapshots({ x, y, x2, y }, distinct);
    CHECK(distinct.size() == 2 && index == std::vector<int>({ 0, 1, 0, 1 }));
    // Equal text held by separate allocations is still one entry.
    const auto z = std::make_shared<const std::string>("grade: 1");
    const auto index2 = IndexSnapshots({ x, z }, distinct);
    CHECK(distinct.size() == 1 && index2 == std::vector<int>({ 0, 0 }));
}

static void States()
{
    for (int i = 0; i < 6; ++i) {
        JobState s;
        CHECK(ParseState(StateKey((JobState)i), s) && (int)s == i);
    }
    JobState s;
    CHECK(!ParseState("bogus", s));
}

int main()
{
    Templates();
    Names();
    Collisions();
    Snapshots();
    States();
    if (g_fail) { std::printf("%d failure(s)\n", g_fail); return 1; }
    std::printf("PASS deliveries: templates, names, collisions, snapshot sharing, states\n");
    return 0;
}
