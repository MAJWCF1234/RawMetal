#pragma once
#include "ScriptDefinition.h"
#include "ModelIds.h"
#include <vector>
// What the company keeps in the cupboard: things you find on desks, or buy at the company store, that do something to
// whoever has them (game/Store.cpp). Every map has these without writing a line. A map that wants its own, or wants to
// argue with a price, writes an ITEM_TEXT; one with the same name as a row here replaces it.
namespace retro {
inline const std::vector<ItemText>& stockGoods(){
 static const std::vector<ItemText> stock=[]{std::vector<ItemText> all;
  auto add=[&](const char* id,const char* name,const char* text,float kg,const char* verb,int price,int look)->ItemText&{ItemText t;t.id=stateId(id);t.name=name;t.text=text;t.weight=kg;t.verb=verb;t.price=price;t.look=look;all.push_back(std::move(t));return all.back();};
  {auto& t=add("volt_mine","VOLT MINE","Energy drink. A quarter faster on your feet for a minute. Not recommended by anybody.",.35f,"DRINK",10,model::volt_can);t.speed=1.25f;t.seconds=60;}
  {auto& t=add("field_meal","FIELD MEAL","Pasta and meat. Gives back 25 health. Where running wears you out, you last twice as long for five minutes.",.6f,"EAT",10,model::mre_pouch);t.health=25;t.stamina=2;t.seconds=300;}
  {auto& t=add("bandage","BANDAGE","Clean, mostly. Gives back 20 health, or stops a teammate bleeding.",.1f,"USE",12,model::item_bandage);t.health=20;t.mends=true;}
  {auto& t=add("detta_beer","DETTA BEER","You feel nothing for 45 seconds. You will feel all of it afterwards.",.7f,"DRINK",20,model::glass_bottle);t.numb=true;t.seconds=45;}
  {auto& t=add("suppressor","SUPPRESSOR","For the handgun. Good for about 30 rounds, and the last ten are louder. Nobody signed for it.",.2f,"FIT",40,model::item_suppressor);t.quiet=30;}
  return all;}();
 return stock;
}
}
