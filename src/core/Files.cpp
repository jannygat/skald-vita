#include "core/Files.h"

#include <algorithm>
#include <cerrno>
#include <cstdio>
#include <fstream>
#include <sstream>

#include <dirent.h>
#include <sys/stat.h>
#ifdef _WIN32
#include <direct.h>
#endif

namespace skald::files {

namespace {

bool makeOne(const std::string& path) {
#ifdef _WIN32
    const int r = _mkdir(path.c_str());
#else
    const int r = mkdir(path.c_str(), 0777);
#endif
    return r == 0 || errno == EEXIST;
}

}  // namespace

bool exists(const std::string& path) {
    struct stat st {};
    return stat(path.c_str(), &st) == 0;
}

bool makeDirectory(const std::string& path) {
    if (path.empty() || exists(path)) return true;
    // Las de encima primero ("a/b/c": a, a/b, a/b/c). En la Vita no se intenta crear "ux0:".
    for (size_t i = 1; i < path.size(); ++i) {
        if (path[i] != '/' && path[i] != '\\') continue;
        const std::string part = path.substr(0, i);
        if (part.empty() || part.back() == ':') continue;
        if (!exists(part)) makeOne(part);
    }
    return makeOne(path) && exists(path);
}

bool readText(const std::string& path, std::string& out) {
    std::ifstream in(path, std::ios::binary);
    if (!in) return false;
    std::ostringstream ss;
    ss << in.rdbuf();
    out = ss.str();
    return true;
}

bool writeText(const std::string& path, const std::string& text) {
    // Primero a un temporal: si algo falla a mitad, la partida que había sigue entera.
    const std::string temp = path + ".tmp";
    {
        std::ofstream out(temp, std::ios::binary | std::ios::trunc);
        if (!out) return false;
        out.write(text.data(), static_cast<std::streamsize>(text.size()));
        if (!out) return false;
    }
    std::remove(path.c_str());
    return std::rename(temp.c_str(), path.c_str()) == 0;
}

bool remove(const std::string& path) { return std::remove(path.c_str()) == 0; }

bool rename(const std::string& from, const std::string& to) { return std::rename(from.c_str(), to.c_str()) == 0; }

bool copy(const std::string& from, const std::string& to) {
    std::string data;
    return readText(from, data) && writeText(to, data);
}

std::vector<std::string> list(const std::string& dir, const std::string& extension) {
    std::vector<std::string> names;
    DIR* d = opendir(dir.c_str());
    if (!d) return names;
    while (dirent* e = readdir(d)) {
        const std::string name = e->d_name;
        if (name.size() > extension.size() && name.compare(name.size() - extension.size(), extension.size(), extension) == 0) {
            names.push_back(name);
        }
    }
    closedir(d);
    std::sort(names.begin(), names.end());
    return names;
}

std::string join(const std::string& dir, const std::string& name) {
    if (dir.empty()) return name;
    const char last = dir.back();
    return (last == '/' || last == '\\' || last == ':') ? dir + name : dir + "/" + name;
}

}  // namespace skald::files
