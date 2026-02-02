#pragma once

#include <iostream>
#include <vector>
#include <thread>
#include <stdlib.h>
#include <string>
#include <filesystem>

#include "./steam/public/steam/steam_api.h"
#include "./steam/public/steam/steam_api_common.h"
#include "stringfuncs.h"


class WorkshopItem {
public:
    WorkshopItem(AppId_t appID, PublishedFileId_t itemID) {
        this->appID = appID;
        publishedID = itemID;

        getInstallInfo();

        updateState();
    }

    bool startDownloading() {
        bool success = SteamUGC()->DownloadItem(publishedID, false);
        if (success) {
            waitingForDownload = true;
        }
        return success;
    }

    void installLocally(const std::string& installPath) {
        requiresLocalInstall = false;
        // TODO: Copy files into the MODS/WORKSHOP/ folder
    }

    bool isInstalled() { return (lastState & k_EItemStateInstalled) != 0; }
    bool isDownloading() { return (lastState & (k_EItemStateDownloading | k_EItemStateDownloadPending)) != 0; }
    bool isOutOfDate() { return (lastState & k_EItemStateNeedsUpdate) != 0; }
    uint64 getFileSize() { return fileSize; }
    const std::string& getInstallPath() const { return installedPath; }
    const std::string& getPK3Path() const { return pk3Path; }
    PublishedFileId_t getID() { return publishedID; }
    bool shouldInstall() { return !waitingForDownload && requiresLocalInstall; }
    bool isWaiting() { return waitingForDownload; }

    void updateState() { lastState = SteamUGC()->GetItemState(publishedID); }

private:
	PublishedFileId_t publishedID;
	AppId_t appID;
    uint64 fileSize = 0;
    uint32 lastUpdate = 0;
    std::string installedPath, pk3Path;
    uint32 lastState;

    bool waitingForDownload = false;
    bool requiresLocalInstall = false;

    STEAM_CALLBACK(WorkshopItem, onDownloadItem, DownloadItemResult_t);
    

    void getInstallInfo() {
        // Get install status
        char buf[1024]{};
        if (SteamUGC()->GetItemInstallInfo(publishedID, &fileSize, buf, 1024, &lastUpdate)) {
            installedPath = buf;
            pk3Path = "";

            // Find the PK3 in the install folder
            if (installedPath != "") {
                std::filesystem::path pathInstall(installedPath);

                if (std::filesystem::exists(pathInstall)) {
                    for (const auto& entry : std::filesystem::directory_iterator(pathInstall)) {
                        if (!std::filesystem::is_directory(entry)) {
                            std::string filename = entry.path().filename().string();
                            if (str_tolower(filename).find(".pk3") == filename.size() - 4) {
                                pk3Path = std::filesystem::absolute(entry.path()).string();
                                break;
                            }
                        }
                    }
                }
            }
        }
    }
};


void WorkshopItem::onDownloadItem(DownloadItemResult_t* callback) {
    if (callback->m_unAppID == appID && callback->m_nPublishedFileId == publishedID) {
        waitingForDownload = false;
        requiresLocalInstall = true;
        updateState();
        getInstallInfo();
    }
}