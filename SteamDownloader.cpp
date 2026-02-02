#define _CRT_SECURE_NO_WARNINGS     // Disable deprecation for SteamAPI

#include <iostream>
#include <vector>
#include <thread>
#include <chrono>
#include <stdlib.h>
#include <codecvt>
#include <string>
#include <sstream>
#include <filesystem>
#include <fstream>
#include <unordered_map>
#include <regex>

#include "./steam/public/steam/steam_api.h"
#include "./steam/public/steam/steam_api_common.h"

#include "stringfuncs.h"
#include "workshopItem.h"
#include "achievementItem.h"

#include "process.h"
#include "rpc.h"


#ifdef WIN32
    #include <Windows.h>
    #include <shlobj.h>
    #include <objbase.h>
#endif


typedef std::vector<std::unique_ptr<WorkshopItem>> WorkshopItemList;

#define                     SHOULD_MIGRATE_SAVES       1                            // Define to enable save migration from local to steam cloud folders
#define                     SHOULD_GET_WORKSHOP_ITEMS  1                            // Define to enable workshop item downloading, and workshop file writing

constexpr AppId_t           STEAM_APP_ID = 1592280;                                 // Game App ID, set to your Steam ID
const char*                 STEAM_CLIENT_VERSION_STAT   = "client_version";         // Stat name to track client version, see g_clientVersion.  This is an integer stat defined in Steamworks
const char*                 GAME_NAME                   = "Selaco";                 // Game name for debug info
const char*                 GZDOOM_GAME_NAME            = "selaco-ea";              // Game name EXACTLY as it is defined in Selaco/GZDoom/UZDoom. This will need to match for save file migration etc.
const std::wstring          GZDOOM_GAME_NAME_L          = L"selaco-ea";             // Game name EXACTLY as it is defined in Selaco/GZDoom/UZDoom. This will need to match for save file migration etc.

#ifndef __linux__
const char*                 GAME_EXE_NAME               = "Selaco.exe";             // Game executable name
#else
const char*                 GAME_EXE_NAME               = "Selaco.x86_64";          // Game executable name under Linux
#endif

AccountID_t                 g_steamAccountID;
CSteamID                    g_steamUserID;

const int                   g_clientVersion = 6;            // If this doesn't match Steam, stats and achievements are reset! See STEAM_CLIENT_VERSION_STAT
std::string                 g_installPath;                  // Steam install path for Selaco
WorkshopItemList            g_workshopSubscriptions;        // List of active subscriptions

long long                   rpcTimeoutTime = 30000;         // MS required to timeout client
bool                        usingLocal = false;             // Using local install path instead of steam path

const char*                 g_gameEXENames[]                = { "Selaco.exe", "SELACO.exe", "Selaco.x86_64" };
const char*                 g_requiredPK3Names[]            = { "gzdoom.pk3" };

const char*                 g_workshopConfigFileName        = "workshop.txt";       // This file will be generated with a list of available subscription mods (PK3 files)
const char*                 g_workshopConfigLocation        = "Mods";               // Location of workshop.txt and workshop mod files, relative to install path


// Note: Don't include achievements that are set automatically
// Only achievements that need to be manually triggered should be here
const char* g_achievementList[] = {
    "HEADSHOT_EXAMPLE",
    "FIRST_BLOOD_EXAMPLE",
    "UNSTOPPABLE_EXAMPLE",
    "GODLIKE_EXAMPLE",
    "SOME_OTHER_ACHIEVEMENT"
};


const std::unordered_map<std::string, AchievementItem::Stat::STAT_TYPE> g_statList = {
    { "client_launches",    AchievementItem::Stat::INT_TYPE },
    { "player_footsteps",   AchievementItem::Stat::INT_TYPE },
    { "player_kills",       AchievementItem::Stat::INT_TYPE },
    { "total_playtime",     AchievementItem::Stat::FLOAT_TYPE },
    { "highest_combo",      AchievementItem::Stat::INT_TYPE }
};



#ifdef WIN32
static void showConsoleWindow(bool show, bool focus = false) {
    HWND wnd = GetConsoleWindow();
    Sleep(1);
    HWND owner = GetWindow(wnd, GW_OWNER);
    if (owner == NULL) {
        ShowWindow(wnd, show ? SW_SHOW : SW_HIDE);   // Windows 10
        ShowWindow(wnd, show ? SW_SHOW : SW_HIDE);
    }
    else {
        ShowWindow(owner, show ? SW_SHOW : SW_HIDE); // Windows 11
        ShowWindow(owner, show ? SW_SHOW : SW_HIDE);
    }
}
#else
static void showConsoleWindow(bool show, bool focus = false) { }
#endif




