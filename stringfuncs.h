#pragma once

#include <string>
#include <cctype>
#include <algorithm>


std::string str_tolower(const std::string& s)
{
    std::string result = s;
    std::transform(result.begin(), result.end(), result.begin(),
        [](unsigned char c) { return std::tolower(c); } // correct
    );
    return result;
}

std::string str_toupper(const std::string& s)
{
    std::string result = s;
    std::transform(result.begin(), result.end(), result.begin(),
        [](unsigned char c) { return std::toupper(c); } // correct
    );
    return result;
}


// trim from start (in place)
static inline void ltrim(std::string& s) {
    s.erase(s.begin(), std::find_if(s.begin(), s.end(), [](unsigned char ch) {
        return !std::isspace(ch) && ch != '\n' && ch != '\r';
    }));
}

// trim from end (in place)
static inline void rtrim(std::string& s) {
    s.erase(std::find_if(s.rbegin(), s.rend(), [](unsigned char ch) {
        return !std::isspace(ch) && ch != '\n' && ch != '\r';
    }).base(), s.end());
}

// trim from both ends (in place)
static inline void trim(std::string& s) {
    rtrim(s);
    ltrim(s);
}

// trim from start (copying)
static inline std::string ltrim_copy(std::string s) {
    ltrim(s);
    return s;
}

// trim from end (copying)
static inline std::string rtrim_copy(std::string s) {
    rtrim(s);
    return s;
}

// trim from both ends (copying)
static inline std::string trim_copy(std::string s) {
    trim(s);
    return s;
}


#ifdef WIN32
#include <Windows.h>

static std::wstring str_toWide_utf8(const std::string& str) {
    if (str.empty()) return {};

    int size = MultiByteToWideChar(
        CP_UTF8, 0,
        str.data(), (int)str.size(),
        nullptr, 0);

    std::wstring result(size, 0);
    MultiByteToWideChar(
        CP_UTF8, 0,
        str.data(), (int)str.size(),
        result.data(), size);

    return result;
}
#endif


int getArg(const std::string& flag, int argc, char* argv[]) {
    if (flag.empty()) return -1;
    std::string lowerFlag = str_tolower(flag);
    for (int x = 0; x < argc; x++) {
        if (lowerFlag == str_tolower(argv[x]))
            return x;
    }
    return -1;
}