/**
 * ls.cpp - A simplified implementation of the Linux 'ls' command.
 *
 * Features supported:
 * -a : List all files (including hidden ones)
 * -l : Long listing format (permissions, owner, group, size, time)
 * -h : Human-readable file sizes (e.g., 1K, 234M)
 * -F : Append indicator (/, *, @) to entries
 * --color: Colorize output
 *
 * Compilation:
 * g++ -o myls ls.cpp
 *
 * Usage:
 * ./myls -laF --color .
 */

#include <iostream>
#include <cstdio>
#include <vector>
#include <string>
#include <algorithm>
#include <sys/types.h>
#include <sys/stat.h>
#include <dirent.h>
#include <unistd.h>
#include <pwd.h>
#include <grp.h>
#include <ctime>
#include <iomanip>
#include <cmath>
#include <cstring>

// --- ANSI Colors ---
#define RESET   "\033[0m"
#define BLUE    "\033[1;34m" // Directories
#define GREEN   "\033[1;32m" // Executables
#define CYAN    "\033[1;36m" // Symlinks
#define WHITE   "\033[0m"    // Regular files

struct Config {
    bool all = false;           // -a
    bool long_format = false;   // -l
    bool human_readable = false;// -h
    bool classify = false;      // -F
    bool inode = false;         // -i
    bool color = false;         // --color
    std::vector<std::string> paths;
};

// Helper to format file size
std::string format_size(off_t size) {
    const char* units[] = {"B", "K", "M", "G", "T"};
    int i = 0;
    double dsize = static_cast<double>(size);
    while (dsize >= 1024 && i < 4) {
        dsize /= 1024;
        i++;
    }
    char buffer[64];
    if (i == 0) sprintf(buffer, "%ld", size);
    else sprintf(buffer, "%.1f%s", dsize, units[i]);
    return std::string(buffer);
}

// Helper to get permissions string (e.g., drwxr-xr-x)
std::string get_perms(mode_t mode) {
    std::string p = "----------";
    if (S_ISDIR(mode)) p[0] = 'd';
    if (S_ISLNK(mode)) p[0] = 'l';
    if (S_ISCHR(mode)) p[0] = 'c';
    if (S_ISBLK(mode)) p[0] = 'b';
    if (S_ISFIFO(mode)) p[0] = 'p';
    if (S_ISSOCK(mode)) p[0] = 's';

    if (mode & S_IRUSR) p[1] = 'r';
    if (mode & S_IWUSR) p[2] = 'w';
    if (mode & S_IXUSR) p[3] = 'x';

    if (mode & S_IRGRP) p[4] = 'r';
    if (mode & S_IWGRP) p[5] = 'w';
    if (mode & S_IXGRP) p[6] = 'x';

    if (mode & S_IROTH) p[7] = 'r';
    if (mode & S_IWOTH) p[8] = 'w';
    if (mode & S_IXOTH) p[9] = 'x';
    return p;
}

void print_entry(const std::string& name, const std::string& full_path, const struct stat& s, const Config& cfg) {
    std::string display_name = name;
    std::string color = WHITE;
    std::string indicator = "";

    // Determine type, color, and indicator
    if (S_ISDIR(s.st_mode)) {
        color = BLUE;
        if (cfg.classify) indicator = "/";
    } else if (S_ISLNK(s.st_mode)) {
        color = CYAN;
        if (cfg.classify) indicator = "@";
    } else if (s.st_mode & S_IXUSR) {
        color = GREEN;
        if (cfg.classify) indicator = "*";
    }

    // Print Inode if requested (before anything else)
    if (cfg.inode) {
        std::cout << std::setw(7) << s.st_ino << " ";
    }

    if (!cfg.long_format) {
        // Simple listing
        if (cfg.color) std::cout << color << display_name << RESET << indicator << "\n";
        else std::cout << display_name << indicator << "\n";
        return;
    }

    // Long listing format logic
    std::string perms = get_perms(s.st_mode);
    
    // Links count
    int links = s.st_nlink;

    // Owner and Group
    struct passwd *pw = getpwuid(s.st_uid);
    struct group  *gr = getgrgid(s.st_gid);
    std::string owner = (pw) ? pw->pw_name : std::to_string(s.st_uid);
    std::string group = (gr) ? gr->gr_name : std::to_string(s.st_gid);

    // Size
    std::string size_str;
    if (cfg.human_readable) size_str = format_size(s.st_size);
    else size_str = std::to_string(s.st_size);

    // Time
    char time_buf[80];
    struct tm * timeinfo = localtime(&s.st_mtime);
    strftime(time_buf, 80, "%b %d %H:%M", timeinfo);

    // Print Columns
    std::cout << perms << " " 
              << std::setw(3) << links << " " 
              << std::setw(8) << std::left << owner << " "
              << std::setw(8) << std::left << group << " "
              << std::setw(6) << std::right << size_str << " "
              << time_buf << " ";

    // Print Name with Color
    if (cfg.color) std::cout << color << display_name << RESET << indicator;
    else std::cout << display_name << indicator;

    // Handle Symlink Target
    if (S_ISLNK(s.st_mode)) {
        char link_target[1024];
        ssize_t len = readlink(full_path.c_str(), link_target, sizeof(link_target)-1);
        if (len != -1) {
            link_target[len] = '\0';
            std::cout << " -> " << link_target;
        }
    }
    std::cout << "\n";
}

void list_directory(const std::string& path, const Config& cfg) {
    DIR *dir;
    struct dirent *ent;
    std::vector<std::string> entries;

    if ((dir = opendir(path.c_str())) != NULL) {
        while ((ent = readdir(dir)) != NULL) {
            std::string name = ent->d_name;
            if (!cfg.all && name[0] == '.') continue;
            entries.push_back(name);
        }
        closedir(dir);

        // Sort alphabetically
        std::sort(entries.begin(), entries.end());

        if (cfg.paths.size() > 1) std::cout << path << ":\n";

        for (const auto& name : entries) {
            struct stat s;
            std::string full_path = path + "/" + name;
            
            // Use lstat to not follow links for the stat info itself
            if (lstat(full_path.c_str(), &s) == -1) {
                perror("stat");
                continue;
            }
            print_entry(name, full_path, s, cfg);
        }
        
    } else {
        perror(("ls: cannot access '" + path + "'").c_str());
    }
}

int main(int argc, char *argv[]) {
    Config cfg;

    // Manual Argument Parsing
    for (int i = 1; i < argc; ++i) {
        std::string arg = argv[i];
        if (arg[0] == '-') {
            if (arg == "--color") {
                cfg.color = true;
            } else {
                // Handle combined short flags like -laF
                for (size_t j = 1; j < arg.length(); ++j) {
                    switch (arg[j]) {
                        case 'a': cfg.all = true; break;
                        case 'l': cfg.long_format = true; break;
                        case 'h': cfg.human_readable = true; break;
                        case 'F': cfg.classify = true; break;
                        case 'i': cfg.inode = true; break;
                        default: 
                            std::cerr << "ls: invalid option -- '" << arg[j] << "'\n";
                            return 1;
                    }
                }
            }
        } else {
            cfg.paths.push_back(arg);
        }
    }

    // Default to current directory if no path provided
    if (cfg.paths.empty()) {
        cfg.paths.push_back(".");
    }

    for (const auto& path : cfg.paths) {
        list_directory(path, cfg);
        if (cfg.paths.size() > 1 && path != cfg.paths.back()) std::cout << "\n";
    }

    return 0;
}