bool initSteam() {
    std::cout << "Starting up Steam API...\n";

    SteamErrMsg errMsg;
    auto initResult = SteamAPI_InitEx(&errMsg);

    if (initResult != k_ESteamAPIInitResult_OK) {
        std::cout << "Error: Failed to initialize Steam API:\n\t" << errMsg << "\n";
        usingLocal = true;
        return false;
    }

    g_steamUserID = SteamUser()->GetSteamID();
    g_steamAccountID = g_steamUserID.GetAccountID();

    char buff[1024];
    if (SteamApps()->GetAppInstallDir(STEAM_APP_ID, buff, 1024)) {
        g_installPath = buff;
    }
    else {
        std::cout << "Error: Could not determine " << GAME_NAME << " install folder!\n";
    }

    // Check if this application resides in the GZDOOM/Selaco folder and set install path to there
    bool foundOneEXE = false;
    bool foundAllPK3 = true;
    for (auto exeName : g_gameEXENames) {
        if (std::filesystem::exists(std::string("./") + exeName)) {
            foundOneEXE = true;
            break;
        }
    }

    for (auto pk3Name : g_requiredPK3Names) {
        if (!std::filesystem::exists(std::string("./") + pk3Name)) {
            foundAllPK3 = false;
            break;
        }
    }

    if (foundOneEXE && foundAllPK3) {
        // Determine if local only if the path doesn't match the install dir
        auto absolutePath = std::filesystem::absolute("./");

        if (!std::filesystem::equivalent(absolutePath, g_installPath)) {
            g_installPath = absolutePath.string();
            usingLocal = true;
            std::cout << "Using local install path: " << g_installPath << "\n";
        }
        else {
            std::cout << "Using steam install path: " << g_installPath << "\n";
        }
    }
    else {
        std::cout << "Using steam install path: " << g_installPath << "\n";
    }

    std::cout << "Welcome " << SteamFriends()->GetPersonaName() << "\n";

    if(SteamUtils()->IsSteamRunningOnSteamDeck()) {
        std::cout << "Steam Deck detected!\n";
    }

    if (!SteamUser()->BLoggedOn()) {
        std::cout << "\nYou are currently offline.\n";
    }

    return true;
}


void deInitSteam() {
    std::cout << "Finished.\n";
    SteamAPI_Shutdown();
}


void getSubscriptions(bool debug = false) {
    if(debug)
        std::cout << "Getting Steam Subscriptions for " << STEAM_APP_ID << "...\n";

    int32 itemCount = SteamUGC()->GetNumSubscribedItems();
    std::vector<PublishedFileId_t> subscribedItems;
    g_workshopSubscriptions.clear();

    if (debug)
        std::cout << "\tFound " << itemCount << " items. \n\tGetting list...\n";

    if (itemCount > 0) {
        subscribedItems.resize(itemCount);
        SteamUGC()->GetSubscribedItems(subscribedItems.data(), itemCount);

        g_workshopSubscriptions.reserve(itemCount);
        for (auto id : subscribedItems) {
            g_workshopSubscriptions.push_back(std::make_unique<WorkshopItem>(STEAM_APP_ID, id));
        }

        if (debug && itemCount) {
            std::cout << "Subscriptions:\n";

            for (auto& sub : g_workshopSubscriptions) {
                std::cout << "\t- " << sub->getInstallPath() << " : " << (sub->isInstalled() ? " Installed" : " Not Installed") << "\n";
            }
        }
    }   
}


void downloadSubscriptions() {
    if (g_workshopSubscriptions.size() == 0) {
        std::cout << "No Workshop subscriptions found!\n";
        return;
    }

    bool isDownloading = false;

    for (auto& item : g_workshopSubscriptions) {
        if (!item->isInstalled() || item->isOutOfDate() || item->getPK3Path().empty()) {
            std::cout << "Downloading #" << item->getID() << "...\n";
            item->startDownloading();
            isDownloading = true;
        }
        else {
            std::filesystem::path pk3(item->getPK3Path());
            std::cout << "#" << item->getID() << " : " << pk3.filename() << " is already Installed...\n";
        }
    }

    if (isDownloading) {
        showConsoleWindow(true);
    }

    while (!g_workshopSubscriptions.empty()) {
        SteamAPI_RunCallbacks();

        bool isStillProcessing = false;
        for (auto& item : g_workshopSubscriptions) {
            if (item->isDownloading() || item->isWaiting()) {
                isStillProcessing = true;
                break;
            }
        }

        if (!isStillProcessing) break;
        
        std::this_thread::sleep_for(std::chrono::milliseconds(5));
    }

    if (isDownloading) {
        showConsoleWindow(false);
    }
}


void writeConfigFile() {
    // Make sure Mods folder exists
    const std::string modsPath = g_installPath + "/" + g_workshopConfigLocation;
    const std::string workshopPath = g_installPath + "/" + g_workshopConfigLocation + "/Workshop";

    // Verify and remove WORKSHOP folder
    if (std::filesystem::exists(workshopPath)) {
        // Remove workshop path
        if (!std::filesystem::remove_all(workshopPath)) {
            std::cout << "Could not clear WORKSHOP directory. Possible permission error?\n";
            return;
        }
    }

    if (!std::filesystem::exists(modsPath)) {
        if (!std::filesystem::create_directory(modsPath)) {
            std::cout << "Error: Could not create MODS directory. Possible permission error?\nMods will not be loaded at launch.\n";
            return;
        }
    }

    // Write file in mods folder
    std::ofstream stream;
    stream.open(modsPath + "/" + g_workshopConfigFileName);
    if (!stream.is_open()) {
        std::cout << "Error: Could not write workshop config file! Mods will not be loaded at launch.\n";
        return;
    }

    // First line, write Steam install path
    stream << g_installPath << "\n";

    // Write each mod PK3 location as the full system path
    for (const auto& item : g_workshopSubscriptions) {
        const std::string& path = item->getPK3Path();
        if (!path.empty()) {
            stream << path << "\n";
        }
    }

    stream.close();
}


