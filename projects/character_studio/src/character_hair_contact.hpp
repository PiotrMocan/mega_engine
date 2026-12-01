#pragma once

#include "character_strand_groom.hpp"
#include "collision_math.hpp"

#include <limits>

namespace vcr {

// Authoring-only acceleration structure over the visible, sculpted head.
class CharacterHairContact {
public:
    explicit CharacterHairContact(const CharacterGroomInputs& in)
        : center_x_(in.head_center.x), has_head_surface_(!in.head_triangles.empty()) {
        const auto& triangles = in.head_triangles.empty() ? in.scalp_triangles : in.head_triangles;
        faces_.reserve(triangles.size());
        for (const auto& tri : triangles) {
            if (tri[0] >= in.body_positions.size() || tri[1] >= in.body_positions.size() ||
                tri[2] >= in.body_positions.size()) continue;
            const auto a = in.body_positions[tri[0]], b = in.body_positions[tri[1]], c = in.body_positions[tri[2]];
            const auto n = glm::cross(b - a, c - a);
            const float n2 = glm::dot(n, n);
            if (n2 > 1.e-18F) faces_.push_back({a, b, c, n / std::sqrt(n2), (a + b + c) / 3.F, tri});
        }
        if (!faces_.empty()) build(0, faces_.size());
    }

    struct Contact {
        glm::vec3 normal{0, 1, 0};
        float distance{};
        std::size_t face = SIZE_MAX;
    };

    [[nodiscard]] Contact nearest(glm::vec3 p, float range) const noexcept {
        Contact hit{{0, 1, 0}, range};
        float d2 = range * range;
        if (!nodes_.empty()) {
            visit(0, p, d2, hit);
            // Across an ear rim the closest triangle can face away from a
            // point in free space. A clear lateral ray confirms the exterior.
            if (hit.distance < 0.F && has_head_surface_ && !hits_lateral_ray(0, p, p.x >= center_x_)) {
                hit.distance = -hit.distance;
                hit.normal = -hit.normal;
            }
        }
        return hit;
    }

    struct Attachment { std::array<std::uint32_t, 3> indices; glm::vec3 bary; };
    [[nodiscard]] Attachment attachment(glm::vec3 p, const Contact& hit) const noexcept {
        const auto& f = faces_[hit.face];
        const auto b = f.b - f.a, c = f.c - f.a;
        const auto delta = closest_point_on_triangle(p, f.a, f.b, f.c) - f.a;
        const float area = glm::dot(glm::cross(b, c), f.normal);
        const float u = glm::dot(glm::cross(delta, c), f.normal) / area;
        const float v = glm::dot(glm::cross(b, delta), f.normal) / area;
        return {f.indices, {1.F - u - v, u, v}};
    }

    // Distance can fall by at most the distance travelled. Subdivide only
    // where a chord's swept radius cannot be certified by its midpoint.
    [[nodiscard]] bool clears_segment(glm::vec3 a, glm::vec3 b, float radius, unsigned depth = 0) const noexcept {
        const auto middle = (a + b) * 0.5F;
        const float half_length = glm::length(b - a) * 0.5F;
        const float bound = radius + half_length;
        const float distance = nearest(middle, bound).distance;
        if (distance >= bound) return true;
        if (distance < radius || depth >= 7) return false;
        return clears_segment(a, middle, radius, depth + 1) &&
            clears_segment(middle, b, radius, depth + 1);
    }

private:
    struct Face { glm::vec3 a, b, c, normal, center; std::array<std::uint32_t, 3> indices; };
    struct Node {
        glm::vec3 lo{std::numeric_limits<float>::max()}, hi{std::numeric_limits<float>::lowest()};
        std::size_t first{}, count{}, left{}, right{};
    };
    std::vector<Face> faces_;
    std::vector<Node> nodes_;
    float center_x_;
    bool has_head_surface_;

    bool hits_lateral_ray(std::size_t i, glm::vec3 p, bool right) const noexcept {
        const auto& node = nodes_[i];
        if (p.y < node.lo.y || p.y > node.hi.y || p.z < node.lo.z || p.z > node.hi.z ||
            (right ? node.hi.x < p.x : node.lo.x > p.x)) return false;
        if (!node.count) return hits_lateral_ray(node.left, p, right) || hits_lateral_ray(node.right, p, right);
        for (const auto& face : std::span(faces_).subspan(node.first, node.count)) {
            const auto b = face.b - face.a, c = face.c - face.a, d = p - face.a;
            const float det = b.y * c.z - b.z * c.y;
            if (std::abs(det) < 1.e-12F) continue;
            const float u = (d.y * c.z - d.z * c.y) / det;
            const float v = (b.y * d.z - b.z * d.y) / det;
            if (u < 0.F || v < 0.F || u + v > 1.F) continue;
            const float x = face.a.x + u * b.x + v * c.x;
            if (right ? x >= p.x : x <= p.x) return true;
        }
        return false;
    }

    std::size_t build(std::size_t first, std::size_t count) {
        Node node{};
        for (const auto& f : std::span(faces_).subspan(first, count)) {
            node.lo = glm::min(node.lo, glm::min(f.a, glm::min(f.b, f.c)));
            node.hi = glm::max(node.hi, glm::max(f.a, glm::max(f.b, f.c)));
        }
        const auto index = nodes_.size();
        nodes_.emplace_back();
        if (count <= 8) {
            node.first = first;
            node.count = count;
        } else {
            const auto size = node.hi - node.lo;
            const int axis = size.x > size.y && size.x > size.z ? 0 : (size.y > size.z ? 1 : 2);
            auto start = faces_.begin() + first;
            std::nth_element(start, start + count / 2, start + count,
                [axis](const Face& a, const Face& b) { return a.center[axis] < b.center[axis]; });
            node.left = build(first, count / 2);
            node.right = build(first + count / 2, count - count / 2);
        }
        nodes_[index] = node;
        return index;
    }
    float bounds_distance(std::size_t i, glm::vec3 p) const noexcept {
        const auto& node = nodes_[i];
        const auto d = p - glm::clamp(p, node.lo, node.hi);
        return glm::dot(d, d);
    }
    void visit(std::size_t i, glm::vec3 p, float& best, Contact& hit) const noexcept {
        const auto& node = nodes_[i];
        if (node.count) {
            for (const auto& f : std::span(faces_).subspan(node.first, node.count)) {
                const auto d = p - closest_point_on_triangle(p, f.a, f.b, f.c);
                const float d2 = glm::dot(d, d);
                if (d2 >= best) continue;
                best = d2;
                const float distance = std::sqrt(d2);
                const float sign = glm::dot(d, f.normal) < 0.F ? -1.F : 1.F;
                hit = {distance > 1.e-7F ? d * (sign / distance) : f.normal, sign * distance,
                    static_cast<std::size_t>(&f - faces_.data())};
            }
            return;
        }
        auto left = node.left, right = node.right;
        auto dl = bounds_distance(left, p), dr = bounds_distance(right, p);
        if (dl > dr) { std::swap(dl, dr); std::swap(left, right); }
        if (dl < best) visit(left, p, best, hit);
        if (dr < best) visit(right, p, best, hit);
    }
};
} // namespace vcr
