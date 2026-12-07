#include "features/map/RadarFaces.h"
#include "features/map/SkinGeometry.h"
#include "features/visuals/PackImage.h"
#include "app/Runtime.h"
#include "ui/Widgets.h"
#include "mc/client/game/IClientInstance.h"
#include "mc/client/gui/GuiData.h"
#include "mc/client/renderer/screen/MinecraftUIRenderContext.h"
#include "mc/deps/core/container/Blob.h"
#include "mc/deps/core/image/Image.h"
#include "mc/client/model/geom/Cube.h"
#include "mc/client/model/geom/ModelPart.h"
#include "mc/client/model/models/DataDrivenGeometry.h"
#include "mc/client/model/models/Model.h"
#include "mc/world/actor/animation/BoneOrientation.h"
#include "mc/deps/core/math/Vec3.h"
#include "mc/client/renderer/TextureGroup.h"
#include "mc/client/renderer/actor/ActorRenderDispatcher.h"
#include "mc/client/renderer/actor/DataDrivenRenderer.h"
#include "mc/deps/core/file/PathView.h"
#include "mc/deps/core/resource/ResourceLocation.h"
#include "mc/deps/core_graphics/ImageBuffer.h"
#include "mc/deps/core_graphics/ImageDescription.h"
#include "mc/deps/core_graphics/enums/TextureFormat.h"
#include "mc/deps/minecraft_renderer/renderer/TexturePtr.h"
#include "mc/world/actor/Actor.h"
#include "mc/world/actor/ActorDataIDs.h"
#include "mc/world/actor/ActorFlags.h"
#include "mc/world/actor/SynchedActorDataEntityWrapper.h"
#include "mc/world/actor/player/Player.h"
#include "mc/world/actor/player/SerializedSkinImpl.h"
#include "mc/world/actor/player/SerializedSkinRef.h"
#include "mc/util/ThreadOwner.h"
#include "mc/deps/json/Value.h"
#include "mc/world/actor/player/AnimatedImageData.h"
#include "mc/world/actor/player/persona/AnimatedTextureType.h"
#include <algorithm>
#include <cmath>
#include <filesystem>
#include <format>
#include <fstream>
#include <map>
#include <functional>
#include <numbers>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace lamium::map::faces {
namespace {
std::unordered_map<std::string, int> byRenderer; // -1: this kind has no face.
std::vector<Face> found;
// Every face in one runtime texture, uploaded again when one is added.
std::vector<std::uint32_t> atlas;
bool atlasDirty = false, atlasUploaded = false;
// Radar marks (L-458): faces and dots baked at screen pixels in their own texture, by what they show and
// their outline, for one mark size at a time. -1: nothing to show.
std::vector<std::uint32_t> marks;
struct MarkSlot { int slot, width, height; };
std::unordered_map<std::uint64_t, MarkSlot> markSlots;
MarkAtlas marksLayout;
int marksPixels = 0, marksUsed = 0;
bool marksDirty = false, marksUploaded = false, marksMissed = false;
ResourceLocation const& atlasLocation() {
    // Never destroyed: its destructor is game code, which must not run while
    // the process tears down after the game.
    static auto const* location = new ResourceLocation(Core::PathView("lamium/radar-faces"), ResourceFileSystem::Raw);
    return *location;
}
ResourceLocation const& marksLocation() {
    static auto const* location = new ResourceLocation(Core::PathView("lamium/radar-marks"), ResourceFileSystem::Raw);
    return *location;
}
bool upload(IClientInstance& client, ResourceLocation const& location, std::vector<std::uint32_t> const& pixels, int side, bool uploaded) {
    auto group = client.getTextureGroup();
    if (!group) return false;
    mce::Image image(side, side, mce::ImageFormat::RGBA8Unorm, mce::ImageUsage::SRGB);
    image.mAlphaUsage = mce::AlphaUsage::Transparent;
    image.setRawImage(mce::Blob(reinterpret_cast<std::uint8_t const*>(pixels.data()), pixels.size() * sizeof(std::uint32_t)));
    cg::ImageBuffer buffer(std::move(image));
    if (uploaded) return group->updateTextureInPlace(location, std::move(buffer));
    group->uploadTexture(location, std::move(buffer));
    return true;
}
// New kinds looked up per frame; each may load a texture.
constexpr int loadsPerFrame = 2;
int loadsLeft = 0;
int logged = 0;
void log(std::string const& text) {
    if (++logged > 12) return;
    try { Runtime::instance().self().getLogger().info("Radar faces: {}", text); } catch (...) {}
}
// The parts a kind's face is seen from (faceRecipe), as boxes with all six
// faces and the turns that place them. Cube origins and pivots are model
// coordinates, y up (checked in game 2026-10-02). A part keeps its pivot as
// its offset from its parent's, y the other way, and a root's from y 24
// (matched against the game's model files 2026-11-26, L-330).
Vec3d pivotOf(ModelPart const& part, int depth = 0) {
    auto const& pos = *part.mPos;
    if (!part.mParent || depth > 16) return {pos.x, 24 - pos.y, pos.z};
    Vec3d const parent = pivotOf(*part.mParent, depth + 1);
    return {parent.x + pos.x, parent.y - pos.y, parent.z + pos.z};
}
// A part's bone in the geometry that holds it: its rest turn and pivot. The parts' own mRot and mPos are not
// the model's: the game writes the pose of the mob it drew last into the shared model (as
// schematic/EntityModels.cpp found), and a face built from them was that mob's, a guardian looking down
// (elder guardians, seen 2026-11-26).
BoneOrientation const* restBone(Model const& model, ModelPart const& part) {
    std::less<ModelPart const*> const before;
    for (auto const& geometry : *model.mGeometries) {
        if (!geometry) continue;
        auto const& parts = *geometry->mModelParts;
        if (parts.empty() || before(&part, parts.data()) || !before(&part, parts.data() + parts.size())) continue;
        auto const& bones = *geometry->mDefaultBoneOrientations;
        int const index = part.mBoneOrientationIndex;
        return index >= 0 && index < static_cast<int>(bones.size()) ? &bones[static_cast<size_t>(index)] : nullptr;
    }
    return nullptr;
}
#ifdef LAMIUM_RADAR_ICON_PROBE
// Research builds: where a part's live turn or pivot is not its rest one when a face is built.
void probePose(ModelPart const& part, Turn const& live, Turn const& rest) {
    static int lines = 0;
    auto far = [](Vec3d a, Vec3d b) { return std::abs(a.x - b.x) + std::abs(a.y - b.y) + std::abs(a.z - b.z) > .01; };
    bool const turned = far(live.angles, rest.angles), moved = far(live.pivot, rest.pivot);
    if ((!turned && !moved) || ++lines > 200) return;
    try {
        Runtime::instance().self().getLogger().info(
            "Radar faces: {} live rot ({:.3f},{:.3f},{:.3f}) rest ({:.3f},{:.3f},{:.3f}); live pivot ({:.2f},{:.2f},{:.2f}) rest ({:.2f},{:.2f},{:.2f})",
            part.mName->getString(), live.angles.x, live.angles.y, live.angles.z, rest.angles.x, rest.angles.y, rest.angles.z,
            live.pivot.x, live.pivot.y, live.pivot.z, rest.pivot.x, rest.pivot.y, rest.pivot.z);
    } catch (...) {}
}
#endif
std::vector<Turn> partTurns(Model const& model, ModelPart const& part) {
    std::vector<Turn> turns;
    int depth = 0;
    for (ModelPart const* at = &part; at && depth < 16; at = at->mParent, ++depth) {
        auto const& rot = *at->mRot;
        Turn turn{pivotOf(*at), {rot.x, rot.y, rot.z}};
        if (auto const* bone = restBone(model, *at)) {
            // Degrees in the file's signs, which the parts keep in radians (L-330).
            Vec3 const rest = reinterpret_cast<Vec3 const*>(&bone->mDefaultTransform->mData)[1];
            constexpr double radians = std::numbers::pi / 180;
            Turn const still{{bone->mPivot->x, bone->mPivot->y, bone->mPivot->z}, {rest.x * radians, rest.y * radians, rest.z * radians}};
#ifdef LAMIUM_RADAR_ICON_PROBE
            probePose(*at, turn, still);
#endif
            turn = still;
        } else log(std::format("no rest pose for the part {}; its pose as last drawn is used", at->mName->getString()));
        if (turn.angles.x != 0 || turn.angles.y != 0 || turn.angles.z != 0) turns.push_back(turn);
    }
    return turns;
}
// `tint`: the color multiplied in by each texel's alpha (ModelBox::tint, a sheep's wool).
void addPart(Model const& model, ModelPart const& part, FaceRecipe const& recipe, std::vector<ModelBox>& out, int depth,
             std::uint32_t tint = 0) {
    if (depth > 4 || !drawnPart(recipe, part.mName->getString())) return;
    std::vector<Turn> const turns = partTurns(model, part);
    int taken = 0;
    for (auto const& cube : *part.mCubes) {
        int const index = taken++;
        if (depth == 0 && recipe.cubes > 0 && index >= recipe.cubes) break;
        double const k = recipe.scale;
        bool const grown = depth == 0 && recipe.grow > 0 && index >= recipe.grownFrom;
        double const g = grown ? recipe.grow : 0;
        Vec3d const from{cube.mOrigin->x * k - g, cube.mOrigin->y * k - g, cube.mOrigin->z * k - g};
        ModelBox box{from, {cube.mOrigin->x * k + cube.mSize->x * k + g, cube.mOrigin->y * k + cube.mSize->y * k + g,
                            cube.mOrigin->z * k + cube.mSize->z * k + g},
                     cube.mMirrored, {}, {}, drawnOnTop(recipe, part.mName->getString()), tint};
        for (int side = 0; side < 6; ++side) {
            auto const& face = (*cube.mFaceData)[static_cast<size_t>(side)];
            box.faces[side] = {face.mUV->x, face.mUV->y, face.mUVSize->x, face.mUVSize->y, face.mFaceValid};
        }
        auto const& rot = *cube.mRotation;
        if (rot.x != 0 || rot.y != 0 || rot.z != 0) box.turns.push_back({{cube.mCubePivot->x, cube.mCubePivot->y, cube.mCubePivot->z}, {rot.x, rot.y, rot.z}});
        box.turns.insert(box.turns.end(), turns.begin(), turns.end());
        out.push_back(std::move(box));
    }
    if (recipe.children)
        for (auto const* child : *part.mChildren)
            if (child) addPart(model, *child, recipe, out, depth + 1, tint);
}
double partVolume(ModelPart const& part, int depth = 0) {
    double volume = 0;
    for (auto const& cube : *part.mCubes) volume += std::abs(cube.mSize->x * cube.mSize->y * cube.mSize->z);
    if (depth < 4)
        for (auto const* child : *part.mChildren)
            if (child) volume += partVolume(*child, depth + 1);
    return volume;
}
struct ModelBoxes {
    std::vector<ModelBox> boxes;
    float textureWidth = 0;
};
// A renderer holds its adult's and its baby's geometry, or its variants' (a cow's per climate): of the parts
// with a wanted name, the first near the largest, so the adult's, and of variants the default skin's.
std::optional<ModelBoxes> modelBoxes(Model const& model, FaceRecipe const& recipe, std::uint32_t tint) {
    ModelBoxes out;
    for (auto name : recipe.parts) {
        double largest = 0;
        for (auto const* part : *model.mAllParts)
            if (part && part->mName->getString() == name) largest = std::max(largest, partVolume(*part));
        ModelPart const* best = nullptr;
        for (auto const* part : *model.mAllParts)
            if (part && part->mName->getString() == name && partVolume(*part) >= largest * .75) { best = part; break; }
        if (!best) continue;
        if (out.textureWidth <= 0) out.textureWidth = best->mTexSize->x;
        addPart(model, *best, recipe, out.boxes, 0, tint);
    }
    if (out.boxes.empty()) return std::nullopt;
    return out;
}
std::string faceTexture(DataDrivenRenderer& dataDriven, std::string const& renderer) {
    std::string texture(baseTexture(renderer));
    if (texture.empty())
        if (auto const& location = dataDriven.mDefaultSkin->mResourceLocationPtr.get(); location)
            texture = location->mPath->value;
    return texture;
}
// A picture used whole (FaceRecipe::image), at eight texels a side as a head.
std::optional<Face> pictureFace(IClientInstance& client, std::string_view path) {
    auto image = visuals::readPackImage(client.getResourcePackManager(), std::string(path));
    if (!image || image->width <= 0 || image->height <= 0) return std::nullopt;
    if (image->rgba.size() < static_cast<size_t>(image->width) * image->height * 4) return std::nullopt;
    return reduceFace(packedPicture(image->rgba.data(), image->width, image->height), image->width, image->height, image->width / 8.0);
}
// `variant`: the texture the mob's look picks (lookTexture), or empty for the kind's own; `tint` as addPart's.
std::optional<Face> load(IClientInstance& client, DataDrivenRenderer& dataDriven, std::string const& renderer,
                         std::string const& variant = {}, bool sheared = false, bool elder = false, std::uint32_t tint = 0) {
    FaceRecipe const recipe = faceRecipe(renderer, sheared, elder);
    if (!recipe.image.empty()) return pictureFace(client, recipe.image);
    auto model = dataDriven.mModel.get();
    if (!model) return std::nullopt;
    auto boxes = modelBoxes(*model, recipe, tint);
    if (!boxes) return std::nullopt;
    std::string texture = variant.empty() ? faceTexture(dataDriven, renderer) : variant;
    if (texture.empty()) return std::nullopt;
    auto image = visuals::readPackImage(client.getResourcePackManager(), texture);
    if (!image || image->width <= 0 || image->height <= 0) return std::nullopt;
    int width = image->width, height = image->height;
    // Textures may be finer than the model's texture units.
    double texels = boxes->textureWidth > 0 ? width / boxes->textureWidth : 1;
    auto face = projectFace(image->rgba.data(), width, height, texels, boxes->boxes,
                            {recipe.yaw, recipe.pitch, recipe.rows, recipe.columns, recipe.aligned, recipe.oneSided, recipe.side, recipe.picked,
                             recipe.centered});
    if (face && recipe.fine > 1)
        if (auto fine = projectFace(image->rgba.data(), width, height, texels, boxes->boxes,
                                    {recipe.yaw, recipe.pitch, recipe.rows, recipe.columns, false, false, recipe.side, false, false, recipe.fine}))
            keepSource(*face, fine->pixels, fine->width, fine->height);
    return face;
}
std::optional<Face> load(IClientInstance& client, Actor& actor, std::string const& renderer, std::string const& variant, bool sheared,
                         bool elder, std::uint32_t tint) {
    auto dispatcher = client.getEntityRenderDispatcher();
    if (!dispatcher) return std::nullopt;
    auto dataDriven = dispatcher->getDataDrivenRenderer(actor.getActorRendererId());
    if (!dataDriven) return std::nullopt;
    return load(client, *dataDriven, renderer, variant, sheared, elder, tint);
}
#ifdef LAMIUM_RADAR_ICON_PROBE
// The research pictures' background, behind clear pixels.
constexpr std::uint32_t probeGray = packColor(96, 96, 96);
void writeBmp(std::string const& name, std::uint32_t const* px, int width, int height) {
    try {
        std::ofstream out(Runtime::instance().self().getModDir() / "logs" / name, std::ios::binary);
        auto put = [&](std::uint32_t v, int bytes) { for (int b = 0; b < bytes; ++b) out.put(static_cast<char>((v >> (8 * b)) & 0xff)); };
        std::uint32_t data = static_cast<std::uint32_t>(width * height * 4);
        out.put('B'); out.put('M'); put(54 + data, 4); put(0, 4); put(54, 4);
        put(40, 4); put(static_cast<std::uint32_t>(width), 4); put(static_cast<std::uint32_t>(-height), 4); put(1, 2); put(32, 2);
        put(0, 4); put(data, 4); put(2835, 4); put(2835, 4); put(0, 4); put(0, 4);
        for (int i = 0; i < width * height; ++i) {
            auto c = px[i];
            out.put(static_cast<char>(channel(c, 2))); out.put(static_cast<char>(channel(c, 1)));
            out.put(static_cast<char>(channel(c, 0))); out.put(static_cast<char>(0xff));
        }
    } catch (...) {}
}
// Research builds only: every face built so far, outlined and x4, to
// logs/radar-faces.bmp, in the order logged with "face #N".
void dumpFaces() {
    constexpr int zoom = 4, cell = faceCellSide * zoom + 4, perRow = 8;
    int count = static_cast<int>(found.size()), rows = (count + perRow - 1) / perRow;
    int width = perRow * cell, height = std::max(1, rows) * cell;
    std::vector<std::uint32_t> px(static_cast<size_t>(width) * height, probeGray);
    for (int i = 0; i < count; ++i) {
        auto at = faceAtlasCell(i);
        int ox = (i % perRow) * cell + 2, oy = (i / perRow) * cell + 2;
        for (int y = 0; y < faceCellSide * zoom; ++y)
            for (int x = 0; x < faceCellSide * zoom; ++x) {
                auto c = atlas[static_cast<size_t>(at.y + y / zoom) * faceAtlasSide + at.x + x / zoom];
                if (c >> 24) px[static_cast<size_t>(oy + y) * width + ox + x] = c;
            }
    }
    writeBmp("radar-faces.bmp", px.data(), width, height);
}
// An unread skin (L-87): its image (clear pixels shown grey) and every
// geometry text, as logs/skin-N.*, N in the order logged.
void dumpSkin(int n, std::uint8_t const* rgba, int width, int height, std::initializer_list<std::string> texts) {
    std::vector<std::uint32_t> px(static_cast<size_t>(width) * height);
    for (size_t i = 0; i < px.size(); ++i) {
        auto const* p = rgba + i * 4;
        px[i] = p[3] ? packColor(p[0], p[1], p[2]) : probeGray;
    }
    writeBmp(std::format("skin-{}.bmp", n), px.data(), width, height);
    int part = 0;
    for (auto const& text : texts)
        try {
            std::ofstream(Runtime::instance().self().getModDir() / "logs" / std::format("skin-{}-{}.json", n, part++)) << text;
        } catch (...) {}
}
// Research builds only (L-330): once per world, every data-driven renderer's face built apart from the radar's
// own atlas, to logs/radar-sweep.bmp (cells in reading order, eight a row), and what each was built from to
// logs/radar-sweep.txt: the head part or every part's name, each head cube's rotation, pivot and mirror, the
// front face's UV and its rotation, the texture and its size against the model's.
bool swept = false;
std::string vec(Vec3 const& v) { return std::format("({:g},{:g},{:g})", v.x, v.y, v.z); }
void describePart(ModelPart const& part, std::string& out, int depth) {
    if (depth > 4) return;
    out += std::format("    part {}{} pos {} rot {} mirror {} cubes {} meshes {}\n", std::string(static_cast<size_t>(depth) * 2, ' '),
                       part.mName->getString(), vec(*part.mPos), vec(*part.mRot), static_cast<bool>(part.mMirror), part.mCubes->size(),
                       part.mTextureMeshes->size());
    for (auto const& cube : *part.mCubes) {
        auto const& face = (*cube.mFaceData)[2];
        out += std::format("      cube origin {} size {} rot {} pivot {} mirrored {} front uv ({:g},{:g}) size ({:g},{:g}) uvrot {} valid {}\n",
                           vec(*cube.mOrigin), vec(*cube.mSize), vec(*cube.mRotation), vec(*cube.mCubePivot),
                           static_cast<bool>(cube.mMirrored), face.mUV->x, face.mUV->y, face.mUVSize->x, face.mUVSize->y,
                           static_cast<int>(face.mUvRotation), static_cast<bool>(face.mFaceValid));
    }
    for (auto const* child : *part.mChildren)
        if (child) describePart(*child, out, depth + 1);
}
// Research builds only (L-411): every renderer's model (each geometry's parts with their rest and last drawn
// pose, their cubes and all six faces' texture rectangles) to logs/radar-dump/models.json, and the textures its
// faces are built from as raw RGBA files beside it, so a face can be worked out again outside the game.
std::string jsonText(std::string_view text) {
    std::string out = "\"";
    for (char c : text) {
        if (c == '"' || c == '\\') out += '\\';
        if (static_cast<unsigned char>(c) >= 0x20) out += c;
    }
    return out + "\"";
}
std::string triple(Vec3 const& v) { return std::format("[{:g},{:g},{:g}]", v.x, v.y, v.z); }
void dumpModels(IClientInstance& client, std::vector<std::pair<std::string, DataDrivenRenderer*>> const& renderers) {
    auto const dir = Runtime::instance().self().getModDir() / "logs" / "radar-dump";
    std::error_code failed;
    std::filesystem::create_directories(dir, failed);
    std::map<std::string, std::string> textures; // a path's entry in the file
    auto texture = [&](std::string const& path) {
        if (path.empty() || textures.contains(path)) return;
        std::string entry = "null";
        try {
            auto image = visuals::readPackImage(client.getResourcePackManager(), path);
            if (image && image->width > 0 && image->height > 0
                && image->rgba.size() >= static_cast<size_t>(image->width) * static_cast<size_t>(image->height) * 4) {
                std::string const file = std::format("{}.rgba", textures.size());
                std::ofstream(dir / file, std::ios::binary)
                    .write(reinterpret_cast<char const*>(image->rgba.data()), static_cast<std::streamsize>(image->width) * image->height * 4);
                entry = std::format("{{\"file\":{},\"width\":{},\"height\":{}}}", jsonText(file), image->width, image->height);
            }
        } catch (...) {}
        textures.emplace(path, std::move(entry));
    };
    std::ofstream out(dir / "models.json", std::ios::binary);
    out << "{\"renderers\":[";
    bool firstRenderer = true;
    std::less<ModelPart const*> const before;
    for (auto const& [name, renderer] : renderers) {
        try {
            std::string const skin = faceTexture(*renderer, name);
            texture(skin);
            std::string variants;
            for (int v = 0; v < 64; ++v) {
                std::string const path = variantTexture(name, v);
                if (path.empty()) break;
                texture(path);
                variants += (v ? "," : "") + jsonText(path);
            }
            texture(lookTexture(name, -1, true));
            std::string entry = std::format("{{\"name\":{},\"texture\":{},\"variants\":[{}],\"geometries\":[", jsonText(name), jsonText(skin), variants);
            auto model = renderer->mModel.get();
            std::string order;
            if (model) {
                auto const& geometries = *model->mGeometries;
                for (size_t g = 0; g < geometries.size(); ++g) {
                    if (g) entry += ",";
                    auto const& geometry = geometries[g];
                    if (!geometry) { entry += "null"; continue; }
                    auto const& parts = *geometry->mModelParts;
                    auto const& bones = *geometry->mDefaultBoneOrientations;
                    entry += std::format("{{\"name\":{},\"parts\":[", jsonText(geometry->mGeoName->getString()));
                    for (size_t i = 0; i < parts.size(); ++i) {
                        auto const& part = parts[i];
                        long long parent = -1;
                        if (ModelPart const* p = part.mParent; p && !before(p, parts.data()) && before(p, parts.data() + parts.size()))
                            parent = p - parts.data();
                        int const index = part.mBoneOrientationIndex;
                        BoneOrientation const* bone = index >= 0 && index < static_cast<int>(bones.size()) ? &bones[static_cast<size_t>(index)] : nullptr;
                        Vec3 const rest = bone ? reinterpret_cast<Vec3 const*>(&bone->mDefaultTransform->mData)[1] : Vec3{};
                        Vec3 const pivot = bone ? Vec3{*bone->mPivot} : Vec3{};
                        entry += std::format("{}{{\"name\":{},\"parent\":{},\"texSize\":[{:g},{:g}],\"neverRender\":{},\"hasBone\":{},\"restRot\":{},"
                                             "\"restPivot\":{},\"liveRot\":{},\"livePos\":{},\"cubes\":[",
                                             i ? "," : "", jsonText(part.mName->getString()), parent, part.mTexSize->x, part.mTexSize->y,
                                             static_cast<bool>(part.mNeverRender), bone != nullptr, triple(rest), triple(pivot), triple(*part.mRot),
                                             triple(*part.mPos));
                        bool firstCube = true;
                        for (auto const& cube : *part.mCubes) {
                            entry += std::format("{}{{\"origin\":{},\"size\":{},\"rot\":{},\"pivot\":{},\"mirrored\":{},\"faces\":[", firstCube ? "" : ",",
                                                 triple(*cube.mOrigin), triple(*cube.mSize), triple(*cube.mRotation), triple(*cube.mCubePivot),
                                                 static_cast<bool>(cube.mMirrored));
                            firstCube = false;
                            for (int side = 0; side < 6; ++side) {
                                auto const& face = (*cube.mFaceData)[static_cast<size_t>(side)];
                                entry += std::format("{}[{:g},{:g},{:g},{:g},{},{}]", side ? "," : "", face.mUV->x, face.mUV->y, face.mUVSize->x,
                                                     face.mUVSize->y, static_cast<bool>(face.mFaceValid) ? 1 : 0, static_cast<int>(face.mUvRotation));
                            }
                            entry += "]}";
                        }
                        entry += "]}";
                    }
                    entry += "]}";
                }
                // The order the model lists its parts in, which picks one of several of a name (modelBoxes).
                for (auto const* part : *model->mAllParts) {
                    long long in = -1, at = -1;
                    for (size_t g = 0; part && g < geometries.size() && in < 0; ++g) {
                        if (!geometries[g]) continue;
                        auto const& parts = *geometries[g]->mModelParts;
                        if (!parts.empty() && !before(part, parts.data()) && before(part, parts.data() + parts.size()))
                            in = static_cast<long long>(g), at = part - parts.data();
                    }
                    order += std::format("{}[{},{}]", order.empty() ? "" : ",", in, at);
                }
            }
            entry += std::format("],\"allParts\":[{}]}}", order);
            out << (firstRenderer ? "" : ",") << entry;
            firstRenderer = false;
        } catch (...) {}
    }
    // Layers the game draws over a kind's skin, where its face may be (L-411).
    for (auto const* worn : {"textures/entity/skeleton/bogged_clothes", "textures/entity/sulfur_cube/sulfur_cube_outer",
                             "textures/entity/sulfur_cube/sulfur_cube_outer_small"})
        texture(worn);
    out << "],\"textures\":{";
    bool firstTexture = true;
    for (auto const& [path, entry] : textures) {
        out << (firstTexture ? "" : ",") << jsonText(path) << ":" << entry;
        firstTexture = false;
    }
    out << "}}";
    Runtime::instance().self().getLogger().info("Radar faces: {} models and {} textures to logs/radar-dump", renderers.size(), textures.size());
}
// The picture cell `cell` was reduced from, as RGBA bytes in logs/radar-full/<cell>.rgba (L-457).
void writeFull(int cell, Face const& face, std::string& text) {
    try {
        auto const dir = Runtime::instance().self().getModDir() / "logs" / "radar-full";
        std::filesystem::create_directories(dir);
        Face const full = sourceOf(face);
        std::ofstream out(dir / std::format("{}.rgba", cell), std::ios::binary);
        for (int i = 0; i < full.width * full.height; ++i) {
            auto c = full.pixels[static_cast<size_t>(i)];
            for (int b = 0; b < 3; ++b) out.put(static_cast<char>(channel(c, b)));
            out.put(static_cast<char>(c >> 24 ? 255 : 0));
        }
        text += std::format("  full {}x{}\n", full.width, full.height);
    } catch (...) {}
}
void sweepAll(IClientInstance& client) {
    auto dispatcher = client.getEntityRenderDispatcher();
    if (!dispatcher) return;
    std::vector<std::pair<std::string, DataDrivenRenderer*>> renderers;
    for (auto const& [name, renderer] : *dispatcher->mDataDrivenRenderers)
        if (renderer) renderers.emplace_back(name.getString(), renderer.get());
    std::sort(renderers.begin(), renderers.end(), [](auto const& a, auto const& b) { return a.first < b.first; });
    std::string text = std::format("{} data-driven renderers, {} others\n", renderers.size(), dispatcher->mNonDataDrivenRenderers->size());
    for (auto const& entry : *dispatcher->mNonDataDrivenRenderers) text += "  not data-driven: " + entry.first.getString() + "\n";
    std::vector<Face> faces;
    for (size_t i = 0; i < renderers.size(); ++i) {
        auto const& [name, renderer] = renderers[i];
        text += std::format("#{} {}\n", i, name);
        try {
            std::string texture = faceTexture(*renderer, name);
            text += std::format("  texture {} ({})", texture.empty() ? "none" : texture, baseTexture(name).empty() ? "default skin" : "baseTexture");
            if (!texture.empty())
                if (auto image = visuals::readPackImage(client.getResourcePackManager(), texture))
                    text += std::format(" {}x{}", image->width, image->height);
            text += "\n";
            auto model = renderer->mModel.get();
            if (!model) { text += "  no model\n"; continue; }
            int heads = 0;
            std::string names;
            for (auto const* part : *model->mAllParts) {
                if (!part) continue;
                names += " " + part->mName->getString();
                if (part->mName->getString() != "head") continue;
                if (heads++ == 0) text += std::format("  head texSize ({:g},{:g})\n", part->mTexSize->x, part->mTexSize->y);
                describePart(*part, text, 0);
            }
            if (heads != 1) text += std::format("  {} head parts; all parts:{}\n", heads, names);
            if (auto face = load(client, *renderer, name)) {
                text += std::format("  face {}x{} in cell {}\n", face->width, face->height, faces.size());
                writeFull(static_cast<int>(faces.size()), *face, text);
                faces.push_back(std::move(*face));
            } else text += "  no face\n";
            for (int v = 1; !variantTexture(name, v).empty(); ++v)
                if (auto face = load(client, *renderer, name, variantTexture(name, v))) {
                    text += std::format("  variant {} face {}x{} in cell {}\n", v, face->width, face->height, faces.size());
                    writeFull(static_cast<int>(faces.size()), *face, text);
                    faces.push_back(std::move(*face));
                }
        } catch (...) { text += "  failed\n"; }
    }
    try { std::ofstream(Runtime::instance().self().getModDir() / "logs" / "radar-sweep.txt") << text; } catch (...) {}
    int const count = std::min(static_cast<int>(faces.size()), faceAtlasCapacity);
    std::vector<std::uint32_t> sheet;
    for (int i = 0; i < count; ++i) writeFace(sheet, i, faces[static_cast<size_t>(i)]);
    if (sheet.empty()) return;
    constexpr int zoom = 4, cell = faceCellSide * zoom + 4, perRow = 8;
    int const rows = (count + perRow - 1) / perRow, width = perRow * cell, height = std::max(1, rows) * cell;
    std::vector<std::uint32_t> px(static_cast<size_t>(width) * height, probeGray);
    for (int i = 0; i < count; ++i) {
        auto at = faceAtlasCell(i);
        int ox = (i % perRow) * cell + 2, oy = (i / perRow) * cell + 2;
        for (int y = 0; y < faceCellSide * zoom; ++y)
            for (int x = 0; x < faceCellSide * zoom; ++x) {
                auto c = sheet[static_cast<size_t>(at.y + y / zoom) * faceAtlasSide + at.x + x / zoom];
                if (c >> 24) px[static_cast<size_t>(oy + y) * width + ox + x] = c;
            }
    }
    writeBmp("radar-sweep.bmp", px.data(), width, height);
    Runtime::instance().self().getLogger().info("Radar faces: swept {} renderers, {} faces, to logs/radar-sweep.*", renderers.size(), count);
    try { dumpModels(client, renderers); } catch (...) {}
}
#endif
int add(std::optional<Face> face, std::string const& name) {
    if (!face || static_cast<int>(found.size()) >= faceAtlasCapacity) return -1;
    found.push_back(std::move(*face));
    int index = static_cast<int>(found.size()) - 1;
    writeFace(atlas, index, found.back());
    atlasDirty = true;
#ifdef LAMIUM_RADAR_ICON_PROBE
    Runtime::instance().self().getLogger().info("Radar faces: face #{} is {} ({}x{})", index, name, found.back().width,
                                                found.back().height);
    dumpFaces();
#else
    (void)name;
#endif
    return index;
}
}
int faceOf(IClientInstance& client, Actor& actor) {
    std::string renderer = actor.getActorRendererId().getString();
    if (renderer.empty()) return -1;
    // A kind whose look follows the mob (a horse's coat, an elder guardian, a sheared snow golem, a sheep's
    // wool and its color) has a face per look.
    bool const guardian = renderer == "minecraft:guardian" || renderer == "minecraft:elder_guardian";
    bool const elder = guardian && actor.getStatusFlag(ActorFlags::Elder);
    std::string variant = lookTexture(renderer, variantTexture(renderer, 0).empty() ? -1 : actor.getVariant(), elder);
    bool const sheep = renderer == "minecraft:sheep";
    bool const sheared = (renderer == "minecraft:snow_golem" || sheep) && actor.getStatusFlag(ActorFlags::Sheared);
    // The color index the game tints a sheep's wool and fleece by (ActorDataIDs::ColorIndex, 0 white).
    int const color = sheep ? actor.mEntityData->getInt8(static_cast<ushort>(ActorDataIDs::ColorIndex)) : -1;
    std::uint32_t const tint = woolTint(color);
    std::string key = variant.empty() ? renderer : renderer + "#" + variant;
    if (sheared) key += "#sheared";
    if (tint) key += std::format("#color{}", color);
    if (auto at = byRenderer.find(key); at != byRenderer.end()) return at->second;
    if (loadsLeft <= 0) return -1;
    --loadsLeft;
    int index = -1;
    try { index = add(load(client, actor, renderer, variant, sheared, elder, tint), key); } catch (...) {}
    if (index < 0) log(std::format("no face for {}; it stays a dot", key));
    byRenderer.emplace(std::move(key), index);
    return index;
}
int headOf(Actor& actor) {
    std::unique_ptr<SerializedSkinRef> const& ref = static_cast<Player&>(actor).mSkin;
    return ref ? headOf(*ref) : -1;
}
int headOf(SerializedSkinRef const& ref) {
    std::shared_ptr<Bedrock::Application::ThreadOwner<SerializedSkinImpl>> const& owner = ref.mSkinImpl;
    if (!owner) return -1;
    auto const& skin = owner->mObject;
    // Skins may arrive after the player: one not here yet is not remembered.
    std::string key = skin.mFullId->empty() ? *skin.mId : *skin.mFullId;
    if (key.empty()) return -1;
    key.insert(0, "skin:");
    if (auto at = byRenderer.find(key); at != byRenderer.end()) return at->second;
    auto const& image = static_cast<mce::Image const&>(*skin.mSkinImage);
    int width = static_cast<int>(image.mWidth), height = static_cast<int>(image.mHeight);
    if (width <= 0 || height <= 0 || loadsLeft <= 0) return -1;
    --loadsLeft;
    int index = -1;
    std::string source = "nothing";
    try {
        auto const& bytes = image.mImageBytes;
        if (image.imageFormat == mce::ImageFormat::RGBA8Unorm && bytes.size() >= static_cast<size_t>(width) * height * 4) {
            // The skin's own geometry first: character-creator skins and
            // custom models keep the face elsewhere than the classic layout.
            auto patch = patchGeometry(*skin.mResourcePatch);
            if (patch.geometry.empty()) patch.geometry = *skin.mDefaultGeometryName;
            for (auto const* geometry : {&*skin.mGeometryData, &*skin.mGeometryDataMutable}) {
                if (index >= 0) break;
                auto head = skinHead(geometry->toStyledString(), patch);
                if (!head) continue;
                // A character-creator head is painted on the animated face image.
                mce::Image const* texture = &image;
                if (head->animatedFace) {
                    texture = nullptr;
                    for (auto const& animated : *skin.mSkinAnimatedImages)
                        if (static_cast<persona::AnimatedTextureType>(animated.mType) == persona::AnimatedTextureType::Face) {
                            texture = &static_cast<mce::Image const&>(*animated.mImage);
                            break;
                        }
                }
                if (!texture || texture->imageFormat != mce::ImageFormat::RGBA8Unorm || texture->mWidth == 0) continue;
                int w = static_cast<int>(texture->mWidth), h = static_cast<int>(texture->mHeight);
                if (texture->mImageBytes.size() < static_cast<size_t>(w) * h * 4) continue;
                index = add(composeFace(texture->mImageBytes.data(), w, h, w / head->textureWidth, std::move(head->boxes)), key);
                source = head->animatedFace ? "its animated face" : "its geometry";
            }
            if (index < 0) {
#ifdef LAMIUM_RADAR_ICON_PROBE
                static int skins = 0;
                Runtime::instance().self().getLogger().info("Radar faces: skin #{} has no head in its geometry; dumped", skins);
                dumpSkin(skins++, bytes.data(), width, height,
                         {skin.mGeometryData->toStyledString(), skin.mGeometryDataMutable->toStyledString(), *skin.mResourcePatch,
                          *skin.mAnimationData});
#endif
                index = add(playerHead(bytes.data(), width, height), key);
                source = "the classic layout";
            }
        }
    } catch (...) {}
    log(std::format("{} for a {}x{} skin from {} (persona {}, geometry {})", index < 0 ? "no head" : "a head", width, height,
                    source, static_cast<bool>(skin.mIsPersona), std::string(*skin.mDefaultGeometryName)));
    byRenderer.emplace(std::move(key), index);
    return index;
}
void frame() { loadsLeft = loadsPerFrame; }
void sweep(IClientInstance& client) {
#ifdef LAMIUM_RADAR_ICON_PROBE
    if (swept) return;
    swept = true;
    try { sweepAll(client); } catch (...) {}
#else
    (void)client;
#endif
}
namespace {
// The atlas is uploaded before a face is drawn from it.
bool atlasReady(IClientInstance& client) {
    if (atlasDirty || !atlasUploaded) {
        try { atlasUploaded = upload(client, atlasLocation(), atlas, faceAtlasSide, atlasUploaded); } catch (...) { atlasUploaded = false; }
        atlasDirty = false;
    }
    return atlasUploaded;
}
// Where a face goes on the screen and which part of the atlas it is.
double pixelsPerGui(IClientInstance& client) {
    double inverse = client.getGuiData()->mInvGuiScale;
    return std::isfinite(inverse) && inverse > 0 ? 1 / inverse : 1;
}
// Screen pixels per GUI unit as a whole number, or 0 when it is not one
// (rectangles then go as they are).
int wholePixelsPerGui(double scale) {
    int step = static_cast<int>(std::lround(scale));
    return step >= 1 && std::abs(scale - step) < .01 ? step : 0;
}
ui::ImageCell cellOf(PixelQuad const& q, int step) {
    float const span = 1.f / faceAtlasSide;
    auto gui = [&](int pixels) { return static_cast<float>(pixels) / static_cast<float>(step); };
    return {{gui(q.x), gui(q.y), gui(q.w), gui(q.h)}, static_cast<float>(q.u) * span, static_cast<float>(q.v) * span,
            static_cast<float>(q.uSpan) * span, static_cast<float>(q.vSpan) * span};
}
// A face's image on the screen's pixel grid: whole screen pixels per texel,
// so it keeps its texture's shape. The outline is part of the image.
struct Spot { int left, top, texel, cols, rows; AtlasCell at; };
Spot spot(int index, float x, float y, float size, double scale) {
    auto const& face = found[static_cast<size_t>(index)];
    int texel = faceTexelPixels(std::max(face.width, face.height), size * scale);
    int cols = outlinedWidth(face), rows = outlinedHeight(face);
    return {static_cast<int>(std::lround(x * scale - cols * texel / 2.0)), static_cast<int>(std::lround(y * scale - rows * texel / 2.0)),
            texel, cols, rows, faceAtlasCell(index)};
}
ui::ImageCell placed(Spot const& s, double scale) {
    if (int step = wholePixelsPerGui(scale))
        if (auto quad = alignedImage(s.left, s.top, s.texel, s.cols, s.rows, s.at.x, s.at.y, step, faceCellGap)) return cellOf(*quad, step);
    auto gui = [&](double pixels) { return static_cast<float>(pixels / scale); };
    float const span = 1.f / faceAtlasSide;
    return {{gui(s.left), gui(s.top), gui(s.cols * s.texel), gui(s.rows * s.texel)}, s.at.x * span, s.at.y * span, s.cols * span,
            s.rows * span};
}
void clearMarks(int pixels) {
    marks.assign(static_cast<size_t>(markAtlasSide) * markAtlasSide, 0);
    markSlots.clear();
    marksLayout = markAtlas(pixels);
    marksPixels = pixels, marksUsed = 0, marksDirty = true, marksMissed = false;
}
bool hasFace(Mark const& mark) { return mark.index >= 0 && mark.index < static_cast<int>(found.size()); }
std::uint64_t dotKey(std::uint32_t color) { return (1ull << 63) | color; }
std::uint64_t markKey(Mark const& mark) {
    return hasFace(mark) ? (static_cast<std::uint64_t>(mark.index + 1) << 32) | mark.outline : dotKey(mark.color);
}
// The mark's place in the atlas, baked on first use; slot -1 when it shows nothing or the atlas is full
// (a face then shows as its dot when that is baked).
MarkSlot markSlot(Mark const& mark) {
    bool const face = hasFace(mark);
    std::uint64_t const key = markKey(mark);
    if (auto at = markSlots.find(key); at != markSlots.end()) return at->second;
    if (marksUsed >= marksLayout.capacity) {
        marksMissed = true;
        if (auto dot = markSlots.find(dotKey(mark.color)); face && dot != markSlots.end()) return dot->second;
        return {-1, 0, 0};
    }
    Face baked = face ? bakeMark(sourceOf(found[static_cast<size_t>(mark.index)]), markLongest(found[static_cast<size_t>(mark.index)], marksPixels), mark.outline)
                      : bakeDot(marksPixels, mark.color, faceOutline);
    MarkSlot slot{-1, baked.width, baked.height};
    if (writeMark(marks, marksLayout, marksUsed, baked)) slot.slot = marksUsed++, marksDirty = true;
    markSlots.emplace(key, slot);
    return slot;
}
}
bool draw(MinecraftUIRenderContext& context, int index, float x, float y, float size, float alpha) {
    if (index < 0 || index >= static_cast<int>(found.size())) return false;
    auto& client = context.mClient;
    if (!atlasReady(client)) return false;
    double scale = pixelsPerGui(client);
    auto cell = placed(spot(index, x, y, size, scale), scale);
    if (!ui::runtimeImage(context, atlasLocation(), cell.rect, cell.u, cell.v, cell.uSpan, cell.vSpan, alpha)) {
        // Resource reloads drop runtime textures; upload again next time.
        atlasUploaded = false;
        return false;
    }
    return true;
}
void drawMarks(MinecraftUIRenderContext& context, std::vector<Mark> const& shown, int pixels) {
    if (shown.empty()) return;
    auto& client = context.mClient;
    pixels = std::clamp(pixels, markMinPixels, markMaxPixels);
    // Another size: every mark is baked again as it is asked for. A full atlas is cleared only when this
    // frame's marks fit it (kinds that left free their cells); with more kinds than it holds, the ones baked
    // stay rather than all being baked and uploaded again every frame.
    bool refill = false;
    if (marksMissed && pixels == marksPixels) {
        std::unordered_set<std::uint64_t> wanted;
        for (auto const& mark : shown) wanted.insert(markKey(mark));
        refill = wanted.size() <= static_cast<size_t>(marksLayout.capacity);
        marksMissed = false;
    }
    if (pixels != marksPixels || refill) clearMarks(pixels);
    double const scale = pixelsPerGui(client);
    int const step = wholePixelsPerGui(scale);
    float const span = 1.f / markAtlasSide;
    std::vector<ui::ImageCell> cells;
    std::vector<float> alphas;
    for (auto const& mark : shown) {
        auto const slot = markSlot(mark);
        if (slot.slot < 0) continue;
        auto const at = markCell(marksLayout, slot.slot);
        auto const q = markQuad(mark.x * scale, mark.y * scale, slot.width, slot.height, at.x, at.y, step);
        auto gui = [&](int px) { return step ? static_cast<float>(px) / static_cast<float>(step) : static_cast<float>(px / scale); };
        cells.push_back({{gui(q.x), gui(q.y), gui(q.w), gui(q.h)}, static_cast<float>(q.u) * span, static_cast<float>(q.v) * span,
                         static_cast<float>(q.uSpan) * span, static_cast<float>(q.vSpan) * span});
        alphas.push_back(mark.alpha);
    }
    // One upload a frame at most, after every new mark of the frame is in.
    if (marksDirty || !marksUploaded) {
        try { marksUploaded = upload(client, marksLocation(), marks, markAtlasSide, marksUploaded); } catch (...) { marksUploaded = false; }
        marksDirty = false;
    }
    if (!marksUploaded) return;
    std::vector<ui::ImageCell> run;
    for (auto [first, end] : opacityRuns(alphas)) {
        run.assign(cells.begin() + static_cast<std::ptrdiff_t>(first), cells.begin() + static_cast<std::ptrdiff_t>(end));
        if (!ui::runtimeImages(context, marksLocation(), run, alphas[first])) {
            // Resource reloads drop runtime textures; upload again next time.
            marksUploaded = false;
            return;
        }
    }
}
double screenPixelsPerGui(IClientInstance& client) { return pixelsPerGui(client); }
void forget(IClientInstance* client) {
    byRenderer.clear();
    found.clear();
    atlas.clear();
    marks.clear();
    markSlots.clear();
    marksPixels = marksUsed = 0;
    marksLayout = {};
    if (atlasUploaded && client)
        try {
            if (auto group = client->getTextureGroup()) group->unloadTexture(atlasLocation(), false);
        } catch (...) {}
    if (marksUploaded && client)
        try {
            if (auto group = client->getTextureGroup()) group->unloadTexture(marksLocation(), false);
        } catch (...) {}
    atlasUploaded = false;
    atlasDirty = false;
    marksUploaded = false;
    marksDirty = false;
#ifdef LAMIUM_RADAR_ICON_PROBE
    swept = false;
#endif
}
}
