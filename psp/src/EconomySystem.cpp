#include "EconomySystem.h"
#include <cmath>

namespace ac {

static const char* UPG_NAMES[UPG_COUNT] = {
    "ENGINE", "BRAKES", "SUSPENSION", "TIRES",
    "CAPACITY", "COMFORT", "NAVIGATION", "RELIABILITY"
};
static const int UPG_BASE[UPG_COUNT] = {650, 520, 580, 480, 700, 620, 560, 600};
static const uint8_t UPG_MAX[UPG_COUNT] = {5, 5, 5, 5, 3, 5, 3, 5};

void EconomySystem::initDefault() {
    data.balance = 1450;
    data.totalEarned = 1450;
    data.completedTrips = 0;
    data.cancelledTrips = 0;
    data.rating = 4.7f;
    for (int i = 0; i < UPG_COUNT; ++i) data.upgrades[i] = 1;
}

int EconomySystem::getUpgradeCost(UpgradeKey key) const {
    return static_cast<int>(UPG_BASE[key] * std::pow(1.55f, static_cast<float>(data.upgrades[key] - 1)));
}

uint8_t EconomySystem::getMaxLevel(UpgradeKey key) const {
    return UPG_MAX[key];
}

const char* EconomySystem::getUpgradeName(UpgradeKey key) const {
    return UPG_NAMES[key];
}

bool EconomySystem::buyUpgrade(UpgradeKey key) {
    if (data.upgrades[key] >= UPG_MAX[key]) return false;
    int cost = getUpgradeCost(key);
    if (data.balance < cost) return false;
    data.balance -= cost;
    data.upgrades[key]++;
    return true;
}

void EconomySystem::addFare(int payout, int tip) {
    data.balance += payout + tip;
    data.totalEarned += payout + tip;
    data.completedTrips++;
    data.rating = data.rating * 0.92f + ((tip > 0) ? 5.0f : 4.3f) * 0.08f;
    if (data.rating > 5.0f) data.rating = 5.0f;
}

void EconomySystem::recordCancel() {
    data.cancelledTrips++;
    data.rating -= 0.08f;
    if (data.rating < 3.2f) data.rating = 3.2f;
}

void EconomySystem::spend(int amount) {
    if (amount > data.balance) data.balance = 0;
    else data.balance -= amount;
}

} // namespace ac
