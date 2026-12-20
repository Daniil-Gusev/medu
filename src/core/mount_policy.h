#pragma once

#include <filesystem>
#include <memory>
#include <string>

class MountPolicy {
public:
    virtual ~MountPolicy() = default;
    virtual bool ShouldDescend(const std::string& utf8Path) const = 0;
};

std::unique_ptr<MountPolicy> CreateMountPolicy(const std::filesystem::path& root);
