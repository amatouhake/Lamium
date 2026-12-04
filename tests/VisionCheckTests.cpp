#include "features/lighting/VisionCheck.h"
#include <cstring>
#include <limits>
void check(bool, char const*);

namespace {
// What the first twenty bytes of something else read as (addresses seen in
// the probe of 2026-12-03).
lamium::lighting::VisionValues read(std::uint64_t low, std::uint64_t mid, std::uint32_t high) {
    unsigned char bytes[20];
    std::memcpy(bytes, &low, 8);
    std::memcpy(bytes + 8, &mid, 8);
    std::memcpy(bytes + 16, &high, 4);
    lamium::lighting::VisionValues v;
    v.enabled = bytes[0];
    std::memcpy(&v.scale, bytes + 4, 4);
    std::memcpy(&v.fog, bytes + 8, 4);
    std::memcpy(&v.sky, bytes + 12, 4);
    std::memcpy(&v.darkness, bytes + 16, 4);
    return v;
}
}

void visionCheckTests() {
    using namespace lamium::lighting;
    // L-444: the vision as the game sent it, without and with the effect.
    check(visionShaped({0, 0, 0, .938f, 0}), "a vision without night vision is one");
    check(visionShaped({1, 1, 0, .938f, 0}), "a vision with night vision is one");
    check(visionShaped(read(0x3f8000003f43b501, 0x3f70000000000000, 0)), "the bytes after the flag do not matter");
    check(!visionShaped({8, 0, 0, 0, 0}), "a first byte that is no bool is not a vision");
    check(!visionShaped(read(0x0000034220fdcd00, 0x0000034220fdccf0, 0x20fdb920)),
        "three addresses whose first byte is 0 are not a vision");
    check(!visionShaped(read(0x00000341dd20e400, 0x00000341d2e37540, 0x3121d720)), "other addresses are not a vision");
    check(!visionShaped({0, std::numeric_limits<float>::quiet_NaN(), 0, 0, 0}) && !visionShaped({0, 0, -1, 0, 0})
        && !visionShaped({1, 1, 0, 100, 0}), "a scale that is no number, negative or huge is not a vision");

    VisionTrust trust;
    for (int i = 0; i < VisionTrust::needed - 1; ++i) { trust.note(true); trust.frame(); }
    check(!trust.trusted(), "the slot is not changed before enough frames were seen");
    trust.frame();
    check(!trust.trusted(), "a frame without a vision does not count");
    check(trust.note(true) == false, "the frame that completes the count is not yet changed");
    trust.frame();
    check(trust.trusted() && trust.note(true) && trust.note(true), "then one or two a frame are changed");
    check(!trust.note(true) && trust.trusted(), "a third in one frame is passed as it is and the slot stays trusted");
    check(!trust.note(true), "so is every later one of that frame");
    trust.frame();
    check(trust.note(true), "the next frame is changed again");
    check(!trust.note(false) && trust.trusted() && trust.note(true), "one sight of something else is passed as it is, the next one changed");
    VisionTrust early;
    for (int i = 0; i < VisionTrust::needed - 1; ++i) { early.note(true); early.frame(); }
    early.note(false);
    early.frame();
    early.note(true);
    early.frame();
    check(!early.trusted(), "before the slot is trusted, something else starts the count again");

    // Another overload in the slot: many a frame, some of them vision-shaped.
    VisionTrust wrong;
    bool changed = false;
    for (int f = 0; f < 500; ++f) {
        for (int i = 0; i < 20; ++i) changed |= wrong.note(true);
        wrong.frame();
    }
    check(!changed && !wrong.trusted(), "a slot with many a frame is never changed");

    check(answersForEffect(false, nightVisionEffect, true), "night vision is answered for while Night Vision is on");
    check(!answersForEffect(true, nightVisionEffect, true), "a real effect is passed on as it is");
    check(!answersForEffect(false, nightVisionEffect, false) && !answersForEffect(false, 15, true),
        "nothing is answered with Night Vision off or for another effect");
}
