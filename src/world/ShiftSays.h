#pragma once
#include "World.h"
// What the supervisor says when nobody has written him anything better. The Builder puts these in a map as SHIFT_SAY
// records, where they are the map's own from then on: change them, cut them, or let him read out the lunch menu.
// tools/campaign/waterworks.py reads this file for the Starter Maps, so keep it one line to a line.
namespace retro {
inline const std::vector<ShiftSay>& stockSays(){
 using W=ShiftSay::When;
 static const std::vector<ShiftSay> all{
  {W::Start,"SUPERVISOR: GOOD MORNING, VALUED TEAM MEMBERS. THE CLOCK IS RUNNING. SO SHOULD YOU BE.","shift_start_1"},
  {W::Start,"SUPERVISOR: A NEW SHIFT! I HAVE FORGIVEN YOU FOR THE LAST ONE. I HAVE NOT FORGOTTEN IT.","shift_start_2"},
  {W::Start,"SUPERVISOR: YOU CAME BACK. NOBODY COMES BACK. I HAVE PUT THE KETTLE ON.","shift_start_3"},
  {W::Quota,"SUPERVISOR: THAT IS THE QUOTA. YOU MAY STOP NOW. YOU MAY ALSO NOT.","shift_quota_1"},
  {W::Minute,"SUPERVISOR: ONE MINUTE REMAINING. PLEASE WALK FASTER. I AM BEING POLITE.","shift_minute_1"},
  {W::Met,"SUPERVISOR: YOU MADE THE QUOTA. I TOLD THEM YOU WOULD. THEY LAUGHED AT ME.","shift_met_1"},
  {W::Met,"SUPERVISOR: EXCELLENT WORK! YOUR CREDIT IS AT THE COMPANY STORE. PLEASE EAT SOMETHING.","shift_met_2"},
  {W::Missed,"SUPERVISOR: THE QUOTA WAS MISSED. I HAVE WRITTEN IT DOWN. IN PEN.","shift_missed_1"},
  {W::Missed,"SUPERVISOR: AGAIN. I ASKED THEM TO GIVE YOU ONE MORE CHANCE. I WILL NOT ASK TWICE.","shift_missed_2"},
  {W::Down,"SUPERVISOR: A TEAM MEMBER IS ON THE FLOOR. THAT IS NOT AN APPROVED BREAK. GO AND GET THEM.","shift_down_1"},
  {W::Fetch,"SUPERVISOR: NOBODY IS STANDING. STAY WHERE YOU ARE. I AM SENDING SOMEBODY TO CARRY YOU.","shift_fetch_1"},
  {W::Lost,"SUPERVISOR: THAT WAS THE LAST WARNING. I AM SO SORRY. RUN.","shift_lost_1"},
  {W::Outlast,"SUPERVISOR: YOU ARE STILL ALIVE. I WILL TELL THEM I MISSED.","shift_outlast_1"},
  {W::Over,"SUPERVISOR: YOU ARE ALL DISMISSED. THE NEXT CREW STARTS AT SIX. THEY ALWAYS LOOK LIKE YOU.","shift_over_1"},
  {W::Spend,"SUPERVISOR: YOU HAVE CREDIT AT THE COMPANY STORE. YOU EARNED IT. YOU CANNOT SPEND IT ANYWHERE ELSE.","shift_spend_1"},
  {W::Spend,"SUPERVISOR: YOUR CREDIT IS STILL AT THE COMPANY STORE. SO ARE THE BANDAGES. I WOULD BUY THE BANDAGES.","shift_spend_2"},
  {W::Store,"SUPERVISOR: WELCOME TO THE COMPANY STORE! PLEASE SPEND YOUR MONEY. IT WAS OURS FIRST.","shift_store_1"},
  {W::Store,"SUPERVISOR: TAKE YOUR TIME. BUY SOMETHING NICE FOR YOURSELF. AND SOMETHING FOR WHOEVER GETS HURT.","shift_store_2"},
  {W::Bought,"SUPERVISOR: THANK YOU FOR SHOPPING WITH YOUR EMPLOYER. THERE ARE NO REFUNDS.","shift_bought_1"},
  {W::Bought,"SUPERVISOR: ONE BEER. I DID NOT SEE THAT. I SEE EVERYTHING.","shift_bought_beer","detta_beer"},
  {W::Bought,"SUPERVISOR: YOU ARE EATING. GOOD. I WAS WORRIED.","shift_bought_meal","field_meal"},
  {W::Bought,"SUPERVISOR: BANDAGES. YOU KNOW SOMETHING I DO NOT.","shift_bought_bandage","bandage"},
  {W::Bought,"SUPERVISOR: A VOLT MINE! PLEASE STAND WELL BACK. FURTHER THAN THAT.","shift_bought_mine","volt_mine"},
  {W::Short,"SUPERVISOR: THAT COSTS MORE THAN YOU HAVE. DIG FASTER.","shift_short_1"},
  {W::Closed,"SUPERVISOR: THE STORE IS CLOSED. YOU ARE AT WORK. SO AM I.","shift_closed_1"},
  {W::Done,"SUPERVISOR: THANK YOU. I HAVE PUT A GOLD STAR NEXT TO YOUR NAME. IT IS THE ONLY ONE.","shift_done_1"},
  {W::Done,"SUPERVISOR: YOU DID IT. I WATCHED THE WHOLE TIME. IN SUPPORT.","shift_done_2"},
  {W::Late,"SUPERVISOR: NEVER MIND. I WILL DO IT MYSELF. I WILL THINK ABOUT YOU WHILE I DO IT.","shift_late_1"},
  {W::Late,"SUPERVISOR: YOU WERE BUSY. I UNDERSTAND. THE LAST CREW WAS ALSO BUSY.","shift_late_2"}};
 return all;
}
}