void copyWorkshopFiles() {
    // Make sure Mods folder exists
    const std::string modsPath = g_installPath + "/" + g_workshopConfigLocation;
    const std::string workshopPath = g_installPath + "/" + g_workshopConfigLocation + "/Workshop";
    const std::string txtPath = modsPath + "/" + g_workshopConfigFileName;

    // Verify MODS folder
    if (!std::filesystem::exists(modsPath)) {
        if (!std::filesystem::create_directory(modsPath)) {
            std::cout << "Error: Could not create " << g_workshopConfigLocation << " directory. Possible permission error?\nMods will not be loaded at launch.\n";
            return;
        }
    }

    // Verify and remove WORKSHOP folder
    if (std::filesystem::exists(workshopPath)) {
        // Remove workshop path
        if (!std::filesystem::remove_all(workshopPath)) {
            std::cout << "Could not clear WORKSHOP directory. Possible permission error?\n";
            return;
        }
    }

    // Now create empty WORKSHOP folder
    if (!std::filesystem::exists(workshopPath)) {
        if (!std::filesystem::create_directory(workshopPath)) {
            std::cout << "Error: Could not create WORKSHOP directory. Possible permission error?\nMods will not be loaded at launch.\n";
            return;
        }
    }

    // Delete any workshop.txt file
    std::filesystem::remove(txtPath);

    const std::filesystem::path relativeWorkshopPath = std::filesystem::relative(workshopPath, g_installPath);

    // Copy files
    for (const auto& item : g_workshopSubscriptions) {
        std::filesystem::path pk3(item->getPK3Path());
        std::filesystem::path destPath = std::filesystem::path(workshopPath) / pk3.filename();
        
        std::cout << "Copying " << pk3.filename() << " to " << relativeWorkshopPath << "...\n";
        std::error_code ec;
        if (!std::filesystem::copy_file(pk3, destPath, std::filesystem::copy_options::overwrite_existing, ec)) {
            if(ec == std::errc::no_such_file_or_directory) std::cout << "Warning: " << pk3.string() << " could not be found!\n";
            else std::cout << "Warning: " << pk3.string() << " could not be copied!\n";
        }
    }
}


bool justLaunchGame(bool debug, const std::vector<std::string> &args) {
    bool launched = launchGame( GAME_EXE_NAME, args, debug);
    if (!launched) return false;

    std::cout << GAME_NAME << " Launched!\n";

    // Keep the window alive, mostly so users can see the connection failed without the console window just going poof
#ifndef __linux__
    while (isGameRunning()) {
        std::this_thread::sleep_for(std::chrono::milliseconds(100));
    }
#endif

    return true;
}


