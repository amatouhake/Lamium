#include "features/schematic/SectionGroups.h"
void check(bool, char const*);
void sectionGroupsTests() {
    using namespace lamium::schematic::groups;
    using namespace std::chrono_literals;
    check(cubeOf(0) == 0 && cubeOf(3) == 0 && cubeOf(4) == 1 && cubeOf(7) == 1 && cubeOf(8) == 2, "four sections a side share a cube");
    check(cubeOf(-1) == -1 && cubeOf(-4) == -1 && cubeOf(-5) == -2 && cubeOf(-8) == -2, "cubes run on below zero without a gap or a double");
    check(cubeOf(Key{2, 5, -1, 0}) == Key{2, 1, -1, 0} && cubeOf(Key{1, 5, -1, 0}) != cubeOf(Key{2, 5, -1, 0}),
          "a cube belongs to one placement");
    Cube stood;
    add(stood, 400, true, false, 5s);
    add(stood, 0, true, false, 5s);
    add(stood, 600, true, false, 1s);
    check(stood.faces == 2 && stood.vertices == 1000 && joinable(stood), "sections that stood join, counted by their opaque faces");
    Cube one;
    add(one, 400, true, false, 5s);
    add(one, 0, true, false, 5s);
    check(!joinable(one), "one section with faces is left as it is");
    Cube fresh = stood, due = stood, loading = stood;
    add(fresh, 100, true, false, 999ms);
    add(due, 100, true, true, 5s);
    add(loading, 0, false, false, 5s);
    check(!joinable(fresh) && !joinable(due) && !joinable(loading),
          "a section just built, due to be built again or not whole keeps its cube apart, with or without faces");
    Cube large;
    add(large, static_cast<std::uint32_t>(maxVertices), true, false, 5s);
    add(large, 4, true, false, 5s);
    Cube fits;
    add(fits, static_cast<std::uint32_t>(maxVertices) - 4, true, false, 5s);
    add(fits, 4, true, false, 5s);
    check(!joinable(large) && joinable(fits), "a cube joins only within the mesh size known to work");
    Cube waiting = stood;
    waiting.unsettled = true;
    check(!joinable(waiting), "a cube with a section still to be built waits");
}
