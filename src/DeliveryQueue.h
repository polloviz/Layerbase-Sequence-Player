#pragma once
// The delivery queue: jobs prepared from the shot, each with its own output options and a snapshot of the look
// (grade, filters, masks, reframe, dither, color setup...) taken when it was added. See DeliveryUI.cpp (dialog and
// runner), DeliveryIO.cpp (the project section) and Deliveries.h (names, collisions, snapshot sharing).
#include "Deliveries.h"
#include "Export.h"
#include "ImageSequenceExport.h"
#include "Sequence.h"
#include "Settings.h"

#include <string>
#include <vector>

// Identity of a sequence for the jobs: lowercase folder and display name ("c:\\renders\\shot_v002.####.exr").
std::string DeliverySequenceKey(const Sequence& seq);

enum class DeliveryKind : int { Movie = 0, Images };

struct DeliveryJob {
    int id = 0;                        // stable within the queue
    std::string name;
    bool enabled = true;
    bool replaceExisting = false;      // movie: the file may be replaced; image sequence: resume (finished frames are kept)
    DeliveryKind kind = DeliveryKind::Movie;
    ExportOptions movie;               // outputPath unused: the destination is the template
    ImageSequenceOptions images;       // directory and prefix unused
    std::string destTemplate;          // movie: file path without extension; images: folder. Relative = to the sequence folder
    std::string prefixTemplate;        // images: file name prefix
    int firstNumber = 0, lastNumber = 0;   // range, in source frame numbers (inclusive)
    double sourceFps = 0;              // rate of the shot when the job was added
    int channel = 0;                   // ChannelMode of the viewer
    int frameWidth = 0, frameHeight = 0;   // size of the framed picture (reframe applied), before aspect crop and scale
    std::string sourceKey;             // the sequence the job belongs to
    deliveries::SnapshotPtr look;      // YAML text of the look, paths absolute; shared by identical jobs
    // Result of the last run
    deliveries::JobState state = deliveries::JobState::Prepared;
    std::string message;
    std::wstring output;               // movie file / image folder written
    double seconds = 0;
    float progress = 0;
};

// What the dialog shows about a job; recomputed when the queue changes and now and then (files appear on disk).
struct DeliveryView {
    int id = 0;
    std::wstring path, prefix;         // resolved destination (movie file / image folder and file prefix)
    std::string error;                 // a template that cannot be resolved
    bool otherSource = false;          // belongs to another sequence than the open one
    std::vector<deliveries::Collision> issues;
};

struct DeliveryQueue {
    std::vector<DeliveryJob> jobs;
    int nextId = 1;
    std::vector<deliveries::SnapshotPtr> pool;   // snapshots in use, for sharing
    // dialog
    bool openRequest = false, dialogOpen = false;
    int selected = -1;                 // index of the selected job
    int editing = -1;                  // id of the job whose options the export dialog is editing
    bool stopOnError = false;
    std::vector<DeliveryView> views;
    bool viewsDirty = true;
    double viewsAt = 0;
    // current look, as text, for the comparison with the snapshots
    std::string currentLook;
    bool currentLookValid = false;
    // runner
    bool running = false;
    std::vector<int> order;            // ids of the jobs of this run
    int pos = -1;                      // position in `order`
    int phase = 0;                     // 0 pick the next job, 1 let the new look settle, 2 start, 3 running
    int settle = 0;
    bool cancelAll = false, cancelJob = false;
    bool closeImageDialog = false;     // the progress window of an image job is still open when the queue ends
    double started = 0, jobStarted = 0;
    int runDone = 0, runFailed = 0, runCancelled = 0, runSkipped = 0;
    // what the user had before the run (restored when it ends)
    Settings savedSettings;
    int savedIn = 0, savedOut = 0, savedIndex = 0, savedChannel = 0, savedImageFirst = 0, savedImageLast = 0;
    double savedFps = 0;
    bool savedInOut = false;
    ExportOptions savedExport;
    ImageSequenceOptions savedImages;
    // command line
    bool cliRun = false, quitWhenDone = false;
    bool hooksPending = false;         // SP_TEST_QUEUE_* hooks wait for the first frame
    std::wstring reportPath;
    std::vector<std::string> report;
};
