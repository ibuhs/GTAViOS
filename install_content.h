// The first disc of GTA V, the "Install" disc, holds four content packages (8.3 GB together) that
// a console copies to its hard disk before the first start: most of the world's models, textures
// and data. The second disc, the one this port runs, holds the executable and the sound, and the
// game reads from both while it plays.
//
// The packages are used where they are, in the app's own folder, and not unpacked: an unpacked
// copy would need another 8.3 GB during the install. "Installing" one only writes its header and a
// note of where it is, which takes milliseconds, so it is done again at every start. That also
// keeps the note right when iOS moves the app's folder, as it does with each new build.

#pragma once

#include <chrono>
#include <filesystem>
#include <system_error>

#include <rex/kernel/title_runtime.h>
#include <rex/logging/log_category.h>
#include <rex/xam/content_manager.h>

namespace gtav {

inline constexpr const char* kInstallPackages[] = {"545408A700000000", "545408A700000001",
                                                   "545408A700000002", "545408A700000003"};

// Registers the packages found in the app root. Runs before the guest starts.
inline void InstallDiscContent(rex::kernel::TitleRuntime& title,
                               const std::filesystem::path& app_root) {
  const auto start = std::chrono::steady_clock::now();
  int installed = 0;
  for (const char* name : kInstallPackages) {
    const std::filesystem::path source = app_root / name;
    std::error_code ec;
    if (!std::filesystem::is_regular_file(source, ec)) {
      REXLOG_ERROR("The Install disc's package '{}' is missing", source.string());
      continue;
    }
    rex::xam::InstallOptions options;
    options.require_running_title = false;
    options.extract = false;
    if (auto result = title.GetContentManager().InstallContent(source, options); !result) {
      REXLOG_ERROR("Package '{}' failed: {}", name, result.error().GetDescription());
      continue;
    }
    ++installed;
  }
  REXLOG_INFO("Install disc: {} of {} packages ready in {} ms", installed,
              std::size(kInstallPackages),
              std::chrono::duration_cast<std::chrono::milliseconds>(
                  std::chrono::steady_clock::now() - start)
                  .count());
}

}  // namespace gtav
