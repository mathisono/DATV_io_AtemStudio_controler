#include <Settings.h>
#include <MacroStore.h>
#include <Preferences.h>
#include <cassert>
#include <cstdio>
int main(){
 Settings before=defaultSettings();
 assert(!before.port7 && before.arbitration.inputs[5].source==7);
 assert(saveSettings(before));
 DynamicJsonDocument model(8192);
 assert(!deserializeJson(model,Preferences::saved));
 model.remove("port7");
 Settings next=before;
 String error;
 auto check=[&](){Settings trial=next;bool ok=settingsFromJson(model.as<JsonObjectConst>(),trial,error,true); if(ok)next=trial;return ok;};
 assert(check() && !next.port7);
 model["port7"]=true;
 assert(!check());
 model["atemTransport"]="rs422";
 for(int i=0;i<6;i++) {
   model["inputs"][i]["enabled"]=i<4;
   model["inputs"][i]["source"]=i<4?3+i:4+i;
 }
 assert(check() && next.port7 && next.directRemote);
 assert(saveSettings(next));
 Settings reloaded=defaultSettings();
 assert(loadSettings(reloaded) && reloaded.port7 && reloaded.directRemote);
 assert(reloaded.arbitration.inputs[0].source==3 && !reloaded.arbitration.inputs[5].enabled);
 model["atemTransport"]="hybrid";
 model["atemIp"]="";
 assert(!check());
 model["atemIp"]="192.168.1.240";
 assert(check()&&next.hybrid&&next.directRemote);
 assert(saveSettings(next));
 assert(loadSettings(reloaded)&&reloaded.hybrid&&reloaded.directRemote);
 model["atemTransport"]="ethernet";
 assert(check()&&!next.hybrid&&!next.directRemote);
 model["receiverDesk"]=true;
 model["acquireMs"]=50;model["releaseMs"]=50;
 assert(check()&&!next.receiverDesk&&next.port7); // Saved four-input Rev L profile
 assert(!settingsFromJson(model.as<JsonObjectConst>(),reloaded,error,false));
 model["deskRevision"]="M";
 assert(!check()); // Cannot enable two PCs silently
 for (unsigned i=0;i<6;++i) {
   model["inputs"][i]["enabled"]=true;
   model["inputs"][i]["source"]=(i+2)%6+1;
 }
 assert(!check()); // Each terminal must now equal the ATEM input
 for(unsigned i=0;i<6;++i) model["inputs"][i]["source"]=i+1;
 assert(check()&&next.receiverDesk);
 assert(saveSettings(next)&&loadSettings(reloaded)&&reloaded.receiverDesk);
 model["inputs"][0]["enabled"]=false; assert(!check());
 model["inputs"][0]["enabled"]=true;
 model["inputs"][4]["source"]=7; assert(!check());
 for(unsigned i=0;i<6;++i) model["inputs"][i]["source"]=i+1;
 assert(check()&&next.receiverDesk);
 assert(saveSettings(next)&&loadSettings(reloaded)&&reloaded.arbitration.inputs[0].source==1);
 model["atemTransport"]="hybrid"; assert(!check());
 model.remove("receiverDesk");model.remove("deskRevision");
 assert(!check());
 for(unsigned i=0;i<6;++i){
   model["inputs"][i]["enabled"]=i<4;
   model["inputs"][i]["source"]=i<4?i+3:i+4;
 }
 assert(check()&&!next.receiverDesk);
 model["atemTransport"]="hybrid";
 assert(check());
 model["fallbackSource"]=7;
 assert(!check());
 model["fallbackSource"]=0;
 model["conflictSource"]=7;
 assert(!check());
 model["conflictSource"]=0;
 assert(check());
 model["inputs"][5]["enabled"]=true;
 model["inputs"][5]["source"]=7;
 assert(!check());
 model.remove("port7");
 assert(!settingsFromJson(model.as<JsonObjectConst>(),reloaded,error,false));
 atem::Bank bank;
 bank.pads[0]={"ID",0,0,2,5,0,1};
 bank.pads[7]={"ATEM test",0,0,0,0,100,0};
 bank.revision=49;
 assert(datv::saveBank(bank));
 atem::Bank result;
 assert(datv::loadBank(result));
 assert(result.revision==49 && result.pads[7].slot==100 && result.pads[0].trigger==1);
 assert(!strcmp(result.pads[0].name,"ID"));
 bank.pads[0].slot=8;
 assert(!datv::saveBank(bank));
 assert(datv::loadBank(result) && !result.pads[0].slot);
 Preferences::saved="{}";assert(!datv::loadBank(result));
 puts("PASS: shortcut NVS round trip, malformed storage and mixed native/overlay actions rejected");
 puts("PASS: real Settings.cpp & ArduinoJson, legacy, RS-422, hybrid, Ethernet, guarded saves, simulated NVS reboot and rejection of unsafe maps");
}
