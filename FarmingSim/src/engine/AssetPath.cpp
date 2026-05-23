#include "AssetPath.h"

#include <stdexcept>
#include <string>
#include <vector>

#include <windows.h>

namespace Engine
{
static bool fileExists(const std::string& path)
{
    const DWORD attributes = GetFileAttributesA(path.c_str());
    return attributes != INVALID_FILE_ATTRIBUTES && (attributes & FILE_ATTRIBUTE_DIRECTORY) == 0;
}

static std::string executableDirectory()
{
    char path[MAX_PATH]{};
    const DWORD length = GetModuleFileNameA(nullptr, path, MAX_PATH);
    if (length == 0 || length >= MAX_PATH)
        return ".";

    std::string fullPath(path, length);
    const size_t slash = fullPath.find_last_of("\\/");
    if (slash == std::string::npos)
        return ".";

    return fullPath.substr(0, slash);
}

std::string resolveAssetPath(const char* relativePath)
{
    const std::string relative(relativePath);
    const std::string exeDir = executableDirectory();
    const std::vector<std::string> candidates = {
        relative,
        exeDir + "\\" + relative,
        exeDir + "\\..\\" + relative,
    };

    for (const std::string& candidate : candidates)
    {
        if (fileExists(candidate))
            return candidate;
    }

    std::string message = "Could not find asset: " + relative + "\nTried:\n";
    for (const std::string& candidate : candidates)
        message += "  " + candidate + "\n";

    throw std::runtime_error(message);
}
}
