#pragma once
#include <cstdint>
#include <string>
using String = std::string;
#define isEmpty empty
inline String operator+(const String& a,size_t i){return a + std::to_string(i);}
inline uint32_t esp_random() { return 7; }
struct IPAddress {
  IPAddress(int=0,int=0,int=0,int=0) {}
  bool fromString(const String&) {return true;}
  int operator[](int){return 10;}
  bool operator==(const IPAddress&)const{return false;}
};
