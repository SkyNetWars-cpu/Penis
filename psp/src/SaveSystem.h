#pragma once
#include "types.h"

namespace ac {

class SaveSystem {
public:
    bool load(EconomyData& outData) const;
    bool save(const EconomyData& data) const;
};

} // namespace ac
