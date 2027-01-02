#pragma once
#include <algorithm>
#include <cmath>
#include <string>
#include <vector>
#include "input/Binding.h"
#include "features/interaction/RestrictionMode.h"
#include "features/interaction/AutoMode.h"
#include "overlay/LightMode.h"
#include "features/information/InfoLines.h"
#include "ui/HudElement.h"
#include "features/camera/FreeCameraSpeed.h"
#include "features/camera/SmoothTurn.h"
#include "features/map/MapMarks.h"
#include "features/map/MapView.h"
#include "features/visuals/BlockHighlight.h"
#include "features/visuals/EntityHighlight.h"
#include "features/recipes/BandLayout.h"

namespace lamium {
struct Settings {
    int version = 1;
    input::Bindings bindings;
    struct Interaction {
        // Auto attack / Auto use: periodic interval in client ticks and Fast
        // click rate in clicks per tick. Whole numbers kept as float for the
        // numeric option editor.
        float attackTicks = 10, useTicks = 10;
        float attackClicks = 1, useClicks = 1;
        interaction::AutoMode attackMode = interaction::AutoMode::Periodic, useMode = interaction::AutoMode::Periodic;
        // Fast click only while the button is held. Off by default: like
        // Periodic and Hold, Fast click then acts without a click.
        bool attackHeldOnly = false, useHeldOnly = false;
        // Auto Attack / Auto Use switches: session state, never saved, so a
        // new game never starts clicking by itself.
        bool autoAttack = false, autoUse = false;
        // Swift mining (L-493): while the attack button is held, a break is
        // followed by one release+press, clearing the game's post-break
        // cooldown. Saved: it never holds input by itself.
        bool swiftMining = false;
        // Swift placement (L-59): held block placement shortens the game's
        // delay only; every held build rule stays vanilla.
        bool swiftPlacement = false;
        bool breaking = false;
        bool placement = false; // Placement restriction (L-15)
        bool placementFace = false; // L-15: a held placement keeps to the first click's face
        // Saved, unlike Permanent Sneak: kept through death, dimension
        // changes, world exits and restarts (L-441).
        bool permanentSprint = false;
        bool edgeGuard = false; // Stop at block edges without sneaking.
        float edgeMargin = 0.1f; // Blocks the box stays over the block (L-161): safety vs reach.
        bool sneakPlacement = false; // Uses on interactive blocks act as if sneaking (L-293).
        bool sneakPlacementInvert = false; // While on, sneaking opens instead.
        bool sneakPlacementPacket = true; // Send the sneak state only; false crouches for an instant instead.
        bool toolGuard = true; // Swap or stop before a held tool breaks (L-62).
        bool toolGuardStrict = true; // A new press does not mine on with it either.
        bool elytraSwap = false; // Put on an elytra by key or a firework jump (L-70).
        float elytraReturnSeconds = 3; // Time after landing before the chestplate returns.
        bool elytraFireworkJump = true; // A jump holding fireworks puts the elytra on.
        bool elytraRiptide = true;      // A Riptide trident launch puts the elytra on (L-180).
        // L-15: the shape shared by breaking and placement; the height in rows
        // beyond the first block's (signed: down when negative, a wall's
        // thickness); the region's faces and their opacity in percent.
        interaction::RestrictionMode restrictionShape = interaction::RestrictionMode::Layer;
        float restrictionHeight = 0;
        bool restrictionFaces = true;
        float restrictionFacesOpacity = 50; // RegionMark.h usualOpacity: 100 is twice as strong
    } interaction;
    struct Camera {
        // Activation: false = hold the key, true = press to switch. Zoom,
        // Freelook and FreeCamera have no saved on/off state (BACKLOG L-47).
        bool zoomToggle = false;
        bool freelookToggle = false;
        int freelookStartPerspective = 1; // First person, rear third, front third.
        bool freeCameraToggle = true;
        bool freeCameraWorldFixed = true;
        bool freeCameraLeaveOnHit = false; // L-126: any hit, even without damage, ends FreeCamera.
        int freeCameraHide = 1; // L-191: hidden while flying: 0 nothing, 1 hand, 2 hand and hotbar, 3 whole HUD.
        // L-214: how long the underground view stays after leaving terrain:
        // 0 s, 1, 3, 5, 10, 30 s, or always (index 6).
        int freeCameraUndergroundHold = 2;
        float freeCameraSpeed = 20.f;
        float magnification = 3.0f;
        bool zoomWideAngle = false; // L-140: the wheel may go below 1x.
        bool zoomResetOnRelease = true; // L-325: each press starts from magnification; on for new installs.
        bool showMagnification = true;
        // L-435: Zoom's press, release and wheel eased, and the turn while zoomed smoothed.
        int zoomSmoothness = camera::smooth::defaultZoomSmoothness;
        // L-435: the mouse's turn handed to the view over the following frames.
        bool smoothCamera = false;
        int smoothness = camera::smooth::defaultSmoothness; // percent: how late the view follows
        int flightSmoothness = camera::smooth::defaultFlight; // percent, 0: FreeCamera moves at once
        int smoothCameraZoom = camera::smooth::defaultRecordingZoomSmoothness; // Zoom while Smooth camera is on
        bool operator==(Camera const&) const = default;
    } camera;
    struct Lighting {
        bool nightVision = false;
        bool nightVisionEven = true; // L-121: full Brightness while Night Vision is on.
    } lighting;
    struct Inspection {
        bool containerPreviews = true;
        bool shulkerPreviews = true;
        bool bundlePreviews = true;
        bool emptyPreviews = true; // One for both kinds (L-448, 2026-12-08)
        bool shulkerSlotItem = true; // A shulker box's only kind of item in its slot's corner (L-494)
        bool shulkerFullness = false; // A bar on its slot for how many of its slots are in use (L-514)
        bool durability = true;
        bool foodValues = true; // Hunger and saturation gain on hovered food (L-64)
        bool workPenalty = true; // An item's anvil work penalty in its tooltip (L-319)
        bool itemTooltip = true; // Main switch of the tooltip lines below; off leaves the game's own tooltip (L-319)
        bool itemDetails = true; // The values of an item's kind that the game does not print (L-319)
        bool itemDetailsStew = true; // A suspicious stew's effect outside Creative
        bool itemDetailsId = true, itemDetailsTags = false, itemDetailsNbt = false; // Its id, tags and user data
        bool lockedTrades = true; // Every trader level in the trade screen (L-129)
        bool englishSearch = true; // Recipe and creative search match English names too (L-130)
    } inspection;
    struct Inventory {
        bool sorting = true;
        bool repeatTrades = true;
        bool offhandSwap = true; // The Swap with offhand key works (L-94)
        bool deathRestore = false; // Put picked-up items back in their death-time slots (L-109, experimental)
        bool recipes = false; // The item list beside item screens and the recipe view (L-359, experimental)
        bool recipesFavorites = true; // A part of Recipes: the favorites and their key
        // Each works alone (L-373): the plan (wanted items, what to gather and make) and the stores (the
        // places counted as held, used by the plan and Schematics), with the stores' outlines in the world.
        bool plan = false, stores = false, storeMarks = true;
        recipes::band::Layout bands = recipes::band::defaultLayout(); // the item screens' bands (L-374)
        bool searchHighlight = false; // the game's slots that do not match the search darkened (L-378)
        int recipesBackdrop = 50; // Percent, the dimmed panels on the item screens' bands (L-454)
        bool massCraft = false; // The key that crafts and throws out an item's recipe, while held (L-165)
        float massCraftDelay = .3f; // Seconds the key is held before it starts
        bool deathRestoreAll = false; // Also the main inventory; off: the hotbar, armor and offhand
        // The planned steps listed beside the anvil screen (L-170). Off for new installs while the feature is
        // Experimental (L-338); the two below only act with it on.
        bool enchantOrderAnvil = false;
        bool enchantOrderAnvilChoose = true; // The planner's choosing column left of the anvil screen
        bool enchantOrderAnvilMarks = true;  // The tints on the slots the next step uses and on the anvil's own
        // Fireworks swap with Fake Offhand's slot, not the real offhand, while
        // Fake Offhand is on: it can launch them (maintainer 2026-10-07).
        bool offhandSwapFireworks = true;
        bool sortContainers = true;
        bool transfer = false; // Off for new installs (0.3.0)
        bool transferWheelOne = true;
        bool transferWheelStack = true;
        bool transferDragStack = true;
        bool transferDragOne = true;
        bool transferWheelMatching = true;
        bool transferWheelAll = true;
        bool transferClickMatching = true;
        bool transferClickAll = true;
        bool transferDragKeepOne = true;
        bool transferCursorMatching = true;
        bool transferDropOne = true;
        bool transferDropKeepOne = true;
        bool transferDropAll = true;
        bool transferDropMatching = true;
        bool transferDropHovered = true;
        bool toolSwitch = false;
        bool handRestock = false;
        bool restockFromHotbar = true;
        bool restockOffhand = true; // Totems, fireworks and arrows (L-68).
        bool restockShulkerBoxes = true; // Refill a placed or used shulker box (L-251).
        bool restockBuckets = true; // Exchange an emptied bucket with a reserve (L-251).
        int restockThreshold = 6; // Refill when the held count is at or below this; 0 only when empty.
        int restockOrder = 1; // Within a source region: 0 largest stack first, 1 smallest first (default, 2026-10-07).
        bool toolSwitchInventory = false; // Fetch a tool from the main inventory (L-69).
        int toolSwitchDrop = 0; // Drop priority: speed, Fortune, Silk Touch (L-318).
        bool weaponSwitch = false; // Pick the strongest hotbar weapon when attacking (L-67).
        bool weaponSwitchInventory = false;
        // Where a fetch goes: 0 the selected slot, 1-9 a fixed hotbar slot (L-97).
        int toolSwitchSlot = 0;
        int weaponSwitchSlot = 0;
        bool fakeOffhand = false;
        int fakeOffhandSlot = 9; // Hotbar slot 1-9.
    } inventory;
    struct Interface {
        int animations = 0; // 0 follow Minecraft's Screen Animations, 1 on, 2 off
        bool toggleToasts = true;
        bool automationStatus = true;
        // L-259: a paste that does not fit the page continues on new pages.
        bool bookPaste = true;
        int hudRowHeight = 12; // Line height of the Info HUD, Status and Debug View, 9-16 (L-98)
        int hudBackgroundOpacity = 60; // Percent, HUD cards and line backgrounds (L-98)
    } ui;
    struct Hud {
        ui::HudElement info = ui::defaultHudElement(ui::HudElementId::Info);
        ui::HudElement target = ui::defaultHudElement(ui::HudElementId::Target);
        ui::HudElement status = ui::defaultHudElement(ui::HudElementId::Status);
        ui::HudElement toast = ui::defaultHudElement(ui::HudElementId::Toast);
        ui::HudElement magnification = ui::defaultHudElement(ui::HudElementId::Magnification);
        ui::HudElement durability = ui::defaultHudElement(ui::HudElementId::Durability);
        ui::HudElement minimap = ui::defaultHudElement(ui::HudElementId::Minimap);
        ui::HudElement schematic = ui::defaultHudElement(ui::HudElementId::Schematic);
        ui::HudElement playerList = ui::defaultHudElement(ui::HudElementId::PlayerList);
        ui::HudElement container = ui::defaultHudElement(ui::HudElementId::Container);
        ui::HudElement inventory = ui::defaultHudElement(ui::HudElementId::Inventory);
        ui::HudElement usedSlots = ui::defaultHudElement(ui::HudElementId::UsedSlots);
        ui::HudElement offhandSlot = ui::defaultHudElement(ui::HudElementId::OffhandSlot);
        ui::HudElement chat = ui::defaultHudElement(ui::HudElementId::Chat);
        ui::HudElement paperDoll = ui::defaultHudElement(ui::HudElementId::PaperDoll);
        ui::HudElement scoreboard = ui::defaultHudElement(ui::HudElementId::Scoreboard);
        ui::HudElement bossBars = ui::defaultHudElement(ui::HudElementId::BossBars);
        ui::HudElement statusEffects = ui::defaultHudElement(ui::HudElementId::StatusEffects);
    } hud;
    struct Map {
        bool minimap = false;
        int zoom = map::defaultZoomIndex; // Index into map::zoomSteps; saved as blocks ("range").
        // L-337: the HUD scale alone sizes the map; at 100 % its side is this
        // share of the screen height: 288 px on a 1080 px high screen, three
        // pixels a block at the default 96 blocks (L-457, maintainer 2026-12-07).
        static constexpr float sideAtFullScale = 4.f / 15;
        // It was a fifth (216 px, 128 blocks by default). A file saved then has no
        // "side" (`sideMark`) and converts once: an untouched map (100 %, 128
        // blocks) takes the new defaults, any other keeps its side and its blocks.
        static constexpr float sideBefore = .2f;
        static constexpr int sideMark = 288, blocksBefore = 128;
        struct Resized { float scale; int zoom; };
        static Resized fromSmallerSide(float scale, int blocks) {
            scale = ui::clampHudScale(scale);
            if (scale == 100 && blocks == blocksBefore) return {100, map::defaultZoomIndex};
            return {ui::clampHudScale(std::round(scale * 216 / sideMark / ui::hudScaleStep) * ui::hudScaleStep),
                    map::zoomIndexFor(blocks)};
        }
        // Before L-337 "size" (percent of the screen height) multiplied the
        // scale. A file that still has it converts once; the key is removed
        // on the next save, so a converted file has nothing left to convert.
        static float scaleFromLegacySize(float scale, float size) {
            if (!std::isfinite(size) || size <= 0) return ui::clampHudScale(scale);
            size = std::clamp(std::round(size), 10.f, 50.f); // The old row's range.
            float merged = ui::clampHudScale(scale) * size / (sideBefore * 100);
            return ui::clampHudScale(std::round(merged / ui::hudScaleStep) * ui::hudScaleStep);
        }
        bool rotate = false; // Heading up instead of north up.
        bool round = false;
        // map::ViewForce: 0 automatic, 1 surface, 2 cave; the key cycles it (L-253).
        int caveView = 0;
        // L-317: 0 same as caveView, else map::ViewForce + 1, used in the Nether.
        int netherView = 0;
        bool coordinates = false;
        bool biome = false;
        // Below the map too (GitHub #80): the chunk line and the coordinates scaled to the other dimension.
        bool chunk = false, scaledCoordinates = false;
        bool compass = false;
        // L-337: the minimap's text, percent, on top of its HUD scale (50-200, 5 % steps).
        bool debugHide = true; // Hide while Debug View is shown.
        bool radar = true;
        bool radarPlayers = true, radarHostile = true, radarPassive = true, radarItems = false;
        bool radarInvisible = false; // Also show players and mobs that are invisible.
        bool radarNames = false; // Player names always shown on both maps (L-453); off: world map on hover only.
        bool radarEdge = true;   // Players beyond the minimap as heads on its edge (L-453).
        bool radarFaces = true; // Mobs as their faces, players as their skins' heads (L-85, L-87); faces by default since L-330.
        int radarMarkSize = 100; // Percent; 100 is 16 px on a 1080 px high screen (L-458).
        bool radarKindOutline = false; // Faces ringed in their dot's color, not black (L-458).
        bool waypoints = true; // All waypoint markers.
        bool waypointsWorld = true; // Markers in the world; the held key flips them (L-471).
        bool waypointsShared = true, waypointsMine = true; // The two sides of the list where waypoints are shared (L-502).
        bool waypointBeam = false; // A column of light over each marker shown in the world (L-483).
        int waypointMeasure = 0; // L-350: waypoint distances in 3D (0) or horizontally (1).
        float waypointDistance = 0; // World markers up to this many blocks away; 0 shows all.
        bool waypointsDeath = true; // Record the last death point.
        bool waypointsDeathTemporary = true; // It goes on arrival like a temporary waypoint (L-326).
        bool waypointsCrossScale = false; // Overworld ones in the Nether at 1/8, Nether ones at 8x.
        float waypointArrival = 6; // Temporary waypoints go within this many blocks (L-261); 0 keeps them.
        bool worldMap = false; // Recording and the world map screen.
        bool worldMapNetherAuto = true; // Kept for settings compatibility; the map now opens at the player's height.
        bool seedLink = true; // World map menu: open an external seed map here, copy the seed.
        int seedSite = 0; // L-460: the seed map it opens, 0 ChunkBase, 1 WKD World Explorer.
        bool sharedMap = true; // What others shared, where one's own record has nothing (L-508).
        bool worldMapNames = false; // Every mark's name; off: under the pointer, selected or with a menu.
        bool worldMapPanel = true; // The world map's waypoint side panel is open; changed on the map.
        // Map marks (L-297): the heading's switch, each mark's switch (the
        // world map's top bar shows them too) and the maps they show on
        // (map::ShownOn). Radar and slime chunks choose their maps the same way.
        bool mapMarks = true;
        bool worldMapWaypoints = true, worldMapSchematics = true, worldMapShapes = true;
        int marksShownOn = 0, radarShownOn = 0;
        bool worldMapSlime = false; // Slime chunks (L-232): the heading's switch.
        int slimeShownOn = 1;
        bool mapSimulated = false; // Simulated chunks on the maps (L-490), independent of overlays.simulated.
        int simulatedShownOn = 1;  // Default WorldMap: the 96-block minimap clips even r = 4.
        int worldMapList = 0; // The side panel's list (L-204): 0 waypoints, 1 schematics, 2 shapes, 3 all (L-489).
    } map;
    struct Schematic {
        bool enabled = false; // Ghosts and outlines of the placements (L-93, experimental).
        bool shared = true, mine = true; // The two sides of the list where placements are shared (L-506).
        bool hud = false; // The Schematic HUD element; only the player turns it on.
        bool planMaterials = false; // What is still to place stands among the plan's wanted items (L-359)
        bool hudVerify = true, hudMaterials = true; // Its two sections.
        int menuBackground = 1;   // The menu's dimming: 0 none, 1 light, 2 dark.
        bool menuSmall = true;    // Small in the lower right instead of centered.
        bool repeatAllSteps = false; // Let the adjust key repeat layer axis/mode too.
        bool menuReopen = false;  // Reopen where it was closed instead of at the list.
        float outlineDistance = 48; // Ghost outlines up to this many blocks away; 0 draws them all.
        // L-186: the light-blue tint over ghost textures in percent (100 is
        // the look before 2026-10-15, 0 none).
        // Defaults chosen by the maintainer 2026-10-15: the block and that it is a ghost both read well.
        int ghostTint = 70;
        // L-424: the outline width, 0 none (mistake outlines stay, thin), 1
        // game lines (one pixel), 2-5 bars 1/64 to 4/64 block wide. 2 is the
        // former Normal.
        int ghostLineWidth = 2;
        // L-424: ghosts drawn and aimed at this percent of their cell; and
        // their faces' opacity (below 100 they blend, sorted, L-186). Both 80
        // by default, chosen in game by the maintainer (2026-11-30).
        int ghostSize = 80, ghostOpacity = 80;
        bool mistakeMarks = true; // L-252: red/yellow boxes in the world; the check runs either way.
        // L-262: how the check relaxes (features/schematic/CheckRules.h); the
        // off and on forms of a redstone block are a state mistake, not a wrong block.
        bool ignoreSignal = false, litAsState = false, ignoreGrowth = false;
        // L-303: block entity data is left out of the check altogether, or
        // only a sign's text, colour and glow.
        bool ignoreBlockEntities = false, ignoreSignText = false;
        // L-265: using a block on a ghost places the ghost's block in its state.
        bool placementAssist = false;
    } schematic;
    struct Overlays {
        bool chunkBorders = false;
        bool shapes = true;
        bool shapesShared = true, shapesMine = true; // The two sides of the list where shapes are shared (L-507).
        bool hitboxes = false;
        bool light = false;
        overlay::LightValue lightValue = overlay::LightValue::Block;
        float lightRange = 16; // Radius in blocks, sideways and up/down.
        overlay::LightFacing lightFacing = overlay::LightFacing::View;
        bool redstone = false; // L-414: dust power digits
        bool simulated = false; // L-249: the edge of the chunks the game ticks around you
        bool simulatedOthers = true; // L-249: other known players' too, merged into one area
        float redstoneRange = 16; // Radius in blocks, sideways and up/down.
        float hitboxDistance = 64.f;
    } overlays;
    struct Visuals {
        bool hideOffhand = false;
        // Master off, every effect selected: one switch turns them all on
        // (maintainer, 2026-09-30).
        bool hideEffects = false;
        bool connectedTextures = false; // Glass without inner borders (L-96), Experimental
        bool connectedCorners = false; // Keep an edge where glass blocks turn inward, and inside an L-shaped pane (L-208, L-270), Experimental
        bool connectedPaneCorners = false; // Keep an edge at an L-shaped glass pane corner; the inside edge needs connectedCorners too (L-208, L-255, L-270), Experimental
        bool blockHighlight = false; // Designated block types tinted in the terrain mesh (L-320)
        std::vector<visuals::highlight::Entry> highlightBlocks;
        bool highlightThroughWalls = false; // Recorded (exposed) faces also drawn faint behind terrain (L-320, 2026-11-09)
        visuals::highlight::Look highlightColor = visuals::highlight::Look::Rainbow; // L-320, 2026-11-09
        int highlightStrength = visuals::highlight::defaultStrength; // percent, 0-100
        // L-449: listed entity types drawn with a box (provisional look, 2026-12-08).
        bool entityHighlight = false;
        std::vector<std::string> highlightEntities;
        bool entityThroughWalls = true;
        visuals::highlight::Look entityHighlightColor = visuals::highlight::Look::Rainbow;
        bool hideWeather = true;
        bool hideParticles = true;
        bool hideNausea = true;
        bool hideWater = true;
        bool hideLava = true;
        bool hidePowderSnow = true;
        bool hideDistanceFog = true;
        bool hidePortal = true; // The Nether portal's purple screen (L-148)
        // Remote servers' resource packs are accepted but not applied (L-167), Experimental
        bool skipServerPacks = false;
    } visuals;
    struct Information {
        bool debug = false;
        int debugLabels = 0; // 0 game standard, 1 Java F3 style
        bool debugHideHud = true;    // Hide the Info HUD while Debug is on
        bool debugHideTarget = true; // Hide the Target card while Debug is on
        bool debugShadow = true;     // Text shadow on the debug panel
        int debugBackground = 1;     // 0 none, 1 a background behind each line (L-98, default per line)
        bool debugEntityKinds = true; // The entity total by kind under it (L-120)
        int debugEntityTypes = 1;     // Most common entity types: 0 off, 1 top 5, 2 top 10 (L-120)
        bool target = false;
        bool targetIdentifier = true;
        bool targetIcon = true;
        int targetHealth = 0; // 0 hearts, 1 bar, 2 number
        int targetArmor = 0;  // 0 icons, 1 bar, 2 number
        int targetGrowth = 0; // 0 bar, 1 number
        float targetDistance = 6; // Blocks from the viewpoint (the body, or a detached camera)
        bool targetFullRange = false; // Up to the render distance instead (L-308)
        bool targetStates = false; // Other details: states and mob rows
        bool targetBlockData = true; // What the block entity stores (L-395)
        bool targetCoordinates = false;
        bool targetMeasure = false; // The distance to the target (L-308)
        bool targetSchematic = true; // Ghosts and schematic differences on the card
        bool targetLiquids = false; // Real water and lava as the target (L-264); ghosts' always are.
        bool durabilityHud = false;
        int durabilityLook = 0; // 0 bar and number, 1 number, 2 bar (number below a quarter)
        bool durabilityMainHand = true; // The held item's row (L-349)
        bool durabilityOffhand = true;
        bool durabilityArmor = true;
        bool durabilityAmmo = true; // Arrows and fireworks beside bows, crossbows and elytra (L-150)
        bool durabilityElytra = true; // A worn elytra, apart from the armor rows
        bool offhandSlot = false;      // Offhand item beside the hotbar (L-75)
        bool offhandSlotEmpty = false; // Keep the empty frame when nothing is held
        // Player list columns (L-128), all shown by default.
        bool playerListPlatform = true, playerListDimension = true, playerListDistance = true;
        bool playerListMembers = false; // Mark members too, not only operators, visitors and custom (L-131)
        bool playerListPing = true;     // Each player's ping as five steps (L-521)
        bool playerListStatus = true;   // Ping, TPS and MSPT under the list
        // Inventory grid and used-slot counter (L-127), each with its own hotbar switch:
        // the grid shows the main 27 by default, the counter counts all 36 (2026-10-11).
        bool inventoryHud = false, usedSlots = false, inventoryHotbar = false, usedSlotsHotbar = true;
        // Game HUD placement (L-321): one switch, default off, lets the HUD
        // layout place and scale parts of the game's own HUD; each part can be
        // left out (the chat L-174, the paper doll L-309, the scoreboard
        // sidebar, the boss bars L-323). Every part but the chat is selected by
        // default: they start at the game's place, while the chat's default
        // place differs, so it starts Standard and switching the group on
        // moves nothing (L-349).
        bool gameHud = false;
        bool chatPosition = false, paperDollPosition = true, scoreboardPosition = true, bossBarPosition = true;
        bool placesChat() const { return gameHud && chatPosition; }
        bool placesPaperDoll() const { return gameHud && paperDollPosition; }
        bool placesScoreboard() const { return gameHud && scoreboardPosition; }
        bool placesBossBars() const { return gameHud && bossBarPosition; }
        // Shown or hidden while placed (L-334): a hidden part is not drawn;
        // with its part switch or the main switch off it is the game's again.
        bool showChat = true, showPaperDoll = true, showScoreboard = true, showBossBars = true;
        bool hidesChat() const { return placesChat() && !showChat; }
        bool hidesPaperDoll() const { return placesPaperDoll() && !showPaperDoll; }
        bool hidesScoreboard() const { return placesScoreboard() && !showScoreboard; }
        bool hidesBossBars() const { return placesBossBars() && !showBossBars; }
        // L-348: the game's position and days played lines, hidden without
        // changing the world's options; part of the group's switch.
        bool hideGamePosition = false, hideGameDays = false;
        bool hidesGamePosition() const { return gameHud && hideGamePosition; }
        bool hidesGameDays() const { return gameHud && hideGameDays; }
        // L-447: the game's paper doll kept shown in play, not only for a while after an action.
        bool paperDollAlways = false;
        // Hides the boss bars with nothing else changing: an off group comes on
        // for the boss bars alone, which stay at their place (L-334).
        void hideBossBarsAlone() {
            if (!gameHud) { gameHud = true; chatPosition = paperDollPosition = scoreboardPosition = false; }
            bossBarPosition = true;
            showBossBars = false;
        }
        // Status Effects HUD (L-147): names off gives the icon-and-time column; icons-only adds the third row form.
        bool effectsHud = false, effectsNames = true, effectsIconsOnly = false, effectsWarning = true, effectsHideVanilla = true;
        int effectsContent() const { return effectsIconsOnly ? 2 : effectsNames ? 0 : 1; }
        void setEffectsContent(int content) {
            content = std::clamp(content, 0, 2);
            effectsNames = content == 0;
            effectsIconsOnly = content == 2;
        }
        bool saturation = true;        // Gold outlines on the hunger bar (L-63)
        bool saturationPreview = true; // What the held food would add
        bool hud = false;
        bool coordinates = true; // Defaults match docs/HUD.md.
        bool scaledCoordinates = false;
        bool dimension = false;
        bool biome = true;
        bool biomeId = false;     // Append the registry id to the localized name.
        bool biomeIdOnly = false; // With biomeId, show only the registry id.
        bool difficulty = false;
        bool facing = true;
        bool yaw = false;
        bool pitch = false;
        bool sprinting = false;
        bool fps = true;
        bool frameTime = false;
        bool tps = false, mspt = false; // From Lamium's server side (L-505)
        bool light = false;
        bool ping = false;
        bool rotation = false;
        bool block = false;
        bool targetBlock = false; // the aimed block's coordinates (L-219)
        bool chunk = false;
        bool slimeChunk = false; // Overworld slime chunk yes/no (L-232)
        bool speed = false;
        bool horizontalSpeed = false;
        bool verticalSpeed = false;
        bool time = false;
        bool realTime = false;
        bool realTimeDate = false;
        bool weather = false;
        bool moon = false;
        std::vector<std::string> lineOrder;
    } information;

