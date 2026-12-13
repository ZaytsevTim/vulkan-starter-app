#include "geometry.hpp"
#include <algorithm>
#include <cmath>
#include <utility>
#include <vector>

namespace {

struct V3 { float x, y, z; };

float dot(V3 a, V3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
V3 cross(V3 a, V3 b) { return { a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x }; }
V3 normalize(V3 a) { float l = std::sqrt(dot(a, a)); return { a.x / l, a.y / l, a.z / l }; }

Vertex makeVertex(V3 p, V3 n, V3 c) {
    Vertex v;
    v.pos[0] = p.x;    v.pos[1] = p.y;    v.pos[2] = p.z;
    v.normal[0] = n.x; v.normal[1] = n.y; v.normal[2] = n.z;
    v.color[0] = c.x;  v.color[1] = c.y;  v.color[2] = c.z;
    v.uv[0] = (p.x + 1.0f) * 0.5f;
    v.uv[1] = (p.z + 1.0f) * 0.5f;
    return v;
}

// Процедурный цвет из локальной позиции: [-1, 1] -> [0, 1]
V3 positionColor(V3 p) {
    return { (p.x + 1.0f) * 0.5f, (p.y + 1.0f) * 0.5f, (p.z + 1.0f) * 0.5f };
}

} // namespace

Mesh createDodecahedron() {
    Mesh mesh;
    const float phi = (1.0f + std::sqrt(5.0f)) / 2.0f;
    const float ip = 1.0f / phi;

    // 20 вершин: (±1,±1,±1), (0,±1/φ,±φ), (±1/φ,±φ,0), (±φ,0,±1/φ)
    std::vector<V3> pts;
    for (float x : {-1.0f, 1.0f})
        for (float y : {-1.0f, 1.0f})
            for (float z : {-1.0f, 1.0f})
                pts.push_back({x, y, z});
    for (float a : {-1.0f, 1.0f})
        for (float b : {-1.0f, 1.0f}) {
            pts.push_back({0.0f, a * ip, b * phi});
            pts.push_back({a * ip, b * phi, 0.0f});
            pts.push_back({a * phi, 0.0f, b * ip});
        }

    const float R = std::sqrt(3.0f); // радиус описанной сферы -> нормируем до 1
    for (auto& p : pts) p = { p.x / R, p.y / R, p.z / R };

    // Нормали 12 граней: (0,±φ,±1), (±1,0,±φ), (±φ,±1,0)
    std::vector<V3> faceNormals;
    for (float a : {-1.0f, 1.0f})
        for (float b : {-1.0f, 1.0f}) {
            faceNormals.push_back({0.0f, a * phi, b});
            faceNormals.push_back({a, 0.0f, b * phi});
            faceNormals.push_back({a * phi, b, 0.0f});
        }

    for (V3 n : faceNormals) {
        n = normalize(n);

        // 5 вершин грани = 5 вершин, ближайших к направлению нормали
        float best = -2.0f;
        for (auto& p : pts) best = std::max(best, dot(p, n));

        std::vector<int> face;
        for (size_t i = 0; i < pts.size(); ++i)
            if (dot(pts[i], n) > best - 1e-3f) face.push_back(static_cast<int>(i));

        // Сортировка по углу вокруг нормали
        V3 axis = (std::fabs(n.x) < 0.9f) ? V3{1, 0, 0} : V3{0, 1, 0};
        V3 u = normalize(cross(n, axis));
        V3 w = cross(n, u);
        std::vector<std::pair<float, int>> sorted;
        for (int idx : face)
            sorted.push_back({ std::atan2(dot(pts[idx], w), dot(pts[idx], u)), idx });
        std::sort(sorted.begin(), sorted.end());

        // Плоское освещение: у каждой грани свои 5 вершин с НОРМАЛЬЮ ГРАНИ
        const uint16_t base = static_cast<uint16_t>(mesh.vertices.size());

        for (auto& s : sorted) {
            V3 p = pts[s.second];

            Vertex v = makeVertex(p, n, positionColor(p));

            v.uv[0] = 0.5f + dot(p, u) * 0.5f;
            v.uv[1] = 0.5f + dot(p, w) * 0.5f;

            mesh.vertices.push_back(v);
        }

        // 5-угольник -> 3 треугольника (веер)
        for (uint16_t i = 1; i + 1 < 5; ++i) {
            mesh.indices.push_back(base);
            mesh.indices.push_back(base + i);
            mesh.indices.push_back(base + i + 1);
        }
    }
    return mesh; // 60 вершин, 108 индексов
}

Mesh createCube() {
    Mesh mesh;
    // 6 граней: нормаль и 4 угла (с выбранной нормалью) по очереди
    struct Face { V3 n; V3 c[4]; };
    const float h = 0.5f;
    const Face faces[6] = {
        { {0, 0,-1}, {{-h,-h,-h}, { h,-h,-h}, { h, h,-h}, {-h, h,-h}} },
        { {0, 0, 1}, {{-h,-h, h}, { h,-h, h}, { h, h, h}, {-h, h, h}} },
        { {-1,0, 0}, {{-h, h, h}, {-h, h,-h}, {-h,-h,-h}, {-h,-h, h}} },
        { { 1,0, 0}, {{ h, h, h}, { h, h,-h}, { h,-h,-h}, { h,-h, h}} },
        { {0,-1, 0}, {{-h,-h,-h}, { h,-h,-h}, { h,-h, h}, {-h,-h, h}} },
        { {0, 1, 0}, {{-h, h,-h}, { h, h,-h}, { h, h, h}, {-h, h, h}} },
    };
    for (const Face& f : faces) {
        const uint16_t base = static_cast<uint16_t>(mesh.vertices.size());
        const float faceUV[4][2] = {{0,0}, {1,0}, {1,1}, {0,1}};
        for (int corner = 0; corner < 4; ++corner) {
            mesh.vertices.push_back(makeVertex(f.c[corner], f.n,
                positionColor({f.c[corner].x * 2, f.c[corner].y * 2, f.c[corner].z * 2})));
            Vertex& v = mesh.vertices.back();
            v.uv[0] = faceUV[corner][0];
            v.uv[1] = faceUV[corner][1];
        }
        const uint16_t idx[6] = {0, 1, 2, 2, 3, 0};
        for (uint16_t i : idx) mesh.indices.push_back(base + i);
    }
    return mesh;
}

Mesh createPlane(float s) {
    Mesh mesh;
    const V3 n{0, 1, 0};
    const V3 white{1, 1, 1};
    mesh.vertices.push_back(makeVertex({-s, 0, -s}, n, white));
    mesh.vertices.push_back(makeVertex({ s, 0, -s}, n, white));
    mesh.vertices.push_back(makeVertex({ s, 0,  s}, n, white));
    mesh.vertices.push_back(makeVertex({-s, 0,  s}, n, white));
    const float uv[4][2] = {{0,0}, {s,0}, {s,s}, {0,s}};
    for (int i = 0; i < 4; ++i) {
        mesh.vertices[i].uv[0] = uv[i][0];
        mesh.vertices[i].uv[1] = uv[i][1];
    }
    const uint16_t idx[6] = {0, 2, 1, 2, 0, 3};
    for (uint16_t i : idx) mesh.indices.push_back(i);
    return mesh;
}

Mesh createConeLines(int segments) {
    Mesh mesh;
    const V3 zero{0, 0, 0};
    const V3 white{1, 1, 1};
    mesh.vertices.push_back(makeVertex({0, 0, 0}, zero, white)); // вершина конуса
    const float twoPi = 6.28318530718f;
    for (int i = 0; i < segments; ++i) {
        const float a = twoPi * static_cast<float>(i) / static_cast<float>(segments);
        mesh.vertices.push_back(makeVertex({std::cos(a), std::sin(a), -1.0f}, zero, white));
    }
    const int spokeStep = std::max(1, segments / 4); // 4 образующие
    for (int i = 0; i < segments; ++i) {
        const uint16_t cur = static_cast<uint16_t>(1 + i);
        const uint16_t next = static_cast<uint16_t>(1 + (i + 1) % segments);
        mesh.indices.push_back(cur);   // окружность основания
        mesh.indices.push_back(next);
        if (i % spokeStep == 0) {      // образующая
            mesh.indices.push_back(0);
            mesh.indices.push_back(cur);
        }
    }
    return mesh;
}
