// Metal renderer options GTA V uses on every host.
#pragma once

#include <cstdlib>
#include <string>

namespace gtav {

// Everything already in the shader store (shaders and pipelines recorded in earlier sessions, or
// shipped with the app) is rebuilt before the first draw, on all the compile threads, so recorded
// menus and areas have no first-use pauses; the app shows the progress meanwhile.
//
// For a shader that is not in the store the player chooses. Off, the default: it is compiled before
// its first draw, which pauses that frame but never draws it wrong. On: it is compiled in the
// background, and until it is ready a draw may be skipped or sent through a stand-in without colour.
inline constexpr bool kBackgroundByDefault = false;

// Call before the app initializes, so the driver sees it; options already in REX_METAL_OPTIONS
// are kept and come after, so they can override these.
inline void ConfigureShaders(bool background = kBackgroundByDefault) {
  std::string options = "--async_shader_compilation=";
  options += background ? "true" : "false";
  options += " --metal_prebuild_stored_pipelines=true";
  if (const char* given = std::getenv("REX_METAL_OPTIONS"); given && *given) {
    options += std::string(" ") + given;
  }
  setenv("REX_METAL_OPTIONS", options.c_str(), 1);
}

}  // namespace gtav
