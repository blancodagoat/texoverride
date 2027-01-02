#pragma once

#include <string>
#include <vector>

// Files the game opens by path instead of streaming by name: the sky, the shared graphics
// textures and the .dat files that say how things look. A slot claim cannot reach those, so they
// go in front of the game's own archives the way a FiveM mods folder package does.

// Where the game looks for a file of this name ("common/data/visualsettings.dat"), or nullptr when
// it is not one of ours. Lowercase name, no folder.
const char* gameFilePlace(const std::string& name);

struct GameFile { std::string place, full; bool prio = false; };
std::vector<GameFile> findGameFiles();                     // reads names only
// Copies the good ones to `stage` and removes what an earlier start left there. Returns how many
// ended up in each half of the tree.
struct Staged { int common = 0, platform = 0; };
Staged stageGameFiles(const std::string& stage, const std::vector<GameFile>& files);

// Three starts in a row that never finished loading with the same files: leave them out.
bool gameFilesMayLoad(const std::string& marker, const std::vector<GameFile>& files);

void connectGameFiles();   // Setup() only
void gameFilesLoaded();    // the first load finished, so these files are not what breaks the game
