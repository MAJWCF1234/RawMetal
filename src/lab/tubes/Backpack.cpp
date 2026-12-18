// The backpack screen, stocked: weapons in their slots, the grid with everything at its size, the info panel, then the
// selection walked with the arrow keys and an item dragged to a new place. Filmed for the artist.
#include "lab/Lab.h"
#include "lab/LabAccess.h"
#include <string>

namespace retro::lab { namespace {
struct BackpackResult {int items=0,start=-1,moved=-1,cell=-1,after=-1;bool listed=false;};
thread_local BackpackResult pack;
std::string trace;
int cellOf(Game& g,int key){for(const auto& it:g.inventoryItems())if(it.key==key)return it.cell;return -1;}
const bool registered=add({
  .name="backpack",
  .summary="The inventory: everything carried is listed, picked with the keys, dragged to a new place and used",
  .fixtures={"backpack"},
  .setup=[](Scene& s){pack={};Game& g=s.g();LabAccess::setGod(g,true);LabAccess::playerCamera(g);LabAccess::stockBackpack(g);LabAccess::openBackpack(g);},
  .step=[](Scene& s,float){
    Game& g=s.g();InputState in{};
    if(s.frame==1){pack.items=int(g.inventoryItems().size());pack.listed=pack.items>=11;pack.start=LabAccess::backpackCursor(g);pack.cell=cellOf(g,2);}
    if(s.frame==4||s.frame==5){in.menuRight=s.frame==4;}
    if(s.frame==8||s.frame==9){in.menuDown=s.frame==8;}
    if(s.frame==12){   // a whole drag in one step: press on the first aid kit, hold over a cell, let go there
      for(const auto& it:g.inventoryItems())if(it.key==2){const auto r=Game::inventoryRect(it);
        InputState press{};press.fire=true;press.pointerX=Game::Inv::pointer(r.x+8);press.pointerY=Game::Inv::pointer(r.y+8);g.update(press,.02f);
        InputState hold{};hold.fire=true;hold.pointerX=Game::Inv::pointer(Game::Inv::GridX+5*Game::Inv::Cell+8);hold.pointerY=Game::Inv::pointer(Game::Inv::GridY+5*Game::Inv::Cell+8);g.update(hold,.02f);
        InputState lift{};lift.pointerX=hold.pointerX;lift.pointerY=hold.pointerY;g.update(lift,.02f);}}
    g.update(in,.05f);
    if(s.frame>=12&&s.frame<=14)trace+=" f"+std::to_string(s.frame)+":v="+std::to_string(LabAccess::scriptState(g,stateId("inv_cell_2")))+",ptr="+std::to_string(LabAccess::backpackPointer(g))+",drag="+std::to_string(LabAccess::backpackDrag(g))+",sel="+std::to_string(LabAccess::backpackCursor(g))+",open="+std::to_string(g.inventoryOpen());
    if(s.frame==14)pack.after=cellOf(g,2);
  },
  .capture=[](Scene& s,const Frame&){if(s.frame==2)s.shoot("backpack-stocked");if(s.frame==10)s.shoot("backpack-arrowed");if(s.frame==18)s.shoot("backpack-rearranged");},
  .metrics=[](Scene&,Report& r){
    r.check("everything carried is listed",pack.listed,std::to_string(pack.items)+" items");
    r.check("dragging moves an item to the chosen cell",pack.after==5*Game::Inv::Cols+5,"cell "+std::to_string(pack.after)+" from "+std::to_string(pack.cell)+trace);
  }
});
}}
