#pragma once
#include "FilterFields.h"
#include <yaml-cpp/yaml.h>
#include <cmath>
#include <filesystem>
#include <stdexcept>
#include <type_traits>

namespace ProjectIO {
inline void Require(bool ok,const std::string& message) { if(!ok) throw std::runtime_error(message); }
template<class T> T Read(const YAML::Node& n,const char* key,T fallback) {
    return n[key] ? n[key].as<T>() : fallback;
}
template<class T> T Number(const YAML::Node& n,const char* key,T fallback,double lo,double hi) {
    T v=Read(n,key,fallback);
    Require(std::isfinite(double(v)) && v>=T(lo) && v<=T(hi),std::string("Invalid parameter: ")+key);
    return v;
}
YAML::Node Filters(const FilterSettings& s);
FilterSettings Filters(const YAML::Node& n);
YAML::Node Load(const std::filesystem::path& path);
void Save(const std::filesystem::path& path,const YAML::Node& doc);
std::string Relative(const std::wstring& path,const std::filesystem::path& project);
std::wstring Resolve(const std::string& path,const std::filesystem::path& project);
}
