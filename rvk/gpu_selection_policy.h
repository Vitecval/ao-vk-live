#pragma once
#include <string>
#include <cstdint>
namespace rvk::gpu {
inline std::string Identity(const uint8_t* bytes){
    constexpr char hex[]="0123456789abcdef";std::string out;
    for(unsigned i=0;i<16;++i){out+=hex[bytes[i]>>4];out+=hex[bytes[i]&15];}return out;
}
inline bool Valid(const std::string& text){
    if(text.empty())return true;if(text.size()!=32)return false;
    for(char c:text)if(!((c>='0'&&c<='9')||(c>='a'&&c<='f')))return false;
    return text!=std::string(32,'0');
}
inline int Score(int automaticScore,const std::string& requested,const std::string& actual){
    return !requested.empty()&&Valid(requested)&&requested==actual?100+automaticScore:automaticScore;
}
}