void downloadAchievementsAndLaunchGame(bool debug, const std::vector<std::string> &args) {
    std::unordered_map<std::string, AchievementItem::Stat> allStats;
    std::unordered_map<std::string, AchievementItem::Achievement> allAchievements;

    AchievementItem ach(STEAM_APP_ID);

    bool canTrack = true;

    if (!ach.init()) {
        std::cout << "Error: Could not initialize stats and achievements\n";
        canTrack = false;
    }

    // Start the RPC
    rpcInit();
    if (!startRPC()) {
        showConsoleWindow(true);
        std::cout << "Error: Could not initialize RPC\n";
        canTrack = false;
    }

    // First check client version and reset if it doesn't match
    int cVersion = 0;
    if (canTrack && ach.getStat(STEAM_CLIENT_VERSION_STAT, &cVersion)) {
        if (cVersion != g_clientVersion) {
            cVersion = g_clientVersion;
            if (!ach.clearEverything()) {
                std::cout << "Failed to adjust stats as required\n";
                canTrack = false;
            }
            else {
                if (!ach.getStatsAgain() || !ach.setStat(STEAM_CLIENT_VERSION_STAT, cVersion)) {
                    std::cout << "Failed to re-init stats after adjustments\n";
                }
            }
        }
    }


    if (canTrack) {
        // Create stat containers
        for (const auto& [k, v] : g_statList) {
            allStats[k] = { v };
        }

        // Create achievement containers
        for (const char* achName : g_achievementList) {
            allAchievements[achName] = { 0, false };
        }

        // Retrieve stat details
        for (auto& [name, theStat] : allStats) {
            bool success = theStat.type == AchievementItem::Stat::INT_TYPE ?
                ach.getStat(name.c_str(), &theStat.iVal) :
                ach.getStat(name.c_str(), &theStat.fVal);

#ifndef NDEBUG
            std::cout << "Initial stat: " << name << " : ";
            if (theStat.type == AchievementItem::Stat::INT_TYPE) std::cout << theStat.iVal;
            else std::cout << theStat.fVal;
            std::cout << "\n";
#endif
            if (!success) {
                std::cout << "Failed to get stat " << name << " from Steam. It will not be tracked.\n";
            }
            else {
                theStat.isValid = true;
            }
        }


        // Retrieve achievement details
        for (auto& [name, theAch] : allAchievements) {
            bool success = ach.getAchievement(name.c_str(), &theAch.value);

#ifndef NDEBUG
            std::cout << "Initial achievement: " << name << " : " << theAch.value << "\n";
#endif
            if (!success) {
                std::cout << "Failed to get achievement " << name << " from Steam. It will not be tracked.\n";
            }
        }

        // Increase client launches
        allStats["client_launches"].iVal++;
        ach.setStat("client_launches", allStats["client_launches"]);
    }

    if (!canTrack) {
        std::cout << "Stats will not be tracked this session.\n";
    }

    // Launch Selaco
    if (!launchGame(GAME_EXE_NAME, args, debug)) {
        // Delete temporary stat file
        showConsoleWindow(true, true);
    }
    else if (!debug) {
        showConsoleWindow(false);
    }

    // Send initial launches
    ach.send();

    auto lastUpdate = std::chrono::steady_clock::now();
    auto lastCheck = std::chrono::steady_clock::now();
    auto lastKeepAlive = std::chrono::steady_clock::now();
    bool hasChanged = false;
    bool hasAchievements = false;
    bool hasClient = false;
    bool hasSentData = false;
    int failureCount = 400;

    // Periodically check for changes to stat file
    if(isGameRunning()) while (canTrack && failureCount > 0) {
        auto checkTimer = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - lastCheck);
        auto keepAliveTimer = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - lastKeepAlive);

        // Listen for connection
        if (!hasClient) {
            if (rpcWaitForConnection()) {
                hasClient = true;
                lastKeepAlive = std::chrono::steady_clock::now();
                std::cout << "Client connected.\n";
                continue;
            } else {
                std::this_thread::sleep_for(std::chrono::milliseconds(100));
            }
        } else if (!isGameRunning() || checkTimer.count() > 200 || !hasSentData) {
            if (hasSentData) {
                // Dequeue achievement notifications and send to client
                SteamAPI_RunCallbacks();
                bool hasSentAch = true;
                for (const auto& achName : ach.notifyAchievements) {
                    std::string title = SteamUserStats()->GetAchievementDisplayAttribute(achName.c_str(), "name");
                    StatPacket pack;
                    pack.type = 6;
                    memset(pack.name, 0, 64);
                    strncpy(pack.name, title.c_str(), 63);
                    *pack.data = (int32)0;

                    if (!writeRPC(&pack, sizeof(StatPacket))) {
                        std::cout << "Failed to write achievement notification\n";
                        hasSentAch = false;
                        break;
                    }

#ifndef NDEBUG
                    std::cout << "Achievement notif sent: " << title << "\n";
#endif // !NDEBUG

                }
                if(hasSentAch) ach.notifyAchievements.clear();
            }
            

            // Read any new stats coming in from the pipe
            StatPacket p;
            while (readRPC(&p, sizeof(StatPacket))) {
                p.name[63] = '\0'; // Ensure terminator
                std::string name(p.name);
                lastKeepAlive = std::chrono::steady_clock::now();   // Any input counts as a keepalive

                if(p.type == STAT_PACKET_REQUEST_DB) {
                    bool allSent = true;

                    if(debug)
                        std::cout << "Sending database to client...\n";

                    // Send database to new client
                    for (auto& [name, theStat] : allStats) {
                        StatPacket pack;
                        pack.type = (char)theStat.type;
                        strncpy(pack.name, name.c_str(), 64);
                        if (theStat.type == AchievementItem::Stat::INT_TYPE) memcpy(&pack.data, &theStat.iVal, 4);
                        else memcpy(&pack.data, &theStat.fVal, 4);

                        if (!writeRPC(&pack, sizeof(StatPacket))) {
                            std::cout << "Failed to write initial stat database\n";
                            allSent = false;
                            break;
                        }
                    }

                    for (auto& [name, theAch] : allAchievements) {
                        StatPacket pack;
                        pack.type = 3;
                        strncpy(pack.name, name.c_str(), 64);
                        memcpy(&pack.data, &theAch.value, 4);

                        if (!writeRPC(&pack, sizeof(StatPacket))) {
                            std::cout << "Failed to write initial achievements database\n";
                            allSent = false;
                            break;
                        }
                    }

                    if(!allSent) {
                        stopRPC();
                    } else {
                        hasSentData = true;
                    }

                    #ifndef NDEBUG
                        std::cout << "Sent initial data to client!\n";
                    #endif
                } else if (p.type == STAT_PACKET_ACHIEVEMENT) {
                    if(debug)
                        std::cout << "Receiving achievement: " << name << " : " << *(reinterpret_cast<int32*>(p.data)) << "\n";
                    
                    // Achievement
                    if (auto res = allAchievements.find(name); res != allAchievements.end()) {
                        int i = *(reinterpret_cast<int32*>(p.data));
                        if (i > 0) {
                            res->second.value = true;
                            hasAchievements = true;
                            ach.setAchievement(name.c_str(), i);
                            hasChanged = true;
                            #ifndef NDEBUG
                                std::cout << "Received achievement: " << name << " " << i << "\n";
                            #endif
                        }
                    }
                }
                else if(p.type == STAT_PACKET_INT_TYPE || p.type == STAT_PACKET_FLOAT_TYPE) {
                    if(debug) {
                        std::cout << "Receiving stat: " << name << " : ";
                        if(p.type == STAT_PACKET_INT_TYPE) std::cout << *(reinterpret_cast<int32*>(p.data)) << "\n";
                        else  std::cout << *(reinterpret_cast<float*>(p.data)) << "\n";
                    }

                    // Stat
                    if (auto res = allStats.find(name); res != allStats.end()) {
                        if (res->second.type == AchievementItem::Stat::INT_TYPE && p.type == STAT_PACKET_INT_TYPE) {
                            res->second.iVal = *(reinterpret_cast<int32*>(p.data));
                            res->second.hasChanged = true;
                            ach.setStat(name.c_str(), res->second);
                            hasChanged = true;
#ifndef NDEBUG
                            std::cout << "Received Stat: " << name << " " << res->second.iVal << "\n";
#endif
                        } else if (res->second.type == AchievementItem::Stat::FLOAT_TYPE && p.type == STAT_PACKET_FLOAT_TYPE) {
                            res->second.fVal = *(reinterpret_cast<float*>(p.data));
                            res->second.hasChanged = true;
                            ach.setStat(name.c_str(), res->second);
                            hasChanged = true;
#ifndef NDEBUG
                            std::cout << "Received Stat: " << name << " " << res->second.fVal << "\n";
#endif
                        }
                    }
                } else if(p.type != STAT_PACKET_KEEPALIVE) {
                    if(debug)
                        std::cout << "Receiving Nonsense: " << name << "\n";
                }
            }

            // If there are changes and we have waited a minute since the last send, try again
            // Also try always if there are pending achievements
            if ((hasChanged && std::chrono::steady_clock::now() - lastUpdate > std::chrono::milliseconds(30000)) || hasAchievements) {
                if (ach.send()) {
                    lastUpdate = std::chrono::steady_clock::now();
                    hasChanged = false;
                    hasAchievements = false;
#ifndef NDEBUG
                    std::cout << "Sent to steam!\n";
#endif
                }
                else {
#ifndef NDEBUG
                    std::cout << "Tried to send achievements to steam, rejected for now.\n";
#endif
                }
            }

            if(!isGameRunning()) break;

            lastCheck = std::chrono::steady_clock::now();
        }


        if(!isGameRunning()) break;

        
        // If we lost the connection, restart it
        if (!isRPCConnected()) {
            failureCount--;

            if(hasClient) {
                hasClient = false;
                std::cout << "Restarting RPC to Client...\n";
            }
            startRPC();
        } else {
            // Make sure we still have a client
            if(!checkRPCClient()) {
                if(hasClient) {
                    hasClient = false;
                    std::cout << "Client appears to be gone...\n";
                }
                failureCount--;
            } else {
                failureCount = 100;

                if(rpcTimeoutTime >= 0 && keepAliveTimer.count() > rpcTimeoutTime) {
                    hasClient = false;
                    rpcTimeoutClient();
                    std::cout << "Client has timed out...\n";
                }
            }
        }

        std::this_thread::sleep_for(std::chrono::milliseconds(5));
    }
    
    if(failureCount == 0) {
        std::cout << "Ending connection due to timeout.\n";
        if(isGameRunning()) {
            std::cout << "Stats and Achievements will no longer be tracked this session.\n";
        }
    }

    // If game has closed, check for changes again
    for (auto& [name, theStat] : allStats) {
        if (theStat.hasChanged) ach.setStat(name.c_str(), theStat);
    }

    stopRPC();
}



