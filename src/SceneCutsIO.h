#pragma once
// The boundaries of a shot as the `shots:` section of a .lbsp project: parameters, identity of the
// analysed source and the list. Read validates everything and throws std::runtime_error.
#include "SceneCuts.h"

#include <yaml-cpp/yaml.h>

namespace cuts {

YAML::Node ToYaml(const Set& set);
Set FromYaml(const YAML::Node& node);

}  // namespace cuts
