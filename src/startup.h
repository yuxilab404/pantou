#pragma once

#include <filesystem>
#include <string>

namespace pantou {

std::filesystem::path dataDirectory();

namespace startup {
bool enabled();
bool setEnabled(bool on);
bool refresh();
}  // namespace startup

}  // namespace pantou
