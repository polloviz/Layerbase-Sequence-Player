#pragma once
// The queue as the `deliveries` and `deliveryLooks` sections of a .lbsp project. Reading validates the descriptions
// only (no file is opened, nothing is started); identical look snapshots are written once.
#include "DeliveryQueue.h"

#include <yaml-cpp/yaml.h>

namespace DeliveryIO {
// The text of a look as stored in the jobs (YAML, paths absolute) and back.
std::string LookText(const YAML::Node& look);
YAML::Node LookNode(const std::string& text);
// Writes the jobs of the sequence `sourceKey`; returns how many.
int Save(YAML::Node& doc, const DeliveryQueue& queue, const std::wstring& projectPath, const std::string& sourceKey);
// Replaces queue.jobs by the ones in the project (every one belongs to `sourceKey`). Throws std::runtime_error.
void Load(const YAML::Node& doc, const std::wstring& projectPath, const std::string& sourceKey, DeliveryQueue& queue);
}
