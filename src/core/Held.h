#pragma once
#include <memory>
namespace retro {
// A drawer in Game whose contents only one .cpp knows, so that adding a float to it is not a reason to compile the
// whole engine again. Game gets copied (saves, tests), so the drawer copies what is in it rather than sharing it.
class Held {
 std::shared_ptr<void> p;std::shared_ptr<void>(*copy)(const void*)=nullptr;
public:
 Held()=default;Held(Held&&)noexcept=default;Held& operator=(Held&&)noexcept=default;
 Held(const Held& o):p(o.p?o.copy(o.p.get()):nullptr),copy(o.copy){}
 Held& operator=(const Held& o){if(this!=&o){p=o.p?o.copy(o.p.get()):nullptr;copy=o.copy;}return *this;}
 template<class T> T& get(){if(!p){p=std::make_shared<T>();copy=[](const void* v)->std::shared_ptr<void>{return std::make_shared<T>(*static_cast<const T*>(v));};}return *static_cast<T*>(p.get());}
 template<class T> const T* peek()const{return static_cast<const T*>(p.get());}
 void clear(){p.reset();}
};
}
