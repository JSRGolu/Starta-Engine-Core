#pragma once
#include <filesystem>
namespace starta {
/// Resolves asset roots cleanly across macOS .app bundles, standalone executables and dev builds.
class AssetPaths {
  public:
    static std::filesystem::path resourceRoot(const std::filesystem::path &executable = {}) {
        if (!executable.empty()) {
            std::error_code ec;
            auto canon = std::filesystem::weakly_canonical(executable, ec);
            auto base = (ec ? executable : canon).parent_path();
            if (base.filename() == "MacOS") {
                auto resources = base.parent_path() / "Resources";
                if (std::filesystem::exists(resources, ec))
                    return resources;
            }
            if (!base.empty() && std::filesystem::exists(base, ec))
                return base;
        }
        return std::filesystem::current_path();
    }
    static std::filesystem::path resolve(const std::filesystem::path &baseDir,
                                         const std::filesystem::path &relative) {
        if (relative.is_absolute())
            return relative;
        return baseDir.empty() ? relative : (baseDir / relative);
    }
};
} // namespace starta
