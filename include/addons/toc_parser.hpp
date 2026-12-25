#pragma once

#include <optional>
#include <string>
#include <unordered_map>
#include <vector>

namespace wowee::addons {

struct TocFile {
    std::string addonName;
    std::string basePath;

    std::unordered_map<std::string, std::string> directives;
    std::vector<std::string> files;

    [[nodiscard]] std::string getTitle() const;
    [[nodiscard]] bool isLoadOnDemand() const;
    [[nodiscard]] std::vector<std::string> getSavedVariables() const;
    [[nodiscard]] std::vector<std::string> getSavedVariablesPerCharacter() const;
    /// The addons this one cannot load without: RequiredDeps, Dependencies and
    /// any other directive beginning with "Dep", as 3.3.5a reads them.
    [[nodiscard]] std::vector<std::string> getRequiredDeps() const;
    /// `## DefaultState: disabled` - off until the player enables it.
    [[nodiscard]] bool isDefaultDisabled() const;
};

TocFile parseTocText(const std::string& text, const std::string& tocPath);
std::optional<TocFile> parseTocFile(const std::string& tocPath);

} // namespace wowee::addons
