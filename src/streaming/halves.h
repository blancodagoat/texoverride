#pragma once

#include <functional>
#include <string>
#include <vector>

// A mod that is only half here: the file it brought, and the partner the game will miss or draw
// from its own copy instead.
struct Half {
    enum Kind {
        NoTexture,   // a clothing model whose texture exists nowhere
        StockHi,     // our model, but the game's own _hi copy takes over up close
        StockBase,   // our _hi model, but the game's own copy is drawn from further away
    };
    Kind kind;
    std::string have;
    std::string want;
};

// keys: every override's slot name, lowercase. gameHas: does the game (or the server) know this
// name: 1 yes, 0 no, -1 it could not be asked, which never leads to a warning. It is only asked
// about names that are not in keys.
std::vector<Half> findHalves(const std::vector<std::string>& keys,
                             const std::function<int(const std::string&)>& gameHas);
