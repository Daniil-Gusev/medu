#pragma once

#include <memory>
#include <string>

#include "core/fs.h"

class MountPolicy {
public:
    virtual ~MountPolicy() = default;
    virtual bool ShouldDescend(const std::string& utf8Path) const = 0;
};

std::unique_ptr<MountPolicy> CreateMountPolicy(const fs::path& root);
