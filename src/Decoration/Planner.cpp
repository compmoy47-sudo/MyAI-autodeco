#include "Planner.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <utility>
#include <vector>

namespace myai {
namespace {

constexpr float kEpsilon = 0.001f;
constexpr std::size_t kMaxCandidates = 50000;
constexpr std::uint32_t kMaxSamplesPerSurface = 10000;

float length(Vec2 const& a, Vec2 const& b) {
    const float dx = b.x - a.x;
    const float dy = b.y - a.y;
    return std::sqrt(dx * dx + dy * dy);
}

float clamp01(float value) {
    return std::isfinite(value) ? std::clamp(value, 0.f, 1.f) : 0.f;
}

float finiteOr(float value, float fallback) {
    return std::isfinite(value) ? value : fallback;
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

struct Edge {
    float y = 0.f;
    float left = 0.f;
    float right = 0.f;
    SurfaceKind kind = SurfaceKind::Floor;
    std::uint32_t sourceId = 0;
};

std::vector<std::pair<float, float>> exposedIntervals(
    float left,
    float right,
    float y,
    bool top,
    std::size_t ownIndex,
    std::vector<SolidRegion> const& solids
) {
    std::vector<std::pair<float, float>> intervals{{left, right}};
    const float probeY = top ? y + 0.01f : y - 0.01f;

    for (std::size_t i = 0; i < solids.size() && !intervals.empty(); ++i) {
        if (i == ownIndex || !solids[i].bounds.isValid()) continue;
        auto const& blocker = solids[i].bounds;

        const bool coversProbe = top
            ? blocker.minY <= probeY && blocker.maxY > probeY
            : blocker.minY < probeY && blocker.maxY >= probeY;
        if (!coversProbe || blocker.maxX <= left || blocker.minX >= right) continue;

        const float cutLeft = std::max(left, blocker.minX);
        const float cutRight = std::min(right, blocker.maxX);
        std::vector<std::pair<float, float>> next;
        next.reserve(intervals.size() + 1);

        for (auto const& interval : intervals) {
            if (cutRight <= interval.first || cutLeft >= interval.second) {
                next.push_back(interval);
                continue;
            }
            if (cutLeft > interval.first + 0.5f) {
                next.emplace_back(interval.first, cutLeft);
            }
            if (cutRight < interval.second - 0.5f) {
                next.emplace_back(cutRight, interval.second);
            }
        }
        intervals = std::move(next);
    }

    return intervals;
}

} // namespace

bool Rect::isValid() const {
    return std::isfinite(minX) && std::isfinite(minY) &&
        std::isfinite(maxX) && std::isfinite(maxY) &&
        maxX > minX && maxY > minY;
}

bool Rect::intersects(Rect const& other, float padding) const {
    if (!isValid() || !other.isValid()) return false;
    padding = std::isfinite(padding) ? std::max(0.f, padding) : 0.f;
    return maxX + padding > other.minX && minX - padding < other.maxX &&
        maxY + padding > other.minY && minY - padding < other.maxY;
}

LevelGeometry GeometryAnalyzer::analyze(
    std::vector<SolidRegion> const& solids,
    std::vector<Rect> keepOutZones,
    std::vector<Rect> existingDecoration
) {
    LevelGeometry geometry;
    geometry.solids = solids;
    geometry.keepOutZones = std::move(keepOutZones);
    geometry.existingDecoration = std::move(existingDecoration);

    std::vector<Edge> edges;
    edges.reserve(solids.size() * 2);

    for (std::size_t i = 0; i < solids.size(); ++i) {
        auto const& solid = solids[i];
        if (!solid.bounds.isValid()) continue;

        auto addExposed = [&](float y, bool top, SurfaceKind kind) {
            auto intervals = exposedIntervals(
                solid.bounds.minX, solid.bounds.maxX, y, top, i, solids
            );
            for (auto const& interval : intervals) {
                if (interval.second - interval.first > 1.f) {
                    edges.push_back({y, interval.first, interval.second, kind, solid.sourceId});
                }
            }
        };

        if (solid.exposeTop) {
            addExposed(solid.bounds.maxY, true, solid.kind);
        }
        if (solid.exposeBottom) {
            addExposed(solid.bounds.minY, false, SurfaceKind::Ceiling);
        }
    }

    std::sort(edges.begin(), edges.end(), [](Edge const& a, Edge const& b) {
        if (a.y != b.y) return a.y < b.y;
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
    const float density = clamp01(options.density);
    const float clearance = std::clamp(finiteOr(options.clearance, 12.f), 0.f, 128.f);
    if (density < 0.05f) return result;

    auto add = [&](Vec2 position, DecorationKind kind, float rotation, float scale,
                   std::uint8_t depth, std::uint32_t source, float halfW, float halfH) {
        if (result.size() >= kMaxCandidates || !std::isfinite(position.x) ||
            !std::isfinite(position.y) || !std::isfinite(scale)) return;
        if (isBlocked(boundsAt(position, halfW, halfH), geometry, clearance)) return;
        result.push_back({position, kind, rotation, scale, depth, source});
    };

    // Structural pass: build a coherent mini-composition for each substantial block.
    // Tiny tile pieces are deliberately skipped so decoration reads as a designed cluster,
    // rather than one random object attached to every editor object.
    for (auto const& solid : geometry.solids) {
        if (result.size() >= kMaxCandidates) break;
        auto const& r = solid.bounds;
        if (!r.isValid()) continue;
        const float w = r.maxX - r.minX;
        const float h = r.maxY - r.minY;
        if (w < 28.f || h < 20.f) continue;

        const float cx = (r.minX + r.maxX) * 0.5f;
        const float cy = (r.minY + r.maxY) * 0.5f;
        const float inset = std::min(12.f, std::min(w, h) * 0.18f);
        const float chance = unitNoise(options.seed, solid.sourceId, 17U);

        // A center panel gives the block a readable focal detail.
        if (w >= 54.f && h >= 38.f && options.addAccents && density > 0.25f) {
            float panelScale = std::clamp(std::min(w / 90.f, h / 60.f), 0.55f, 1.25f);
            if (options.style == DecorationStyle::Industrial) panelScale *= 1.08f;
            add({cx, cy}, DecorationKind::PanelDetail, 0.f, panelScale, 2,
                solid.sourceId, 7.f * panelScale, 5.f * panelScale);
        }

        // Corner accents frame the silhouette. Use a consistent pair, not random scatter.
        if (density >= 0.35f && w >= 42.f) {
            const float cornerScale = options.style == DecorationStyle::Hell ? 0.95f : 0.78f;
            add({r.minX + inset, r.maxY - inset}, DecorationKind::CornerAccent,
                0.f, cornerScale, 3, solid.sourceId, 5.f, 5.f);
            if (density >= 0.6f && chance > 0.28f) {
                add({r.maxX - inset, r.maxY - inset}, DecorationKind::CornerAccent,
                    0.f, cornerScale, 3, solid.sourceId ^ 0xA511E9B3U, 5.f, 5.f);
            }
        }

        // Style-specific secondary detail changes the composition rhythm.
        if (options.style == DecorationStyle::Industrial && options.addSupports &&
            h >= 42.f && chance < density) {
            add({cx, r.minY - 16.f}, DecorationKind::SupportDetail, 0.f,
                std::clamp(w / 100.f, 0.55f, 1.f), 0, solid.sourceId, 4.f, 9.f);
        } else if (options.style == DecorationStyle::Nature && options.addAccents &&
                   w >= 64.f && chance < density * 0.8f) {
            add({r.minX + w * 0.28f, r.minY + h * 0.35f},
                DecorationKind::PanelDetail, -12.f, 0.68f, 1,
                solid.sourceId ^ 0x63D83595U, 6.f, 5.f);
        } else if (options.style == DecorationStyle::Hell && options.addAccents &&
                   w >= 64.f && chance < density * 0.9f) {
            add({r.maxX - w * 0.28f, r.minY + h * 0.35f},
                DecorationKind::PanelDetail, 90.f, 0.72f, 1,
                solid.sourceId ^ 0xB5297A4DU, 6.f, 5.f);
        }
    }

    // Continuous edge treatment follows exposed silhouettes, with wider spacing than the
    // old point-sprinkling pass. The result is a border rhythm that complements block panels.
    for (auto const& surface : geometry.surfaces) {
        if (result.size() >= kMaxCandidates) break;
        const float span = length(surface.start, surface.end);
        if (!std::isfinite(span) || span < 48.f) continue;
        const float spacing = options.style == DecorationStyle::Industrial ? 92.f : 76.f;
        const auto count = static_cast<std::uint32_t>(std::clamp(
            std::floor(span / spacing * density), 1.f, 128.f
        ));
        const float dx = (surface.end.x - surface.start.x) / span;
        const float dy = (surface.end.y - surface.start.y) / span;
        const float angle = std::atan2(dy, dx) * 57.2957795f;
        for (std::uint32_t i = 0; i < count; ++i) {
            const float t = (static_cast<float>(i) + 0.5f) / static_cast<float>(count);
            Vec2 point{surface.start.x + dx * span * t, surface.start.y + dy * span * t};
            const float nx = -dy;
            const float ny = dx;
            const float offset = surface.kind == SurfaceKind::Ceiling ? -8.f : 8.f;
            point.x += nx * offset;
            point.y += ny * offset;
            add(point, DecorationKind::EdgeTrim, angle, 0.72f, 1,
                surface.sourceId ^ (i * 0x9e3779b9U), 5.f, 7.f);
        }
    }

    // Ambient light is sparse and intentionally subordinate to the block composition.
    if (options.addGlow && (options.style == DecorationStyle::Neon ||
                            options.style == DecorationStyle::Hell)) {
        for (auto const& surface : geometry.surfaces) {
            if (result.size() >= kMaxCandidates) break;
            const float span = length(surface.start, surface.end);
            if (span < 120.f) continue;
            const float chance = unitNoise(options.seed ^ 0x68E31DA4U, surface.sourceId, 91U);
            if (chance > density * (options.style == DecorationStyle::Neon ? 0.65f : 0.38f)) continue;
            Vec2 p{(surface.start.x + surface.end.x) * 0.5f,
                   (surface.start.y + surface.end.y) * 0.5f - 22.f};
            add(p, DecorationKind::GlowNode, 0.f, 0.85f, 0,
                surface.sourceId ^ 0xC2B2AE35U, 6.f, 6.f);
        }
    }

    return result;
}

} // namespace myai
