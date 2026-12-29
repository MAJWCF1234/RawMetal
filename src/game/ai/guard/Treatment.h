#pragma once
namespace retro {
// Call while there is time to withdraw. The patient, medic and covering
// teammate must agree on eligibility during the entire rendezvous.
constexpr bool guardNeedsTreatment(int health,int damage){
 return health>0&&damage>=health*.4f&&damage<health;
}
}
