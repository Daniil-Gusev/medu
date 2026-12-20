#pragma once

#ifdef MEDU_USE_GHC_FILESYSTEM
#include "third_party/ghc/filesystem.hpp"
namespace fs = ghc::filesystem;
#else
#include <filesystem>
namespace fs = std::filesystem;
#endif