    void normalize() {
        for (auto* ticks : {&interaction.attackTicks, &interaction.useTicks}) {
            if (!std::isfinite(*ticks)) *ticks = 10;
            *ticks = std::clamp(std::round(*ticks), 1.f, 1200.f);
        }
        for (auto* clicks : {&interaction.attackClicks, &interaction.useClicks}) {
            if (!std::isfinite(*clicks)) *clicks = 1;
            *clicks = std::clamp(std::round(*clicks), 1.f, 10.f);
        }
        auto normalizeMode = [](auto& mode, size_t count) {
            if (static_cast<unsigned>(mode) >= count) mode = lamium::interaction::RestrictionMode::Layer;
        };
        normalizeMode(interaction.restrictionShape, lamium::interaction::restrictionLabels.size());
        visuals::highlight::normalize(visuals.highlightBlocks);
        if (static_cast<unsigned>(visuals.highlightColor) >= visuals::highlight::lookNames.size()) visuals.highlightColor = visuals::highlight::Look::Rainbow;
        visuals.highlightStrength = std::clamp(visuals.highlightStrength, 0, 100);
        visuals::entity_highlight::normalize(visuals.highlightEntities);
        if (static_cast<unsigned>(visuals.entityHighlightColor) >= visuals::highlight::lookNames.size()) visuals.entityHighlightColor = visuals::highlight::Look::Rainbow;
        if (!std::isfinite(interaction.restrictionHeight)) interaction.restrictionHeight = 0;
        interaction.restrictionHeight = std::clamp(std::round(interaction.restrictionHeight),
            -static_cast<float>(lamium::interaction::restrictionHeightLimit), static_cast<float>(lamium::interaction::restrictionHeightLimit));
        if (!std::isfinite(interaction.restrictionFacesOpacity)) interaction.restrictionFacesOpacity = 50;
        interaction.restrictionFacesOpacity = std::clamp(std::round(interaction.restrictionFacesOpacity / 5) * 5, 10.f, 100.f);
        for (auto* mode : {&interaction.attackMode, &interaction.useMode})
            if (static_cast<unsigned>(*mode) >= lamium::interaction::autoModeNames.size()) *mode = lamium::interaction::AutoMode::Periodic;
        information.targetHealth = std::clamp(information.targetHealth, 0, 2);
        information.targetArmor = std::clamp(information.targetArmor, 0, 2);
        information.debugLabels = std::clamp(information.debugLabels, 0, 1);
        schematic.menuBackground = std::clamp(schematic.menuBackground, 0, 2);
        camera.freeCameraHide = std::clamp(camera.freeCameraHide, 0, 3);
        camera.freeCameraUndergroundHold = std::clamp(camera.freeCameraUndergroundHold, -1, 6); // -1: no underground view
        schematic.ghostTint = std::clamp(schematic.ghostTint, 0, 100);
        schematic.ghostLineWidth = std::clamp(schematic.ghostLineWidth, 0, 5);
        schematic.ghostSize = std::clamp(schematic.ghostSize, 50, 100);
        map.radarMarkSize = std::clamp(map.radarMarkSize, 50, 200);
        schematic.ghostOpacity = std::clamp(schematic.ghostOpacity, 10, 100);
        if (!std::isfinite(schematic.outlineDistance)) schematic.outlineDistance = 48;
        schematic.outlineDistance = schematic.outlineDistance > 0 ? std::clamp(std::round(schematic.outlineDistance / 16) * 16, 16.f, 192.f) : 0;
        information.debugBackground = std::clamp(information.debugBackground, 0, 1);
        information.debugEntityTypes = std::clamp(information.debugEntityTypes, 0, 2);
        ui.hudRowHeight = std::clamp(ui.hudRowHeight, 9, 16);
        ui.hudBackgroundOpacity = std::clamp(ui.hudBackgroundOpacity, 0, 100);
        inventory.recipesBackdrop = std::clamp(inventory.recipesBackdrop, 0, 100);
        information.durabilityLook = std::clamp(information.durabilityLook, 0, 2);
        ui.animations = std::clamp(ui.animations, 0, 2);
        information.targetGrowth = std::clamp(information.targetGrowth, 0, 1);
        if (!std::isfinite(information.targetDistance)) information.targetDistance = 6;
        information.targetDistance = std::clamp(std::round(information.targetDistance), 2.f, 64.f);
        if (!std::isfinite(interaction.edgeMargin)) interaction.edgeMargin = 0.1f;
        interaction.edgeMargin = std::clamp(interaction.edgeMargin, .02f, .3f);
        if (inventory.fakeOffhandSlot < 1 || inventory.fakeOffhandSlot > 9) inventory.fakeOffhandSlot = 9;
        inventory.toolSwitchSlot = std::clamp(inventory.toolSwitchSlot, 0, 9);
        if (inventory.toolSwitchDrop < 0 || inventory.toolSwitchDrop > 2) inventory.toolSwitchDrop = 0;
        inventory.weaponSwitchSlot = std::clamp(inventory.weaponSwitchSlot, 0, 9);
        inventory.restockThreshold = std::clamp(inventory.restockThreshold, 0, 63);
        if (inventory.restockOrder < 0 || inventory.restockOrder > 1) inventory.restockOrder = 1;
        information.lineOrder = information::mergeLineOrder(information.lineOrder);
        if (static_cast<unsigned>(overlays.lightValue) >= overlay::lightValueNames.size()) overlays.lightValue = overlay::LightValue::Block;
        if (static_cast<unsigned>(overlays.lightFacing) >= overlay::lightFacingNames.size()) overlays.lightFacing = overlay::LightFacing::View;
        if (!std::isfinite(overlays.lightRange)) overlays.lightRange = 16;
        overlays.lightRange = std::clamp(std::round(overlays.lightRange), 4.f, 64.f);
        if (!std::isfinite(overlays.redstoneRange)) overlays.redstoneRange = 16;
        overlays.redstoneRange = std::clamp(std::round(overlays.redstoneRange), 4.f, 64.f);
        if (!std::isfinite(overlays.hitboxDistance)) overlays.hitboxDistance = 64.f;
        overlays.hitboxDistance = std::clamp(overlays.hitboxDistance, 8.f, 128.f);
        if (!std::isfinite(inventory.massCraftDelay)) inventory.massCraftDelay = .3f;
        inventory.massCraftDelay = std::clamp(std::round(inventory.massCraftDelay * 10) / 10, 0.f, 1.f);
        if (!std::isfinite(interaction.elytraReturnSeconds)) interaction.elytraReturnSeconds = 3;
        interaction.elytraReturnSeconds = std::clamp(std::round(interaction.elytraReturnSeconds * 2) / 2, 0.f, 10.f);
        // Per-line backgrounds exist only for the line elements (Info, Status,
        // the player list, Durability).
        auto normalizeElement = [](ui::HudElement& element, ui::HudElement defaultValue, bool lines = false) {
            if (!std::isfinite(element.dx)) element.dx = defaultValue.dx;
            if (!std::isfinite(element.dy)) element.dy = defaultValue.dy;
            element.dx = std::clamp(element.dx, -ui::hudOffsetLimit, ui::hudOffsetLimit);
            element.dy = std::clamp(element.dy, -ui::hudOffsetLimit, ui::hudOffsetLimit);
            if (!std::isfinite(element.scale)) element.scale = defaultValue.scale;
            element.scale = std::clamp(element.scale, ui::hudScaleMin, ui::hudScaleMax);
            // Beside the crosshair or the hotbar only for the element that starts there.
            if (static_cast<unsigned>(element.anchor) > 8 && element.anchor != defaultValue.anchor) element.anchor = defaultValue.anchor;
            if (static_cast<unsigned>(element.background) > (lines ? 2u : 1u)) element.background = defaultValue.background;
        };
        normalizeElement(hud.info, ui::defaultHudElement(ui::HudElementId::Info), true);
        normalizeElement(hud.target, ui::defaultHudElement(ui::HudElementId::Target));
        normalizeElement(hud.status, ui::defaultHudElement(ui::HudElementId::Status), true);
        normalizeElement(hud.toast, ui::defaultHudElement(ui::HudElementId::Toast));
        normalizeElement(hud.magnification, ui::defaultHudElement(ui::HudElementId::Magnification));
        normalizeElement(hud.durability, ui::defaultHudElement(ui::HudElementId::Durability), true);
        normalizeElement(hud.minimap, ui::defaultHudElement(ui::HudElementId::Minimap));
        normalizeElement(hud.schematic, ui::defaultHudElement(ui::HudElementId::Schematic));
        normalizeElement(hud.playerList, ui::defaultHudElement(ui::HudElementId::PlayerList), true);
        normalizeElement(hud.container, ui::defaultHudElement(ui::HudElementId::Container));
        hud.container.background = ui::ElementBackground::None;
        normalizeElement(hud.offhandSlot, ui::defaultHudElement(ui::HudElementId::OffhandSlot));
        hud.offhandSlot.background = ui::ElementBackground::None;
        normalizeElement(hud.inventory, ui::defaultHudElement(ui::HudElementId::Inventory));
        normalizeElement(hud.usedSlots, ui::defaultHudElement(ui::HudElementId::UsedSlots));
        normalizeElement(hud.chat, ui::defaultHudElement(ui::HudElementId::Chat));
        hud.chat.background = ui::ElementBackground::None;
        hud.chat.shadow = true;
        normalizeElement(hud.paperDoll, ui::defaultHudElement(ui::HudElementId::PaperDoll));
        hud.paperDoll.background = ui::ElementBackground::None;
        hud.paperDoll.shadow = true;
        normalizeElement(hud.scoreboard, ui::defaultHudElement(ui::HudElementId::Scoreboard));
        hud.scoreboard.background = ui::ElementBackground::None;
        hud.scoreboard.shadow = true;
        normalizeElement(hud.bossBars, ui::defaultHudElement(ui::HudElementId::BossBars));
        hud.bossBars.background = ui::ElementBackground::None;
        hud.bossBars.shadow = true;
        normalizeElement(hud.statusEffects, ui::defaultHudElement(ui::HudElementId::StatusEffects), true);
        map.zoom = map::clampZoomIndex(map.zoom);
        map.waypointMeasure = std::clamp(map.waypointMeasure, 0, 1);
        map.seedSite = std::clamp(map.seedSite, 0, 1);
        map.caveView = std::clamp(map.caveView, 0, 2);
        map.netherView = std::clamp(map.netherView, 0, 3);
        for (auto* shownOn : {&map.marksShownOn, &map.radarShownOn, &map.slimeShownOn, &map.simulatedShownOn}) *shownOn = map::clampShownOn(*shownOn);
        if (!std::isfinite(map.waypointDistance)) map.waypointDistance = 0;
        // 0 is "no limit" (L-469): a small distance stays a distance, it does not round down to that.
        map.waypointDistance = map.waypointDistance > 0 ? std::clamp(std::round(map.waypointDistance / 100) * 100, 100.f, 10000.f) : 0;
        if (!std::isfinite(map.waypointArrival)) map.waypointArrival = 6;
        map.waypointArrival = std::clamp(std::round(map.waypointArrival), 0.f, 32.f);
        camera.freeCameraSpeed = camera::normalizeFlightSpeed(camera.freeCameraSpeed);
        if (!std::isfinite(camera.magnification)) camera.magnification = 3.0f;
        camera.magnification = std::clamp(camera.magnification, 2.0f, 50.0f);
        camera.freelookStartPerspective = std::clamp(camera.freelookStartPerspective, 0, 2);
        camera.smoothness = camera::smooth::normalizeSmoothness(camera.smoothness);
        camera.zoomSmoothness = camera::smooth::normalizeSmoothness(camera.zoomSmoothness);
        camera.flightSmoothness = camera::smooth::normalizeFlight(camera.flightSmoothness);
        camera.smoothCameraZoom = camera::smooth::normalizeSmoothness(camera.smoothCameraZoom);
    }
};
}
