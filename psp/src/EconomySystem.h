#pragma once
#include "types.h"

namespace ac {

class EconomySystem {
public:
    EconomyData data{};

    void initDefault();
    int getUpgradeCost(UpgradeKey key) const;
    uint8_t getMaxLevel(UpgradeKey key) const;
    const char* getUpgradeName(UpgradeKey key) const;
    bool buyUpgrade(UpgradeKey key);
    void addFare(int payout, int tip);
    void recordCancel();
    void spend(int amount);
};

} // namespace ac
