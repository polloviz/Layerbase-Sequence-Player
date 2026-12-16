#pragma once
// The measurements of the Deflicker filter as the `deflicker:` section of a .lbsp project, in a compact
// form (about 26 characters per frame, so a long sequence stays far under the 4 MiB limit of a project):
// the frame numbers as ranges, then one hex record per frame (luminance and R, G, B at 1/1024 stop,
// coverage at 1/255, the stamp of the file). Read validates everything and throws std::runtime_error.
#include "Deflicker.h"

#include <yaml-cpp/yaml.h>

namespace flicker {

YAML::Node ToYaml(const Measurements& m);
Measurements FromYaml(const YAML::Node& node);

}  // namespace flicker