bool backupSave(std::filesystem::path source) {
    std::filesystem::path backupPath = source.parent_path() / "backup";
    std::filesystem::path newPath = backupPath / source.filename();

    // Make sure backup folder exists
    if (!std::filesystem::exists(backupPath)) {
        // Try creating backup path
        if (!std::filesystem::create_directory(backupPath)) {
            std::wcout << "Couldn't create backup folder to backup saves.\n\t" << backupPath.wstring() << "\n";
            return false;
        }
    }

    // Copy the source into the backup path, only if newer
    try {
        std::filesystem::copy_file(source, newPath, std::filesystem::copy_options::update_existing);
    }
    catch (std::filesystem::filesystem_error& e) {
        std::wcout << "Failed to make backup. Copy failed: " << e.what() << "\n\tDestination: " << newPath.wstring() << "\n";
        return false;
    }

    return true;
}


// Only rename file if it doesn't conform to the new format
bool migrateLocalSave(std::filesystem::path source) {
    std::wstring destFilename = source.filename().wstring();

    try {
        static const std::wregex saveRep(L"(^save)(\\d+\\.zds$)", std::regex_constants::icase);
        destFilename = std::regex_replace(destFilename, saveRep, L"save_manual$2");

        static const std::wregex autoRep(L"(^auto)(\\d+\\.zds$)", std::regex_constants::icase);
        destFilename = std::regex_replace(destFilename, autoRep, L"autosave$2");

        static const std::wregex quickRep(L"(^quick)(\\d+\\.zds$)", std::regex_constants::icase);
        destFilename = std::regex_replace(destFilename, quickRep, L"quicksave$2");

        // Fix Steams awful mistakes when renaming files
        static const std::wregex autoSel(L"(^auto" + GZDOOM_GAME_NAME_L + L")(\\d+\\.zds$)", std::regex_constants::icase);
        destFilename = std::regex_replace(destFilename, autoSel, L"autosave$2");

        static const std::wregex quickSel(L"(^quick" + GZDOOM_GAME_NAME_L + L")(\\d+\\.zds$)", std::regex_constants::icase);
        destFilename = std::regex_replace(destFilename, quickSel, L"quicksave$2");

        static const std::wregex eaSel(L"(^" + GZDOOM_GAME_NAME_L + L")(\\d+\\.zds$)", std::regex_constants::icase);
        destFilename = std::regex_replace(destFilename, eaSel, L"save_manual$2");
    }
    catch (std::regex_error& e) {
        std::wcout << "Error with filename: " << destFilename << ": " << e.what() << "\n";
        return false;
    }

    // If the filename has changed, lets rename it
    if (destFilename != source.filename().wstring()) {
        // Make sure an existing file is not already present in the Save folder
        std::filesystem::path newFile = source.parent_path() / destFilename;

        if (std::filesystem::exists(newFile)) {
            try {
                static const std::wregex numRep(L"(^quicksave|autosave|save_manual)(\\d+)(\\.zds$)", std::regex_constants::icase);
                std::wsmatch match;
                if (std::regex_search(destFilename, match, numRep) && match.size() == 4) {
                    // Get number
                    int number = std::stoi(match.str(2));

                    // Keep trying until we find a filename version that doesn't exist
                    for (int x = 0; x < 1000; x++) {
                        number++;
                        std::wstringstream newFilename;
                        newFilename << match.str(1) << std::to_wstring(number) << match.str(3);
                        newFile = source.parent_path() / newFilename.str();

                        if (!std::filesystem::exists(newFile))
                            break;
                    }

                    if (std::filesystem::exists(newFile)) {
                        std::wcout << "Could not migrate local save" << source.filename().wstring() << " .\n";
                        return false;
                    }
                }
            }
            catch (std::regex_error& e) {
                std::wcout << "Inc-Error with filename: " << newFile.filename().wstring() << " : " << e.what() << "\n";
                return false;
            }
        }


        // Try renaming the file
        try {
            std::filesystem::rename(source, newFile);
        }
        catch (std::filesystem::filesystem_error& e) {
            std::wcout << "Couldn't migrate local save: " << e.what() << "\n\tDest: " << newFile.wstring() << "\n";
            return false;
        }
    }

    return true;
}


