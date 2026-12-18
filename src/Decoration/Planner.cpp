#include "Planner.hpp"

#include <algorithm>
#include <cmath>
#include <limits>

namespace myai {
namespace {

constexpr float kEpsilon = 0.001f;

float length(Vec2 const& a, Vec2 const& b) {
    const float dx = b.x - a.x;
    const float dy = b.y - a.y;
    return std::sqrt(dx * dx + dy * dy);
}

float clamp01(float value) {
    return std::clamp(value, 0.f, 1.f);
}

std::uint32_t hash(std::uint32_t value) {
    value ^= value >> 16;
    value *= 0x7feb352dU;
    value ^= value >> 15;
    value *= 0x846ca68bU;
    value ^= value >> 16;
    return value;
}

float unitNoise(std::uint32_t seed, std::uint32_t id, std::uint32_t index) {
    const auto value = hash(seed ^ hash(id + 0x9e3779b9U) ^ hash(index + 0x85ebca6bU));
    return static_cast<float>(value & 0x00ffffffU) / 16777215.f;
}

Rect boundsAt(Vec2 center, float halfWidth, float halfHeight) {
    return {
        center.x - halfWidth,
        center.y - halfHeight,
        center.x + halfWidth,
        center.y + halfHeight
    };
}

bool isBlocked(Rect const& candidate, LevelGeometry const& geometry, float padding) {
    for (auto const& zone : geometry.keepOutZones) {
        if (zone.isValid() && candidate.intersects(zone, padding)) return true;
    }
    for (auto const& zone : geometry.existingDecoration) {
        if (zone.isValid() && candidate.intersects(zone, padding * 0.35f)) return true;
    }
    return false;
}

} // namespace

bool Rect::isValid() const {
    return std::isfinite(minX) && std::isfinite(minY) &&
        std::isfinite(maxX) && std::isfinite(maxY) &&
        maxX > minX && maxY > minY;
}

bool Rect::intersects(Rect const& other, float padding) const {
    return maxX + padding > other.minX && minX - padding < other.maxX &&
        maxY + padding > other.minY && minY - padding < other.maxY;
}

LevelGeometry GeometryAnalyzer::analyze(
    std::vector<SolidRegion> const& solids,
    std::vector<Rect> keepOutZones,
    std::vector<Rect> existingDecoration
) {
    LevelGeometry geometry;
    geometry.keepOutZones = std::move(keepOutZones);
    geometry.existingDecoration = std::move(existingDecoration);

    struct Edge {
        float y;
        float left;
        float right;
        SurfaceKind kind;
        std::uint32_t sourceId;
    };
    std::vector<Edge> edges;
    edges.reserve(solids.size() * 2);

    for (auto const& solid : solids) {
        if (!solid.bounds.isValid()) continue;
        if (solid.exposeTop) {
            edges.push_back({solid.bounds.maxY, solid.bounds.minX, solid.bounds.maxX, solid.kind, solid.sourceId});
        }
        if (solid.exposeBottom) {
            edges.push_back({solid.bounds.minY, solid.bounds.minX, solid.bounds.maxX, SurfaceKind::Ceiling, solid.sourceId});
        }
    }

    std::sort(edges.begin(), edges.end(), [](Edge const& a, Edge const& b) {
        if (std::abs(a.y - b.y) > 0.5f) return a.y < b.y;
        if (a.kind != b.kind) return a.kind < b.kind;
        return a.left < b.left;
    });

    for (auto const& edge : edges) {
        auto it = std::find_if(
            geometry.surfaces.rbegin(), geometry.surfaces.rend(),
            [&](SurfaceSegment const& surface) {
                return std::abs(surface.start.y - edge.y) <= 0.5f &&
                    surface.kind == edge.kind &&
                    edge.left <= surface.end.x + 2.f &&
                    edge.right >= surface.start.x - 2.f;
            }
        );
        if (it != geometry.surfaces.rend()) {
            it->start.x = std::min(it->start.x, edge.left);
            it->end.x = std::max(it->end.x, edge.right);
            it->sourceId ^= edge.sourceId + 0x9e3779b9U + (it->sourceId << 6) + (it->sourceId >> 2);
        } else {
            geometry.surfaces.push_back({
                {edge.left, edge.y}, {edge.right, edge.y},
                edge.kind, 1.f, edge.sourceId
            });
        }
    }

    return geometry;
}

std::vector<DecorationCandidate> DecorationPlanner::generate(
    LevelGeometry const& geometry,
    PlannerOptions const& options
) {
    std::vector<DecorationCandidate> result;
    const float spacing = std::clamp(options.spacing, 16.f, 256.f);
    const float density = clamp01(options.density);
    if (density <= kEpsilon) return result;

    for (auto const& surface : geometry.surfaces) {
        const float span = length(surface.start, surface.end);
        if (!std::isfinite(span) || span < options.edgeMargin * 2.f + 8.f) continue;

        const float confidence = clamp01(surface.confidence);
        if (confidence < 0.2f) continue;

        const float dx = (surface.end.x - surface.start.x) / span;
        const float dy = (surface.end.y - surface.start.y) / span;
        const float angle = std::atan2(dy, dx) * 57.2957795f;
        const float usable = span - options.edgeMargin * 2.f;
        const auto count = static_cast<std::uint32_t>(
            std::max(1.f, std::floor(usable / spacing * density))
        );

        for (std::uint32_t i = 0; i < count; ++i) {
            const float t = (static_cast<float>(i) + 0.5f) / static_cast<float>(count);
            const float jitter = (unitNoise(options.seed, surface.sourceId, i) - 0.5f) * spacing * 0.18f;
            Vec2 point{
                surface.start.x + dx * (options.edgeMargin + usable * t + jitter),
                surface.start.y + dy * (options.edgeMargin + usable * t + jitter)
            };

            const bool horizontal = std::abs(dy) < 0.25f;
            const float normalX = -dy;
            const float normalY = dx;
            const float normalOffset = surface.kind == SurfaceKind::Ceiling ? -9.f : 9.f;
            point.x += normalX * normalOffset;
            point.y += normalY * normalOffset;

            DecorationCandidate trim{
                point, DecorationKind::EdgeTrim, angle,
                0.82f + unitNoise(options.seed ^ 0xA511E9B3U, surface.sourceId, i) * 0.22f,
                1, surface.sourceId
            };
            const float halfW = horizontal ? 8.f : 5.f;
            const float halfH = horizontal ? 5.f : 8.f;
            if (!isBlocked(boundsAt(point, halfW, halfH), geometry, options.clearance)) {
                result.push_back(trim);
            }

            const float accentChance = unitNoise(options.seed ^ 0x63D83595U, surface.sourceId, i);
            if (options.addAccents && accentChance < 0.22f * density) {
                Vec2 accentPoint{point.x + normalX * 13.f, point.y + normalY * 13.f};
                if (!isBlocked(boundsAt(accentPoint, 5.f, 5.f), geometry, options.clearance)) {
                    result.push_back({
                        accentPoint, DecorationKind::SmallAccent, angle,
                        0.65f + accentChance * 0.35f, 2, surface.sourceId
                    });
                }
            }

            if (options.addGlow && unitNoise(options.seed ^ 0xB5297A4DU, surface.sourceId, i) < 0.12f * density) {
                Vec2 glowPoint{point.x - normalX * 18.f, point.y - normalY * 18.f};
                if (!isBlocked(boundsAt(glowPoint, 7.f, 7.f), geometry, options.clearance)) {
                    result.push_back({
                        glowPoint, DecorationKind::GlowNode, 0.f,
                        0.75f + unitNoise(options.seed, surface.sourceId, i + 71U) * 0.35f,
                        0, surface.sourceId
                    });
                }
            }

            if (options.addSupports && surface.kind == SurfaceKind::Platform &&
                unitNoise(options.seed ^ 0x68E31DA4U, surface.sourceId, i) < 0.18f * density) {
                Vec2 supportPoint{point.x, point.y - 22.f};
                if (!isBlocked(boundsAt(supportPoint, 4.f, 11.f), geometry, options.clearance)) {
                    result.push_back({
                        supportPoint, DecorationKind::SupportDetail, 90.f,
                        0.8f, 0, surface.sourceId
                    });
                }
            }
        }
    }

    return result;
}

} // namespace myai
