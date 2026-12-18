#pragma once

#include <cstdint>
#include <vector>

namespace myai {

struct Vec2 {
    float x = 0.f;
    float y = 0.f;
};

struct Rect {
    float minX = 0.f;
    float minY = 0.f;
    float maxX = 0.f;
    float maxY = 0.f;

    [[nodiscard]] bool isValid() const;
    [[nodiscard]] bool intersects(Rect const& other, float padding = 0.f) const;
};

enum class SurfaceKind : std::uint8_t {
    Floor,
    Ceiling,
    Wall,
    Platform
};

struct SurfaceSegment {
    Vec2 start;
    Vec2 end;
    SurfaceKind kind = SurfaceKind::Floor;
    float confidence = 1.f;
    std::uint32_t sourceId = 0;
};

struct SolidRegion {
    Rect bounds;
    SurfaceKind kind = SurfaceKind::Floor;
    std::uint32_t sourceId = 0;
    bool exposeTop = true;
    bool exposeBottom = false;
};

struct LevelGeometry {
    std::vector<SolidRegion> solids;
    std::vector<SurfaceSegment> surfaces;
    std::vector<Rect> keepOutZones;
    std::vector<Rect> existingDecoration;
};

class GeometryAnalyzer {
public:
    [[nodiscard]] static LevelGeometry analyze(
        std::vector<SolidRegion> const& solids,
        std::vector<Rect> keepOutZones = {},
        std::vector<Rect> existingDecoration = {}
    );
};

enum class DecorationStyle : std::uint8_t { Neon, Industrial, Hell, Nature };

enum class DecorationKind : std::uint8_t {
    EdgeTrim,
    PanelDetail,
    CornerAccent,
    GlowNode,
    SupportDetail
};

struct DecorationCandidate {
    Vec2 position;
    DecorationKind kind = DecorationKind::EdgeTrim;
    float rotation = 0.f;
    float scale = 1.f;
    std::uint8_t depth = 0;
    std::uint32_t sourceSurface = 0;
};

struct PlannerOptions {
    float spacing = 48.f;
    float clearance = 12.f;
    float edgeMargin = 20.f;
    float density = 0.65f;
    std::uint32_t seed = 0x4D594149;
    DecorationStyle style = DecorationStyle::Neon;
    bool addAccents = true;
    bool addGlow = true;
    bool addSupports = true;
};

class DecorationPlanner {
public:
    [[nodiscard]] static std::vector<DecorationCandidate> generate(
        LevelGeometry const& geometry,
        PlannerOptions const& options
    );
};

} // namespace myai
