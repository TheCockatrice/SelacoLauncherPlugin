#pragma once

#include <iostream>
#include <stdio.h>
#include <vector>

#ifdef WIN32

#include <Windows.h>
#include <tchar.h>
#include <cstdlib>

PROCESS_INFORMATION gameProcessInfo {};


bool launchGame(const std::string& exeName, const std::vector<std::string>& args, bool debug) {
    std::wstring exePath = str_toWide_utf8("./" + exeName);
    std::wstring cmdLine = L"\"" + exePath + L"\"";

    for (const auto& arg : args) {
        cmdLine += L" \"" + str_toWide_utf8(arg) + L"\"";
    }

    std::wcout << L"Args: " << cmdLine << L"\n";

    STARTUPINFOW si{};
    si.cb = sizeof(si);

    if (!CreateProcessW(
            exePath.c_str(),        // Module Name
            cmdLine.data(),         // Command line
            nullptr,                // Process handle not inheritable
            nullptr,                // Thread handle not inheritable
            FALSE,                  // Set handle inheritance to FALSE
            0,                      // No creation flags
            nullptr,                // Use parent's environment block
            nullptr,                // Use parent's starting directory 
            &si,                    // STARTUPINFO
            &gameProcessInfo)       // PROCESS_INFORMATION
    ) {
        std::cout << "Failed to launch " << exeName << " Error: " << GetLastError() << "\n";
        return false;
    }

    return true;
}


bool isGameRunning() {
    if (gameProcessInfo.hProcess == NULL) return false;
    DWORD lpExitCode = 0;
    if (GetExitCodeProcess(gameProcessInfo.hProcess, &lpExitCode) == 0) return false;
    return lpExitCode == STILL_ACTIVE;
}

#endif


#ifdef __linux__

#include <sys/types.h>
#include <sys/wait.h>
#include <vector>
#include <iostream>
#include <string>
#include <stdio.h>
#include <string.h>
#include <filesystem>
#include <unistd.h>
#include <fcntl.h>

pid_t g_gamePID = -1;

bool launchGame(const std::string &exeName, const std::vector<std::string> &args, bool debug = false) {
    std::filesystem::path selacoPath = std::filesystem::absolute("./" + exeName);
    std::filesystem::path workingPath = std::filesystem::absolute("./");

    g_gamePID = fork();
    if(g_gamePID < 0) {
        return false;
    }
    
    if(g_gamePID == 0) {
        const char **argvc = new const char* [args.size() + 2];
        for(int x = 0; x < args.size(); x++) {
            argvc[x + 1] = args[x].c_str();
        }
        argvc[args.size() + 1] = nullptr;
        argvc[0] = selacoPath.c_str();

        for(int x = 0; x < args.size() + 1; x++) {
            std::cout << "[" << argvc[x] << "]\n";
        }

        if(chdir(workingPath.c_str()) != 0) {
            std::cout << "Couldn't set working dir.. \n";
        }
        
        if(chdir(workingPath.c_str()) != 0 || execv(selacoPath.c_str(), (char**)argvc) < 0) {
            std::cout << "Failed to launch " << exeName << ": " << strerror(errno) << "\n";
        }
        exit(1);
    }

    return true;
}


bool isGameRunning() {
    waitpid(g_gamePID, nullptr, WNOHANG);
    if (kill(g_gamePID, 0) == -1) {
        if (errno != ESRCH) {
            return true;
        }
        return false;
    }
    return true;
}

#endif