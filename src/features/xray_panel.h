#pragma once

#include "core/types.h"
#include "features/mem_use.h"
#include <cstdint>
#include <string>
#include <vector>

// The x-ray panel with no game in it: whose copy a slot has in memory, and what goes where on
// the screen. xray.cpp feeds it and draws what comes out; tools/test_xray.cpp runs it offline.

// ---- whose copy is in memory ----
// The handle in a slot only says where the NEXT load will read from. What is in memory now was
// read through whatever handle the slot held when the load started, so that is what is kept.
// Call it with every look at the slot, before anything writes to it.
void trackCopy(Ov& ov, uint32_t which, uint32_t handle, uint32_t status);

// The slot was already in memory when we claimed it, so that copy cannot be ours.
void copyWasThereFirst(Ov& ov, uint32_t which);
bool copyIsNotYours(const Ov& ov, uint32_t which);   // what is in memory there was read from somebody else's file

Owner copyOwner(const Ov& ov);

// ---- the panel ----
struct XrayRow {
    Owner owner = Owner::Yours;
    std::string slot;          // collection/file.ext, or file.ext
    double mb = -1;            // graphics memory, -1 = not known
    int age = -1;              // seconds since it arrived in memory, -1 = was there already
};

struct XrayData {
    std::string version, key;
    double usedGb = 0, capGb = 0, yoursGb = 0;
    MemUse mem;                        // what fills it, from the last full count
    std::vector<float> history;        // 0..1 of the ceiling, oldest first
    bool claimed = false;
    int files = 0, held = 0, inMemory = 0, notYours = 0;
    int halfTotal = -1;                // -1 = the check has not run yet
    std::vector<XrayRow> rows;         // already sorted, at most kXrayRows
    std::vector<std::string> halves;   // file names, at most kXrayHalves
};

constexpr int kXrayRows = 16;
constexpr int kXrayHalves = 3;
constexpr int kXrayHistory = 60;

struct DrawCmd {
    bool rect = false;
    float x = 0, y = 0, w = 0, h = 0;   // text uses x, y and h (the font size)
    uint8_t rgba[4] = {};
    std::wstring text;
};

// Consolas: every character is 1126/2048 of the font size wide.
constexpr float kAdvance = 1126.0f / 2048.0f;

std::vector<DrawCmd> layoutXray(const XrayData& d, int screenW, int screenH);
