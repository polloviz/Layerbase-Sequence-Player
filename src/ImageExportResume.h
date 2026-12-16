#pragma once
#include <string>
#include <utility>
#include <vector>

// Resuming an interrupted image-sequence export. Finished frames are published by temp+rename, so an
// existing target is a complete file. A small text file next to the frames records what the export was
// made with; a resume with other settings is refused instead of mixing two looks in one sequence.
using ExportDescription = std::vector<std::pair<std::string, std::string>>;   // ordered key/value pairs

std::wstring ImageExportSidecarPath(const std::wstring& directory, const std::string& prefix);
// Written to a temporary file and renamed. false: error says why.
bool WriteImageExportSidecar(const std::wstring& path, const ExportDescription& description, std::string& error);
enum class SidecarMatch { Missing, Same, Different, Unreadable };
// differences: names of the keys that differ (comma separated), for Different.
SidecarMatch CompareImageExportSidecar(const std::wstring& path, const ExportDescription& description, std::string& differences);
// Deletes the temporary files "lbiXXXX.tmp" that an interrupted export left in the folder, only if they are
// certainly ours (name pattern + empty or an image header), not written during the last minute and not open
// in another process. Returns how many were removed.
int RemoveStaleImageTemporaries(const std::wstring& directory);
// A complete earlier output: a regular, non-empty file.
bool IsFinishedImageFile(const std::wstring& path);
