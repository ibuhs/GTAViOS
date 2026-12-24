#import "background_shaders.h"
#import "frame_rate.h"
#import "performance_switches.h"
#import <Foundation/Foundation.h>

#include <chrono>
#include <cstdint>
#include <cstdlib>
#include <format>
#include <string>
#include <vector>

#include <rex/app/title_app.h>
#include <rex/apu/audio_system.h>
#include <rex/logging/log_category.h>
#include <rex/ui/ui_system.h>

#include "gtav_init.h"
#include "cpu_report.h"
#include "install_content.h"
#include "renderer_options.h"
#include "shader_store_seed.h"
#include "game_overlay.h"
#include "game_settings.h"

#include <SDL3/SDL_hints.h>
#include <SDL3/SDL_main.h>

namespace {

// What installing the shipped shader store did, logged once logging is up.
std::vector<std::string> g_shader_store_seeding;

class GtaVApp final : public rex::app::TitleApp {
 public:
  GtaVApp() : TitleApp("gtav", kPPCImageConfig) {
    gtav::ForgetFrameRate();
    frame_rate::Apply();
    gtav::ConfigureShaders(background_shaders::Enabled(gtav::kBackgroundByDefault),
                           performance_switches::Enabled(performance_switches::kAccurateLightGlows));
    // Read by the runtime's sound decoder each time it opens; set either way, as in Xenith the
    // process is shared with other games.
    setenv("REX_XMA_REUSE_TABLES",
           performance_switches::Enabled(performance_switches::kSoundDecoderSpeedUp) ? "1" : "0", 1);
  }

 protected:
  rex::Result<void> OnTitleLaunch(rex::kernel::TitleRuntime& title) override {
    gtav::InstallDiscContent(title, root.Get());
    for (const std::string& line : g_shader_store_seeding) {
      REXLOG_INFO("Shader store: {}", line);
    }
    return TitleApp::OnTitleLaunch(title);
  }
};

// The direct Metal driver when the app bundles it, otherwise Vulkan on MoltenVK. Setting
// GTAV_GPU=vulkan in the environment selects Vulkan either way.
void AppendGraphicsDriver(std::vector<std::string>& settings) {
  NSString* metal = [NSBundle.mainBundle.privateFrameworksPath
      stringByAppendingPathComponent:@"librexgpu-xenos-metal.dylib"];
  const char* choice = std::getenv("GTAV_GPU");
  const bool vulkan = choice && std::string(choice) == "vulkan";
  if (!vulkan && [NSFileManager.defaultManager fileExistsAtPath:metal]) {
    settings.emplace_back("--gpu.driver=metal");
    return;
  }
  for (const char* setting : {
           "--gpu.driver=vulkan",
           "--gpu.vulkan.async_skip_incomplete_frames=false",
           "--gpu.anisotropic_override=-1",
       }) {
    settings.emplace_back(setting);
  }
}

}  // namespace

int main(int argc, char** argv) {
  @autoreleasepool {
    NSURL* documents = [[NSFileManager defaultManager] URLsForDirectory:NSDocumentDirectory
                                                            inDomains:NSUserDomainMask].firstObject;
    const char* path = documents.fileSystemRepresentation;
    if (!path) {
      NSLog(@"GTA V could not find the app's Documents directory.");
      return 1;
    }

    const std::string root(path);
    std::vector<std::string> settings{
        "--app.root=" + root,
        "--title.game_root=" + root + "/GTA V.iso",
        "--ui.sdl.high_pixel_density=false",
        "--apu.driver=remoteio",
        // 85 ms of finished sound in hand instead of 43, for moments when the processor is busy.
        "--apu.max_queued_frames=16",
        "--hid.shared_pads=true",
        // Xbox system dialogs (keyboard, message boxes) answer with their default instead of
        // showing the runtime's window, which touch and gamepad input do not reach.
        "--kernel.headless=true",
    };
    AppendGraphicsDriver(settings);
    AppendGraphicsPreferences(settings);
    for (int i = 1; i < argc; ++i) {
      settings.emplace_back(argv[i]);
    }
    {
      const auto start = std::chrono::steady_clock::now();
      g_shader_store_seeding = shader_store::SeedFromBundle();
      g_shader_store_seeding.push_back(std::format(
          "seeding took {} ms", std::chrono::duration_cast<std::chrono::milliseconds>(
                                    std::chrono::steady_clock::now() - start)
                                    .count()));
    }
    SDL_SetHint(SDL_HINT_ORIENTATIONS, "LandscapeLeft LandscapeRight");
    GtaVApp game;
    if (game.Init(rex::CLIArgList::Parse(settings))) {
      GameOverlay* overlay = nil;
      if (const auto window = game.GetUI().GetNativeWindow();
          window && window->type == rex::NativeWindow::Type::kUIKit) {
        UIWindow* uiWindow = (__bridge UIWindow*)window->window;
        overlay = [[GameOverlay alloc] initWithGraphics:game.GetGraphics()];
        overlay.frame = uiWindow.bounds;
        [uiWindow addSubview:overlay];
      }
      if (game.LaunchTitle()) {
        auto audioReport = std::chrono::steady_clock::now();
        uint64_t audioUnderruns = 0;
        CpuReport cpuReport;
        while (game.RunFrame()) {
          @autoreleasepool {
            [overlay refresh];
          }
          if (const std::string line = cpuReport.Update(); !line.empty()) {
            REXLOG_INFO("{}", line);
          }
          // Every 5 s, log mix periods in which a game audio stream had nothing queued.
          if (const auto now = std::chrono::steady_clock::now();
              now - audioReport >= std::chrono::seconds(5)) {
            const rex::apu::AudioStats stats = game.GetAudio().GetStats();
            if (stats.underruns != audioUnderruns) {
              REXLOG_INFO("Audio: {} empty stream periods in the last 5 s; {} streams, {} frames "
                          "queued, latency {} us",
                          stats.underruns - audioUnderruns, stats.open_streams,
                          stats.queued_frames, stats.latency_us);
              audioUnderruns = stats.underruns;
            }
            audioReport = now;
          }
        }
      }
      [overlay disconnect];
    }
    return game.Shutdown();
  }
}
