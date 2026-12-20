#pragma once

#include <cstdint>
#include <string>

enum class NodeType {
    File,
    Directory,
    Symlink,
    Hardlink
};

struct ScanNode {
    int64_t id = 0;
    int64_t parent_id = 0;
    std::string name;
    std::string path;
    int64_t size = 0;
    int64_t disk_size = 0;
    int64_t subdir_count = 0;
    NodeType type = NodeType::File;
};
