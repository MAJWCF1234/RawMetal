#pragma once
#include <array>
#include <cstdint>
#include <memory>
#include <unordered_map>
#include <utility>
namespace retro {
// A hash table that grows a little at a time. One table of a quarter of a million light samples doubles all at once, and
// the frame that added the unlucky sample paid ten milliseconds to move house for everybody. Sixty-four small tables
// double one by one, and nobody notices. Nothing is allocated until something is kept.
template<class Value>class Shares {
 static constexpr size_t Count=64;
 using Table=std::unordered_map<std::uint64_t,Value>;
 std::unique_ptr<std::array<Table,Count>> m_tables;size_t m_size=0;
 static size_t shareOf(std::uint64_t key){return size_t((key*0x9e3779b97f4a7c15ull)>>58);}
public:
 using Hit=typename Table::value_type*;   // stays good while the table grows; null is "not here"
 Shares()=default;
 Shares(Shares&&other)noexcept:m_tables(std::move(other.m_tables)),m_size(std::exchange(other.m_size,0)){}
 Shares&operator=(Shares&&other)noexcept{m_tables=std::move(other.m_tables);m_size=std::exchange(other.m_size,0);return *this;}
 size_t size()const{return m_size;}
 static constexpr Hit end(){return nullptr;}
 Hit find(std::uint64_t key){if(!m_tables)return nullptr;auto&table=(*m_tables)[shareOf(key)];const auto at=table.find(key);return at==table.end()?nullptr:&*at;}
 std::pair<Hit,bool> emplace(std::uint64_t key,const Value&value){if(!m_tables)m_tables=std::make_unique<std::array<Table,Count>>();
  const auto [at,fresh]=(*m_tables)[shareOf(key)].emplace(key,value);m_size+=fresh;return {&*at,fresh};}
 void clear(){m_tables.reset();m_size=0;}
 // Forget one sixty-fourth of it: the share this key would live in.
 void clearShare(std::uint64_t key){if(m_tables){auto&table=(*m_tables)[shareOf(key)];m_size-=table.size();table.clear();}}
};
}
