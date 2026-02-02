#pragma once

#include <iostream>
#include <unordered_map>
#include <vector>
#include <thread>
#include <stdlib.h>
#include <string>
#include <filesystem>

#include "./steam/public/steam/steam_api.h"
#include "./steam/public/steam/steam_api_common.h"


class AchievementItem {
public:
    struct Stat {
        enum STAT_TYPE {
            INT_TYPE    = 0,
            FLOAT_TYPE  = 1,
        } type = INT_TYPE;
        float fVal = 0;
        int32_t iVal = 0;
        bool isValid = false;
        bool hasChanged = false;
    };

    struct Achievement {
        int32_t value = 0;
        bool hasChanged = false;
    };

    std::vector<std::string> notifyAchievements;


    AchievementItem(AppId_t appID) {
        this->appID = appID;
    }

    bool init() {
        if (getStats()) {
            inited = true;
            return true;
        }

        return false;
    }

    bool getStatsAgain() {
        return getStats();
    }

    bool getStat(const char* stat, int32_t*statInt) {
        if (!inited) return false;
        return SteamUserStats()->GetStat(stat, statInt);
    }

    bool getStat(const char* stat, float* statFloat) {
        if (!inited) return false;
        return SteamUserStats()->GetStat(stat, statFloat);
    }

    bool getAchievement(const char* stat, int32_t* val) {
        if (!inited) return false;
        bool bVal = false;
        if (SteamUserStats()->GetAchievement(stat, &bVal)) {
            *val = (int)bVal;
            return true;
        }
        return false;
    }

    bool setStat(const char* stat, float statFloat) {
        if (!inited) return false;
        return SteamUserStats()->SetStat(stat, statFloat);
    }

    bool setStat(const char* stat, int32_t statInt) {
        if (!inited) return false;
        return SteamUserStats()->SetStat(stat, statInt);
    }

    bool setStat(const char* name, Stat& theStat) {
        if (!inited) return false;
        if (theStat.type == Stat::INT_TYPE) return setStat(name, theStat.iVal);
        return setStat(name, theStat.fVal);
    }

    bool setAchievement(const char* name, int32_t val) {
        if (!inited) return false;
        if (val > 0) return SteamUserStats()->SetAchievement(name);
#ifndef NDEBUG
        std::cout << "Set achievement: " << name << " : " << val << "\n";
#endif // !NDEBUG

        return true;
    }

    bool clearEverything() {
        return SteamUserStats()->ResetAllStats(true);
    }

    bool send() {
        return SteamUserStats()->StoreStats();
    }

private:
    AppId_t appID;

    bool waitingForStats = false;
    bool waitingForProgress = false;
    bool inited = false;


    STEAM_CALLBACK(AchievementItem, onReceiveStats, UserStatsReceived_t);
    STEAM_CALLBACK(AchievementItem, onAchievementProgress, UserAchievementStored_t);

    bool getStats() {
        if (SteamUserStats() == nullptr) {
            return false;
        }

        waitingForStats = true;

        if (!SteamUserStats()->RequestCurrentStats()) {
            waitingForStats = false;
            return false;
        }

        auto timeStarted = std::chrono::system_clock::now();
        
        while (1) {
            SteamAPI_RunCallbacks();

            if (waitingForStats) {
                auto timePassed = std::chrono::system_clock::now() - timeStarted;
                if (std::chrono::duration_cast<std::chrono::seconds>(timePassed).count() > 10)
                    break;

                std::this_thread::sleep_for(std::chrono::milliseconds(5));
                continue;
            }
            break;
        }

        return true;
    }
};


void AchievementItem::onReceiveStats(UserStatsReceived_t* callback) {
    waitingForStats = false;
}

void AchievementItem::onAchievementProgress(UserAchievementStored_t* callback) {
    if (callback->m_nCurProgress >= callback->m_nMaxProgress) {
        notifyAchievements.push_back(callback->m_rgchAchievementName);
    }
}