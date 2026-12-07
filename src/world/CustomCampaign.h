#pragma once
#include "World.h"
#include <filesystem>
#include <memory>
#include <string>
#include <vector>

namespace retro {
std::vector<std::shared_ptr<const CustomCampaign>> loadCustomCampaignDirectory(
    const std::filesystem::path& directory,
    std::vector<std::string>* errors=nullptr);
// Packs are ".rmc" (RawMetal Campaign) text files; ".txt" still loads so a map can be drafted in Notepad.
bool isCustomCampaignFile(const std::filesystem::path& path);
std::shared_ptr<const CustomCampaign> loadCustomCampaignFile(const std::filesystem::path& path);
std::shared_ptr<const CustomCampaign> loadCustomCampaignText(std::string text,std::string sourceFile);
// Embedded one-file release payload (assets.rc id 346).
std::shared_ptr<const CustomCampaign> loadEmbeddedExclusionZoneCampaign();
// The game's own deathmatch map (assets.rc id 3398): first in the Host page's list for deathmatch.
inline constexpr const char* DeathmatchMapFile="IndustryDeathmatch.rmc";
std::shared_ptr<const CustomCampaign> loadEmbeddedDeathmatchCampaign();
// The main campaign's opening (assets.rc id 398). New Game starts here and its
// ENTER_CAMPAIGN hands off to campaign Map 0. It is not listed in Custom Maps.
std::shared_ptr<const CustomCampaign> loadEmbeddedPrologueCampaign();
// An embedded text resource (an authored map file built into the exe), empty when there is none.
std::string embeddedText(int id);
// A Cleanup-force man on a keyed (scripted) track with no health could be shot,
// flinch and never die. Each one gets a man's health and its own damage and
// dead states, so a round kills him like any other (the body falls through the
// track's dead pose). Story people (civilian visuals) and bodies are left alone.
// Returns how many were given life. Run on campaign and custom maps alike.
int armScriptedCleanup(AuthoredMapData& map);
// Built-in payloads that saves may reference without a custom-maps folder.
std::shared_ptr<const CustomCampaign> builtInCampaignForKey(std::uint64_t key);
}
