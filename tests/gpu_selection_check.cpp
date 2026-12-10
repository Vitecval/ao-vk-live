#include "gpu_selection_policy.h"
#include <cassert>
#include <cstdio>
int main(){
 using namespace rvk::gpu;const std::string integrated="00112233445566778899aabbccddeeff",dedicated="11223344556677889900aabbccddeeff";
 assert(Valid("")&&Valid(integrated)&&!Valid("GPU 1")&&!Valid(std::string(32,'0')));
 assert(Score(3,"",dedicated)>Score(2,"",integrated));
 assert(Score(2,integrated,integrated)>Score(3,integrated,dedicated));
 assert(Score(3,"ffeeddccbbaa00998877665544332211",dedicated)>Score(2,"ffeeddccbbaa00998877665544332211",integrated));
 uint8_t id[16]={0,0x11,0x22,0x33,0x44,0x55,0x66,0x77,0x88,0x99,0xaa,0xbb,0xcc,0xdd,0xee,0xff};assert(Identity(id)==integrated);
 std::puts("PASS: Automatic prefers dedicated; explicit integrated choice wins; unavailable choices fall back; stable device identities and invalid values checked.");
}
