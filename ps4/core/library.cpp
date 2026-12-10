#include "library.h"

#include <dirent.h>
#include <sys/stat.h>
#include <unistd.h>

#include <algorithm>
#include <cctype>

namespace nexus {

static bool EndsWithPkg(const std::string& n) {
    if (n.size() < 4) return false;
    std::string ext = n.substr(n.size() - 4);
    for (auto& c : ext) c = (char)tolower((unsigned char)c);
    return ext == ".pkg";
}

static void Scan(const std::string& dir, const LibraryDir& root, int depth, std::vector<LocalPkg>& out) {
    DIR* d = opendir(dir.c_str());
    if (!d) return;
    while (dirent* e = readdir(d)) {
        std::string name = e->d_name;
        if (name == "." || name == ".." || name[0] == '.') continue;
        std::string full = dir + "/" + name;
        struct stat st;
        if (stat(full.c_str(), &st) != 0) continue;
        if (S_ISDIR(st.st_mode)) {
            if (depth > 0) Scan(full, root, depth - 1, out);
        } else if (S_ISREG(st.st_mode) && EndsWithPkg(name)) {
            LocalPkg p;
            p.path = full;
            p.fileName = name;
            p.location = root.label;
            p.deletable = root.deletable && dir == root.path;
            p.size = (int64_t)st.st_size;
            p.info = ReadPkgInfo(full);
            out.push_back(std::move(p));
        }
    }
    closedir(d);
}

std::vector<LocalPkg> ScanLibrary(const std::vector<LibraryDir>& dirs, int maxDepth) {
    std::vector<LocalPkg> out;
    for (auto& d : dirs) Scan(d.path, d, maxDepth, out);
    auto lower = [](std::string s) { for (auto& c : s) c = (char)tolower((unsigned char)c); return s; };
    std::sort(out.begin(), out.end(), [&](const LocalPkg& a, const LocalPkg& b) { return lower(a.fileName) < lower(b.fileName); });
    return out;
}

std::string DeleteLocalPkg(const std::vector<LibraryDir>& dirs, const std::string& path) {
    if (path.find("/../") != std::string::npos || path.find("/./") != std::string::npos) return "Недопустимый путь";
    std::string dir = path.substr(0, path.find_last_of('/'));
    bool allowed = false;
    for (auto& d : dirs) allowed |= d.deletable && d.path == dir;
    if (!allowed) return "Удалять можно только файлы из папки загрузок приложения";
    if (!EndsWithPkg(path)) return "Это не PKG-файл";
    return unlink(path.c_str()) == 0 ? "" : "Не удалось удалить файл";
}

}  // namespace nexus
