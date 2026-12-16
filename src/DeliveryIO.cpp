#include "DeliveryIO.h"
#include "Platform.h"
#include "ProjectIO.h"

using namespace ProjectIO;

namespace DeliveryIO {

std::string LookText(const YAML::Node& look)
{
    YAML::Emitter e;
    e.SetFloatPrecision(9);
    e.SetDoublePrecision(17);
    e << look;
    return e.c_str();
}

YAML::Node LookNode(const std::string& text) { return YAML::Load(text); }

namespace {
constexpr size_t kMaxJobs = 1000, kMaxLooks = 1000;

std::string Text(const YAML::Node& n, const char* key, size_t maxLength)
{
    const std::string v = Read(n, key, std::string());
    Require(v.size() <= maxLength, std::string("Invalid delivery text: ") + key);
    return v;
}
}  // namespace

int Save(YAML::Node& doc, const DeliveryQueue& queue, const std::wstring& projectPath, const std::string& sourceKey)
{
    std::vector<const DeliveryJob*> jobs;
    for (const auto& j : queue.jobs)
        if (j.sourceKey == sourceKey && j.look) jobs.push_back(&j);
    if (jobs.empty()) return 0;
    std::vector<deliveries::SnapshotPtr> perJob, distinct;
    for (auto* j : jobs) perJob.push_back(j->look);
    const std::vector<int> index = deliveries::IndexSnapshots(perJob, distinct);
    auto rel = [&](const std::string& p) { return Relative(FromUtf8(p), projectPath); };
    doc["deliveryLooks"] = YAML::Node(YAML::NodeType::Sequence);
    for (const auto& text : distinct) {
        YAML::Node look = LookNode(*text);
        RewriteSnapshotPaths(look, rel);
        doc["deliveryLooks"].push_back(look);
    }
    doc["deliveries"] = YAML::Node(YAML::NodeType::Sequence);
    for (size_t i = 0; i < jobs.size(); ++i) {
        const DeliveryJob& j = *jobs[i];
        YAML::Node n;
        n["name"] = j.name;
        n["enabled"] = j.enabled;
        n["kind"] = j.kind == DeliveryKind::Movie ? "movie" : "images";
        n["state"] = deliveries::StateKey(j.state == deliveries::JobState::Running ? deliveries::JobState::Prepared : j.state);
        if (!j.message.empty()) n["message"] = j.message;
        if (!j.output.empty()) n["output"] = Relative(j.output, projectPath);
        n["look"] = index[i];
        n["destination"] = j.destTemplate;
        n["replace"] = j.replaceExisting;
        n["first"] = j.firstNumber;
        n["last"] = j.lastNumber;
        n["sourceFps"] = j.sourceFps;
        n["channel"] = j.channel;
        n["frameWidth"] = j.frameWidth;
        n["frameHeight"] = j.frameHeight;
        if (j.kind == DeliveryKind::Movie) {
            const ExportOptions& o = j.movie;
            n["codec"] = (int)o.codec;
            n["quality"] = (int)o.quality;
            n["hardware"] = o.hardware;
            n["alpha"] = o.alpha;
            n["premultiplied"] = o.premultiplied;
            n["scale"] = o.scalePercent;
            n["aspect"] = o.aspect;
            n["aspectBars"] = o.aspectBars;
            n["fps"] = o.fps;
            auto b = n["burnIn"];
            b["enabled"] = o.burnIn.enabled;
            b["name"] = o.burnIn.name;
            b["frame"] = o.burnIn.frame;
            b["timecode"] = o.burnIn.timecode;
            b["date"] = o.burnIn.date;
            b["text"] = o.burnIn.text;
            if (ExportCodecIsAnimated(o.codec)) n["animated"] = SerializeAnimated(o.anim);
        } else {
            const ImageSequenceOptions& o = j.images;
            n["prefix"] = j.prefixTemplate;
            n["format"] = (int)o.format;
            n["linear"] = o.linear;
            n["alpha"] = o.alpha;
            n["premultiplied"] = o.premultiplied;
            n["sourceNumbers"] = o.sourceNumbers;
            n["startNumber"] = o.startNumber;
            n["padding"] = o.padding;
            n["resume"] = o.resume;
        }
        doc["deliveries"].push_back(n);
    }
    return (int)jobs.size();
}

void Load(const YAML::Node& doc, const std::wstring& projectPath, const std::string& sourceKey, DeliveryQueue& queue)
{
    queue.jobs.clear();
    const YAML::Node list = doc["deliveries"], looks = doc["deliveryLooks"];
    if (!list) return;
    Require(list.IsSequence() && list.size() <= kMaxJobs, "Invalid delivery queue");
    Require(looks && looks.IsSequence() && looks.size() <= kMaxLooks, "Invalid delivery looks");
    auto resolve = [&](const std::string& p) { return NormalizeAbsolute(ToUtf8(Resolve(p, projectPath))); };
    std::vector<deliveries::SnapshotPtr> snapshots;
    for (size_t i = 0; i < looks.size(); ++i) {
        YAML::Node look = looks[i];
        Require(look.IsMap() && look["filters"] && look["filters"].IsMap() && look["edit"] && look["edit"].IsMap(), "Invalid delivery look");
        Require(!look["stack"] || (look["stack"].IsSequence() && look["stack"].size() <= 128), "Invalid delivery look");
        Filters(look["filters"]);   // ranges of every parameter
        RewriteSnapshotPaths(look, resolve);
        snapshots.push_back(deliveries::InternSnapshot(queue.pool, LookText(look)));
    }
    std::vector<std::string> names;
    for (size_t i = 0; i < list.size(); ++i) {
        const YAML::Node n = list[i];
        Require(n.IsMap(), "Invalid delivery");
        DeliveryJob j;
        j.id = queue.nextId++;
        j.sourceKey = sourceKey;
        j.name = Text(n, "name", 256);
        Require(!j.name.empty(), "Delivery without a name");
        j.enabled = Read(n, "enabled", true);
        j.replaceExisting = Read(n, "replace", false);
        const std::string kind = Read(n, "kind", std::string());
        Require(kind == "movie" || kind == "images", "Invalid delivery kind");
        j.kind = kind == "movie" ? DeliveryKind::Movie : DeliveryKind::Images;
        const std::string state = Read(n, "state", std::string("prepared"));
        Require(deliveries::ParseState(state, j.state), "Invalid delivery state");
        j.message = Text(n, "message", 4096);
        const std::string output = Text(n, "output", 32768);
        j.output = output.empty() ? std::wstring() : Resolve(output, projectPath);
        const int look = Number(n, "look", -1, 0, 1000000);
        Require(look >= 0 && look < (int)snapshots.size(), "Delivery refers to a missing look");
        j.look = snapshots[look];
        j.destTemplate = Text(n, "destination", 32768);
        Require(!j.destTemplate.empty(), "Delivery without a destination");
        j.firstNumber = Number(n, "first", 0, -1e9, 1e9);
        j.lastNumber = Number(n, "last", 0, -1e9, 1e9);
        Require(j.firstNumber <= j.lastNumber, "Reversed delivery range");
        j.sourceFps = Number(n, "sourceFps", 0.0, 0, 1000);
        j.channel = Number(n, "channel", 0, 0, 5);
        j.frameWidth = Number(n, "frameWidth", 0, 0, 65536);
        j.frameHeight = Number(n, "frameHeight", 0, 0, 65536);
        if (j.kind == DeliveryKind::Movie) {
            ExportOptions& o = j.movie;
            o.codec = (ExportCodec)Number(n, "codec", 0, 0, (int)ExportCodec::Count - 1);
            o.quality = (ExportQuality)Number(n, "quality", 0, 0, 2);
            o.hardware = Read(n, "hardware", false);
            o.alpha = Read(n, "alpha", false);
            o.premultiplied = Read(n, "premultiplied", false);
            o.scalePercent = Number(n, "scale", 100, 1, 100);
            o.aspect = Number(n, "aspect", 0, 0, AspectCount() - 1);
            o.aspectBars = Read(n, "aspectBars", false);
            o.fps = Number(n, "fps", 30.0, 1, 240);
            const auto b = n["burnIn"];
            if (b) {
                Require(b.IsMap(), "Invalid burn-in");
                o.burnIn.enabled = Read(b, "enabled", false);
                o.burnIn.name = Read(b, "name", true);
                o.burnIn.frame = Read(b, "frame", true);
                o.burnIn.timecode = Read(b, "timecode", false);
                o.burnIn.date = Read(b, "date", false);
                o.burnIn.text = Text(b, "text", 256);
            }
            if (n["animated"]) {
                double fps = 0;
                int scale = 0;
                std::string error;
                Require(ParseAnimated(Text(n, "animated", 1024), o.anim, fps, scale, error), error);
            }
            o.width = j.frameWidth;
            o.height = j.frameHeight;
        } else {
            ImageSequenceOptions& o = j.images;
            j.prefixTemplate = Text(n, "prefix", 1024);
            Require(!j.prefixTemplate.empty(), "Delivery without a file name prefix");
            o.format = (ImageExportFormat)Number(n, "format", 0, 0, 3);
            o.linear = Read(n, "linear", false);
            o.alpha = Read(n, "alpha", true);
            o.premultiplied = Read(n, "premultiplied", false);
            o.sourceNumbers = Read(n, "sourceNumbers", true);
            o.startNumber = Number(n, "startNumber", 1, -1000000, 100000000);
            o.padding = Number(n, "padding", 4, 1, 12);
            o.resume = Read(n, "resume", false);
        }
        queue.jobs.push_back(std::move(j));
    }
}

}  // namespace DeliveryIO
