// Windowed macOS host for the same translated code, for testing without a phone.

#include <rex/app/title_app.h>

#include "generated/default/gtav_init.h"
#include "install_content.h"
#include "renderer_options.h"

void StartInputScript();  // input_script.cpp

class GtaVApp : public rex::app::TitleApp {
 public:
  GtaVApp() : TitleApp("gtav", kPPCImageConfig) {
    // GTAV_BACKGROUND_SHADERS=1 or 0 stands for the switch in the iOS app's settings.
    const char* background = std::getenv("GTAV_BACKGROUND_SHADERS");
    // GTAV_ACCURATE_LIGHTS=1 stands for the "Accurate light glows" switch.
    const char* lights = std::getenv("GTAV_ACCURATE_LIGHTS");
    gtav::ConfigureShaders(background ? *background == '1' : gtav::kBackgroundByDefault,
                           lights && *lights == '1');
  }

 protected:
  rex::Result<void> OnTitleLaunch(rex::kernel::TitleRuntime& title) override {
    gtav::InstallDiscContent(title, root.Get());
    StartInputScript();
    return TitleApp::OnTitleLaunch(title);
  }
};

REX_TITLE_APP(GtaVApp)
