// Windowed macOS host for the same translated code, for testing without a phone.

#include <rex/app/title_app.h>

#include "generated/default/gtav_init.h"
#include "install_content.h"
#include "renderer_options.h"

void StartInputScript();  // input_script.cpp

class GtaVApp : public rex::app::TitleApp {
 public:
  GtaVApp() : TitleApp("gtav", kPPCImageConfig) {
    gtav::PreferSynchronousShaderCompilation();
  }

 protected:
  rex::Result<void> OnTitleLaunch(rex::kernel::TitleRuntime& title) override {
    gtav::InstallDiscContent(title, root.Get());
    StartInputScript();
    return TitleApp::OnTitleLaunch(title);
  }
};

REX_TITLE_APP(GtaVApp)