bool migrateSave(std::filesystem::path destPath, std::filesystem::path source) {
    // Change the filename if it matches a specific format
    std::wstring destFilename = source.filename().wstring();

    try {
        static const std::wregex saveRep(L"(^save)(\\d+\\.zds$)", std::regex_constants::icase);
        destFilename = std::regex_replace(destFilename, saveRep, L"save_manual$2");

        static const std::wregex autoRep(L"(^auto)(\\d+\\.zds$)", std::regex_constants::icase);
        destFilename = std::regex_replace(destFilename, autoRep, L"autosave$2");

        static const std::wregex quickRep(L"(^quick)(\\d+\\.zds$)", std::regex_constants::icase);
        destFilename = std::regex_replace(destFilename, quickRep, L"quicksave$2");
    }
    catch (std::regex_error& e) {
        std::wcout << "Error with filename: " << destFilename << ": " << e.what() << "\n";
        return false;
    }
    

    // Make sure an existing file is not already present in the Save folder
    std::filesystem::path newFile = destPath / destFilename;

    // Find a new filename for existing files
    if (std::filesystem::exists(newFile)) {
        // If this is a quicksave, autosave or manual save increase the number
        // Find the number
        try {
            static const std::wregex numRep(L"(^quicksave|autosave|save_manual)(\\d+)(\\.zds$)", std::regex_constants::icase);
            std::wsmatch match;
            if (std::regex_search(destFilename, match, numRep) && match.size() == 4) {
                // Get number
                int number = std::stoi(match.str(2));

                // Keep trying until we find a filename version that doesn't exist
                for (int x = 0; x < 1000; x++) {
                    number++;
                    std::wstringstream newFilename;
                    newFilename << match.str(1) << std::to_wstring(number) << match.str(3);
                    newFile = destPath / newFilename.str();

                    if (!std::filesystem::exists(newFile))
                        break;
                }

                if (std::filesystem::exists(newFile)) {
                    std::wcout << "Could not migrate " << source.filename().wstring() << " .\n";
                    return false;
                }
            }
            else {
                // This is probably a custom filename, we need to append a number
                static const std::wregex numRep(L"(^\\D*)(\\d+)(\\.zds$)", std::regex_constants::icase);
                static const std::wregex nonNumRep(L"(^.*)(\\.zds$)", std::regex_constants::icase);
                std::wsmatch match, match2;
                if (std::regex_search(destFilename, match, numRep) && match.size() == 4) {
                    // In this case we have something like BOBBY77.zds
                    int number = std::stoi(match.str(2));

                    // Keep trying until we find a filename version that doesn't exist
                    for (int x = 0; x < 1000; x++) {
                        number++;
                        std::wstringstream newFilename;
                        newFilename << match.str(1) << std::to_wstring(number) << match.str(3);
                        newFile = destPath / newFilename.str();

                        if (!std::filesystem::exists(newFile))
                            break;
                    }

                    if (std::filesystem::exists(newFile)) {
                        std::wcout << "Could not migrate " << source.filename().wstring() << " .\n";
                        return false;
                    }
                }
                else if(std::regex_search(destFilename, match2, nonNumRep) && match2.size() == 3) {
                    // Here we have no number, like BOBBY.zds
                    int number = 1;

                    // Keep trying until we find a filename version that doesn't exist
                    for (int x = 0; x < 1000; x++) {
                        number++;
                        std::wstringstream newFilename;
                        newFilename << match2.str(1) << std::to_wstring(number) << match2.str(2);
                        newFile = destPath / newFilename.str();

                        if (!std::filesystem::exists(newFile))
                            break;
                    }

                    if (std::filesystem::exists(newFile)) {
                        std::wcout << "Could not migrate " << source.filename().wstring() << " .\n";
                        return false;
                    }
                }
                else {
                    std::wcout << "Could not find a new filename for existing file: " << source.filename().wstring() << "\n";
                    return false;
                }
            }
        } catch (std::regex_error& e) {
            std::wcout << "Inc-Error with filename: " << newFile.filename().wstring() << " : " << e.what() << "\n";
            return false;
        }
    }


    if (!std::filesystem::copy_file(source, newFile)) {
        std::wcout << newFile.wstring() << " could not be created. Save migration not complete.\n";
        return false;
    }
    else {
        std::filesystem::remove(source);
        std::wcout << "Migrated save: " << source.wstring() << "\n\tTO: " << newFile.wstring() << "\n";
        return true;
    }

    return false;
}


