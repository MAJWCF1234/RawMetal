// The campaign's maps. Each chunk is an authored map file built into the exe (src/assets/campaigns/maps/NNN NAME.rmc,
// resource CampaignMapResourceBase + chunk), read when it is first wanted and kept. It is read as a campaign override is,
// so it stands where the chunk table puts it; a campaign-overrides/ file still plays over it (CampaignExport.cpp).
// What a map cannot carry, its chunk's own C++ behaviour (the lift, the receiving breach...), is listed in
// CampaignExport.cpp Behaviours and stays with the chunk number.
#include "CampaignMaps.h"
#include "CampaignExport.h"
#include "CustomCampaign.h"
#include <array>
#include <mutex>
#include <stdexcept>
namespace retro {
std::shared_ptr<const AuthoredMapData> campaignMap(int level){
 if(level<0||level>=CampaignChunkCount)throw std::out_of_range("no campaign chunk "+std::to_string(level));
 static std::array<std::shared_ptr<const AuthoredMapData>,CampaignChunkCount> maps;
 static std::array<std::once_flag,CampaignChunkCount> read;
 std::call_once(read[size_t(level)],[level]{
  if(level==PrologueChunk){
   // The Security Office prologue: on the grid it takes the campaign's own definition for its chunk.
   auto office=std::make_shared<AuthoredMapData>(*loadEmbeddedPrologueCampaign()->maps.front());
   office->definition=CampaignChunks[PrologueChunk];office->name=CampaignMapNames[PrologueChunk];maps[size_t(level)]=std::move(office);return;}
  auto text=embeddedText(CampaignMapResourceBase+level);
  if(text.empty())throw std::runtime_error("campaign map "+std::to_string(level)+" is not built into this copy");
  maps[size_t(level)]=campaignOverrideFromText(level,std::move(text),CampaignMapNames[size_t(level)]);
 });
 return maps[size_t(level)];
}
}
