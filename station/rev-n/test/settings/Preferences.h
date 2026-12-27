#pragma once
#include <Arduino.h>
struct Preferences{
 inline static String saved;
 bool begin(const char*,bool){return true;}
 int putString(const char*,String v){saved=v;return v.size();}
 String getString(const char*,const char*){return saved;}
 void end(){}
};