// Determine based on the same logic as GZDoom where old save files might be located, and attempt to move them 
// into the local Save folder

bool moveSaveFilesToSaveFolder() {
    if (usingLocal) {
        std::cout << "Will not migrate save files. Skipping...\n";
        return true;
    }

#ifndef __linux__
    std::wstring savePath = str_toWide_utf8(g_installPath) + L"\\Save";
#else
    std::wstring savePath = L"~/.config/" + GZDOOM_GAME_NAME_L;

    // Try to get from HOME //XDG_CONFIG_HOME
    const char* xdg = std::getenv("HOME");
    if (xdg != nullptr) {
        // Confirm path exists before using it
        std::filesystem::path xdgPath(xdg);
        xdgPath = xdgPath / ".config/";
        if (std::filesystem::exists(xdgPath)) {
            savePath = xdgPath.wstring() + GZDOOM_GAME_NAME_L;
        }
    }
#endif

    std::filesystem::path fp(savePath);

    std::wcout << "Save Path: " << savePath << "\n";
    std::cout << "Attempting to migrate save files for Steam Cloud...\n";

    if (!std::filesystem::exists(savePath)) {
        if (!std::filesystem::create_directory(savePath)) {
            std::cout << "Error: Could not create SAVE path. Possible permission error?\nSave files will not be migrated.\n";
            return false;
        }
    }

    // Make sure folder is writeable
    auto testDir = fp / "test_dir_12345";
    if (std::filesystem::exists(testDir)) {
        if (!std::filesystem::remove(testDir)) {
            std::cout << "Save folder not writeable, Save files will not be migrated.\n";
            return false;
        }
    }
    else if (!std::filesystem::create_directory(testDir)) {
        std::cout << "Save folder not writeable, Save files will not be migrated.\n";
        return false;
    }
    else {
        std::filesystem::remove(testDir);
    }


    // Try renaming existing saves where necessary
    if (std::filesystem::exists(savePath)) {
        for (auto const& dir_entry : std::filesystem::directory_iterator{ savePath }) {
            if (str_tolower(dir_entry.path().extension().string()) == ".zds") {
                migrateLocalSave(dir_entry);
            }
        }
    }


#ifndef __linux__
    

    // Check savePath for ProgramFiles(x86) and ProgramFiles
    // This used to matter because GZDoom would consider the save folder un-writable if it was in Program Files
    /*bool inProgramFiles = false;
    for (auto &comp : fp) {
        auto lcomp = str_tolower(comp.filename().string());
        if (lcomp == "program files" || lcomp == "program files (x86)") {
            inProgramFiles = true;
            break;
        }
    }*/

    // First check for saves in Saved Games then My Documents/
    PWSTR path = NULL;
    HRESULT r;
    std::filesystem::path wsSavedPath;
    std::filesystem::path wsDocPath;

    r = SHGetKnownFolderPath(FOLDERID_SavedGames, KF_FLAG_DEFAULT, NULL, &path);
    if (path != NULL) {
        wsSavedPath = std::wstring(path) + L"\\" + GZDOOM_GAME_NAME_L + L"\\";
        CoTaskMemFree(path);
        path = NULL;
    }

    r = SHGetKnownFolderPath(FOLDERID_Documents, KF_FLAG_DEFAULT, NULL, &path);
    if (path != NULL) {
        wsDocPath = std::wstring(path) + L"\\My Games\\" + GZDOOM_GAME_NAME_L + L"\\";
        CoTaskMemFree(path);
        path = NULL;
    }

#else

    std::filesystem::path wsSavedPath = fp / "savegames";
    std::filesystem::path wsDocPath = fp / "mygames";

#endif

    // Find .ZDS files in each location and move them into the correct folder
    if (std::filesystem::exists(wsSavedPath)) {
        for (auto const& dir_entry : std::filesystem::directory_iterator{ wsSavedPath }) {
            if ( str_tolower( dir_entry.path().extension().string() ) == ".zds" && 
                !backupSave(dir_entry.path())) {
                return false;
            }
        }

        // Now migrate saves if there was no error
        for (auto const& dir_entry : std::filesystem::directory_iterator{ wsSavedPath }) {
            if (str_tolower(dir_entry.path().extension().string()) == ".zds") {
                migrateSave(fp, dir_entry.path());
            }
        }
    }

    if (std::filesystem::exists(wsDocPath)) {
        for (auto const& dir_entry : std::filesystem::directory_iterator{ wsDocPath }) {
            if (str_tolower(dir_entry.path().extension().string()) == ".zds" &&
                !backupSave(dir_entry.path())) {
                return false;
            }
        }

        // Now migrate saves if there was no error
        for (auto const& dir_entry : std::filesystem::directory_iterator{ wsDocPath }) {
            if (str_tolower(dir_entry.path().extension().string()) == ".zds") {
                migrateSave(fp, dir_entry.path());
            }
        }
    }


    return true;
}


// Go through each item and make sure subscriptions are downloaded, installed and copied into the correct MODS/WORKSHOP folder
// Download temporary achievements and stats data
int main(int argc, char* argv[])
{
    int debug = getArg("-debug", argc, argv);

    int copy = getArg("-copy", argc, argv);
    int copyfiles = getArg("-copyfiles", argc, argv);
    
    int nolaunch = getArg("-nolaunch", argc, argv);
    bool nomigrate = getArg("-nomigrate", argc, argv) != -1;
    bool shouldCopyFiles = copy != -1 || copyfiles != -1;

    int timeoutPos = getArg("-timeout", argc, argv);
    int timeoutIntPos = timeoutPos != -1 && argc > timeoutPos + 1 ? timeoutPos + 1 : -1;
    if (timeoutIntPos > 0) {
        if (strlen(argv[timeoutIntPos]) > 0) {
            int val = atoi(argv[timeoutIntPos]);
            rpcTimeoutTime = val * 1000;
        }
    }

    std::vector<std::string> args;

    //args.push_back(argv[0]);
    for (int x = 1; x < argc; x++) {
        if (x != copy && x != copyfiles && x != debug && x != nolaunch && x != timeoutPos && x != timeoutIntPos) {
            args.push_back(std::string(argv[x]));
        }
    }
    

    if (getArg("-h", argc, argv) > -1 || getArg("-help", argc, argv) > -1 || getArg("-help", argc, argv) > -1 || getArg("--help", argc, argv) > -1) {
        std::cout << "\n" << GAME_NAME << " Launcher & Achievements Plugin\n";
        #if(SHOULD_GET_WORKSHOP_ITEMS)
            std::cout << "+ Workshop Downloader\n";
        #endif
        
        std::cout << "---------------------------------------------------------\n";
        std::cout << "This plugin is required to track stats and achievements\n";

        #if(SHOULD_GET_WORKSHOP_ITEMS)
            std::cout << "It will also ask Steam to download subscribed Workshop items\n";
            std::cout << "and link to them. It can also optionally copy the workshop mods\n";
            std::cout << "to the " << g_workshopConfigLocation << " folder instead of just a reference file.\n\n";
        #endif

        std::cout << "Usage: \n";
        #if(SHOULD_GET_WORKSHOP_ITEMS)
            std::cout << "  -copy        Copies workshop files to the mod directory\n";
            std::cout << "               This will overwrite anything in the WORKSHOP\n";
            std::cout << "               directory\n";
        #endif
        std::cout << "  -nolaunch    Do not launch " << GAME_NAME << " or handle stats and\n";
        std::cout << "               achievements.\n";
        std::cout << "  -timeout i   Sets communication timeout with " << GAME_NAME << " to <i>\n";
        std::cout << "               seconds. i <= 0 will prevent timeouts completely.\n";
        std::cout << "  -nomigrate   Do not migrate save files automatically\n";
        std::cout << "  -help        This help message\n";
        std::cout << "\n";
        return 0;
    }

    showConsoleWindow(debug != -1);


    if (initSteam()) {
        showConsoleWindow(debug != -1);

        #if(SHOULD_GET_WORKSHOP_ITEMS)
            if (SteamUGC() != nullptr) {
                getSubscriptions(debug > 0);
                downloadSubscriptions();
            }
            else {
                std::cout << "Workshop not available (Steam client needs to be updated?)\nSkipping Workshop.\n";
            }

            if (shouldCopyFiles) copyWorkshopFiles();
            else writeConfigFile();
        #endif
        

        #if(SHOULD_MIGRATE_SAVES)
            if (!nomigrate) {
                std::cout << "Migrating save files...\n";
                moveSaveFilesToSaveFolder();
            }
            else {
                std::cout << "Skipping savefile migration.\n";
            }
        #endif

        if (nolaunch < 0) {
            if (getArg("+logfile", argc, argv) == -1) {
                args.push_back("+logfile");
                args.push_back("log.txt");
            }
            args.push_back("+g_statdb");
            args.push_back("true");

            // If we are running on the Steam Deck, add args to identify it
            if(SteamUtils()->IsSteamRunningOnSteamDeck()) {
                args.push_back("+g_steamdeck");
                args.push_back("true");
            }

            downloadAchievementsAndLaunchGame(debug >= 0, args);
        }

        deInitSteam();
    }
    else {
        // Non Steam launch path
        #if(SHOULD_MIGRATE_SAVES)
            std::cout << "Skipping savefile migration.\n";
        #endif

        if (nolaunch < 0) {
            if (getArg("+logfile", argc, argv) == -1) {
                args.push_back("+logfile");
                args.push_back("log.txt");
            }
            args.push_back("+g_statdb");
            args.push_back("true");

            if (!justLaunchGame(debug >= 0, args)) {
                showConsoleWindow(true, true);
                std::cout << "Error launching " << GAME_NAME << "!\n";
            }
        }
    }
}